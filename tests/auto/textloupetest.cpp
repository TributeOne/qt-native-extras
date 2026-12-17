// SPDX-License-Identifier: BSD-3-Clause
// TextLoupe against a recording backend of the system's loupe, in a window of the offscreen
// platform: where the loupe is asked to be, in the window's coordinates. The
// UITextLoupeSession itself is tested by hand (tests/manual/text.md).
#include "testtextloupebackend.h"
#include "textloupe.h"

#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QSignalSpy>
#include <QTest>

#include <memory>

using namespace NativeExtras;

class TextLoupeTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void supported();
    void followsTheFinger();
    void tracksTheCaret();
    void moveWithoutBegin();
    void beginWhileShown();
    void declined();
    void itemGone();
    void destroyedWhileShown();
    void unsupportedShowsNothing();

private:
    TextLoupe *loupe() const { return m_root->findChild<TextLoupe *>(); }
    QQuickItem *field() const { return m_root->findChild<QQuickItem *>("field"); }

    std::unique_ptr<QQuickView> m_view;
    QQuickItem *m_root = nullptr;
};

static const char *s_scene = R"(
import QtQuick
import NativeExtras.Text

Item {
    width: 400
    height: 600

    Rectangle {
        objectName: "field"
        x: 20; y: 100; width: 300; height: 40
    }

    TextLoupe {}
}
)";

void TextLoupeTest::init()
{
    m_view = std::make_unique<QQuickView>();
    QQmlComponent component(m_view->engine());
    component.setData(s_scene, QUrl(QStringLiteral("loupe.qml")));
    m_root = qobject_cast<QQuickItem *>(component.create());
    QVERIFY2(m_root, qPrintable(component.errorString()));
    m_view->setContent(QUrl(QStringLiteral("loupe.qml")), &component, m_root);
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
    QVERIFY(loupe() && field());
}

void TextLoupeTest::cleanup()
{
    m_view.reset();
    m_root = nullptr;
}

// iOS 17 or later only
void TextLoupeTest::supported()
{
    QVERIFY(!TextLoupe::isSupported());
    QVERIFY(!loupe()->isActive());
}

// the item's coordinates become the window's; an empty caret rect stays empty (no caret),
// and without one there is no caret to track (UITextLoupeSession wants a rect for that)
void TextLoupeTest::followsTheFinger()
{
    TestTextLoupeBackend *backend = TestTextLoupeBackend::install(loupe());
    const std::shared_ptr<QStringList> calls = backend->calls;
    QSignalSpy active(loupe(), &TextLoupe::activeChanged);
    QVERIFY(loupe()->begin(field(), QPointF(10, 20), QRectF(5, 10, 2, 20)));
    QVERIFY(loupe()->isActive());
    loupe()->move(QPointF(40, 20), QRectF(35, 10, 2, 20));
    loupe()->move(QPointF(60, 22), QRectF(), true);
    loupe()->end();
    QVERIFY(!loupe()->isActive());
    QCOMPARE(active.size(), 2);
    QCOMPARE(*calls,
             QStringList({ "begin 30,120 caret 25,110 2x20", "move 60,120 caret 55,110 2x20",
                           "move 80,122", "end" }));
    loupe()->end(); // nothing shown: nothing happens
    QCOMPARE(calls->size(), 4);
}

// as over the system's text: the loupe stays on the caret's line, which the app snaps to its
// text layout, from the first moment on
void TextLoupeTest::tracksTheCaret()
{
    TestTextLoupeBackend *backend = TestTextLoupeBackend::install(loupe());
    const std::shared_ptr<QStringList> calls = backend->calls;
    QVERIFY(loupe()->begin(field(), QPointF(10, 23), QRectF(8, 2, 2, 20), true));
    loupe()->move(QPointF(40, 31), QRectF(38, 2, 2, 20), true);
    loupe()->end();
    QCOMPARE(*calls,
             QStringList({ "begin 30,123 caret 28,102 2x20 tracking",
                           "move 60,131 caret 58,102 2x20 tracking", "end" }));
}

void TextLoupeTest::moveWithoutBegin()
{
    TestTextLoupeBackend *backend = TestTextLoupeBackend::install(loupe());
    const std::shared_ptr<QStringList> calls = backend->calls;
    loupe()->move(QPointF(1, 1));
    QVERIFY(calls->isEmpty());
    QVERIFY(!loupe()->isActive());
}

// a second begin() ends the loupe shown and shows the new one
void TextLoupeTest::beginWhileShown()
{
    TestTextLoupeBackend *first = TestTextLoupeBackend::install(loupe());
    const std::shared_ptr<QStringList> firstCalls = first->calls;
    QVERIFY(loupe()->begin(field(), QPointF(0, 0)));
    TestTextLoupeBackend *second = TestTextLoupeBackend::install(loupe());
    const std::shared_ptr<QStringList> secondCalls = second->calls;
    QSignalSpy active(loupe(), &TextLoupe::activeChanged);
    QVERIFY(loupe()->begin(field(), QPointF(1, 1)));
    QCOMPARE(*firstCalls, QStringList({ "begin 20,100", "end" }));
    QCOMPARE(*secondCalls, QStringList({ "begin 21,101" }));
    QVERIFY(loupe()->isActive());
    QCOMPARE(active.size(), 0);
    loupe()->end();
}

// the system may decline (UITextLoupeSession returns nil): nothing is shown
void TextLoupeTest::declined()
{
    TestTextLoupeBackend *backend = TestTextLoupeBackend::install(loupe(), true);
    const std::shared_ptr<QStringList> calls = backend->calls;
    QVERIFY(!loupe()->begin(field(), QPointF(0, 0)));
    QVERIFY(!loupe()->isActive());
    loupe()->move(QPointF(1, 1));
    QCOMPARE(*calls, QStringList({ "begin 20,100" }));
}

// the item went: the next move ends the loupe
void TextLoupeTest::itemGone()
{
    TestTextLoupeBackend *backend = TestTextLoupeBackend::install(loupe());
    const std::shared_ptr<QStringList> calls = backend->calls;
    QVERIFY(loupe()->begin(field(), QPointF(0, 0)));
    delete field();
    loupe()->move(QPointF(1, 1));
    QCOMPARE(*calls, QStringList({ "begin 20,100", "end" }));
    QVERIFY(!loupe()->isActive());
}

void TextLoupeTest::destroyedWhileShown()
{
    TestTextLoupeBackend *backend = TestTextLoupeBackend::install(loupe());
    const std::shared_ptr<QStringList> calls = backend->calls;
    QVERIFY(loupe()->begin(field(), QPointF(0, 0)));
    delete loupe();
    QCOMPARE(calls->last(), QStringLiteral("end"));
}

void TextLoupeTest::unsupportedShowsNothing()
{
    QTest::ignoreMessage(QtWarningMsg, "TextLoupe: the system has no loupe here, nothing shown");
    QVERIFY(!loupe()->begin(field(), QPointF(0, 0)));
    QVERIFY(!loupe()->isActive());
}

QTEST_MAIN(TextLoupeTest)
#include "textloupetest.moc"
