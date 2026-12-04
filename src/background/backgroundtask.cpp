// SPDX-License-Identifier: BSD-3-Clause
#include "backgroundtask.h"

#include <QTimer>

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
    ++m_generation;
    emit activeChanged();
    return true;
}

void BackgroundTask::setExpiryGrace(int milliseconds)
{
    milliseconds = qMax(0, milliseconds);
    if (m_expiryGrace == milliseconds)
        return;
    m_expiryGrace = milliseconds;
    emit expiryGraceChanged();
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
    const int generation = m_generation;
    emit expired();
    // a receiver may have ended the task, and begun another one
    if (!m_active || m_generation != generation)
        return;
    if (m_expiryGrace <= 0) {
        end();
        return;
    }
    // the app runs on while the task is open, so the timer fires in the background too
    QTimer::singleShot(m_expiryGrace, this, [this, generation] {
        if (m_active && m_generation == generation)
            end();
    });
}

} // namespace NativeExtras
