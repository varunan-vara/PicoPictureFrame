# Spec: main menu (launcher, quick menu, settings, debug app)

Status: draft. Nothing here is implemented. This file defines what the main menu is and does, not how it looks. Looks, layout, navigation and wording are left open on purpose (section 9) and will be designed separately. Open questions are collected in section 10.

Background: the menu is Lua, never C ([../plans/lua.md](../plans/lua.md), section 1). The global menu overlay and the boot flow are in [../plans/display-modes.md](../plans/display-modes.md), section 4. The app format is in [lua-app-package.md](lua-app-package.md). Input is in [../plans/input-library.md](../plans/input-library.md) and [../plans/touch-input.md](../plans/touch-input.md).

## 1 - Parts

| Part | What it is | Lives in |
| --- | --- | --- |
| **Supervisor** | Small C loop. Starts the launcher at boot, restarts it whenever an app ends, and latches the Menu button. The only non-Lua part. | `PicoFirmware/src/main.c` |
| **Launcher** | The root screen. Lists what can be run, opens settings. Always the first thing that runs. | `launcher.lua`, built into the firmware |
| **Quick menu** | Overlay opened by the Menu button from inside an app. Runs in its own Lua state while the app is paused. | `quickmenu.lua`, built into the firmware |
| **Settings** | Screens for core device behaviour, reached from the launcher. Built in, not an app. | `settings.lua`, built into the firmware |
| **Debug app** | One built-in app, always in the list, that shows the last input action. | `debug/main.lua`, built into the firmware |

"Built into the firmware" means the files are compiled into the flash image, so they work with no SD card, cannot be deleted, and cannot be replaced by a bad install.

## 2 - Boot and control flow

1. The supervisor sets up the hardware, starts core 1, and creates a Lua state for the launcher.
2. It loads `launcher.lua` from the SD card (`system/launcher/`, checked against its checksum list, with a backup copy as fallback, see [boot.md](boot.md)) and runs it with the same `init`, `update(dt)`, `draw` contract as any app. If the card or the launcher is missing or bad, the firmware shows a fault screen instead.
3. The launcher asks the supervisor to start an app by id. The supervisor closes the launcher state, creates a fresh state for the app, and runs it.
4. When the app ends, by leaving from the quick menu, by calling a quit function, or by an error, the supervisor closes its state and goes back to step 1.
5. The Menu button during an app pauses it and runs `quickmenu.lua` in a separate small state. Resume continues the app. Main menu runs the app's `quit()` if it has one, then goes to step 1.

The launcher is the root because it is where every path ends, not because it carries a flag. There is no way to start an app except through the launcher.

## 3 - Launcher

Required behaviour, with no layout implied:

- Lists the **Debug app** (section 6) and every installed app found on the card ([../plans/game-packages.md](../plans/game-packages.md), phase 1). The Debug app is present even with no card.
- The Debug app is the default selection the first time the launcher opens on a device with no other apps.
- Starts the selected app. An app whose `api` is higher than the firmware's is shown as unavailable and cannot be started.
- Opens Settings (section 5).
- Works with buttons and with touch. Neither is required to use the other.
- If the last app ended with an error, the launcher shows that it did, with the error text.

Not in scope here: the store, downloading, deleting apps and the power-off flow. They are launcher features added by their own plans.

### 3.1 - First design

The launcher's first layout, written in `PicoFirmware/src/launcher/launcher.lua` and run in the simulator with `simulator/luahost.py`. The spec above still only requires what the user must be able to do; this is how it is done for now.

**Screen (320x240).** A row of **app cards** and a **menu bar** under it.
- The selected card is large (224x138) in the middle. Its neighbours are 72% of that size, vertically centred on the same line, and peek in from the screen edges. With one app there are no neighbours.
- Each card shows the app's **splash image** (manifest key `splash`, [lua-app-package.md](lua-app-package.md) section 2), with rounded corners, or a flat colour when there is none. The **title** is large and left aligned in the bottom corner, as on a Windows Phone tile: scale 3, or 2 when the name is long, cut short with `..` if it still does not fit.
- The menu bar has three buttons. The two outer ones are placeholders drawn as line-only squares (planned: settings and about). The middle one is **round, in the accent colour, and overflows the bar** above and below. It starts the selected app.
- A **focus ring** shows what the stick will act on, and glides between targets. It is a rounded rectangle around the selected card, a circle around the middle button, or a rounded square around an outer button.

**Stick (digital directions).**

| Focus | Left / Right | Down | Up | A |
| --- | --- | --- | --- | --- |
| Cards | Previous / next app, repeats while held | Move to the bar, on the middle button | nothing | Start the selected app |
| Bar | Previous / next button | nothing | Back to the cards (B does the same) | Activate the button |

**Touch.** Swipe left or right over the cards to move through them. Tap the selected card to start it, a peeking card to select it, a bar button to activate it. A tap or swipe moves the focus ring to what was touched.

**Colours.** Every colour is a named entry of a theme file, `PicoFirmware/src/launcher/themes/*.lua`: Lua tables of RGB565 values, not YAML, because the device runs Lua and has no YAML parser. Names: surfaces (`background`, `card`, `bar`, `shadow`), highlights (`accent`, `focus_ring`, `accent_ink`), text (`text` and `text_shadow` on plain cards, `text_on_art` and `text_on_art_shadow` on splash images, `dim`) and messages (`toast`, `toast_text`, `status_error`). A key missing from the chosen theme falls back to `default-blue`. A new theme is a new file with the same keys, and a test checks that they match.

**Messages.** A banner at the top shows short messages, such as a failed launch. Start errors come back from `system.launch()`.

**Not done.** The settings and about buttons only show a "not built yet" banner. The chosen theme is a constant in the file, not yet a saved setting.

## 4 - Quick menu

Opened by the Menu button from inside any app, in either display mode.

Required entries:

- **Resume.** Closes the menu and continues the app.
- **Main menu.** Leaves the app and returns to the launcher.

Beyond those two, the entries are quick actions: things you want without leaving the app. Which actions are on the list is open (section 10, point 6). The quick menu does not hold its own copy of any setting. It reads and writes the same settings as section 5.

Behaviour that follows from the display-modes plan and is not repeated here: the app is paused, the game clock stops, the press that closes the menu is not passed to the app, and the menu opens even from a script stuck in a loop.

## 5 - Settings

Settings are for the core: behaviour of the device itself, not of an app. They are built in so that adding a core feature means adding one entry, not writing a screen.

### 5.1 - Settings are a table

`settings.lua` holds one table. The screen is generated from it, so a new setting needs no new screen code.

```lua
{
  key     = "brightness",     -- stored name; letters, digits, _ only
  label   = "Brightness",     -- shown text
  kind    = "range",          -- "range", "toggle" or "choice"
  min = 10, max = 100, step = 5,
  default = 80,
  apply   = function(v) display.set_brightness(v) end,  -- called on load and on every change
}
```

- `apply` is the only place a setting touches the engine. It calls a C function from the API (section 7).
- A change is applied at once, so the effect can be seen while adjusting, and saved when the setting is left.
- Settings are applied at boot, before the launcher is drawn, so the screen comes up at the saved brightness.
- A stored value outside `min..max`, or of the wrong kind, is replaced by the default.

### 5.2 - Settings in the first version

| Setting | Kind | Range | Default | Notes |
| --- | --- | --- | --- | --- |
| Brightness | range | 10 to 100 percent | 80 | Backlight on GP13 ([../Specification and Design.md](../Specification%20and%20Design.md), section 3.1). The floor is not 0 so the screen can never be set to black and become unusable (point 3). |

Everything else on the device that will want a setting later (volume, touch calibration, Wi-Fi, standby timeout, time zone) is added as a table entry when that feature exists. Nothing else is in the first version.

### 5.3 - Storage

Settings are stored as plain `key=value` lines, one per setting, in a single file. Where the file lives and how it survives a firmware update is open (point 2).

Apps cannot read or write settings. They go through the engine API only.

## 6 - Debug app

A built-in app, id `debug`, shown in the launcher like any other. It exists to show what the input interfaces report, and doubles as a check that the Lua input API works on the board.

What it does: when a button is pressed, the stick moves past its threshold, or the screen is tapped, swiped or long-pressed, it shows **the last action that happened**, replacing the previous one. It shows one action at a time.

An action is described by:

| Field | Buttons | Touch |
| --- | --- | --- |
| Source | button name (`A`, `B`, `JOY_SW`, `UP`, `DOWN`, `LEFT`, `RIGHT`) | `touch` |
| Kind | `pressed`, `released`, `held` | `tap`, `swipe left/right/up/down`, `long press` |
| Position | none | x, y where it ended, and start x, y for a swipe |
| Duration | time down, on release | finger-down to finger-up time |
| When | milliseconds since the app started | same |

Rules:

- It uses only the public Lua API, `input.*` and `touch.*`, with no engine access an ordinary app would not have. If it needs a function, an ordinary app gets that function too.
- For touch it reads the gesture queue (`touch.poll()`), so a quick tap between two frames is still shown. For buttons it reads `pressed`, `released` and `hold_started`.
- It leaves by the quick menu like any app. It never needs a button of its own to quit.
- Layout, fonts and colours are not specified.

Whether it also shows the stick position, raw touch values, a history, or the Menu button is open (points 4 and 5).

## 7 - API the menu needs

All new names are proposals. They follow the style of [../plans/lua.md](../plans/lua.md), section 5. Adding a function does not raise the API level.

| Call | Used by | Purpose |
| --- | --- | --- |
| `display.set_brightness(percent)` | settings | Sets backlight level, 0 to 100, clamped by the engine to the safe floor. |
| `system.apps()` | launcher | Returns the list of runnable apps: id, name, version, api, and whether it can be started. Includes built-in apps. |
| `system.launch(id)` | launcher | Asks the supervisor to start an app. Returns only on failure. |
| `system.quit_to_menu()` | quick menu | Runs the app's `quit()`, closes it, restarts the launcher. |
| `system.last_error()` | launcher | Text of the error that ended the last app, or nothing. |
| `settings.load()` and `settings.save(table)` | settings | Read and write the settings file (section 5.3). |
| `time.ms()` | all | Already planned. |
| `time.clock()` | launcher | Local hour and minute (0 to 23, 0 to 59), or nothing if the clock has not been set. The source of the time (network, or a setting) is not specified yet. |
| `system.wifi()` | launcher | `true` when joined to a Wi-Fi network (home mode) with an address, otherwise `false`. |

The menu states may use more than apps do. The sandbox rules in [lua-app-package.md](lua-app-package.md), section 4, still apply to the menu states, except that `system.*` and `settings.*` exist there and in no app.

## 8 - Resources

- The launcher and the quick menu are separate Lua states with their own heaps, apart from the app's. Sizes to be measured (point 8).
- The launcher runs in the same display mode as the supervisor can give it with the most RAM free. The launcher is the only thing running at that time, so it can use full resolution.
- The quick menu draws into the 150 KB menu canvas from the display-modes plan.
- The launcher state is closed before an app starts, so its heap is free for the app.

## 8a - Developing the menu on the laptop

The menu is developed in the pygame and Lupa simulator ([../plans/lua.md](../plans/lua.md), section 6), not in a browser or HTML. This is the only host for UI work.

- The simulator loads the same `launcher.lua`, `quickmenu.lua`, `settings.lua` and `debug/main.lua` that go into the firmware. There are no desktop-only copies.
- **Hot reload:** saving any of those files reloads it with the window kept open. The launcher keeps its selected item across a reload where it can.
- **`system.*`, `settings.*` and `display.set_brightness`** are implemented in Python in the simulator. `system.apps()` lists the built-in Debug app plus the folders in `apps/`. `system.launch` swaps the running Lua state, as the supervisor does on the Pico. `display.set_brightness` dims the window, so the setting is visible.
- **Quick menu:** Esc is the Menu button ([../plans/input-library.md](../plans/input-library.md), section 4), and opens `quickmenu.lua` over the running app as on the board.
- **Input:** keyboard for the buttons and stick, mouse for touch ([../plans/touch-input.md](../plans/touch-input.md)).
- **Settings file:** the simulator keeps it in a local folder, not in the repo.
- **Hardware has stand-ins, not simulations** ([../plans/lua.md](../plans/lua.md), section 6): the radio, the SD card driver and the backlight are not simulated. `display.set_brightness` dims the window, and `system.*` calls for Wi-Fi and the hotspot answer from small scripted fakes.
- **Not shown by the simulator:** speed, heap use, the Pico's fonts if they differ from the desktop's, and touch accuracy. Check those on the board.

## 9 - Not specified

Left open for separate design work: look and feel, colours, fonts, icons, animation, layout, menu order, how items are navigated and selected, how settings are adjusted, wording, and sound.

The spec constrains only what the user must be able to do, not how. The one exception is that the menu must be usable with buttons alone and with touch alone.

## 10 - Open points

1. **Supervisor recovery screen.** If `launcher.lua` fails to load or throws on every start, the supervisor has nothing to run. Options: reboot loop, a minimal C-drawn screen saying so (the one place the "UI is never C" rule would bend), or a second, smaller built-in Lua fallback. Which?
2. **Where settings are saved.** The SD card (`settings.txt`) is simple but absent without a card. A flash sector in the Pico is always there but wears out and needs care across firmware updates. Which, or both with the card taking priority?
3. **Brightness floor and curve.** The lowest allowed value (10 percent is a guess), and whether the percentages are linear in duty cycle or corrected so the steps look even to the eye. Needs trying on the real panel. Also: does the backlight pin accept PWM at a frequency without visible flicker or audible whine?
4. **Menu button in the Debug app.** The Menu button never reaches apps. The Debug app is built in, so it could be the one exception to show it, which would make it more useful for hardware testing. But the Menu button must keep opening the quick menu, so it could only show it as an extra line before opening. Yes or no?
5. **Debug app scope.** Last action only, or also a short history, the live stick position, and raw touch values and pressure? "Last action only" is the minimum asked for.
6. **Quick actions.** Which actions go in the quick menu beyond Resume and Main menu? Brightness is the obvious one. Others to decide: volume, mute, power off, screenshot. Each needs an API entry in section 7.
7. **Settings from the Menu button.** The input spec says holding Menu could open settings. Hold Menu would then be: open quick menu on press, jump to Settings on hold, or force quit as in display-modes open question 4. Only one can win. Which?
8. **Heap budgets.** How many KB each of the launcher and quick menu states get. Needs a measurement with the Lua build and the full-res canvases together ([../plans/display-modes.md](../plans/display-modes.md), section 2).
9. **Coordinate space.** The launcher and quick menu are most naturally full resolution (screen space), so touch positions match pixels. The Debug app inherits a display mode: full (screen space) is proposed, so the numbers it prints match the panel. Confirm?
10. **Settings and apps.** Should an app be able to read a setting (brightness, volume) without changing it? Not in the first version, but it would change the API.
11. **Brightness and the quick menu overlay.** The overlay dims a copy of the last frame. Should it also change the backlight itself while open, or leave the setting alone?
12. **Built-in apps beyond Debug.** The `debug/` folder inside the firmware is a pattern for more. Is it limited to the Debug app, or should the firmware be able to carry other built-in apps later (a clock, a photo viewer)?
13. **Build step for embedding.** `.lua` files compiled into flash need a CMake step that turns them into byte arrays. The plan has no such step yet.

## 11 - Validation

- **Settings table check (host).** A Python test loads `settings.lua` with Lupa and fails if a key repeats, a default is outside its range, a `kind` is unknown, or `apply` is missing.
- **Settings file check (host).** Vector files in `tests/` with good and bad `settings.txt` contents: out-of-range, wrong kind, unknown key (ignored), empty file (all defaults).
- **Launcher in the simulator.** The same `launcher.lua` runs in the simulator with the Python `system.apps()` from section 8a, so the list and launch flow can be exercised without a board.
- **Debug app against input vectors.** The existing `tests/input_vectors/` files drive `input.*`, and the app's last-action text is compared with the expected value for each. Touch vectors are added alongside the touch library's.
- **On the board.** Brightness changes visibly and survives a power cycle. A tap shorter than a frame is still shown by the Debug app. The quick menu opens from an app stuck in an infinite loop.
