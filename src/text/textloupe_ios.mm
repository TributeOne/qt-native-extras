// SPDX-License-Identifier: BSD-3-Clause
// iOS: TextLoupe's backend, UITextLoupeSession (iOS 17), the system's loupe for views that draw
// their own text. Compiled with ARC (see CMakeLists.txt). UIKit API as declared in the iOS 26.2
// SDK (UITextLoupeSession.h): beginLoupeSessionAtPoint:fromSelectionWidgetView:inView:, then
// moveToPoint:withCaretRect:trackingCaret:, then invalidate. The loupe magnifies Qt's view, in
// whose coordinates (Qt's scene coordinates, in points) every position is given. There is no
// selection widget of UIKit to start the animation from: Qt draws the handles.
#include "textloupe_p.h"

#include <QQuickItem>
#include <QQuickWindow>

#import <UIKit/UIKit.h>

namespace NativeExtras {

namespace {

CGRect caretOf(QRectF caret)
{
    return caret.isEmpty() ? CGRectNull : caret.toCGRect();
}

class IosTextLoupeBackend : public TextLoupeBackend
{
public:
    ~IosTextLoupeBackend() override { end(); }

    bool begin(QQuickItem *item, QPointF point, QRectF caret, bool tracksCaret) override
    {
        QQuickWindow *window = item ? item->window() : nullptr;
        UIView *view = window && window->handle()
                ? (__bridge UIView *)reinterpret_cast<void *>(window->winId())
                : nil;
        if (!view || !view.window)
            return false;
        // nil when the system finds a loupe inappropriate now
        m_session = [UITextLoupeSession beginLoupeSessionAtPoint:point.toCGPoint()
                                         fromSelectionWidgetView:nil
                                                          inView:view];
        if (!m_session)
            return false;
        [m_session moveToPoint:point.toCGPoint()
                 withCaretRect:caretOf(caret)
                 trackingCaret:tracksCaret ? YES : NO];
        return true;
    }

    void move(QPointF point, QRectF caret, bool tracksCaret) override
    {
        [m_session moveToPoint:point.toCGPoint()
                 withCaretRect:caretOf(caret)
                 trackingCaret:tracksCaret ? YES : NO];
    }

    void end() override
    {
        [m_session invalidate];
        m_session = nil;
    }

private:
    UITextLoupeSession *m_session = nil;
};

} // namespace

// UITextLoupeSession came with iOS 17, the deployment target of the toolkit's iOS code
// (nativeextras_ios_backend)
bool platformTextLoupeAvailable()
{
    return true;
}

std::unique_ptr<TextLoupeBackend> createPlatformTextLoupeBackend()
{
    return std::make_unique<IosTextLoupeBackend>();
}

} // namespace NativeExtras
