// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include "glassbox.h"
#include "glassboxbackend_p.h"

#include <functional>
#include <memory>
#include <utility>

namespace NativeExtras {

// A GlassBox's backend while a test runs: it shows nothing, moves no item and keeps what the
// box asked for. The box drops its backend when the box has gone, so a test holds the
// backend's Record, which outlives it, and plays the user and the system through it.
class TestGlassBoxBackend : public GlassBoxBackend
{
public:
    struct Record
    {
        Request shown;
        int shows = 0;
        int hides = 0; // all, `now` or not
        int hidesNow = 0;
        bool refuse = false; // show() answers false
        std::function<void()> duringShow; // called inside show(), as a focus handler would be
        bool dropped = false; // the box deleted the backend

        // a press beside the box
        void pressOutside() const
        {
            // a copy, as the backends take one: the box may delete the backend meanwhile
            const std::function<void()> pressed =
                    backend ? backend->m_listener.outsidePressed : nullptr;
            if (pressed)
                pressed();
        }
        // the box has gone from the screen: after a hide(), or by itself
        void go() const
        {
            if (backend)
                backend->go();
        }

        TestGlassBoxBackend *backend = nullptr;
    };

    // used by the box's next open(), and only there; the box owns it
    static std::shared_ptr<Record> install(GlassBox *box)
    {
        auto *backend = new TestGlassBoxBackend;
        backend->m_record->backend = backend;
        box->m_testBackend.reset(backend);
        return backend->m_record;
    }

    ~TestGlassBoxBackend() override
    {
        m_record->backend = nullptr;
        m_record->dropped = true;
    }

    bool show(const Request &request, Listener listener) override
    {
        if (m_record->refuse)
            return false;
        m_record->shown = request;
        ++m_record->shows;
        m_listener = std::move(listener);
        if (m_record->duringShow)
            m_record->duringShow();
        return true;
    }
    void hide(bool now) override
    {
        ++m_record->hides;
        if (now) {
            ++m_record->hidesNow;
            go();
        }
    }

private:
    void go()
    {
        const Listener listener = std::exchange(m_listener, {});
        if (listener.closed)
            listener.closed();
    }

    std::shared_ptr<Record> m_record = std::make_shared<Record>();
    Listener m_listener;
};

} // namespace NativeExtras
