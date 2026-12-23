// SPDX-License-Identifier: BSD-3-Clause
// The Alert's backend made of Qt Quick Controls: QtQuickAlert.qml, a Dialog in the overlay of
// the window the alert belongs to, in the application's style.
#include "alertbackend_p.h"
#include "declared_p.h"

#include <QPointer>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>

namespace NativeExtras {

namespace {

class QuickAlertBackend : public QObject, public AlertBackend
{
    Q_OBJECT

public:
    ~QuickAlertBackend() override { delete m_dialog; }

    void show(const Request &request, std::function<void(int)> finished) override
    {
        m_finished = std::move(finished);
        QQuickItem *anchor = request.anchor;
        QQmlContext *context = declaredContextOf(request.owner, anchor);
        QQmlEngine *engine = context ? context->engine() : nullptr;
        QQuickWindow *window = anchor ? anchor->window() : nullptr;
        if (!engine || !window) {
            qWarning("Alert: not in a window of a QML engine, not shown");
            finishLater(-1);
            return;
        }
        QStringList texts;
        QList<int> roles;
        int cancelIndex = -1;
        for (const Button &button : request.buttons) {
            if (button.role == AlertButton::Cancel)
                cancelIndex = int(texts.size());
            texts.append(button.text);
            roles.append(button.role);
        }
        QQmlComponent component(
                engine, QUrl(QStringLiteral("qrc:/qt/qml/NativeExtras/Dialogs/QtQuickAlert.qml")),
                QQmlComponent::PreferSynchronous);
        m_dialog = component.createWithInitialProperties(
                { { QStringLiteral("parent"), QVariant::fromValue(window->contentItem()) },
                  { QStringLiteral("title"), request.title },
                  { QStringLiteral("message"), request.message },
                  { QStringLiteral("texts"), texts },
                  { QStringLiteral("roles"), QVariant::fromValue(roles) },
                  { QStringLiteral("sheet"), request.style == Alert::ActionSheet },
                  { QStringLiteral("cancelIndex"), cancelIndex } },
                context);
        if (!m_dialog) {
            qWarning("Alert: QtQuickAlert: %s", qPrintable(component.errorString()));
            finishLater(-1);
            return;
        }
        connect(m_dialog, SIGNAL(finished(int)), this, SLOT(dialogFinished(int)));
        QMetaObject::invokeMethod(m_dialog, "open");
    }

    void hide() override
    {
        m_finished = nullptr;
        if (m_dialog)
            QMetaObject::invokeMethod(m_dialog, "close");
    }

private slots:
    void dialogFinished(int index)
    {
        if (auto finished = std::exchange(m_finished, nullptr))
            finished(index);
    }

private:
    // not from within open(): the alert is not open yet for its caller
    void finishLater(int index)
    {
        QMetaObject::invokeMethod(this, [this, index] { dialogFinished(index); },
                                  Qt::QueuedConnection);
    }

    QPointer<QObject> m_dialog;
    std::function<void(int)> m_finished;
};

} // namespace

std::unique_ptr<AlertBackend> createQuickAlertBackend()
{
    return std::make_unique<QuickAlertBackend>();
}

} // namespace NativeExtras

#include "quickalertbackend.moc"
