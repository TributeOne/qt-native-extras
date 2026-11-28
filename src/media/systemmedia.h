// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

namespace NativeExtras {

// Status: copied as is from the experiment this repo grew out of; the API is still shaped
// by that demo (setTrack's audioIndex and the bundled test tones) and will change.
//
// Lock screen, Control Center and audio session (iOS: ios/SystemMedia.swift through
// systemmedia_ios.mm), plus a placeholder player for bundled test tones. QML owns the
// state (song, playing) and mirrors it here; the system's commands, interruptions and
// unplugged headphones come back as requests. Elsewhere (systemmedia_stub.cpp)
// `available` is false and every call does nothing.
class SystemMedia : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool available READ available CONSTANT)

public:
    explicit SystemMedia(QObject *parent = nullptr);
    ~SystemMedia() override;

    bool available() const;

    // cover: a path in the Qt resources, e.g. ":/qt/qml/Example/covers/cover00.png";
    // audioIndex: the bundled file tone<audioIndex>.wav, loaded paused from its start
    Q_INVOKABLE void setTrack(const QString &title, const QString &artist,
                              const QString &cover, int audioIndex);
    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();

signals:
    void playRequested();
    void pauseRequested();
    void nextRequested();
    void ended();

private:
    struct Platform;
    Platform *m_platform = nullptr;
};

} // namespace NativeExtras
