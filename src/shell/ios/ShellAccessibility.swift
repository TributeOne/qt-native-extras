// SPDX-License-Identifier: BSD-3-Clause
import UIKit

// VoiceOver notifications of the shell, in one place so that the Objective-C++ side
// (shellaccessibility_ios.mm) posts them the same way.
//
// What the shell does for VoiceOver (see docs/shell.md): Qt's view and the bars' host are
// two full-screen siblings, which VoiceOver would read one after the other, so
// ShellController sets an explicit order on their parent (navigation bar, Qt content,
// accessory bar, tab bar); the driven title labels are headers; a finished page change
// moves the cursor to the new title; VoiceOver's escape goes back.
@objc(NEShellAccessibility)
public final class ShellAccessibility: NSObject {
    // kind: "screenChanged", "layoutChanged", "pageScrolled" or "announcement"
    @objc public static func post(_ kind: String, argument: Any?) {
        let notification: UIAccessibility.Notification
        switch kind {
        case "screenChanged": notification = .screenChanged
        case "layoutChanged": notification = .layoutChanged
        case "pageScrolled": notification = .pageScrolled
        case "announcement": notification = .announcement
        default: return
        }
        UIAccessibility.post(notification: notification, argument: argument)
    }
}
