// SPDX-License-Identifier: BSD-3-Clause
#include "systemback_p.h"

#include <QCoreApplication>
#include <QJniEnvironment>
#include <QJniObject>
#include <QLoggingCategory>
#include <QMutex>

// The system's back callbacks, through android/SystemBackCallback.java (which says when
// the system has them). The Java class comes with the app's package: the app's CMake file
// adds it with nativeextras_add_android_classes(). Without the class there is nothing to
// listen to, and the back key through Qt is all there is.

namespace NativeExtras {

namespace {

Q_LOGGING_CATEGORY(lcSystemBack, "nativeextras.navigation.systemback")

const char javaClass[] = "nativeextras/navigation/SystemBackCallback";

// The system calls on Android's main thread, Qt's thread makes and deletes the receiver:
// the mutex keeps it alive while a call is handed over. The call itself runs later on
// Qt's thread, and not at all once the receiver is gone (a queued call dies with it).
Q_CONSTINIT QBasicMutex receiverMutex;
SystemBack *receiver = nullptr;

template<typename Function>
void post(Function function)
{
    const QMutexLocker locker(&receiverMutex);
    if (SystemBack *back = receiver)
        QMetaObject::invokeMethod(back, [back, function] { function(back); }, Qt::QueuedConnection);
}

void started(JNIEnv *, jclass, jfloat touchY, jboolean fromRightEdge)
{
    post([touchY, fromRightEdge](SystemBack *back) { back->started(touchY, fromRightEdge); });
}

void progressed(JNIEnv *, jclass, jfloat progress, jfloat touchY)
{
    post([progress, touchY](SystemBack *back) { back->progressed(progress, touchY); });
}

void cancelled(JNIEnv *, jclass)
{
    post([](SystemBack *back) { back->cancelled(); });
}

void invoked(JNIEnv *, jclass)
{
    post([](SystemBack *back) { back->invoked(); });
}

// once: whether the Java class is in the package, with its native methods bound
bool javaClassReady()
{
    static const bool ready = [] {
        QJniEnvironment env;
        const JNINativeMethod methods[] = {
            { "started", "(FZ)V", reinterpret_cast<void *>(started) },
            { "progressed", "(FF)V", reinterpret_cast<void *>(progressed) },
            { "cancelled", "()V", reinterpret_cast<void *>(cancelled) },
            { "invoked", "()V", reinterpret_cast<void *>(invoked) },
        };
        if (env.findClass(javaClass) && env.registerNativeMethods(javaClass, methods, 4))
            return true;
        env.checkAndClearExceptions();
        qCInfo(lcSystemBack, "The class %s is not in the app's package: the system's back "
                             "arrives as the back key only, without the preview of the gesture. "
                             "Call nativeextras_add_android_classes(<app target>) in CMake.",
               javaClass);
        return false;
    }();
    return ready;
}

} // namespace

bool systemBackCallbackAvailable()
{
    using QNativeInterface::QAndroidApplication;
    // a service has no back
    static const bool available = QAndroidApplication::isActivityContext() && javaClassReady()
            && QJniObject::callStaticMethod<jboolean>(javaClass, "available",
                                                      "(Landroid/app/Activity;)Z",
                                                      QAndroidApplication::context().object());
    return available;
}

void setSystemBackCallbackEnabled(SystemBack *back, bool enabled)
{
    using QNativeInterface::QAndroidApplication;
    if (!systemBackCallbackAvailable())
        return;
    {
        const QMutexLocker locker(&receiverMutex);
        receiver = back;
    }
    QJniObject::callStaticMethod<void>(javaClass, "setEnabled", "(Landroid/app/Activity;Z)V",
                                       QAndroidApplication::context().object(),
                                       jboolean(enabled));
}

void releaseSystemBackCallback()
{
    const QMutexLocker locker(&receiverMutex);
    receiver = nullptr;
}

} // namespace NativeExtras
