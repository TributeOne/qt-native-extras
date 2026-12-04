// SPDX-License-Identifier: BSD-3-Clause
#include "backgroundtask.h"

namespace NativeExtras {

BackgroundTask::BackgroundTask(QObject *parent)
    : QObject(parent)
{
}

BackgroundTask::~BackgroundTask()
{
    if (m_active)
        platformEnd();
}

bool BackgroundTask::begin(const QString &name)
{
    if (m_active)
        return true;
    if (!platformBegin(name))
        return false;
    m_active = true;
    emit activeChanged();
    return true;
}

void BackgroundTask::end()
{
    if (!m_active)
        return;
    platformEnd();
    m_active = false;
    emit activeChanged();
}

void BackgroundTask::expire()
{
    if (!m_active)
        return;
    emit expired();
    end();
}

} // namespace NativeExtras
