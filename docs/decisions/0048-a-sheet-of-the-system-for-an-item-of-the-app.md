# 0048. An item of the app stands in the system's sheet

Status: accepted (2026-12-23)

## Context

[0047](0047-hosted-content-in-a-glass-box.md) gave a form of the app a native container, the
glass box, and built the hosting of an item so that "a sheet can be another container on the
same core". The first app has sheets from the lower edge with lists that scroll; where a
person chose the system's look they were the app's own panels. The system has a sheet with
its own material, grabber, dim and gestures (`UISheetPresentationController`). 0047 reads
[0002](0002-native-components-over-qt-content.md) for a native container under Qt's
content, and that reading holds here: the system's component, no imitation of it.
[0037](0037-alerts-of-our-own.md) stays as it is: a sheet is no alert.

Two things were open: whether Qt can tell assistive technology the true rectangles in a
container that moves and that the system resizes, and whether the sheet's own drag gets
along with Qt content that scrolls. Measured on an iPhone 15 Pro Max with iOS 27.2, Qt 6.11:

1. Below its largest height a sheet floats: 8 from both sides and from the bottom, on the
   system's glass. UIKit does that with a scale: the sheet's own view stays as wide as the
   window (430) and is shown at 414/430, with everything in it. Only at the largest detent
   value it has its full size, from the upper safe area down, opaque.
2. With Qt's view placed by the sheet's own coordinates, the rectangles told for a floating
   sheet were off by up to 33.
3. UIKit tells a view when its own size changes and nothing when a view it lies in moves it:
   a sheet that is dragged and let go, or one held open that springs back, moves without a
   call. The detent delegate fires when the finger lifts, while the sheet is still out of
   place.
4. A view's `keyboardLayoutGuide` in a sheet leaves the scale out and gave heights no
   keyboard had in the middle of the sheet's layout passes. The system makes a sheet higher
   by the keyboard's height, and takes the keyboard of a field below away as a sheet comes
   up.
5. The sheet's drag is a pan recognizer on a view the sheet lies in. Without more it takes
   every vertical drag, also over a list of Qt's, and UIKit cancels the touch in Qt's view.
   A recognizer of ours that only fails when the finger lifts lets that pan recognize for
   the moment: the touch in Qt's view is then cancelled instead of ended, and a list can be
   dragged but never flicked.
6. Qt's iOS plugin builds a view's accessibility elements once and forgets them only for
   top-level windows (`invalidateCache` in qiosplatformaccessibility.mm). The window of a
   container is a child window: after its item's rows went from 30 to 3, assistive
   technology still got the 30. The glass box has the same defect.
7. Qt's text responder gives UIKit the cursor's rectangle in the coordinates of the window
   the text lies in and names the top-level window's view for it: in a container the
   rectangle is off by the place of the item's window (8 and 287 in a floating sheet with
   the keyboard up). The alignment below does not change that.
8. UIKit drops a dismissal that comes while a transition runs (a swipe that follows a
   finger, the sheet's way in) and says nothing when it refuses a presentation.

Options for the content of a floating sheet: draw the item at the system's scale, or lay it
out anew at the width that shows. Options for finding 6: ask Qt's view to forget its
elements through a method of Qt's plugin, or host the item in a second top-level window of
Qt's, whose elements Qt forgets itself.

## Decision

`NativeExtras.Dialogs` has `Sheet`: the system's sheet on iOS 26 and later, with an existing
item of the app in it (`contentItem`), hosted and given back as the glass box does it, with
the same backends (Automatic, Native, QtQuick). Material, corners, grabber, dim, the way it
comes and goes are the system's: the sheet's controller view is clear and adds nothing.

- **Height.** One detent, as high as the item asks to be (`implicitHeight`), at most what
  the system gives a sheet; `invalidateDetents` inside `animateChanges` follows a change.
  The item fills the sheet down to the screen's edge, so the detent's value is that height
  less the lower safe area. Width: the system's.
- **The system's scale.** The item is laid out for the sheet's own width, the window's, and
  drawn with the scale the system shows the sheet at, as the system draws its own content.
  The scale lies on an item between the window and the app's item. Not laid out anew at the
  shown width: the width would change when a sheet becomes full, and the height at another
  width than the item has would be needed to choose the detent.
- **Where Qt's view lies.** In a "stage": a view in the sheet that is kept where the window
  is, with the inverse of the mapping from the sheet's view to the window as its transform
  (taken from three points through `convertPoint:toView:`). A point of the stage is that
  point of the window, whatever place and scale the system gives the sheet. The foreign
  window is the stage; Qt's view is its direct subview on the sheet's rectangle in the
  window, in whole points, ending at the keyboard's upper edge. What 0047 requires holds
  again: the frame of Qt's view is its place on the screen. The size Qt's view gets is told
  to the hosting core with the scale, so that the item is laid out once: Qt's window hears
  of a new size later.
- **What the alignment is for.** Everything Qt maps to the screen from the window's place:
  the rectangles told to assistive technology, the place of the system's edit menu and loupe
  for Qt's text, the selection handles.
- **When it is aligned.** At what is known to move the sheet: before it first shows, at
  every layout of its view, after a keyboard notification, after our own change of the
  detent, when a finger that touched the sheet has left (the gate below, and the pans of
  the views the sheet lies in, which also see the grabber and the dim) and once more when
  the system's spring is through. For what UIKit does not tell there is a watch, only while
  a sheet is open: four times a second it compares where the sheet lies with where it lay,
  and aligns when the sheet rests elsewhere than the stage was aligned for. Nothing is
  written unless the mapping moved. The detent delegate is not used (finding 3). While a
  finger drags the sheet down nothing needs to follow: stage and Qt's view move with the
  sheet. A drag upward beyond its height is no move: the system makes the sheet higher,
  and each step is a layout that aligns.
- **Never animated.** The system lays the sheet out inside its own animations (the spring
  after a finger let go of the rubber band, a sheet that grows, floating to full, the
  keyboard), and what is written to a view there is animated along. The stage and Qt's view
  are written without an animation all the same (`performWithoutAnimation`): Qt draws for
  its view's size at once, and a view animated from one size to another showed that picture
  stretched or squeezed for the length of the motion (rows that jumped down at the lift of
  a sheet dragged beyond its height, 37 frames long; squeezed content while a sheet grew,
  53 frames); and the stage's scale, its place and the view's place, each animated on its
  own, were up to 26 points off the sheet between floating and full. The view's upper left
  corner stands at the sheet's own whatever the sheet's place, less than a point off, so
  it needs no animation to go with the sheet: the system moves and scales the view with
  the sheet it lies in. The rectangle is one function, `contentFrame()` in
  `sheetmotion_p.h`, tested for the measured places (`tests/auto/sheetmotiontest.cpp`).
  Measured after, per frame at 120 Hz: the view's upper and left edge within 0.9 points of
  the sheet's through every motion; the view shown at a size its picture was not drawn for
  in single frames only (four in an overdrag and its lift, one as the keyboard comes),
  where a layout of the system wrote a size between two of ours.
- **The lower edge is the price.** While the system animates the sheet's height, the view
  has the height of the end from the first frame on, and the shown sheet gets there over
  the length of the spring. A sheet that gets lower shows bare sheet below the view until
  then; a sheet that gets higher has the view reach beyond its shown lower edge, where the
  system's own clipping view cuts it, round corners included; and an item anchored to the
  view's lower edge stands at the end's place at once, so it jumps against the shown
  edge. Measured with a footer 40 points above the lower edge, its largest distance from
  its place: 49 points at the lift after an overdrag, 77 when rows are removed, 191 when
  rows are added, 397 from floating to full, 533 from full to floating. Following the
  shown sheet frame by frame (a display link that writes the view from the presentation
  layer) was built and measured against it: 34, 27, 64, 146 and 171 points, about three
  times nearer and not exact, because Qt does not draw a new size in every frame at
  120 Hz (68 frames drawn in the 108 of the lift's spring) and the view lagged one to two
  frames behind the sheet. Not taken: a resize per frame for a result that still jumps.
  A sheet's content hangs from the top, where nothing moves; that is a limit of `Sheet`
  (`docs/dialogs.md`).
- **Whole points under a slow finger.** The system moves a sheet in pixels, Qt's window
  lies on whole points. While a finger drags a sheet slowly upward beyond its height (60
  points of finger in 3 s), the sheet's edge went a third of a point a frame at most and
  the view a whole point at every third step: seen from the sheet the content stands 0,
  a third and two thirds of a point above the edge in turn, a sawtooth of up to a point.
  A stage that carried the part of a point would remove it and would no longer be where
  the window is: everything Qt maps to the screen (the rectangles told to assistive
  technology, 0.5 points exact today) would be off by that part. Not built.
- **The keyboard and the sheet's layout in one frame.** The alignment after a keyboard
  notification waits one turn of the main queue, until the system has laid the sheet out
  for the keyboard. Per frame, three times up and three times down: the sheet's place,
  the view's rectangle, Qt's window and the keyboard's edge change in the same frame of
  the display; no frame shows a view cut to the keyboard on a sheet that is still low,
  none a view as high as the lifted sheet. As the keyboard comes the view rides up with
  the sheet (the sheet's views carry the system's animations, the stage and Qt's view
  none); as it goes the system puts the sheet down at once, behind the keyboard.
- **A box or an alert over the sheet** does not move it: the system pushes a sheet back
  under another sheet only. Recorded for both, over a floating and a full sheet, coming
  and going: the sheet stays where it is in every frame. Under a second `Sheet` the
  system gives a floating sheet the place and height of the one in front (77 points down
  over half a second in the run) and puts it back when that one goes; the view stays
  within 0.03 points of the sheet's corner and its rectangle is the sheet's in every
  frame. A full sheet under a second one does not move.
- **The keyboard's edge** is taken from the keyboard's notifications, not from a layout
  guide (finding 4). They are followed from the time an app makes its first `Sheet`: UIKit
  has no call that tells where the keyboard is, and a sheet has to know when it comes up.
- **Whose a drag is.** A recognizer on the sheet's view, the gate, that the pans of the
  views the sheet lies in have to wait for (`shouldBeRequiredToFailByGestureRecognizer`).
  It decides once, when a finger has travelled 6 points. Sideways: the drag is the
  content's (a slider, a list that goes sideways). Up or down, it asks the hosting core
  what a vertical drag at the finger would scroll: a Flickable with more content than room,
  found by its class name as in [0032](0032-sideways-lists-compete.md), wherever it lies
  in the item (the topmost first; a control's background and a list's later siblings do
  not hide it). Nothing: the sheet has the drag. A finger that goes down over a list at
  its beginning: the sheet's, as with a native list. Every other drag is the list's for
  its whole length, also when the list reaches its beginning on the way. For the
  content's drag the gate begins, so that what waited fails at once (finding 5); for the
  sheet's it fails.
- **Dismissal.** `dismissible` is UIKit's `modalInPresentation`, at any time. A person's
  dismissal is told when the sheet has gone, since a swipe may be taken back: `Swipe` where
  the transition followed a finger, else `OutsidePress`; VoiceOver's escape is answered by
  the sheet's own view and counts as the press. `close()`, a withdrawal and the order of
  the signals are the glass box's.
- **Coming and going beside UIKit's own transitions** (finding 8), for both containers. A
  container is presented when no transition runs on what presents it, and looked at a
  second later: one that did not come up is given up as withdrawn. `close()` while a
  finger holds the sheet or while it still comes up starts when that is through. A
  container that has to go at once (its item was deleted) is dismissed again when the
  transition is through. A container that the app has closed presents nothing any more,
  also while UIKit does not dismiss it yet: an alert or a container opened right after
  waits until it has gone. A container that is presented over another one is told by the
  lower one that it goes with it: UIKit does not promise a sign for that.
- **The keys.** A container that goes gives the keyboard focus to the window that had it,
  past every container that is itself on its way out, at last to the app's window; a
  window that goes with the keys gives them on first. Which window has them is not asked
  of Qt alone: Qt hears of a change when the call has returned.
- **The accessibility elements of a hosted window** are made to be built anew by the hosting
  core, for both containers; this amends 0047 in that point. After a frame of the window,
  while assistive technology is in use and at most twice a second while the window keeps
  drawing, the view is asked to forget them through `clearAccessibleCache`, and UIKit is
  told that the layout changed if the elements differ. That method belongs to Qt's iOS
  plugin (quiview_accessibility.mm) and is no public Qt API. It is used because Qt has no
  other way for a child window, and because the other option, a second top-level window,
  changes what the app's window is for Qt, the app and this project. It is called only if
  the view has a method of that name without arguments and without a result: with a Qt
  that has none, or another one under the name, nothing is called, and the elements are
  those of the first look again.
- **Landscape.** The system's default stays: in compact height it shows a sheet over the
  full screen.

## Consequences

- An app's item is shown 3.7 % smaller in a floating sheet than elsewhere, as native content
  is, and at full size in a full sheet. What it shows in its window's overlay (a popup) is
  not scaled with it.
- The pages behind a sheet get no inset for the keyboard of a field in it:
  [0026](0026-keyboard-as-an-inset.md) as 0047 changed it counts for every hosted window.
- The drag rule knows a Flickable. What else is dragged up or down (a Tumbler, a vertical
  Slider, a DragHandler) loses its touch to the sheet.
- One timer per open sheet (4 Hz, one comparison), and targets on the system's pan
  recognizers of the views the sheet lies in, taken away when the sheet goes.
- Two observers of the keyboard's notifications in every app that makes a `Sheet`, from
  then on, also while no sheet is open.
- The project calls a method of Qt's plugin that Qt may change. `accessibleplugin_p.h` (in
  Core since 0049) is the one place; `tests/auto/accessibleplugintest.mm` holds the guard,
  the manual test the rest.
- The project tells the text responders of Qt's plugin by their class name prefix
  (`QIOSText`), to hand back or resign the one UIKit makes first responder again after a
  container has gone (`keysaftercontainer_p.h`, for both containers and the alert;
  docs/dialogs.md says
  why). Qt may rename them: then nothing is done and a keyboard may stay up after a field
  below loses the focus. `tests/auto/keysaftercontainertest.cpp` holds the rule, the
  manual test the rest.
- Finding 7 stays: what UIKit itself does with the cursor's rectangle of Qt's text in a
  container (not the edit menu and the loupe of NativeExtras.Text, which map by
  themselves) is off by the window's place. To be right, the foreign window would have to
  lie on Qt's view and be made anew whenever the sheet moves.
- A sheet that UIKit refuses to present is noticed a second later, not at `open()`.
- Run on the device with touches injected inside Qt and with touches sent through UIKit
  from inside a test build, so that the system's recognizers took part: the rectangles in
  every state, the drag rule with a list in a Page of Qt Quick Controls, a slider and a
  sideways list, each way out and its reason, `close()` and deletions while a finger held
  the sheet, opening and closing in one turn, containers over each other, twenty openings
  alike for three sheets, the keyboard, the edit menu at a selection in a floating sheet.
  Not run: a real finger, two fingers, VoiceOver itself, rotation and landscape, an iPad
  (where a floating form sheet counts its detent without the lower safe area, and the
  keyboard may float) (`tests/manual/dialogs.md`).
