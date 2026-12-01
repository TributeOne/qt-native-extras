// SPDX-License-Identifier: BSD-3-Clause
// iOS and macOS: the tones are bundle files (tone<n>.wav, see CMakeLists.txt), played with
// AVAudioPlayer. Compiled with ARC. The audio session of iOS is not touched here: the Media
// page's MediaSession sets its category and activates it. macOS has none.
#include "toneplayer.h"

#import <AVFoundation/AVFoundation.h>

@interface NEGalleryToneEnd : NSObject <AVAudioPlayerDelegate>
@property (nonatomic, copy) void (^finished)(void);
@end

@implementation NEGalleryToneEnd
- (void)audioPlayerDidFinishPlaying:(AVAudioPlayer *)player successfully:(BOOL)flag
{
    // the delegate's thread is AVFoundation's choice
    void (^finished)(void) = self.finished;
    if (finished)
        dispatch_async(dispatch_get_main_queue(), finished);
}
@end

namespace {

class AudioOutput : public TonePlayer::Output
{
public:
    AudioOutput() : m_alive(std::make_shared<bool>(true))
    {
        m_end = [[NEGalleryToneEnd alloc] init];
        // the block may run after this object is gone
        std::weak_ptr<bool> alive = m_alive;
        m_end.finished = ^{
            if (alive.lock() && ended)
                ended();
        };
    }
    ~AudioOutput() override
    {
        m_player.delegate = nil;
        [m_player stop];
    }

    bool load(int tone) override
    {
        m_player.delegate = nil;
        [m_player stop];
        m_player = nil;
        NSString *name = [NSString stringWithFormat:@"tone%d", tone];
        NSURL *url = [NSBundle.mainBundle URLForResource:name withExtension:@"wav"];
        if (!url) {
            qWarning("TonePlayer: no bundle file tone%d.wav", tone);
            return false;
        }
        NSError *error = nil;
        m_player = [[AVAudioPlayer alloc] initWithContentsOfURL:url error:&error];
        if (!m_player) {
            qWarning("TonePlayer: cannot open tone%d.wav: %s", tone,
                     error.localizedDescription.UTF8String);
            return false;
        }
        m_player.delegate = m_end;
        [m_player prepareToPlay];
        return true;
    }
    qint64 duration() const override { return qRound64(m_player.duration * 1000.0); }
    qint64 position() const override { return qRound64(m_player.currentTime * 1000.0); }
    void seek(qint64 position) override { m_player.currentTime = position / 1000.0; }
    void play() override
    {
        if (![m_player play])
            qWarning("TonePlayer: the player did not start");
    }
    void pause() override { [m_player pause]; }
    bool isAudible() const override { return true; }

private:
    AVAudioPlayer *m_player = nil;
    NEGalleryToneEnd *m_end = nil;
    std::shared_ptr<bool> m_alive;
};

} // namespace

std::unique_ptr<TonePlayer::Output> TonePlayer::createOutput()
{
    return std::make_unique<AudioOutput>();
}
