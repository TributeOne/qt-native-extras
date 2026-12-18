// SPDX-License-Identifier: BSD-3-Clause
// The actions follow Flutter 3.47.9's IOSSystemContextMenuItem (widgets/system_context_menu.dart):
// the system's own ones by kind, Look Up and Share with a label from the app, and the app's own
// with an id and a title. The order is the app's, as Flutter's engine builds the menu from the
// items in the order it gets them (FlutterTextInputPlugin.mm, editMenuInteraction:
// menuForConfiguration:suggestedActions:).
#include "texteditmenu.h"
#include "texteditmenu_p.h"

#include <QCoreApplication>
#include <QQuickItem>
#include <QQuickWindow>
#include <QVariantMap>

#include <optional>
#include <utility>

namespace NativeExtras {

namespace {

using Action = TextEditMenuBackend::Action;

struct Known
{
    const char *name;
    Action::Kind kind;
    const char *title; // the default label of those that the system does not name itself
};

constexpr Known knownActions[] = {
    { "cut", Action::Cut, "" },
    { "copy", Action::Copy, "" },
    { "paste", Action::Paste, "" },
    { "select", Action::Select, "" },
    { "selectAll", Action::SelectAll, "" },
    // the labels of the system's own Look Up and Share in English; an app passes its own
    { "lookUp", Action::LookUp, "Look Up" },
    { "share", Action::Share, "Share\u2026" },
};

// an entry of show()'s list, or nothing for one that is left out
std::optional<Action> actionOf(const QVariant &entry)
{
    QString id;
    QString title;
    if (entry.typeId() == QMetaType::QString) {
        id = entry.toString();
    } else {
        const QVariantMap map = entry.toMap();
        id = map.value(QStringLiteral("id")).toString();
        title = map.value(QStringLiteral("title")).toString();
    }
    for (const Known &known : knownActions) {
        if (id == QLatin1StringView(known.name)) {
            Action action;
            action.kind = known.kind;
            action.id = id;
            action.title = title.isEmpty() ? QString::fromUtf8(known.title) : title;
            return action;
        }
    }
    if (entry.typeId() == QMetaType::QString) {
        qWarning("TextEditMenu: unknown action \"%s\", left out", qPrintable(id));
        return std::nullopt;
    }
    if (id.isEmpty() || title.isEmpty()) {
        qWarning("TextEditMenu: an action of the app's own needs an id and a title, left out");
        return std::nullopt;
    }
    Action action;
    action.kind = Action::Custom;
    action.id = id;
    action.title = title;
    return action;
}

} // namespace

TextEditMenu::TextEditMenu(QObject *parent) : QObject(parent) { }

// a menu still open closes without telling anyone
TextEditMenu::~TextEditMenu()
{
    if (m_backendInUse)
        m_backendInUse->hide();
}

bool TextEditMenu::isSupported()
{
    return platformTextEditMenuAvailable();
}

bool TextEditMenu::show(QQuickItem *item, const QRectF &rect, const QVariantList &actions,
                        const QString &selectedText)
{
    std::unique_ptr<TextEditMenuBackend> backend = std::move(m_testBackend);
    if (!backend)
        backend = createPlatformTextEditMenuBackend();
    if (!backend) {
        qWarning("TextEditMenu: the system has no edit menu here, nothing shown");
        return false;
    }
    if (!item || !item->window() || !item->window()->isVisible()) {
        qWarning("TextEditMenu: no item in a window, nothing shown");
        return false;
    }
    TextEditMenuBackend::Request request;
    request.item = item;
    request.rect = rect;
    request.selectedText = selectedText;
    QStringList ids;
    for (const QVariant &entry : actions) {
        if (const std::optional<Action> action = actionOf(entry)) {
            request.actions.append(*action);
            ids.append(action->id);
        }
    }
    if (request.actions.isEmpty()) {
        qWarning("TextEditMenu: no actions, nothing shown");
        return false;
    }
    // the open one goes without a word: this one takes its place
    const bool wasOpen = isOpened();
    if (wasOpen)
        std::exchange(m_backendInUse, nullptr)->hide();
    m_backendInUse = std::move(backend);
    m_shownIds = ids;
    TextEditMenuBackend *inUse = m_backendInUse.get();
    QPointer<TextEditMenu> self(this);
    TextEditMenuBackend::Listener listener;
    listener.chosen = [self, inUse](int index, const QString &pasted) {
        if (!self || self->m_backendInUse.get() != inUse)
            return;
        const QString id = self->m_shownIds.value(index);
        if (!id.isEmpty())
            emit self->triggered(id, id == u"paste" ? pasted : QString());
    };
    listener.closed = [self, inUse] {
        if (self && self->m_backendInUse.get() == inUse)
            self->done();
    };
    inUse->show(request, std::move(listener));
    if (!wasOpen)
        emit openedChanged();
    return true;
}

void TextEditMenu::hide()
{
    if (!m_backendInUse)
        return;
    m_backendInUse->hide();
    done();
}

void TextEditMenu::done()
{
    // The backend may be the caller: it goes when the call has returned to the event loop
    std::shared_ptr<TextEditMenuBackend> backend = std::move(m_backendInUse);
    QMetaObject::invokeMethod(qApp, [backend] { }, Qt::QueuedConnection);
    m_shownIds.clear();
    QPointer<TextEditMenu> self(this);
    emit openedChanged();
    if (self)
        emit closed();
}

} // namespace NativeExtras
