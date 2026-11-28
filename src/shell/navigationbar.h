// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include "shellaction.h"

#include <QList>
#include <QObject>
#include <QQmlListProperty>
#include <QString>
#include <QtQml/qqml.h>

namespace NativeExtras {

// What the navigation bar shows for a page: attached to the root item of a page that is
// pushed into the PageNavigator of a ShellTab.
//
//     ListView {
//         NavigationBar.title: qsTr("Details")
//         NavigationBar.trailingActions: [
//             ShellAction { icon.name: "plus"; text: qsTr("Add"); onTriggered: ... }
//         ]
//     }
//
// The shell reads it when the navigator shows the page and follows later changes, also of
// a page that sets its first NavigationBar property only after it was pushed. A tab's
// first page without a title shows the tab's title. The back button is the shell's.
class NavigationBarAttached : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY titleChanged FINAL)
    // buttons at the bar's trailing edge, the first one outermost
    Q_PROPERTY(QQmlListProperty<NativeExtras::ShellAction> trailingActions READ trailingActions
                       NOTIFY trailingActionsChanged FINAL)

public:
    explicit NavigationBarAttached(QObject *parent = nullptr);

    QString title() const { return m_title; }
    void setTitle(const QString &title);
    QQmlListProperty<ShellAction> trailingActions();
    QList<ShellAction *> trailingActionList() const { return m_trailingActions; }

signals:
    void titleChanged();
    void trailingActionsChanged();

private:
    QString m_title;
    QList<ShellAction *> m_trailingActions;
};

class NavigationBar : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("NavigationBar is only available as an attached property.")
    QML_ATTACHED(NativeExtras::NavigationBarAttached)

public:
    static NavigationBarAttached *qmlAttachedProperties(QObject *object);
    // the attached object of `page` if its QML set any NavigationBar property, else null
    static NavigationBarAttached *of(QObject *page);
};

} // namespace NativeExtras
