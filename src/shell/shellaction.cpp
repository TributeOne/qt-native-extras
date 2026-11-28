// SPDX-License-Identifier: BSD-3-Clause
#include "shellaction.h"

namespace NativeExtras {

ShellAction::ShellAction(QObject *parent) : QObject(parent), m_icon(new ShellIcon(this))
{
    connect(m_icon, &ShellIcon::nameChanged, this, &ShellAction::iconChanged);
    connect(m_icon, &ShellIcon::sourceChanged, this, &ShellAction::iconChanged);
}

void ShellAction::setText(const QString &text)
{
    if (text == m_text)
        return;
    m_text = text;
    emit textChanged();
}

void ShellAction::setEnabled(bool enabled)
{
    if (enabled == m_enabled)
        return;
    m_enabled = enabled;
    emit enabledChanged();
}

void ShellAction::trigger()
{
    if (m_enabled)
        emit triggered();
}

} // namespace NativeExtras
