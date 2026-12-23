// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Private, iOS: the accessibility elements of a window that lies in a native container.
//
// Qt's iOS plugin builds a view's accessibility elements once and forgets them when
// something in the app's accessible tree comes, goes, shows or hides, but only for the
// top-level windows (Qt 6.11 qiosplatformaccessibility.mm, invalidateCache()). The window of
// a container is a child window: assistive technology keeps getting the elements of its
// first look, whatever the item shows by then. Qt has no public way to make the view forget
// them. The view has a method for it, clearAccessibleCache (quiview_accessibility.mm), which
// is part of Qt's plugin and not of Qt's API. It is called only if the view has a method of
// that name and of that shape (no argument, no result); where a later Qt has none, or
// another one under the name, nothing is called, and the elements are as stale as without
// this file.

namespace NativeExtras {

// Asks `view` (an Objective-C object, a UIView of Qt's) to forget the accessibility elements
// it has built; false, and nothing is done, where it has no such method
bool clearAccessibleCache(void *view);

} // namespace NativeExtras
