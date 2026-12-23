// SPDX-License-Identifier: BSD-3-Clause
// iOS: HostedContent's window as a child window of a view of a native container. Compiled
// with ARC (see CMakeLists.txt).
//
// Where Qt's view has to lie. Qt's iOS plugin takes a window's geometry from its view's frame
// in the superview (QUIView layoutSubviews, Qt 6.11 quiview.mm:206-221), and the screen
// rectangles it gives assistive technology are an item's place in its window plus that
// geometry plus the geometry of the window's parents (QWindow::mapToGlobal). A foreign
// window's geometry is its view's frame when the QWindow was made (qioswindow.mm:63-64) and
// cannot be corrected through QWindow without moving the view (QIOSWindow::setGeometry sets
// the frame). So the host view has to cover the screen from (0, 0), and the container holds
// Qt's view, a direct subview of it, in its place: the frame of Qt's view is then its place
// on the screen, and what Qt reports from it is right. In a host view that is itself the
// box, every rectangle would be relative to the box.
#include "hostedcontent_p.h"

#import <UIKit/UIKit.h>

namespace NativeExtras {

namespace {

UIView *viewOf(QWindow *window)
{
    return window && window->handle() ? (__bridge UIView *)reinterpret_cast<void *>(window->winId())
                                      : nil;
}

} // namespace

bool HostedContent::showIn(WId hostView)
{
    if (!m_window || m_host)
        return false;
    m_host = QWindow::fromWinId(hostView);
    if (!m_host)
        return false;
    m_window->setParent(m_host);
    m_window->show();
    // The layer is not opaque by the window's alpha channel (Qt sets that with its swap
    // chain); the view says the same
    UIView *view = viewOf(m_window);
    view.opaque = NO;
    view.backgroundColor = UIColor.clearColor;
    m_reported = QPointF::fromCGPoint(view.frame.origin);
    return true;
}

// A move without a new size does not reach Qt's view (quiview.mm:208-212): its next layout
// reports the frame, the window's place on the screen.
void HostedContent::hostLaidOut()
{
    UIView *view = viewOf(m_window);
    if (!view)
        return;
    const QPointF origin = QPointF::fromCGPoint(view.frame.origin);
    if (origin != m_reported) {
        m_reported = origin;
        [view setNeedsLayout];
    }
}

} // namespace NativeExtras
