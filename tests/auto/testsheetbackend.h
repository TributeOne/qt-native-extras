// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include "sheet.h"
#include "sheetbackend_p.h"

#include <functional>
#include <memory>
#include <utility>

namespace NativeExtras {

// A Sheet's backend while a test runs: it shows nothing, moves no item and keeps what the
// sheet asked for. The sheet drops its backend when the sheet has gone, so a test holds the
// backend's Record, which outlives it, and plays the person and the system through it.
class TestSheetBackend : public SheetBackend
{
public:
    struct Record
    {
        Request shown;
        int shows = 0;
        int hides = 0; // all, `now` or not
        int hidesNow = 0;
        bool dismissible = true; // as shown, and as told since
        int dismissibleTold = 0; // after show()
        bool refuse = false; // show() answers false
        std::function<void()> duringShow; // called inside show(), as a focus handler would be
        bool dropped = false; // the sheet deleted the backend

        // A person sent the sheet away: it has gone from the screen. (The test plays the
        // backend's side of it: no backend that runs on a desktop knows a swipe.)
        void dismiss(Way way) const
        {
            // a copy, as the backends take one: the sheet may delete the backend meanwhile
            const std::function<void(Way)> told = backend ? backend->m_listener.dismissed : nullptr;
            if (told)
                told(way);
        }
        // the sheet has gone from the screen: after a hide(), or by itself
        void go() const
        {
            if (backend)
                backend->go();
        }

        TestSheetBackend *backend = nullptr;
    };

    // used by the sheet's next open(), and only there; the sheet owns it
    static std::shared_ptr<Record> install(Sheet *sheet)
    {
        auto *backend = new TestSheetBackend;
        backend->m_record->backend = backend;
        sheet->m_testBackend.reset(backend);
        return backend->m_record;
    }

    ~TestSheetBackend() override
    {
        m_record->backend = nullptr;
        m_record->dropped = true;
    }

    bool show(const Request &request, Listener listener) override
    {
        if (m_record->refuse)
            return false;
        m_record->shown = request;
        m_record->dismissible = request.dismissible;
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
    void setDismissible(bool dismissible) override
    {
        m_record->dismissible = dismissible;
        ++m_record->dismissibleTold;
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
