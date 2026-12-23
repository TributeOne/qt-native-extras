// SPDX-License-Identifier: BSD-3-Clause
// What VoiceOver's scroll gesture moves and how far (src/core/accessiblescroll_p.h): the
// rule, on Flickables of Qt Quick in a window. That the gesture arrives at it is iOS's and
// the phone's to show.
#include "accessiblescroll_p.h"

#include <QAccessible>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QtTest/QtTest>

#include <memory>

using namespace NativeExtras::AccessibleScroll;

namespace {

// A page: a label outside everything that scrolls; a list of 50 rows of 60 in 400; a
// plain Flickable with 1500 of text in 400; and a Flickable of 400 with 1000 of content
// that holds a short list (5 rows of 60 in 200) and a list that goes sideways. Beside
// them, each 100 wide: a list under a header of 40, a list of three rows of 1000, a grid
// of 30 cells in threes, a Flickable with a Repeater's 20 rows, a list that reuses its
// delegates, a Flickable with a handler of the app in it and one around it, and a list
// with a Behavior on its position.
const char scene[] = R"(
import QtQuick
Item {
    width: 1700; height: 500
    property string handled
    ListView {
        objectName: "headed"; x: 900; y: 50; width: 100; height: 400; model: 30
        header: Rectangle { objectName: "header"; width: 100; height: 40 }
        delegate: Item {
            required property int modelData
            objectName: "headedRow" + modelData; width: 100; height: 60
        }
    }
    ListView {
        objectName: "tall"; x: 1000; y: 50; width: 100; height: 400; model: 3
        delegate: Item {
            required property int index
            objectName: "tallRow" + index; width: 100; height: 1000
        }
    }
    GridView {
        objectName: "grid"; x: 1100; y: 50; width: 99; height: 400; model: 30
        cellWidth: 33; cellHeight: 60
        delegate: Item {
            required property int index
            objectName: "cell" + index; width: 33; height: 60
        }
    }
    Flickable {
        objectName: "repeated"; x: 1200; y: 50; width: 100; height: 400; contentHeight: 1200
        Repeater {
            model: 20
            Item {
                required property int index
                objectName: "repeatedRow" + index; y: index * 60; width: 100; height: 60
            }
        }
    }
    ListView {
        objectName: "reusing"; x: 1300; y: 50; width: 100; height: 400; model: 50
        reuseItems: true; cacheBuffer: 0
        delegate: Item {
            required property int index
            objectName: "reusingRow"; width: 100; height: 60
        }
    }
    Item {
        objectName: "handling"; x: 1400; y: 50; width: 100; height: 400
        Accessible.role: Accessible.Pane
        Accessible.onScrollDownAction: handled = "around down"
        Accessible.onScrollLeftAction: handled = "around left"
        Flickable {
            objectName: "handled"; width: 100; height: 400; contentHeight: 600
            Text { objectName: "plainText"; text: "plain" }
            Rectangle {
                objectName: "ownHandler"; y: 100; width: 100; height: 60
                Accessible.role: Accessible.Button
                Accessible.onScrollDownAction: handled = "own down"
                Accessible.onPreviousPageAction: handled = "own previous"
            }
        }
    }
    // as in a native sheet that floats: its window's content is shown smaller
    Item {
        x: 1600; y: 50; scale: 0.5; transformOrigin: Item.TopLeft
        ListView {
            objectName: "scaled"; width: 100; height: 400; model: 50
            delegate: Item {
                required property int index
                width: 100; height: 60
            }
        }
    }
    ListView {
        objectName: "eased"; x: 1500; y: 50; width: 100; height: 400; model: 50
        Behavior on contentY { NumberAnimation { duration: 100 } }
        delegate: Item {
            required property int index
            width: 100; height: 60
        }
    }
    Text { objectName: "outside"; text: "a title" }
    ListView {
        objectName: "list"; y: 50; width: 300; height: 400; model: 50
        delegate: Rectangle {
            id: row
            required property int index
            objectName: "row" + index; width: 300; height: 60
            Text { objectName: "label" + row.index; text: "Row " + row.index }
        }
    }
    Flickable {
        objectName: "text"; x: 300; y: 50; width: 300; height: 400; contentHeight: 1500
        Text { objectName: "paragraph"; y: 700; text: "far down" }
    }
    Flickable {
        objectName: "outer"; x: 600; y: 50; width: 300; height: 400; contentHeight: 1000
        ListView {
            objectName: "inner"; width: 300; height: 200; model: 5
            delegate: Text {
                required property int index
                objectName: "innerRow" + index; width: 300; height: 60; text: "Inner " + index
            }
        }
        ListView {
            objectName: "sideways"; y: 220; width: 300; height: 80; model: 20
            orientation: ListView.Horizontal
            delegate: Text {
                required property int index
                objectName: "tile" + index; width: 100; height: 80; text: "Tile " + index
            }
        }
    }
}
)";

} // namespace

class AccessibleScrollTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QAccessible::setActive(true); }
    void init();
    void cleanup();
    void outside_everything_that_scrolls_nothing_is_found();
    void a_row_and_what_is_in_it_find_their_list();
    void the_flickable_itself_counts();
    void a_list_at_its_end_is_not_found_that_way();
    void a_nested_list_has_the_gesture_until_its_end_then_the_one_around_it();
    void a_sideways_list_hands_the_gesture_to_what_scrolls_up_and_down();
    void a_list_moves_so_that_the_cut_row_begins_the_page();
    void a_list_stops_at_its_end_and_says_so();
    void back_the_cut_row_ends_the_page();
    void content_without_rows_moves_by_nine_tenths_of_what_shows();
    void the_margins_belong_to_the_way();
    void the_margins_do_not_count_as_shown();
    void the_place_is_told_in_rows_or_in_pages();
    void a_narrowed_band_is_the_page();
    void back_in_a_narrowed_band_the_cut_row_ends_the_page();
    void a_header_belongs_to_the_way_and_is_no_row();
    void a_row_taller_than_the_band_is_paged_through();
    void a_tall_row_a_rounding_error_off_the_edge_still_moves();
    void a_grid_moves_by_its_lines();
    void a_list_shown_smaller_moves_by_its_own_measure();
    void rows_a_view_keeps_for_reuse_do_not_count();
    void nested_and_both_at_their_end_nothing_is_found();
    void a_disabled_flickable_is_not_scrolled_one_that_is_not_interactive_is();
    void the_place_told_differs_after_every_move_in_every_kind_of_view_data();
    void the_place_told_differs_after_every_move_in_every_kind_of_view();
    void the_place_told_differs_after_a_move_within_a_page();
    void content_beyond_its_range_is_put_back();
    void a_move_that_is_animated_is_seen_as_one();
    void a_handler_of_the_app_is_nearer_than_the_flickable();
    void the_flickable_is_nearer_than_a_handler_around_it();
    void at_the_end_the_handler_around_it_answers();
    void sideways_only_a_handler_answers();
    void a_handler_is_run();

private:
    // through the items: a view's rows are no QObject children of anything in the page
    QQuickItem *find(const char *name) const { return findIn(m_window->contentItem(), name); }
    static QQuickItem *findIn(QQuickItem *item, const char *name)
    {
        if (item->objectName() == QLatin1StringView(name))
            return item;
        const QList<QQuickItem *> children = item->childItems();
        for (QQuickItem *child : children) {
            if (QQuickItem *found = findIn(child, name))
                return found;
        }
        return nullptr;
    }
    qreal contentY(const char *name) const { return find(name)->property("contentY").toReal(); }
    // a list makes the rows of a new page when it is polished: a frame
    void settle() const
    {
        QSignalSpy drawn(m_window.get(), &QQuickWindow::frameSwapped);
        m_window->update();
        QVERIFY(drawn.wait(2000));
    }

    QQmlEngine m_engine;
    std::unique_ptr<QQuickWindow> m_window;
};

void AccessibleScrollTest::init()
{
    QQmlComponent component(&m_engine);
    component.setData(scene, QUrl(QStringLiteral("qrc:/test/Scene.qml")));
    auto *root = qobject_cast<QQuickItem *>(component.create());
    QVERIFY2(root, qPrintable(component.errorString()));
    m_window = std::make_unique<QQuickWindow>();
    m_window->resize(1700, 500);
    root->setParentItem(m_window->contentItem());
    root->setParent(m_window.get());
    m_window->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_window.get()));
    QTRY_VERIFY(find("row5"));
}

void AccessibleScrollTest::cleanup()
{
    setBandNarrowing({});
    m_window.reset();
}

void AccessibleScrollTest::outside_everything_that_scrolls_nothing_is_found()
{
    QCOMPARE(scrollerFor(find("outside"), Way::Forward), nullptr);
    QCOMPARE(scrollerFor(find("outside"), Way::Back), nullptr);
    QCOMPARE(scrollerFor(nullptr, Way::Forward), nullptr);
}

void AccessibleScrollTest::a_row_and_what_is_in_it_find_their_list()
{
    QCOMPARE(scrollerFor(find("row2"), Way::Forward), find("list"));
    QCOMPARE(scrollerFor(find("label2"), Way::Forward), find("list"));
    QCOMPARE(scrollerFor(find("paragraph"), Way::Forward), find("text"));
}

// VoiceOver's cursor may stand on the list's own element
void AccessibleScrollTest::the_flickable_itself_counts()
{
    QCOMPARE(scrollerFor(find("list"), Way::Forward), find("list"));
}

void AccessibleScrollTest::a_list_at_its_end_is_not_found_that_way()
{
    // at its beginning: nothing lies above
    QCOMPARE(scrollerFor(find("row2"), Way::Back), nullptr);
    find("list")->setProperty("contentY", 2600);
    settle();
    QQuickItem *last = find("row49");
    QVERIFY(last);
    QCOMPARE(scrollerFor(last, Way::Forward), nullptr);
    QCOMPARE(scrollerFor(last, Way::Back), find("list"));
}

void AccessibleScrollTest::a_nested_list_has_the_gesture_until_its_end_then_the_one_around_it()
{
    QQuickItem *row = find("innerRow1");
    QVERIFY(row);
    // 5 rows of 60 in 200: the inner list has 100 to go
    QCOMPARE(scrollerFor(row, Way::Forward), find("inner"));
    QVERIFY(scrollByPage(find("inner"), Way::Forward));
    QCOMPARE(contentY("inner"), 100.0);
    settle();
    QCOMPARE(scrollerFor(find("innerRow4"), Way::Forward), find("outer"));
    QCOMPARE(scrollerFor(find("innerRow4"), Way::Back), find("inner"));
}

void AccessibleScrollTest::a_sideways_list_hands_the_gesture_to_what_scrolls_up_and_down()
{
    QQuickItem *tile = find("tile1");
    QVERIFY(tile);
    QVERIFY(!canScroll(find("sideways"), Way::Forward));
    QCOMPARE(scrollerFor(tile, Way::Forward), find("outer"));
}

// rows 0 to 5 show whole in 400, row 6 is cut at 360: it begins the next page
void AccessibleScrollTest::a_list_moves_so_that_the_cut_row_begins_the_page()
{
    QVERIFY(scrollByPage(find("list"), Way::Forward));
    QCOMPARE(contentY("list"), 360.0);
    settle();
    QVERIFY(scrollByPage(find("list"), Way::Forward));
    QCOMPARE(contentY("list"), 720.0);
}

void AccessibleScrollTest::a_list_stops_at_its_end_and_says_so()
{
    QQuickItem *list = find("list");
    list->setProperty("contentY", 2400);
    settle();
    // 200 are left, less than a page
    QVERIFY(scrollByPage(list, Way::Forward));
    QCOMPARE(contentY("list"), 2600.0);
    settle();
    QVERIFY(!scrollByPage(list, Way::Forward));
    QCOMPARE(contentY("list"), 2600.0);
    list->setProperty("contentY", 0);
    QVERIFY(!scrollByPage(list, Way::Back));
    QCOMPARE(contentY("list"), 0.0);
}

// at 2600 row 43 is cut at the upper edge (2580 to 2640): it ends the page before
void AccessibleScrollTest::back_the_cut_row_ends_the_page()
{
    QQuickItem *list = find("list");
    list->setProperty("contentY", 2600);
    settle();
    QVERIFY(scrollByPage(list, Way::Back));
    QCOMPARE(contentY("list"), 2240.0);
}

void AccessibleScrollTest::content_without_rows_moves_by_nine_tenths_of_what_shows()
{
    QQuickItem *text = find("text");
    QVERIFY(scrollByPage(text, Way::Forward));
    QCOMPARE(contentY("text"), 360.0);
    QVERIFY(scrollByPage(text, Way::Forward));
    QVERIFY(scrollByPage(text, Way::Forward));
    QCOMPARE(contentY("text"), 1080.0);
    // 20 are left
    QVERIFY(scrollByPage(text, Way::Forward));
    QCOMPARE(contentY("text"), 1100.0);
    QVERIFY(!scrollByPage(text, Way::Forward));
    QVERIFY(scrollByPage(text, Way::Back));
    QCOMPARE(contentY("text"), 740.0);
}

// a list that keeps clear of a bar by a margin begins and ends beyond its content
void AccessibleScrollTest::the_margins_belong_to_the_way()
{
    QQuickItem *text = find("text");
    text->setProperty("topMargin", 50);
    text->setProperty("bottomMargin", 30);
    text->setProperty("contentY", 0);
    QVERIFY(canScroll(text, Way::Back));
    QVERIFY(scrollByPage(text, Way::Back));
    QCOMPARE(contentY("text"), -50.0);
    QVERIFY(!scrollByPage(text, Way::Back));
    QVERIFY(scrollTo(text, 5000));
    QCOMPARE(contentY("text"), 1130.0);
    QVERIFY(!canScroll(text, Way::Forward));
}

// what lies under the margins is under the app's bars: the page is what shows between
void AccessibleScrollTest::the_margins_do_not_count_as_shown()
{
    QQuickItem *list = find("list");
    list->setProperty("topMargin", 60);
    list->setProperty("bottomMargin", 40);
    list->setProperty("contentY", -60);
    settle();
    QCOMPARE(visibleBand(list), QRectF(0, 110, 300, 300));
    // rows 0 to 4 show whole in the 300, row 5 begins the next page under the upper bar
    QCOMPARE(positionTexts(list).first(), QStringLiteral("Rows 1 to 5 of 50"));
    QVERIFY(scrollByPage(list, Way::Forward));
    QCOMPARE(contentY("list"), 240.0);
}

void AccessibleScrollTest::the_place_is_told_in_rows_or_in_pages()
{
    QCOMPARE(positionTexts(find("list")),
             QStringList({ QStringLiteral("Rows 1 to 6 of 50"), QStringLiteral("Page 1 of 8"),
                           QStringLiteral("0 percent") }));
    QVERIFY(scrollByPage(find("list"), Way::Forward));
    settle();
    QCOMPARE(positionTexts(find("list")).first(), QStringLiteral("Rows 7 to 12 of 50"));
    // 1100 to go in steps of 360
    QCOMPARE(positionTexts(find("text")),
             QStringList({ QStringLiteral("Page 1 of 5"), QStringLiteral("0 percent") }));
    QVERIFY(scrollTo(find("text"), 1100));
    QCOMPARE(positionTexts(find("text")),
             QStringList({ QStringLiteral("Page 5 of 5"), QStringLiteral("100 percent") }));
    // a Repeater's rows have no count to tell them of
    QCOMPARE(positionTexts(find("repeated")).first(), QStringLiteral("Page 1 of 3"));
    QCOMPARE(positionTexts(find("grid")).first(), QStringLiteral("Rows 1 to 18 of 30"));
}

// VoiceOver takes the same text twice for an end that was reached
void AccessibleScrollTest::the_place_told_differs_after_every_move_in_every_kind_of_view_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<int>("moves");
    QTest::newRow("content without rows") << QStringLiteral("text") << 4;
    QTest::newRow("a list") << QStringLiteral("list") << 8;
    QTest::newRow("a list under a header") << QStringLiteral("headed") << 4;
    QTest::newRow("rows taller than the band") << QStringLiteral("tall") << 8;
    QTest::newRow("a grid") << QStringLiteral("grid") << 1;
    QTest::newRow("rows without a count") << QStringLiteral("repeated") << 3;
    QTest::newRow("a list that reuses its rows") << QStringLiteral("reusing") << 8;
}

void AccessibleScrollTest::the_place_told_differs_after_every_move_in_every_kind_of_view()
{
    QFETCH(QString, name);
    QFETCH(int, moves);
    QQuickItem *scroller = find(qPrintable(name));
    QVERIFY(scroller);
    QString told = positionToTell(scroller, {});
    int moved = 0;
    for (Way way : { Way::Forward, Way::Back }) {
        while (canScroll(scroller, way)) {
            // never an end while there is content left
            QVERIFY2(scrollByPage(scroller, way), qPrintable(told));
            settle();
            const QString now = positionToTell(scroller, told);
            QVERIFY2(now != told, qPrintable(now));
            told = now;
            QVERIFY(++moved < 100);
        }
    }
    QCOMPARE(moved, 2 * moves);
}

// 10 down from the top and back: "Page 1 of 5" both times in pages alone
void AccessibleScrollTest::the_place_told_differs_after_a_move_within_a_page()
{
    QQuickItem *text = find("text");
    text->setProperty("contentY", 10);
    const QString before = positionToTell(text, {});
    QCOMPARE(before, QStringLiteral("Page 1 of 5"));
    QVERIFY(scrollByPage(text, Way::Back));
    QCOMPARE(contentY("text"), 0.0);
    QCOMPARE(positionTexts(text).first(), before);
    QCOMPARE(positionToTell(text, before), QStringLiteral("0 percent"));
}

// a shell's bars cover the list's first and last 100: the page is what shows between them
void AccessibleScrollTest::a_narrowed_band_is_the_page()
{
    setBandNarrowing(
            [](const QQuickItem *, const QRectF &own) { return own.adjusted(0, 100, 0, -100); });
    QQuickItem *list = find("list");
    QCOMPARE(visibleBand(list), QRectF(0, 150, 300, 200));
    // rows 2 to 4 show whole between 100 and 300, row 5 is cut at 300: it goes to 100
    QCOMPARE(rowsShown(list).size(), 3);
    QVERIFY(scrollByPage(list, Way::Forward));
    QCOMPARE(contentY("list"), 200.0);
    QCOMPARE(visibleBand(find("text")), QRectF(300, 150, 300, 200));
}

// rows 2 to 4 show whole between 150 and 350 of the window; at 600 row 9 is cut above
// (540 to 600) and ends the page before: its lower edge goes to the band's, 200 further up
void AccessibleScrollTest::back_in_a_narrowed_band_the_cut_row_ends_the_page()
{
    setBandNarrowing(
            [](const QQuickItem *, const QRectF &own) { return own.adjusted(0, 100, 0, -100); });
    QQuickItem *list = find("list");
    list->setProperty("contentY", 500);
    settle();
    // the band shows 600 to 800 of the content; row 9 (540 to 600) lies whole above it,
    // row 10 begins it: nothing is cut, so a band's height
    QVERIFY(scrollByPage(list, Way::Back));
    QCOMPARE(contentY("list"), 300.0);
    list->setProperty("contentY", 520);
    settle();
    // 620 to 820: row 10 (600 to 660) is cut above and ends the page before, at 660
    QVERIFY(scrollByPage(list, Way::Back));
    QCOMPARE(contentY("list"), 360.0);
}

// the header lies before the first row: contentY begins at -40, and originY is there too
void AccessibleScrollTest::a_header_belongs_to_the_way_and_is_no_row()
{
    QQuickItem *list = find("headed");
    QCOMPARE(contentY("headed"), -40.0);
    QCOMPARE(list->property("originY").toReal(), -40.0);
    QVERIFY(!canScroll(list, Way::Back));
    QCOMPARE(rowsShown(list).size(), 6);
    QCOMPARE(rowsShown(list).first()->objectName(), QStringLiteral("headedRow0"));
    // rows 0 to 5 end at 360, where the band ends: row 6 begins the next page
    QVERIFY(scrollByPage(list, Way::Forward));
    QCOMPARE(contentY("headed"), 360.0);
    settle();
    // its delegate declares no `index`: the view is asked which row an item is
    QCOMPARE(positionTexts(list).first(), QStringLiteral("Rows 7 to 12 of 30"));
    QVERIFY(scrollByPage(list, Way::Back));
    QCOMPARE(contentY("headed"), -40.0);
}

void AccessibleScrollTest::a_row_taller_than_the_band_is_paged_through()
{
    QQuickItem *list = find("tall");
    QList<qreal> places;
    while (scrollByPage(list, Way::Forward)) {
        settle();
        places << contentY("tall");
        QVERIFY(places.size() < 20);
    }
    // by the band through a row, and each row begins a page
    QCOMPARE(places, QList<qreal>({ 400, 800, 1000, 1400, 1800, 2000, 2400, 2600 }));
    places.clear();
    while (scrollByPage(list, Way::Back)) {
        settle();
        places << contentY("tall");
        QVERIFY(places.size() < 20);
    }
    // back each row ends a page: its lower edge at the band's
    QCOMPARE(places, QList<qreal>({ 2200, 1800, 1600, 1200, 800, 600, 200, 0 }));
}

// the row's upper edge lies a rounding error below the band's: a step to that edge is none
void AccessibleScrollTest::a_tall_row_a_rounding_error_off_the_edge_still_moves()
{
    QQuickItem *list = find("tall");
    list->setProperty("contentY", 1000 - 1e-7);
    settle();
    QVERIFY(canScroll(list, Way::Forward));
    QVERIFY(scrollByPage(list, Way::Forward));
    QCOMPARE(qRound(contentY("tall")), 1400);
    list->setProperty("contentY", 1600 + 1e-7);
    settle();
    QVERIFY(scrollByPage(list, Way::Back));
    QCOMPARE(qRound(contentY("tall")), 1200);
}

// ten lines of three cells; lines 0 to 5 show whole in 400, line 6 is cut at 360
void AccessibleScrollTest::a_grid_moves_by_its_lines()
{
    QQuickItem *grid = find("grid");
    QCOMPARE(rowsShown(grid).size(), 18);
    QCOMPARE(rowsShown(grid).at(1)->objectName(), QStringLiteral("cell1"));
    QVERIFY(scrollByPage(grid, Way::Forward));
    // 600 of content in 400: the end comes first
    QCOMPARE(contentY("grid"), 200.0);
    settle();
    QCOMPARE(positionTexts(grid).first(), QStringLiteral("Rows 13 to 30 of 30"));
}

// The page is measured in the list's own points, not in the window's: rows 0 to 5 show
// whole in its 400, which are 200 of the window, and row 6 begins the next page
void AccessibleScrollTest::a_list_shown_smaller_moves_by_its_own_measure()
{
    QQuickItem *list = find("scaled");
    QCOMPARE(visibleBand(list).height(), 200.0);
    QVERIFY(scrollByPage(list, Way::Forward));
    QCOMPARE(contentY("scaled"), 360.0);
    settle();
    QCOMPARE(positionTexts(list).first(), QStringLiteral("Rows 7 to 12 of 50"));
    QVERIFY(scrollByPage(list, Way::Forward));
    QCOMPARE(contentY("scaled"), 720.0);
    settle();
    // nothing is cut above: back by the band, 400 of the list's points
    QVERIFY(scrollByPage(list, Way::Back));
    QCOMPARE(contentY("scaled"), 320.0);
    QCOMPARE(positionTexts(list).at(1), QStringLiteral("Page 1 of 8"));
}

// a list that reuses its delegates keeps the spare ones at their old places with their
// old index: down, up and down again, and each row shown is there once
void AccessibleScrollTest::rows_a_view_keeps_for_reuse_do_not_count()
{
    QQuickItem *list = find("reusing");
    for (qreal y : { 420.0, 0.0, 420.0, 840.0, 420.0 }) {
        list->setProperty("contentY", y);
        settle();
        const QList<QQuickItem *> rows = rowsShown(list);
        QList<int> indexes;
        for (const QQuickItem *row : rows)
            indexes << row->property("index").toInt();
        const int first = int(y / 60);
        QCOMPARE(indexes,
                 QList<int>({ first, first + 1, first + 2, first + 3, first + 4, first + 5 }));
    }
}

void AccessibleScrollTest::nested_and_both_at_their_end_nothing_is_found()
{
    find("inner")->setProperty("contentY", 100);
    find("outer")->setProperty("contentY", 600);
    settle();
    QQuickItem *row = find("innerRow4");
    QVERIFY(row);
    QCOMPARE(scrollerFor(row, Way::Forward), nullptr);
    QCOMPARE(targetFor(row, Gesture::Down).item, nullptr);
    QCOMPARE(scrollerFor(row, Way::Back), find("inner"));
}

void AccessibleScrollTest::a_disabled_flickable_is_not_scrolled_one_that_is_not_interactive_is()
{
    QQuickItem *list = find("list");
    list->setProperty("interactive", false);
    QCOMPARE(scrollerFor(find("row2"), Way::Forward), list);
    list->setEnabled(false);
    QVERIFY(!canScroll(list, Way::Forward));
    QCOMPARE(scrollerFor(find("row2"), Way::Forward), nullptr);
}

// what a ListView does when its estimated end was too far; a plain Flickable takes any
// position written to it
void AccessibleScrollTest::content_beyond_its_range_is_put_back()
{
    QQuickItem *text = find("text");
    QVERIFY(!backIntoRange(text));
    text->setProperty("contentY", 1400);
    QCOMPARE(contentY("text"), 1400.0);
    QVERIFY(backIntoRange(text));
    QCOMPARE(contentY("text"), 1100.0);
    text->setProperty("contentY", -30);
    QVERIFY(backIntoRange(text));
    QCOMPARE(contentY("text"), 0.0);
    QVERIFY(!backIntoRange(text));
}

// an app's Behavior on contentY: the page is asked for and comes over some frames
void AccessibleScrollTest::a_move_that_is_animated_is_seen_as_one()
{
    QQuickItem *list = find("eased");
    QVERIFY(scrollByPage(list, Way::Forward));
    QVERIFY(contentY("eased") < 360.0);
    QTRY_COMPARE(contentY("eased"), 360.0);
}

void AccessibleScrollTest::a_handler_of_the_app_is_nearer_than_the_flickable()
{
    const Target target = targetFor(find("ownHandler"), Gesture::Down);
    QCOMPARE(target.item, find("ownHandler"));
    QVERIFY(target.handler);
    // it has none for Up: the Flickable is at its beginning, nothing answers
    QCOMPARE(targetFor(find("ownHandler"), Gesture::Up).item, nullptr);
    // Previous is its own action, not Up's
    QVERIFY(targetFor(find("ownHandler"), Gesture::Previous).handler);
    QCOMPARE(targetFor(find("ownHandler"), Gesture::Next).item, find("handled"));
}

void AccessibleScrollTest::the_flickable_is_nearer_than_a_handler_around_it()
{
    const Target target = targetFor(find("plainText"), Gesture::Down);
    QCOMPARE(target.item, find("handled"));
    QVERIFY(!target.handler);
}

void AccessibleScrollTest::at_the_end_the_handler_around_it_answers()
{
    find("handled")->setProperty("contentY", 200);
    const Target target = targetFor(find("plainText"), Gesture::Down);
    QCOMPARE(target.item, find("handling"));
    QVERIFY(target.handler);
}

void AccessibleScrollTest::sideways_only_a_handler_answers()
{
    QCOMPARE(targetFor(find("row2"), Gesture::Left).item, nullptr);
    QCOMPARE(targetFor(find("row2"), Gesture::Right).item, nullptr);
    const Target target = targetFor(find("plainText"), Gesture::Left);
    QCOMPARE(target.item, find("handling"));
    QVERIFY(target.handler);
    QCOMPARE(targetFor(find("plainText"), Gesture::Right).item, nullptr);
}

void AccessibleScrollTest::a_handler_is_run()
{
    QQuickItem *root = m_window->contentItem()->childItems().first();
    QVERIFY(runHandler(find("ownHandler"), Gesture::Down));
    QCOMPARE(root->property("handled").toString(), QStringLiteral("own down"));
    QVERIFY(runHandler(find("ownHandler"), Gesture::Previous));
    QCOMPARE(root->property("handled").toString(), QStringLiteral("own previous"));
    QVERIFY(runHandler(find("handling"), Gesture::Left));
    QCOMPARE(root->property("handled").toString(), QStringLiteral("around left"));
    QVERIFY(!runHandler(find("ownHandler"), Gesture::Up));
    QVERIFY(!runHandler(find("row2"), Gesture::Down));
    QCOMPARE(root->property("handled").toString(), QStringLiteral("around left"));
}

QTEST_MAIN(AccessibleScrollTest)
#include "accessiblescrolltest.moc"
