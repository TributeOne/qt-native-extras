// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Private: the one place per process where the media sessions meet the backend. It decides
// which session the system shows, sends that session's values to the backend, a change at a
// time and at most once per pass of the event loop, and passes the system's commands and
// events to it.

#include "mediasession.h"
#include "mediasessionbackend_p.h"

#include <QElapsedTimer>
#include <QList>
#include <QObject>

#include <functional>
#include <memory>

namespace NativeExtras {

class MediaSessionHub : public QObject
{
public:
    // The system is told a position again when the app's position is this far (ms) from
    // the one the system extrapolates from what it was told last.
    static constexpr qint64 PositionTolerance = 500;

    enum Part { Metadata = 1, Playback = 2, Capabilities = 4, Everything = 7 };

    static MediaSessionHub *instance();

    bool isAvailable() const { return m_backend != nullptr; }
    // the session the system shows: the one that became active last
    MediaSession *current() const { return m_sessions.isEmpty() ? nullptr : m_sessions.last(); }

    void activate(MediaSession *session);
    void deactivate(MediaSession *session);
    // parts of `session` changed; sent with the next flush if it is the current one
    void changed(MediaSession *session, int parts);
    // the app set the position of `session`: marks Playback only if the system would
    // show another position by now
    void positionSampled(MediaSession *session);
    // ms on a monotonic clock
    qint64 now() const;

    bool command(MediaSessionBackend::Command command, qint64 position);
    void interrupted();
    void interruptionEnded(bool shouldResume);
    void outputDisconnected();

    // sends what changed since the last flush; runs by itself in the next pass of the
    // event loop after a change
    void flush();

    // For tests: another backend (null: none, as on a system without one), which is sent
    // everything anew, and another clock (null: the real one; set it before the backend).
    void setBackend(std::unique_ptr<MediaSessionBackend> backend);
    void setClock(std::function<qint64()> clock);

private:
    explicit MediaSessionHub(QObject *parent);

    void scheduleFlush();
    void forgetSent();

    std::unique_ptr<MediaSessionBackend> m_backend;
    std::function<qint64()> m_clock;
    QElapsedTimer m_timer;
    QList<MediaSession *> m_sessions; // the active ones, in the order they became active
    int m_dirty = 0;
    bool m_flushScheduled = false;

    // what the backend holds
    MediaSession *m_shown = nullptr;
    MediaSessionBackend::Metadata m_sentMetadata;
    MediaSessionBackend::Capabilities m_sentCapabilities;
    MediaSession::PlaybackState m_sentState = MediaSession::Stopped;
    qint64 m_sentPosition = 0;
    qint64 m_sentTime = 0;
};

} // namespace NativeExtras
