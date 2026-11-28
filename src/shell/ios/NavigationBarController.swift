// SPDX-License-Identifier: BSD-3-Clause
import UIKit

// One page of a tab's navigation bar as the Qt side describes it: an identifier that stays
// the same while the page is in its stack, the title and the buttons at the trailing edge.
@objc(NEShellBarPage)
public final class ShellBarPage: NSObject {
    @objc public var identifier = 0
    @objc public var title = ""
    @objc public var trailingActions: [ShellBarAction] = []
}

// One tab's view controller: transparent, with a standalone navigation bar under the status
// bar whose items mirror the tab's page stack in Qt. `model` is the stack as Qt knows it;
// the bar's items follow it. additionalSafeAreaInsets.top holds the bar's height, so the
// safe area (and the insets reported to Qt) include the bar as with a
// UINavigationController.
//
// Why a standalone bar and not a UINavigationController: its container transition (moving
// views, dimming, shadow) runs over Qt's Metal layer and is not in step with Qt's page, and
// its own bar refuses pushItem ("cannot call ... directly on a UINavigationBar managed by a
// controller"). A standalone bar in turn does not animate pushItem/popItem at all (measured
// on iOS 27: the navigation bar animates item changes only as part of a navigation
// controller's transition), so the transition is driven from Qt: Qt reports every frame
// where its top page and the page below it are (setMotion) and this class moves the titles
// and fades the bar's buttons to match, as UIKit's own container transition does: the top
// page's title rides on that page, the title below on the page below (the parallax), the
// buttons fade with a 4.4 pt slide when the back button belongs to the top page only. That
// is also the only way to follow the finger of a back swipe.
//
// The titles are labels of this class over the bar (the items get an empty titleView and
// keep their titles for VoiceOver's back button); the back button and the actions are the
// bar's own, faded through the bar's content views. A push changes the bar's items at once
// (the new buttons start invisible); a pop only lowers the model, and the bar keeps the
// popped item while Qt still shows its page, so it can follow it out, also during a back
// swipe that is given up. When Qt's transition ends (not running), the bar takes the model
// (settle). A tap on the back button is vetoed in shouldPop and reported as onBack; Qt then
// pops its page, which comes back here as a new model.
@available(iOS 26.0, *)
final class NavigationBarController: UIViewController, UINavigationBarDelegate {
    let bar = UINavigationBar()
    var onLayout: (() -> Void)?
    var onBack: (() -> Void)?

    private var model: [UINavigationItem] = []
    private var identifiers: [Int] = []
    private var ownCalls = 0 // > 0 while this class calls the bar itself
    // the titles over the bar (one label per item of the bar) and Qt's last report: x of
    // its top page (incl. a popping one) and of the page below it as fractions of the
    // width, its number of routes (incl. popping ones), whether a transition or swipe runs
    private let titles = UIView()
    private var labels: [ObjectIdentifier: UILabel] = [:]
    // VoiceOver: the item whose page it was last told about (screenChanged at the end of a
    // transition)
    private weak var announced: UINavigationItem?
    private var motion = (top: CGFloat(0), below: CGFloat(0), routes: 1, running: false)
    // A pop lowered the model and Qt's report of the transition it starts has not come yet
    // (Qt changes its stack first and reports the motion right after, in the same turn):
    // the bar must not settle on the old report, or it drops the page before it moved.
    private var awaitingMotion = false

    var depth: Int { max(0, model.count - 1) }
    // the title labels, for VoiceOver's reading order
    var titlesView: UIView { titles }

    init() {
        super.init(nibName: nil, bundle: nil)
        bar.prefersLargeTitles = false
        bar.delegate = self
        titles.isUserInteractionEnabled = false
    }

    required init?(coder: NSCoder) { fatalError("not used") }

    override func loadView() {
        view = UIView()
        view.backgroundColor = .clear
        view.addSubview(bar)
        view.addSubview(titles)
    }

    // MARK: Called from Qt

    // The tab's page stack, first page first. One page more than before with the others
    // unchanged is a push, one less a pop; anything else replaces the items when Qt's
    // transition has ended.
    func setPages(_ pages: [ShellBarPage]) {
        let new = pages.map(\.identifier)
        let old = identifiers
        if new.count == old.count + 1, Array(new.dropLast()) == old, !old.isEmpty {
            let item = makeItem()
            model.append(item)
            apply(pages)
            // at once: the new back button and actions start invisible (render)
            ownCall { bar.pushItem(item, animated: false) }
        } else if new != old {
            // a pop (the bar keeps the page until Qt's transition ends) or another stack
            var items: [UINavigationItem] = []
            for identifier in new {
                if let index = old.firstIndex(of: identifier) { items.append(model[index]) }
                else { items.append(makeItem()) }
            }
            model = items
            apply(pages)
            if !old.isEmpty {
                awaitingMotion = true
                // no report in this turn: nothing moves, the bar takes the model
                DispatchQueue.main.async { [weak self] in
                    guard let self, self.awaitingMotion else { return }
                    self.awaitingMotion = false
                    self.render()
                }
            }
        } else {
            apply(pages)
        }
        identifiers = new
        if announced == nil { announced = model.first }
        render()
    }

    // Qt's top page and the page below moved (see the class comment)
    func setMotion(top: CGFloat, below: CGFloat, routes: Int, running: Bool) {
        motion = (top, below, routes, running)
        awaitingMotion = false
        render()
    }

    // as a tap on the back button: VoiceOver's escape
    func backTap() {
        if model.count > 1 { onBack?() }
    }

    // MARK: Items

    private func makeItem() -> UINavigationItem {
        let item = UINavigationItem()
        item.largeTitleDisplayMode = .never
        item.titleView = UIView() // the title is drawn by `titles`
        return item
    }

    // titles and buttons of the model's items
    private func apply(_ pages: [ShellBarPage]) {
        for (item, page) in zip(model, pages) {
            if item.title != page.title {
                item.title = page.title
                if let label = labels[ObjectIdentifier(item)] {
                    label.text = page.title
                    label.accessibilityLabel = page.title
                }
            }
            item.rightBarButtonItems = page.trailingActions.map { action in
                let handler = action.handler
                let run = UIAction { _ in handler?() }
                let button: UIBarButtonItem
                if let icon = action.icon {
                    button = UIBarButtonItem(image: icon, primaryAction: run)
                } else {
                    button = UIBarButtonItem(title: action.title, primaryAction: run)
                }
                button.isEnabled = action.isEnabled
                button.accessibilityLabel = action.title
                return button
            }
        }
    }

    private func ownCall(_ body: () -> Void) {
        ownCalls += 1
        body()
        ownCalls -= 1
    }

    // MARK: Driven transition

    // Places the titles and fades the buttons for Qt's last report. The bar's items stand
    // for Qt's routes while they have the same count: the top item for the top page, the one
    // below for the page below. Otherwise the top title is shown at rest. Runs after every
    // report and every change of the items; only the last state of a main thread turn
    // reaches the screen.
    private func render() {
        if !motion.running && !awaitingMotion {
            let items = bar.items ?? []
            if items.count != model.count || zip(items, model).contains(where: { $0 !== $1 }) {
                ownCall { bar.setItems(model, animated: false) } // settle
            }
        }
        let items = bar.items ?? []
        let moving = motion.running && items.count == motion.routes && items.count > 1
        let width = bar.bounds.width
        var shown = Set<ObjectIdentifier>()
        if let top = items.last {
            place(top, offset: moving ? motion.top * width : 0, alpha: 1)
            shown.insert(ObjectIdentifier(top))
        }
        if moving {
            // the title below fades as the top page covers its page (in UIKit the page
            // itself hides it)
            let below = items[items.count - 2]
            place(below, offset: motion.below * width, alpha: min(1, max(0, motion.top)))
            shown.insert(ObjectIdentifier(below))
        }
        let present = Set(items.map(ObjectIdentifier.init))
        for (id, label) in labels where !shown.contains(id) {
            if present.contains(id) { label.isHidden = true } else { label.removeFromSuperview(); labels[id] = nil }
        }
        // the back button belongs to the top page only if the page below is the first: the
        // bar's buttons fade in with the top page's progress p (smoothstep, between UIKit's
        // push, about p squared, and its pop, earlier) and slide 4.4 pt as in UIKit
        var button: CGFloat = 1
        if moving && items.count == 2 {
            let p = min(1, max(0, 1 - motion.top))
            button = p * p * (3 - 2 * p)
        }
        for v in bar.subviews where !NSStringFromClass(type(of: v)).contains("Background") {
            v.alpha = button
            v.transform = button < 1 ? CGAffineTransform(translationX: -4.4 * (1 - button), y: 0) : .identity
        }
        // VoiceOver: a new page at rest (push, pop, swipe), as UINavigationController does
        // after its transition: the cursor goes to the title (only the shown tab)
        if !motion.running, !awaitingMotion, let top = items.last, top !== announced, view.window != nil {
            announced = top
            ShellAccessibility.post("screenChanged", argument: labels[ObjectIdentifier(top)])
        }
    }

    // one title: centered in the bar's top 44 pt like UIKit's, moved by `offset`. A long
    // title is cut 72 pt from each edge, not laid out around the buttons as UIKit would.
    private func place(_ item: UINavigationItem, offset: CGFloat, alpha: CGFloat) {
        let id = ObjectIdentifier(item)
        let label = labels[id] ?? {
            let label = UILabel()
            label.font = .systemFont(ofSize: 17, weight: .semibold)
            label.textColor = .label
            label.textAlignment = .center
            label.lineBreakMode = .byTruncatingTail
            // VoiceOver: a header as UIKit's own title; set explicitly, UIKit's defaults for
            // a label exist only while an assistive technology runs
            label.isAccessibilityElement = true
            label.accessibilityTraits = .header
            label.accessibilityLabel = item.title
            label.text = item.title
            titles.addSubview(label)
            labels[id] = label
            return label
        }()
        let width = titles.bounds.width
        let fit = label.sizeThatFits(CGSize(width: CGFloat.greatestFiniteMagnitude, height: 44))
        let w = min(fit.width, max(0, width - 2 * 72))
        label.bounds = CGRect(x: 0, y: 0, width: w, height: fit.height)
        label.center = CGPoint(x: width / 2, y: min(44, titles.bounds.height) / 2)
        label.transform = CGAffineTransform(translationX: offset, y: 0)
        label.alpha = alpha
        label.isHidden = false
    }

    // MARK: UINavigationBarDelegate

    func navigationBar(_ navigationBar: UINavigationBar, shouldPop item: UINavigationItem) -> Bool {
        guard ownCalls == 0 else { return true }
        // the back button: report it, unless Qt has popped that page already (the bar still
        // shows it while Qt's pop transition runs). The item stays until that transition
        // has ended (render, settle).
        if model.count > 1, model.last === item { onBack?() }
        return false
    }

    func position(for bar: UIBarPositioning) -> UIBarPosition { .topAttached }

    // MARK: Layout

    override func viewDidLayoutSubviews() {
        super.viewDidLayoutSubviews()
        let width = view.bounds.width
        let systemTop = view.safeAreaInsets.top - additionalSafeAreaInsets.top
        let height = bar.sizeThatFits(CGSize(width: width, height: .greatestFiniteMagnitude)).height
        bar.frame = CGRect(x: 0, y: systemTop, width: width, height: height)
        if titles.frame != bar.frame {
            titles.frame = bar.frame
            render()
        }
        if additionalSafeAreaInsets.top != height {
            additionalSafeAreaInsets.top = height
        }
        onLayout?()
    }

    override func viewSafeAreaInsetsDidChange() {
        super.viewSafeAreaInsetsDidChange()
        onLayout?()
    }
}
