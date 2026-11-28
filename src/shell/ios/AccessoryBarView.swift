// SPDX-License-Identifier: BSD-3-Clause
import UIKit

// A button of a bar as the Qt side describes it (ShellAction): its symbol or image if it
// has one, else its title; the title is also the VoiceOver label.
@objc(NEShellBarAction)
public final class ShellBarAction: NSObject {
    @objc public var title = ""
    @objc public var symbolName = ""
    @objc public var image: UIImage?
    @objc public var isEnabled = true
    @objc public var handler: (() -> Void)?

    var icon: UIImage? {
        (symbolName.isEmpty ? nil : UIImage(systemName: symbolName)) ?? image
    }
}

// Content of the accessory bar above the tab bar: image, title and subtitle, then the
// action buttons. No background of its own; the accessory container draws the system glass
// behind it. Inline (next to a collapsed tab bar) it drops the subtitle and all buttons but
// the first.
@available(iOS 26.0, *)
final class AccessoryBarView: UIView, UIGestureRecognizerDelegate {
    var onTap: (() -> Void)?
    var onLayout: (() -> Void)?

    private let imageView = UIImageView()
    private let titleLabel = UILabel()
    private let subtitleLabel = UILabel()
    private let textStack = UIStackView()
    private let row = UIStackView()
    private var buttons: [UIButton] = []
    private var actions: [ShellBarAction] = []
    // VoiceOver: image and texts as one button that does what a tap on the bar does, then
    // the action buttons (a symbol alone gives no fitting label)
    private lazy var contentElement: ActivatingElement = {
        let element = ActivatingElement(accessibilityContainer: self)
        element.accessibilityTraits = .button
        element.onActivate = { [weak self] in self?.onTap?() }
        return element
    }()

    override init(frame: CGRect) {
        super.init(frame: frame)
        imageView.contentMode = .scaleAspectFill
        imageView.layer.cornerRadius = 8
        imageView.layer.cornerCurve = .continuous
        imageView.clipsToBounds = true
        imageView.isHidden = true
        titleLabel.font = .systemFont(ofSize: 15, weight: .semibold)
        titleLabel.textColor = .label
        subtitleLabel.font = .systemFont(ofSize: 14)
        subtitleLabel.textColor = .secondaryLabel

        textStack.addArrangedSubview(titleLabel)
        textStack.addArrangedSubview(subtitleLabel)
        textStack.axis = .vertical
        textStack.spacing = 0
        row.addArrangedSubview(imageView)
        row.addArrangedSubview(textStack)
        row.alignment = .center
        row.spacing = 12
        row.translatesAutoresizingMaskIntoConstraints = false
        addSubview(row)
        NSLayoutConstraint.activate([
            row.leadingAnchor.constraint(equalTo: leadingAnchor, constant: 12),
            row.trailingAnchor.constraint(equalTo: trailingAnchor, constant: -12),
            row.centerYAnchor.constraint(equalTo: centerYAnchor),
            imageView.widthAnchor.constraint(equalToConstant: 34),
            imageView.heightAnchor.constraint(equalToConstant: 34),
        ])
        let tap = UITapGestureRecognizer(target: self, action: #selector(tapped))
        tap.delegate = self
        addGestureRecognizer(tap)
        registerForTraitChanges([UITraitTabAccessoryEnvironment.self]) { (self: Self, _) in
            self.applyEnvironment()
        }
        applyEnvironment()
    }

    required init?(coder: NSCoder) { fatalError("not used") }

    func update(title: String, subtitle: String, actions: [ShellBarAction]) {
        titleLabel.text = title
        subtitleLabel.text = subtitle
        contentElement.accessibilityLabel = subtitle.isEmpty ? title : "\(title), \(subtitle)"
        self.actions = actions
        while buttons.count > actions.count {
            let button = buttons.removeLast()
            row.removeArrangedSubview(button)
            button.removeFromSuperview()
        }
        while buttons.count < actions.count {
            let index = buttons.count
            let button = UIButton(type: .system)
            button.tintColor = .label
            button.setPreferredSymbolConfiguration(UIImage.SymbolConfiguration(pointSize: 20, weight: .bold),
                                                   forImageIn: .normal)
            button.addAction(UIAction { [weak self] _ in
                guard let self, self.actions.indices.contains(index) else { return }
                self.actions[index].handler?()
            }, for: .primaryActionTriggered)
            button.widthAnchor.constraint(greaterThanOrEqualToConstant: 40).isActive = true
            // explicit: UIKit's defaults for a button exist only while an assistive
            // technology runs
            button.isAccessibilityElement = true
            button.accessibilityTraits = .button
            row.addArrangedSubview(button)
            buttons.append(button)
        }
        for (button, action) in zip(buttons, actions) {
            let icon = action.icon
            button.setImage(icon, for: .normal)
            button.setTitle(icon == nil ? action.title : nil, for: .normal)
            button.isEnabled = action.isEnabled
            button.accessibilityLabel = action.title
        }
        applyEnvironment()
    }

    // nil hides the image view, so the texts start at the bar's edge
    func setImage(_ image: UIImage?) {
        imageView.image = image
        imageView.isHidden = image == nil
    }

    override var accessibilityElements: [Any]? {
        get {
            let content = imageView.isHidden ? convert(textStack.bounds, from: textStack)
                : convert(imageView.bounds, from: imageView).union(convert(textStack.bounds, from: textStack))
            contentElement.accessibilityFrameInContainerSpace = content
            return [contentElement] + buttons.filter { !$0.isHidden }
        }
        set {}
    }

    override func layoutSubviews() {
        super.layoutSubviews()
        onLayout?()
    }

    // a tap on a button is the button's, not a tap on the whole bar
    func gestureRecognizer(_ gestureRecognizer: UIGestureRecognizer, shouldReceive touch: UITouch) -> Bool {
        var view = touch.view
        while let v = view, v !== self {
            if v is UIControl { return false }
            view = v.superview
        }
        return true
    }

    private func applyEnvironment() {
        let inline = traitCollection.tabAccessoryEnvironment == .inline
        subtitleLabel.isHidden = inline || (subtitleLabel.text ?? "").isEmpty
        for (index, button) in buttons.enumerated() { button.isHidden = inline && index > 0 }
    }

    @objc private func tapped() { onTap?() }
}

// An accessibility element whose activation (VoiceOver's double tap) runs a closure
final class ActivatingElement: UIAccessibilityElement {
    var onActivate: (() -> Void)?

    override func accessibilityActivate() -> Bool {
        onActivate?()
        return onActivate != nil
    }
}
