// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Private: the system's way to go back (Android's back gesture, button and key) for the
// PageNavigators of the app.
//
// Every PageNavigator registers here. A system back goes to one of them, the target: a
// navigator that is in a window, visible and enabled (both as the user sees it, so with
// its parents) and has a page to pop. If there are several: one in the window that has the
// focus before one elsewhere, then the one deepest in the item tree (a navigator inside
// another one's page), then the one created last.
//
// A back reaches this class on two ways:
// - from the platform (systemback_android.cpp; nothing elsewhere, systemback_stub.cpp), as
//   started(), progressed(), cancelled() and invoked(). The platform listens only while a
//   target exists (setSystemBackCallbackEnabled), so that the system keeps the gesture
//   for itself otherwise (on Android: its own preview of leaving the app).
// - as the key Qt::Key_Back, where the platform has no callbacks for this app
//   (systemBackCallbackAvailable): Qt for Android's way. The key is taken only after
//   everything else in the window had its chance: this class filters the events of the
//   window's content item, where a key arrives last, after the item with the focus and
//   all its parents (an open popup, a Keys.onBackPressed handler, a text field). Without
//   a target the key stays unaccepted and Qt closes the window as it always did.
//   Where the platform has the callbacks, a back key or button still reaches Qt as a key
//   (Android 16 passes it on after it called the callback). The system has dealt with
//   that back already, with a target through the callback and without one by leaving the
//   app, so the key is taken and does nothing: no second pop, no closed window.

#include <QList>
#include <QObject>
#include <QPointer>

QT_BEGIN_NAMESPACE
class QQuickWindow;
QT_END_NAMESPACE

namespace NativeExtras {

class PageNavigator;

class SystemBack : public QObject
{
    Q_OBJECT

public:
    // lives as long as the application object; null before and after
    static SystemBack *instance();

    void add(PageNavigator *navigator);
    void remove(PageNavigator *navigator);
    const QList<PageNavigator *> &navigators() const { return m_navigators; }
    // a navigator is in this window now
    void watch(const QQuickWindow *window);
    // a navigator began or stopped to qualify as a target
    void update();

    // the navigator a back goes to now, in any window or in `window` only
    PageNavigator *target(const QQuickWindow *window = nullptr) const;

    // The system's back, on Qt's thread. A gesture with a preview is started(), any number
    // of progressed() with the progress from 0 to 1, then cancelled() or invoked(); the
    // system decides which. A back without a preview is invoked() alone, or started() and
    // invoked() without progress. touchY: where the finger is, in the system's own unit
    // (Android: physical pixels, which is what Flutter's predictive back transition gets
    // too); fromRightEdge: the gesture began at the screen's right edge.
    void started(qreal touchY = 0, bool fromRightEdge = false);
    void progressed(qreal progress, qreal touchY = 0);
    void cancelled();
    void invoked();

protected:
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    explicit SystemBack(QObject *parent);
    ~SystemBack() override;

    bool qualifies(const PageNavigator *navigator, const QQuickWindow *window) const;

    QList<PageNavigator *> m_navigators; // in the order of their creation
    QPointer<PageNavigator> m_current;   // the target of the gesture that runs
    bool m_started = false;
    bool m_enabled = false;              // what the platform was told last
    bool m_keyTaken = false;             // the back key that is held down was taken here
};

// The platform's part, called on Qt's thread. Whether the system reports its back to
// this app through callbacks (for the whole run of the app); if so the platform calls
// `receiver` while enabled, on Qt's thread too (started() and so on), and not after the
// release.
bool systemBackCallbackAvailable();
void setSystemBackCallbackEnabled(SystemBack *receiver, bool enabled);
void releaseSystemBackCallback();

} // namespace NativeExtras
