// SPDX-License-Identifier: BSD-3-Clause
#include "touchprecision_p.h"

#include <QEventPoint>
#include <QWindow>

#include <algorithm>

namespace NativeExtras {

TouchPrecision *TouchPrecision::instance()
{
    static TouchPrecision precision;
    return &precision;
}

void TouchPrecision::start()
{
    if (m_started)
        return;
    m_started = true;
    startRecordingTouches();
}

void TouchPrecision::record(quint64 eventTimestamp, QPointF position, double timestamp)
{
    m_records[m_count++ % m_records.size()] = { eventTimestamp, position, timestamp };
}

std::optional<TouchPrecision::Exact> TouchPrecision::find(const QEventPoint &point,
                                                          const QWindow *window) const
{
    if (m_count == 0 || !window)
        return std::nullopt;
    return find(point.timestamp(), window->mapFromGlobal(point.globalPosition()));
}

std::optional<TouchPrecision::Exact> TouchPrecision::find(quint64 eventTimestamp,
                                                          QPointF windowPosition) const
{
    // the newest first: a second event in the same millisecond is the one Qt delivers last,
    // and both lie in the same place or round apart
    for (size_t i = 0; i < std::min(m_count, m_records.size()); ++i) {
        const Record &record = m_records[(m_count - 1 - i) % m_records.size()];
        if (record.eventTimestamp != eventTimestamp)
            continue;
        const QPointF rounded = record.position.toPoint(); // as the plugin does
        const QPointF off = windowPosition - rounded;
        if (std::abs(off.x()) < 0.01 && std::abs(off.y()) < 0.01)
            return Exact { record.position - rounded, record.timestamp };
    }
    return std::nullopt;
}

} // namespace NativeExtras
