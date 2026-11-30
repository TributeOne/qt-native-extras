// SPDX-License-Identifier: BSD-3-Clause
// Android: the media session's backend. The system's media session, the media notification,
// the audio focus and the "becoming noisy" event come from
// android/MediaSessionController.java; this file bridges them to the hub. The Java classes
// come with the app's package: the app's CMake file adds them with
// nativeextras_add_android_classes(). Without them there is no backend.
#include "mediasessionbackend_p.h"

#include <QCoreApplication>
#include <QImage>
#include <QJniEnvironment>
#include <QJniObject>
#include <QLoggingCategory>
#include <QMutex>
#include <QThreadPool>

namespace NativeExtras {

namespace {

Q_LOGGING_CATEGORY(lcMediaSession, "nativeextras.media.session")

const char javaClass[] = "nativeextras/media/MediaSessionController";

// The system calls on Android's main thread, Qt's thread makes and deletes the backend:
// the mutex keeps the application alive while a call is handed over. The call itself runs
// later on Qt's thread, and does nothing once the backend is gone.
Q_CONSTINIT QBasicMutex receiverMutex;
MediaSessionBackend *receiver = nullptr; // read and written on Qt's thread, under the mutex

template<typename Function>
void post(Function function)
{
    const QMutexLocker locker(&receiverMutex);
    if (!receiver)
        return;
    QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [function] {
                if (MediaSessionBackend *backend = receiver)
                    function(backend);
            },
            Qt::QueuedConnection);
}

// the numbers of MediaSessionController.java
void command(JNIEnv *, jclass, jint command, jlong position)
{
    using Command = MediaSessionBackend::Command;
    post([command, position](MediaSessionBackend *backend) {
        switch (command) {
        case 0:
            backend->command(Command::Play);
            break;
        case 1:
            backend->command(Command::Pause);
            break;
        case 2:
            backend->command(Command::Next);
            break;
        case 3:
            backend->command(Command::Previous);
            break;
        case 4:
            backend->command(Command::Seek, position);
            break;
        }
    });
}

void interrupted(JNIEnv *, jclass)
{
    post([](MediaSessionBackend *backend) { backend->interrupted(); });
}

void interruptionEnded(JNIEnv *, jclass, jboolean shouldResume)
{
    post([shouldResume](MediaSessionBackend *backend) {
        backend->interruptionEnded(shouldResume);
    });
}

void outputDisconnected(JNIEnv *, jclass)
{
    post([](MediaSessionBackend *backend) { backend->outputDisconnected(); });
}

// once: whether the Java class is in the package, with its native methods bound
bool javaClassReady()
{
    static const bool ready = [] {
        QJniEnvironment env;
        const JNINativeMethod methods[] = {
            { "command", "(IJ)V", reinterpret_cast<void *>(command) },
            { "interrupted", "()V", reinterpret_cast<void *>(interrupted) },
            { "interruptionEnded", "(Z)V", reinterpret_cast<void *>(interruptionEnded) },
            { "outputDisconnected", "()V", reinterpret_cast<void *>(outputDisconnected) },
        };
        if (env.findClass(javaClass) && env.registerNativeMethods(javaClass, methods, 4))
            return true;
        env.checkAndClearExceptions();
        qCWarning(lcMediaSession, "The class %s is not in the app's package: MediaSession is "
                                  "not available. Call nativeextras_add_android_classes(<app "
                                  "target>) in CMake.",
                  javaClass);
        return false;
    }();
    return ready;
}

// The system copies the image to every process that shows it; cover images need no more.
constexpr int MaxArtworkSide = 1024;

// an android.graphics.Bitmap with the image's pixels; invalid if there is no image
QJniObject toBitmap(QImage image)
{
    if (image.isNull())
        return {};
    if (qMax(image.width(), image.height()) > MaxArtworkSide) {
        image = image.scaled(MaxArtworkSide, MaxArtworkSide, Qt::KeepAspectRatio,
                             Qt::SmoothTransformation);
    }
    // the byte order of Bitmap.Config.ARGB_8888 in memory, premultiplied as a Bitmap is
    image.convertTo(QImage::Format_RGBA8888_Premultiplied);
    const QJniObject config = QJniObject::getStaticObjectField(
            "android/graphics/Bitmap$Config", "ARGB_8888", "Landroid/graphics/Bitmap$Config;");
    QJniObject bitmap = QJniObject::callStaticObjectMethod(
            "android/graphics/Bitmap", "createBitmap",
            "(IILandroid/graphics/Bitmap$Config;)Landroid/graphics/Bitmap;",
            jint(image.width()), jint(image.height()), config.object());
    if (!bitmap.isValid() || image.bytesPerLine() != image.width() * 4)
        return {};
    QJniEnvironment env;
    jobject pixels = env->NewDirectByteBuffer(image.bits(), image.sizeInBytes());
    bitmap.callMethod<void>("copyPixelsFromBuffer", "(Ljava/nio/Buffer;)V", pixels);
    env->DeleteLocalRef(pixels);
    if (env.checkAndClearExceptions())
        return {};
    return bitmap;
}

class AndroidMediaSessionBackend : public MediaSessionBackend
{
public:
    AndroidMediaSessionBackend()
    {
        const QMutexLocker locker(&receiverMutex);
        receiver = this;
    }

    ~AndroidMediaSessionBackend() override
    {
        {
            const QMutexLocker locker(&receiverMutex);
            receiver = nullptr;
        }
        QJniObject::callStaticMethod<void>(javaClass, "stop", "()V");
    }

    void setActive(bool active) override
    {
        if (active) {
            QJniObject::callStaticMethod<void>(
                    javaClass, "start", "(Landroid/content/Context;)V",
                    QNativeInterface::QAndroidApplication::context().object());
        } else {
            QJniObject::callStaticMethod<void>(javaClass, "stop", "()V");
        }
        // a new session starts without an image
        m_artwork.clear();
    }

    void setMetadata(const Metadata &metadata) override
    {
        QJniObject::callStaticMethod<void>(
                javaClass, "setMetadata",
                "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;J)V",
                QJniObject::fromString(metadata.title).object(),
                QJniObject::fromString(metadata.artist).object(),
                QJniObject::fromString(metadata.album).object(), jlong(metadata.duration));
        if (metadata.artwork == m_artwork)
            return;
        m_artwork = metadata.artwork;
        // an image that is still being loaded for an earlier item must not arrive after
        // this one: the Java side drops what is not of the newest generation
        const int generation = ++m_artworkGeneration;
        QJniObject::callStaticMethod<void>(javaClass, "expectArtwork", "(I)V", jint(generation));
        if (m_artwork.isEmpty()) {
            sendArtwork({}, generation);
        } else {
            // decoded off the main thread (QImage is reentrant, resources are read-only)
            QThreadPool::globalInstance()->start([url = m_artwork, generation] {
                sendArtwork(toBitmap(loadArtwork(url)), generation);
            });
        }
    }

    void setPlayback(MediaSession::PlaybackState state, qint64 position) override
    {
        // the enumerators' values are the numbers MediaSessionController.java knows
        static_assert(MediaSession::Stopped == 0 && MediaSession::Playing == 1
                      && MediaSession::Paused == 2);
        QJniObject::callStaticMethod<void>(javaClass, "setPlayback", "(IJ)V", jint(state),
                                           jlong(position));
    }

    void setCapabilities(const Capabilities &capabilities) override
    {
        QJniObject::callStaticMethod<void>(javaClass, "setCommands", "(ZZZ)V",
                                           jboolean(capabilities.next),
                                           jboolean(capabilities.previous),
                                           jboolean(capabilities.seek));
    }

private:
    static void sendArtwork(const QJniObject &bitmap, int generation)
    {
        QJniObject::callStaticMethod<void>(javaClass, "setArtwork",
                                           "(Landroid/graphics/Bitmap;I)V", bitmap.object(),
                                           jint(generation));
    }

    QUrl m_artwork; // the one the Java side holds or is about to get
    int m_artworkGeneration = 0;
};

} // namespace

std::unique_ptr<MediaSessionBackend> createPlatformMediaSessionBackend()
{
    if (!javaClassReady())
        return nullptr;
    return std::make_unique<AndroidMediaSessionBackend>();
}

} // namespace NativeExtras
