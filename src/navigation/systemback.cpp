// SPDX-License-Identifier: BSD-3-Clause
#include "systemback_p.h"

#include "pagenavigator.h"

#include <QGuiApplication>
#include <QKeyEvent>
#include <QQuickWindow>

namespace NativeExtras {

SystemBack *SystemBack::instance()
{
    static QPointer<SystemBack> instance;
    static bool created = false;
    // a child of the application object: gone with it, and not made again for the
    // navigators that outlive it
    if (!created && QCoreApplication::instance()) {
        created = true;
        instance = new SystemBack(QCoreApplication::instance());
    }
    return instance;
}

SystemBack::SystemBack(QObject *parent) : QObject(parent) { }

SystemBack::~SystemBack()
{
    if (m_enabled)
        setSystemBackCallbackEnabled(this, false);
    releaseSystemBackCallback();
}

void SystemBack::add(PageNavigator *navigator)
{
    m_navigators.append(navigator);
    // one made with a parent is in its window before it can hear of it (itemChange)
    if (const QQuickWindow *window = navigator->window())
        watch(window);
    update();
}

void SystemBack::remove(PageNavigator *navigator)
{
    m_navigators.removeOne(navigator);
    update();
}

// for the back key (see the header); installing again is harmless
void SystemBack::watch(const QQuickWindow *window)
{
    window->contentItem()->installEventFilter(this);
}

void SystemBack::update()
{
    const bool enabled = target() != nullptr;
    if (enabled == m_enabled)
        return;
    m_enabled = enabled;
    setSystemBackCallbackEnabled(this, enabled);
}

bool SystemBack::qualifies(const PageNavigator *navigator, const QQuickWindow *window) const
{
    // a navigator in a covered page is still visible: its frame keeps the page's layout
    return navigator->window() && (!window || navigator->window() == window)
            && navigator->isVisible() && navigator->isEnabled()
            && !PageNavigator::isOffstage(navigator) && navigator->canHandleSystemBack();
}

PageNavigator *SystemBack::target(const QQuickWindow *window) const
{
    const auto depthInTree = [](const QQuickItem *item) {
        int depth = 0;
        while ((item = item->parentItem()))
            ++depth;
        return depth;
    };
    const QWindow *focusWindow = QGuiApplication::focusWindow();
    PageNavigator *best = nullptr;
    bool bestFocus = false;
    int bestDepth = 0;
    for (PageNavigator *navigator : m_navigators) {
        if (!qualifies(navigator, window))
            continue;
        const bool focus = navigator->window() == focusWindow;
        const int depth = depthInTree(navigator);
        // >=: among equals the one created last
        if (!best || (focus != bestFocus ? focus : depth >= bestDepth)) {
            best = navigator;
            bestFocus = focus;
            bestDepth = depth;
        }
    }
    return best;
}

void SystemBack::started(qreal touchY, bool fromRightEdge)
{
    m_started = true;
    m_current = target();
    if (m_current)
        m_current->systemBackStarted(touchY, fromRightEdge);
}

void SystemBack::progressed(qreal progress, qreal touchY)
{
    if (m_current)
        m_current->systemBackProgressed(progress, touchY);
}

void SystemBack::cancelled()
{
    if (m_current)
        m_current->systemBackCancelled();
    m_started = false;
    m_current = nullptr;
}

void SystemBack::invoked()
{
    // The gesture's own target if one ran, and only if it still qualifies: its tab may have
    // been hidden meanwhile, and the back must not pop a page nobody sees.
    PageNavigator *navigator = m_started ? m_current.data() : target();
    m_started = false;
    m_current = nullptr;
    if (navigator && qualifies(navigator, nullptr))
        navigator->systemBackInvoked();
}

// Key events of a window's content item (see the header): Qt::Key_Back that nothing else
// accepted. The release pops, as the system acts when a back key goes up.
bool SystemBack::eventFilter(QObject *object, QEvent *event)
{
    if (event->type() != QEvent::KeyPress && event->type() != QEvent::KeyRelease)
        return false;
    const auto *key = static_cast<QKeyEvent *>(event);
    const auto *item = qobject_cast<QQuickItem *>(object);
    if (key->key() != Qt::Key_Back || !item)
        return false;
    // the system has dealt with this back itself (see the header)
    if (systemBackCallbackAvailable()) {
        event->accept();
        return true;
    }
    // Qt closes the window on the release if neither the release nor the last press before
    // it was accepted, and a key held down repeats the press: the whole key is taken with
    // its first press.
    if (event->type() == QEvent::KeyPress && !key->isAutoRepeat())
        m_keyTaken = target(item->window()) != nullptr;
    if (!m_keyTaken)
        return false;
    if (event->type() == QEvent::KeyRelease) {
        m_keyTaken = false;
        if (PageNavigator *navigator = target(item->window()))
            navigator->systemBackInvoked();
    }
    event->accept();
    return true;
}

} // namespace NativeExtras
