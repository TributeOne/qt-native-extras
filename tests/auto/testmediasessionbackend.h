// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include "mediasessionbackend_p.h"
#include "mediasessionhub_p.h"

#include <QList>
#include <QStringList>

namespace NativeExtras {

// The media session's backend while a test runs: no system, only a record of what a
// backend is told. The system's side is played by calling the base class's command(),
// interrupted(), interruptionEnded() and outputDisconnected().
class TestMediaSessionBackend : public MediaSessionBackend
{
public:
    struct Playback
    {
        MediaSession::PlaybackState state;
        qint64 position;
    };

    // replaces the hub's backend until uninstall(); the hub owns it
    static TestMediaSessionBackend *install()
    {
        auto *backend = new TestMediaSessionBackend;
        MediaSessionHub::instance()->setBackend(std::unique_ptr<MediaSessionBackend>(backend));
        return backend;
    }
    static void uninstall() { MediaSessionHub::instance()->setBackend(nullptr); }

    void setActive(bool a) override
    {
        active = a;
        calls << (a ? QStringLiteral("active") : QStringLiteral("inactive"));
    }
    void setMetadata(const Metadata &m) override
    {
        metadata << m;
        calls << QStringLiteral("metadata");
    }
    void setPlayback(MediaSession::PlaybackState state, qint64 position) override
    {
        playback << Playback { state, position };
        calls << QStringLiteral("playback");
    }
    void setCapabilities(const Capabilities &c) override
    {
        capabilities << c;
        calls << QStringLiteral("capabilities");
    }

    // every call in order, and the values of each kind of call
    QStringList calls;
    bool active = false;
    QList<Metadata> metadata;
    QList<Playback> playback;
    QList<Capabilities> capabilities;
};

} // namespace NativeExtras
