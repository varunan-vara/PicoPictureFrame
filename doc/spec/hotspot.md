# Spec: hotspot (the frame's own Wi-Fi network)

Status: draft. Nothing here is implemented. This file defines how the frame makes its own Wi-Fi network when an app asks for it, how it shows the person the network name and password, and how it shows a QR code for the address of the frame's web page. Open questions are collected in section 10.

It owns access point mode, the second network mode in [remote-text-entry.md](remote-text-entry.md), section 3. The web page, its requests and its limits stay in that spec. Wi-Fi setup from a phone ([sd-setup.md](sd-setup.md), section 1.1) is one more caller of this system. Apps reach it through the engine calls in section 4, and what it did is recorded in the `logs` app (spec not written yet, section 8).

## 1 - Idea

The frame has no keyboard and no browser. A phone or laptop has both. The hotspot lets the two meet with no home network at all: the app asks for it, the frame makes a network, the person joins it from their phone, and the phone opens a page the frame serves.

Three rules shape the design:

- **An app can ask, but the engine shows.** The screen with the name and password is drawn by the engine, not by the app, and an app cannot start the hotspot without it. A hotspot never comes up silently.
- **It lasts as long as it is needed and no longer.** It is switched off when the app ends, when the person cancels, on timeouts and at standby (section 7).
- **Nothing on it is secret that the person cannot see.** The password is made on the frame, is shown on the frame's screen and works for this one session.

## 2 - What the Pico already has

Checked in the SDK folder on the dev machine (`pico_cyw43_arch`, SDK 2.2.0):

| Need | Status |
| --- | --- |
| Access point mode | `cyw43_arch_enable_ap_mode(ssid, password, auth)`, with auth `CYW43_AUTH_WPA2_AES_PSK`, `CYW43_AUTH_WPA2_MIXED_PSK` or `CYW43_AUTH_WPA_TKIP_PSK`. There is no WPA3. |
| Wi-Fi library in the build | **Not in the build yet.** An open task in [../tasks.md](../tasks.md). |
| DHCP server | **Not in the SDK.** The `pico-examples` repository has a small one (BSD 3-clause). It is copied in and listed in [../third-party-notices.md](../third-party-notices.md). |
| Web server | Defined in [remote-text-entry.md](remote-text-entry.md). It does not care which network mode is on. |
| QR code encoder | **Not in the SDK.** Section 6. |
| Random numbers | The RP2350 hardware generator, through the SDK ([remote-text-entry.md](remote-text-entry.md), section 5). |

Not checked: whether the chip can keep the home network (station mode) and its own network (access point mode) up at the same time. This spec assumes it cannot (section 7, and open point 1).

## 3 - The network

| Thing | Value |
| --- | --- |
| Name | `PicoFrame-XXXX`, XXXX the last 4 hex digits of the chip's id. Always broadcast, never hidden. |
| Security | WPA2 with AES (`CYW43_AUTH_WPA2_AES_PSK`). Never an open network. |
| Password | 10 characters from `ABCDEFGHJKLMNPQRSTUVWXYZ23456789` (32 characters: no `0 O 1 I`, no lowercase), taken from the hardware random generator. That is 50 bits. **A new one is made every time the hotspot starts.** It is shown as two groups of five for reading; the groups are not part of the password. |
| Frame's address | `192.168.4.1`, the SDK's fixed access point address. |
| Other devices | At most 2 at a time (open point 5). A third is refused by the radio. |
| DHCP | The copied server hands out `192.168.4.2` to `192.168.4.4`, with the frame as router, lease one hour. It offers no DNS server. |
| Country | The saved country code ([sd-setup.md](sd-setup.md), section 9, point 5). |
| Reach | The frame does not forward packets. A joined device can reach only the frame. |

The name and the password are never hidden from the person who can see the frame, and never given to apps or the page (section 4).

## 4 - How an app uses it

```lua
system.hotspot(true)      -- start it and show the connect screen. true if recorded, false if refused
system.hotspot(false)     -- stop it
state, url = system.hotspot_info()   -- "off", "starting", "ready", "joined"; url is nil unless joined

function on_hotspot(state) end       -- optional. "ready", "joined", "served" or "off", between frames
```

- `system.hotspot(true)` is **refused** (returns `false`) while: it is already starting, the menu or the keyboard is open, a download or an import is running (section 7), the app is in `init()`, or there is no Wi-Fi library. A second `true` while the hotspot is already on **shows the connect screen again** and returns `true`, so an app can offer "show the code again".
- The call returns at once. The hotspot takes 1 to 3 seconds to come up, and the connect screen says "starting" until then. The app is paused while the connect screen is open ([../plans/display-modes.md](../plans/display-modes.md), section 4), as for the keyboard.
- `system.hotspot_info()` gives an app the state and, once a device has joined, the page address as text (for example `http://192.168.4.1/`). **It never gives the name or the password.** The engine's own connect screen is the only place they are shown. The engine's screens (the menu state) get the full view.
- `on_hotspot` is called between frames, never while the app is paused, like `on_request` ([lua-app-package.md](lua-app-package.md), section 3). Its states: `ready` (the network is up), `joined` (a device got an address), `served` (a device loaded a page), `off` (stopped, with no reason given).
- The page itself is the app's `web/index.html` and `system.web(true)`, or an engine request such as the keyboard's. This spec only provides the network under them. Turning the web page on while the hotspot is off uses the saved home network, as today ([remote-text-entry.md](remote-text-entry.md), section 3).
- The app does not choose the name, the password, the address or the timeouts.

## 5 - The connect screen

An engine overlay, in the menu's Lua state with the same pause, canvas and input handling as the keyboard ([keyboard.md](keyboard.md), [../plans/display-modes.md](../plans/display-modes.md), section 4). Its look is not specified (section 9). It has two stages, in this order:

1. **Join the network.** Shows the network name and the password. It stays until a device joins. While the radio is coming up it says so.
2. **Open the page.** Shown when a device has joined (the DHCP server has given it an address). Shows the address as text and as a QR code (section 6), with the network name still in view in case the phone dropped off.

How it ends:

| Event | Result |
| --- | --- |
| A device loads a page from the frame | The screen closes, the app resumes, the hotspot stays on, `on_hotspot("served")`. |
| The person cancels (B, or the Menu button) | The hotspot is switched off, the app resumes, `on_hotspot("off")`. A cancel never leaves the radio on. |
| No device joins in time (section 7) | The same as cancelling. The screen says why. |
| The radio fails to start | The hotspot is off, the screen says so and closes after A, `on_hotspot("off")`. |

The Menu button cancels this overlay and does not open the menu, as for the keyboard. A second press opens it. While the app runs on with the hotspot up, the quick menu can show that it is on (open point 6).

## 6 - The QR code

**What is encoded.** The page address as a URL, for example `http://192.168.4.1/`. A phone camera opens it in the browser. In the hotspot the address never changes, but the code is made from `system.hotspot_info()`'s URL, so the same screen also works for another address.

**Why it is possible.** A QR code is a fixed procedure, and the sizes here are small:

| Text | Bytes | Smallest symbol, error correction M |
| --- | --- | --- |
| `http://192.168.4.1/` | 19 | Version 2, 25 by 25 modules |
| `http://192.168.100.200/` (home network address) | 23 | Version 2 |
| A join code, `WIFI:T:WPA;S:PicoFrame-A1B2;P:ABCDEFGHJK;;` (open point 3) | 44 | Version 4, 33 by 33 modules |

The most the engine encodes is 100 bytes (version 6, 41 by 41 modules). A longer text is refused. With 4 pixels per module and the 4 module quiet zone the standard asks for, a version 4 symbol is 164 by 164 pixels, which fits the 240 pixel high screen with room for text.

**The encoder.** A C library, [Nayuki's QR Code generator](https://www.nayuki.io/page/qr-code-generator-library) (MIT), with `qrcodegen_VERSION_MAX` set to 6, which needs two buffers of about 212 bytes. It is listed in [../third-party-notices.md](../third-party-notices.md). The simulator uses the same author's Python version, which has the same algorithm. Both use error correction M, automatic mask choice and no error-correction boost, so **the two produce the same symbol for the same text**, and a test checks that (section 11).

**The call.** An engine function in `canvas`, not part of the hotspot, so the keyboard overlay can show a home network address the same way:

```lua
side = canvas.draw_qr(text, x, y, module_px, fg, bg)   -- nil if text is over 100 bytes
side = canvas.qr_size(text, module_px)                  -- pixels per side, quiet zone included, for layout
```

- `(x, y)` is the top left. `side` is the drawn square, **including the 4 module quiet zone**, painted in `bg`.
- `module_px` is a whole number of pixels per module, 1 or more. The connect screen uses the largest whole number that fits (4 for version 4 on the 240 pixel high screen, up to 6 for version 2).
- **The connect screen always draws black on white**, whatever the theme. Some phone scanners cannot read a code that is light on dark.
- Clipping is as for the other canvas calls: modules outside the canvas are skipped.

**If it does not work.** The address is always also shown as text, and the network name and password in stage 1 as text. A code that does not scan on a small panel in bright light costs the person only a typed address. Whether the panel scans reliably is a board test (section 11).

## 7 - Lifetime and safety

**It ends when any of these happens:**

| Event | Notes |
| --- | --- |
| The app calls `system.hotspot(false)` | |
| The person cancels the connect screen | |
| The app ends, by the quick menu's Main menu or by itself | The engine stops it. It never outlives its app. |
| The device goes to standby | Before `suspend()` runs, as for the keyboard. |
| No device joins within 5 minutes of starting | A guess (open point 4). |
| No device has been joined for 10 minutes after the last one left | A guess (open point 4). |
| The radio reports an error | |

**The home network.** The frame is assumed to be unable to be on its own network and the home network at once. Starting the hotspot drops the home connection, and the saved network is joined again when the hotspot stops, if something needs it. So:

- `system.hotspot(true)` is refused while a download, an import ([sd-setup.md](sd-setup.md), section 4) or another job that needs the home network is running.
- Those jobs are refused while the hotspot is on, with a clear message, not left to fail.
- If the check in open point 1 shows that both can run together, this section shortens to the refusal rule for the radio's shared channel.

**What a joined device can do.**

- Reach only the frame (section 3), over plain HTTP, at the limits and with the checks of [remote-text-entry.md](remote-text-entry.md), sections 4 and 5. In the hotspot no 6 digit code is needed, since joining already needs the password.
- Request a text with `charset = "password"` on the page. That is the one place such text is offered ([remote-text-entry.md](remote-text-entry.md), section 5), and it is safe here because the link is WPA2 to a device the person is holding.

**What the log gets.** The `logs` app records that the hotspot started and stopped, why it stopped, how many devices joined and which app asked. **It never records the password.** The log format is in the logs spec, not written yet.

**Randomness.** The password comes from the hardware generator, not from a seed made from the time. A test on the board checks that two starts give different passwords ([remote-text-entry.md](remote-text-entry.md), section 5).

## 8 - Parts

| Part | What | Where |
| --- | --- | --- |
| **Radio and DHCP** | Starts and stops access point mode, runs the DHCP server, counts joined devices | C, `src/net/` |
| **Password and name** | Makes both, once per start | C, `src/net/` |
| **State machine and timers** | off, starting, ready, joined, served, with the timeouts of section 7 | C, host-testable |
| **QR encoder** | `canvas.draw_qr` and `canvas.qr_size` | C, `lib/qrcodegen/`, with a binding in `src/interface/` |
| **Connect screen** | The overlay of section 5 | Lua, in the menu state |
| **App calls** | `system.hotspot`, `system.hotspot_info`, `on_hotspot` | C binding, and the hook dispatch in the app host |
| **Log entries** | Start, stop, count, reason | The `logs` app, once its spec exists |

## 9 - Not specified

The look of the connect screen: layout, colours, fonts, wording, animation, how the two stages are shown, where the QR code sits, sound. It is Lua like the rest of the menu ([main-menu.md](main-menu.md), section 9). The spec constrains what the screen must show, the order of the stages and how it ends, not how it looks.

## 10 - Open points

1. **Both networks at once.** Can the chip keep the home network up while it runs its own access point? The SDK header does not say. If it can, a download need not stop for the hotspot. If it cannot, section 7's refusals stand. Needs a test on the board.
2. **Phones and "no internet".** A phone that joins a network with no internet access may warn about it, and Android can send web browsing over mobile data instead of the Wi-Fi unless the person confirms "stay connected". The page is at a raw address on the Wi-Fi, so that fallback may make it fail to load. A fix is to answer the phones' connectivity checks (a small DNS answer and the usual check URLs) so the phone treats the network as having a login page, which is more code and is a captive portal. Whether it is needed has to be tried on an Android and an iPhone.
3. **A second QR that joins the network.** A code like `WIFI:T:WPA;S:<name>;P:<password>;;` makes a phone offer to join the network without anyone typing the password, which is the harder step. Both codes are small (section 6). It puts the password into a picture, so a photo of the screen carries it, and it is shown only in stage 1. Add it, or keep to the text password and the address code the spec asks for?
4. **Timeouts.** 5 minutes with nobody joined and 10 minutes after the last device leaves are guesses. Also whether there is a maximum for the whole session regardless of use.
5. **How many devices, and the name.** 2 matches the web server's connection limit. Whether the chip's access point mode handles more reliably is untested. Whether `PicoFrame-XXXX` from the chip id is better than a random name, since a fixed name tells a neighbour which device this is.
6. **The Menu button, and showing the screen again.** Here the Menu button and B both cancel and stop the hotspot. The alternative has Menu only hide the screen and leave the hotspot on, which needs a way to get the screen back (a quick-menu entry, or an app calling `system.hotspot(true)` again, which this spec already allows).
7. **Brightness while the code is shown.** A code on a dimmed backlight scans badly. The connect screen could raise the backlight to a minimum while the QR is up and put it back after, which is a change the person did not make.
8. **Who may ask.** Any app can call it, and the connect screen is how the person knows. Whether an app should also say so in its manifest (a `hotspot` line), so the launcher can show which apps use the radio, and so a store listing can state it.
9. **Is `canvas.draw_qr` for apps too?** It is a pure drawing call, so there is no risk, and a game could show a high-score link. It does add to the API an app can rely on and to the interface that must stay in step in the simulator.
10. **Where the code that holds the password lives.** The password is in RAM of the menu state and the engine for the length of a session. Whether it is cleared on stop (this spec says it should be) is a one-line rule that needs a check in the code.

## 11 - Validation

- **QR vectors (host).** `tests/qr_vectors/`: a text, the expected version and the expected module matrix as rows of `0` and `1`. Cases: the three texts in section 6, an empty string, 100 and 101 bytes. The C encoder and the simulator's Python one both run the whole file, so they cannot disagree.
- **Password (host).** A password is 10 characters, every character is in the alphabet, and with a fixed fake generator the output is the expected one. Two runs with a real generator differ.
- **State machine (host).** A table of events, a fake clock and the expected state and calls to the radio. Cases: refusals (during `init()`, while the menu is open, while an import runs), each timeout, a cancel at each stage, the app ending while the hotspot is on, standby while it is on, a second `true` showing the screen again.
- **DHCP (host).** The copied server against a table of raw requests: the first, second and fourth address, a repeat from the same device, and a refusal when the pool is full.
- **Simulator.** There is no radio, DHCP server or web server in the simulator, and none is to be added ([../plans/lua.md](../plans/lua.md), section 6). A stand-in provides `system.hotspot`, `system.hotspot_info` and `on_hotspot`: a call moves it through `starting` and `ready` after a short delay, makes a password with the same alphabet, and keys stand in for a phone joining, a page being loaded and the radio failing. It does not run the state machine of section 7 or its timeouts, which are tested on a laptop in C. The QR encoder is real (section 6), because the screen draws it. The connect screen can then be designed and tried on a laptop, as for the rest of the menu ([main-menu.md](main-menu.md), section 8a).
- **On the board.** Join the network from an iPhone and from an Android phone, by typing the password and (once added) by scanning. Scan the address code at 20 and 40 cm, indoors and in a bright room, at every backlight level. Open the page, and check the app resumes. Cancel at each stage and check the radio is off with a Wi-Fi scanner. Leave it and check the timeouts. Check what the phones say about "no internet". Check that standby switches the radio off.
