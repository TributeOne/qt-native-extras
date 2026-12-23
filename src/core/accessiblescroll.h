// SPDX-License-Identifier: BSD-3-Clause
#pragma once

namespace NativeExtras {

// VoiceOver's scroll gesture, a swipe with three fingers, for what scrolls in a Qt Quick
// app on iOS. Off by default: an app asks for it, linking a module changes nothing.
//
//   QGuiApplication app(argc, argv);
//   NativeExtras::setAccessibleScrollEnabled(true);
//
// Qt's iOS plugin hands the gesture to the scroll action of the element under VoiceOver's
// cursor alone and answers that it scrolled whenever that element has actions, which every
// item of Qt Quick has (Qt 6.11, quiaccessibilityelement.mm): a row, a label or a button in
// a list takes the gesture, nothing moves, and VoiceOver neither speaks nor makes its sound
// for an end. While enabled, the gesture goes to the nearest Flickable around the element
// (a ListView, a GridView, a plain Flickable; the element's own item counts) that can still
// move that way: it moves by a page, VoiceOver is told the new place ("Rows 9 to 16 of
// 400", "Page 2 of 5" or "40 percent": whichever differs from what it was told last, since
// it takes the same words twice for an end) and its cursor goes to the topmost element
// shown whole on the new page. Where nothing can move that way the answer is no, and
// VoiceOver makes its sound for an end.
//
// Nothing is asked of a list: no accessible action, no handler, no scroller of this
// project. A Flickable that is not interactive is scrolled too, a disabled one is not; no
// other Flickable can be left out. Where the app wrote a handler of its own for the
// direction (Accessible.onScrollDownAction and the like) on the element or on an item
// around it, nearer than a Flickable that can move, that handler runs instead and the
// answer is yes. Sideways only such a handler answers.
//
// The rows of the list that was moved are put right for assistive technology on the way,
// as setAccessibleRowsEnabled() does for every list (accessiblerows.h): an app with lists
// wants both. The texts are translated in the context NativeExtras::AccessibleScroll.
//
// This replaces one method of a class of Qt's iOS plugin, found by its name, which is no
// public API of Qt (decision 0049). Where a Qt names the class otherwise or it lacks what
// is needed, a warning says so once and VoiceOver works as Qt alone provides. Disabling
// hands the gesture back to Qt's own method. An AppShell with native bars turns the same
// on for as long as its bars are shown, whatever is set here.
//
// Call it from the main thread, after the application object exists. Other platforms: the
// call does nothing and isAccessibleScrollEnabled() stays false.
void setAccessibleScrollEnabled(bool enabled);
bool isAccessibleScrollEnabled();

} // namespace NativeExtras
