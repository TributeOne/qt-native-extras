// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include "popupmenu.h"
#include "popupmenu_p.h"

#include <memory>
#include <utility>

namespace NativeExtras {

// A PopupMenu's system menu while a test runs: it shows nothing and keeps what the menu asked
// for. choose() and dismiss() play the user's hand.
class TestPopupMenuBackend : public PopupMenuBackend
{
public:
    // used by the next popup(), and only there, as the system's menu; the PopupMenu owns it
    static TestPopupMenuBackend *install(PopupMenu *popupMenu)
    {
        auto *backend = new TestPopupMenuBackend;
        popupMenu->m_testBackend.reset(backend);
        return backend;
    }

    void show(const Request &request, Listener listener) override
    {
        shown = request;
        ++shows;
        m_listener = std::move(listener);
    }
    void hide() override
    {
        ++*hides;
        if (!keepsListenerOnHide)
            m_listener = {};
    }

    // the user chose the entry with `id`; the menu goes
    void choose(int id)
    {
        Listener listener = std::exchange(m_listener, {});
        if (listener.chosen)
            listener.chosen(id);
        if (listener.hiding)
            listener.hiding();
        if (listener.closed)
            listener.closed();
    }
    // the menu goes without a choice
    void dismiss()
    {
        Listener listener = std::exchange(m_listener, {});
        if (listener.hiding)
            listener.hiding();
        if (listener.closed)
            listener.closed();
    }

    Request shown;
    int shows = 0;
    // a choice that the system sends after hide() (UIKit's action handler on its way): the
    // backend then still calls the listener, and the PopupMenu must drop it
    bool keepsListenerOnHide = false;
    // outlives the backend
    std::shared_ptr<int> hides = std::make_shared<int>(0);

private:
    Listener m_listener;
};

} // namespace NativeExtras
