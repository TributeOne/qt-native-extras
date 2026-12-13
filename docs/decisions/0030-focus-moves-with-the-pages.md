# 0030. The focus moves with the pages of a PageNavigator, as in Flutter

Status: accepted (2026-12-13)

## Context

`PageNavigator` left the focus alone. After a push, the text field of the covered page kept it:
the keyboard stayed open over the new page, and what was typed went on into a field nobody
sees. After a pop the leaving page had the focus until it was deleted, and then nobody. Apps
worked around it by setting the focus at the end of each transition.

What Flutter 3.47.9 does, from its source (`widgets/routes.dart`, `widgets/focus_manager.dart`)
and seen once each in an app with Material routes (iOS 17.5 simulator, real touches, keyboard
open at the start):

| Step | Focus and keyboard |
|---|---|
| A page is pushed | The new page has the focus from the start; the keyboard closes if none of its fields asks for it |
| Back with a button | The page below has it again at once, in the same field, and the keyboard opens |
| A back swipe begins | Every page loses it; the keyboard closes while the finger is down |
| The swipe ends, either way | Nothing gives it back; the keyboard stays closed |

Options:

1. Leave it to the apps. Each has to know the moments, and a page cannot know whether the user
   chose another field meanwhile.
2. Do as Flutter, always on.
3. The same, behind a property like Flutter's `requestFocus`.

## Decision

Option 2. A switch can come when an app needs it.

- The navigator and each page are focus scopes of Qt Quick, which remember their item.
- The focus is given once, when the top page changes, not frame by frame: what the user or the
  app chooses while the pages move stays.
- A page that is covered or leaves cannot take it. A field in it that asks, say when an answer
  from the network arrives, is noted for when the page is back. This also covers a menu that
  opens a page: Qt Quick Controls gives the focus back to the field of the page below once the
  menu has closed. An open popup over the page the user sees keeps the focus.
- It moves only where the navigator has the focus. A field beside it, or a dialog, keeps it.
- Where nobody around has the focus and a page's item asks for it with `focus: true`, the
  navigator takes it. Such an item had it before this change, too.

## Consequences

- An app sets `focus: true` on its navigator, also on one inside a page. Flutter needs no such
  thing: there a pushed route asks for the focus of the scope around the navigator.
- It also changes apps that never set `focus: true`: a field the user tapped loses the keyboard
  once another page covers it.
- The keyboard for a new page's field opens when the page begins to come in, not at its end.
- After a back swipe that was let go early, the user has to tap the field again.
- In Flutter a covered page can ask for the focus and get it. This is deliberate, too: nobody
  sees that field.
- A field beside the navigator in the same scope keeps the focus. In Flutter a pushed route
  would take it. This is deliberate: such a field is usually the app's own search or a shell.
