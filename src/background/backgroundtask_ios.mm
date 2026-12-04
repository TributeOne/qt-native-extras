// SPDX-License-Identifier: BSD-3-Clause
// iOS: UIApplication's background task. Compiled with ARC (see CMakeLists.txt). UIKit
// calls the expiration handler on the main thread, which is also Qt's GUI thread.
#include "backgroundtask.h"

#include <QPointer>

#include <cfloat>
#include <limits>

#import <UIKit/UIKit.h>

namespace NativeExtras {

bool BackgroundTask::platformBegin(const QString &name)
{
    // the handler may outlive the task: the system keeps it until the task is ended
    const QPointer<BackgroundTask> guard(this);
    const UIBackgroundTaskIdentifier identifier = [UIApplication.sharedApplication
            beginBackgroundTaskWithName:name.isEmpty() ? nil : name.toNSString()
                      expirationHandler:^{
                          if (guard)
                              guard->expire();
                      }];
    if (identifier == UIBackgroundTaskInvalid)
        return false;
    m_identifier = identifier;
    return true;
}

void BackgroundTask::platformEnd()
{
    [UIApplication.sharedApplication endBackgroundTask:m_identifier];
    m_identifier = 0;
}

double BackgroundTask::remainingSeconds()
{
    // in the foreground UIKit answers the largest double
    const NSTimeInterval remaining = UIApplication.sharedApplication.backgroundTimeRemaining;
    return remaining >= DBL_MAX ? std::numeric_limits<double>::infinity() : remaining;
}

} // namespace NativeExtras
