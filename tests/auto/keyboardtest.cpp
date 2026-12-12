// SPDX-License-Identifier: BSD-3-Clause
// Keyboard's inset: the port of Flutter's iOS keyboard following (keyboardinset.cpp) against
// the reference tools/keyboard_ref.py, its decisions on successive notifications, and the
// Keyboard singleton running the inset on the frame clock. The iOS backend (the
// notifications, the hidden view's animation, Qt's window scroll) is checked on the
// simulator and on a device. Runs offscreen.
#include "frameclock.h"
#include "keyboard.h"
#include "keyboardinset_p.h"

#include <QGuiApplication>
#include <QSignalSpy>
#include <QTest>

Q_DECLARE_METATYPE(NativeExtras::KeyboardSpring)

namespace NativeExtras {

using Action = KeyboardInsetAnimation::Action;

// UIKit's keyboard spring on iPhone (the defaults of keyboard_ref.py)
static const KeyboardSpring kKeyboardSpring { 1000, 500, 3, 0 };

class KeyboardTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void springMatchesReference_data();
    void springMatchesReference();
    void modeMatchesReference_data();
    void modeMatchesReference();
    void insetMatchesReference();
    void animationDecisions();
    void animationRunsTheSpring();
    void staleAnimationEndIsIgnored();
    void keyboardFollowsTheClock();
    void keyboardSampledAnimation();
    void followsCursorProperty();
};

void KeyboardTest::springMatchesReference_data()
{
    QTest::addColumn<KeyboardSpring>("spring");
    QTest::addColumn<double>("from");
    QTest::addColumn<double>("to");
    QTest::addColumn<QList<double>>("expected"); // every 50 ms from 0 to 500 ms

    // python3 tools/keyboard_ref.py spring --from 0 --to 336 --dt 50 --duration 500
    QTest::newRow("keyboard shows")
            << kKeyboardSpring << 0.0 << 336.0
            << QList<double> { 0, 78.029445492, 183.045539016, 254.775818656, 295.438729173,
                               316.52488444, 326.900878671, 331.83317044, 334.120968096,
                               335.162893216, 335.630728907 };
    // python3 tools/keyboard_ref.py spring --from 336 --to 0 --stiffness 100 --damping 10
    //     --mass 1 --velocity 200 --dt 50 --duration 500
    QTest::newRow("underdamped")
            << KeyboardSpring { 100, 10, 1, 200 } << 336.0 << 0.0
            << QList<double> { 336, 308.466664989, 232.329395442, 141.382997015, 58.978579282,
                               -2.366620875, -39.118348969, -53.871808976, -52.439847782,
                               -41.466852423, -26.821278791 };
}

void KeyboardTest::springMatchesReference()
{
    QFETCH(KeyboardSpring, spring);
    QFETCH(double, from);
    QFETCH(double, to);
    QFETCH(QList<double>, expected);
    const KeyboardSpringCurve curve(spring, from, to);
    for (qsizetype i = 0; i < expected.size(); ++i) {
        const double t = i * 0.05;
        if (qAbs(curve.valueAt(t) - expected[i]) > 1e-8)
            QFAIL(qPrintable(QStringLiteral("t=%1 s: %2, reference %3")
                                     .arg(t).arg(curve.valueAt(t), 0, 'f', 9)
                                     .arg(expected[i], 0, 'f', 9)));
    }
}

void KeyboardTest::modeMatchesReference_data()
{
    QTest::addColumn<int>("notification");
    QTest::addColumn<QRectF>("frame");
    QTest::addColumn<QString>("expected");

    // python3 tools/keyboard_ref.py mode --frame ... --screen 390 844 [--hide] [--change]
    const auto show = int(KeyboardNotification::WillShow);
    const auto change = int(KeyboardNotification::WillChangeFrame);
    const auto hide = int(KeyboardNotification::WillHide);
    QTest::newRow("docked") << show << QRectF(0, 508, 390, 336) << "docked";
    QTest::newRow("dragged") << change << QRectF() << "ignored";
    QTest::newRow("shortcuts bar dropped") << show << QRectF() << "floating";
    QTest::newRow("floating") << show << QRectF(20, 300, 350, 300) << "floating";
    QTest::newRow("below the screen") << show << QRectF(0, 844, 390, 336) << "hidden";
    QTest::newRow("will hide") << hide << QRectF(0, 508, 390, 336) << "hidden";
    QTest::newRow("no width") << show << QRectF(0, 508, 0, 336) << "hidden";
}

void KeyboardTest::modeMatchesReference()
{
    QFETCH(int, notification);
    QFETCH(QRectF, frame);
    QFETCH(QString, expected);
    const auto kind = KeyboardNotification(notification);
    QString mode;
    if (keyboardNotificationIgnored(kind, frame)) {
        mode = QStringLiteral("ignored");
    } else {
        switch (keyboardMode(kind, frame, QSizeF(390, 844))) {
        case KeyboardMode::Docked: mode = QStringLiteral("docked"); break;
        case KeyboardMode::Floating: mode = QStringLiteral("floating"); break;
        case KeyboardMode::Hidden: mode = QStringLiteral("hidden"); break;
        }
    }
    QCOMPARE(mode, expected);
}

void KeyboardTest::insetMatchesReference()
{
    // python3 tools/keyboard_ref.py inset --frame 0 508 390 336 --view 0 0 390 844  -> 336
    QCOMPARE(keyboardInset(QRectF(0, 508, 390, 336), QRectF(0, 0, 390, 844),
                           KeyboardMode::Docked), 336.0);
    // ... --view 0 100 390 600  -> 192
    QCOMPARE(keyboardInset(QRectF(0, 508, 390, 336), QRectF(0, 100, 390, 600),
                           KeyboardMode::Docked), 192.0);
    QCOMPARE(keyboardInset(QRectF(20, 300, 350, 300), QRectF(0, 0, 390, 844),
                           KeyboardMode::Floating), 0.0);
}

void KeyboardTest::animationDecisions()
{
    KeyboardInsetAnimation a;
    QCOMPARE(a.change(336, KeyboardMode::Docked, 0.5, true), Action::Start);
    QVERIFY(a.isRunning());
    // the will-change-frame notification that follows will-show with the same frame
    QCOMPARE(a.change(336, KeyboardMode::Docked, 0.5, true), Action::None);
    // the same direction while running, without a spring: the sampled animation goes on
    QCOMPARE(a.change(380, KeyboardMode::Docked, 0.25, true), Action::None);
    QCOMPARE(a.target(), 380.0);
    // with a spring it gets the new end value
    a.setSpring(kKeyboardSpring);
    QCOMPARE(a.change(400, KeyboardMode::Docked, 0.25, true), Action::Retarget);
    // the other direction starts a new animation from where the inset is
    const quint64 before = a.generation();
    a.tick(100);
    QCOMPARE(a.change(0, KeyboardMode::Hidden, 0.25, false), Action::Start);
    QVERIFY(a.generation() > before);
    QVERIFY(!a.hasSpring());
    // hidden at once without animation (a password manager's prompt)
    QCOMPARE(a.change(0, KeyboardMode::Hidden, 0, false), Action::Jump);
    QVERIFY(!a.isRunning());
    QCOMPARE(a.value(), 0.0);
}

void KeyboardTest::animationRunsTheSpring()
{
    KeyboardInsetAnimation a;
    QCOMPARE(a.change(336, KeyboardMode::Docked, 0.5, true), Action::Start);
    a.setSpring(kKeyboardSpring);
    // the first tick is the start
    QCOMPARE(a.tick(1000), 0.0);
    QVERIFY(qAbs(a.tick(1100) - 183.045539016) < 1e-8);
    QVERIFY(qAbs(a.tick(1250) - 316.52488444) < 1e-8);
    a.finish(a.generation());
    QVERIFY(!a.isRunning());
    QCOMPARE(a.value(), 336.0);
    QCOMPARE(a.tick(2000), 336.0);
    // hiding starts from the shown value
    QCOMPARE(a.change(0, KeyboardMode::Hidden, 0.5, false), Action::Start);
    a.setSpring(kKeyboardSpring);
    QCOMPARE(a.tick(3000), 336.0);
    QVERIFY(qAbs(a.tick(3100) - (336 - 183.045539016)) < 1e-8);
}

void KeyboardTest::staleAnimationEndIsIgnored()
{
    KeyboardInsetAnimation a;
    a.change(336, KeyboardMode::Docked, 0.5, true);
    const quint64 first = a.generation();
    a.tick(10, 40.0);
    a.change(0, KeyboardMode::Hidden, 0.5, false);
    // the first animation's completion arrives after it was replaced
    a.finish(first);
    QVERIFY(a.isRunning());
    QCOMPARE(a.value(), 40.0);
}

void KeyboardTest::keyboardFollowsTheClock()
{
    Keyboard keyboard;
    QSignalSpy inset(&keyboard, &Keyboard::insetChanged);
    QSignalSpy target(&keyboard, &Keyboard::targetInsetChanged);
    QSignalSpy visible(&keyboard, &Keyboard::visibleChanged);
    QSignalSpy duration(&keyboard, &Keyboard::animationDurationChanged);

    QCOMPARE(keyboard.change(336, KeyboardMode::Docked, 0.25, true, true), Action::Start);
    keyboard.setSpring(kKeyboardSpring);
    QCOMPARE(keyboard.targetInset(), 336.0);
    QVERIFY(keyboard.isVisible());
    QCOMPARE(keyboard.animationDuration(), 250);
    QCOMPARE(target.size(), 1);
    QCOMPARE(visible.size(), 1);
    QCOMPARE(duration.size(), 1);
    QVERIFY(FrameClock::instance()->isSubscribed(&keyboard));

    // the frame clock moves it up, frame by frame, without passing the target
    QTRY_VERIFY(keyboard.inset() > 300);
    QVERIFY(inset.size() >= 2);
    QVERIFY(keyboard.inset() <= 336);
    keyboard.finish(keyboard.generation());
    QCOMPARE(keyboard.inset(), 336.0);
    QVERIFY(!FrameClock::instance()->isSubscribed(&keyboard));

    QCOMPARE(keyboard.change(0, KeyboardMode::Hidden, 0, false, false), Action::Jump);
    QCOMPARE(keyboard.inset(), 0.0);
    QVERIFY(!keyboard.isVisible());
    QVERIFY(!FrameClock::instance()->isSubscribed(&keyboard));
}

void KeyboardTest::keyboardSampledAnimation()
{
    Keyboard keyboard;
    QCOMPARE(keyboard.change(300, KeyboardMode::Docked, 0.25, true, true), Action::Start);
    qreal layer = 0;
    keyboard.setSampler([&layer]() -> std::optional<qreal> { return layer; });
    layer = 120;
    QTRY_COMPARE(keyboard.inset(), 120.0);
    layer = 260;
    QTRY_COMPARE(keyboard.inset(), 260.0);
    keyboard.finish(keyboard.generation());
    QCOMPARE(keyboard.inset(), 300.0);
}

void KeyboardTest::followsCursorProperty()
{
    Keyboard keyboard;
    QSignalSpy spy(&keyboard, &Keyboard::followsCursorChanged);
    QVERIFY(keyboard.followsCursor());
    keyboard.setFollowsCursor(false);
    keyboard.setFollowsCursor(false);
    QVERIFY(!keyboard.followsCursor());
    QCOMPARE(spy.size(), 1);
    keyboard.setFollowsCursor(true);
    QCOMPARE(spy.size(), 2);
}

} // namespace NativeExtras

QTEST_MAIN(NativeExtras::KeyboardTest)
#include "keyboardtest.moc"
