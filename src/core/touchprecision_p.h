// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QEvent>
#include <QList>
#include <QPointF>
#include <QPointer>
#include <QVector2D>

#include <array>
#include <optional>

class QEventPoint;
class QPointingDevice;
class QTouchEvent;
class QWindow;

namespace NativeExtras {

// Where a finger really was. Qt's iOS plugin rounds every touch to whole points and its time
// to whole milliseconds (quiview.mm:446 and getTimeStamp(), Qt 6.11.3), up to half a point and
// a millisecond off: at 120 Hz the content under a slow finger then moves in uneven steps, and
// the speed of a fling is measured from them. The platform part (touchprecision_ios.mm) records
// the touches as the system reports them, and find() gives what a point of a Qt event lost.
// Elsewhere nothing is recorded: the other platforms do not round.
//
// start() also corrects the touch events themselves: an application event filter puts the
// exact position, press position and velocity into the points of every touch event to a
// QQuickWindow, before Qt Quick delivers it (correct(), docs/decisions/0042). Without a
// record nothing changes, nor for a replay (isReplay: a press held back and sent again).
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

    // Starts recording and correcting (once); called by what needs exact positions. The
    // correction is an application event filter, and Qt asks the application's filters last
    // installed first: every call puts it ahead of the filters installed so far, so code
    // that installs an application filter which reads touch positions calls start() after.
    void start();

    // Whether a touch event to a QQuickWindow is a replay: a copy of an event that was seen
    // already, sent again with QCoreApplication::sendEvent by an item that held the press
    // back (PlatformScroller, a style's swipe row). Such a copy brings no news of the finger:
    // the correction leaves it, and PlatformScroller and HeldPresses do not take it for a new
    // touch. A replay is
    // - any event sent while a Replaying lives (the toolkit marks its own replays);
    // - a TouchBegin that is not spontaneous and whose pressed points all repeat a press seen
    //   before: same device, point id and timestamp (a copy keeps the original's);
    // - after such a TouchBegin, the device's events that are not spontaneous and no newer
    //   than the last event seen (the copy of the release that goes with it).
    // Every other event is real, also one that is not spontaneous: a host that forwards the
    // touches to its window (QQuickWidget, an embedder on QQuickRenderControl) sends each with
    // QCoreApplication::sendEvent, with its own new timestamp. A cancel is never a replay.
    // The correction's filter classifies each event before anyone else asks; isReplay() reads
    // that, for the event being delivered or one around it.
    bool isReplay(const QTouchEvent *event) const;
    void classify(const QTouchEvent *event); // the filter's, before correct()

    // While one lives, the touch events sent are the toolkit's own replays
    class Replaying
    {
    public:
        Replaying();
        ~Replaying();
        Q_DISABLE_COPY_MOVE(Replaying)
    };

    // A touch as the system reports it: the timestamp Qt will give its event, the position
    // in the view before Qt rounds it, and its time.
    void record(quint64 eventTimestamp, QPointF position, double timestamp);

    // What is known of the point, whose event went to `window`. The point is found by its
    // event's time and by where its position rounds to, so two fingers in one event are told
    // apart unless they lie within a point of each other. A point that correct() has already
    // put at its exact position is found too, with no offset left.
    std::optional<Exact> find(const QEventPoint &point, const QWindow *window) const;
    std::optional<Exact> find(quint64 eventTimestamp, QPointF windowPosition) const;

    // Puts the exact positions and a velocity from them into the points of a touch event to
    // `window`, and into the device's persistent points, before the event is delivered. A
    // replay (isReplay) is left as it is. The velocity follows Qt's rules on the exact numbers.
    void correct(QTouchEvent *event, const QWindow *window);

private:
    // a finger's exact global position, where it was before that position last changed
    // (Qt's last position), the time of its last event and the velocity from them (Qt's
    // rules, see correct())
    struct Track {
        const QPointingDevice *device = nullptr;
        int id = -1;
        QPointF global;
        QPointF last;
        double timestamp = 0;
        QVector2D velocity;
    };
    Track *track(const QPointingDevice *device, int id);
    void forget(const QPointingDevice *device, int id);
    QList<Track> m_tracks;

    struct Record {
        quint64 eventTimestamp = 0;
        QPointF position;
        double timestamp = 0;
    };
    // the events on their way through Qt's queue are few; ten fingers at once fit several times
    std::array<Record, 64> m_records;
    size_t m_count = 0; // ever recorded
    // the replay classification (isReplay)
    struct Press {
        const QPointingDevice *device = nullptr;
        int id = -1;
        quint64 timestamp = 0;
    };
    std::array<Press, 16> m_presses; // the last presses seen, of real events
    size_t m_pressCount = 0;
    struct DeviceState {
        const QPointingDevice *device = nullptr;
        quint64 lastTimestamp = 0; // of the last real event
        bool replaying = false;    // a replayed press came since
    };
    DeviceState &deviceState(const QPointingDevice *device);
    QList<DeviceState> m_devices;
    struct Classified {
        const QEvent *event = nullptr; // compared only, with type and time against reuse
        QEvent::Type type = QEvent::None;
        quint64 timestamp = 0;
        bool replay = false;
    };
    std::array<Classified, 8> m_classified; // the events being delivered, nested ones too
    size_t m_classifiedCount = 0;
    int m_replaying = 0;

    bool m_started = false;
    QPointer<QObject> m_correction; // the event filter, a child of the application
};

void startRecordingTouches(); // the platform part

} // namespace NativeExtras
