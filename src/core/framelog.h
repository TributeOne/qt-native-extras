// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QObject>
#include <QQuickWindow>
#include <QString>
#include <QtQml/qqmlregistration.h>

namespace NativeExtras {

class FrameLogTracker;

// Frame interval measurement per episode: a run of presented frames without a gap of more
// than 50 ms. A Qt Quick app renders nothing while idle, so a frames-per-second window
// mixes a 500 ms push with idle time; an episode measures only the frames that ran.
//
// It measures one window, `window`. The modules say what is running (note()), so an
// episode is logged with its activities.
//
// Source: QQuickWindow::frameSwapped, connected directly, so on the threaded render loop
// the time stamp is taken on the render thread right after the frame was handed to the
// swap chain (Metal: the command buffer with presentDrawable committed). That is the last
// point Qt sees of a frame, the closest to what reaches the screen; afterRendering comes
// before the swap, and FrameClock ticks only while a fling or a transition subscribes (not
// for drags), and at the animation step, not at presentation.
//
// At the end of each episode (while `logging` is on) one line:
//   frames: [route] <activities> n=.. dur=..ms fps=.. median=..ms p95=..ms max=..ms
//           slow(>12ms)=.. [part=..] [link=..ms]
// fps = (n - 1) / dur (n frames, n - 1 intervals); activities are what ran during it
// (note()), joined with "+", or "other". Episodes with push, pop, backswipe or settle are
// tagged "[route]". link (iOS, only after NativeExtras::setHighRefreshRateEnabled(true),
// which is what knows the display links; refreshrate.h): median period of the CADisplayLink
// that fired last, read at each frame, i.e. the rate iOS granted Qt's display link at that
// moment.
// A second line per episode gives the phases of its frames (median/p95/max in ms):
//   phases: [route] <activities> sync=.. render=.. swap=.. begin=.. polish=.. [mainLate=..]
// sync: beforeSynchronizing to afterSynchronizing (the GUI thread waits meanwhile); render:
// beforeRendering to afterRendering (recording and submitting the frame); swap:
// afterRendering to frameSwapped (endFrame: commit and present); begin: beforeFrameBegin to
// the frame's next step (beginFrame, on Metal mostly waiting for a free drawable, i.e. for
// the GPU and the compositor); polish: afterAnimating (GUI thread) to beforeSynchronizing
// (polish and the hand-over to the render thread). mainLate (iOS, under the same condition
// as link): how long after the display link's vsync time stamp the GUI (= main) thread got
// to advance Qt's animations, i.e. main thread time spent elsewhere first (UIKit, Core
// Animation commits, Qt events).
// An episode longer than 2 s (a long scroll) is logged in parts, each line with part=<k>,
// the last one with part=<k> (end), so that an app ended by a signal, which logs nothing,
// loses at most the last part.
// `fps` is the same value for the last episode, or for the running one (updated every
// 250 ms). Episodes of fewer than 3 frames are ignored (a label that shows `fps` renders
// one frame of its own after an episode).
class FrameLog : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QQuickWindow *window READ window WRITE setWindow NOTIFY windowChanged)
    // log lines on/off; starts on when the app was started with --frame-log or the
    // environment variable NATIVEEXTRAS_FRAME_LOG is set (fps is measured either way)
    Q_PROPERTY(bool logging READ logging WRITE setLogging NOTIFY loggingChanged)
    Q_PROPERTY(int fps READ fps NOTIFY fpsChanged)

public:
    enum Activity {
        Drag = 1 << 0,
        Fling = 1 << 1,
        Push = 1 << 2,
        Pop = 1 << 3,
        BackSwipe = 1 << 4,
        Settle = 1 << 5,
    };

    explicit FrameLog(QObject *parent = nullptr);
    ~FrameLog() override;

    // what is running now; called by PlatformScroller and PageNavigator per step
    static void note(Activity activity);
    // Time from a page change request to its first moving frame, which the episodes leave
    // out (an episode starts with its first frame): QML calls navStart where the request
    // begins (e.g. before loading what the new page shows), the navigator navCall when it
    // pushes or pops and navLayout each time it writes its top page's x. The window's first
    // frame synced after that x moved logs (while `logging`) one line:
    //   nav: <what> request->call=..ms call->moved=..ms moved->swapped=..ms total=..ms
    // request->call: main thread work before the push; call->moved: until
    // the route's ticker moved the page (creating the page, then the ticker starts in the
    // frame after the call and moves it in the one after that); moved->swapped: that
    // frame's sync, render and swap.
    Q_INVOKABLE void navStart(const QString &what);
    static void navCall(const void *navigator);
    static void navLayout(const void *navigator, double x);

    QQuickWindow *window() const;
    void setWindow(QQuickWindow *window);
    int fps() const { return m_fps; }

    bool logging() const { return m_logging; }
    void setLogging(bool logging);

signals:
    void windowChanged();
    void loggingChanged();
    void fpsChanged();

private:
    friend class FrameLogTracker;
    void reportFps(int fps);

    FrameLogTracker *m_tracker = nullptr;
    bool m_logging = false;
    int m_fps = 0;
};

} // namespace NativeExtras
