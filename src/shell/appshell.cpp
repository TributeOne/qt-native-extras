// SPDX-License-Identifier: BSD-3-Clause
#include "appshell.h"

#include "scrolledgetracker_p.h"
#include "shellbackend_p.h"

#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>

namespace NativeExtras {

AppShell::AppShell(QQuickItem *parent) : QQuickItem(parent) { }

AppShell::~AppShell()
{
    // the backend goes first: it may still look at the tabs
    m_shellBackend.reset();
}

bool AppShell::nativeAvailable() const
{
    return platformShellBackendAvailable();
}

void AppShell::setBackend(Backend backend)
{
    if (backend == m_backend)
        return;
    m_backend = backend;
    emit backendChanged();
    if (m_complete)
        updateBackend();
}

void AppShell::updateBackend()
{
    if (m_backendFixed)
        return;
    const Backend wanted = m_backend != QtQuick && nativeAvailable() ? Native : QtQuick;
    if (m_shellBackend && wanted == m_activeBackend)
        return;
    // the old bars go before the new ones come: both would fight over the insets
    m_shellBackend.reset();
    useBackend(wanted == Native ? createPlatformShellBackend(this) : createQuickShellBackend(this),
               wanted);
}

void AppShell::useBackend(std::unique_ptr<ShellBackend> backend, Backend kind)
{
    m_shellBackend.reset();
    // what the old bars reported is gone with them: a search ends, nothing is covered
    for (ShellTab *tab : std::as_const(m_tabs)) {
        tab->setSearchText(QString());
        tab->m_insetsReported = false;
        tab->setInsets(0, 0);
    }
    emit insetsChanged();
    m_shellBackend = std::move(backend);
    if (kind != m_activeBackend) {
        m_activeBackend = kind;
        emit activeBackendChanged();
    }
    updateScrollEdges();
    sendAll();
}

void AppShell::sendAll()
{
    if (!m_shellBackend)
        return;
    m_shellBackend->tabsChanged();
    for (int i = 0; i < m_tabs.size(); ++i)
        m_shellBackend->pagesChanged(i);
    m_shellBackend->scrollEdgeEffectChanged();
    for (int i = 0; i < m_tabs.size() && !m_edgeBlur; ++i) {
        const ScrollEdgeTracker *edges = m_tabs.at(i)->m_scrollEdges;
        m_shellBackend->scrollEdgesChanged(i, edges->top(), edges->bottom());
    }
    m_shellBackend->currentIndexChanged();
    m_shellBackend->accessoryChanged();
}

QQmlListProperty<ShellTab> AppShell::tabs()
{
    using List = QQmlListProperty<ShellTab>;
    return List(
            this, nullptr,
            [](List *list) { return static_cast<AppShell *>(list->object)->m_tabs.size(); },
            [](List *list, qsizetype index) {
                return static_cast<AppShell *>(list->object)->m_tabs.value(index);
            });
}

void AppShell::setCurrentIndex(int index)
{
    if (m_complete)
        index = m_tabs.isEmpty() ? 0 : qBound(0, index, int(m_tabs.size()) - 1);
    if (index == m_currentIndex)
        return;
    m_currentIndex = index;
    layoutTabs();
    if (m_shellBackend)
        m_shellBackend->currentIndexChanged();
    emit currentIndexChanged();
    emit insetsChanged();
}

void AppShell::setAccessory(ShellAccessory *accessory)
{
    if (accessory == m_accessory)
        return;
    m_accessory = accessory;
    if (m_shellBackend)
        m_shellBackend->accessoryChanged();
    emit accessoryChanged();
}

void AppShell::setScrollEdgeEffect(ScrollEdgeEffect effect)
{
    if (effect == m_scrollEdgeEffect)
        return;
    m_scrollEdgeEffect = effect;
    if (m_shellBackend)
        m_shellBackend->scrollEdgeEffectChanged();
    updateScrollEdges();
    emit scrollEdgeEffectChanged();
}

void AppShell::updateScrollEdges()
{
    using Kind = ShellBackend::ScrollEdgeEffect;
    const Kind kind = m_scrollEdgeEffect != NoEdgeEffect && m_shellBackend
            ? m_shellBackend->scrollEdgeEffect() : Kind::None;
    for (ShellTab *tab : std::as_const(m_tabs)) {
        if (kind != Kind::None)
            tab->m_scrollEdges->setPages(tab->scrollEdgePage(), nullptr);
        tab->m_scrollEdges->setActive(kind != Kind::None);
    }
    if (kind != Kind::Drawn) {
        delete m_edgeBlur;
        m_edgeBlur = nullptr;
        return;
    }
    if (!m_edgeBlur) {
        QQmlEngine *engine = qmlEngine(this);
        if (!engine)
            return;
        QQmlComponent component(
                engine, QUrl(QStringLiteral("qrc:/qt/qml/NativeExtras/Shell/ScrollEdgeBlur.qml")),
                QQmlComponent::PreferSynchronous);
        m_edgeBlur = qobject_cast<QQuickItem *>(component.create(qmlContext(this)));
        if (!m_edgeBlur) {
            qWarning("AppShell: ScrollEdgeBlur: %s", qPrintable(component.errorString()));
            return;
        }
        m_edgeBlur->setParent(this);
        m_edgeBlur->setParentItem(this);
        m_edgeBlur->setZ(1); // over the tabs
    }
    updateEdgeBlur();
}

// Everything the drawn effect shows comes from the current tab.
void AppShell::updateEdgeBlur()
{
    if (!m_edgeBlur)
        return;
    ShellTab *tab = m_tabs.value(m_currentIndex);
    m_edgeBlur->setSize(size());
    m_edgeBlur->setProperty("source", QVariant::fromValue<QQuickItem *>(tab));
    m_edgeBlur->setProperty("topInset", tab ? tab->topInset() : 0);
    m_edgeBlur->setProperty("bottomInset", tab ? tab->bottomInset() : 0);
    m_edgeBlur->setProperty("topDistance", tab ? tab->m_scrollEdges->top() : 0);
    m_edgeBlur->setProperty("bottomDistance", tab ? tab->m_scrollEdges->bottom() : 0);
    m_edgeBlur->setProperty("hard", m_scrollEdgeEffect == HardEdgeEffect);
    m_edgeBlur->setProperty("reduceTransparency",
                            m_shellBackend && m_shellBackend->reduceTransparency());
    m_edgeBlur->setProperty("increaseContrast",
                            m_shellBackend && m_shellBackend->increaseContrast());
}

qreal AppShell::topInset() const
{
    const ShellTab *tab = m_tabs.value(m_currentIndex);
    return tab ? tab->topInset() : 0;
}

qreal AppShell::bottomInset() const
{
    const ShellTab *tab = m_tabs.value(m_currentIndex);
    return tab ? tab->bottomInset() : 0;
}

// The backend's report for the tab it shows. A tab that was never shown takes the same
// values until its own report comes, so its pages do not start under the bars; a tab that
// was shown keeps its own (the search tab's include its field and the keyboard).
void AppShell::setInsets(int index, qreal top, qreal bottom)
{
    ShellTab *reported = m_tabs.value(index);
    if (!reported)
        return;
    reported->m_insetsReported = true;
    const qreal oldTop = topInset();
    const qreal oldBottom = bottomInset();
    for (ShellTab *tab : std::as_const(m_tabs)) {
        if (tab == reported || !tab->m_insetsReported)
            tab->setInsets(top, bottom);
    }
    if (topInset() != oldTop || bottomInset() != oldBottom)
        emit insetsChanged();
    updateEdgeBlur();
}

void AppShell::componentComplete()
{
    QQuickItem::componentComplete();
    m_complete = true;
    updateTabs();
    updateBackend();
}

void AppShell::itemChange(ItemChange change, const ItemChangeData &value)
{
    QQuickItem::itemChange(change, value);
    if (!m_complete || m_updatingTabs)
        return;
    if ((change == ItemChildAddedChange || change == ItemChildRemovedChange)
        && qobject_cast<ShellTab *>(value.item)) {
        updateTabs();
    }
}

void AppShell::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    layoutTabs();
}

// the tabs are the ShellTab children, in the children's order
void AppShell::updateTabs()
{
    QList<ShellTab *> tabs;
    for (QQuickItem *child : childItems()) {
        if (auto *tab = qobject_cast<ShellTab *>(child))
            tabs.append(tab);
    }
    const QList<ShellTab *> old = m_tabs;
    const ShellTab *current = old.value(m_currentIndex);
    m_tabs = tabs;
    for (ShellTab *tab : old) {
        if (!tabs.contains(tab))
            tab->m_shell = nullptr;
    }
    for (ShellTab *tab : std::as_const(m_tabs)) {
        tab->m_shell = this;
        // a new tab starts with what the bars cover of the others
        if (!old.contains(tab) && current)
            tab->setInsets(current->topInset(), current->bottomInset());
    }
    // the current tab stays current where it still exists
    int index = current && tabs.contains(current) ? int(tabs.indexOf(current)) : m_currentIndex;
    index = tabs.isEmpty() ? 0 : qBound(0, index, int(tabs.size()) - 1);
    const bool indexChanged = index != m_currentIndex;
    m_currentIndex = index;
    layoutTabs();
    updateScrollEdges();
    if (tabs != old || indexChanged) {
        emit tabsChanged();
        sendAll();
    }
    if (indexChanged)
        emit currentIndexChanged();
    emit insetsChanged();
}

void AppShell::layoutTabs()
{
    m_updatingTabs = true;
    for (int i = 0; i < m_tabs.size(); ++i) {
        ShellTab *tab = m_tabs.at(i);
        tab->setPosition(QPointF());
        tab->setSize(size());
        tab->setVisible(i == m_currentIndex);
    }
    m_updatingTabs = false;
    updateEdgeBlur();
}

void AppShell::tabChanged(ShellTab *tab)
{
    if (m_shellBackend && m_tabs.contains(tab))
        sendAll();
}

void AppShell::tabPagesChanged(ShellTab *tab)
{
    const int index = indexOf(tab);
    if (m_shellBackend && index >= 0)
        m_shellBackend->pagesChanged(index);
}

void AppShell::tabTransitionChanged(ShellTab *tab, qreal top, qreal below, int routes, bool running)
{
    const int index = indexOf(tab);
    if (m_shellBackend && index >= 0)
        m_shellBackend->transitionChanged(index, top, below, routes, running);
}

void AppShell::tabScrollEdgesChanged(ShellTab *tab)
{
    const int index = indexOf(tab);
    if (!m_shellBackend || index < 0)
        return;
    if (m_edgeBlur) {
        if (index == m_currentIndex)
            updateEdgeBlur();
    } else {
        m_shellBackend->scrollEdgesChanged(index, tab->m_scrollEdges->top(),
                                           tab->m_scrollEdges->bottom());
    }
}

AppShellAttached *AppShell::qmlAttachedProperties(QObject *object)
{
    return new AppShellAttached(object);
}

AppShellAttached::AppShellAttached(QObject *parent)
    : QObject(parent), m_item(qobject_cast<QQuickItem *>(parent))
{
    resolve();
}

// The tab (or shell) above the item. A page is created first and put into its place in the
// navigator afterwards, so every item on the way up is watched for a new parent.
void AppShellAttached::resolve()
{
    for (const QMetaObject::Connection &connection : std::as_const(m_connections))
        disconnect(connection);
    m_connections.clear();
    m_tab = nullptr;
    m_shell = nullptr;
    for (QQuickItem *item = m_item; item; item = item->parentItem()) {
        if (auto *tab = qobject_cast<ShellTab *>(item)) {
            m_tab = tab;
            m_connections << connect(tab, &ShellTab::insetsChanged, this,
                                     &AppShellAttached::update);
            break;
        }
        if (auto *shell = qobject_cast<AppShell *>(item)) {
            m_shell = shell;
            m_connections << connect(shell, &AppShell::insetsChanged, this,
                                     &AppShellAttached::update);
            break;
        }
        m_connections << connect(item, &QQuickItem::parentChanged, this,
                                 &AppShellAttached::resolve);
    }
    update();
}

void AppShellAttached::update()
{
    const qreal top = m_tab ? m_tab->topInset() : m_shell ? m_shell->topInset() : 0;
    const qreal bottom = m_tab ? m_tab->bottomInset() : m_shell ? m_shell->bottomInset() : 0;
    if (top == m_topInset && bottom == m_bottomInset)
        return;
    m_topInset = top;
    m_bottomInset = bottom;
    emit insetsChanged();
}

} // namespace NativeExtras
