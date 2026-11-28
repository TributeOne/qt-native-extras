// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QObject>
#include <QString>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

namespace NativeExtras {

// What a MediaSession tells the system about the item that plays (MediaSession.metadata).
class MediaMetadata : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY titleChanged FINAL)
    Q_PROPERTY(QString artist READ artist WRITE setArtist NOTIFY artistChanged FINAL)
    Q_PROPERTY(QString album READ album WRITE setAlbum NOTIFY albumChanged FINAL)
    // a file or resource URL ("file:", "qrc:"); the module loads the image. Empty: none.
    Q_PROPERTY(QUrl artwork READ artwork WRITE setArtwork NOTIFY artworkChanged FINAL)
    // in ms; 0: unknown
    Q_PROPERTY(qint64 duration READ duration WRITE setDuration NOTIFY durationChanged FINAL)

public:
    explicit MediaMetadata(QObject *parent = nullptr);

    QString title() const { return m_title; }
    void setTitle(const QString &title);
    QString artist() const { return m_artist; }
    void setArtist(const QString &artist);
    QString album() const { return m_album; }
    void setAlbum(const QString &album);
    QUrl artwork() const { return m_artwork; }
    void setArtwork(const QUrl &artwork);
    qint64 duration() const { return m_duration; }
    void setDuration(qint64 duration);

signals:
    void titleChanged();
    void artistChanged();
    void albumChanged();
    void artworkChanged();
    void durationChanged();

private:
    QString m_title;
    QString m_artist;
    QString m_album;
    QUrl m_artwork;
    qint64 m_duration = 0;
};

} // namespace NativeExtras
