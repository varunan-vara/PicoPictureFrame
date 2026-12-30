# Spec: boot, the SD card layout and the safeties

Status: first version written, **not yet run on the board**. The code builds (`PicoFirmware/src/boot/`, `src/storage/`, `src/interface/lua_host.c`) and the parts that need no hardware have host tests. Section 7 is the list of what is left.

## 1 - Idea

The launcher is not built into the firmware. It is a folder of Lua scripts on the SD card, so it can be changed and restored without reflashing. That moves a lot of trust onto a removable, fallible card, so the firmware's one job at power-up is to decide whether it can safely run what it finds, run it if so, and say plainly what is wrong if not. This replaces the "built-in `launcher.lua`" in [main-menu.md](main-menu.md), section 2.

What the firmware itself must keep working, whatever is on the card: the display, the fault screen, the input buttons, the watchdog and the SD driver. Those are C in flash. Everything a user sees in normal use is Lua on the card.

## 2 - Card layout

The card is FAT32 (exFAT, which most cards over 32 GB come formatted as, is not supported). Built by `scripts/package_launcher.py`, copied to the card root:

```
system/
  launcher/            the launcher
    launcher.lua       required: the script the firmware runs
    launcher.sum       required: checksum list (section 4)
    themes/*.lua       colour themes, loaded with require
    assets/*.bin       icons, PPF1 images
  launcher.bak/        an identical copy, the fallback (section 3)
games/
  <id>/...             apps, see lua-app-package.md
```

`launcher.sum` has one line per file: `<crc32, 8 hex digits> <size in bytes> <path>`, with `#` comments. Every file the launcher needs must be listed, and `launcher.lua` must be there.

## 3 - Boot sequence

Core 0 does nothing but watch (section 5). Core 1 runs `boot_run()`:

1. Mount the card. If that fails: fault `NO_CARD`, `NO_FILESYSTEM` or `CARD_ERROR`, go to step 6.
2. If the board has reset itself 4 times in a row while running the launcher: fault `CRASH_LOOP`, go to step 6. After 2 resets in a row the backup is tried first.
3. Check `system/launcher` against its `launcher.sum`. Any problem is a fault (`NO_LAUNCHER`, `LAUNCHER_UNVERIFIED`, `LAUNCHER_INCOMPLETE`, `LAUNCHER_CORRUPT`) and the folder is not run.
4. Run it (`lua_host_run`): `launcher.lua`, then `init()`, then `update(dt)` and `draw()` every frame. If it stops with an error, a compile error, out of memory or too much time, that is a fault too.
5. If step 3 or 4 failed, do the same with `system/launcher.bak`. If that fails as well, report the **primary's** fault (the one a person can fix) and add the backup's message below it.
6. Show the fault screen and, every 3 seconds or when A is pressed, go back to step 1. A card inserted later, or a launcher copied on, is picked up without a restart.

The launcher counts as working after 120 frames (`LUA_HOST_STABLE_FRAMES`), which clears the reset count.

## 4 - Faults

Each has a title, a sentence saying what happened, a sentence saying what to do, and a detail line (the file, or the Lua message with a short traceback). The text is in `fault.c`, and the screen is drawn by C (`fault_screen.c`), so it does not rely on Lua or the card.

| Fault | When |
| --- | --- |
| `NO_CARD` | The card does not answer (missing, loose, or dead) |
| `NO_FILESYSTEM` | It answers but has no FAT file system (or is exFAT) |
| `CARD_ERROR` | It answers but a read fails |
| `NO_LAUNCHER` | No `system/launcher` folder |
| `LAUNCHER_UNVERIFIED` | A `launcher.lua` but no `launcher.sum`, or a sum file that is malformed, too big, escapes the folder with `..`, or does not list `launcher.lua` |
| `LAUNCHER_INCOMPLETE` | A listed file is missing |
| `LAUNCHER_CORRUPT` | A listed file's size or checksum differs |
| `LAUNCHER_LOAD` | `launcher.lua` does not compile or cannot be opened |
| `LAUNCHER_CRASHED` | A runtime error, out of memory, or over the time limit |
| `CRASH_LOOP` | Repeated watchdog resets |

## 5 - Safeties

| Safety | What it covers | Where |
| --- | --- | --- |
| Checksum list | A copy cut short, a flipped bit, a half-updated folder | `boot_verify.c`, `package_launcher.py` |
| Backup folder | A bad update or a corrupt primary: the backup is tried automatically | `boot.c` |
| Capped Lua heap (96 KB) | A script that eats memory gets "out of memory", not a dead board | `lua_host.c` |
| Instruction-count hook | A frame over 1 s (4 s for `init`) is stopped with an error naming the limit | `lua_host.c` |
| Heartbeat and hardware watchdog | A hang the hook cannot see (a blocking call, a stuck card): core 1 stops calling `heartbeat()`, core 0 stops feeding the watchdog, the chip resets after 6 s | `supervisor.c` |
| Reset counter | A launcher that resets the board every time: after 2 resets the backup goes first, after 4 the firmware stops and says so. Kept in the watchdog scratch registers, so a power cycle always clears it | `supervisor.c` |
| Source only | The loader refuses precompiled Lua (`"t"` mode), so a card cannot carry bytecode that bypasses the parser's checks | `lua_host.c` |
| Narrow file access | No `dofile` or `loadfile`. `require` and `assets.load` accept plain names only, no `..`, no slashes, inside the launcher folder | `lua_host.c` |
| Fault screen in C | Works with no card and no Lua | `fault_screen.c` |

Not safeties: the checksum is **not a signature**. It catches accidents, not someone who edits a script and recomputes the sum. Anyone who can write to the card can run any Lua on the board. That is acceptable for a hobby device and is said here so nobody assumes more.

The last resort when the firmware itself is wrong is BOOTSEL (hold the button while plugging in USB, copy a `.uf2`). That is always available and cannot be disabled by anything on the card.

## 6 - What the Lua scripts see

The launcher gets `canvas.*` (shapes, text, sprites), `input.*`, `touch.*`, `time.ms()`, `rgb565`, `assets.load`, `require`, `system.apps/launch/last_error`, and base, table, string and math. `assets.load` and `require` read from the launcher's own folder. `system.apps()` lists the folders in `games/` (names from the folder names for now). `system.launch(id)` returns an error string: **starting apps is not built yet**.

## 7 - Work list

Done in code, not run on the board unless noted:

- [x] FatFs 0.15 vendored and configured (`lib/fatfs`, long names, read-write, no exFAT)
- [x] SD driver, SPI mode on the shared bus (`sd_spi.c`)
- [x] `storage.h`: mount (also re-mounts after a card swap), streamed reads, folder listing
- [x] Checksum verification, host-tested (`tests/test_boot_verify.c`), cross-checked against the Python packager
- [x] Fault texts and the C fault screen
- [x] Watchdog and heartbeat on core 0, the firmware on core 1 with a 16 KB stack, reset counter
- [x] Lua host: heap cap, time limit, `require`, `assets.load`, `touch`, `time`, `system`; runs the real launcher against the C canvas binding in a host test (`tests/test_launcher_bindings.c`)
- [x] `scripts/package_launcher.py` with a backup copy (`tests/test_scripts.py`)

To do, in the order I would do them:

1. **Bring up the SD driver on the board.** First test with a known-good FAT32 card. Check the init sequence at 400 kHz, then the read speed at `SD_SPI_BAUD` (12 MHz), and that the screen and touch still work after card accesses (the bus speed is restored by `bus_give`). Try no card, a loose card, an exFAT card, an empty FAT32 card, and a card put in while the fault screen is showing. Every one of the faults in section 4 should be provoked once on the real board.
2. **Run the Lua spike** ([../plans/lua.md](../plans/lua.md), section 8). Everything here assumes it passes. The heap limit here (96 KB) and in the plan (64 KB) must be reconciled with its numbers.
3. **Measure boot time.** Verifying reads every launcher file (about 25 KB plus icons) before it runs. If that takes too long, check the sum file's own size first and verify the rest in the background, or only on a changed `launcher.sum`.
4. **Measure the stack.** Paint the 16 KB core 1 stack and read the high-water mark after the launcher has run a while.
5. **Menu button precedence.** Core 0 should read the Menu button (GP4) and latch a request that the instruction-count hook and the frame loop check ([../plans/display-modes.md](../plans/display-modes.md), "Switching away"). It is not needed while only the launcher runs, and is required before apps.
6. **Safe mode at power-up.** Holding Menu while powering on should skip the primary launcher and use the backup, and show which one is running. Cheap, and it is the way out when the primary passes its checksum but is bad.
7. **`require` should only load files listed in `launcher.sum`.** Today a file on the card that is not in the list can still be loaded by name.
8. **Card removed while running.** A read that fails inside `assets.load` becomes a Lua error and then the fault screen, which is acceptable. Check on the board that it recovers when the card is put back.
9. **Splash images and the 96 KB heap.** A splash is about 60 KB. Cards in `system.apps()` have none for now. Loading them lazily, into memory outside the Lua heap, is the fix.
10. **`manifest.yaml` reading** for the app names, versions and `api` levels, and refusing an app whose `api` is too high.
11. **`system.launch`**: unload the launcher, start an app, come back, `quit()` with a time limit, `system.last_error()` ([../plans/display-modes.md](../plans/display-modes.md)).
12. **Settings file** (saved theme, brightness) with an atomic write, and a rule that a bad settings file never blocks boot ([main-menu.md](main-menu.md), section 5.3).
13. **Soft power-off**: close files and unmount before sleep ([../Specification and Design.md](<../Specification and Design.md>), section 2.3).
14. **Log on the card**, so a fault can be read without a serial cable. Specified in [logs-app.md](logs-app.md): `system/logs/log.txt` and an app to read it. It must not itself be able to fail the boot.
15. **CI**: add the host C tests (`test_boot_verify`, `test_lua_canvas`, `test_launcher_bindings`) and the packager test to [ci-pipeline.md](ci-pipeline.md).
16. **A real signature**, only if the board is ever shared with people who should not be able to change what it runs.

## 8 - Open points

1. **Is a missing `launcher.sum` a fault, or only a warning in a developer mode?** Today it is a fault, which makes quick edits on the card awkward. The usual workaround is to use the simulator and run `package_launcher.py` before copying.
2. **How many resets before the backup, and before giving up** (2 and 4 here). The right numbers depend on how long a reset takes and how often a good launcher hits the 6 s watchdog by accident.
3. **Core 1 owns the SD card and the screen.** That matches [../plans/multicore.md](../plans/multicore.md), section 6. It also means input sampling, which today runs in the same loop, shares that core with Lua and drawing until the 1 kHz sampler is moved.
