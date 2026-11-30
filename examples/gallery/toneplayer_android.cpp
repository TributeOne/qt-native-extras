// SPDX-License-Identifier: BSD-3-Clause
// Android: the tones are Qt resources (:/audio/tone<n>.wav, see CMakeLists.txt), played
// with android.media.MediaPlayer. The player reads files, not resources, so a tone is
// copied to the app's cache directory first. The audio focus is not touched here: the
// Media page's MediaSession asks for it.
#include "toneplayer.h"

#include <QDir>
#include <QFile>
#include <QJniEnvironment>
#include <QJniObject>
#include <QStandardPaths>

namespace {

class AudioOutput : public TonePlayer::Output
{
public:
    AudioOutput()
    {
        // MediaPlayer reports its end to a thread with a Looper, which Qt's thread is
        // not: ask while it plays
        m_endTimer.setInterval(50);
        QObject::connect(&m_endTimer, &QTimer::timeout, &m_endTimer, [this] {
            if (m_player.isValid() && !m_player.callMethod<jboolean>("isPlaying")) {
                m_endTimer.stop();
                if (ended)
                    ended();
            }
        });
    }
    ~AudioOutput() override { release(); }

    bool load(int tone) override
    {
        release();
        const QString name = QStringLiteral("tone%1.wav").arg(tone);
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
        const QString path = dir + u'/' + name;
        if (!QFile::exists(path)) {
            QDir().mkpath(dir);
            if (!QFile::copy(QStringLiteral(":/audio/") + name, path)) {
                qWarning("TonePlayer: no resource :/audio/%s", qPrintable(name));
                return false;
            }
        }
        QJniObject player("android/media/MediaPlayer");
        // media, so that the system treats it as what the audio focus was asked for
        const QJniObject attributes =
                QJniObject("android/media/AudioAttributes$Builder")
                        .callObjectMethod("setUsage", "(I)Landroid/media/AudioAttributes$Builder;",
                                          jint(1)) // USAGE_MEDIA
                        .callObjectMethod("setContentType",
                                          "(I)Landroid/media/AudioAttributes$Builder;",
                                          jint(2)) // CONTENT_TYPE_MUSIC
                        .callObjectMethod("build", "()Landroid/media/AudioAttributes;");
        player.callMethod<void>("setAudioAttributes", "(Landroid/media/AudioAttributes;)V",
                                attributes.object());
        player.callMethod<void>("setDataSource", "(Ljava/lang/String;)V",
                                QJniObject::fromString(path).object());
        player.callMethod<void>("prepare");
        if (QJniEnvironment().checkAndClearExceptions()) {
            qWarning("TonePlayer: cannot open %s", qPrintable(path));
            player.callMethod<void>("release");
            return false;
        }
        m_player = player;
        return true;
    }
    qint64 duration() const override
    {
        return m_player.isValid() ? m_player.callMethod<jint>("getDuration") : 0;
    }
    qint64 position() const override
    {
        return m_player.isValid() ? m_player.callMethod<jint>("getCurrentPosition") : 0;
    }
    void seek(qint64 position) override
    {
        if (m_player.isValid())
            m_player.callMethod<void>("seekTo", "(I)V", jint(position));
    }
    void play() override
    {
        if (!m_player.isValid())
            return;
        m_player.callMethod<void>("start");
        m_endTimer.start();
    }
    void pause() override
    {
        m_endTimer.stop();
        if (m_player.isValid())
            m_player.callMethod<void>("pause");
    }
    bool isAudible() const override { return true; }

private:
    void release()
    {
        m_endTimer.stop();
        if (m_player.isValid())
            m_player.callMethod<void>("release");
        m_player = QJniObject();
    }

    QJniObject m_player;
    QTimer m_endTimer;
};

} // namespace

std::unique_ptr<TonePlayer::Output> TonePlayer::createOutput()
{
    return std::make_unique<AudioOutput>();
}
