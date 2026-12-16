// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include "alert.h"
#include "alertbackend_p.h"

#include <functional>
#include <utility>

namespace NativeExtras {

// An Alert's backend while a test runs: it shows nothing and keeps what the alert asked for.
// choose() plays the user's choice.
class TestAlertBackend : public AlertBackend
{
public:
    // used by the alert's next open(), and only there; the alert owns it
    static TestAlertBackend *install(Alert *alert)
    {
        auto *backend = new TestAlertBackend;
        alert->m_testBackend.reset(backend);
        return backend;
    }

    void show(const Request &request, std::function<void(int)> finished) override
    {
        shown = request;
        ++shows;
        m_finished = std::move(finished);
    }
    void hide() override
    {
        ++hides;
        m_finished = nullptr;
    }

    // the user chose button `index`, -1: none
    void choose(int index)
    {
        if (auto finished = std::exchange(m_finished, nullptr))
            finished(index);
    }

    Request shown;
    int shows = 0;
    int hides = 0;

private:
    std::function<void(int)> m_finished;
};

} // namespace NativeExtras
