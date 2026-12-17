// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include "texteditmenu.h"
#include "texteditmenu_p.h"

#include <memory>
#include <utility>

namespace NativeExtras {

// A TextEditMenu's system menu while a test runs: it shows nothing and keeps what the menu
// asked for. choose() and dismiss() play the user's hand.
class TestTextEditMenuBackend : public TextEditMenuBackend
{
public:
    // used by the next show(), and only there; the TextEditMenu owns it
    static TestTextEditMenuBackend *install(TextEditMenu *menu)
    {
        auto *backend = new TestTextEditMenuBackend;
        menu->m_testBackend.reset(backend);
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
        m_listener = {};
    }

    // the user chose action `index`, with the pasteboard's text for Paste; the menu goes
    void choose(int index, const QString &pasted = {})
    {
        Listener listener = std::exchange(m_listener, {});
        if (listener.chosen)
            listener.chosen(index, pasted);
        if (listener.closed)
            listener.closed();
    }
    // the menu goes without a choice
    void dismiss()
    {
        Listener listener = std::exchange(m_listener, {});
        if (listener.closed)
            listener.closed();
    }

    Request shown;
    int shows = 0;
    std::shared_ptr<int> hides = std::make_shared<int>(0); // outlives the backend

private:
    Listener m_listener;
};

} // namespace NativeExtras
