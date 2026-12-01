// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Private: what a backend of the media session implements. The hub (mediasessionhub_p.h)
// owns one backend for the process, tells it what the current session holds and takes what
// the system asks for. All calls happen on the main thread.

#include "mediasession.h"

#include <QImage>
#include <QString>
#include <QUrl>

#include <memory>

namespace NativeExtras {

class MediaSessionBackend
{
public:
    struct Metadata
    {
        QString title;
        QString artist;
        QString album;
        QUrl artwork; // loadArtwork() turns it into an image
        qint64 duration = 0; // ms, 0: unknown

        bool operator==(const Metadata &other) const
        {
            return title == other.title && artist == other.artist && album == other.album
                    && artwork == other.artwork && duration == other.duration;
        }
    };

    // the commands besides play and pause that the app can serve
    struct Capabilities
    {
        bool next = false;
        bool previous = false;
        bool seek = false;

        bool operator==(const Capabilities &other) const
        {
            return next == other.next && previous == other.previous && seek == other.seek;
        }
    };

    enum class Command { Play, Pause, TogglePlayPause, Next, Previous, Seek };

    virtual ~MediaSessionBackend();

    // A session wants to be shown (true: before the first of the calls below) or none
    // does any more (false: remove everything from the system's controls).
    virtual void setActive(bool active) = 0;
    virtual void setMetadata(const Metadata &metadata) = 0;
    // The position holds at the moment of the call; while `state` is Playing the system
    // advances it by itself from then on.
    virtual void setPlayback(MediaSession::PlaybackState state, qint64 position) = 0;
    virtual void setCapabilities(const Capabilities &capabilities) = 0;

    // What the system asked for, to the current session. command() answers whether the
    // session took the command; position (ms) is for Seek.
    bool command(Command command, qint64 position = 0);
    void interrupted();
    void interruptionEnded(bool shouldResume);
    void outputDisconnected();

    // Loads the image of Metadata::artwork: a local file or a resource ("file:", "qrc:",
    // ":/"), as Format_RGBA8888_Premultiplied. Null if it cannot be read. Reentrant, so a
    // backend may call it off the main thread.
    static QImage loadArtwork(const QUrl &url);
};

// the platform's backend (mediasession_<platform>; null where there is none,
// mediasession_stub.cpp)
std::unique_ptr<MediaSessionBackend> createPlatformMediaSessionBackend();

} // namespace NativeExtras
