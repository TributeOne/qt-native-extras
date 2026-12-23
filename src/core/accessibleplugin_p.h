// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Private, iOS: what this project leans on in the accessibility code of Qt's iOS plugin,
// which is part of Qt's plugin and not of Qt's API. Each thing is looked at before it is
// used: by its name and by its shape. Where a later Qt has none of that name, or another
// one under the name, nothing is called or replaced, and assistive technology works as Qt
// alone provides. Only Foundation and the Objective-C runtime: tests/auto compiles the file
// into a test that runs on a Mac.

namespace NativeExtras {

// The accessibility elements of a window that lies in a native container, or whose items
// changed in a way Qt tells nobody.
//
// Qt's iOS plugin builds a view's accessibility elements once and forgets them when
// something in the app's accessible tree comes, goes, shows or hides, but only for the
// top-level windows (Qt 6.11 qiosplatformaccessibility.mm, invalidateCache()). The window of
// a container is a child window: assistive technology keeps getting the elements of its
// first look, whatever the item shows by then. Qt has no public way to make the view forget
// them. The view has a method for it, clearAccessibleCache (quiview_accessibility.mm).
//
// Asks `view` (an Objective-C object, a UIView of Qt's) to forget the accessibility elements
// it has built; false, and nothing is done, where it has no method of that name and that
// shape (no argument, no result)
bool clearAccessibleCache(void *view);

// The class of Qt's accessibility elements (QMacAccessibilityElement,
// quiaccessibilityelement.mm) as VoiceOver's scroll gesture needs it (accessiblescroll.h).
//
// The method of `elementClass` (an Objective-C class) that answers VoiceOver's scroll
// gesture, accessibilityScroll:, for its implementation to be replaced: an Objective-C
// Method, or null. Null unless the class implements the method itself, in UIKit's shape (a
// direction, a BOOL), and has itself a getter `axid` that gives an unsigned id: a method
// inherited from a class above would be replaced for every object of that class.
void *scrollMethodToReplace(void *elementClass);

// whether `element` (an Objective-C object) can be asked for its `axid`
bool hasAccessibleId(void *element);

} // namespace NativeExtras
