# 0043. Rows that drag sideways compete for the finger when marked

Status: accepted (2026-12-20)

## Context

A row that is swiped sideways to reveal actions starts its own drag once its horizontal
travel passes 18 lp, as the style's DragFilter does. Marked `pressAtOnce`, it gets the press
at once. On an iPhone it still lost slow sideways swipes to the list:

- `PlatformScroller`'s tap member gives up when the travel's length passes the slop;
- the row is no member of the scroller's arena: only a Flickable in the content that
  scrolls sideways is one ([0032](0032-sideways-lists-compete.md)), and a passive
  `DragHandler` (a drag contender);
- so on the move with |dx| 18 and |dy| from 1 the tap leaves, the vertical drag is the last
  member, waits one move for the content's grabber, and takes the touch on the next move,
  before the row sees its travel pass 18.

On whole points the window is |dx| 18 (also 17 with |dy| from 6); on exact positions
([0042](0042-exact-positions-in-qt-events.md)) it is (sqrt(324 - dy^2), 18]. In Flutter the
row's horizontal drag recognizer is in the arena from the touch down and wins at its slop.

A record of its own rather than an addition to [0041](0041-arena-slops-on-delivered-positions.md):
0041 decides on which positions the slops are judged; this one adds a kind of arena member
and a public attached property, as 0032 added the sideways lists.

Options:

1. Find such rows by themselves. Nothing tells that an item has a horizontal gesture: a
   row's handling is the style's or the app's own.
2. Let the app mark them, as it marks them with `pressAtOnce` already.
3. Measure the tap's slop on the vertical travel only. The tap stands for every recognizer
   of the content, not for rows only, and would then hold the vertical drag back from
   buttons that a finger slides off sideways.

## Decision

Option 2: an attached property `PlatformScroller.sidewaysDrag` (bool), next to
`pressAtOnce` and kept the same way (one list of marked items, checked at a press).

- At a press in the `pressThrough` mode, a marked item that is visible, enabled, inside the
  target and under the press makes the touch a sideways one (`m_touch.sideways`).
- On the move whose sideways travel passes 18 lp, the row leaves the arena: it starts its
  drag on that move, which reaches it after the scroller's window filter. The vertical drag,
  now the last member, waits for its answer.
- The row's contract: it is the touch's exclusive grabber (it took the press) and sets
  `keepTouchGrab` (or `keepMouseGrab`) on some move after that one. The scroller leaves it
  the touch on the first move that finds the grab kept. It waits as long as something in
  the content holds the touch and the vertical travel stays within 18 lp; once that travel
  passes 18 lp the vertical drag takes the touch and the row is canceled; at the release a
  row that has not kept its grab is canceled too (no click). With nothing in the content
  holding the touch (the row did not take the press) there is no answer to wait for: the
  vertical drag takes it on the next move. Before the sideways slop a marked item counts as
  a member also when nothing grabbed the touch, as its recognizer would in Flutter: the
  vertical drag starts only once a travel passes 18 lp, where over an unmarked item that
  took nothing it starts on the first move.
- At a release before either axis passed 18 lp, with the tap already given up on the
  travel's length (a diagonal nudge of 18 to 25 lp), the row's member still stands where,
  without the mark, the vertical drag would be the last member waiting for the grabber:
  the release goes to the drag in the same way, and a row that has not kept its grab is
  canceled, no click. A first version let that release through, so a button in a marked
  row clicked after a diagonal nudge where an unmarked one did not.
- A tie goes to the vertical drag: a move that passes 18 lp vertically as well (a diagonal
  at 45 degrees) starts the vertical drag, as without the mark. A list in the content keeps
  the tie (0032), as it lies deeper and takes the touch for good.
- With the mark alone (no `pressAtOnce`) the press is held as usual; once the row's
  sideways travel passes the slop, the held press goes to the content first, then the move.
  That needs the row to be alone with the vertical drag: with a `PageScroller` around the
  list, the edge strip or a drag contender in the arena the held press waits for the press
  timeout as without the mark.

Why the wait is not one move. A first version waited exactly one move: the row had to keep
its grab on the very move that passes its slop, or the next move gave the touch to the
vertical drag. The style's `SwipeArea` met that only with Qt Quick's touch compression off
(`QML_NO_TOUCH_COMPRESSION`): with it on, Qt Quick merges the moves of a frame, the
scroller's window filter still sees each one, and the row saw every other move and lost
every sideways race. A row that decides a frame late fails the same way. Two options were
weighed:

- (a) the toolkit gives the marked row moves until it keeps its grab or the vertical travel
  passes the slop. Cost: a row that never keeps it holds the touch, unscrolled, while the
  finger only moves sideways; the list starts once the finger travels 18 lp vertically.
- (b) the row must keep its grab on the move that passes its slop, as a documented contract.
  Cost: every row has to decide on the first move it sees past 18 lp, which no row can
  promise under touch compression, nor when its own threshold lies above 18 lp.

(a) is taken (2026-12-20). The bound is the vertical slop: it is the vertical drag's own
condition for winning against any member, so a vertical drag on a marked row starts exactly
where it would on an unmarked one.

Case of a marked row that cannot move that way (no side to reveal there, or its actions
disabled): its drag recognizer refuses, and it does not keep its grab. The touch stays with
it while the finger moves sideways only, which on a vertical list moves nothing; once the
vertical travel passes 18 lp the vertical drag takes the touch, the list follows the finger
and the row is canceled, and at a release before that the row is canceled without a click.
The touch is never left to nobody. Flutter would leave it to the row's horizontal
recognizer, which wins the arena whatever it then does with the drag; a row that refuses
would hold a dead touch there for good.

A press that the row (or an item in it) held back and replays to the window
(qt-quick-material3's `SwipeArea`) is a replay (`TouchPrecision::isReplay`, 0042: not
spontaneous, and repeating a press seen before, same point id and timestamp): the scroller's
window filter lets it through to the content with no arena and no hold of its own, and does
not follow the release that goes with it; the touch it belongs to was followed, or left
alone, when it came. Before, a replay after an early lift opened a second arena, and on a
row without `pressAtOnce` the scroller held the replayed press for another 100 ms. A touch
that a host forwards (`QQuickWidget`) is not spontaneous either but has its own new
timestamp: it is no replay, and the scroller follows it as any touch.

Touch compression. The wait above is the marked rows' answer to Qt Quick's touch compression
(on unless an app sets `QML_NO_TOUCH_COMPRESSION`). Two limits stay:

- Controls without the mark (a `pressAtOnce` row, a `Slider`, a reorder handle) keep the
  one-move wait of [0041](0041-arena-slops-on-delivered-positions.md), which under
  compression ends before they saw the move. With compression on, 45 of the 174 cases of
  `swiperowtest.cpp` fail (2026-12-20): 40 on such controls, 1 on a marked row at 45 degrees
  whose outcome is meant to be the unmarked one, and 4 checks of `replayedPress_*` that read
  the row's velocity before the frame has delivered the merged move (the test's timing, not
  the toolkit). `swiperow-compressed` runs the marked rows' contract and swipes only, on
  purpose; such controls need compression off (`QML_NO_TOUCH_COMPRESSION`).
- A flick whose moves and release fall into one frame (a frame hitch as long as the flick):
  the release is judged in the scroller's application filter before Qt Quick has given the
  row the frame's merged move, so the row has kept nothing and is canceled. Letting the
  release through instead would give a row that refuses (a button in it) a click after a
  sideways swipe; the cancel is the lesser fault, and compression off avoids it.

## Consequences

- A slow swipe on a marked row that drifts vertically as it reaches 18 lp sideways moves
  the row, left and right, on whole points and on exact positions; so do fast swipes of 6
  to 12 lp a move with a vertical drift (`sideways*` in `tests/auto/swiperowtest.cpp`).
- `unmarkedSlowSwipeWithDrift_listTakesTouch` keeps the old outcome without the mark: why
  the mark is needed.
- A diagonal at 45 degrees and a vertical drag go as without the mark
  (`sidewaysDiagonalAt45_asUnmarked`, `sidewaysVerticalDrag_listScrolls`).
- A marked row that refuses loses the touch to the list once the vertical travel passes the
  slop, and is canceled without a click at a release before
  (`sidewaysRowThatCannotSwipe_listTakesTouch`).
- A row that keeps its grab one or two moves after its slop still gets the touch, on whole
  points slow and fast, with Qt Quick's touch compression off and on (`sidewaysContract`;
  the test `swiperow-compressed` runs it and the `sideways*` swipes with compression on).
- A replayed press opens no arena and is not held again; the row is clicked once
  (`replayedPress_noSecondArenaNoHold`), and `HeldPresses` counts no finger for it
  (`replayedPressIsNoFingerForThePageChange`). A forwarded touch is followed
  (`forwardedTouch_listScrolls`, `forwardedPressIsAFingerForThePageChange`).
- A diagonal nudge of 18 to 25 lp, both axes within the slop, clicks no button in a marked
  row, as in an unmarked one (`diagonalNudgeOnAButtonDoesNotClick` in
  `pressthroughtest.cpp`).
- An app marks its swipe rows with both properties where it sets `pressAtOnce` today.
- Inside a `PageScroller` (tabs that turn sideways) the row leaves the arena at its slop
  without the wait; the pages' own recognizer decides there, as before.
- No effect on the mouse, which drags no list, nor on a stylus that comes as a mouse event:
  the mouse path clears the mark's flag as it clears the sideways list's, so a stylus on a
  marked row goes as on an unmarked one (`stylusOnAMarkedRow_asUnmarked`).
