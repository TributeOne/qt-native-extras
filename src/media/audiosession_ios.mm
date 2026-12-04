// SPDX-License-Identifier: BSD-3-Clause
// iOS: the app's audio session, AVAudioSession, which is safe from any thread. Compiled
// with ARC (see CMakeLists.txt).
#include "audiosession_p.h"

#import <AVFAudio/AVFAudio.h>
#import <Foundation/Foundation.h>

// Key-value observer of AVAudioSession's outputVolume. The system calls it on a thread of
// its choice.
@interface NEOutputVolumeObserver : NSObject
- (instancetype)initWithHandler:(std::function<void(double)>)handler;
@end

@implementation NEOutputVolumeObserver {
    std::function<void(double)> _handler;
}

- (instancetype)initWithHandler:(std::function<void(double)>)handler
{
    if ((self = [super init]))
        _handler = std::move(handler);
    return self;
}

- (void)observeValueForKeyPath:(NSString *)keyPath
                      ofObject:(id)object
                        change:(NSDictionary<NSKeyValueChangeKey, id> *)change
                       context:(void *)context
{
    Q_UNUSED(keyPath);
    Q_UNUSED(object);
    Q_UNUSED(context);
    NSNumber *volume = change[NSKeyValueChangeNewKey];
    if ([volume isKindOfClass:[NSNumber class]])
        _handler(volume.doubleValue);
}

@end

namespace NativeExtras::AudioSessionPlatform {

namespace {

AudioSession::Result result(BOOL ok, NSError *error)
{
    if (ok)
        return {};
    return { false, qint64(error.code), QString::fromNSString(error.localizedDescription) };
}

} // namespace

AudioSession::Result setCategory(AudioSession::Mixing mixing)
{
    const AVAudioSessionCategoryOptions options =
            mixing == AudioSession::Mixing::MixWithOthers ? AVAudioSessionCategoryOptionMixWithOthers
                                                          : 0;
    NSError *error = nil;
    const BOOL ok = [[AVAudioSession sharedInstance] setCategory:AVAudioSessionCategoryPlayback
                                                            mode:AVAudioSessionModeDefault
                                                         options:options
                                                           error:&error];
    return result(ok, error);
}

AudioSession::Result activate()
{
    NSError *error = nil;
    const BOOL ok = [[AVAudioSession sharedInstance] setActive:YES error:&error];
    return result(ok, error);
}

bool isOtherAudioPlaying()
{
    return [AVAudioSession sharedInstance].isOtherAudioPlaying;
}

std::optional<double> outputVolume()
{
    return double([AVAudioSession sharedInstance].outputVolume);
}

void observeMediaServicesReset(std::function<void()> handler)
{
    // the returned token is not kept: the observer stays for the life of the process
    [[NSNotificationCenter defaultCenter]
            addObserverForName:AVAudioSessionMediaServicesWereResetNotification
                        object:[AVAudioSession sharedInstance]
                         queue:nil
                    usingBlock:^(NSNotification *) { handler(); }];
}

void observeOutputVolume(std::function<void(double)> handler)
{
    // held for the life of the process, as the observation is
    static NEOutputVolumeObserver *observer = nil;
    observer = [[NEOutputVolumeObserver alloc] initWithHandler:std::move(handler)];
    // Initial: the volume at this moment arrives first
    [[AVAudioSession sharedInstance]
            addObserver:observer
             forKeyPath:@"outputVolume"
                options:NSKeyValueObservingOptionNew | NSKeyValueObservingOptionInitial
                context:nullptr];
}

} // namespace NativeExtras::AudioSessionPlatform
