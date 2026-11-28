// SPDX-License-Identifier: BSD-3-Clause
// iOS: the shell's native backend, the system's bars from ios/ShellController.swift
// (iOS 26 or later) over the Qt window's view. Compiled with ARC (see CMakeLists.txt). All
// callbacks arrive on the main thread, which is also Qt's GUI thread. No UIKit type leaves
// this file.
#include "shellbackend_p.h"

#include "shellaccessibility_p.h"
#include "shellaccessory.h"
#include "shellaction.h"

#include <QHash>
#include <QImage>
#include <QPointer>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>

#import <UIKit/UIKit.h>
#import "NativeExtrasShell-Swift.h"

namespace NativeExtras {

namespace {

UIView *viewOf(QWindow *window)
{
    return (__bridge UIView *)reinterpret_cast<void *>(window->winId());
}

// a file or resource URL as an image; nil if there is none
UIImage *loadImage(const QUrl &url)
{
    if (url.isEmpty())
        return nil;
    const QString path = url.scheme() == QLatin1String("qrc") ? QLatin1Char(':') + url.path()
            : url.isLocalFile() ? url.toLocalFile() : url.toString();
    const QImage image(path);
    if (image.isNull())
        return nil;
    CGImageRef cg = image.toCGImage();
    if (!cg)
        return nil;
    UIImage *ui = [UIImage imageWithCGImage:cg]; // one pixel per point
    CGImageRelease(cg);
    return ui;
}

// Only created on iOS 26 or later (createPlatformShellBackend). The compiler does not carry
// an availability attribute of a C++ class into its members, hence the pragma.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunguarded-availability-new"
class IosShellBackend : public ShellBackend
{
public:
    explicit IosShellBackend(AppShell *shell) : ShellBackend(shell)
    {
        m_controller = [[NEShellController alloc] init];
        QPointer<IosShellBackend> self(this);
        m_controller.onTabSelected = ^(NSInteger tab) {
            if (self)
                self->selectTab(int(tab));
        };
        m_controller.onBack = ^(NSInteger tab) {
            if (self)
                self->requestBack(int(tab));
        };
        m_controller.onSearchText = ^(NSInteger tab, NSString *text) {
            if (self)
                self->setSearchText(int(tab), QString::fromNSString(text));
        };
        m_controller.onInsetsChanged = ^(NSInteger tab, CGFloat top, CGFloat bottom) {
            if (self)
                self->setInsets(int(tab), top, bottom);
        };
        m_controller.onAccessoryTapped = ^{
            if (self && self->m_accessory)
                emit self->m_accessory->tapped();
        };
        // the accessibility settings the drawn scroll edge effect follows, also when the
        // user changes them while the app runs
        const auto observe = [self](NSNotificationName name) {
            return [NSNotificationCenter.defaultCenter addObserverForName:name
                                                                  object:nil
                                                                   queue:NSOperationQueue.mainQueue
                                                              usingBlock:^(NSNotification *) {
                if (self)
                    self->scrollEdgeAppearanceChanged();
            }];
        };
        m_accessibilityObservers = @[
            observe(UIAccessibilityReduceTransparencyStatusDidChangeNotification),
            observe(UIAccessibilityDarkerSystemColorsStatusDidChangeNotification)
        ];
        install();
    }

    ~IosShellBackend() override
    {
        // no more callbacks from the controller while it goes away
        m_controller.onTabSelected = nil;
        m_controller.onBack = nil;
        m_controller.onSearchText = nil;
        m_controller.onInsetsChanged = nil;
        m_controller.onAccessoryTapped = nil;
        for (id observer in m_accessibilityObservers)
            [NSNotificationCenter.defaultCenter removeObserver:observer];
        setAccessibilityShell(nullptr);
        if (m_installed)
            [m_controller uninstall];
    }

    void tabsChanged() override
    {
        // the shell sends every tab's pages again after this
        for (auto &connections : m_pageConnections)
            disconnectAll(connections);
        m_pageConnections.clear();
        NSMutableArray<NEShellTabInfo *> *infos = [NSMutableArray array];
        for (const ShellTab *tab : tabs()) {
            NEShellTabInfo *info = [[NEShellTabInfo alloc] init];
            info.title = tab->title().toNSString();
            info.symbolName = tab->icon()->name().toNSString();
            info.image = loadImage(tab->icon()->source());
            info.isSearch = tab->role() == ShellTab::Search;
            [infos addObject:info];
        }
        [m_controller setTabs:infos];
    }

    void currentIndexChanged() override { [m_controller selectTab:shell()->currentIndex()]; }

    void pagesChanged(int index) override
    {
        const ShellTab *t = tab(index);
        if (!t)
            return;
        QList<QMetaObject::Connection> &connections = m_pageConnections[index];
        disconnectAll(connections);
        NSMutableArray<NEShellBarPage *> *pages = [NSMutableArray array];
        for (const BarPage &entry : barPages(t)) {
            NEShellBarPage *page = [[NEShellBarPage alloc] init];
            page.identifier = NSInteger(quintptr(entry.item));
            page.title = entry.title.toNSString();
            // a change of an action's text, icon or enabled state: the pages again
            page.trailingActions = barActions(entry.trailingActions, connections,
                                              [this, index] { pagesChanged(index); });
            [pages addObject:page];
        }
        [m_controller setPages:pages inTab:index];
    }

    void transitionChanged(int tab, qreal top, qreal below, int routes, bool running) override
    {
        [m_controller setTransitionInTab:tab top:top below:below routes:routes running:running];
    }

    // The one place that says which iOS version shows the scroll edge effect how.
    // iOS 27 or later: the system's effect blurs what is on screen behind the stand-in
    // scroll view, and that is Qt's content (ios/NavigationBarController.swift).
    // iOS 26: its effect lays the scroll view's background over the scroll view's content.
    // Behind the stand-in the background is Qt's content itself, so nothing changes on
    // screen (tried on iOS 26.7.2 with both styles), and the shell draws the effect.
    ScrollEdgeEffect scrollEdgeEffect() const override
    {
        if (@available(iOS 27.0, *))
            return ScrollEdgeEffect::System;
        return ScrollEdgeEffect::Drawn;
    }

    // The system's bars follow these two settings by themselves, and so does its scroll
    // edge effect on iOS 27; the drawn one is told.
    bool reduceTransparency() const override
    {
        return UIAccessibilityIsReduceTransparencyEnabled();
    }
    bool increaseContrast() const override { return UIAccessibilityDarkerSystemColorsEnabled(); }

    void scrollEdgeEffectChanged() override
    {
        switch (shell()->scrollEdgeEffect()) {
        case AppShell::SoftEdgeEffect:
            m_controller.scrollEdgeStyle = NEShellScrollEdgeStyleSoft;
            break;
        case AppShell::HardEdgeEffect:
            m_controller.scrollEdgeStyle = NEShellScrollEdgeStyleHard;
            break;
        case AppShell::AutomaticEdgeEffect:
        case AppShell::NoEdgeEffect: // not shown: the shell reports no distances
            m_controller.scrollEdgeStyle = NEShellScrollEdgeStyleAutomatic;
            break;
        }
    }

    void scrollEdgesChanged(int tab, qreal top, qreal bottom) override
    {
        [m_controller setScrollEdgesInTab:tab top:top bottom:bottom];
    }

    void accessoryChanged() override
    {
        disconnectAll(m_accessoryConnections);
        m_accessory = shell()->accessory();
        if (m_accessory) {
            const auto update = [this] { updateAccessory(); };
            m_accessoryConnections
                    << connect(m_accessory, &ShellAccessory::titleChanged, this, update)
                    << connect(m_accessory, &ShellAccessory::subtitleChanged, this, update)
                    << connect(m_accessory, &ShellAccessory::imageChanged, this, update)
                    << connect(m_accessory, &ShellAccessory::actionsChanged, this, update)
                    << connect(m_accessory, &ShellAccessory::visibleChanged, this, update)
                    << connect(m_accessory, &QObject::destroyed, this, update);
        }
        updateAccessory();
    }

private:
    static void disconnectAll(QList<QMetaObject::Connection> &connections)
    {
        for (const QMetaObject::Connection &connection : std::as_const(connections))
            QObject::disconnect(connection);
        connections.clear();
    }

    // the actions for the Swift side; `changed` runs when one of them changes
    template <typename Changed>
    NSArray<NEShellBarAction *> *barActions(const QList<ShellAction *> &actions,
                                            QList<QMetaObject::Connection> &connections,
                                            Changed changed)
    {
        NSMutableArray<NEShellBarAction *> *out = [NSMutableArray array];
        for (ShellAction *action : actions) {
            if (!action)
                continue;
            NEShellBarAction *bar = [[NEShellBarAction alloc] init];
            bar.title = action->text().toNSString();
            bar.symbolName = action->icon()->name().toNSString();
            bar.image = loadImage(action->icon()->source());
            bar.isEnabled = action->isEnabled();
            QPointer<ShellAction> guard(action);
            bar.handler = ^{
                if (guard)
                    guard->trigger();
            };
            [out addObject:bar];
            // queued: an action may change itself in its own triggered handler, and the
            // button it came from must not be replaced while UIKit still delivers its tap
            const auto type = Qt::QueuedConnection;
            connections << connect(action, &ShellAction::textChanged, this, changed, type)
                        << connect(action, &ShellAction::iconChanged, this, changed, type)
                        << connect(action, &ShellAction::enabledChanged, this, changed, type);
        }
        return out;
    }

    void updateAccessory()
    {
        disconnectAll(m_actionConnections);
        if (!m_accessory || !m_accessory->isVisible()) {
            [m_controller removeAccessory];
            return;
        }
        NSArray<NEShellBarAction *> *actions = barActions(
                m_accessory->actionList(), m_actionConnections, [this] { updateAccessory(); });
        [m_controller setAccessoryWithTitle:m_accessory->title().toNSString()
                                   subtitle:m_accessory->subtitle().toNSString()
                                    actions:actions];
        const QUrl url = m_accessory->image();
        if (url == m_imageUrl)
            return;
        // a new image: decoded off the main thread (a PNG decode and a CGImage copy take
        // milliseconds, typically right when a page transition starts); the bar changes
        // when it is ready
        m_imageUrl = url;
        QPointer<IosShellBackend> self(this);
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
            UIImage *image = loadImage(url);
            dispatch_async(dispatch_get_main_queue(), ^{
                if (!self || url != self->m_imageUrl)
                    return; // a newer image came meanwhile
                [self->m_controller setAccessoryImage:image];
            });
        });
    }

    // The Qt view only sits in a UIWindow once the window is shown; retry until then.
    void install()
    {
        QQuickWindow *window = shell()->window();
        UIViewController *root =
                window && window->handle() ? viewOf(window).window.rootViewController : nil;
        if (!root) {
            if (++m_installTries < 100)
                QTimer::singleShot(50, this, [this] { install(); });
            else
                qWarning("AppShell: no UIWindow for the Qt view, the native bars are not shown");
            return;
        }
        [m_controller installIn:root];
        m_controller.qtView = viewOf(window);
        setAccessibilityShell(shell());
        [m_controller bringToFront];
        m_installed = true;
        // Qt raises its view with bringSubviewToFront when the window is shown or
        // activated (also on return from the background). Both signals arrive around
        // that call, so the bars go back on top one event later.
        const auto raise = [this] { [m_controller bringToFront]; };
        connect(window, &QWindow::activeChanged, this, raise, Qt::QueuedConnection);
        connect(window, &QWindow::visibleChanged, this, raise, Qt::QueuedConnection);
        // again in a window: the selection also reports the insets
        [m_controller selectTab:shell()->currentIndex()];
    }

    NEShellController *m_controller = nil;
    NSArray *m_accessibilityObservers = nil;
    bool m_installed = false;
    int m_installTries = 0;
    QHash<int, QList<QMetaObject::Connection>> m_pageConnections;
    QPointer<ShellAccessory> m_accessory;
    QList<QMetaObject::Connection> m_accessoryConnections;
    QList<QMetaObject::Connection> m_actionConnections;
    QUrl m_imageUrl;
};
#pragma clang diagnostic pop

} // namespace

bool platformShellBackendAvailable()
{
    if (@available(iOS 26, *))
        return true;
    return false;
}

std::unique_ptr<ShellBackend> createPlatformShellBackend(AppShell *shell)
{
    if (platformShellBackendAvailable())
        return std::make_unique<IosShellBackend>(shell);
    return createQuickShellBackend(shell);
}

} // namespace NativeExtras
