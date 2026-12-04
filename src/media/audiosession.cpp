// SPDX-License-Identifier: BSD-3-Clause
#include "audiosession.h"

#include "audiosession_p.h"

#include <QCoreApplication>
#include <QMetaMethod>
#include <QThread>

namespace NativeExtras {

AudioSession *AudioSession::instance()
{
    // Never destroyed: the platform's observers call into it from other threads until the
    // process ends.
    static AudioSession *const session = [] {
        auto *created = new AudioSession;
        // the first caller may be any thread; the signals belong to the application's
        if (auto *app = QCoreApplication::instance(); app && app->thread() != created->thread())
            created->moveToThread(app->thread());
        return created;
    }();
    return session;
}

AudioSession::AudioSession()
{
    AudioSessionPlatform::observeMediaServicesReset([this] {
        QMetaObject::invokeMethod(this, &AudioSession::mediaServicesReset, Qt::QueuedConnection);
    });
}

AudioSession::Result AudioSession::setCategory(Mixing mixing)
{
    return AudioSessionPlatform::setCategory(mixing);
}

AudioSession::Result AudioSession::activate()
{
    return AudioSessionPlatform::activate();
}

bool AudioSession::isOtherAudioPlaying() const
{
    return AudioSessionPlatform::isOtherAudioPlaying();
}

std::optional<double> AudioSession::outputVolume() const
{
    return AudioSessionPlatform::outputVolume();
}

void AudioSession::connectNotify(const QMetaMethod &signal)
{
    if (signal != QMetaMethod::fromSignal(&AudioSession::outputVolumeChanged))
        return;
    std::call_once(m_volumeObserved, [this] {
        AudioSessionPlatform::observeOutputVolume([this](double volume) {
            QMetaObject::invokeMethod(
                    this, [this, volume] { emit outputVolumeChanged(volume); },
                    Qt::QueuedConnection);
        });
    });
}

} // namespace NativeExtras
