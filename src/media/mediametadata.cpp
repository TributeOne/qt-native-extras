// SPDX-License-Identifier: BSD-3-Clause
#include "mediametadata.h"

namespace NativeExtras {

MediaMetadata::MediaMetadata(QObject *parent) : QObject(parent) { }

void MediaMetadata::setTitle(const QString &title)
{
    if (title == m_title)
        return;
    m_title = title;
    emit titleChanged();
}

void MediaMetadata::setArtist(const QString &artist)
{
    if (artist == m_artist)
        return;
    m_artist = artist;
    emit artistChanged();
}

void MediaMetadata::setAlbum(const QString &album)
{
    if (album == m_album)
        return;
    m_album = album;
    emit albumChanged();
}

void MediaMetadata::setArtwork(const QUrl &artwork)
{
    if (artwork == m_artwork)
        return;
    m_artwork = artwork;
    emit artworkChanged();
}

void MediaMetadata::setDuration(qint64 duration)
{
    duration = qMax<qint64>(0, duration);
    if (duration == m_duration)
        return;
    m_duration = duration;
    emit durationChanged();
}

} // namespace NativeExtras
