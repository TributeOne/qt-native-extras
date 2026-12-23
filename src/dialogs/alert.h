// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QList>
#include <QObject>
#include <QPointer>
#include <QQmlListProperty>
#include <QString>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

class QQuickItem;

namespace NativeExtras {

class AlertBackend;

// One button of an Alert
class AlertButton : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged FINAL)
    Q_PROPERTY(Role role READ role WRITE setRole NOTIFY roleChanged FINAL)

public:
    // Cancel: the button that Escape and a tap beside an action sheet choose; an alert has
    // one, a second one counts as Default. Destructive: the system shows it as such (red).
    enum Role { Default, Cancel, Destructive };
    Q_ENUM(Role)

    explicit AlertButton(QObject *parent = nullptr) : QObject(parent) { }

    QString text() const { return m_text; }
    void setText(const QString &text);
    Role role() const { return m_role; }
    void setRole(Role role);

signals:
    void textChanged();
    void roleChanged();
    // the user chose this button; Alert::finished follows
    void clicked();

private:
    QString m_text;
    Role m_role = Default;
};

// A question or a notice with a few buttons, shown by the system (UIAlertController on iOS,
// NSAlert on macOS) or by Qt Quick Controls in the app's style.
class Alert : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_CLASSINFO("DefaultProperty", "buttons")
    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY titleChanged FINAL)
    Q_PROPERTY(QString message READ message WRITE setMessage NOTIFY messageChanged FINAL)
    Q_PROPERTY(Style style READ style WRITE setStyle NOTIFY styleChanged FINAL)
    Q_PROPERTY(QQmlListProperty<NativeExtras::AlertButton> buttons READ buttons FINAL)
    // the backend asked for; Automatic is Native where it is available
    Q_PROPERTY(Backend backend READ backend WRITE setBackend NOTIFY backendChanged FINAL)
    // the backend the next open() uses: Native or QtQuick
    Q_PROPERTY(Backend activeBackend READ activeBackend NOTIFY activeBackendChanged FINAL)
    Q_PROPERTY(bool nativeAvailable READ nativeAvailable CONSTANT FINAL)
    Q_PROPERTY(bool opened READ isOpened NOTIFY openedChanged FINAL)

public:
    // Dialog: in the middle of the window. ActionSheet: a list of choices from the bottom
    // (iOS), a dialog elsewhere.
    enum Style { Dialog, ActionSheet };
    Q_ENUM(Style)
    enum Backend { Automatic, Native, QtQuick };
    Q_ENUM(Backend)

    explicit Alert(QObject *parent = nullptr);
    ~Alert() override;

    QString title() const { return m_title; }
    void setTitle(const QString &title);
    QString message() const { return m_message; }
    void setMessage(const QString &message);
    Style style() const { return m_style; }
    void setStyle(Style style);
    QQmlListProperty<AlertButton> buttons();
    QList<AlertButton *> buttonList() const;
    Backend backend() const { return m_backend; }
    void setBackend(Backend backend);
    Backend activeBackend() const;
    static bool nativeAvailable();
    bool isOpened() const { return m_backendInUse != nullptr; }

    // Shows the alert with what it holds now; a change while it is open shows the next time.
    // Does nothing while it is open, or without a button.
    Q_INVOKABLE void open();
    // Closes it as if no button was chosen
    Q_INVOKABLE void close();

signals:
    void titleChanged();
    void messageChanged();
    void styleChanged();
    void backendChanged();
    void activeBackendChanged();
    void openedChanged();
    // The alert closed: index is that of the chosen button in buttons, -1 for none
    void finished(int index);

private:
    friend class TestAlertBackend; // tests/auto/testalertbackend.h; not part of the library

    void done(int index);
    // the item the alert belongs to: its first ancestor that is an item in a window
    QQuickItem *anchor() const;

    QString m_title;
    QString m_message;
    Style m_style = Dialog;
    QList<QPointer<AlertButton>> m_buttons;
    Backend m_backend = Automatic;
    std::unique_ptr<AlertBackend> m_backendInUse; // while open
    QList<QPointer<AlertButton>> m_shownButtons; // what the open alert shows
    std::unique_ptr<AlertBackend> m_testBackend; // used by the next open() instead
};

} // namespace NativeExtras
