// SPDX-License-Identifier: BSD-3-Clause
// The keyboard closes before the focus leaves a text field (keyboardfirst_p.h), and the focus is
// afterwards where it would have been.

// the input context is a plugin inside this program
#define QT_STATICPLUGIN

#include "keyboard.h"
#include "keyboardfirst_p.h"
#include "pagenavigator.h"

#include <QGuiApplication>
#include <QInputMethod>
#include <QInputMethodEvent>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickView>
#include <QSignalSpy>
#include <QTest>

#include <QtPlugin>
#include <QtGui/private/qwindow_p.h>
#include <qpa/qplatforminputcontext.h>
#include <qpa/qplatforminputcontextplugin_p.h>

#include <memory>

namespace NativeExtras {

// What QIOSInputContext does with the focus (Qt 6.11.3): the keyboard is there for a focus object
// that takes text, and once it is asked to hide, the window loses its focus object.
class InputContext : public QPlatformInputContext
{
public:
    static inline InputContext *instance = nullptr;
    QStringList calls; // "late": told to commit or reset for the keyboard that is still there

    InputContext() { instance = this; }
    bool isValid() const override { return true; }
    bool isInputPanelVisible() const override { return m_visible; }
    void setFocusObject(QObject *) override
    {
        reset();
        setVisible(inputMethodAccepted());
    }
    void commit() override
    {
        if (m_visible)
            calls.append("late commit");
    }
    void reset() override
    {
        if (m_visible)
            calls.append("late reset");
    }
    void hideInputPanel() override
    {
        if (!m_visible)
            return;
        calls.append("hide");
        setVisible(false);
        if (QWindow *window = QGuiApplication::focusWindow())
            static_cast<QWindowPrivate *>(QObjectPrivate::get(window))->clearFocusObject();
    }

private:
    void setVisible(bool visible)
    {
        if (visible == m_visible)
            return;
        m_visible = visible;
        if (visible)
            calls.append("show");
        emitInputPanelVisibleChanged();
    }
    bool m_visible = false;
};

} // namespace NativeExtras

class InputContextPlugin : public QPlatformInputContextPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QPlatformInputContextFactoryInterface_iid FILE "keyboardfirsttest.json")
public:
    QPlatformInputContext *create(const QString &, const QStringList &) override
    {
        return new NativeExtras::InputContext;
    }
};

Q_IMPORT_PLUGIN(InputContextPlugin)

namespace NativeExtras {

static const char *const kPage = R"(
import QtQuick

Item {
    property alias field: one
    property alias other: two
    property bool wants: false
    TextInput { id: one; focus: parent.wants; width: 400; height: 40 }
    TextInput { id: two; y: 40; width: 400; height: 40 }
}
)";

class KeyboardFirstTest : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase() { m_device = QTest::createTouchDevice(); }
    void init();
    void cleanup();
    void push_data();
    void push();
    void pushToAField();
    void popToAField();
    void swipe_data();
    void swipe();
    void fromFieldToField();
    void hide();
    void hideWhileComposing();
    void fieldBesideTheNavigator();
    void otherSystems();

private:
    QQuickItem *field(QQuickItem *page, const char *name = "field") const
    {
        return page->property(name).value<QQuickItem *>();
    }
    void tap(QQuickItem *item)
    {
        const QPoint at = item->mapToScene(QPointF(200, 20)).toPoint();
        QTest::touchEvent(m_view.get(), m_device).press(0, at);
        QTest::touchEvent(m_view.get(), m_device).release(0, at);
    }
    // what the keyboard and its context were asked since the last call
    QStringList calls() { return std::exchange(InputContext::instance->calls, {}); }

    QPointingDevice *m_device = nullptr;
    std::unique_ptr<QQuickView> m_view;
    std::unique_ptr<QQmlComponent> m_page;
    std::unique_ptr<PageNavigator> m_navigator;
    QQuickItem *m_first = nullptr;
};

void KeyboardFirstTest::init()
{
    QVERIFY(InputContext::instance);
    KeyboardFirst::s_enabled = true;
    m_view = std::make_unique<QQuickView>();
    m_view->resize(400, 600);
    m_page = std::make_unique<QQmlComponent>(m_view->engine());
    m_page->setData(kPage, QUrl("keyboardfirsttest.qml"));
    m_navigator = std::make_unique<PageNavigator>();
    QQmlEngine::setContextForObject(m_navigator.get(), m_view->engine()->rootContext());
    m_navigator->setPageTransition(PageNavigator::SlideTransition);
    m_navigator->setSize(QSizeF(400, 600));
    m_navigator->setParentItem(m_view->contentItem());
    m_navigator->setFocus(true);
    m_first = m_navigator->push(m_page.get(), {}, true);
    QVERIFY2(m_first, qPrintable(m_page->errorString()));
    m_view->show();
    m_view->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(m_view.get()));
    tap(field(m_first));
    QVERIFY(field(m_first)->hasActiveFocus());
    QCOMPARE(calls(), QStringList { "show" });
}

void KeyboardFirstTest::cleanup()
{
    m_navigator.reset();
    m_page.reset();
    m_view.reset();
    calls();
}

void KeyboardFirstTest::push_data()
{
    QTest::addColumn<bool>("immediate");
    QTest::newRow("slides") << false;
    QTest::newRow("at once") << true;
}

void KeyboardFirstTest::push()
{
    QFETCH(bool, immediate);
    QQuickItem *page = m_navigator->push(m_page.get(), {}, immediate);
    QCOMPARE(calls(), QStringList { "hide" });
    // the keys go to the page, as ever
    QVERIFY(m_navigator->hasActiveFocus());
    QVERIFY(m_view->activeFocusItem() && m_view->activeFocusItem()->isAncestorOf(page));
    QTRY_VERIFY(!m_navigator->running());
    tap(field(page));
    QVERIFY(field(page)->hasActiveFocus());
    QCOMPARE(calls(), QStringList { "show" });
}

void KeyboardFirstTest::pushToAField()
{
    QQuickItem *page = m_navigator->push(m_page.get(), { { "wants", true } });
    QVERIFY(field(page)->hasActiveFocus());
    QVERIFY(!calls().contains("hide"));
    QVERIFY(QGuiApplication::inputMethod()->isVisible());
}

// the page below still has its field, which opens the keyboard again
void KeyboardFirstTest::popToAField()
{
    QVERIFY(m_navigator->push(m_page.get(), {}, true));
    calls();
    QVERIFY(m_navigator->pop(true));
    QVERIFY(field(m_first)->hasActiveFocus());
    QCOMPARE(calls(), QStringList { "show" });
}

void KeyboardFirstTest::swipe_data()
{
    QTest::addColumn<int>("distance");
    QTest::addColumn<int>("depth");
    QTest::newRow("back") << 300 << 1;
    QTest::newRow("given up") << 60 << 2;
}

// the keyboard closes as the swipe begins, and stays closed (PageNavigator::releaseFocus)
void KeyboardFirstTest::swipe()
{
    QFETCH(int, distance);
    QFETCH(int, depth);
    QQuickItem *page = m_navigator->push(m_page.get(), {}, true);
    tap(field(page));
    QVERIFY(field(page)->hasActiveFocus());
    calls();
    QPoint at(8, 300);
    QTest::touchEvent(m_view.get(), m_device).press(0, at);
    for (int moved = 0; moved < distance; moved += 12) {
        QTest::qWait(8);
        at += QPoint(12, 0);
        QTest::touchEvent(m_view.get(), m_device).move(0, at);
    }
    QVERIFY(m_navigator->userGestureInProgress());
    QCOMPARE(calls(), QStringList { "hide" });
    QCOMPARE(m_view->activeFocusItem(), m_navigator.get());
    QTest::qWait(60); // at rest: the place decides
    QTest::touchEvent(m_view.get(), m_device).release(0, at);
    QTRY_VERIFY(!m_navigator->userGestureInProgress() && !m_navigator->running());
    QCOMPARE(m_navigator->depth(), depth);
    QCOMPARE(m_view->activeFocusItem(), m_navigator.get());
    QCOMPARE(calls(), QStringList());
    QQuickItem *next = field(depth == 2 ? page : m_first);
    tap(next);
    QVERIFY(next->hasActiveFocus());
    QCOMPARE(calls(), QStringList { "show" });
}

void KeyboardFirstTest::fromFieldToField()
{
    const QSignalSpy visible(QGuiApplication::inputMethod(), &QInputMethod::visibleChanged);
    tap(field(m_first, "other"));
    QVERIFY(field(m_first, "other")->hasActiveFocus());
    QCOMPARE(visible.size(), 0);
}

void KeyboardFirstTest::hide()
{
    Keyboard keyboard;
    keyboard.hide();
    QCOMPARE(calls(), QStringList { "hide" });
    QVERIFY(!field(m_first)->hasFocus());
    QVERIFY(m_navigator->hasActiveFocus());
    keyboard.hide(); // nothing to do
    QCOMPARE(calls(), QStringList());
    QVERIFY(m_navigator->hasActiveFocus());
    tap(field(m_first));
    QVERIFY(field(m_first)->hasActiveFocus());
    QCOMPARE(calls(), QStringList { "show" });
}

// the text goes into the field first
void KeyboardFirstTest::hideWhileComposing()
{
    QInputMethodEvent composing("ka", {});
    QCoreApplication::sendEvent(field(m_first), &composing);
    QVERIFY(field(m_first)->property("inputMethodComposing").toBool());
    Keyboard keyboard;
    keyboard.hide();
    QCOMPARE(calls(), (QStringList { "late commit", "hide" }));
}

void KeyboardFirstTest::fieldBesideTheNavigator()
{
    QQmlComponent component(m_view->engine());
    component.setData("import QtQuick\nTextInput { y: 500; width: 400; height: 40 }",
                      QUrl("keyboardfirsttest2.qml"));
    const std::unique_ptr<QObject> made(component.create());
    auto *outside = qobject_cast<QQuickItem *>(made.get());
    QVERIFY(outside);
    outside->setParentItem(m_view->contentItem());
    tap(outside);
    QVERIFY(outside->hasActiveFocus());
    calls();
    QVERIFY(m_navigator->push(m_page.get(), {}, true));
    QVERIFY(outside->hasActiveFocus());
    QCOMPARE(calls(), QStringList());
}

void KeyboardFirstTest::otherSystems()
{
    KeyboardFirst::s_enabled = false;
    QVERIFY(m_navigator->push(m_page.get(), {}, true));
    QCOMPARE(calls(), (QStringList { "late commit", "late reset" }));
    QVERIFY(m_navigator->hasActiveFocus());
}

} // namespace NativeExtras

int main(int argc, char *argv[])
{
    qputenv("QT_IM_MODULE", "keyboardfirsttest");
    qputenv("QML_NO_TOUCH_COMPRESSION", "1");
    QGuiApplication app(argc, argv);
    NativeExtras::KeyboardFirstTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "keyboardfirsttest.moc"
