// SPDX-License-Identifier: BSD-3-Clause
#include "touchprecision_p.h"

#include <QEventPoint>
#include <QGuiApplication>
#include <QPointingDevice>
#include <QQuickWindow>
#include <QTouchEvent>
#include <QWindow>

// Private API of Qt Gui, as of Qt 6.11.3: QMutableEventPoint (qeventpoint_p.h) to set a
// point's positions and velocity, QPointingDevicePrivate (qpointingdevice_p.h) for the
// device's persistent points. Recheck both, and touchcorrectiontest.cpp, at every Qt upgrade.
#include <private/qeventpoint_p.h>
#include <private/qpointingdevice_p.h>

#include <algorithm>

namespace NativeExtras {

namespace {

// Corrects the touch events to a QQuickWindow before the window handles them. An
// application event filter runs before every filter of the window and before
// QQuickWindow::event, from which QQuickDeliveryAgent delivers; Qt Gui sends the event from
// QGuiApplicationPrivate::processTouchEvent once it has updated the device's persistent
// points, so the correction comes after Qt's own bookkeeping and before any item. Among the
// application's filters the one installed last runs first: start() keeps this one ahead of
// the toolkit's own (PlatformScroller's WindowPointerFilter, HeldPresses), which read the
// touch's positions from the application's filters too.
class TouchCorrection : public QObject
{
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::TouchBegin:
        case QEvent::TouchUpdate:
        case QEvent::TouchEnd:
        case QEvent::TouchCancel:
            // the events the delivery agent sends on to the items have items as receivers
            if (auto *window = qobject_cast<QQuickWindow *>(watched)) {
                auto *touch = static_cast<QTouchEvent *>(event);
                TouchPrecision::instance()->classify(touch);
                TouchPrecision::instance()->correct(touch, window);
            }
            break;
        default:
            break;
        }
        return false;
    }
};

// Qt's weight of the newest velocity (QMutableEventPoint::setTimestamp, Qt 6.11.3). The rest
// goes to the velocity the event point had before, which QMutableEventPoint::update() has
// just set to the platform's: none on iOS. So Qt's velocity is 0.7 of the newest one.
constexpr float kNewestWeight = 0.7f;

} // namespace

TouchPrecision *TouchPrecision::instance()
{
    static TouchPrecision precision;
    return &precision;
}

void TouchPrecision::start()
{
    if (!m_started) {
        m_started = true;
        startRecordingTouches();
    }
    // a child of the application: gone with it, made again under the next one (a test
    // runner or an embedder that makes its application again)
    if (!m_correction)
        m_correction = new TouchCorrection(qGuiApp);
    // moves it ahead of the filters installed since (QObject::installEventFilter)
    qGuiApp->installEventFilter(m_correction);
}

TouchPrecision::Replaying::Replaying()
{
    ++instance()->m_replaying;
}

TouchPrecision::Replaying::~Replaying()
{
    --instance()->m_replaying;
}

TouchPrecision::DeviceState &TouchPrecision::deviceState(const QPointingDevice *device)
{
    for (DeviceState &d : m_devices) {
        if (d.device == device)
            return d;
    }
    m_devices.append({ device, 0, false });
    return m_devices.last();
}

void TouchPrecision::classify(const QTouchEvent *event)
{
    const QPointingDevice *device = event->pointingDevice();
    DeviceState &state = deviceState(device);
    const quint64 timestamp = event->timestamp();
    bool replay = false;
    if (m_replaying > 0) {
        replay = true; // the toolkit's own (PlatformScroller's held press)
    } else if (event->spontaneous() || event->type() == QEvent::TouchCancel) {
        replay = false;
    } else if (event->type() == QEvent::TouchBegin) {
        // a press that was seen already: same finger, same time
        bool pressed = false;
        replay = true;
        for (const QEventPoint &point : event->points()) {
            if (point.state() != QEventPoint::State::Pressed)
                continue;
            pressed = true;
            const auto seen = std::find_if(m_presses.begin(), m_presses.end(), [&](const Press &p) {
                return p.device == device && p.id == point.id() && p.timestamp == timestamp;
            });
            replay = replay && seen != m_presses.end();
        }
        replay = replay && pressed;
    } else {
        // the rest of a replayed sequence (its release), no newer than what was seen
        replay = state.replaying && timestamp <= state.lastTimestamp;
    }
    if (!replay) {
        state.lastTimestamp = std::max(state.lastTimestamp, timestamp);
        state.replaying = false;
        for (const QEventPoint &point : event->points()) {
            if (point.state() == QEventPoint::State::Pressed)
                m_presses[m_pressCount++ % m_presses.size()] = { device, point.id(), timestamp };
        }
    } else if (event->type() == QEvent::TouchBegin) {
        state.replaying = true;
    }
    const auto same = [&](const Classified &c) {
        return c.event == event && c.type == event->type() && c.timestamp == timestamp;
    };
    auto it = std::find_if(m_classified.begin(), m_classified.end(), same);
    if (it == m_classified.end())
        it = m_classified.begin() + (m_classifiedCount++ % m_classified.size());
    *it = { event, event->type(), timestamp, replay };
}

bool TouchPrecision::isReplay(const QTouchEvent *event) const
{
    for (const Classified &c : m_classified) {
        if (c.event == event && c.type == event->type() && c.timestamp == event->timestamp())
            return c.replay;
    }
    // not seen by the filter (not to a QQuickWindow): only the toolkit's own replay is known
    return m_replaying > 0 && !event->spontaneous();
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
    const auto at = [&](QPointF p) {
        const QPointF off = windowPosition - p;
        return std::abs(off.x()) < 0.01 && std::abs(off.y()) < 0.01;
    };
    // the newest first: a second event in the same millisecond is the one Qt delivers last,
    // and both lie in the same place or round apart
    for (size_t i = 0; i < std::min(m_count, m_records.size()); ++i) {
        const Record &record = m_records[(m_count - 1 - i) % m_records.size()];
        if (record.eventTimestamp != eventTimestamp)
            continue;
        // where the plugin rounds it to, or where correct() has put it back: then only the
        // exact time is left to give (a point holds whole milliseconds)
        if (at(record.position.toPoint()) || at(record.position))
            return Exact { record.position - windowPosition, record.timestamp };
    }
    return std::nullopt;
}

TouchPrecision::Track *TouchPrecision::track(const QPointingDevice *device, int id)
{
    for (Track &t : m_tracks) {
        if (t.device == device && t.id == id)
            return &t;
    }
    return nullptr;
}

void TouchPrecision::forget(const QPointingDevice *device, int id)
{
    // id -1: every finger of the device
    m_tracks.removeIf(
            [&](const Track &t) { return t.device == device && (id < 0 || t.id == id); });
}

void TouchPrecision::correct(QTouchEvent *event, const QWindow *window)
{
    if (m_count == 0) // nothing recorded: not iOS
        return;
    // Not a replay (isReplay: a press that PlatformScroller or a style's row held back and
    // sends again, and the rest of its sequence). A replay is no news of the finger: it holds
    // the positions of an earlier event, and its points share nothing with the device's
    // persistent ones, which belong to the event that Qt Gui is delivering now, perhaps the
    // very one in whose delivery the copy is sent. A touch that a host forwards (QQuickWidget)
    // is not spontaneous either, but real, and corrected.
    if (isReplay(event))
        return;
    const QPointingDevice *device = event->pointingDevice();
    if (event->type() == QEvent::TouchCancel) {
        forget(device, -1);
        return;
    }
    // the velocity is Qt's own, not the system's (no iOS touch reports one)
    const bool ownVelocity =
            device && !device->capabilities().testFlag(QInputDevice::Capability::Velocity);
    // the event's exact time, from any finger with a record (all of them have the same)
    std::optional<double> eventTime;
    for (const QEventPoint &point : event->points()) {
        if (const auto exact = find(point, window)) {
            eventTime = exact->timestamp;
            break;
        }
    }
    for (qsizetype i = 0; i < event->pointCount(); ++i) {
        QEventPoint &point = event->point(i);
        const QEventPoint::State state = point.state();
        Track *last = state == QEventPoint::State::Pressed ? nullptr : track(device, point.id());
        QPointF global;
        if (const auto exact = find(point, window)) {
            global = point.globalPosition() + exact->offset;
        } else if (last && window->mapFromGlobal(last->global).toPoint()
                           == window->mapFromGlobal(point.globalPosition()).toPoint()) {
            // a finger the system reported no move of (a stationary point beside a moving
            // one): it stays where it was, not at the whole point Qt kept
            global = last->global;
        } else {
            if (state == QEventPoint::State::Released || state == QEventPoint::State::Pressed)
                forget(device, point.id());
            continue;
        }
        const double timestamp = eventTime.value_or(double(point.timestamp()));

        // the event's point and the device's persistent one, from which Qt makes the next
        // event's point and which holds the press and grab positions; they may share their
        // data, so both get the same values. Private API of Qt 6.11.3 (QPointingDevicePrivate,
        // QMutableEventPoint): see the includes.
        QPointingDevicePrivate::EventPointData *persistent =
                device ? QPointingDevicePrivate::get(device)->queryPointById(point.id())
                       : nullptr;
        const auto set = [&](auto setter, const auto &value) {
            setter(point, value);
            if (persistent)
                setter(persistent->eventPoint, value);
        };
        // by the same amount in each of Qt's coordinates (no scale lies between them): Qt
        // Quick then localizes the exact scene position into every item
        const QPointF shift = global - point.globalPosition();
        const QPointF position = point.position() + shift;
        const QPointF scenePosition = point.scenePosition() + shift;
        set(QMutableEventPoint::setGlobalPosition, global);
        set(QMutableEventPoint::setScenePosition, scenePosition);
        set(QMutableEventPoint::setPosition, position);

        if (state == QEventPoint::State::Pressed) {
            set(QMutableEventPoint::setGlobalPressPosition, global);
            set(QMutableEventPoint::setGlobalLastPosition, global);
            if (ownVelocity)
                set(QMutableEventPoint::setVelocity, QVector2D());
            forget(device, point.id());
            m_tracks.append({ device, point.id(), global, global, timestamp, {} });
            continue;
        }
        if (!last) {
            // no exact press: Qt's press position and velocity stay until the next event
            m_tracks.append({ device, point.id(), global, global, timestamp, {} });
            continue;
        }
        // Qt's rules on the exact numbers (QMutableEventPoint::update and setTimestamp, Qt
        // 6.11.3): the last position is where the finger was before its position last
        // changed, the time runs from the last event of the finger, moved or not, and the
        // velocity is 0.7 of the way between the two over that time, none when no time
        // passed. On positions and times that happen to be whole, this is what stock Qt
        // reports (touchcorrectiontest.cpp, velocityAsQt). The press position needs no
        // care: Qt carries it on from the persistent point, where the press put it.
        if (global != last->global) {
            last->last = last->global;
            last->global = global;
        }
        const double dt = timestamp - last->timestamp;
        if (dt > 0) {
            last->velocity =
                    QVector2D(last->global - last->last) / float(dt) * 1000.0f * kNewestWeight;
            last->timestamp = timestamp;
        } else {
            last->velocity = {};
        }
        set(QMutableEventPoint::setGlobalLastPosition, last->last);
        if (ownVelocity)
            set(QMutableEventPoint::setVelocity, last->velocity);
        if (state == QEventPoint::State::Released)
            forget(device, point.id());
    }
}

} // namespace NativeExtras
