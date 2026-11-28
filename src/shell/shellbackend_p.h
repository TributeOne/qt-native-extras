// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Private: what a backend of the shell implements. AppShell owns one backend at a time and
// tells it what changed; the backend shows the bars and reports what the user did with them.

#include "appshell.h"
#include "shelltab.h"

#include <QList>
#include <QObject>
#include <QString>

#include <memory>

namespace NativeExtras {

class ShellBackend : public QObject
{
public:
    using BarPage = ShellTab::BarPage;

    explicit ShellBackend(AppShell *shell) : m_shell(shell) { }

    // The tab list or a tab's title, icon or role changed. The shell calls pagesChanged for
    // every tab, currentIndexChanged and accessoryChanged after it (also once after the
    // backend's creation), so a backend may rebuild everything here.
    virtual void tabsChanged() = 0;
    virtual void currentIndexChanged() = 0;
    // the bar entries of a tab (barPages) changed: a push, a pop, another title or action list
    virtual void pagesChanged(int tab) = 0;
    // every frame of a page transition or back swipe in the tab's navigator
    // (PageNavigator::transitionChanged)
    virtual void transitionChanged(int tab, qreal top, qreal below, int routes, bool running) = 0;
    // another accessory object or none; a backend follows the object's properties itself
    virtual void accessoryChanged() = 0;

protected:
    AppShell *shell() const { return m_shell; }
    QList<ShellTab *> tabs() const { return m_shell->m_tabs; }
    ShellTab *tab(int index) const { return m_shell->m_tabs.value(index); }
    static QList<BarPage> barPages(const ShellTab *tab) { return tab->barPages(); }

    // what the user did with the bars
    void selectTab(int index) { m_shell->setCurrentIndex(index); }
    void requestBack(int tab);
    void setSearchText(int tab, const QString &text);
    // what the bars cover of the shell while tab `tab` is shown
    void setInsets(int tab, qreal top, qreal bottom) { m_shell->setInsets(tab, top, bottom); }

private:
    AppShell *m_shell;
};

inline void ShellBackend::requestBack(int index)
{
    if (ShellTab *t = tab(index))
        t->requestBack();
}

inline void ShellBackend::setSearchText(int index, const QString &text)
{
    ShellTab *t = tab(index);
    if (t && t->role() == ShellTab::Search)
        t->setSearchText(text);
}

// the backend made of Qt Quick Controls (quickshellbackend.cpp)
std::unique_ptr<ShellBackend> createQuickShellBackend(AppShell *shell);
// the platform's native backend (shellbackend_ios.mm; none elsewhere, shellbackend_stub.cpp)
bool platformShellBackendAvailable();
std::unique_ptr<ShellBackend> createPlatformShellBackend(AppShell *shell);

} // namespace NativeExtras
