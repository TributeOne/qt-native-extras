// SPDX-License-Identifier: BSD-3-Clause
// iOS and macOS part of the interactive render thread (renderthread.h, decision 0046).
#include "renderthread_p.h"

#include <QThread>

#include <pthread/qos.h>

namespace NativeExtras {

// Qt 6.11 maps High to QOS_CLASS_USER_INTERACTIVE (QThreadPrivate::nativeQualityOfServiceClass,
// qtbase src/corelib/thread/qthread_unix.cpp) and sets it with pthread_set_qos_class_self_np()
// when called on the running thread itself. It also keeps the level and passes it to the
// thread's attributes if the same QThread object is started again.
RenderThreadRaiser::Raise platformRaise()
{
    return [] { QThread::currentThread()->setServiceLevel(QThread::QualityOfService::High); };
}

int currentThreadClass() { return int(qos_class_self()); }

} // namespace NativeExtras
