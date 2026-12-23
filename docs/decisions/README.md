# Decisions

This directory records the decisions that shape the project and the reasons behind them
(architecture decision records). Read it to understand why something is the way it is
before changing it.

| No. | Decision |
|---|---|
| [0001](0001-why-qt.md) | Build on Qt |
| [0002](0002-native-components-over-qt-content.md) | Put real native components over Qt content |
| [0003](0003-port-from-flutter-and-verify.md) | Port proven behavior from Flutter and verify it by measurement |
| [0004](0004-one-interface-per-feature.md) | One interface per feature, one backend per platform |
| [0005](0005-scope-driven-by-real-apps.md) | Only what a real app needs, shown in a gallery |
| [0006](0006-license-bsd-3-clause.md) | License: BSD 3-Clause |
| [0007](0007-implementation-language-cpp-qml.md) | Implementation language: C++ and QML |
| [0008](0008-name-and-terminology.md) | Name and terminology |
| [0009](0009-follow-qt-conventions.md) | Follow Qt's own conventions |
| [0010](0010-separate-from-the-experiment.md) | A new repo, separate from the experiment |
| [0011](0011-plain-gallery.md) | A plain gallery, separate from the test host |
| [0012](0012-declarative-app-shell.md) | A declarative app shell |
| [0013](0013-media-session-without-playback.md) | The media module is a system media session and does not play audio |
| [0014](0014-high-refresh-rate-is-opt-in.md) | High refresh rate is opt-in |
| [0015](0015-keep-the-name.md) | Keep the name `qt-native-extras` |
| [0016](0016-system-scroll-edge-effect.md) | The scroll edge effect is the system's where it works over Qt content, drawn by Qt elsewhere (proposed) |
| [0017](0017-java-for-android-backends.md) | Android backends are written in Java |
| [0018](0018-android-system-back.md) | System back on Android: the back key by default, the system's callbacks on request |
| [0019](0019-android-media-session.md) | The Android media session uses the platform's classes and brings its own service |
| [0020](0020-page-transition-per-platform.md) | The page transition follows the platform, and either one can be chosen |
| [0021](0021-rename-the-scroller.md) | The scroller is called `PlatformScroller` |
| [0022](0022-android-native-bars.md) | Native bars on Android are Material's views, for apps that add the library |
| [0023](0023-gallery-scenarios-through-qt-quick-uitest.md) | The gallery is driven through scenarios, with qt-quick-uitest |
| [0024](0024-app-led-audio-session-and-background-time.md) | An app can lead the audio session, and ask for background time |
| [0025](0025-system-volume-through-the-volume-view.md) | The system's volume is set through the system's volume view |
| [0026](0026-keyboard-as-an-inset.md) | The keyboard is an inset the app pads with; Qt's window scroll can be turned off |
| [0027](0027-touch-rate-with-the-refresh-rate.md) | The high refresh rate includes the rate of touches |
| [0028](0028-exact-touch-positions.md) | Exact touch positions come from a gesture recognizer of our own |
| [0029](0029-composed-layers-after-an-activation.md) | After an activation, Qt's layers go through the compositor |
| [0030](0030-focus-moves-with-the-pages.md) | The focus moves with the pages of a `PageNavigator`, as in Flutter |
| [0031](0031-composed-layers-with-the-keyboard.md) | While the keyboard comes or goes, Qt's layers go through the compositor, too |
| [0032](0032-sideways-lists-compete.md) | A list that scrolls sideways in a `PlatformScroller`'s content competes for the finger |
| [0033](0033-refused-swipes-are-told.md) | A page hears of a back swipe it refuses |
| [0034](0034-qt-6-11-minimum.md) | Qt 6.11 is the oldest version |
| [0035](0035-pages-side-by-side.md) | Pages that lie side by side have a scroller of their own |
| [0036](0036-keyboard-closes-first.md) | On iOS the keyboard closes before the focus leaves the field |
| [0037](0037-alerts-of-our-own.md) | Alerts are a type of our own with the system's alert as one backend |
| [0038](0038-menus-from-qt-quick-menus.md) | A popup menu is a Menu of Qt Quick Controls, opened natively where the system has it |
| [0039](0039-ios-menu-through-a-hidden-button.md) | On iOS the system's menu opens through a hidden button's primary action |
| [0040](0040-system-edit-menu-for-qt-text.md) | The system's edit menu for text that Qt draws, with the app doing the edits |
| [0041](0041-arena-slops-on-delivered-positions.md) | The arena's slops are judged on the positions Qt delivers |
| [0042](0042-exact-positions-in-qt-events.md) | Qt's touch events carry the exact positions |
| [0043](0043-sideways-drag-rows-compete.md) | Rows that drag sideways compete for the finger when marked |
| [0044](0044-system-text-size-as-a-factor.md) | The system's text size is a factor in `NativeExtras.Text` |
| [0045](0045-frame-time-from-the-display-link.md) | The frame clock takes its time from Qt's display link on iOS |
| [0046](0046-interactive-render-thread.md) | Qt Quick's render thread in the main thread's scheduling class on iOS and macOS |
| [0047](0047-hosted-content-in-a-glass-box.md) | A form of the app stands in a native container: the glass box |
| [0048](0048-a-sheet-of-the-system-for-an-item-of-the-app.md) | An item of the app stands in the system's sheet |
| [0049](0049-voiceover-scroll-reaches-the-flickable.md) | VoiceOver's scroll gesture reaches the Flickable, for any app that asks |
| [0050](0050-an-item-views-rows-for-assistive-technology.md) | An item view's rows are put right for assistive technology, for any app that asks |

## Adding a record

- One decision per file, named `NNNN-short-title.md` with the next free number.
- Sections: Context (the situation and the options), Decision, Consequences.
- A record is not rewritten when a decision changes. Add a new record and set the old
  one's status to `superseded by NNNN`. Where a new record changes one point of an old one
  that otherwise stands, add `amended by NNNN` to the old one's status line, with the
  point.
