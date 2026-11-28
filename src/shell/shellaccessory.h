// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include "shellaction.h"

#include <QList>
#include <QObject>
#include <QQmlListProperty>
#include <QString>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

namespace NativeExtras {

// The bar above the tab bar (AppShell.accessory): an image, two lines of text and a few
// buttons, e.g. an app's mini player. A tap beside the buttons emits tapped().
class ShellAccessory : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY titleChanged FINAL)
    Q_PROPERTY(QString subtitle READ subtitle WRITE setSubtitle NOTIFY subtitleChanged FINAL)
    // a file or resource URL ("qrc:/..."); empty for no image
    Q_PROPERTY(QUrl image READ image WRITE setImage NOTIFY imageChanged FINAL)
    Q_PROPERTY(QQmlListProperty<NativeExtras::ShellAction> actions READ actions NOTIFY
                       actionsChanged FINAL)
    Q_PROPERTY(bool visible READ isVisible WRITE setVisible NOTIFY visibleChanged FINAL)

public:
    explicit ShellAccessory(QObject *parent = nullptr);

    QString title() const { return m_title; }
    void setTitle(const QString &title);
    QString subtitle() const { return m_subtitle; }
    void setSubtitle(const QString &subtitle);
    QUrl image() const { return m_image; }
    void setImage(const QUrl &image);
    QQmlListProperty<ShellAction> actions();
    QList<ShellAction *> actionList() const { return m_actions; }
    bool isVisible() const { return m_visible; }
    void setVisible(bool visible);

signals:
    void titleChanged();
    void subtitleChanged();
    void imageChanged();
    void actionsChanged();
    void visibleChanged();
    void tapped();

private:
    QString m_title;
    QString m_subtitle;
    QUrl m_image;
    QList<ShellAction *> m_actions;
    bool m_visible = true;
};

} // namespace NativeExtras
