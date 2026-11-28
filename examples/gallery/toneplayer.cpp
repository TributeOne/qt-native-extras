// SPDX-License-Identifier: BSD-3-Clause
#include "toneplayer.h"

TonePlayer::TonePlayer(QObject *parent) : QObject(parent), m_output(createOutput())
{
    // an output has no position signal: ask while it plays
    m_positionTimer.setInterval(100);
    connect(&m_positionTimer, &QTimer::timeout, this, &TonePlayer::updatePosition);
    m_output->ended = [this] {
        setPlaying(false);
        if (m_position != m_duration) {
            m_position = m_duration;
            emit positionChanged();
        }
        emit ended();
    };
    load();
}

TonePlayer::~TonePlayer() = default;

bool TonePlayer::isAudible() const
{
    return m_output->isAudible();
}

void TonePlayer::setTone(int tone)
{
    if (tone == m_tone)
        return;
    m_tone = tone;
    load();
    emit toneChanged();
}

void TonePlayer::play()
{
    if (m_playing || m_duration == 0)
        return;
    // at the end: from the start again
    if (m_position >= m_duration)
        m_output->seek(0);
    m_output->play();
    setPlaying(true);
    updatePosition();
}

void TonePlayer::pause()
{
    if (!m_playing)
        return;
    m_output->pause();
    setPlaying(false);
    updatePosition();
}

void TonePlayer::seek(qint64 position)
{
    m_output->seek(qBound<qint64>(0, position, m_duration));
    updatePosition();
}

void TonePlayer::load()
{
    setPlaying(false);
    const qint64 duration = m_output->load(m_tone) ? m_output->duration() : 0;
    if (duration != m_duration) {
        m_duration = duration;
        emit durationChanged();
    }
    updatePosition();
}

void TonePlayer::setPlaying(bool playing)
{
    if (playing == m_playing)
        return;
    m_playing = playing;
    if (playing)
        m_positionTimer.start();
    else
        m_positionTimer.stop();
    emit playingChanged();
}

void TonePlayer::updatePosition()
{
    const qint64 position = qBound<qint64>(0, m_output->position(), m_duration);
    if (position == m_position)
        return;
    m_position = position;
    emit positionChanged();
}
