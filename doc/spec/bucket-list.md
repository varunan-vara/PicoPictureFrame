# Spec: bucket list app

Status: draft. Nothing here is implemented. This file defines the bucket list app: what it stores, what the person can do, and how the list is edited from a phone through the frame's web page. How it looks is left for the design pass.

The first version has **no online sync**. The list lives on the frame, and the frame's own web page ([remote-text-entry.md](remote-text-entry.md)) is how it is edited from a phone or computer. Sync with a list service such as Google Tasks or Todoist is later work (section 8). The file has a version line, so fields for it can be added then.

It is a Lua app, in the package format of [lua-app-package.md](lua-app-package.md), at full resolution. It uses the keyboard from [keyboard.md](keyboard.md).

## 1 - What the person can do

- See the list, with each item's text and whether it is done.
- Move through it with the stick, and with touch: swipe up and down to scroll, tap an item to select it.
- **Add** an item (keyboard, or the web page).
- **Edit** an item's text.
- **Mark done** and undo it.
- **Delete** an item, after a confirmation.
- **Reorder** an item (move up and down).
- **Filter** to all, to do, or done.
- **Turn on computer editing** (section 5), when they choose to. It is off otherwise.
- See how many are done, as "7 of 23".

## 2 - Data

An item:

| Field | Type | Notes |
| --- | --- | --- |
| `id` | integer | Starts at 1, goes up by one, **never reused**, even after a delete. The next id is kept in the file. |
| `text` | string | 1 to 60 characters, printable ASCII (same rule as the text field). |
| `done` | boolean | |

- **Capacity:** 200 items. The add action refuses with a message when full. 200 items at 60 characters is about 15 KB, which fits in RAM and in one save file.
- **Order:** the list's own order is the order of the file, which the person can change. New items go to the end.
- **Text is plain.** No formatting, no due dates, no notes in version 1.

## 3 - Storage

One file through `storage.save("list", text)`, which lands at `saves/<id>/list` ([lua-app-package.md](lua-app-package.md), section 5). The format is plain text, one line per item, so a person can read it on a computer and the Lua code can parse it with `string` functions:

```
v1 next=24
1|0|Learn to sail
2|1|See the northern lights
```

- Line 1: `v1`, then `next=` the next free id.
- Item lines: `id|done|text`. The text is last, and may not contain `|` or a newline, which the text field already forbids by being printable ASCII, so the `|` is **removed from the allowed set for this app**: an item cannot contain the `|` character. The keyboard is asked to leave it out with `exclude` (section 4), and the web page and the app's loader refuse it too.
- A file with an unknown version is not overwritten. The app shows "list is from a newer version" and does not save.
- **A damaged line is skipped, not fatal.** The app loads the lines it can read and tells the person how many it skipped, once.

### Saving

`storage.save` is atomic (temporary file, check, rename: [lua-app-package.md](lua-app-package.md), section 5), so a power cut leaves the old list or the new one. The app saves right after every change, not on exit, because the frame can lose power at any time. Writes are small and the card is not worn out by 200-line files at a few saves a minute, but the app must not save on every frame.

## 4 - Screens

| Screen | Content |
| --- | --- |
| **List** | The items, the filter, the count. The main screen. |
| **Item menu** | Opened by A on an item: Edit, Done or Undo, Move up, Move down, Delete. |
| **Keyboard** | The engine's keyboard overlay, asked for with `system.text_entry{ max = 60, exclude = "|", ... }` and answered in `on_text`. The app is paused while it is open. Starting text is the item's text when editing. |
| **Confirm delete** | "Delete this item?", with Yes and No, No selected first. |
| **Computer editing** | A row on the List screen, "Edit from a computer: Off". A on it turns it on and calls `system.web(true)`. While on, the row shows the frame's address and, on the home network, the code, and A on it turns it off with `system.web(false)`. |

Input, in the same terms as the launcher:

| Input | Action |
| --- | --- |
| Up and down | Move the selection. Held, it repeats. The list scrolls to follow. |
| A | Open the item menu. On the "Add" row at the end, open the keyboard. |
| B | Back from a menu or keyboard. On the list: leave the app is the engine's job, so B does nothing. |
| Tap on an item | Select it and open the item menu. |
| Tap on the checkbox | Toggle done directly, without the menu. |
| Swipe up or down on the list | Scroll. |
| Swipe left on an item | Delete (asks to confirm). |
| Swipe right on an item | Toggle done. |

Swipe left to delete always goes through the confirmation. A done item is not hidden, it is shown struck through or dimmed, unless the filter hides it.

## 5 - The web page

**It is off unless the person turns it on.** The app never calls `system.web(true)` by itself: not in `init()`, not at start-up, and not because of an earlier session. The choice is not saved, so every time the app starts the radio is off and no page is served. The person turns it on from the "Edit from a computer" row (section 4), and it ends when they turn it off or leave the app.

The app ships `web/index.html`. The engine's server passes each request to the app's `on_request(name, args)` ([lua-app-package.md](lua-app-package.md), section 3). The limits, escaping and the home network code are in [remote-text-entry.md](remote-text-entry.md), sections 4 and 5. The code stays the same until the person turns computer editing off, so a phone can keep editing.

| Request | `name` | Meaning |
| --- | --- | --- |
| `GET /app/list?from=N` | `list` | JSON: `{ "items": [ { "id": 1, "text": "...", "done": false }, ... ], "next": 51 }`. 50 items at most, `next` is absent at the end. |
| `POST /app/add` | `add` | `text`. Adds an item at the end. |
| `POST /app/edit` | `edit` | `id`, `text`. |
| `POST /app/done` | `done` | `id`, `done` (0 or 1). |
| `POST /app/delete` | `delete` | `id`. |

- **The app owns the list.** `on_request` applies a change with the same functions as the buttons and saves. There is one place that changes the list.
- **Texts are checked as on the keyboard:** 1 to 60 characters, printable ASCII, no `|`. A bad one returns 400.
- **Reorder** is left out of the page in version 1.
- **The page only works while computer editing is on, and the app is running and not paused.** On the menu, in the keyboard overlay or in another app the engine answers 503, and the page shows "open the bucket list on the frame" and tries again.
- **The list comes in pieces.** 200 items at about 90 bytes of JSON each is 18 KB, over the 4 KB body limit of `on_request`, so the page asks for 50 at a time with `from` until `next` is missing.
- **Both at once:** if the person edits on the frame while a page is open, the page sees the change on its next poll. Last change wins. Ids make sure that an edit or delete always hits the item it was meant for, even if the list was reordered meanwhile. An edit for an id that no longer exists gets 404. An edit that arrives while the keyboard is open waits (503, and the page retries), because the app is paused.

## 6 - What it needs from other libraries

| Needs | From | Status |
| --- | --- | --- |
| `storage.save` / `storage.load`, safe against power loss | storage library | Specified in [lua-app-package.md](lua-app-package.md), not built |
| The keyboard and text field | [keyboard.md](keyboard.md) | Spec only |
| The web server, `system.web`, `on_request` and `system.text_entry` | [remote-text-entry.md](remote-text-entry.md), [lua-app-package.md](lua-app-package.md) | Spec only |
| Touch events in Lua | touch library | C done, Lua binding not built |
| Canvas, fonts | display | Done in C, Lua binding not built |
| A confirm dialog | new, small | The launcher's banner code can be shared |

## 7 - Validation

- **List logic (host).** The functions that add, edit, toggle, delete, move, filter, parse and write are pure Lua, run in the simulator's Lupa. Tests: ids are never reused after a delete, the 200 limit, a `|` is refused, a text over 60 is refused, a round trip (write then parse equals the original), a skipped damaged line, an unknown version is not overwritten, move at the ends, a delete of an id that does not exist.
- **Web requests (host).** A table of `on_request` calls against the app: `list` in pieces (with `from` and `next`), each of the three changes, a stale id (404), a missing field, a `|` or a 61 character text (400), an unknown name (404). The 503 while paused is the engine's and is tested there.
- **Off by default (host).** After `init()`, no `system.web(true)` call has been made, and starting the app again after turning it on leaves it off. Turning it on and off calls `system.web(true)` then `system.web(false)`.
- **On the board.** With it off, the frame is not in the phone's Wi-Fi list (access point) and does not answer on the home network. Power-cycle in the middle of a rapid series of changes, and check the list loads. Fill to 200 and check the page's pieces. Edit from a phone while editing on the frame.

## 8 - Later: sync with a list service

Not part of version 1. Ids are never reused, so a later sync can map items to the service's own ids. It would add fields such as a change counter in a `v2` file. What it will need that is not specified yet:

- The Wi-Fi library in station mode, an HTTPS client, JSON, and the time (HTTPS checks certificate dates).
- A place to keep a token that apps cannot read.
- The choice of service. **Google Keep has no API for personal accounts**, only for company (Workspace) accounts, which is from memory and should be checked. The realistic options are Google Tasks (closest to Keep, with a sign-in method made for devices with no browser), Todoist (a token pasted once), or a small server of the person's own.
- A rule for conflicts. The simplest: the frame is the master and the service is a copy it pushes to, so there are no conflicts. Two-way sync needs a rule and a record of deletes.

## 9 - Not in this spec

Look and feel, categories or tags, due dates, notes, photos, sharing a list, several lists, undo, and any sync.

## 10 - Open points

1. **The 60 character limit** and the 200 item limit are guesses.
2. **`|` as a separator.** Cheap to parse, but it removes one character from the item text. Escaping would allow it, at a cost in the parser and the tests.
3. **Swipe left deleting.** Fast on a touch screen, and a mistaken swipe only opens the confirmation. It could instead open the item menu.
4. **Page needs the app open.** A phone page that works whenever the frame is awake would need the list to live in the engine, not in an app, which breaks the "apps are sandboxed" rule. Kept simple for now.
