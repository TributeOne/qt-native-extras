// SPDX-License-Identifier: BSD-3-Clause
#include "systembars_p.h"

#include <QCoreApplication>
#include <QJniObject>
#include <QOperatingSystemVersion>

namespace NativeExtras {

void setStatusBarForegroundLight(bool light)
{
    using QNativeInterface::QAndroidApplication;
    if (!QAndroidApplication::isActivityContext())
        return;
    // window and view calls belong to Android's main thread, which is not Qt's
    QAndroidApplication::runOnAndroidMainThread([light] {
        const QJniObject activity = QAndroidApplication::context();
        const QJniObject window =
                activity.callObjectMethod("getWindow", "()Landroid/view/Window;");
        if (!window.isValid())
            return;
        if (QAndroidApplication::sdkVersion() >= 30) {
            const QJniObject controller = window.callObjectMethod(
                    "getInsetsController", "()Landroid/view/WindowInsetsController;");
            // WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS: a light bar, dark icons
            const jint lightStatusBars = 8;
            if (controller.isValid()) {
                controller.callMethod<void>("setSystemBarsAppearance", "(II)V",
                                            light ? 0 : lightStatusBars, lightStatusBars);
            }
        } else {
            const QJniObject view =
                    window.callObjectMethod("getDecorView", "()Landroid/view/View;");
            // View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR, the same before Android 11
            const jint lightStatusBar = 0x2000;
            if (view.isValid()) {
                const jint flags = view.callMethod<jint>("getSystemUiVisibility", "()I");
                view.callMethod<void>("setSystemUiVisibility", "(I)V",
                                      light ? flags & ~lightStatusBar : flags | lightStatusBar);
            }
        }
    });
}

} // namespace NativeExtras
