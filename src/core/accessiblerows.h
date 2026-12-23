// SPDX-License-Identifier: BSD-3-Clause
#pragma once

namespace NativeExtras {

// The rows of a ListView or a GridView for assistive technology (VoiceOver, TalkBack, a
// screen reader, a UI test that reads the accessible tree) after the view has moved. Off by
// default: an app asks for it, linking a module changes nothing.
//
//   QGuiApplication app(argc, argv);
//   NativeExtras::setAccessibleRowsEnabled(true);
//
// An item view of Qt Quick decides in its layout pass which of its delegates are told to
// assistive technology, the ones in its viewport, and does not decide again when it is
// scrolled (Qt 6.11, QQuickItemViewFxItem::setVisible() against QQuickListView::
// viewportMoved()): a row that was outside the viewport at the last layout pass stays
// untold when it comes into view, a row that leaves stays told, and a view that reuses its
// delegates loses row after row. A layout pass runs when the model or the view's size
// changes, so a list that is only scrolled never gets its rows back.
//
// While enabled and while assistive technology is in use, every ListView and GridView shown
// in a window of the application has its rows put right after it has drawn: a row in the
// viewport is told, one outside is not, which is the rule of Qt's layout pass. The flag is
// the one `Accessible.ignored` writes, on the delegate's root item, and only a root that
// has Accessible properties (written in QML, or a control of Qt Quick Controls) is
// touched. What follows from Qt's rule and is not changed by this: `Accessible.ignored` on
// a delegate's root does not hold, the view writes over it; an element one level below the
// root keeps what the app gave it (decision 0050).
//
// Nothing runs while no assistive technology is in use. Call it from the main thread, after
// the application object exists. All platforms: the fault is Qt Quick's.
void setAccessibleRowsEnabled(bool enabled);
bool isAccessibleRowsEnabled();

} // namespace NativeExtras
