# Spec: logs app

Status: quick draft. Nothing here is implemented.

## 1 - Purpose

When something goes wrong on a handheld with no serial cable (an app crashed, the card was pulled, the board reset itself), the only record is on the device. The logs app shows that record: a list with one line per log entry, and a detail view that shows the whole entry when you select one. It is an app like the debug app ([main-menu.md](main-menu.md), section 6): Lua, public API only, listed in the launcher, left by the quick menu.

It needs a log to read, so this spec also defines the log (sections 2 to 4).

## 2 - A log entry

| Field | Meaning |
| --- | --- |
| `seq` | Number that rises by one for every entry, kept across restarts. Orders the entries |
| `boot` | How many times the board has started, at the time of the entry. Entries from the same run share it |
| `ms` | Milliseconds since that start |
| `level` | `error`, `warn` or `info` |
| `source` | Where it came from: `boot`, `sd`, `watchdog`, `launcher`, `app:<id>`, `system` |
| `text` | The message. May have several lines (a Lua error with its traceback). At most 1024 characters, cut with `...` after that |

There is no clock on the board, so time is shown as "boot 12, +3 m 42 s". If a clock is ever added, a wall time can be a new field.

### On the card

`system/logs/log.txt`, one entry per line, tab-separated: `seq`, `boot`, `ms`, `level`, `source`, `text`. In the text, a newline is written as `\n`, a tab as `\t`, a backslash as `\\`, so one line is always one entry. When `log.txt` reaches 64 KB it is renamed to `log.old.txt` (replacing the old one) and a new file starts, so the log never holds more than about 128 KB. A line that does not parse is skipped, not an error, so a power cut in the middle of a write costs one entry.

### In memory

The firmware keeps the last 32 entries in RAM. They are written to the card in batches (when the card is idle, every few seconds, and at once for an error), never from inside a frame or while the screen is being sent. Entries made before the card is mounted, such as "no card", wait in RAM until it is. If the board resets first, they are lost, which is the one gap in the record (open point 2).

## 3 - What gets logged

| Source | Level | When |
| --- | --- | --- |
| `boot` | error | Every fault from [boot.md](boot.md), section 4, with its detail line |
| `boot` | info | Which launcher started (primary or backup), and the failed-start count if not 0 |
| `watchdog` | error | A start that follows a watchdog reset, with the reset count |
| `sd` | warn | Mount failed, card removed or a read error while running |
| `launcher`, `app:<id>` | error | A Lua error, running out of memory, or taking too long, with the traceback |
| `app:<id>` | any | The app's own `log.*` calls (section 4) |
| `system` | warn | The Lua heap above 90 percent of its cap, entries dropped (section 6) |

## 4 - Lua API

For every app:

```lua
log.info("level 3 loaded")
log.warn("save file is old, using defaults")
log.error("could not open " .. name)
```

- The source is set by the engine to `app:<id>`. An app cannot choose it.
- At most 10 entries a second per app. Over that they are dropped, and one `system` warning says how many.
- An app can write but not read. It cannot see the log of another app or of the system.

Only for the logs app and the launcher (the same rule as `system.*`, [lua-app-package.md](lua-app-package.md), section 4):

```lua
log.count()          -- how many entries are available
log.get(i)           -- entry i, 1 is the newest. Returns a table: seq, boot, ms, level, source, text
log.clear()          -- empties both files (the app asks first)
```

`log.get` reads from the RAM list and the files on demand, so the app holds only the entries it is showing, not the whole log. The launcher uses `log.count` and `log.get(1)` for the banner "The last app ended with an error" with a pointer to the logs app.

## 5 - The screen

### List

One line per entry, newest first, in the launcher's theme:

```
 ! boot 12  +0:03   boot      Card not readable
 ! boot 12  +0:41   app:snake Lua error: snake.lua:88: attempt to...
 i boot 11  +2:10   boot      Running system/launcher
```

- A level mark at the left (a letter or a coloured dot: red `!` for error, amber for warn, dim `i` for info), then boot and time, the source, and the **first line** of the text, cut with `..` to fit. Never wrapped.
- About 9 lines fit under a title bar. Font and exact layout follow the launcher's (the "8" or Inter 16 fonts), not specified here.
- The selected line is shown with the launcher's selector style.
- The title bar says the filter and the position, for example `Errors  3 of 27`.

Controls (the same words as the launcher):

| Input | Does |
| --- | --- |
| Up, Down (hold repeats) | Move the selection |
| Left, Right | Page up, page down |
| A, or tap a line | Open the entry |
| Stick press | Cycle the filter: All, Warnings and errors, Errors |
| Swipe up, swipe down | Scroll |
| B | Nothing in the list. Leaving the app is the quick menu's job, as in every app |

### Detail

The whole entry on one screen:

- A header with the level, the source, and "boot 12, +0:41".
- The full text, wrapped at the screen width in a monospaced font (the 5x7 font at scale 1 gives 53 columns), so tracebacks and file paths line up. Lines are never cut. A text that does not fit scrolls.

| Input | Does |
| --- | --- |
| Up, Down, swipe | Scroll the text |
| Left, Right | Previous or next entry in the list's order |
| B, or tap the header | Back to the list, with the same line selected |

An empty log shows "No log entries" in the middle of the screen.

## 6 - Limits and safety

- Logging must never stop the device: no call waits for the card, and a failed write drops the entries and counts them (one `system` warning later says how many).
- The log is not a security record. Anyone with the card can read and edit it.
- Texts can contain file names and Lua error text, nothing else. The firmware never logs input or settings values.
- The card has one writer (core 1). Logging from Lua posts an entry to a queue and returns.

## 7 - Simulator

The same `logs.lua` runs on the laptop. The simulator keeps the log in `sdcard-sim/system/logs/` with the same format, and `log.*` writes there, so the app can be developed with real entries by running a launcher or an app that fails on purpose.

## 8 - Validation

| What | Check |
| --- | --- |
| Line format | Round trip of text with newlines, tabs, backslashes and non-ASCII characters. A damaged line is skipped |
| Rotation | At 64 KB `log.txt` becomes `log.old.txt`, and `log.get` still returns the entries from both in order |
| Limits | A text over 1024 characters is cut. 11 entries in one second from one app: 10 kept, one warning |
| Order | `log.get(1)` is the highest `seq`, also across a restart (the number continues) |
| List | Lines are one line long, cut to the width, newest first. The filter shows only the chosen levels and the count in the title is right |
| Detail | The whole text of a multi-line entry is reachable by scrolling. Back returns to the same selected line. Left and Right step through the entries |
| Empty and large | An empty log shows the message. A log of 2000 entries opens at once and uses no more memory than 20 entries (the app asks for what it shows) |
| Sandbox | An ordinary app calling `log.get` gets an error |

## 9 - Open points

1. **Where the app lives.** On the card with the launcher (`system/apps/logs/`, with its own checksum list) is the simple answer. Then the logs app is itself unavailable when the card is.
2. **Resets lose the RAM entries.** Keeping the RAM list in memory that survives a watchdog reset (the scratch registers hold only 16 bytes, so a reserved RAM block with a checksum) would keep the "no card" entries. Costs a custom linker section.
3. **Clearing.** Is `log.clear()` needed, or is deleting the file on a computer enough? A clear button in an app that the user opens by accident is a risk.
4. **Log level setting.** Whether `info` entries are kept at all, to save card writes, is for the settings screen.
5. **Showing the log on the fault screen.** The fault screen is C and the app is on the card, so on a bad card the log is out of reach anyway. The last few entries could be printed on the fault screen too.

## 10 - Work list

- [ ] Log core in C: RAM ring, line format, batching writes, rotation, rate limit, with a host test
- [ ] `log.*` Lua bindings, with the sandbox rule
- [ ] Log the events in section 3 (`boot.c`, `lua_host.c`, `storage.c`, `supervisor.c`)
- [ ] The simulator's log files and bindings
- [ ] `logs.lua`: list, filter, detail, scrolling, touch
- [ ] Launcher banner and a card for the app
- [ ] `tests/test_logs.py` (format and the app in the simulator) and the C host test
