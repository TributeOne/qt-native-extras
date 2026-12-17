// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include "textloupe.h"
#include "textloupe_p.h"

#include <QStringList>

#include <memory>

namespace NativeExtras {

// A TextLoupe's system loupe while a test runs: it shows nothing and writes down each call,
// in window coordinates: "begin 30,120 caret 25,110 2x20", "move ...", "end"
class TestTextLoupeBackend : public TextLoupeBackend
{
public:
    // used by the next begin(), and only there; the TextLoupe owns it
    static TestTextLoupeBackend *install(TextLoupe *loupe, bool declines = false)
    {
        auto *backend = new TestTextLoupeBackend;
        backend->m_declines = declines;
        loupe->m_testBackend.reset(backend);
        return backend;
    }

    bool begin(QQuickItem *, QPointF point, QRectF caret, bool tracksCaret) override
    {
        calls->append(QStringLiteral("begin ") + text(point, caret)
                      + (tracksCaret ? QStringLiteral(" tracking") : QString()));
        return !m_declines;
    }
    void move(QPointF point, QRectF caret, bool tracksCaret) override
    {
        calls->append(QStringLiteral("move ") + text(point, caret)
                      + (tracksCaret ? QStringLiteral(" tracking") : QString()));
    }
    void end() override { calls->append(QStringLiteral("end")); }

    std::shared_ptr<QStringList> calls = std::make_shared<QStringList>(); // outlives the backend

private:
    static QString text(QPointF point, QRectF caret)
    {
        QString s = QStringLiteral("%1,%2").arg(point.x()).arg(point.y());
        if (!caret.isEmpty()) {
            s += QStringLiteral(" caret %1,%2 %3x%4")
                         .arg(caret.x())
                         .arg(caret.y())
                         .arg(caret.width())
                         .arg(caret.height());
        }
        return s;
    }

    bool m_declines = false;
};

} // namespace NativeExtras
