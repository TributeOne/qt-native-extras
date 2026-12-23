// SPDX-License-Identifier: BSD-3-Clause
// Which delegates of an item view are told to assistive technology (src/core/
// accessiblerows_p.h). First Qt's fault as it is, so that a Qt that mends it is noticed
// here; then the repair on the same views; then the switch, which follows a window's frames.
#include "accessiblerows.h"
#include "accessiblerows_p.h"

#include <QAccessible>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QtTest/QtTest>

#include <memory>
#include <thread>

using namespace NativeExtras;
using namespace NativeExtras::AccessibleRows;

namespace {

// Views of 300 with rows of 60, five in view; at 400, their end, rows 6 to 11 lie in the
// viewport, row 6 with its last 20. "list": 12 rows, all made at once (a
// buffer). "reusing": 40 rows, no buffer, its delegates reused. "grid": 24 cells in twos.
// "inner": the element one level below the delegate's root. "bare": a Text as the root,
// without Accessible properties. "bound": the app binds Accessible.ignored on the root.
// "headed": a header, a footer and sections (of no height) with Accessible properties, all
// of which read ListView.view; and a delegate that declares no `index`.
const char scene[] = R"(
import QtQuick
import QtQuick.Controls
Item {
    width: 1300; height: 300
    property bool dimmed: false
    component Told: Rectangle {
        required property int index
        property string prefix
        objectName: prefix + index; width: 100; height: 60
        Accessible.role: Accessible.Button; Accessible.name: objectName
    }
    GridView {
        objectName: "small"; x: 700; width: 100; height: 300; model: 24; cacheBuffer: 2000
        cellWidth: 50; cellHeight: 60
        delegate: Told { prefix: "small"; width: 40; height: 30 }
    }
    ListView {
        objectName: "sideways"; x: 800; width: 100; height: 300; model: 12; cacheBuffer: 2000
        orientation: ListView.Horizontal
        delegate: Told { prefix: "side"; width: 20 }
    }
    ListView {
        objectName: "upward"; x: 900; width: 100; height: 300; model: 12; cacheBuffer: 2000
        verticalLayoutDirection: ListView.BottomToTop; displayMarginBeginning: 30
        delegate: Told { prefix: "up" }
    }
    ListView {
        objectName: "leftward"; x: 1000; width: 100; height: 300; model: 12; cacheBuffer: 2000
        orientation: ListView.Horizontal; layoutDirection: Qt.RightToLeft
        displayMarginEnd: 15
        delegate: Told { prefix: "left"; width: 20 }
    }
    ListView {
        objectName: "outer"; x: 1100; width: 100; height: 300; model: 2
        delegate: ListView {
            id: nested
            required property int index
            objectName: "nested" + index; width: 100; height: 150; model: 12; cacheBuffer: 2000
            delegate: Told { prefix: "nest" + nested.index + "_"; height: 30 }
        }
    }
    Popup {
        objectName: "popup"; x: 1200; width: 100; height: 300; padding: 0
        ListView {
            objectName: "popped"; width: 100; height: 300; model: 12; cacheBuffer: 2000
            delegate: Told { prefix: "pop" }
        }
    }
    ListView {
        objectName: "list"; width: 100; height: 300; cacheBuffer: 2000
        model: ListModel { id: names }
        Component.onCompleted: { for (let i = 0; i < 12; ++i) names.append({ name: "row" + i }) }
        function add() { names.insert(0, { name: "added" }) }
        delegate: Rectangle {
            required property int index
            required property string name
            objectName: name; width: 100; height: 60
            Accessible.role: Accessible.Button; Accessible.name: name
        }
    }
    ListView {
        objectName: "reusing"; x: 100; width: 100; height: 300; model: 40
        cacheBuffer: 0; reuseItems: true
        delegate: Rectangle {
            required property int index
            objectName: "reused" + index; width: 100; height: 60
            Accessible.role: Accessible.Button; Accessible.name: objectName
        }
    }
    GridView {
        objectName: "grid"; x: 200; width: 100; height: 300; model: 24; cacheBuffer: 2000
        cellWidth: 50; cellHeight: 60
        delegate: Rectangle {
            required property int index
            objectName: "cell" + index; width: 50; height: 60
            Accessible.role: Accessible.Button; Accessible.name: objectName
        }
    }
    ListView {
        objectName: "inner"; x: 300; width: 100; height: 300; model: 12; cacheBuffer: 2000
        delegate: Item {
            id: outer
            required property int index
            width: 100; height: 60
            Rectangle {
                objectName: "inner" + outer.index; anchors.fill: parent
                Accessible.role: Accessible.Button; Accessible.name: objectName
                Accessible.ignored: outer.index === 7
            }
        }
    }
    ListView {
        objectName: "bare"; x: 400; width: 100; height: 300; model: 12; cacheBuffer: 2000
        delegate: Text {
            required property int index
            objectName: "bare" + index; width: 100; height: 60; text: objectName
        }
    }
    ListView {
        id: bound
        objectName: "bound"; x: 500; width: 100; height: 300; model: 12; cacheBuffer: 2000
        delegate: Rectangle {
            required property int index
            objectName: "bound" + index; width: 100; height: 60
            Accessible.role: Accessible.Button; Accessible.name: objectName
            Accessible.ignored: dimmed && index === 8
        }
    }
    ListView {
        objectName: "headed"; x: 600; width: 100; height: 300; model: 12; cacheBuffer: 2000
        header: Rectangle {
            objectName: "header"; width: 100; height: 60
            Accessible.role: Accessible.Heading; Accessible.name: objectName
        }
        footer: Rectangle {
            objectName: "footer"; width: 100; height: 60
            Accessible.role: Accessible.Button; Accessible.name: objectName
        }
        section.property: "modelData"
        section.criteria: ViewSection.FirstCharacter
        section.delegate: Rectangle {
            objectName: "section"; width: ListView.view.width; height: 0
            Accessible.role: Accessible.Heading; Accessible.name: objectName
        }
        delegate: Rectangle {
            required property int modelData
            objectName: "headed" + modelData; width: 100; height: 60
            Accessible.role: Accessible.Button; Accessible.name: objectName
        }
    }
}
)";

void namesBelow(QAccessibleInterface *iface, QStringList *names)
{
    for (int i = 0; iface && i < iface->childCount(); ++i) {
        QAccessibleInterface *child = iface->child(i);
        if (!child)
            continue;
        if (QObject *object = child->object(); object && !object->objectName().isEmpty())
            names->append(object->objectName());
        namesBelow(child, names);
    }
}

QStringList numbered(const QString &prefix, int from, int to)
{
    QStringList names;
    for (int i = from; i <= to; ++i)
        names << prefix + QString::number(i);
    return names;
}

} // namespace

class AccessibleRowsTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QAccessible::setActive(true); }
    void init();
    void cleanup();

    // Qt 6.11 as it is
    void qt_keeps_rows_untold_that_come_into_view_after_a_layout();
    void qt_loses_the_rows_of_a_view_that_reuses_them();
    void qt_does_the_same_in_a_grid();
    void qt_writes_over_what_the_app_set_on_a_root();

    // the rule
    void a_view_is_told_by_its_class();
    void the_rows_are_what_the_view_shows_for_an_index();
    void after_a_move_the_rows_in_view_are_told_and_no_others();
    void forward_and_back_the_rows_are_told_in_the_viewport_each_time();
    void a_model_change_in_between_changes_nothing();
    void a_view_that_reuses_its_rows_tells_the_ones_it_shows();
    void a_delegate_that_waits_for_reuse_is_not_told();
    void a_grid_tells_the_cells_in_view();
    void the_display_margins_count_as_in_view();
    void an_element_below_the_root_keeps_what_the_app_gave_it();
    void a_root_without_accessible_properties_is_left_alone();
    void a_binding_on_a_root_stays_and_the_viewport_decides();
    void header_footer_and_sections_are_left_alone();
    void a_grid_counts_the_cell_not_the_delegate();
    void a_list_that_goes_sideways();
    void a_list_that_goes_upward();
    void a_list_that_goes_from_right_to_left();
    void a_view_in_a_row_of_another_view();
    void a_view_in_a_popup();
    void nothing_changes_where_nothing_is_wrong();

    // the switch
    void off_nothing_is_put_right();
    void on_a_view_is_put_right_after_it_has_drawn();
    void on_a_window_made_later_is_followed_too();
    void nothing_runs_while_no_assistive_technology_is_in_use();
    void a_frame_of_a_window_that_is_gone_is_not_followed();
    void a_frame_that_arrives_after_the_switch_went_off_is_not_followed();

private:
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
    // what the window's accessible tree lists of the items whose name begins with `prefix`,
    // sorted as the rows lie: a view adds a delegate where it likes among its items
    QStringList told(const QString &prefix) const
    {
        QStringList all;
        namesBelow(QAccessible::queryAccessibleInterface(m_window.get()), &all);
        QStringList names;
        for (const QString &name : std::as_const(all)) {
            if (name.startsWith(prefix))
                names << name;
        }
        std::sort(names.begin(), names.end(), [&](const QString &a, const QString &b) {
            return a.mid(prefix.size()).toInt() < b.mid(prefix.size()).toInt();
        });
        return names;
    }
    void frame() const
    {
        QSignalSpy drawn(m_window.get(), &QQuickWindow::frameSwapped);
        m_window->update();
        QVERIFY(drawn.wait(2000));
    }
    void moveTo(const char *view, qreal contentY) const
    {
        find(view)->setProperty("contentY", contentY);
        frame();
    }
    // a layout pass: a view runs one when its size changes
    void layOut(const char *view) const
    {
        QQuickItem *item = find(view);
        item->setHeight(item->height() == 300 ? 301 : 300);
        frame();
    }

    QQmlEngine m_engine;
    std::unique_ptr<QQuickWindow> m_window;
};

void AccessibleRowsTest::init()
{
    QQmlComponent component(&m_engine);
    component.setData(scene, QUrl(QStringLiteral("qrc:/test/Scene.qml")));
    auto *root = qobject_cast<QQuickItem *>(component.create());
    QVERIFY2(root, qPrintable(component.errorString()));
    m_window = std::make_unique<QQuickWindow>();
    m_window->resize(1300, 300);
    root->setParentItem(m_window->contentItem());
    root->setParent(m_window.get());
    m_window->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_window.get()));
    QTRY_VERIFY(find("row11"));
    QTRY_VERIFY(find("cell23"));
    frame();
}

void AccessibleRowsTest::cleanup()
{
    setAccessibleRowsEnabled(false);
    m_window.reset();
}

// The rows a layout pass found outside the viewport are untold and stay so in view; the
// rows it found in view stay told outside. Should this fail, Qt has changed what
// accessiblerows.h describes: see decision 0050 for what to do then.
void AccessibleRowsTest::qt_keeps_rows_untold_that_come_into_view_after_a_layout()
{
    layOut("list");
    QCOMPARE(told("row"), numbered("row", 0, 5));
    moveTo("list", 400);
    QCOMPARE(told("row"), numbered("row", 0, 5));
    layOut("list");
    QCOMPARE(told("row"), numbered("row", 6, 11));
    moveTo("list", 0);
    QCOMPARE(told("row"), numbered("row", 6, 11));
}

void AccessibleRowsTest::qt_loses_the_rows_of_a_view_that_reuses_them()
{
    moveTo("reusing", 430);
    moveTo("reusing", 10);
    moveTo("reusing", 430);
    // rows 7 to 12 are in view, and none of them is told
    QCOMPARE(find("reusing")->property("contentY").toReal(), 430.0);
    QCOMPARE(told("reused"), QStringList{ QStringLiteral("reused0") });
}

void AccessibleRowsTest::qt_does_the_same_in_a_grid()
{
    layOut("grid");
    QCOMPARE(told("cell"), numbered("cell", 0, 11));
    moveTo("grid", 400);
    QCOMPARE(told("cell"), numbered("cell", 0, 11));
}

void AccessibleRowsTest::qt_writes_over_what_the_app_set_on_a_root()
{
    find("bound")->parentItem()->setProperty("dimmed", true);
    moveTo("bound", 400);
    QVERIFY(!told("bound").contains(QStringLiteral("bound8")));
    // the layout pass finds row 8 in view and tells it, whatever the binding gave
    layOut("bound");
    QVERIFY(told("bound").contains(QStringLiteral("bound8")));
}

void AccessibleRowsTest::a_view_is_told_by_its_class()
{
    QVERIFY(isItemView(find("list")));
    QVERIFY(isItemView(find("grid")));
    QVERIFY(!isItemView(find("row0")));
    QVERIFY(!isItemView(m_window->contentItem()));
}

void AccessibleRowsTest::the_rows_are_what_the_view_shows_for_an_index()
{
    QCOMPARE(rowsOf(find("list")).size(), 12);
    QCOMPARE(rowsOf(find("grid")).size(), 24);
    QCOMPARE(rowsOf(find("bare")).size(), 12);
    // no header, no footer, no section; and the delegate declares no `index`
    const QList<Row> headed = rowsOf(find("headed"));
    QCOMPARE(headed.size(), 12);
    for (const Row &row : headed)
        QCOMPARE(row.item->objectName(), QStringLiteral("headed%1").arg(row.index));
    QCOMPARE(indexIn(find("headed"), find("header")), -1);
    QCOMPARE(indexIn(find("headed"), find("footer")), -1);
    QCOMPARE(indexIn(find("headed"), find("section")), -1);
    QCOMPARE(indexIn(find("list"), find("row7")), 7);
    QCOMPARE(indexIn(find("grid"), find("row7")), -1);
}

void AccessibleRowsTest::after_a_move_the_rows_in_view_are_told_and_no_others()
{
    layOut("list");
    moveTo("list", 400);
    QCOMPARE(putRight(find("list")), 12);
    QCOMPARE(told("row"), numbered("row", 6, 11));
    QCOMPARE(putRight(find("list")), 0);
}

void AccessibleRowsTest::forward_and_back_the_rows_are_told_in_the_viewport_each_time()
{
    layOut("list");
    // a row that touches the viewport's edge counts, as in Qt's layout pass: at 300 row 4
    // ends where the viewport begins and row 10 begins where it ends
    const QList<std::pair<qreal, QStringList>> steps{
        { 300, numbered("row", 4, 10) }, { 400, numbered("row", 6, 11) },
        { 130, numbered("row", 2, 7) },  { 60, numbered("row", 0, 6) },
        { 0, numbered("row", 0, 5) },
    };
    for (const auto &[y, rows] : steps) {
        moveTo("list", y);
        putRight(find("list"));
        QCOMPARE(told("row"), rows);
    }
}

void AccessibleRowsTest::a_model_change_in_between_changes_nothing()
{
    moveTo("list", 400);
    putRight(find("list"));
    QCOMPARE(told("row"), numbered("row", 6, 11));
    // a row before the others: every row moves down by one, the view lays out
    QVERIFY(QMetaObject::invokeMethod(find("list"), "add"));
    frame();
    QTRY_VERIFY(find("added"));
    putRight(find("list"));
    const qreal y = find("list")->property("contentY").toReal();
    QStringList inView;
    for (int i = 0; i < 12; ++i) {
        const QQuickItem *row = find(qPrintable(QStringLiteral("row%1").arg(i)));
        if (row->y() + 60 >= y && row->y() <= y + 300)
            inView << row->objectName();
    }
    QVERIFY(inView.size() >= 5);
    QCOMPARE(told("row"), inView);
    moveTo("list", find("list")->property("originY").toReal());
    putRight(find("list"));
    QCOMPARE(told("added"), QStringList{ QStringLiteral("added") });
    QCOMPARE(told("row"), numbered("row", 0, 4));
}

void AccessibleRowsTest::a_view_that_reuses_its_rows_tells_the_ones_it_shows()
{
    for (qreal y : { 430.0, 10.0, 430.0, 910.0, 430.0 }) {
        moveTo("reusing", y);
        putRight(find("reusing"));
        const int first = int(y / 60);
        QCOMPARE(told("reused"), numbered("reused", first, first + 5));
    }
}

// A view made smaller puts the delegates it no longer shows into its pool, where they lie
// at their old places with their old index; moved a little, it takes two of them for the
// rows it shows now and leaves one lying in its viewport
void AccessibleRowsTest::a_delegate_that_waits_for_reuse_is_not_told()
{
    QQuickItem *list = find("reusing");
    list->setHeight(60);
    frame();
    moveTo("reusing", 200);
    int lying = 0;
    const QList<QQuickItem *> items =
            list->property("contentItem").value<QQuickItem *>()->childItems();
    for (const QQuickItem *item : items)
        lying += item->objectName().startsWith(u"reused") && indexIn(list, item) < 0
                && inViewport(list, item);
    QVERIFY(lying > 0);
    putRight(list);
    // 200 to 260: rows 3 (180 to 240) and 4 (240 to 300), each once
    QCOMPARE(told("reused"), numbered("reused", 3, 4));
}

void AccessibleRowsTest::a_grid_tells_the_cells_in_view()
{
    layOut("grid");
    moveTo("grid", 400);
    putRight(find("grid"));
    QCOMPARE(told("cell"), numbered("cell", 12, 23));
    moveTo("grid", 0);
    putRight(find("grid"));
    QCOMPARE(told("cell"), numbered("cell", 0, 11));
}

void AccessibleRowsTest::the_display_margins_count_as_in_view()
{
    QQuickItem *list = find("list");
    list->setProperty("displayMarginBeginning", 100);
    list->setProperty("displayMarginEnd", 50);
    moveTo("list", 240);
    putRight(list);
    // 140 to 590 of the content: rows 2 (120 to 180) to 9 (540 to 600)
    QCOMPARE(told("row"), numbered("row", 2, 9));
    // and Qt's own pass agrees
    layOut("list");
    QCOMPARE(putRight(list), 0);
}

void AccessibleRowsTest::an_element_below_the_root_keeps_what_the_app_gave_it()
{
    layOut("inner");
    moveTo("inner", 400);
    putRight(find("inner"));
    QStringList all = numbered("inner", 0, 11);
    all.removeAll(QStringLiteral("inner7"));
    QCOMPARE(told("inner"), all);
}

// a bare Text has no flag of its own: it is told only where a layout pass of Qt's found it
void AccessibleRowsTest::a_root_without_accessible_properties_is_left_alone()
{
    layOut("bare");
    const QStringList before = told("bare");
    moveTo("bare", 400);
    QCOMPARE(putRight(find("bare")), 0);
    QCOMPARE(told("bare"), before);
}

void AccessibleRowsTest::a_binding_on_a_root_stays_and_the_viewport_decides()
{
    QQuickItem *root = find("bound")->parentItem();
    moveTo("bound", 400);
    putRight(find("bound"));
    QCOMPARE(told("bound"), numbered("bound", 6, 11));
    // the binding still runs: its value is written when it changes
    root->setProperty("dimmed", true);
    QVERIFY(!told("bound").contains(QStringLiteral("bound8")));
    // and the next look at the view is the viewport's again, as Qt's next layout pass is
    putRight(find("bound"));
    QCOMPARE(told("bound"), numbered("bound", 6, 11));
    // A binding writes its value whenever it is evaluated, on every row: the rows outside
    // the viewport are told until the view is looked at again. Under Qt alone they are
    // until its next layout pass.
    root->setProperty("dimmed", false);
    QCOMPARE(told("bound"), numbered("bound", 0, 11));
    putRight(find("bound"));
    QCOMPARE(told("bound"), numbered("bound", 6, 11));
}

void AccessibleRowsTest::header_footer_and_sections_are_left_alone()
{
    layOut("headed");
    moveTo("headed", 480);
    putRight(find("headed"));
    QCOMPARE(told("header"), QStringList{ QStringLiteral("header") });
    QCOMPARE(told("footer"), QStringList{ QStringLiteral("footer") });
    QVERIFY(told("section").size() > 1);
    const int sections = int(told("section").size());
    QVERIFY(told("headed").contains(QStringLiteral("headed11")));
    QVERIFY(!told("headed").contains(QStringLiteral("headed0")));
    QCOMPARE(int(told("section").size()), sections);
}

// a delegate of 30 in a cell of 60: at 35 the delegates of the first line lie above the
// viewport and their cells reach into it. Qt counts the cell, and so does the rule: after
// Qt's own pass nothing is left to change.
void AccessibleRowsTest::a_grid_counts_the_cell_not_the_delegate()
{
    moveTo("small", 35);
    layOut("small");
    QCOMPARE(told("small"), numbered("small", 0, 11));
    QCOMPARE(putRight(find("small")), 0);
    moveTo("small", 400);
    putRight(find("small"));
    QCOMPARE(told("small"), numbered("small", 12, 23));
    layOut("small");
    QCOMPARE(putRight(find("small")), 0);
}

// 12 rows of 20 in 100 wide; at 140 rows 6 (120 to 140) to 11 lie in the viewport
void AccessibleRowsTest::a_list_that_goes_sideways()
{
    layOut("sideways");
    QCOMPARE(told("side"), numbered("side", 0, 5));
    find("sideways")->setProperty("contentX", 140);
    frame();
    QCOMPARE(told("side"), numbered("side", 0, 5));
    putRight(find("sideways"));
    QCOMPARE(told("side"), numbered("side", 6, 11));
    layOut("sideways");
    QCOMPARE(putRight(find("sideways")), 0);
}

// The content lies above zero, row 0 at the bottom; the margin "at the beginning" is the
// one below. Wherever the list stands, Qt's own pass leaves nothing to change.
void AccessibleRowsTest::a_list_that_goes_upward()
{
    layOut("upward");
    QCOMPARE(putRight(find("upward")), 0);
    const QStringList atStart = told("up");
    QVERIFY(atStart.contains(QStringLiteral("up0")));
    moveTo("upward", -720);
    QCOMPARE(told("up"), atStart);
    QVERIFY(putRight(find("upward")) > 0);
    // -720 to -420, and 30 more below: rows 11 (-720 to -660) to 6 (-420 to -360)
    QCOMPARE(told("up"), numbered("up", 6, 11));
    layOut("upward");
    QCOMPARE(putRight(find("upward")), 0);
    // a place where a margin on the wrong side would tell one row more
    moveTo("upward", -520);
    putRight(find("upward"));
    layOut("upward");
    QCOMPARE(putRight(find("upward")), 0);
}

void AccessibleRowsTest::a_list_that_goes_from_right_to_left()
{
    layOut("leftward");
    QCOMPARE(putRight(find("leftward")), 0);
    const QStringList atStart = told("left");
    QVERIFY(atStart.contains(QStringLiteral("left0")));
    find("leftward")->setProperty("contentX", -240);
    frame();
    QCOMPARE(told("left"), atStart);
    QVERIFY(putRight(find("leftward")) > 0);
    QVERIFY(told("left").contains(QStringLiteral("left11")));
    QVERIFY(!told("left").contains(QStringLiteral("left0")));
    layOut("leftward");
    QCOMPARE(putRight(find("leftward")), 0);
}

// two lists of 150 as the rows of a list: each has rows 0 to 5 of 30 in view
void AccessibleRowsTest::a_view_in_a_row_of_another_view()
{
    for (const char *name : { "nested0", "nested1" }) {
        QQuickItem *list = find(name);
        list->setHeight(151);
        frame();
        list->setProperty("contentY", 210);
    }
    frame();
    QCOMPARE(told("nest0_"), numbered("nest0_", 0, 5));
    QVERIFY(putRightIn(m_window.get()) > 0);
    QCOMPARE(told("nest0_"), numbered("nest0_", 6, 11));
    QCOMPARE(told("nest1_"), numbered("nest1_", 6, 11));
}

// a popup's item lies in the window's overlay
void AccessibleRowsTest::a_view_in_a_popup()
{
    QObject *popup = m_window->findChild<QObject *>(QStringLiteral("popup"));
    QVERIFY(popup);
    QVERIFY(QMetaObject::invokeMethod(popup, "open"));
    QTRY_VERIFY(popup->property("opened").toBool());
    QTRY_VERIFY(find("popped"));
    // Qt does not follow a scroll: one of the two places is put right by the switch
    setAccessibleRowsEnabled(true);
    moveTo("popped", 400);
    QTRY_COMPARE(told("pop"), numbered("pop", 6, 11));
    moveTo("popped", 0);
    QTRY_COMPARE(told("pop"), numbered("pop", 0, 5));
}

void AccessibleRowsTest::nothing_changes_where_nothing_is_wrong()
{
    layOut("list");
    layOut("grid");
    QCOMPARE(putRight(find("list")), 0);
    QCOMPARE(putRight(find("grid")), 0);
}

void AccessibleRowsTest::off_nothing_is_put_right()
{
    QVERIFY(!isAccessibleRowsEnabled());
    layOut("list");
    moveTo("list", 400);
    QTest::qWait(300);
    QCOMPARE(told("row"), numbered("row", 0, 5));
}

void AccessibleRowsTest::on_a_view_is_put_right_after_it_has_drawn()
{
    layOut("list");
    layOut("grid");
    setAccessibleRowsEnabled(true);
    QVERIFY(isAccessibleRowsEnabled());
    moveTo("list", 400);
    moveTo("grid", 400);
    QTRY_COMPARE(told("row"), numbered("row", 6, 11));
    QTRY_COMPARE(told("cell"), numbered("cell", 12, 23));
    moveTo("list", 0);
    QTRY_COMPARE(told("row"), numbered("row", 0, 5));
    // Qt's own pass puts it wrong again, and the next frame is followed
    moveTo("list", 400);
    QTRY_COMPARE(told("row"), numbered("row", 6, 11));
    layOut("list");
    moveTo("list", 0);
    QTRY_COMPARE(told("row"), numbered("row", 0, 5));
    setAccessibleRowsEnabled(false);
    moveTo("list", 400);
    QTest::qWait(300);
    QCOMPARE(told("row"), numbered("row", 0, 5));
}

void AccessibleRowsTest::on_a_window_made_later_is_followed_too()
{
    setAccessibleRowsEnabled(true);
    m_window.reset();
    init();
    layOut("list");
    moveTo("list", 400);
    QTRY_COMPARE(told("row"), numbered("row", 6, 11));
}

void AccessibleRowsTest::nothing_runs_while_no_assistive_technology_is_in_use()
{
    layOut("list");
    QAccessible::setActive(false);
    setAccessibleRowsEnabled(true);
    moveTo("list", 400);
    QTest::qWait(300);
    // read with assistive technology in use again, before anything is looked at
    QAccessible::setActive(true);
    QCOMPARE(told("row"), numbered("row", 0, 5));
    // coming into use, the windows are looked at
    QTRY_COMPARE(told("row"), numbered("row", 6, 11));
}

// A window tells of its frames from the render thread, so the word arrives later, also
// after the window has gone: the window of a popup or of a native container goes while
// it still draws
void AccessibleRowsTest::a_frame_of_a_window_that_is_gone_is_not_followed()
{
    setAccessibleRowsEnabled(true);
    for (int i = 0; i < 20; ++i) {
        auto *window = new QQuickWindow;
        window->resize(100, 100);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        std::thread render([window] { emit window->frameSwapped(); });
        render.join();
        delete window;
        QCoreApplication::processEvents();
    }
    QTest::qWait(300);
}

void AccessibleRowsTest::a_frame_that_arrives_after_the_switch_went_off_is_not_followed()
{
    layOut("list");
    moveTo("list", 400);
    QCOMPARE(told("row"), numbered("row", 0, 5));
    setAccessibleRowsEnabled(true);
    QQuickWindow *window = m_window.get();
    std::thread render([window] { emit window->frameSwapped(); });
    render.join();
    setAccessibleRowsEnabled(false);
    QTest::qWait(300);
    QCOMPARE(told("row"), numbered("row", 0, 5));
}

QTEST_MAIN(AccessibleRowsTest)
#include "accessiblerowstest.moc"
