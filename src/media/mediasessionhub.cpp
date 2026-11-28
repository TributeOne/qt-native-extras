// SPDX-License-Identifier: BSD-3-Clause
#include "mediasessionhub_p.h"

#include <QCoreApplication>
#include <QPointer>
#include <QQmlFile>

namespace NativeExtras {

MediaSessionBackend::~MediaSessionBackend() = default;

bool MediaSessionBackend::command(Command command, qint64 position)
{
    return MediaSessionHub::instance()->command(command, position);
}

void MediaSessionBackend::interrupted()
{
    MediaSessionHub::instance()->interrupted();
}

void MediaSessionBackend::interruptionEnded(bool shouldResume)
{
    MediaSessionHub::instance()->interruptionEnded(shouldResume);
}

void MediaSessionBackend::outputDisconnected()
{
    MediaSessionHub::instance()->outputDisconnected();
}

QImage MediaSessionBackend::loadArtwork(const QUrl &url)
{
    if (url.isEmpty())
        return {};
    // ":/..." for a resource, a path for a local file, empty for anything else
    const QString path = QQmlFile::urlToLocalFileOrQrc(url);
    QImage image;
    if (!path.isEmpty())
        image.load(path);
    if (image.isNull())
        qWarning("MediaSession: cannot load the artwork %s", qPrintable(url.toString()));
    // one format every backend can hand on: the system image types do not take all of
    // QImage's (QImage::toCGImage() returns null for greyscale, for example)
    if (!image.isNull() && image.format() != QImage::Format_RGBA8888_Premultiplied)
        image.convertTo(QImage::Format_RGBA8888_Premultiplied);
    return image;
}

MediaSessionHub *MediaSessionHub::instance()
{
    // lives as long as the application: the backend is gone before the platform plugin
    static QPointer<MediaSessionHub> hub;
    if (!hub)
        hub = new MediaSessionHub(QCoreApplication::instance());
    return hub;
}

MediaSessionHub::MediaSessionHub(QObject *parent)
    : QObject(parent), m_backend(createPlatformMediaSessionBackend())
{
    m_timer.start();
}

qint64 MediaSessionHub::now() const
{
    return m_clock ? m_clock() : m_timer.elapsed();
}

void MediaSessionHub::activate(MediaSession *session)
{
    if (m_sessions.contains(session))
        return;
    m_sessions.append(session);
    scheduleFlush();
}

void MediaSessionHub::deactivate(MediaSession *session)
{
    if (m_sessions.removeOne(session))
        scheduleFlush();
}

void MediaSessionHub::changed(MediaSession *session, int parts)
{
    if (session != current())
        return;
    m_dirty |= parts;
    scheduleFlush();
}

void MediaSessionHub::positionSampled(MediaSession *session)
{
    if (session != m_shown || session != current() || (m_dirty & Playback))
        return;
    const qint64 time = now();
    const qint64 expected = m_sentState == MediaSession::Playing
            ? m_sentPosition + (time - m_sentTime) : m_sentPosition;
    if (qAbs(session->m_sampledPosition - expected) >= PositionTolerance)
        changed(session, Playback);
}

bool MediaSessionHub::command(MediaSessionBackend::Command command, qint64 position)
{
    using Command = MediaSessionBackend::Command;
    MediaSession *session = current();
    if (!session)
        return false;
    switch (command) {
    case Command::Play:
        emit session->playRequested();
        return true;
    case Command::Pause:
        emit session->pauseRequested();
        return true;
    case Command::TogglePlayPause:
        if (session->playbackState() == MediaSession::Playing)
            emit session->pauseRequested();
        else
            emit session->playRequested();
        return true;
    case Command::Next:
        if (!session->canGoNext())
            return false;
        emit session->nextRequested();
        return true;
    case Command::Previous:
        if (!session->canGoPrevious())
            return false;
        emit session->previousRequested();
        return true;
    case Command::Seek: {
        if (!session->canSeek())
            return false;
        position = qMax<qint64>(0, position);
        if (const qint64 duration = session->metadata()->duration(); duration > 0)
            position = qMin(position, duration);
        // The system's control shows the position it asked for, whatever the app does
        // with the request: tell it where the app is afterwards.
        changed(session, Playback);
        emit session->seekRequested(position);
        return true;
    }
    }
    return false;
}

void MediaSessionHub::interrupted()
{
    if (MediaSession *session = current())
        emit session->interrupted();
}

void MediaSessionHub::interruptionEnded(bool shouldResume)
{
    if (MediaSession *session = current())
        emit session->interruptionEnded(shouldResume);
}

void MediaSessionHub::outputDisconnected()
{
    if (MediaSession *session = current())
        emit session->outputDisconnected();
}

void MediaSessionHub::scheduleFlush()
{
    if (m_flushScheduled || !m_backend)
        return;
    m_flushScheduled = true;
    // queued: a new track changes several properties in a row and is sent once
    QMetaObject::invokeMethod(this, &MediaSessionHub::flush, Qt::QueuedConnection);
}

void MediaSessionHub::flush()
{
    m_flushScheduled = false;
    if (!m_backend)
        return;
    MediaSession *session = current();
    if (!session) {
        if (m_shown) {
            m_backend->setActive(false);
            forgetSent();
        }
        return;
    }
    // a session shown for the first time, or again after another one, sends all it has
    const bool all = session != m_shown;
    if (!m_shown)
        m_backend->setActive(true);
    m_shown = session;
    const int dirty = m_dirty;
    m_dirty = 0;

    const MediaSessionBackend::Capabilities capabilities { session->canGoNext(),
                                                           session->canGoPrevious(),
                                                           session->canSeek() };
    if (all || ((dirty & Capabilities) && !(capabilities == m_sentCapabilities))) {
        m_sentCapabilities = capabilities;
        m_backend->setCapabilities(capabilities);
    }
    const MediaMetadata *m = session->metadata();
    const MediaSessionBackend::Metadata metadata { m->title(), m->artist(), m->album(),
                                                   m->artwork(), m->duration() };
    const bool newItem = all || ((dirty & Metadata) && !(metadata == m_sentMetadata));
    if (newItem) {
        m_sentMetadata = metadata;
        m_backend->setMetadata(metadata);
    }
    // another item or another duration: the position belongs to it
    if ((dirty & Playback) || newItem) {
        m_sentState = session->playbackState();
        m_sentTime = now();
        m_sentPosition = session->estimatedPosition(m_sentTime);
        m_backend->setPlayback(m_sentState, m_sentPosition);
    }
}

void MediaSessionHub::forgetSent()
{
    m_shown = nullptr;
    m_dirty = 0;
    m_sentMetadata = {};
    m_sentCapabilities = {};
    m_sentState = MediaSession::Stopped;
    m_sentPosition = 0;
    m_sentTime = 0;
}

void MediaSessionHub::setBackend(std::unique_ptr<MediaSessionBackend> backend)
{
    m_backend = std::move(backend);
    forgetSent();
    if (!m_sessions.isEmpty())
        scheduleFlush();
}

void MediaSessionHub::setClock(std::function<qint64()> clock)
{
    m_clock = std::move(clock);
}

} // namespace NativeExtras
