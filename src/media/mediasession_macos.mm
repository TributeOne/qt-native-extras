// SPDX-License-Identifier: BSD-3-Clause
// macOS: the media session's backend. Now Playing (Control Center, the menu bar) through
// MPNowPlayingInfoCenter and the commands of its buttons, the media keys and headsets
// through MPRemoteCommandCenter, bridged to the hub. Compiled with ARC (see CMakeLists.txt).
// macOS has no audio session: nothing is to be activated, and nothing interrupts the app's
// audio, so interrupted(), interruptionEnded() and outputDisconnected() are never called
// here. All calls happen on the main thread, which is also Qt's GUI thread.
#include "mediasessionbackend_p.h"

#include <QDebug>
#include <QImage>

#include <cmath>

#import <AppKit/AppKit.h>
#import <MediaPlayer/MediaPlayer.h>

namespace NativeExtras {

namespace {

MPMediaItemArtwork *loadArtworkItem(const QUrl &url)
{
    const QImage image = MediaSessionBackend::loadArtwork(url);
    if (image.isNull())
        return nil;
    CGImageRef cg = image.toCGImage();
    if (!cg)
        return nil;
    NSImage *ns = [[NSImage alloc] initWithCGImage:cg size:NSZeroSize];
    CGImageRelease(cg);
    // The system calls the handler on a thread of its own, for any size; the image is not
    // changed after this, so handing it back to be scaled by the system is fine.
    return [[MPMediaItemArtwork alloc] initWithBoundsSize:ns.size
                                           requestHandler:^NSImage *(CGSize) { return ns; }];
}

class MacosMediaSessionBackend : public MediaSessionBackend
{
public:
    MacosMediaSessionBackend()
        : m_alive(std::make_shared<bool>(true)),
          // log what Now Playing holds after each change, and the commands
          m_log(qEnvironmentVariableIsSet("NATIVEEXTRAS_MEDIA_LOG"))
    {
        m_info = [NSMutableDictionary dictionary];
        m_targets = [NSMutableArray array];
    }

    ~MacosMediaSessionBackend() override { setActive(false); }

    void setActive(bool active) override
    {
        if (active == m_active)
            return;
        m_active = active;
        if (active) {
            installCommands();
            return;
        }
        removeCommands();
        // an image that is still being loaded must not arrive in the next session
        ++m_artworkGeneration;
        m_artwork.clear();
        [m_info removeAllObjects];
        MPNowPlayingInfoCenter *center = MPNowPlayingInfoCenter.defaultCenter;
        center.nowPlayingInfo = nil;
        center.playbackState = MPNowPlayingPlaybackStateStopped;
    }

    void setMetadata(const Metadata &metadata) override
    {
        m_info[MPMediaItemPropertyTitle] = metadata.title.toNSString();
        setInfo(MPMediaItemPropertyArtist,
                metadata.artist.isEmpty() ? nil : metadata.artist.toNSString());
        setInfo(MPMediaItemPropertyAlbumTitle,
                metadata.album.isEmpty() ? nil : metadata.album.toNSString());
        setInfo(MPMediaItemPropertyPlaybackDuration,
                metadata.duration > 0 ? @(metadata.duration / 1000.0) : nil);
        // not at once: the hub sends the position of another item right after it, and the
        // system would see the new title at the old position in between
        showLater();
        if (metadata.artwork == m_artwork)
            return;
        m_artwork = metadata.artwork;
        const int generation = ++m_artworkGeneration;
        if (m_artwork.isEmpty()) {
            setInfo(MPMediaItemPropertyArtwork, nil);
            show();
            return;
        }
        // decoded off the main thread (QImage is reentrant, resources are read-only); the
        // block may come back after this object is gone or after another item was set
        const QUrl url = m_artwork;
        const std::weak_ptr<bool> alive = m_alive;
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
            MPMediaItemArtwork *artwork = loadArtworkItem(url);
            dispatch_async(dispatch_get_main_queue(), ^{
                if (!alive.lock() || generation != m_artworkGeneration)
                    return;
                setInfo(MPMediaItemPropertyArtwork, artwork);
                show();
            });
        });
    }

    void setPlayback(MediaSession::PlaybackState state, qint64 position) override
    {
        const bool playing = state == MediaSession::Playing;
        m_info[MPNowPlayingInfoPropertyElapsedPlaybackTime] = @(position / 1000.0);
        m_info[MPNowPlayingInfoPropertyPlaybackRate] = @(playing ? 1.0 : 0.0);
        // macOS has no audio session to tell from whether the app plays: without the
        // state the system does not show the app as the one that plays
        m_state = playing ? MPNowPlayingPlaybackStatePlaying
                          : state == MediaSession::Paused ? MPNowPlayingPlaybackStatePaused
                                                          : MPNowPlayingPlaybackStateStopped;
        show();
    }

    void setCapabilities(const Capabilities &capabilities) override
    {
        m_capabilities = capabilities;
        if (m_active)
            applyCapabilities();
    }

private:
    void setInfo(NSString *key, id value)
    {
        if (value)
            m_info[key] = value;
        else
            [m_info removeObjectForKey:key];
    }

    // show() in the next pass of the event loop, unless something showed before
    void showLater()
    {
        if (m_showPending)
            return;
        m_showPending = true;
        const std::weak_ptr<bool> alive = m_alive;
        dispatch_async(dispatch_get_main_queue(), ^{
            if (alive.lock() && m_showPending)
                show();
        });
    }

    // Now Playing with what m_info holds
    void show()
    {
        m_showPending = false;
        if (!m_active)
            return;
        MPNowPlayingInfoCenter *center = MPNowPlayingInfoCenter.defaultCenter;
        center.nowPlayingInfo = m_info;
        center.playbackState = m_state;
        if (!m_log)
            return;
        NSDictionary<NSString *, id> *shown = center.nowPlayingInfo;
        const auto text = [shown](NSString *key) {
            NSString *value = shown[key];
            return value ? QString::fromNSString(value) : QStringLiteral("-");
        };
        const auto number = [shown](NSString *key) {
            NSNumber *value = shown[key];
            return value ? value.doubleValue : -1.0;
        };
        qInfo().noquote() << "MediaSession:"
                          << QStringLiteral("now playing: %1 / %2 / %3, duration %4 s, elapsed "
                                            "%5 s, rate %6, artwork %7, state %8")
                                     .arg(text(MPMediaItemPropertyTitle),
                                          text(MPMediaItemPropertyArtist),
                                          text(MPMediaItemPropertyAlbumTitle))
                                     .arg(number(MPMediaItemPropertyPlaybackDuration), 0, 'f', 1)
                                     .arg(number(MPNowPlayingInfoPropertyElapsedPlaybackTime), 0,
                                          'f', 2)
                                     .arg(number(MPNowPlayingInfoPropertyPlaybackRate), 0, 'f', 0)
                                     .arg(shown[MPMediaItemPropertyArtwork] ? "yes" : "no")
                                     .arg(stateName(center.playbackState));
    }

    static const char *stateName(MPNowPlayingPlaybackState state)
    {
        switch (state) {
        case MPNowPlayingPlaybackStatePlaying:
            return "playing";
        case MPNowPlayingPlaybackStatePaused:
            return "paused";
        case MPNowPlayingPlaybackStateStopped:
            return "stopped";
        default:
            return "other";
        }
    }

    // Play, pause, play-pause and stop are enabled while installed; next, previous and the
    // position slider keep their targets and are enabled as the capabilities say (a
    // command with a target that is not enabled shows dimmed).
    void installCommands()
    {
        MPRemoteCommandCenter *center = MPRemoteCommandCenter.sharedCommandCenter;
        addTarget(center.playCommand, Command::Play);
        addTarget(center.pauseCommand, Command::Pause);
        addTarget(center.togglePlayPauseCommand, Command::TogglePlayPause);
        addTarget(center.nextTrackCommand, Command::Next);
        addTarget(center.previousTrackCommand, Command::Previous);
        // the system's stop has no counterpart of its own: the app pauses
        addTarget(center.stopCommand, Command::Pause);
        addTarget(center.changePlaybackPositionCommand, Command::Seek);
        applyCapabilities();
    }

    void addTarget(MPRemoteCommand *remote, Command command)
    {
        const std::weak_ptr<bool> alive = m_alive;
        const auto handler = ^MPRemoteCommandHandlerStatus(MPRemoteCommandEvent *event) {
            __block bool taken = false;
            const auto deliver = ^{
                if (alive.lock())
                    taken = handle(command, event);
            };
            // The system calls on the main thread, which its documentation does not
            // promise; the hub is for the main thread only.
            if (NSThread.isMainThread)
                deliver();
            else
                dispatch_sync(dispatch_get_main_queue(), deliver);
            return taken ? MPRemoteCommandHandlerStatusSuccess
                         : MPRemoteCommandHandlerStatusCommandFailed;
        };
        remote.enabled = YES;
        [m_targets addObject:@[ remote, [remote addTargetWithHandler:handler] ]];
    }

    bool handle(Command command, MPRemoteCommandEvent *event)
    {
        qint64 position = 0;
        if (command == Command::Seek) {
            const NSTimeInterval seconds =
                    static_cast<MPChangePlaybackPositionCommandEvent *>(event).positionTime;
            if (!std::isfinite(seconds))
                return false;
            position = qRound64(qMax(seconds, 0.0) * 1000.0);
        }
        if (m_log) {
            // in the order of MediaSessionBackend::Command
            static const char *const names[] = { "play", "pause",    "toggle play/pause",
                                                 "next", "previous", "seek" };
            qInfo("MediaSession: remote command %s, position %lld ms", names[int(command)],
                  static_cast<long long>(position));
        }
        return this->command(command, position);
    }

    void applyCapabilities()
    {
        MPRemoteCommandCenter *center = MPRemoteCommandCenter.sharedCommandCenter;
        center.nextTrackCommand.enabled = m_capabilities.next;
        center.previousTrackCommand.enabled = m_capabilities.previous;
        center.changePlaybackPositionCommand.enabled = m_capabilities.seek;
    }

    void removeCommands()
    {
        for (NSArray *entry in m_targets) {
            MPRemoteCommand *remote = entry[0];
            [remote removeTarget:entry[1]];
            remote.enabled = NO;
        }
        [m_targets removeAllObjects];
    }

    NSMutableDictionary<NSString *, id> *m_info = nil; // what Now Playing shows
    NSMutableArray<NSArray *> *m_targets = nil; // a command and its target each
    MPNowPlayingPlaybackState m_state = MPNowPlayingPlaybackStateStopped;
    Capabilities m_capabilities;
    QUrl m_artwork; // the one m_info holds or is about to get
    int m_artworkGeneration = 0;
    std::shared_ptr<bool> m_alive; // blocks may run after this object is gone
    bool m_active = false;
    bool m_showPending = false;
    const bool m_log;
};

} // namespace

std::unique_ptr<MediaSessionBackend> createPlatformMediaSessionBackend()
{
    return std::make_unique<MacosMediaSessionBackend>();
}

} // namespace NativeExtras
