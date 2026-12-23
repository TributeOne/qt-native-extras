// SPDX-License-Identifier: BSD-3-Clause
// Where the native sheet puts Qt's view (src/dialogs/sheetmotion_p.h): the function its
// alignment calls, for the places a sheet was measured at on an iPhone 15 Pro Max (window
// 430 x 932 points, 3 pixels a point), and the rules it has to keep at any place. What the
// system does with the sheet between two places is the phone's to show.
#include "sheetmotion_p.h"

#include <QtTest/QtTest>

#include <limits>

using NativeExtras::SheetMotion::contentFrame;

namespace {

const double noKeyboard = std::numeric_limits<double>::max();

bool isWhole(double value)
{
    return value == std::round(value);
}

// the rules, for one place of the sheet; an empty text where all hold
QString brokenRule(const QRectF &sheet, double keyboardTop)
{
    const QRectF frame = contentFrame(sheet, keyboardTop);
    const double shownBottom = std::min(sheet.bottom(), keyboardTop);
    const auto told = [&](const char *rule) {
        return QStringLiteral("%1: sheet %2, %3 to %4, %5, keyboard %6; view %7, %8 to %9, %10")
                .arg(QLatin1StringView(rule))
                .arg(sheet.left()).arg(sheet.top()).arg(sheet.right()).arg(sheet.bottom())
                .arg(keyboardTop)
                .arg(frame.left()).arg(frame.top()).arg(frame.right()).arg(frame.bottom());
    };
    if (!isWhole(frame.left()) || !isWhole(frame.top()) || !isWhole(frame.width())
        || !isWhole(frame.height())) {
        return told("not on whole points");
    }
    // no line of bare sheet above the view, beyond the hair
    if (frame.top() > sheet.top() + 0.011)
        return told("begins below the sheet's upper edge");
    if (frame.top() <= sheet.top() - 1)
        return told("begins a point or more above the sheet");
    if (frame.height() < 1)
        return told("less than a point high");
    // where the keyboard leaves the sheet no point, the floor of one point decides
    if (shownBottom - sheet.top() >= 1) {
        if (frame.bottom() < shownBottom - 0.011)
            return told("ends above what shows of the sheet");
        if (frame.bottom() >= shownBottom + 1)
            return told("ends a point or more below what shows of the sheet");
    }
    if (std::abs(frame.left() - sheet.left()) > 0.5
        || std::abs(frame.right() - sheet.right()) > 0.5) {
        return told("more than half a point off sideways");
    }
    return {};
}

} // namespace

class SheetMotionTest : public QObject
{
    Q_OBJECT

private slots:
    void a_measured_place_gives_the_rectangle_qt_had_there_data();
    void a_measured_place_gives_the_rectangle_qt_had_there();
    void the_rules_hold_at_every_pixel_a_sheet_passes();
    void the_keyboard_cuts_the_view_at_its_edge();
    void a_whole_point_missed_by_a_hair_is_that_point();
    void the_view_is_a_point_high_at_least();
    void sideways_each_edge_takes_its_nearest_whole_point();
};

// The sheet's rectangle in the window as the alignment read it on the phone (the model's,
// 0.01 points exact), the keyboard's upper edge, and the geometry Qt's window had after:
// records of 2026-12-23, an info sheet of an app and a sheet of rows with a text field.
void SheetMotionTest::a_measured_place_gives_the_rectangle_qt_had_there_data()
{
    QTest::addColumn<QRectF>("sheet");
    QTest::addColumn<double>("keyboardTop");
    QTest::addColumn<QRectF>("view");
    QTest::newRow("floating at rest")
            << QRectF(8, 429.13, 414, 494.87) << noKeyboard << QRectF(8, 429, 414, 495);
    QTest::newRow("low, while its rows load")
            << QRectF(8, 771.88, 414, 152.12) << noKeyboard << QRectF(8, 771, 414, 153);
    QTest::newRow("dragged beyond its height, on the way")
            << QRectF(8, 408.27, 414, 515.73) << noKeyboard << QRectF(8, 408, 414, 516);
    QTest::newRow("dragged beyond its height, 180 points of finger")
            << QRectF(8, 382.59, 414, 541.41) << noKeyboard << QRectF(8, 382, 414, 542);
    QTest::newRow("a lower sheet at rest")
            << QRectF(8, 596.65, 414, 327.35) << noKeyboard << QRectF(8, 596, 414, 328);
    QTest::newRow("a lower sheet dragged beyond its height")
            << QRectF(8, 548.83, 414, 375.17) << noKeyboard << QRectF(8, 548, 414, 376);
    QTest::newRow("with more rows")
            << QRectF(8, 481.12, 414, 442.88) << noKeyboard << QRectF(8, 481, 414, 443);
    QTest::newRow("full") << QRectF(0, 59, 430, 873) << noKeyboard << QRectF(0, 59, 430, 873);
    QTest::newRow("lifted by the keyboard")
            << QRectF(8, 262.56, 414, 661.44) << 585.0 << QRectF(8, 262, 414, 323);
}

void SheetMotionTest::a_measured_place_gives_the_rectangle_qt_had_there()
{
    QFETCH(QRectF, sheet);
    QFETCH(double, keyboardTop);
    QFETCH(QRectF, view);
    QCOMPARE(contentFrame(sheet, keyboardTop), view);
    const QString broken = brokenRule(sheet, keyboardTop);
    QVERIFY2(broken.isEmpty(), qPrintable(broken));
}

// Constructed, not measured: a floating sheet (414 of 430 points wide, its lower edge at
// 924) whose upper edge goes through every pixel of the way a finger drags it, and a full
// one. No place measured lies off these lines; the system moves a sheet in pixels, a third
// of a point here.
void SheetMotionTest::the_rules_hold_at_every_pixel_a_sheet_passes()
{
    for (const double keyboardTop : { noKeyboard, 898.0, 585.0 }) {
        for (int pixel = 59 * 3; pixel < 923 * 3; ++pixel) {
            const double top = pixel / 3.0;
            QString broken = brokenRule(QRectF(QPointF(8, top), QPointF(422, 924)), keyboardTop);
            QVERIFY2(broken.isEmpty(), qPrintable(broken));
            broken = brokenRule(QRectF(QPointF(0, top), QPointF(430, 932)), keyboardTop);
            QVERIFY2(broken.isEmpty(), qPrintable(broken));
        }
    }
}

// the measured sheet over the measured keyboard: the view ends at the keyboard's edge, not
// at the sheet's, 339 points higher; with the keyboard's edge on a pixel (constructed) on
// the whole point below it
void SheetMotionTest::the_keyboard_cuts_the_view_at_its_edge()
{
    const QRectF sheet(8, 262.56, 414, 661.44);
    QCOMPARE(contentFrame(sheet, 585).bottom(), 585.0);
    QCOMPARE(contentFrame(sheet, noKeyboard).bottom(), 924.0);
    QCOMPARE(contentFrame(sheet, 585 + 1 / 3.0).bottom(), 586.0);
    // a keyboard below the sheet's lower edge cuts nothing
    QCOMPARE(contentFrame(sheet, 924.5).bottom(), 924.0);
}

// Constructed: the transforms of a floating sheet leave a whole point a hair short or
// beyond (the measured left edge read 8.0000000000000053). The view is not a point higher
// or lower for it: an item that just fits would come to scroll, or lose a point.
void SheetMotionTest::a_whole_point_missed_by_a_hair_is_that_point()
{
    QCOMPARE(contentFrame(QRectF(QPointF(8.0000000000000053, 58.9999999), QPointF(422, 924)),
                          noKeyboard),
             QRectF(8, 59, 414, 865));
    QCOMPARE(contentFrame(QRectF(QPointF(8, 59), QPointF(421.9999999, 924.0000001)), noKeyboard),
             QRectF(8, 59, 414, 865));
    QCOMPARE(contentFrame(QRectF(8, 59, 414, 865), 585.0000001).bottom(), 585.0);
}

// Constructed: a keyboard whose edge is at or above the sheet's upper edge leaves the view
// nothing. Qt's window keeps a point, so that it stays a window with a size.
void SheetMotionTest::the_view_is_a_point_high_at_least()
{
    const QRectF sheet(8, 596.65, 414, 327.35);
    QCOMPARE(contentFrame(sheet, 596.65), QRectF(8, 596, 414, 1));
    QCOMPARE(contentFrame(sheet, 300), QRectF(8, 596, 414, 1));
    QCOMPARE(contentFrame(sheet, 597.2), QRectF(8, 596, 414, 2));
}

// Constructed: every measured sheet was a whole number of points wide. Each edge is
// rounded by itself, so that neither is more than half a point off.
void SheetMotionTest::sideways_each_edge_takes_its_nearest_whole_point()
{
    QCOMPARE(contentFrame(QRectF(QPointF(7.4, 59), QPointF(421.8, 924)), noKeyboard),
             QRectF(7, 59, 415, 865));
}

QTEST_APPLESS_MAIN(SheetMotionTest)
#include "sheetmotiontest.moc"
