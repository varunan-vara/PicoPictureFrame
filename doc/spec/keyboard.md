# Spec: keyboard and text field

Status: draft. Nothing here is implemented. This file defines what the on-screen keyboard does and how an app uses it. It runs in the engine, as an overlay ([../plans/display-modes.md](../plans/display-modes.md), section 4), so apps of either resolution use it. It does not define how it looks: layout, key size styling, colours and animation are left for separate design work (section 9). Open questions are in section 10.

The keyboard lets a person type a short text into the device with the joystick, with the touchscreen, or with both. The same text can also arrive from a phone or computer through the frame's web page ([remote-text-entry.md](remote-text-entry.md)). Apps do not care which one was used.

Background: it is Lua, like the launcher ([../plans/lua.md](../plans/lua.md), section 1). Input comes from [../plans/input-library.md](../plans/input-library.md) and [../plans/touch-input.md](../plans/touch-input.md). The first user is the bucket list ([bucket-list.md](bucket-list.md)). Wi-Fi setup will be the second.

## 1 - Parts

| Part | What it is | File |
| --- | --- | --- |
| **Text field** | A string with a maximum length, a cursor and edit operations. No input, no drawing. | `textfield.lua` |
| **Keyboard** | A screen of keys that edits a text field and reports when it is done. | `keyboard.lua`, in the engine's menu Lua state |
| **Text entry call** | What an app calls: `system.text_entry{...}`. The engine pauses the app, runs the keyboard, offers the web page as well ([remote-text-entry.md](remote-text-entry.md)) and returns the first result to `on_text`. | engine, C |

Apps never create a keyboard or draw one. The keyboard is an overlay like the global menu.

## 2 - Text field

```lua
local tf = textfield.new{ max = 60, text = "" }   -- max: 1..128 characters
tf:insert("a")      -- adds at the cursor. Ignored, and returns false, if the field is full or the character is not allowed
tf:backspace()      -- removes the character before the cursor. Does nothing on an empty field
tf:move(-1)         -- cursor left or right by one, stopping at the ends
tf:clear()
tf.text   tf.cursor   tf.max   tf:full()
```

- **Characters:** printable ASCII only, codes 32 to 126. That is what the firmware fonts hold. Other characters are refused by `insert`, and by the web server before they reach it, from the same shared vector file ([remote-text-entry.md](remote-text-entry.md), section 7).
- **Length:** counted in characters, which is the same as bytes here. `max` above 128 is an error. A text longer than `max` handed in as `text` is cut to `max`.
- **No newlines or tabs.** A field is one line.
- **Pure logic.** No Pico or canvas calls, so it runs the same in the simulator and in tests.

## 3 - Keyboard

An app asks for text and gets the answer later:

```lua
system.text_entry{
    title   = "New item",       -- shown above the keys
    max     = 60,               -- 1..128
    text    = "",               -- starting text, may be edited
    charset = "text",           -- "text", "digits" or "password" (see 3.4)
    exclude = "",               -- characters to leave out, for example "|"
    mode    = "full",           -- "full" (default) or "popup", see section 4
}                               -- returns true if recorded, false if one is already open

function on_text(text) end      -- once: the string, or nil if cancelled
```

The app is paused while the keyboard is open: no `update`, no `draw`, no input. The keyboard code itself, `keyboard.new{...}` with `update(dt)` and `draw()`, runs in the menu Lua state and is not part of any app. The pause, the resume, the Menu button (which cancels) and the touch scale are in [../plans/display-modes.md](../plans/display-modes.md), section 4.

### 3.1 - Pages and keys

- Pages: lower case, upper case, digits, and symbols. `digits` charset has only the digits page.
- Special keys: **Shift** (next page of letters), **123** (digits and symbols), **Space**, **Backspace**, **Done**, **Cancel**. Done and Cancel are always reachable on screen.
- Upper case applies to one letter and then returns to lower case, unless Shift is held down or double tapped. Which one is a look-and-feel choice (section 9).
- Done on an empty field is allowed. An app that wants a non-empty result checks the text it gets in `on_text`.

### 3.2 - Joystick and buttons

| Input | Action |
| --- | --- |
| Stick or direction | Moves the highlight across the keys. A held direction repeats. It wraps at the edges. |
| A | Types the highlighted key, or does the special key's action. |
| B | Backspace. Held, it repeats. |
| Stick switch (`JOY_SW`) | Next page. |
| Menu | Cancels the keyboard (`on_text(nil)`) and does not open the menu. A second press opens it ([../plans/display-modes.md](../plans/display-modes.md), section 4). |

### 3.3 - Touch

Touch uses the gesture queue from [../plans/touch-input.md](../plans/touch-input.md), in panel coordinates (320x240), whatever the app's resolution.

| Gesture | Action |
| --- | --- |
| Tap on a key | Types it. Selects it too, so the highlight follows the finger. |
| Long press on a letter key | Types its other form (upper case for a lower case key and the other way round). Fires once, while the finger is down. |
| Swipe left | Backspace. |
| Swipe right | Space. |
| Tap on the text area | Moves the cursor to the nearest character. |

- **Hit size.** Every key is at least 28 by 28 pixels at full resolution, because the panel is resistive and a fingertip is not exact. The 28 is a starting value to check on the panel.
- **Both inputs together.** They edit the same text field and highlight. The highlight is hidden after a touch until the stick or a button is used again.
- **Swipes only count when they start on the keys.** A swipe that starts on the title or the text area is ignored, so a stray flick does not delete text.

### 3.4 - Character sets

- `text`: letters, digits, space and the printable symbols.
- `digits`: `0` to `9`.
- `password`: the same keys as `text`. The typed characters are shown as `*` after a short delay, except the last one. The result is still the plain string.
- `exclude` removes keys from the layout and is also enforced by the text field, so the web page refuses them too. A starting `text` with characters outside the set, or in `exclude`, is cut at the first one.

### 3.5 - Remote entry

There is no key for it. When the web page is available ([remote-text-entry.md](remote-text-entry.md)), the engine offers it with the keyboard, and the overlay shows the address and code. An answer from the page replaces the field and ends the keyboard as done. A `password` request is not offered on the page in home network mode.

## 4 - Modes and resolution

The keyboard always draws at 320x240 panel pixels, so keys can be 28 px or more, whatever the app's resolution. It never changes the app's resolution.

| `mode` | Covers | Apps |
| --- | --- | --- |
| `"full"` | The whole screen. The default. | Half and full resolution apps |
| `"popup"` | The bottom half, 320x120 panel pixels. The top half keeps the app's last frame. | Full resolution apps. For a half resolution app it is shown as `"full"`. |

The popup has less room, so its layout is more compact. It must still meet the 28 px key rule, and keep Done and Cancel reachable. The design pass may find that four rows of keys do not fit in 120 px at 28 px each (4 x 28 = 112, with no space for the text line). If so the popup becomes the full layout with the title and text line drawn in the top half, over the app's frame, or it is dropped from the spec. That is open point 1.

## 5 - What it needs from other libraries

| Needs | From | Status |
| --- | --- | --- |
| `input.*` and `BTN`, as seen by the menu state | input library | Done in C, Lua binding not built |
| `touch.poll()` and the gesture constants | touch library | Logic and driver done, Lua binding not built |
| `canvas.fill_rect`, `canvas.text`, `canvas.text_size` | canvas | Done in C, Lua binding not built |
| A focus helper that turns stick, buttons and touch into move, select and back | new, in section 6 | Not written |

## 6 - Focus helper

A small Lua module, `focus.lua`, used by the keyboard first and by the bucket list and dialogs after it. It exists so that no screen handles the stick and the touchscreen separately.

- It is given a grid or list of targets, each a rectangle with an id.
- It tracks which target is highlighted and moves it when a direction repeats (160 ms, the launcher's value).
- It reports `select` (A or a tap on the target), `back` (B), and `swipe`, each with the target id.
- A tap on a target both highlights and selects it.

Whether this is one module or stays inside each screen is open (section 10, point 4).

## 7 - Validation

- **Text field (host).** A Lupa test per rule: insert at the limit is refused, backspace on an empty field does nothing, a character outside 32 to 126 is refused, `text` longer than `max` is cut, the cursor never leaves `0..#text`.
- **Keyboard (host).** Vector files in `tests/keyboard_vectors/`, like the input and touch vectors: a list of input events (stick moves, A, B, taps at positions, long press, swipes) and the expected text and state after each. Cases: typing a word with the stick, the same word by touch, mixing both, shift for one letter, the length limit, backspace by B and by swipe, a swipe that starts off the keys, cancel and done.
- **On the board.** A tap shorter than a frame still types its key. Typing a 60 character item works with the stick alone and with touch alone.

## 8 - Not in this spec

Hardware USB keyboards, other languages and accented characters (the fonts are ASCII), emoji, predictive text, and copy and paste.

## 9 - Not specified

Left for the design pass: the key layout and row lengths, key size and spacing, colours, fonts, the highlight style, animation, the cursor and the password dots, and sound.

The spec constrains only what the person can do, and the minimum key size in 3.3. The keyboard must be usable with the stick alone and with touch alone.

## 10 - Open points

1. **Does a popup fit.** Section 4. Decide after the layout design. The full screen mode is not affected.
2. **Maximum length.** 128 is a guess. The web page and the text field have to agree on it.
3. **Upper case behaviour.** One letter, a sticky shift, or both with a double tap.
4. **One focus module or none.** The first version can keep the logic inside `keyboard.lua`. It becomes `focus.lua` when a second screen needs it.
5. **Cancel by B.** B is backspace. A long B press to cancel would be quick but easy to hit by mistake while deleting.
6. **Cursor.** Whether the stick or touch can move the cursor inside the text at all in the first version, or only append and backspace.
