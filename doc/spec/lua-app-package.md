# Spec: Lua app package

Status: draft. Nothing here is implemented. This file defines the format. How packages are hosted, downloaded and installed is in [../plans/game-packages.md](../plans/game-packages.md). The engine API is in [../plans/lua.md](../plans/lua.md).

An app is a folder of Lua and art files. It exists in three forms: source in the repo, a zip, and an installed folder on the SD card.

## 1 - Layouts

Source, under `apps/<id>/` in the repo:

```
apps/konpira/
  manifest.yaml      hand-written (section 2)
  main.lua           required
  *.lua              optional modules for require()
  web/index.html     optional page for a phone browser (section 3), at most 8 KB
  art/*.png          source art, never shipped
  assets/*.bin       PPF1 images built by scripts/build_assets.py (gitignored)
```

Package and installed folder (`games/<id>/` on the card). The zip holds the same files with no folder prefix, so its entries start at `manifest.yaml`:

```
manifest.yaml        the source file plus a files: list
main.lua
*.lua
web/index.html
assets/*.bin
```

- `<id>` is the folder name: lowercase letters, digits and `-`. It is the app's identity for the catalogue, the install folder and the save folder. The display `name` can change, the id cannot.
- No `art/` and no precompiled bytecode. Source only, so a package works across firmware builds.
- The zip is stored, not compressed (Python `ZIP_STORED`).

## 2 - manifest.yaml

One name, two stages. The author writes the source copy. The packager (`scripts/package_games.py`) writes the zip copy: the same fields plus `files`.

```yaml
name: Konpira
version: 3
api: 1
resolution: half
files:
  - main.lua 4210
  - assets/cup_0deg.bin 38412
```

| Key | Written by | Meaning |
| --- | --- | --- |
| `name` | author | Display name, 1 to 32 characters. |
| `version` | author | Integer, raised by hand on each change. |
| `api` | author | Engine API level the app was written against. The firmware refuses a higher level than it knows. |
| `resolution` | author | `half` (160x120, the default if absent) or `full` (320x240). The same value the app's `resolution` global would set, read by the launcher before the script runs ([../plans/display-modes.md](../plans/display-modes.md)). |
| `splash` | author | Optional. Path of a PPF1 image inside the package, shown on the app's card in the launcher ([main-menu.md](main-menu.md), section 3.1). Best size is 224x138, the selected card; other sizes are stretched. Without it the card is a flat colour with the name. |
| `files` | packager | One `- <path> <size in bytes>` entry per file in the package, except `manifest.yaml` itself. Used for the free-space check and to confirm the unzip. |

### The YAML subset

The Pico has no YAML library, so the device reads a strict subset. The Python side may use a real YAML library but must refuse anything outside the subset, so both sides accept the same files.

- Top level only. `key: value` lines, plus one list under `files:`.
- Values are plain scalars: integers, or text with no leading or trailing space and no quotes. Text containing `: ` or `#` is not allowed.
- List entries are `  - <path> <size>`, indented two spaces.
- `#` starts a comment only at the start of a line. Blank lines are ignored. LF line endings, UTF-8.
- Not supported: nesting, flow style (`{}` `[]`), quotes, multiline strings, anchors, tags, multiple documents.
- Unknown keys are ignored, so a newer packager can add fields without breaking an older frame.
- A file larger than 4 KB is refused.

## 3 - Entry-point contract

`main.lua` is loaded once and must define:

```lua
function init() end        -- once, after the engine has set up
function update(dt) end    -- once per frame, dt in milliseconds
function draw() end        -- after update, then the engine presents the canvas
```

Optional:

```lua
function quit() end        -- the user chose to leave the app
function suspend() end     -- just before the device goes to standby
function on_text(text) end -- the result of system.text_entry: a string, or nil if cancelled
function on_request(name, args) end  -- a request from the app's web page: return status, body (see below)
```

- The display resolution comes from `resolution` in the manifest. An app may also set the global `resolution = "half" | "full"` before `init()`; the manifest value wins if both are present.
- The Menu button belongs to the engine and never reaches the app, so `BTN.MENU` is not exposed.
- **Web page.** An app that wants a phone page puts it in `web/index.html` (plain HTML, at most 8 KB, no links to other hosts) and calls `system.web(true)`. While it is on, the engine keeps Wi-Fi up, serves that file at `/app/`, and passes each request to `/app/<name>` (a letters-and-digits name, at most 16 characters) to the app's `on_request(name, args)`. `args` is a table of strings from the query or form. The function returns a status number and a body string (at most 4 KB, JSON by convention). It is called between frames, never while the app is paused (menu, keyboard, standby): the engine answers 503 then. A missing `on_request`, or an error in it, gives 404 or 500. The engine turns the page off when the app ends. Limits, codes and escaping are in [remote-text-entry.md](remote-text-entry.md).
- Text comes from the engine's keyboard, `system.text_entry{...}`, in any resolution. The app is paused while it is open and gets the result in `on_text` ([../plans/display-modes.md](../plans/display-modes.md), section 4). Apps do not draw their own keyboard.
- The functions the app may call are the API in [../plans/lua.md](../plans/lua.md), section 5.

## 4 - Sandbox rules

- Libraries: base, table, string, math and coroutine only. No `io`, `os`, `debug`, `package` or `load*` of files.
- `require` and `assets.load` stay inside the app's own folder. Paths are relative, with no `..`, no absolute paths and no backslashes.
- The Lua heap has a fixed size. A script that exceeds it gets an "out of memory" error, not a crash.
- An instruction-count hook aborts a frame that runs too long.
- Files are written only through `storage.save` and `storage.load` (section 5).

## 5 - Save data

Saves live outside the app folder, as on consoles and RetroArch, so installing, updating and reinstalling never touch them.

```
saves/<id>/<name>
```

- `storage.save(name, text)` writes `saves/<id>/<name>`. `<id>` is supplied by the engine, never by the script.
- `name` is letters, digits, `_` and `-`, up to 32 characters. Anything else is an error.
- Writes are atomic: temporary file, check, rename.
- Deleting an app asks "also delete save data?". The default keeps the saves.
- The install swap in [../plans/game-packages.md](../plans/game-packages.md) never reads or writes `saves/`.

## 6 - Catalogue line

The catalogue file `index.txt` has one line per app, `key=value` pairs separated by spaces. It is not YAML because the device parses it a line at a time.

```
konpira 3 api=1 size=212004 sha256=9f2c...e1 url=https://github.com/<user>/<repo>/releases/download/store/konpira.zip
```

The fields are `<id> <version>`, then `api`, `size` (zip bytes), `sha256` (of the zip) and `url`. The full `url` is given so an app can live in another repo.

## 7 - Validation

One validation, written in Python in the packager and again in C in the installer, tested against the same files in `tests/package_vectors/`. A package is refused if any of these fail:

- `manifest.yaml` is in the subset and has `name`, `version`, `api` and, in the zip, `files`.
- `main.lua` exists and defines `init`, `update` and `draw`. (The packager checks this by loading the script. The device finds out when it runs it.)
- Every `files` entry exists with the stated size, and no file is missing from `files`.
- Every path obeys the rules in section 4. Zip entries that are compressed, have no size in the local header, or number more than 256 are refused.
- `api` is not higher than the firmware's.
- The total size is within the free space on the card and the size in the catalogue.

## 8 - Versioning

- `version` is an integer you raise by hand. The frame offers "update" when the catalogue version is higher than the installed one.
- `api` is an integer in the firmware. It goes up only when an engine function is removed or changes behaviour. Adding a function does not raise it.
