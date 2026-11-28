// SPDX-License-Identifier: BSD-3-Clause
#include "navigationbar.h"

#include "shelltab.h"

namespace NativeExtras {

NavigationBarAttached::NavigationBarAttached(QObject *parent) : QObject(parent) { }

void NavigationBarAttached::setTitle(const QString &title)
{
    if (title == m_title)
        return;
    m_title = title;
    emit titleChanged();
}

QQmlListProperty<ShellAction> NavigationBarAttached::trailingActions()
{
    using List = QQmlListProperty<ShellAction>;
    static const auto self = [](List *list) {
        return static_cast<NavigationBarAttached *>(list->object);
    };
    return List(
            this, nullptr,
            [](List *list, ShellAction *action) {
                self(list)->m_trailingActions.append(action);
                emit self(list)->trailingActionsChanged();
            },
            [](List *list) { return self(list)->m_trailingActions.size(); },
            [](List *list, qsizetype index) { return self(list)->m_trailingActions.value(index); },
            [](List *list) {
                self(list)->m_trailingActions.clear();
                emit self(list)->trailingActionsChanged();
            });
}

NavigationBarAttached *NavigationBar::qmlAttachedProperties(QObject *object)
{
    auto *bar = new NavigationBarAttached(object);
    ShellTab::barCreated(object, bar);
    return bar;
}

NavigationBarAttached *NavigationBar::of(QObject *page)
{
    return page ? qobject_cast<NavigationBarAttached *>(
                          qmlAttachedPropertiesObject<NavigationBar>(page, false))
                : nullptr;
}

} // namespace NativeExtras
