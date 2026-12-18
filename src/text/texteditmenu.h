// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QRectF>
#include <QString>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

namespace NativeExtras {

class TextEditMenuBackend;

// The system's edit menu (Cut, Copy, Paste, ...) for a text selection that the app draws
// itself in a Qt Quick item: UIEditMenuInteraction on iOS 16 or later, as Flutter shows it
// (SystemContextMenu). Elsewhere `supported` is false, and the app shows its own toolbar.
class TextEditMenu : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // the system has an edit menu for text drawn by Qt: iOS 16 or later
    Q_PROPERTY(bool supported READ isSupported CONSTANT FINAL)
    Q_PROPERTY(bool opened READ isOpened NOTIFY openedChanged FINAL)

public:
    explicit TextEditMenu(QObject *parent = nullptr);
    ~TextEditMenu() override;

    static bool isSupported();
    bool isOpened() const { return m_backendInUse != nullptr; }

    // Shows the menu pointing at `rect` in `item`'s coordinates (the selection), with
    // `actions` in this order: "cut", "copy", "paste", "select", "selectAll", "lookUp", "share",
    // or an object { id, title } of the app's own; "lookUp" and "share" may come as an object,
    // too, to give the label. `selectedText` is what Look Up and Share get. A menu that is open is
    // replaced. Returns false when nothing is shown: not supported, no item in a window, or
    // no action left.
    Q_INVOKABLE bool show(QQuickItem *item, const QRectF &rect, const QVariantList &actions,
                          const QString &selectedText = QString());
    // closes the menu without a choice
    Q_INVOKABLE void hide();

signals:
    void openedChanged();
    // The user chose `action` (its name, or the id of the app's own). For "paste" `text` is
    // the pasteboard's text, read through the system's own paste command, so the system asks
    // no permission; the app inserts it. Empty for every other action. Look Up and Share are
    // shown by the system itself.
    void triggered(const QString &action, const QString &text);
    // the menu has gone, with a choice or without
    void closed();

private:
    friend class TestTextEditMenuBackend; // tests/auto/testtexteditmenubackend.h

    void done();

    std::unique_ptr<TextEditMenuBackend> m_backendInUse; // while open
    QStringList m_shownIds; // the open menu's actions, by index
    std::unique_ptr<TextEditMenuBackend> m_testBackend; // used by the next show() instead
};

} // namespace NativeExtras
