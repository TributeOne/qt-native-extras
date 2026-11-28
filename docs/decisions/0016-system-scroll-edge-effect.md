# 0016. The scroll edge effect is the system's where it works over Qt content, drawn by Qt elsewhere

Status: accepted (2026-11-28)

## Context

With the native bars (transparent glass), Qt's pages scroll under the status bar, the
navigation bar and the tab bar with nothing in between: list text runs through the clock
and the page title and both become unreadable. UIKit apps have a scroll edge effect
there. It has two looks (`UIScrollEdgeEffect.Style`): soft, which blurs and fades the
content towards the screen edge and is what the apps of iOS 26 show, and hard, which
puts the bars on a surface of their own with a uniform blur and a hairline and is what
the apps of iOS 27 show at the top. UIKit shows the effect for a `UIScrollView`; Qt's
content is one Metal layer, so it got none.

The record was first written with only iOS 27 seen on a device, and chose option 2 for
every iOS version. Run on iOS 26.7.2 (iPhone 16), option 2 showed nothing, with either
style. The reason is how that version builds the effect: its main part is a copy of the
scroll view's background (a capture-only backdrop layer at the back of the scroll view)
laid over the scroll view's content, up to 85 % with the soft style and 90 % over a blur
with the hard one. Behind the stand-in the background is Qt's content itself, so content
is laid over content. Real UIKit labels in the same scroll view got both styles, so the
stand-in was set up as UIKit wants it; what it lacks is content of its own, and that is
what makes it a stand-in. iOS 27 blurs what is on screen behind the effect instead. The
decision below is the amended one.

Options:

1. **A blur drawn by Qt.** The experiment had one (`EdgeBlur.qml`): a live capture of
   the content at each edge, blurred by `MultiEffect` and faded with a gradient mask. It
   ran at 120 fps there. It is Qt's picture of a system effect: its strength, height and
   fade are guesses, it does not follow the system's appearance and accessibility
   settings, and it costs two offscreen passes and a blur on every frame that changes.
2. **The system's effect.** Give UIKit a scroll view that stands for Qt's content: empty,
   clear, not touchable, lying over the Qt view in each tab's view controller, registered
   as its content scroll view and with the navigation bar as an element of its top edge.
   Tried on an iPhone 15 Pro Max with iOS 27.2.1: the effect samples what is on screen
   behind it, as the bars' glass does, so it blurs and fades Qt's content, under the
   navigation bar, the tab bar, the accessory bar and the search field.
3. **Nothing**, and leave it to each app to keep text away from the bars.

## Decision

Option 2 where it works, option 1 where it does not, chosen by the iOS version in one
place (`IosShellBackend::scrollEdgeEffect()`):

- **iOS 27 or later: the system's effect.** The shell follows the scrolling of each
  tab's top page and reports how far the content reaches under the bars at the top and
  at the bottom; the stand-in scroll view is scrolled that far from the matching end of
  its empty content, so the effect comes and goes as under a UIKit list.
- **iOS 26: an effect drawn by Qt Quick**, by the shell itself, with no code in a page
  (`ScrollEdgeBlur.qml`, taken from the experiment's `EdgeBlur.qml` in its mode `mask`):
  the strip of the current tab under the bars is captured, blurred (with
  `MultiEffect` at first, since with the shell's own shaders, see below) and shown
  faded out towards the page (soft) or over the bars' area with a hairline (hard). It
  is driven by the same distances, so it is absent, and costs nothing, while
  nothing is under the bars.

The Qt Quick backend gets no effect: its bars are opaque.

The app chooses the look with `AppShell.scrollEdgeEffect`, on every supported iOS
version and also at run time, so it can pass the choice on to its user:

- `AutomaticEdgeEffect` (the default): what the running system's own apps show. The
  shell resolves it: soft on iOS 26, hard on iOS 27 or later. It is not passed through
  as UIKit's automatic style, which on the stand-in scroll view blurred only the status
  bar's strip.
- `SoftEdgeEffect`, `HardEdgeEffect`: on iOS 27 `UIScrollEdgeEffect.Style.soft` and
  `.hard` at the top edge; on iOS 26 the drawn effect with or without its gradient.
  Both are there on both versions.
- `NoEdgeEffect`: no effect.

The bottom edge is soft for all but `NoEdgeEffect`. The reason is what the system does:
an app of iOS 27 with a tab bar has no surface and no line behind the floating bar, and
the hard style at the bottom of the stand-in gave exactly that band. The enumerators
carry the suffix `EdgeEffect` because `AppShell` has `Automatic` already, for its
backend, and the enumerators of a class share one scope in C++ and in QML.

How this squares with record 0002 ("effects ... are not faked") and with record 0004
("never imitates a native look"). On iOS 27 the pixels are the system's. Nothing there
draws a blur, and no private API is used. What is not the system's is the scroll view's
position. UIKit believes it shows a list; in truth the shell tells it where Qt's list
is. That is the same arrangement as the navigation bar's titles, which Qt moves (record
0012), and it is a stand-in for a scroll view, not a copy of a look. It is still a use
the API was not written for, and the points below follow from that.

On iOS 26 it does not square: the drawn effect is an imitation inside the native
backend, and it is the one exception to those two records. It is taken because the
alternative there is option 3, text running through the clock and the title under bars
that are the system's and cannot be made opaque, and because an app that offers its
user the choice of look needs both looks on both versions. The exception is kept
narrow: only where the system's effect does not work, only this effect, and named as an
imitation in the documentation with its differences. The bars themselves stay the
system's.

## Consequences

- An app does nothing for the effect; a page needs only the margins it has anyway.
- iOS 27: no rendering cost in Qt. On a scroll step near an end of the content the shell
  reads a few properties and sets one content offset in UIKit. The frame rate with the
  effect still has to be measured on a device.
- iOS 26: a second rendering pass of the strip under the bars and a blur, on frames that
  change while content is under the bars; 60 fps on an iPhone 16 (60 Hz) with
  `MultiEffect`, which drew the blur at first. It flickered there while a list moved
  slowly (the faint blur of a thin line changed its strength from frame to frame and
  was rounded to 8 bits), so the blur is now three passes of the shell's own shaders:
  building the module needs Qt Shader Tools, and an app no longer needs the Qt Quick
  Effects module. The look is the shell's guess, set by eye against iOS 27:
  it only blurs where the system also lightens, its hard look has the hairline of iOS 27
  where the hard style of iOS 26 itself has none, and its soft look blurs where the soft
  style of iOS 26 itself only fades. Of the accessibility settings it follows Reduce
  Transparency and Increase Contrast, by rules of the shell's own (`docs/shell.md`); it
  ignored them when this record was written.
- On iOS 27 the look belongs to the system and changes with it. These things were found
  by trying (iPhone 15 Pro Max, iOS 27.2.1), not in the documentation, and a later iOS
  version may
  behave differently: the effect blurs a foreign layer behind a clear scroll view; the
  style must be set explicitly (the automatic style left the content under the
  navigation bar and the tab bar sharp); the soft effect forms around what a bar shows,
  so while the bar has no button the titles, which are the shell's own labels, are
  registered as the element instead, with a slightly shorter effect; the hard effect
  does not go away by itself when the stand-in is scrolled back to its top, so the shell
  hides an edge's effect (`UIScrollEdgeEffect.isHidden`) while nothing is under the bars
  there.
- The hard look was compared with the Settings app of iOS 27.2.1 on the same device: the
  surface covers the status bar and the navigation bar, its hairline lies on the same
  pixel row, and there is nothing while the list rests at its top.
- The rule behind `AutomaticEdgeEffect`, and the rule which version gets the system's
  effect, are the shell's knowledge of each iOS version, not the system's answer. Seen
  on a device: iOS 26.7.2 and iOS 27.2.1. An iOS 26 release that changes the effect, or
  a version with a third look, needs a new rule.
- The shell must know what scrolls. It finds a `Flickable` by its class name and reads
  its properties (`contentY`, `originY`, `contentHeight`), since `Flickable` has no
  public C++ interface. Content that scrolls in another way gets no effect until an app
  needs a way to say so.
- One band per tab, not one effect per page: during a page transition the band is blended
  between the two pages' states. UIKit moves each page's effect with its page.
- Not tried for iOS 26: putting Qt's Metal view inside the stand-in scroll view, so that
  it is the scroll view's content and the system's effect has a background to lay over
  it. It would move a view that Qt's platform plugin owns and would need the page's
  background as a UIKit view.
- If a later iOS version stops showing the system's effect this way, it joins iOS 26 in
  the rule; the drawn effect is there.
