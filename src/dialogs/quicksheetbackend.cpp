// SPDX-License-Identifier: BSD-3-Clause
// The Sheet's backend made of Qt Quick Controls: a pane at the lower edge of the window's
// overlay, as wide as the window (quickcontainer_p.h). No grabber and no swipe: a person
// sends it away with a press beside it.
#include "quickcontainer_p.h"
#include "sheetbackend_p.h"

#include <utility>

namespace NativeExtras {

namespace {

class QuickSheetBackend : public SheetBackend
{
public:
    bool show(const Request &request, Listener listener) override
    {
        m_dismissible = request.dismissible;
        m_dismissed = std::move(listener.dismissed);
        m_container.closed = std::move(listener.closed);
        m_container.outsidePressed = [this] {
            if (!m_dismissible)
                return;
            // A person's dismissal is told when the sheet has gone: it goes at once, and its
            // own word of that is not passed on. A copy: what is told may delete this backend.
            const std::function<void(Way)> told = std::exchange(m_dismissed, nullptr);
            m_container.closed = nullptr;
            m_container.hide(true);
            if (told)
                told(Way::OutsidePress);
        };
        return m_container.show(request.content, request.anchor, request.owner,
                                { { QStringLiteral("boxWidth"), 0.0 },
                                  { QStringLiteral("margin"), 0.0 },
                                  { QStringLiteral("atBottom"), true },
                                  { QStringLiteral("paneName"), QStringLiteral("sheetContainer") },
                                  { QStringLiteral("dimName"), QStringLiteral("sheetDim") } },
                                "Sheet");
    }

    void hide(bool now) override { m_container.hide(now); }
    void setDismissible(bool dismissible) override { m_dismissible = dismissible; }

private:
    QuickContainer m_container;
    std::function<void(Way)> m_dismissed;
    bool m_dismissible = true;
};

} // namespace

std::unique_ptr<SheetBackend> createQuickSheetBackend()
{
    return std::make_unique<QuickSheetBackend>();
}

} // namespace NativeExtras
