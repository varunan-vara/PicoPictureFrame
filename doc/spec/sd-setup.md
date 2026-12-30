# Spec: importing and exporting settings with the SD card

Status: draft. Nothing here is implemented. This file defines a `setup/` folder on the SD card and two actions in the settings menu: **import** reads it and does what it says (Wi-Fi, settings, apps to download), and **export** writes the frame's current settings into one. It is one way to set up Wi-Fi, not the only one (section 1.1). It saves typing a Wi-Fi password with the joystick, and it works with no phone and no access-point page. Open questions are collected in section 9.

It builds on [boot.md](boot.md) (card layout), [main-menu.md](main-menu.md) (the settings table and the settings screens), [../plans/game-packages.md](../plans/game-packages.md) (the catalogue and the install flow) and [remote-text-entry.md](remote-text-entry.md) (the other way to enter Wi-Fi details, which stays as it is). What it did is recorded in the logs app (`logs`, spec not written yet; section 6).

## 1 - Idea

A person who owns the frame can set it up from a computer by copying a folder onto the card, and can copy a working setup from one frame to another. Nothing else is needed: no pairing, no app, no network to join first.

Two rules shape everything below:

- **The frame never reads `setup/` by itself.** Nothing in it is opened, parsed or acted on at boot or when a card is inserted. It is read only when the person chooses an import in the settings menu. A card with a `setup/` folder on an unrelated frame does nothing.
- **Wi-Fi details live on the device, never on the card.** Import copies them into the device's own storage and then removes them from the card. The card is only a way to carry them in.

### 1.1 - Other ways to set up Wi-Fi

The card is optional. The same saved network (section 5) can be set directly on the device, from the Wi-Fi entry in the settings menu, in any of these ways:

| Way | How | Needs |
| --- | --- | --- |
| **On the device** | The frame scans, shows the networks it finds, the person picks one and types the password on the on-screen keyboard (`charset = "password"`, [keyboard.md](keyboard.md), section 3.4). A hidden network is entered by typing its name too. | The Wi-Fi library with scanning, and the keyboard |
| **From a phone or laptop** | The frame runs its own access point and serves a page for the name and password ([remote-text-entry.md](remote-text-entry.md), section 3). | The access-point page and DHCP server |
| **From the SD card** | Import Wi-Fi (section 3). | This spec |

All three end in the same place, the saved network on the device, and none depends on another. A frame with no card and no phone can still be set up with the joystick or touch alone. Forgetting the saved network is also an action in the same menu entry, and it wipes the details from the device's storage.

## 2 - The folder

At the card root, next to `system/` and `games/` ([boot.md](boot.md), section 2):

```
setup/
  wifi.txt        the home network
  settings.txt    device settings
  apps.txt        apps to download (import) or installed apps (export)
```

All three files are optional. Every file is plain text, UTF-8, one entry per line, and both LF and CRLF line endings are accepted (laptops write CRLF). A leading byte-order mark is ignored. A file larger than 4 KB is refused.

A line that starts with `#` is a comment. Blank lines are ignored. Otherwise the format is the one `settings.txt` already uses ([main-menu.md](main-menu.md), section 5.3): `key=value`, one per line.

### 2.1 - wifi.txt

```
ssid=HomeNetwork
password=correct horse battery
hidden=0
```

| Key | Meaning |
| --- | --- |
| `ssid` | Network name. 1 to 32 bytes. Required. |
| `password` | 8 to 63 printable ASCII characters (WPA2). Empty or missing means an open network. |
| `hidden` | `1` if the network does not broadcast its name. Default `0`. |
| `country` | Two capital letters, for the radio's legal channels. See section 9, point 5. |

A value is everything after the first `=` up to the end of the line, with only the line ending removed. Nothing is trimmed and there are no quotes, so a password may contain spaces, `#` and `=`. A `#` starts a comment only at the start of a line.

### 2.2 - settings.txt

The same keys as the device's settings table ([main-menu.md](main-menu.md), section 5.1), and the same checks: a value outside its range or of the wrong kind is replaced by the default and reported. A key that is not in the table is ignored and reported. There is no separate list of "setup settings", so adding a setting to the table makes it importable and exportable at once.

```
brightness=60
```

Other details this file is meant to carry, once their settings exist: the saved theme, the time zone, the catalogue base URL ([../plans/game-packages.md](../plans/game-packages.md), section 3) and a device name.

### 2.3 - apps.txt

One app id per line ([lua-app-package.md](lua-app-package.md), section 1: lowercase letters, digits and `-`).

```
# games for the living room
konpira
papa-pizza
```

On import, the apps come from the catalogue the frame is set to use. The newest version listed there is installed. There is no URL and no version on a line: where an app comes from is decided by the catalogue setting, not by the card (section 6). On export, the file lists the ids of the apps installed in `games/`.

## 3 - The settings menu actions

The settings screen has an SD card group with import and export actions. Which entries it has and how they look is left to the interface design. The spec requires that a person can do each of these on its own:

| Action | What it does |
| --- | --- |
| **Import Wi-Fi** | Reads `wifi.txt`, saves the network on the device, and joins it. This is "connect to the internet from `wifi.txt`". Setting Wi-Fi on the device or from a phone (section 1.1) is separate and does not use the card. |
| **Import settings** | Reads `settings.txt` and applies it. |
| **Import apps** | Reads `apps.txt` and downloads what it lists. Needs a saved Wi-Fi network. |
| **Import everything** | The three above, in this order. |
| **Export** | Writes `settings.txt`, `wifi.txt` and `apps.txt` from the device's current state into `setup/`, so the folder can be imported on another frame. |

There is no factory reset. Importing a folder is how a frame is brought back to a known setup.

An action that needs a file that is not there says so and does nothing else. Import and export are run by the settings screen, which is Lua, so they need the launcher to be working. The file work, the join and the downloads are done by the engine in C.

## 4 - Import

For each file imported, in this order (Wi-Fi, settings, apps). A problem in one is reported and the next still runs.

1. **Read and check the file.** Bad lines are skipped and counted, never fatal.
2. **Settings.** Each valid line goes through its entry's `apply` function and is saved, as if it had been changed in the settings screen.
3. **Wi-Fi.** The name and password are saved on the device (section 5). Then the frame tries to join. `wifi.txt` is wiped as soon as the details are saved, whether or not the join works (section 5). A wrong password is fixed by importing a corrected file, by typing it on the device, or from a phone in access point mode (section 1.1).
4. **Apps.** The frame joins the saved network, fetches the catalogue, and for each id runs the install flow of [../plans/game-packages.md](../plans/game-packages.md), section 4: check room, download, verify the hash, write to `.tmp-<id>`, swap. An app that is already installed at the catalogue's version, or newer, is skipped. An app that fails is reported and the rest carry on. A failure never touches an app that is already installed.
5. **Clean up.** Each file that was imported is deleted, and the `setup/` folder when it is empty.
6. **Report.** The screen shows what was done and what failed, with a short reason for each failure. The same, with no secrets, goes to the logs app.

An import never writes outside `setup/`, `games/` (through the install flow) and the device's own storage. It never reads or changes `saves/`.

The long steps (joining, downloading) run as an engine task that the Lua screen polls each frame, so the screen stays alive and can be cancelled. If the person cancels, or power is lost, the import stops where it is and the files not yet imported stay on the card.

### Running it twice is safe

Every step can be repeated: settings are set to the same values, Wi-Fi is saved again, an installed app is skipped. So a power cut at any point only costs time. One case needs care: if power was lost after `wifi.txt` was overwritten but before it was deleted, the file holds only zeros. A file with no valid `ssid` is treated as "no Wi-Fi in this file", not as an error, and the Wi-Fi saved earlier is kept.

## 5 - Wi-Fi on the device, and deleting from the card

**Storage.** The saved network (name, password, `hidden`, `country`) is kept in the device's own storage, in the Pico's flash, apart from the SD card, whichever way it was entered (section 1.1). Which sector, and how it survives a firmware update, is open (section 9, point 1). The web server and every app never read the password back ([remote-text-entry.md](remote-text-entry.md), section 5), and the settings screen shows the network name only.

**Deleting.** Files are deleted in this order: `wifi.txt` first, then the others, then the folder.

- **`wifi.txt` is overwritten with zeros, then deleted.** Deleting a file on FAT only removes its directory entry. Overwriting first means the password is no longer in the file's clusters.
- **This is not a guarantee.** An SD card's own controller may keep an older copy of a block it has remapped for wear levelling, and the firmware cannot reach it. Treat the card as holding the password for as long as the card exists. Do not use a password that matters elsewhere, and reformat or destroy a card before it is sold or thrown away.
- Everything else in the folder is deleted but not overwritten, as it holds nothing secret.
- If a delete fails (a read-only card, a card pulled out), the failure is reported and the file stays, so a later import finishes the job. A failed delete of `wifi.txt` is shown prominently, since a password may still be on the card.

**Export** does the opposite and is therefore the risky action: it writes the saved password to the card in plain text. It asks for confirmation first, says that the file stays on the card until it is imported or deleted, and never writes over an existing file without asking (section 9, point 3).

## 6 - Safety and the log

- **Nothing happens by itself.** Because import is a menu action, a card handed to the frame, or left in it, cannot change its Wi-Fi or settings or install apps. There is no "apply the setup folder?" prompt to get wrong.
- **The card can already run code.** [boot.md](boot.md), section 5, says that anyone who can write to the card can run Lua on the frame. Import adds no new power: it can set the settings the settings screen can, and install what the catalogue lists.
- **No URLs on a line.** `apps.txt` takes ids, not addresses. The one setting that changes where apps come from, the catalogue base URL, goes through `settings.txt` like any setting, and the frame shows its usual warning for any source other than the default ([../plans/game-packages.md](../plans/game-packages.md), section 5).
- **Downloads are checked.** Hash, size, path and zip-entry rules are the ones in [lua-app-package.md](lua-app-package.md), sections 4 and 7. Import does not relax them.
- **Limits on what is read.** 4 KB per file. At most 32 ids in `apps.txt` (more are ignored and reported, section 9, point 6). `ssid` 32 bytes, `password` 63. Anything longer is refused for that line, never truncated, so a half password is never saved.
- **No secrets on screen or in the log.** The screen and the log show the network name, never the password.
- **The watchdog.** A download is longer than the 6 seconds the hardware watchdog allows ([boot.md](boot.md), section 5). The engine task must call the heartbeat from every loop that can wait on the network or the card.
- **The logs app.** Imports and exports are recorded in the `logs` app: which action, which steps worked, which failed and why, whether a delete failed. The log format, where it is stored and how an entry is added are defined in the logs spec, which is not written yet (section 9, point 9). This spec only says what is recorded and that it holds no secrets.

## 7 - Work list

1. **Parser (host-testable).** The three file formats, with the limits and the CRLF and BOM handling. No hardware, tested on a laptop against vectors (section 10).
2. **Device Wi-Fi storage.** Save and load the network in flash. Depends on section 9, point 1.
3. **Apply settings.** Needs the settings table and store from [main-menu.md](main-menu.md). Saving a Wi-Fi name and password needs no radio, so steps 1 to 3 work before there is a Wi-Fi library.
4. **Wipe, delete and export.** Overwrite, unlink, `rmdir` and file writing. `storage.h` only reads and lists today.
5. **Engine task and API** for the settings screen: start an import or export, poll its progress, cancel it, read its result. Names to be decided with the settings screens.
6. **Settings screen entries and the progress and result screens**, in Lua.
7. **Join and install apps.** Needs the Wi-Fi library in the build, station mode, the TLS and redirect test, and the install flow, all open tasks in [../tasks.md](../tasks.md).
8. **Logs app** entries, once its spec exists.
9. **Simulator.** Import and export against a local `setup/` folder and the simulator's own settings file. The parsers are the real ones. There is no Wi-Fi: a stand-in answers "joined" or "failed" on a key, and app downloads read a local catalogue and zips ([../plans/game-packages.md](../plans/game-packages.md), section 6) with no network ([../plans/lua.md](../plans/lua.md), section 6).
10. **Helper (optional).** `scripts/make_setup_folder.py` that asks for the Wi-Fi name and password and writes a correct folder.

## 8 - Not specified

The look of the settings entries, the progress screen and the result screen, and the wording. They are Lua like the rest of the menu ([main-menu.md](main-menu.md), section 9).

## 9 - Open points

1. **Where in flash, and across updates.** The saved Wi-Fi is on the device, not the card. Which flash sector, how it is written safely (atomic, as for settings), how many writes it can take, and whether a firmware update keeps it. The same question as [main-menu.md](main-menu.md), section 10, point 2, for the other settings, which may still end up on the card.
2. **Failed apps.** This spec reports a failed app and does not keep the list, so the person installs it later from the store screen. The alternative keeps the failed ids in `apps.txt` so a second import retries only those.
3. **Export details.** Whether export writes the Wi-Fi password at all (the alternative writes the network name only), whether it asks before writing over an existing `setup/`, and whether `apps.txt` on export is only the apps from the catalogue (apps installed by hand are not downloadable on another frame).
4. **Keeping the non-secret files.** Import deletes every file it used, as asked. A person setting up several frames from one card has to copy the folder each time. An option to keep `settings.txt` and `apps.txt`, and delete only `wifi.txt`, would make that easier.
5. **Country code.** The radio needs one for the right channels. The default when `country` is missing (a worldwide setting is the safe one, and gives fewer channels), and whether it is a normal setting or lives only in `wifi.txt`. Setting Wi-Fi on the device or from a phone has no `country` field either, so it needs a default or a question there too.
6. **Size of the app list.** 32 is a guess. It is bounded by the time for a first setup and by the card space, so it may also need a total-size check (sum the catalogue sizes before starting, and stop early if they do not fit). Also whether a line may name a version (`konpira@3`) to pin it.
7. **Where on-device Wi-Fi setup is specified.** Scanning, picking a network and the keyboard flow in section 1.1 need their own part in the settings screens ([main-menu.md](main-menu.md), section 5). This spec only says that they exist and share the storage. Whether they are written there or in a Wi-Fi spec of their own.
8. **Cancelling.** Which control cancels an import, and what is left behind (the files not yet imported stay, in this spec).
9. **The logs app interface.** What an entry looks like, where the log is kept (flash or card), its size limit, and the call the settings screen and the engine use to add one. Setup needs this to be settled before it can write its report.
10. **A first-boot hint.** A frame with no saved Wi-Fi could show "a setup folder is on the card, import it?" when it finds `setup/`. That is a check that the folder exists, not a read of it. It helps a new owner who does not know where the menu is, and it is the one place the frame would look at the card unprompted. Allowed or not?
11. **The helper script and the simulator** (section 7, points 9 and 10): needed for a first version, or later?

## 10 - Validation

- **Parser vectors (host).** `tests/setup_vectors/`: files with the expected result for each. Cases: CRLF, BOM, comment lines, a password with `=`, `#` and spaces, an `ssid` of 32 and of 33 bytes, a 7 character password, a 64 character password, an empty password, a missing `ssid`, an unknown key, a file over 4 KB, an id with capitals, 33 ids. The same vectors are run by the C parser and by the simulator's Python one, so they cannot disagree.
- **Round trip (host).** Export a device state, import the result into an empty device, and compare the two states, passwords included.
- **Settings reuse (host).** A `settings.txt` with a bad value gets the default and a report, through the same code path as the settings screen.
- **Nothing by itself (host).** A card with a full `setup/` folder is mounted at boot and on insert, and no setting, Wi-Fi or app changes and no file is read.
- **Delete order (host).** Against a fake card ([../../PicoFirmware/tests/fake_storage.c](../../PicoFirmware/tests/fake_storage.c)): `wifi.txt` is overwritten with zeros before it is unlinked, and a failing unlink leaves the file and reports. A power cut injected after each step leaves a state that a second import completes.
- **No secrets (host).** The screen text and the log entries for a run with a known password do not contain it.
- **On the board.** Set Wi-Fi on the device (scan, pick, type) with no card inserted, and check the frame joins and the settings screen shows only the name. Import all three files: settings applied, Wi-Fi joined, two apps installed, and the card has no `wifi.txt` when mounted on a laptop. Pull the power during an app download and check a second import finishes. Check a download that takes over 6 seconds does not trip the watchdog. Export, then import on a second frame.
