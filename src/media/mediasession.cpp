// SPDX-License-Identifier: BSD-3-Clause
#include "mediasession.h"

#include "mediasessionhub_p.h"

namespace NativeExtras {

MediaSession::MediaSession(QObject *parent) : QObject(parent), m_metadata(new MediaMetadata(this))
{
    const auto metadataChanged = [this] {
        MediaSessionHub::instance()->changed(this, MediaSessionHub::Metadata);
    };
    connect(m_metadata, &MediaMetadata::titleChanged, this, metadataChanged);
    connect(m_metadata, &MediaMetadata::artistChanged, this, metadataChanged);
    connect(m_metadata, &MediaMetadata::albumChanged, this, metadataChanged);
    connect(m_metadata, &MediaMetadata::artworkChanged, this, metadataChanged);
    connect(m_metadata, &MediaMetadata::durationChanged, this, metadataChanged);
}

MediaSession::~MediaSession()
{
    if (m_active)
        MediaSessionHub::instance()->deactivate(this);
}

bool MediaSession::isAvailable() const
{
    return MediaSessionHub::instance()->isAvailable();
}

void MediaSession::setActive(bool active)
{
    if (active == m_active)
        return;
    m_active = active;
    if (active)
        MediaSessionHub::instance()->activate(this);
    else
        MediaSessionHub::instance()->deactivate(this);
    emit activeChanged();
}

void MediaSession::setPlaybackState(PlaybackState state)
{
    if (state == m_playbackState)
        return;
    MediaSessionHub *hub = MediaSessionHub::instance();
    // up to here the position ran (or stood) in the old state
    const qint64 now = hub->now();
    m_sampledPosition = estimatedPosition(now);
    m_sampleTime = now;
    m_playbackState = state;
    hub->changed(this, MediaSessionHub::Playback);
    emit playbackStateChanged();
}

void MediaSession::setPosition(qint64 position)
{
    position = qMax<qint64>(0, position);
    MediaSessionHub *hub = MediaSessionHub::instance();
    // also when the value is the same: it says where the app is now
    m_sampledPosition = position;
    m_sampleTime = hub->now();
    hub->positionSampled(this);
    if (position == m_position)
        return;
    m_position = position;
    emit positionChanged();
}

void MediaSession::setCanGoNext(bool can)
{
    if (can == m_canGoNext)
        return;
    m_canGoNext = can;
    MediaSessionHub::instance()->changed(this, MediaSessionHub::Capabilities);
    emit canGoNextChanged();
}

void MediaSession::setCanGoPrevious(bool can)
{
    if (can == m_canGoPrevious)
        return;
    m_canGoPrevious = can;
    MediaSessionHub::instance()->changed(this, MediaSessionHub::Capabilities);
    emit canGoPreviousChanged();
}

void MediaSession::setCanSeek(bool can)
{
    if (can == m_canSeek)
        return;
    m_canSeek = can;
    MediaSessionHub::instance()->changed(this, MediaSessionHub::Capabilities);
    emit canSeekChanged();
}

// Where the app is at `now`: its last position, advanced by the time since while it plays.
qint64 MediaSession::estimatedPosition(qint64 now) const
{
    qint64 position = m_sampledPosition;
    if (m_playbackState == Playing)
        position += now - m_sampleTime;
    if (const qint64 duration = m_metadata->duration(); duration > 0)
        position = qMin(position, duration);
    return position;
}

} // namespace NativeExtras
