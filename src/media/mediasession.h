// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include "mediametadata.h"

#include <QObject>
#include <QtQml/qqmlregistration.h>

namespace NativeExtras {

// The app's entry in the system's media controls (lock screen, Control Center, headphone
// buttons, ...). The session never plays audio (docs/decisions/0013): the app plays with
// its own engine, mirrors what it plays into the session's properties and follows the
// session's signals, which carry the system's commands and events. See docs/media.md.
//
// Where the system has no backend, `available` is false and the session does nothing.
// Of several active sessions the system shows the one that became active last; when it
// ends, the one before it returns.
class MediaSession : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool available READ isAvailable CONSTANT FINAL)
    // the app wants to be the system's now-playing app
    Q_PROPERTY(bool active READ isActive WRITE setActive NOTIFY activeChanged FINAL)
    Q_PROPERTY(NativeExtras::MediaMetadata *metadata READ metadata CONSTANT FINAL)
    Q_PROPERTY(PlaybackState playbackState READ playbackState WRITE setPlaybackState NOTIFY
                       playbackStateChanged FINAL)
    // in ms. May be bound to a player's position: the system is told the position only
    // when it differs from what it extrapolates by itself (see docs/media.md).
    Q_PROPERTY(qint64 position READ position WRITE setPosition NOTIFY positionChanged FINAL)
    // what the app can do; the system's controls for the others are disabled
    Q_PROPERTY(bool canGoNext READ canGoNext WRITE setCanGoNext NOTIFY canGoNextChanged FINAL)
    Q_PROPERTY(bool canGoPrevious READ canGoPrevious WRITE setCanGoPrevious NOTIFY
                       canGoPreviousChanged FINAL)
    Q_PROPERTY(bool canSeek READ canSeek WRITE setCanSeek NOTIFY canSeekChanged FINAL)

public:
    enum PlaybackState { Stopped, Playing, Paused };
    Q_ENUM(PlaybackState)

    explicit MediaSession(QObject *parent = nullptr);
    ~MediaSession() override;

    bool isAvailable() const;
    bool isActive() const { return m_active; }
    void setActive(bool active);
    MediaMetadata *metadata() const { return m_metadata; }
    PlaybackState playbackState() const { return m_playbackState; }
    void setPlaybackState(PlaybackState state);
    qint64 position() const { return m_position; }
    void setPosition(qint64 position);
    bool canGoNext() const { return m_canGoNext; }
    void setCanGoNext(bool can);
    bool canGoPrevious() const { return m_canGoPrevious; }
    void setCanGoPrevious(bool can);
    bool canSeek() const { return m_canSeek; }
    void setCanSeek(bool can);

signals:
    void activeChanged();
    void playbackStateChanged();
    void positionChanged();
    void canGoNextChanged();
    void canGoPreviousChanged();
    void canSeekChanged();

    // The system's commands. The session changes nothing by itself: the app acts and
    // then sets the properties. A play/pause toggle (headset button) arrives as the one
    // that fits `playbackState`.
    void playRequested();
    void pauseRequested();
    void nextRequested();
    void previousRequested();
    void seekRequested(qint64 position);

    // Something else took the audio away (a phone call, another app); the app's audio
    // has been silenced by the system.
    void interrupted();
    // shouldResume: the system suggests to continue playing
    void interruptionEnded(bool shouldResume);
    // the output the audio played on is gone (headphones unplugged); apps pause here
    void outputDisconnected();

private:
    friend class MediaSessionHub;

    qint64 estimatedPosition(qint64 now) const;

    MediaMetadata *m_metadata;
    bool m_active = false;
    PlaybackState m_playbackState = Stopped;
    qint64 m_position = 0;
    // the position the app gave last and the hub's clock at that moment; while playing,
    // the position in between is extrapolated from the two
    qint64 m_sampledPosition = 0;
    qint64 m_sampleTime = 0;
    bool m_canGoNext = false;
    bool m_canGoPrevious = false;
    bool m_canSeek = false;
};

} // namespace NativeExtras
