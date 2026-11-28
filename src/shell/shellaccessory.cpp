// SPDX-License-Identifier: BSD-3-Clause
#include "shellaccessory.h"

namespace NativeExtras {

ShellAccessory::ShellAccessory(QObject *parent) : QObject(parent) { }

void ShellAccessory::setTitle(const QString &title)
{
    if (title == m_title)
        return;
    m_title = title;
    emit titleChanged();
}

void ShellAccessory::setSubtitle(const QString &subtitle)
{
    if (subtitle == m_subtitle)
        return;
    m_subtitle = subtitle;
    emit subtitleChanged();
}

void ShellAccessory::setImage(const QUrl &image)
{
    if (image == m_image)
        return;
    m_image = image;
    emit imageChanged();
}

void ShellAccessory::setVisible(bool visible)
{
    if (visible == m_visible)
        return;
    m_visible = visible;
    emit visibleChanged();
}

QQmlListProperty<ShellAction> ShellAccessory::actions()
{
    using List = QQmlListProperty<ShellAction>;
    static const auto self = [](List *list) { return static_cast<ShellAccessory *>(list->object); };
    return List(
            this, nullptr,
            [](List *list, ShellAction *action) {
                self(list)->m_actions.append(action);
                emit self(list)->actionsChanged();
            },
            [](List *list) { return self(list)->m_actions.size(); },
            [](List *list, qsizetype index) { return self(list)->m_actions.value(index); },
            [](List *list) {
                self(list)->m_actions.clear();
                emit self(list)->actionsChanged();
            });
}

} // namespace NativeExtras
