// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QObject>
#include <QString>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

namespace NativeExtras {

// The `icon` group of a ShellTab or ShellAction, like the icon group of Qt Quick Controls:
//
//     icon.name: "house"              // a system symbol: an SF Symbol name with the native
//                                     // iOS backend, a theme icon name with Qt Quick Controls
//     icon.source: "qrc:/icons/a.png" // an image, used where `name` gives no icon
class ShellIcon : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged FINAL)
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged FINAL)

public:
    explicit ShellIcon(QObject *parent = nullptr);

    QString name() const { return m_name; }
    void setName(const QString &name);
    QUrl source() const { return m_source; }
    void setSource(const QUrl &source);

signals:
    void nameChanged();
    void sourceChanged();

private:
    QString m_name;
    QUrl m_source;
};

} // namespace NativeExtras
