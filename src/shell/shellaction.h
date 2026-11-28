// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include "shellicon.h"

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

namespace NativeExtras {

// A button in one of the shell's bars: in the navigation bar of a page
// (NavigationBar.trailingActions) or in the accessory bar (ShellAccessory.actions). The bar
// shows the icon if it has one, else the text; the text is also what a screen reader says.
class ShellAction : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged FINAL)
    Q_PROPERTY(NativeExtras::ShellIcon *icon READ icon NOTIFY iconChanged FINAL)
    Q_PROPERTY(bool enabled READ isEnabled WRITE setEnabled NOTIFY enabledChanged FINAL)

public:
    explicit ShellAction(QObject *parent = nullptr);

    QString text() const { return m_text; }
    void setText(const QString &text);
    ShellIcon *icon() const { return m_icon; }
    bool isEnabled() const { return m_enabled; }
    void setEnabled(bool enabled);

    // what a tap on the button does: emits triggered() unless disabled
    Q_INVOKABLE void trigger();

signals:
    void textChanged();
    void iconChanged(); // the icon's name or source changed
    void enabledChanged();
    void triggered();

private:
    QString m_text;
    ShellIcon *m_icon;
    bool m_enabled = true;
};

} // namespace NativeExtras
