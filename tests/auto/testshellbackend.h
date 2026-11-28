// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include "appshell.h"
#include "shellbackend_p.h"

#include <QHash>

namespace NativeExtras {

// The shell's backend while a test runs: no bars, only a model of them. The host's real
// bars would take the tests' touches (Qt delivers a synthetic touch at the window's
// origin), and the route test wants to see what the shell tells a backend.
//
// The counters hold what the shell reported: pushes and pops of each tab's bar, its depth
// and what it shows for its top page. A pop that answers the bar's own back button is not counted, since backTap() takes
// the page off the model at once, as a native bar's back button does before the app has
// followed.
class TestShellBackend : public ShellBackend
{
public:
    using ShellBackend::ShellBackend;

    // replaces the shell's backend until uninstall(); the shell owns it
    static TestShellBackend *install(AppShell *shell)
    {
        auto *backend = new TestShellBackend(shell);
        shell->m_backendFixed = true;
        shell->useBackend(std::unique_ptr<ShellBackend>(backend), AppShell::QtQuick);
        return backend;
    }
    static void uninstall(AppShell *shell)
    {
        shell->m_backendFixed = false;
        shell->m_shellBackend.reset();
        shell->updateBackend();
    }
    static ShellBackend *installed(const AppShell *shell) { return shell->m_shellBackend.get(); }

    void tabsChanged() override { }
    void currentIndexChanged() override { }
    void pagesChanged(int index) override
    {
        const ShellTab *t = tab(index);
        if (!t)
            return;
        const QList<BarPage> pages = barPages(t);
        const int now = int(pages.size()) - 1;
        titles[index] = pages.last().title;
        actions[index] = int(pages.last().trailingActions.size());
        int &depth = depths[index];
        pushes += qMax(0, now - depth);
        pops += qMax(0, depth - now);
        depth = now;
    }
    void transitionChanged(int, qreal, qreal, int, bool) override { }
    void accessoryChanged() override { }
    ScrollEdgeEffect scrollEdgeEffect() const override { return edgeEffect; }
    bool reduceTransparency() const override { return reducedTransparency; }
    bool increaseContrast() const override { return increasedContrast; }

    // like bars that cover this much of the shell while tab `index` is shown
    void reportInsets(int index, qreal top, qreal bottom) { setInsets(index, top, bottom); }
    // like the system's accessibility settings changing while the app runs
    void setAccessibility(bool reduceTransparency, bool increaseContrast)
    {
        reducedTransparency = reduceTransparency;
        increasedContrast = increaseContrast;
        scrollEdgeAppearanceChanged();
    }
    // the item of the effect the shell draws, null while it draws none
    static QQuickItem *edgeBlur(const AppShell *shell) { return shell->m_edgeBlur; }
    // as after AppShell.scrollEdgeEffect changed: the shell asks scrollEdgeEffect() again
    static void updateScrollEdges(AppShell *shell) { shell->updateScrollEdges(); }

    // like a tap on the back button of the current tab's bar
    void backTap()
    {
        const int index = shell()->currentIndex();
        if (depths.value(index) == 0)
            return;
        --depths[index];
        requestBack(index);
    }

    int pushes = 0;
    int pops = 0;
    QHash<int, int> depths;
    QHash<int, QString> titles; // of each tab's top page
    QHash<int, int> actions;    // trailing actions of each tab's top page
    ScrollEdgeEffect edgeEffect = ScrollEdgeEffect::None;
    bool reducedTransparency = false;
    bool increasedContrast = false;
};

} // namespace NativeExtras
