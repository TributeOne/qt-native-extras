// SPDX-License-Identifier: BSD-3-Clause
// iOS: the media session's backend. Now Playing, the remote commands and the audio session
// come from ios/MediaSessionController.swift; this file bridges them to the hub. Compiled
// with ARC (see CMakeLists.txt). All callbacks arrive on the main thread, which is also
// Qt's GUI thread.
#include "mediasessionbackend_p.h"

#include "audiosession.h"

#include <QDebug>
#include <QImage>

#import <UIKit/UIKit.h>
#import "NativeExtrasMedia-Swift.h"

namespace NativeExtras {

namespace {

UIImage *loadArtworkImage(const QUrl &url)
{
    const QImage image = MediaSessionBackend::loadArtwork(url);
    if (image.isNull())
        return nil;
    CGImageRef cg = image.toCGImage();
    if (!cg)
        return nil;
    UIImage *ui = [UIImage imageWithCGImage:cg];
    CGImageRelease(cg);
    return ui;
}

class IosMediaSessionBackend : public MediaSessionBackend
{
public:
    IosMediaSessionBackend()
    {
        using Command = MediaSessionBackend::Command;
        NEMediaSessionController *c = [[NEMediaSessionController alloc] init];
        // `this` lives until the application ends; the destructor takes the blocks away
        c.onCommand = ^BOOL(NEMediaSessionCommand command, double seconds) {
            switch (command) {
            case NEMediaSessionCommandPlay:
                return this->command(Command::Play);
            case NEMediaSessionCommandPause:
                return this->command(Command::Pause);
            case NEMediaSessionCommandTogglePlayPause:
                return this->command(Command::TogglePlayPause);
            case NEMediaSessionCommandNext:
                return this->command(Command::Next);
            case NEMediaSessionCommandPrevious:
                return this->command(Command::Previous);
            case NEMediaSessionCommandSeek:
                return this->command(Command::Seek, qRound64(seconds * 1000.0));
            }
            return NO;
        };
        c.onInterruptionBegan = ^{ interrupted(); };
        c.onInterruptionEnded = ^(BOOL shouldResume) { interruptionEnded(shouldResume); };
        c.onOutputDisconnected = ^{ outputDisconnected(); };
        c.appLeadsAudioSession = ^BOOL {
            return AudioSession::instance()->control() == AudioSession::Control::App;
        };
        c.onLog = ^(NSString *message) {
            qInfo().noquote() << "MediaSession:" << QString::fromNSString(message);
        };
        // log what Now Playing holds after each change
        c.logNowPlaying = qEnvironmentVariableIsSet("NATIVEEXTRAS_MEDIA_LOG");
        m_controller = c;
    }

    ~IosMediaSessionBackend() override
    {
        m_controller.onCommand = nil;
        m_controller.onInterruptionBegan = nil;
        m_controller.onInterruptionEnded = nil;
        m_controller.onOutputDisconnected = nil;
        m_controller.appLeadsAudioSession = nil;
        m_controller.onLog = nil;
        [m_controller stop];
    }

    void setActive(bool active) override
    {
        if (active) {
            [m_controller start];
        } else {
            [m_controller stop];
            m_artwork.clear();
        }
    }

    void setMetadata(const Metadata &metadata) override
    {
        [m_controller setMetadataWithTitle:metadata.title.toNSString()
                                    artist:metadata.artist.toNSString()
                                     album:metadata.album.toNSString()
                           durationSeconds:metadata.duration / 1000.0];
        if (metadata.artwork == m_artwork)
            return;
        m_artwork = metadata.artwork;
        if (m_artwork.isEmpty()) {
            [m_controller setArtwork:nil];
        } else {
            // decoded on the controller's queue, not on the main thread (QImage is
            // reentrant, resources are read-only)
            const QUrl url = m_artwork;
            [m_controller setArtwork:^UIImage * { return loadArtworkImage(url); }];
        }
    }

    void setPlayback(MediaSession::PlaybackState state, qint64 position) override
    {
        [m_controller setPlaybackWithPlaying:state == MediaSession::Playing
                              elapsedSeconds:position / 1000.0];
    }

    void setCapabilities(const Capabilities &capabilities) override
    {
        [m_controller setCommandsWithNext:capabilities.next
                                 previous:capabilities.previous
                                     seek:capabilities.seek];
    }

private:
    NEMediaSessionController *m_controller = nil;
    QUrl m_artwork; // the one the controller holds
};

} // namespace

std::unique_ptr<MediaSessionBackend> createPlatformMediaSessionBackend()
{
    return std::make_unique<IosMediaSessionBackend>();
}

} // namespace NativeExtras
