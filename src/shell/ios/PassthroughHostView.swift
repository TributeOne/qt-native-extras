// SPDX-License-Identifier: BSD-3-Clause
import UIKit

// Holds the tab bar controller's view over the Qt view. The controller covers the whole
// screen, but a touch stays with UIKit only if it lands in one of the bars (or a control);
// everything else returns nil from hitTest, so UIKit hands the touch to the Qt view below.
final class PassthroughHostView: UIView {
    var touchViews: () -> [UIView] = { [] }
    var onLayout: (() -> Void)?

    override func hitTest(_ point: CGPoint, with event: UIEvent?) -> UIView? {
        guard let hit = super.hitTest(point, with: event) else { return nil }
        let bars = touchViews()
        var view: UIView? = hit
        while let v = view, v !== self {
            if v is UIControl || bars.contains(where: { $0 === v }) { return hit }
            view = v.superview
        }
        return nil
    }

    override func layoutSubviews() {
        super.layoutSubviews()
        onLayout?()
    }
}
