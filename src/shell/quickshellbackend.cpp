// SPDX-License-Identifier: BSD-3-Clause
// The shell's backend made of Qt Quick Controls: QtQuickBars.qml holds the bars and reads
// the tabs and the accessory from the shell itself; this class gives it the navigation
// bar's content for the current tab and the window's safe area, and passes on what the
// user did.
#include "shellbackend_p.h"

#include "shellaction.h"
#include "systembars_p.h"

#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QStyleHints>

namespace NativeExtras {

namespace {

class QuickShellBackend : public ShellBackend
{
    Q_OBJECT

public:
    explicit QuickShellBackend(AppShell *shell) : ShellBackend(shell)
    {
        QQmlEngine *engine = qmlEngine(shell);
        if (!engine) {
            qWarning("AppShell: no QML engine, the Qt Quick bars are not shown");
            return;
        }
        QQmlComponent component(
                engine, QUrl(QStringLiteral("qrc:/qt/qml/NativeExtras/Shell/QtQuickBars.qml")),
                QQmlComponent::PreferSynchronous);
        m_bars = qobject_cast<QQuickItem *>(component.createWithInitialProperties(
                { { QStringLiteral("shell"), QVariant::fromValue(shell) } }, qmlContext(shell)));
        if (!m_bars) {
            qWarning("AppShell: QtQuickBars: %s", qPrintable(component.errorString()));
            return;
        }
        m_bars->setParent(this);
        m_bars->setParentItem(shell);
        m_bars->setZ(1); // over the tabs
        connect(m_bars, SIGNAL(backClicked()), this, SLOT(back()));
        connect(m_bars, SIGNAL(searchEdited(QString)), this, SLOT(search(QString)));
        connect(m_bars, SIGNAL(insetsChanged()), this, SLOT(reportInsets()));
        connect(m_bars, SIGNAL(topBarDarkChanged()), this, SLOT(updateStatusBar()));
        // Qt sets the status bar's icons anew when the system's color scheme changes and
        // when the app comes back; queued, so that this comes after it
        connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this,
                &QuickShellBackend::updateStatusBar, Qt::QueuedConnection);
        connect(qGuiApp, &QGuiApplication::applicationStateChanged, this,
                &QuickShellBackend::updateStatusBar, Qt::QueuedConnection);
        connect(shell, &QQuickItem::windowChanged, this, &QuickShellBackend::watchWindow);
        watchWindow();
    }

    ~QuickShellBackend() override { delete m_bars; }

    void tabsChanged() override { }
    void currentIndexChanged() override
    {
        updateBar();
        reportInsets();
    }
    void pagesChanged(int index) override
    {
        if (index == shell()->currentIndex())
            updateBar();
    }
    // the title changes with the page stack at once; nothing moves in this bar
    void transitionChanged(int, qreal, qreal, int, bool) override { }
    void accessoryChanged() override { }

private slots:
    void back() { requestBack(shell()->currentIndex()); }
    void search(const QString &text) { setSearchText(shell()->currentIndex(), text); }

    void reportInsets()
    {
        if (m_bars) {
            setInsets(shell()->currentIndex(), m_bars->property("topInset").toReal(),
                      m_bars->property("bottomInset").toReal());
        }
    }

    // The window's safe area (status bar, home indicator), as far as it reaches into the
    // shell: the bars keep their controls out of it.
    void updateSafeArea()
    {
        if (!m_bars)
            return;
        qreal top = 0;
        qreal bottom = 0;
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
        if (const QQuickWindow *window = shell()->window()) {
            const QMargins margins = window->safeAreaMargins();
            const QRectF rect = shell()->mapRectToScene(shell()->boundingRect());
            top = qMax(0.0, margins.top() - rect.top());
            bottom = qMax(0.0, margins.bottom() - (window->height() - rect.bottom()));
        }
#endif
        m_bars->setProperty("safeTop", top);
        m_bars->setProperty("safeBottom", bottom);
        updateStatusBar();
    }

    // only where the top bar lies under the status bar
    void updateStatusBar()
    {
        if (m_bars && m_bars->property("safeTop").toReal() > 0)
            setStatusBarForegroundLight(m_bars->property("topBarDark").toBool());
    }

private:
    void watchWindow()
    {
        if (m_window)
            m_window->disconnect(this);
        m_window = shell()->window();
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
        if (m_window) {
            connect(m_window, &QWindow::safeAreaMarginsChanged, this,
                    &QuickShellBackend::updateSafeArea);
            connect(m_window, &QWindow::heightChanged, this, &QuickShellBackend::updateSafeArea);
        }
#endif
        updateSafeArea();
    }

    // the current tab's top page in the bar
    void updateBar()
    {
        const ShellTab *current = tab(shell()->currentIndex());
        if (!m_bars || !current)
            return;
        const QList<BarPage> pages = barPages(current);
        QVariantList actions;
        for (ShellAction *action : pages.last().trailingActions)
            actions << QVariant::fromValue(action);
        m_bars->setProperty("title", pages.last().title);
        m_bars->setProperty("backVisible", pages.size() > 1);
        m_bars->setProperty("trailingActions", actions);
    }

    QQuickItem *m_bars = nullptr;
    QPointer<QQuickWindow> m_window;
};

} // namespace

std::unique_ptr<ShellBackend> createQuickShellBackend(AppShell *shell)
{
    return std::make_unique<QuickShellBackend>(shell);
}

} // namespace NativeExtras

#include "quickshellbackend.moc"
