// SPDX-License-Identifier: BSD-3-Clause
// iOS: Qt's view forgets the elements it has built (accessiblerows_p.h). Compiled with ARC
// (see CMakeLists.txt).
#include "accessiblerows_p.h"

#include "accessibleplugin_p.h"

#include <QQuickWindow>

namespace NativeExtras::AccessibleRows {

void forgetElements(QQuickWindow *window)
{
    if (window && window->handle())
        clearAccessibleCache(reinterpret_cast<void *>(window->winId()));
}

} // namespace NativeExtras::AccessibleRows
