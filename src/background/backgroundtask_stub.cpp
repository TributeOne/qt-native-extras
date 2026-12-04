// SPDX-License-Identifier: BSD-3-Clause
// Platforms where nothing suspends an app that left the foreground: a task is granted and
// never expires.
#include "backgroundtask.h"

#include <limits>

namespace NativeExtras {

bool BackgroundTask::platformBegin(const QString &)
{
    return true;
}

void BackgroundTask::platformEnd() { }

double BackgroundTask::remainingSeconds()
{
    return std::numeric_limits<double>::infinity();
}

} // namespace NativeExtras
