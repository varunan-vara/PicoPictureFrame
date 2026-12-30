# Spec: remote text entry (web page served by the frame)

Status: draft. Nothing here is implemented. This file defines how a phone or computer types text into the frame, through a web page the frame serves itself. The on-screen keyboard is in [keyboard.md](keyboard.md). The first user is the bucket list ([bucket-list.md](bucket-list.md)).

## 1 - What the Pico already has, and what is missing

The build targets the `pico2_w` board, so the radio is there. The SDK 2.2 has lwIP with a small HTTP server (`httpd`), and `cyw43_arch_enable_ap_mode()`. Checked in the SDK folder on the dev machine.

| Need | Status |
| --- | --- |
| Wi-Fi chip and driver | On the board. **Not in the build yet**: `CMakeLists.txt` links no `cyw43_arch` library. This is the existing task "Wi-Fi library back in the build" in [../tasks.md](../tasks.md). |
| Access point mode | In the SDK: `cyw43_arch_enable_ap_mode(ssid, password, auth)`. |
| HTTP server | lwIP `httpd` is in the SDK. It serves static files and CGI/SSI hooks, and POST needs the `LWIP_HTTPD_SUPPORT_POST` option. A hand-written server on raw lwIP sockets is the alternative (section 8, point 1). |
| **DHCP server** | **Not in the SDK.** A phone that joins the frame's network needs an address. The `pico-examples` repository has a small `dhcpserver` (BSD 3-clause), which would be copied in and listed in `doc/third-party-notices.md`. |
| DNS answer for a friendly name | Optional. Without it, the person types the address. |
| RAM | Wi-Fi, lwIP and the pages are small next to the 150 KB menu canvas. The budget in [../plans/multicore.md](../plans/multicore.md) must be rechecked once Wi-Fi is linked. |

So the answer is yes, with one copied component (DHCP) and the Wi-Fi build task.

## 2 - Parts

| Part | What | Where |
| --- | --- | --- |
| **Network** | Joins the home network, or runs its own access point | C, `src/net/` |
| **Web server** | Serves the page and takes the text posted from it | C, `src/net/` |
| **Page** | One HTML file with a form, kept in flash. No external scripts, fonts or images | `PicoFirmware/web/` |
| **Text entry** | The engine call `system.text_entry{...}` ([keyboard.md](keyboard.md), section 3) opens the keyboard overlay and offers the page at the same time, and returns the first result to the app's `on_text` | engine, C, with the keyboard in the menu Lua state |

## 3 - Network modes

1. **Home network (station mode).** The frame joins the saved Wi-Fi and is reached at its address on that network, shown on the frame's screen, for example `http://192.168.1.42`. This is the normal mode once set up.
2. **Own network (access point mode).** Used for first-time setup, or when no saved network works. How an app starts it, the connect screen and the QR code are in [hotspot.md](hotspot.md). The frame makes a network named `PicoFrame-XXXX` (XXXX from the chip's id) with a WPA2 password. The name and password are shown on the frame's screen. The page is at a fixed address, `http://192.168.4.1`.

- The page for the Wi-Fi name and password, in access point mode, is the first thing it serves. Typing a Wi-Fi password with the joystick is the worst case for [keyboard.md](keyboard.md), and this is the fix.
- **Wi-Fi is off unless needed.** It is on only while a text request is open, while the running app has called `system.web(true)`, while syncing, or while the person has turned it on in settings. This saves power and keeps the radio off the air the rest of the time.
- **Connecting takes seconds.** Joining the home network and getting an address can take 3 to 10 seconds. The keyboard is usable at once and shows "connecting" where the address will go. The page is offered when the address is ready.
- **No saved network:** the page is not offered, except from the Wi-Fi setup screen, which starts access point mode.

## 4 - The page and the requests

The frame shows a request on its screen. The page shows the same request.

| Request | Meaning |
| --- | --- |
| `GET /` | The page. When no text is wanted it shows "nothing to enter right now". |
| `GET /ask` | JSON: `{ "id": 7, "title": "New item", "max": 60, "charset": "text", "exclude": "", "text": "" }`, or `{ "id": 0 }` when nothing is wanted or the request is not offered on the page (section 5). The page polls it every 2 seconds. |
| `POST /answer` | Form: `id`, `text`. Sets the text for request `id`. |
| `POST /cancel` | Form: `id`. Cancels request `id`. |
| `GET /app/`, and `GET` or `POST /app/<name>` | The running app's page and requests, when it called `system.web(true)` ([lua-app-package.md](lua-app-package.md), section 3). Answered with 404 when there is no such app page. |

- **Request id.** Each request has a number that goes up by one. An answer with an old id is refused with 409, so a page left open on an earlier question cannot fill in a later one.
- **One request at a time.** The first answer, from the page or from the keyboard, ends the request. The other side is closed.
- **Starting text.** `text` is filled in the form, so a phone can edit what the joystick already typed.

### Limits the server enforces

These are checked on the frame, whatever the page does:

- Request line and headers at most 1 KB, and the body at most 512 bytes, counted separately, because phone browsers send 400 to 700 bytes of headers by themselves. Larger gets 413.
- `text` must be 0 to `max` characters, printable ASCII (32 to 126) only, and free of the request's `exclude` characters. Anything else gets 400. The server checks it in C using the `max`, `charset` and `exclude` of the open request. The keyboard's Lua text field checks the same rule ([keyboard.md](keyboard.md), section 2), and both are tested from one shared vector file (section 7).
- **Escaping.** The server JSON-escapes every string it sends (`"`, `\`, and control characters), since printable ASCII includes `"` and `\`. The page puts text into the document with `textContent`, never `innerHTML`, since titles come from apps and items from people and `<` is allowed.
- Only the requests above. Every other path gets 404 and every other method 405.
- At most 2 connections at a time. A third waits or is refused. Every response carries `Connection: close`, so an idle browser connection cannot hold a slot.
- A connection is dropped after 10 seconds without data.
- Every request except `GET /` needs the code in home network mode (section 5).

## 5 - Security

The page is plain HTTP, because TLS on the frame's own address has no certificate that a phone would trust. So:

- **Randomness.** The access point password and the codes come from the RP2350's hardware random generator through the SDK (`get_rand_32` with the generator enabled), not from a time-seeded one. A test on the board checks that two boots give different values.
- **Access point mode:** the network is WPA2, with a random password made on first start and shown on the frame's screen. Only a person who can see the frame can join. No code is needed.
- **Home network mode:** anybody on the home network can reach the address. The frame therefore shows a 6 digit code on its screen while the web is on (a text request is open, or the app called `system.web(true)`). Every request except `GET /` must carry it, as a `code` field or query value. The page asks for it once and keeps it in memory, with no cookie. A new code is made each time the web is turned on. This stops a stranger on the network, or a guessed address, from reading or changing anything.
- **Wrong codes.** After 5 wrong codes, every coded request is refused for 60 seconds. A stranger can use this to lock the owner out for a minute at a time, which is accepted, since nothing is lost.
- **No secrets over plain HTTP.** A text request with `charset = "password"` is **offered on the page only in access point mode**. In home network mode `GET /ask` answers `{ "id": 0 }` for it, and the keyboard shows no address. Tokens and Wi-Fi passwords are therefore typed on the frame, or on the page of the frame's own access point.
- The page has no cookies, no login and no stored state. It contains nothing the device keeps secret.
- The saved Wi-Fi password and any tokens are kept by the settings store, not by the web server ([../plans/lua.md](../plans/lua.md)). The server never sends them back to a page.

## 6 - How an app uses it

There is no separate call. The app uses `system.text_entry{...}` and `on_text(text)` from [keyboard.md](keyboard.md), section 3. The engine decides whether the web page is offered too.

- If there is no Wi-Fi library, no saved network, or the request is a password in home network mode, only the keyboard is shown, with no address on screen.
- While a request is open on the web, the keyboard overlay shows the address (or "connecting") and, in home network mode, the code in the same place on every screen, so the person can find them.
- The web server is told about the open request (its id, title, `max`, `charset`, starting text) when the overlay opens, and told when it closes, whichever side ended it.
- The result goes through the same `textfield` check as the keyboard's, so an app never gets a string the keyboard could not have made.
- Which side answered is not given to the app. It had no need to know, and a "source" field would let apps behave differently by input method.
- The keyboard overlay pauses the app ([../plans/display-modes.md](../plans/display-modes.md), section 4), so a page answer arriving at any moment is applied at once and the app resumes.

## 7 - Validation

- **Server logic (host).** The request handler is split from lwIP, so the parsing, the limits, the request id rule and the code check can be tested on a laptop with a table of raw requests and the expected status and effect. Cases: oversize body, oversize headers with a small body, a character outside 32 to 126, an `exclude` character, an old id, a wrong code five times and the 60 second lock, a wrong path and method, a missing field, a body with `%` escapes (the page sends the form URL-encoded), a `password` request in home mode (not offered), and titles and texts with `"`, `\` and `<b>` (JSON stays valid).
- **Shared vectors (host).** `tests/textfield_vectors/*.csv`: a field setup (`max`, `charset`, `exclude`), an input string, and accepted or refused. The C server check and the Lua text field both run the whole file, so they cannot disagree.
- **Page (host).** A test that each HTML file (the engine's and every app's `web/index.html`) has no `http://` or `https://` links to other hosts, never uses `innerHTML`, and is below 8 KB.
- **On the board.** Join the access point from a phone, set the Wi-Fi, type a 60 character item, watch the frame update. Do the same on the home network with the code. Leave the page open across two requests and check the stale answer is refused. Check the keyboard still works while a page is connected.

## 8 - Open points

1. **`httpd` or a small server of our own.** `httpd` is the least code but is built around files and CGI, and POST bodies are awkward. A small hand-written handler on lwIP's TCP interface is about 200 lines and easier to test, since the four requests are fixed. Recommended: our own, unless `httpd`'s POST turns out simple on the board.
2. **Polling or push.** Polling every 2 seconds is simplest. Server-sent events would be quicker, and cost one open connection.
3. **Name instead of an address.** mDNS (`picoframe.local`) is in the SDK's lwIP apps and would spare the person from typing the address, but it is unreliable on some phones and on Windows.
4. **Code in home mode.** A 6 digit code is a deterrent, not strong security. A longer code is safer but nothing a person types from a screen gladly.
5. **Dev option over USB serial.** A line reader on the USB serial port that answers the same requests would let it be tested without Wi-Fi. Not part of this spec, only noted.
6. **Photo upload page.** The task list has one. It can share the server, the page shell and the limits, but a photo needs bigger bodies and a safe write to the card, so it is its own spec.
