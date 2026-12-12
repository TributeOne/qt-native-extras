// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QObject>

#include <functional>

namespace NativeExtras {

// Tells whether a finger is down in any of the application's windows: `changed` is called
// with true at the first touch down and with false when the last finger lifts, when the
// touch is canceled and when the application is no longer active. One event filter on the
// application, which returns at the type check for every event that is not a touch.
class TouchActivity : public QObject
{
public:
    TouchActivity(std::function<void(bool)> changed, QObject *parent);

    bool isActive() const { return m_active; }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void setActive(bool active);

    std::function<void(bool)> m_changed;
    bool m_active = false;
};

} // namespace NativeExtras
