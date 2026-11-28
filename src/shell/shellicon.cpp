// SPDX-License-Identifier: BSD-3-Clause
#include "shellicon.h"

namespace NativeExtras {

ShellIcon::ShellIcon(QObject *parent) : QObject(parent) { }

void ShellIcon::setName(const QString &name)
{
    if (name == m_name)
        return;
    m_name = name;
    emit nameChanged();
}

void ShellIcon::setSource(const QUrl &source)
{
    if (source == m_source)
        return;
    m_source = source;
    emit sourceChanged();
}

} // namespace NativeExtras
