// SPDX-License-Identifier: BSD-3-Clause
import UIKit

// A tab as the Qt side describes it (ShellTab)
@objc(NEShellTabInfo)
public final class ShellTabInfo: NSObject {
    @objc public var title = ""
    @objc public var symbolName = ""
    @objc public var image: UIImage?
    @objc public var isSearch = false

    var icon: UIImage? {
        (symbolName.isEmpty ? nil : UIImage(systemName: symbolName)) ?? image
    }
}

// The look of the scroll edge effect under the bars (AppShell::ScrollEdgeEffect)
@objc(NEShellScrollEdgeStyle)
public enum ShellScrollEdgeStyle: Int {
    case automatic
    case soft
    case hard
}

// The system's bars over the Qt view (iOS 26 or later): a tab bar that may have a search
// tab, an accessory bar above it (bottomAccessory) and a navigation bar per tab.
//
// The tab bar controller covers the whole screen, but only its bars take touches
// (PassthroughHostView). The navigation bars only mirror the page stacks in Qt: Qt says
// which pages each tab has (setPages) and where they are during a transition
// (setTransition); a tap on the back button is reported (onBack) and changes nothing here
// until Qt has popped its page. Each tab is a NavigationBarController with a standalone
// UINavigationBar; see there for why.
//
// Everything shown comes from Qt at run time: tabs (setTabs), pages, the accessory's
// content. Nothing here knows what the app is about.
@available(iOS 26.0, *)
@objc(NEShellController)
public final class ShellController: NSObject, UITabBarControllerDelegate, UISearchResultsUpdating,
    UISearchControllerDelegate {
    @objc public var onTabSelected: ((Int) -> Void)?
    // the search tab's field: its text on every change ("" when the search ends)
    @objc public var onSearchText: ((Int, String) -> Void)?
    // the back button of a tab's navigation bar
    @objc public var onBack: ((Int) -> Void)?
    @objc public var onAccessoryTapped: (() -> Void)?
    // what the bars cover of the screen while the tab is shown: tab, top, bottom
    @objc public var onInsetsChanged: ((Int, CGFloat, CGFloat) -> Void)?
    // the Qt window's view, for VoiceOver's reading order (updateAccessibilityOrder)
    @objc public weak var qtView: UIView? {
        didSet { updateAccessibilityOrder() }
    }

    // of every tab, also of tabs made later
    @objc public var scrollEdgeStyle = ShellScrollEdgeStyle.automatic {
        didSet { barTabs.forEach { $0.scrollEdgeStyle = scrollEdgeStyle } }
    }

    private weak var rootView: UIView?
    private let tabController = UITabBarController()
    private var barTabs: [NavigationBarController] = []
    private var tabs: [UITab] = []
    private var infos: [ShellTabInfo] = []
    private var generation = 0
    private let accessory = AccessoryBarView()
    private var accessoryShown = false
    private let host = PassthroughHostView()
    private var lastInsets = (tab: -1, top: CGFloat(-1), bottom: CGFloat(-1))
    // the search tab: a UISearchController without a results controller on the tab's view
    // controller (UISearchTab places its field, the results are Qt's); the keyboard's top
    // in host coordinates (infinity while hidden), for the bottom inset
    private let search = UISearchController(searchResultsController: nil)
    private var searchIndex: Int?
    private var keyboardTop = CGFloat.infinity
    private var lastSearchText = ""

    @objc public override init() {
        super.init()
        tabController.delegate = self
        tabController.tabBarMinimizeBehavior = .never
        tabController.view.backgroundColor = .clear
        search.searchResultsUpdater = self
        search.delegate = self
        search.obscuresBackgroundDuringPresentation = false
        NotificationCenter.default.addObserver(self, selector: #selector(keyboardChanged(_:)),
                                               name: UIResponder.keyboardWillChangeFrameNotification, object: nil)
        NotificationCenter.default.addObserver(self, selector: #selector(keyboardChanged(_:)),
                                               name: UIResponder.keyboardWillHideNotification, object: nil)
        accessory.onTap = { [weak self] in self?.onAccessoryTapped?() }
        accessory.onLayout = { [weak self] in self?.reportInsets() }
        host.onLayout = { [weak self] in self?.reportInsets() }
        host.touchViews = { [weak self] in
            guard let self else { return [] }
            return [self.tabController.tabBar, self.accessory, self.search.searchBar] + self.barTabs.map(\.bar)
        }
    }

    // MARK: Called from Qt

    @objc public func install(in root: UIViewController) {
        guard host.superview == nil else { return }
        host.frame = root.view.bounds
        host.autoresizingMask = [.flexibleWidth, .flexibleHeight]
        tabController.view.frame = host.bounds
        tabController.view.autoresizingMask = [.flexibleWidth, .flexibleHeight]
        root.addChild(tabController)
        host.addSubview(tabController.view)
        root.view.addSubview(host)
        tabController.didMove(toParent: root)
        rootView = root.view
        updateAccessibilityOrder()
        hookEscape(root)
    }

    @objc public func uninstall() {
        search.isActive = false
        rootView?.accessibilityElements = nil
        rootView = nil
        if Self.escapeTarget === self { Self.escapeTarget = nil }
        tabController.willMove(toParent: nil)
        host.removeFromSuperview()
        tabController.view.removeFromSuperview()
        tabController.removeFromParent()
    }

    // Qt may raise its own view when the window gets active; keep the bars on top.
    @objc public func bringToFront() {
        host.superview?.bringSubviewToFront(host)
    }

    // The tabs in their order. The same number of tabs with the search tab in the same place
    // only changes titles and icons; anything else builds the tabs anew with empty page
    // stacks (the caller sets the pages and the selected tab again).
    @objc public func setTabs(_ new: [ShellTabInfo]) {
        let sameShape = new.count == infos.count && zip(new, infos).allSatisfy { $0.isSearch == $1.isSearch }
        infos = new
        if sameShape {
            for (tab, info) in zip(tabs, new) { apply(info, to: tab) }
            return
        }
        // the search controller moves to the new search tab's view controller
        if let old = searchIndex, barTabs.indices.contains(old) {
            search.isActive = false
            barTabs[old].navigationItem.searchController = nil
        }
        generation += 1
        searchIndex = new.firstIndex(where: \.isSearch)
        barTabs = new.map { _ in NavigationBarController() }
        var roots: [UIViewController] = barTabs
        if let index = searchIndex {
            // UIKit takes a search controller only from a view controller in a navigation
            // controller; its bar stays hidden (the tab's standalone bar shows title and
            // back button)
            let nav = UINavigationController(rootViewController: barTabs[index])
            nav.setNavigationBarHidden(true, animated: false)
            nav.view.backgroundColor = .clear
            roots[index] = nav
            barTabs[index].navigationItem.searchController = search
            barTabs[index].definesPresentationContext = true // presents inside the host, not over Qt
        }
        tabs = new.enumerated().map { index, info in
            let root = roots[index]
            let tab: UITab
            if index == searchIndex {
                let searchTab = UISearchTab { _ in root }
                searchTab.automaticallyActivatesSearch = true // field and keyboard come up with the tab
                tab = searchTab
            } else {
                tab = UITab(title: info.title, image: info.icon, identifier: "tab-\(generation)-\(index)") { _ in root }
            }
            apply(info, to: tab)
            return tab
        }
        for (index, barTab) in barTabs.enumerated() {
            barTab.onLayout = { [weak self] in self?.reportInsets() }
            barTab.onBack = { [weak self] in self?.onBack?(index) }
            barTab.scrollEdgeStyle = scrollEdgeStyle
        }
        tabController.tabs = tabs
        lastInsets = (-1, -1, -1)
        updateAccessibilityOrder()
    }

    // The search tab keeps the system's title and symbol unless Qt gives its own.
    private func apply(_ info: ShellTabInfo, to tab: UITab) {
        if tab is UISearchTab {
            if !info.title.isEmpty { tab.title = info.title }
            if let icon = info.icon { tab.image = icon }
        } else {
            tab.title = info.title
            tab.image = info.icon
        }
    }

    @objc public func selectTab(_ index: Int) {
        guard tabs.indices.contains(index) else { return }
        if tabController.selectedTab !== tabs[index] { tabController.selectedTab = tabs[index] }
        if index != searchIndex { endSearchEditing() }
        reportInsets()
        updateAccessibilityOrder()
    }

    // the page stack of a tab, first page first (see NavigationBarController.setPages)
    @objc(setPages:inTab:) public func setPages(_ pages: [ShellBarPage], inTab tab: Int) {
        guard barTabs.indices.contains(tab), !pages.isEmpty else { return }
        // a result opens: the keyboard goes
        if tab == searchIndex, pages.count > barTabs[tab].depth + 1 { endSearchEditing() }
        barTabs[tab].setPages(pages)
    }

    // Where Qt's top page (incl. a popping one) and the page below it are in tab `tab`, as
    // fractions of the width, its number of routes and whether a transition or back swipe
    // runs; the tab's bar moves its titles and fades its buttons with it.
    @objc(setTransitionInTab:top:below:routes:running:)
    public func setTransition(inTab tab: Int, top: CGFloat, below: CGFloat, routes: Int, running: Bool) {
        guard barTabs.indices.contains(tab) else { return }
        barTabs[tab].setMotion(top: top, below: below, routes: routes, running: running)
    }

    // How far Qt's content reaches under the top bars and under the bottom bars of tab
    // `tab` (see NavigationBarController.setScrollEdges)
    @objc(setScrollEdgesInTab:top:bottom:)
    public func setScrollEdges(inTab tab: Int, top: CGFloat, bottom: CGFloat) {
        guard barTabs.indices.contains(tab) else { return }
        barTabs[tab].setScrollEdges(top: top, bottom: bottom)
    }

    // MARK: Accessory

    @objc public func setAccessory(title: String, subtitle: String, actions: [ShellBarAction]) {
        accessory.update(title: title, subtitle: subtitle, actions: actions)
        if !accessoryShown {
            accessoryShown = true
            tabController.setBottomAccessory(UITabAccessory(contentView: accessory), animated: host.window != nil)
            accessoryChanged()
        }
    }

    @objc public func setAccessoryImage(_ image: UIImage?) {
        accessory.setImage(image)
    }

    @objc public func removeAccessory() {
        guard accessoryShown else { return }
        accessoryShown = false
        tabController.setBottomAccessory(nil, animated: host.window != nil)
        accessoryChanged()
    }

    private func accessoryChanged() {
        updateAccessibilityOrder()
        // now, and again after UIKit has laid the bars out (and its animation has ended)
        reportInsets()
        DispatchQueue.main.async { [weak self] in self?.reportInsets() }
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.5) { [weak self] in self?.reportInsets() }
    }

    // MARK: Search

    public func updateSearchResults(for searchController: UISearchController) {
        let text = searchController.searchBar.text ?? ""
        guard text != lastSearchText, let index = searchIndex else { return }
        lastSearchText = text
        onSearchText?(index, text)
    }

    public func didPresentSearchController(_ searchController: UISearchController) {
        DispatchQueue.main.async { [weak self] in self?.reportInsets() }
    }

    public func didDismissSearchController(_ searchController: UISearchController) {
        if lastSearchText != "", let index = searchIndex {
            lastSearchText = ""
            onSearchText?(index, "")
        }
        // automaticallyActivatesSearch: a cancel goes back to the tab selected before
        DispatchQueue.main.async { [weak self] in
            guard let self else { return }
            self.onTabSelected?(self.currentIndex)
            self.reportInsets()
        }
    }

    private func endSearchEditing() {
        search.searchBar.searchTextField.resignFirstResponder()
    }

    @objc private func keyboardChanged(_ note: Notification) {
        let end = (note.userInfo?[UIResponder.keyboardFrameEndUserInfoKey] as? NSValue)?.cgRectValue ?? .null
        let frame = host.window == nil || end.isNull ? CGRect.null : host.convert(end, from: nil)
        let hidden = note.name == UIResponder.keyboardWillHideNotification || frame.isNull
            || frame.minY >= host.bounds.maxY
        keyboardTop = hidden ? .infinity : frame.minY
        // after UIKit has moved the search field along
        DispatchQueue.main.async { [weak self] in self?.reportInsets() }
    }

    // MARK: VoiceOver

    // VoiceOver reads the window in this order: the current tab's navigation bar (back
    // button and actions, then the title labels over it), the Qt content, the accessory
    // bar, the tab bar. Without it the Qt view and the bars' host are two full-screen
    // siblings, and VoiceOver reads one of them completely before the other (Qt's content
    // before the navigation bar or after the tab bar). Set on Qt's root view, the parent of
    // both; views not listed are not read.
    private func updateAccessibilityOrder() {
        guard let rootView, host.superview === rootView else { return }
        var order: [UIView] = []
        if barTabs.indices.contains(currentIndex) {
            order += [barTabs[currentIndex].bar, barTabs[currentIndex].titlesView]
        }
        if let qtView { order.append(qtView) }
        if accessoryShown { order.append(accessory) }
        order.append(tabController.tabBar)
        rootView.accessibilityElements = order
    }

    // VoiceOver's escape (two-finger Z): goes back like the back button. False on a tab's
    // first page (VoiceOver then plays its "nothing to do" sound).
    @objc public func performEscape() -> Bool {
        guard host.window != nil, barTabs.indices.contains(currentIndex), barTabs[currentIndex].depth > 0 else {
            return false
        }
        barTabs[currentIndex].backTap()
        return true
    }

    private static weak var escapeTarget: ShellController?
    private static var escapeHooked = Set<ObjectIdentifier>()

    // VoiceOver sends the escape to the focused element, then up its containers and the
    // responder chain. From Qt's elements that chain is the Qt view, Qt's root view and its
    // view controller, none of which handle it; the bars' chain ends there too. So the root
    // view controller's class gets the method.
    private func hookEscape(_ root: UIViewController) {
        Self.escapeTarget = self
        let cls: AnyClass = type(of: root)
        guard Self.escapeHooked.insert(ObjectIdentifier(cls)).inserted else { return }
        let block: @convention(block) (AnyObject) -> Bool = { _ in
            ShellController.escapeTarget?.performEscape() ?? false
        }
        let selector = #selector(NSObject.accessibilityPerformEscape)
        let imp = imp_implementationWithBlock(block)
        if !class_addMethod(cls, selector, imp, "B@:"), let method = class_getInstanceMethod(cls, selector) {
            method_setImplementation(method, imp)
        }
    }

    // MARK: Delegates

    public func tabBarController(_ tabBarController: UITabBarController, didSelectTab selectedTab: UITab,
                                 previousTab: UITab?) {
        guard let index = tabs.firstIndex(of: selectedTab) else { return }
        if index != searchIndex { endSearchEditing() }
        updateAccessibilityOrder()
        onTabSelected?(index)
        reportInsets()
    }

    // MARK: Helpers

    private var currentIndex: Int {
        tabController.selectedTab.flatMap { tabs.firstIndex(of: $0) } ?? 0
    }

    // Top: status bar plus navigation bar. Bottom: tab bar plus accessory bar plus home
    // indicator, measured from the accessory bar if the safe area does not include it.
    private func reportInsets() {
        let index = currentIndex
        guard host.window != nil, barTabs.indices.contains(index) else { return }
        let safe = barTabs[index].view.safeAreaInsets
        var bottom = safe.bottom
        if accessoryShown, accessory.window != nil {
            let frame = accessory.convert(accessory.bounds, to: host)
            bottom = max(bottom, host.bounds.maxY - frame.minY)
        }
        var top = safe.top
        // the search tab: its field (at the bottom above the tab bar or the keyboard, or in
        // the navigation bar) and the keyboard cover the content too
        let field = search.searchBar
        if index == searchIndex, field.window != nil, !field.isHidden {
            let frame = field.convert(field.bounds, to: host)
            if frame.midY > host.bounds.midY { bottom = max(bottom, host.bounds.maxY - frame.minY) }
            else { top = max(top, frame.maxY) }
        }
        if keyboardTop < host.bounds.maxY { bottom = max(bottom, host.bounds.maxY - keyboardTop) }
        guard index != lastInsets.tab || top != lastInsets.top || bottom != lastInsets.bottom else { return }
        lastInsets = (index, top, bottom)
        onInsetsChanged?(index, top, bottom)
    }
}
