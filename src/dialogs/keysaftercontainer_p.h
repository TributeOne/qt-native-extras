// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <string_view>

// Private: the system's first responder after a container (GlassBox, Sheet) or an Alert has
// left the screen.
//
// UIKit remembers who had the keyboard when a view controller is presented and puts that
// responder back when the controller is dismissed. Where a field of the app below had the
// keyboard, that responder is a text responder of Qt's iOS plugin, and Qt has replaced it
// meanwhile, or does not use it any more: the plugin makes a new one whenever the focus
// object asks for another keyboard (QIOSInputContext::update(), Qt 6.11
// qiosinputcontext.mm), as it does when the keys go to a field in the container and again
// when they come back, and under an Alert the field loses the focus altogether. The one
// UIKit puts back is none Qt still knows. Qt only ever resigns the responder it uses now,
// so the keyboard of the old one stays up for good once nothing has the focus that takes
// text: QInputMethod::hide() and a focus object that takes no text both find "not the
// first responder" and do nothing.
//
// So, once such a controller has gone: a text responder of Qt that is the first responder
// is handed back to Qt where Qt's focus object takes text (Qt is asked to look at its
// state again, which makes the responder it uses now the first one), and resigned where
// nothing takes text. Any other first responder is left alone. Only the first responder of
// the key window is asked (UIKit's nil-targeted action): with two scenes on an iPad the
// other scene's is not looked at, and nothing is done there.

namespace NativeExtras {

enum class KeysAfterContainer {
    Leave, // not a text responder of Qt, or too early to tell: nothing is done
    AskQt, // Qt's focus object takes text: Qt makes its own responder the first one
    Resign // nothing in Qt takes text: the responder serves nobody
};

// The rule. qtTextResponderIsFirst: the system's first responder is a text responder of
// Qt's plugin. focusTakesText: Qt's focus object takes text. focusIsSettled: Qt's focus
// has arrived where it goes after the container. It comes back to the window below a
// moment after the container went, and until then Qt has no focus object: resigning in
// that gap would take the keyboard down only for the field below to bring it up again.
constexpr KeysAfterContainer keysAfterContainer(bool qtTextResponderIsFirst, bool focusTakesText,
                                                bool focusIsSettled)
{
    if (!qtTextResponderIsFirst)
        return KeysAfterContainer::Leave;
    if (focusTakesText)
        return KeysAfterContainer::AskQt;
    return focusIsSettled ? KeysAfterContainer::Resign : KeysAfterContainer::Leave;
}

// QIOSTextResponder and QIOSTextInputResponder (Qt 6.11 qiostextresponder.mm), told by the
// name of their class: they are part of Qt's plugin and of no header. Where a later Qt
// names them otherwise, none is found and nothing is done.
constexpr bool isQtTextResponderName(std::string_view className)
{
    constexpr std::string_view prefix = "QIOSText";
    return className.substr(0, prefix.size()) == prefix;
}

// As QIOSInputContext::update() decides whether it keeps a responder: for text to edit, or
// only to select and copy.
constexpr bool takesText(bool imEnabled, bool imReadOnly)
{
    return imEnabled || imReadOnly;
}

#if defined(__OBJC__)
// iOS (keysaftercontainer_ios.mm): looks and acts a few times after the call, see there.
// To be called when a controller the module presented leaves the screen, from the main
// thread; calling it more than once for one controller does no harm.
void settleKeysAfterContainer();
#endif

} // namespace NativeExtras
