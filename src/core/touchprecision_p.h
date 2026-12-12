// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QPointF>

#include <array>
#include <optional>

class QEventPoint;
class QWindow;

namespace NativeExtras {

// Where a finger really was. Qt's iOS plugin rounds every touch to whole points and its time
// to whole milliseconds (quiview.mm:446 and getTimeStamp(), Qt 6.11.3), up to half a point and
// a millisecond off: at 120 Hz the content under a slow finger then moves in uneven steps, and
// the speed of a fling is measured from them. The platform part (touchprecision_ios.mm) records
// the touches as the system reports them, and find() gives what a point of a Qt event lost.
// Elsewhere nothing is recorded: the other platforms do not round.
//
// GUI thread only.
class TouchPrecision
{
public:
    struct Exact {
        QPointF offset;   // to add to the point's position, in any untransformed coordinates
        double timestamp; // ms, on the clock of the event's own timestamp
    };

    static TouchPrecision *instance();

    // starts recording (once); called by what needs exact positions
    void start();

    // A touch as the system reports it: the timestamp Qt will give its event, the position
    // in the view before Qt rounds it, and its time.
    void record(quint64 eventTimestamp, QPointF position, double timestamp);

    // What is known of the point, whose event went to `window`. The point is found by its
    // event's time and by where its position rounds to, so two fingers in one event are told
    // apart unless they lie within a point of each other.
    std::optional<Exact> find(const QEventPoint &point, const QWindow *window) const;
    std::optional<Exact> find(quint64 eventTimestamp, QPointF windowPosition) const;

private:
    struct Record {
        quint64 eventTimestamp = 0;
        QPointF position;
        double timestamp = 0;
    };
    // the events on their way through Qt's queue are few; ten fingers at once fit several times
    std::array<Record, 64> m_records;
    size_t m_count = 0; // ever recorded
    bool m_started = false;
};

void startRecordingTouches(); // the platform part

} // namespace NativeExtras
