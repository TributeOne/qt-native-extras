// SPDX-License-Identifier: BSD-3-Clause
// Where the gallery has no player (Linux, Windows): a silent stand-in. Its position runs
// with the clock for the length of a tone, so the Media page works without sound.
#include "toneplayer.h"

#include <QElapsedTimer>

namespace {

class SilentOutput : public TonePlayer::Output
{
public:
    SilentOutput()
    {
        m_end.setSingleShot(true);
        m_end.setTimerType(Qt::PreciseTimer);
        QObject::connect(&m_end, &QTimer::timeout, &m_end, [this] {
            m_playing = false;
            m_base = Duration;
            if (ended)
                ended();
        });
    }

    bool load(int tone) override
    {
        pause();
        m_base = 0;
        return tone >= 0 && tone < 3;
    }
    qint64 duration() const override { return Duration; }
    qint64 position() const override
    {
        return qMin(Duration, m_playing ? m_base + m_clock.elapsed() : m_base);
    }
    void seek(qint64 position) override
    {
        m_base = position;
        if (m_playing)
            play();
    }
    void play() override
    {
        m_playing = true;
        m_clock.start();
        m_end.start(int(Duration - m_base));
    }
    void pause() override
    {
        m_base = position();
        m_playing = false;
        m_end.stop();
    }
    bool isAudible() const override { return false; }

private:
    // as long as the tones of tools/make_tones.py
    static constexpr qint64 Duration = 30000;

    QTimer m_end;
    QElapsedTimer m_clock;
    qint64 m_base = 0; // the position when the clock started
    bool m_playing = false;
};

} // namespace

std::unique_ptr<TonePlayer::Output> TonePlayer::createOutput()
{
    return std::make_unique<SilentOutput>();
}
