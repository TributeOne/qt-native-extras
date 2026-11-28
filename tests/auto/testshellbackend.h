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
// The counters hold what the shell reported: pushes and pops of each tab's bar and its
// depth. A pop that answers the bar's own back button is not counted, since backTap() takes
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
        const int now = int(barPages(t).size()) - 1;
        int &depth = depths[index];
        pushes += qMax(0, now - depth);
        pops += qMax(0, depth - now);
        depth = now;
    }
    void transitionChanged(int, qreal, qreal, int, bool) override { }
    void accessoryChanged() override { }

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
};

} // namespace NativeExtras
