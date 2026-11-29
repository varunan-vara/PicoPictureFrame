# Plan: downloadable game packages

Status: draft, waiting on the decisions in section 8. Nothing here is implemented.

The idea: a game is a small folder of Lua and art files, shipped as one zip in a GitHub release. The frame downloads new games and updates over Wi-Fi and stores them on the SD card. It builds on [lua.md](lua.md) (games are Lua) and on the Wi-Fi plans. It needs four things that don't exist yet, listed in section 7.

## 1 - What a package is

One zip per game, built by CI from the folder the repo already has under `apps/<name>/`. Unzipped on the card it looks like this:

```
games/konpira/
  manifest.txt       name, version, API level, display mode, file list with sizes
  main.lua           init(), update(dt), draw()
  *.lua              extra modules for require()
  assets/*.bin       PPF1 images built by scripts/build_assets.py
```

Assets are inside the zip. There is no separate asset download: `assets.load("cup_0deg")` reads `games/konpira/assets/cup_0deg.bin` from the card.

`manifest.txt` is plain `key=value` lines, one file per line. The device must parse it, and a text format needs no JSON library on the Pico.

```
name=Konpira
version=3
api=1
mode=half
file=main.lua 4210
file=assets/cup_0deg.bin 38412
```

- **`api`** is the engine API level the game was written against. The firmware refuses a game with a higher level than it knows, so an old frame never runs a script that calls missing functions.
- **`mode`** is the display mode the app declares ([display-modes.md](display-modes.md), section 5).
- **`file`** lines give a path (relative, no `..`) and a size, used for the free-space check and to confirm the unzip.
- **Left out of the zip:** the source PNGs in `art/`. They stay in the repo.
- **Zip format:** entries are stored, not compressed (Python `ZIP_STORED`), so the device needs no decompression library. It reads the zip's local file headers one after another and writes each entry to the card as it arrives. It ignores the central directory at the end.
- Source only. No precompiled bytecode, so a package works across firmware builds.

## 2 - The catalogue

One `index.txt` is published next to the zips, and lists every game:

```
konpira 3 api=1 size=212004 sha256=9f2c...e1 url=https://github.com/<user>/<repo>/releases/download/store/konpira.zip
papa-pizza 1 api=1 size=96512 sha256=77ab...03 url=https://github.com/<user>/<repo>/releases/download/store/papa-pizza.zip
```

The frame fetches `index.txt` (a few hundred bytes), compares versions with what is on the SD card, and shows "new" and "update" labels. Only the zip of the chosen game is downloaded.

The full `url` is in each line, not a path relative to one repo. A game can then live in a different repo later and the catalogue still lists it, with no change to the firmware.

## 3 - Hosting

- **The source repo** holds `apps/<game>/` as it does today: `art/` PNGs, Lua files and a version number. The `.bin` assets stay gitignored.
- **One rolling release**, tagged `store`. It holds `index.txt` and one zip per game, at stable URLs: `https://github.com/<user>/<repo>/releases/download/store/index.txt` and `.../konpira.zip`. A per-game tag such as `konpira-v3` would not work for the device, because `releases/latest` only points at the newest release overall, not the newest per game.
- **CI** runs on a push that touches `apps/**` (GitHub Actions, see the CI discussion). It:
  1. runs `build_assets.py`,
  2. runs a new `scripts/package_games.py`, which writes each `manifest.txt`, builds each stored zip, hashes it, and writes `index.txt`,
  3. uploads everything to the `store` release with `gh release upload store ... --clobber`.
- **Version numbers** are set by hand in the app's folder. CI does not invent them.
- The base URL of the catalogue is a setting, not a constant.

## 4 - Install flow on the device

1. Fetch `index.txt`. Skip any line whose `api` is higher than the firmware knows.
2. Check there is room on the card (the zip size plus a margin).
3. Download the zip. GitHub answers with a redirect to a different host (a signed `githubusercontent.com` URL), so the client follows the redirect, with a second TLS connection and a long URL buffer. The SHA-256 is calculated while the data streams in.
4. As each zip entry arrives, check its path (section 5) and write it to `games/.tmp-<name>/`, straight to the card in chunks. No whole file is held in RAM.
5. When the download ends, compare the SHA-256 and size with the index. Parse the extracted `manifest.txt` and check that every `file` line exists with the right size. A mismatch deletes the `.tmp` folder.
6. Swap: move the old folder to `.old-<name>`, rename `.tmp-<name>` to `<name>`, then delete `.old-<name>`.
7. On any failure (no Wi-Fi, bad hash, card full, power switched off), delete the `.tmp` folder. The installed game is untouched.
8. On boot, delete any leftover `.tmp-*`, and finish or undo an interrupted swap using `.old-*`.

Files are written before the hash is checked, but they sit in `.tmp-<name>`, which is never run. This keeps a half-downloaded or corrupt game from running, and it fits the soft power-off rule in the spec (a pending write is finished or cancelled).

## 5 - Safety

A downloaded script is code you didn't write, so the plan limits what it can do:

- **No hardware or file access.** Lua opens only base, table, string, math and coroutine, with no `io`, `os` or `debug` ([lua.md](lua.md), section 4). A game only reaches the engine functions.
- **Capped memory.** The Lua heap has a fixed budget, so a runaway script gets "out of memory", not a crash.
- **An endless loop must not lock the frame.** A Lua instruction-count hook aborts a frame that runs for too long, and the Menu button always opens the global menu ([display-modes.md](display-modes.md), section 4) because the engine, not the game, reads it.
- **Zip entry paths.** The unzip step refuses absolute paths, `..`, backslashes, and anything outside the game's own folder (a "zip slip"). `require` and `assets.load` are limited to that folder too.
- **Zip entry limits.** The unzip step refuses compressed entries, entries whose size is not in the local header, a total larger than the size in the index, and more than a fixed number of entries.
- **Integrity.** The hash in the index detects corruption. It does not prove who wrote the game, because the index comes from the same place. Trust comes from the TLS connection to your own repo, so the base URL is something the user sets deliberately and the frame shows a warning for any other source.
- **Later: signatures.** Sign `index.txt` with an Ed25519 key kept off the device, and put the public key in the firmware. This makes third-party sources safe. It is not needed while there is only one source.

## 6 - Simulator

The pygame simulator keeps reading `apps/` directly, so games run with no packaging. A small Python installer (urllib, hashlib, zipfile) follows the same install flow against a local index and zips, so the index and manifest parser is tested once in Python and once in C against the same sample files in `tests/package_vectors/`. The vectors include a zip with a `../` entry, a compressed entry and a wrong hash, which must all be refused.

## 7 - What this depends on

| Needs | From | Status |
| --- | --- | --- |
| Lua interpreter running games | [lua.md](lua.md) | Spike not done |
| SD card with a FAT file system | `multicore.md`, section 6 (shared SPI) | No driver yet |
| Wi-Fi client | `CMakeLists.txt` (`pico_cyw43_arch_lwip_threadsafe_background` replaces the removed cyw43 line) | Not built |
| TLS client with SHA-256 (mbedTLS comes with the SDK), following one redirect to a second host | lwIP `altcp_tls` | Not built. The root certificates for both GitHub hosts must be in the firmware |
| CI workflow and `scripts/package_games.py` | This repo | Not written |

## 8 - Open decisions

Defaults are in bold.

1. **Archive format:** **stored zip**, as asked. A tar file would be simpler to parse (fixed 512-byte headers), if nothing else needs the zip format.
2. **One zip or two per game:** **one zip with code and assets.** Split into `konpira.zip` and `konpira-assets.zip` only if a game's art gets large, so a code-only update doesn't download the images again. The index would then give each its own version and hash.
3. **Release layout:** **one rolling `store` release**. Also creating a normal tagged release per change gives rollbacks and costs nothing extra.
4. **Manifest format:** **plain `key=value` text** (no JSON library on the device).
5. **Root certificates:** **ship the roots for both hosts** (and accept that they expire, so the frame needs a firmware update some day), or skip certificate checks (not recommended, since it removes the point of HTTPS).
6. **Signing:** **not in the first version**, one trusted repo only. Add Ed25519 before allowing other sources.
7. **Updates:** **manual** ("update" button on the store screen). Automatic update on boot is easy later but changes games without being asked.
8. **Removing a game:** **a delete button in the store screen**, which removes the folder. Save data lives elsewhere (to be decided with the save system).

## 9 - Phases

1. **Local loader.** The launcher lists `games/*/manifest.txt` on the card (or the `apps/` folder in the simulator), checks `api` and starts `main.lua`. Check: a game copied by hand runs, and one with a too-high `api` is refused.
2. **Packaging script.** `scripts/package_games.py` writes manifests, stored zips and `index.txt`. Check: a test builds a zip from `apps/konpira`, and unzipping it gives the same files and sizes.
3. **Simulator installer.** Python install flow from a local index. Check: the failure cases in section 4 (bad hash, card full, interrupted, bad path) leave the old game intact.
4. **CI publishing.** The Actions job from section 3. Check: pushing a game change updates the `store` release within minutes.
5. **Redirect and TLS test on the board.** Download `index.txt` and a zip over Wi-Fi, following the redirect. Check: it works, and the RAM and time of the two handshakes are measured. This is the biggest unknown, so do it before the store screen.
6. **Firmware installer.** Streaming unzip to the card in C. Check: a 200 KB game installs, and the failure cases pass with the power switched mid-download.
7. **Store screen.** List games, "new" and "update" labels, install and delete, using the joystick and touch. Check: a first-time user can install a game without the keyboard or a computer.

## 10 - Risks

| Risk | Mitigation |
| --- | --- |
| The redirect to a second host fails or needs more RAM than expected | Test it first (phase 5). Fallback: host the zips on one static host with no redirect |
| A bad download leaves a broken game | Download to `.tmp`, verify, then swap. Boot cleans up leftovers |
| A zip with a hostile path writes outside the game folder | Path checks on every entry (section 5), covered by a test vector |
| Card fills up with games | Check free space before starting and show the sizes in the store |
| A malicious or buggy script hangs the frame | Instruction hook and the Menu button handled by the engine |
| TLS needs RAM and flash the game also wants | Measure the handshake cost early, and free it when the download ends |
| A GitHub certificate changes | Plan for firmware updates, or keep a second host as a fallback |
| SD writes during a download clash with the screen | One owner of the SPI bus, writes only between blits ([multicore.md](multicore.md), section 6) |
