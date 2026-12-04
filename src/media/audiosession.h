// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QObject>
#include <QString>

#include <atomic>
#include <mutex>
#include <optional>

namespace NativeExtras {

// The app's audio session, for an app whose own audio engine decides when the session has
// to be active and needs the system's answer before it starts its output. One per process.
// See docs/media.md.
//
// By default the module leads the session: an active MediaSession sets the category and
// activates on each change to Playing, without telling the app the result. With
// setControl(Control::App) the app leads: MediaSession leaves the category and the
// activation alone, and everything else of it works as before.
//
// iOS: AVAudioSession. Everywhere else there is no audio session: setCategory() and
// activate() answer ok and do nothing, isOtherAudioPlaying() is false and outputVolume()
// has no value.
//
// Every function may be called from any thread. setCategory() and activate() block their
// caller until the system has answered (an activation takes tens of milliseconds, the
// first one more). The signals are emitted on the thread of the application object.
class AudioSession : public QObject
{
    Q_OBJECT

public:
    enum class Control {
        Module, // an active MediaSession sets the category and activates
        App // the app calls setCategory() and activate()
    };
    // whether other apps' audio stops when the session becomes active
    enum class Mixing { Exclusive, MixWithOthers };

    struct Result
    {
        bool ok = true;
        // the system's error code as it is (the NSError's code on iOS); 0 when ok
        qint64 code = 0;
        // the system's description of the error; empty when ok
        QString text;
    };

    static AudioSession *instance();

    Control control() const { return m_control.load(); }
    // Set it before the first MediaSession becomes active; a category the module has set
    // by then stays until the app sets its own.
    void setControl(Control control) { m_control.store(control); }

    // The playback category with the given mixing. Does not activate.
    Result setCategory(Mixing mixing);
    Result activate();
    bool isOtherAudioPlaying() const;

    // The system's output volume, 0 to 1. No value where the system has none to read. On
    // iOS the system keeps the value up to date only while the audio session is active;
    // what is read before may be out of date, and nothing tells the two apart.
    std::optional<double> outputVolume() const;

signals:
    // The system's media services were reset: the category is gone and the session is
    // inactive. An app that leads sets its category again and activates anew.
    void mediaServicesReset();
    // The output volume changed (hardware buttons, Control Center). Observing starts when
    // the first receiver connects; the volume at that moment arrives as a first signal, so
    // nothing is lost between a read and the first change. On iOS changes arrive only
    // while the audio session is active.
    void outputVolumeChanged(double volume);

protected:
    void connectNotify(const QMetaMethod &signal) override;

private:
    AudioSession();

    std::atomic<Control> m_control { Control::Module };
    std::once_flag m_volumeObserved;
};

} // namespace NativeExtras
