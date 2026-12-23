// SPDX-License-Identifier: BSD-3-Clause
// The GlassBox's backend made of Qt Quick Controls: a pane in the middle of the window's
// overlay, as wide as the native box (quickcontainer_p.h).
#include "glassboxbackend_p.h"
#include "quickcontainer_p.h"

#include <utility>

namespace NativeExtras {

namespace {

class QuickGlassBoxBackend : public GlassBoxBackend
{
public:
    bool show(const Request &request, Listener listener) override
    {
        m_container.outsidePressed = std::move(listener.outsidePressed);
        m_container.closed = std::move(listener.closed);
        return m_container.show(request.content, request.anchor, request.owner,
                                { { QStringLiteral("boxWidth"), glassBoxWidth },
                                  { QStringLiteral("margin"), glassBoxMargin },
                                  { QStringLiteral("atBottom"), false },
                                  { QStringLiteral("paneName"),
                                    QStringLiteral("glassBoxContainer") },
                                  { QStringLiteral("dimName"), QStringLiteral("glassBoxDim") } },
                                "GlassBox");
    }

    void hide(bool now) override { m_container.hide(now); }

private:
    QuickContainer m_container;
};

} // namespace

std::unique_ptr<GlassBoxBackend> createQuickGlassBoxBackend()
{
    return std::make_unique<QuickGlassBoxBackend>();
}

} // namespace NativeExtras
