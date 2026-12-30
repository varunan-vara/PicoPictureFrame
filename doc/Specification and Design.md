# Device Specification and Design

## Summary

## Table of Contents

- [Device Specification and Design](#device-specification-and-design)
  - [Summary](#summary)
  - [Table of Contents](#table-of-contents)
  - [1 - Device Overview](#1---device-overview)
    - [1.1 - Physical Description](#11---physical-description)
    - [1.2 - Commponents Used](#12---commponents-used)
    - [1.3 - Diagrams](#13---diagrams)
  - [2 - Functionality](#2---functionality)
    - [2.1 - Core Functionality Summary](#21---core-functionality-summary)
    - [2.2 - I/O](#22---io)
      - [Input interface](#input-interface)
      - [Buttons](#buttons)
      - [Joystick](#joystick)
    - [2.3 - Power Requirements](#23---power-requirements)
      - [Power switch](#power-switch)
      - [Saving data safely](#saving-data-safely)
  - [3 - Hardware Specifications](#3---hardware-specifications)
    - [3.1 - Raspberry Pi Pico Pinout](#31---raspberry-pi-pico-pinout)
      - [Display and touch (Waveshare Pico-ResTouch-LCD-2.8)](#display-and-touch-waveshare-pico-restouch-lcd-28)
      - [Controls](#controls)
      - [Reserved](#reserved)
      - [Pin summary](#pin-summary)
    - [3.2 - Component Details](#32---component-details)
  - [4 - Software Specifications](#4---software-specifications)
    - [4.1 - Language, Interface and SDK used](#41---language-interface-and-sdk-used)
    - [4.2 - Program Structure](#42---program-structure)
    - [4.3 - Debug and Test](#43---debug-and-test)
    - [4.4 - Compatibility with alternative devices](#44---compatibility-with-alternative-devices)
  - [5 - CAD Model and Chassis](#5---cad-model-and-chassis)
    - [5.1 - Design](#51---design)
  - [Notes to be reassigned later](#notes-to-be-reassigned-later)

## 1 - Device Overview



### 1.1 - Physical Description

### 1.2 - Commponents Used

### 1.3 - Diagrams

## 2 - Functionality

### 2.1 - Core Functionality Summary

### 2.2 - I/O

#### Input interface

Games read the buttons and the joystick through one simple interface, with no event queues or callbacks. The firmware and the desktop simulator expose the same calls, so game code runs unchanged on the Pico and on a laptop. Games are written in Lua (see section 4.1) and call them as `input.pressed(BTN.A)`, `input.down(BTN.A)`, `input.held(BTN.A)`, `input.joy_x()` and so on; the full list is in [plans/input-library.md](plans/input-library.md). The pins are listed in section 3.1.

| Input | Mode | What the game reads |
| --- | --- | --- |
| Button | Press | `true` for one frame, the frame the button goes down |
| Button | Down | `true` on every frame while the button is down |
| Button | Hold | `true` on every frame once the button has been down for the hold time (about 500 ms), until it is released. A separate signal is `true` for one frame when this starts |
| Joystick | Analog | The raw `x` and `y` axes, from -1.0 to 1.0 |
| Joystick | Digital | Up, down, left and right, each behaving like a button (press, down and hold) |

The inputs are polled rather than interrupt driven (see the notes at the end of this document). Press, down and hold are all derived from the same polled, debounced state, so a game can use any mode on any button, at the same time.

#### Buttons

Button A, Button B and the joystick's SW pushbutton all use the same interface. The Menu button is reserved: it always opens the global menu (see [plans/display-modes.md](plans/display-modes.md)) and is never passed to games. Press is for one-shot actions like selecting a menu item or jumping. Down is for continuous ones like moving or charging a shot. Hold is for deliberate long pushes, such as holding Menu to open settings or holding a direction to scroll faster. A push shorter than the hold time gives a press but never a hold. A longer push gives the press at once, and the hold once the time is up.

#### Joystick

The joystick's VRX and VRY outputs are read by the 12 bit ADC and scaled to the range -1.0 to 1.0, centred on the stick's resting position. A game picks one of two modes.

**Analog.** Feeds the axes straight through, for movement that should scale with how far the stick is pushed. A small dead zone around the centre makes a resting stick read exactly 0.

**Digital.** Turns the stick into four buttons, so menus and grid games can use it like a d-pad. A direction counts as pressed once its axis moves far enough, and it then has press, down and hold like any other button. The hold time counts from when the direction turned on, and starts again if it turns off and back on.

- Each axis is checked on its own, so a diagonal activates two directions at once (up and right, for example) and a game sees two button pushes.
- Each direction turns on above a higher threshold and only turns off below a lower one (for example on at 0.5 and off at 0.3), so a stick resting near the edge does not flicker between pressed and released.
- Keep the on threshold at about 0.5 or less. Sticks with a circular gate only reach about 0.7 on each axis when pushed diagonally, so a higher threshold makes diagonals hard to trigger.
- These numbers are starting values and need tuning on the real stick.

In the simulator (pygame, running the same Lua scripts) the buttons and joystick map to keyboard keys, and the touchscreen maps to the mouse.

### 2.3 - Power Requirements

Status: proposed. Not built or measured yet.

#### Power switch

The 3-pin switch on GP6 is a soft power switch. It does not cut power itself. The firmware reads it and decides when to go to standby, so the device never loses power in the middle of a write. When the switch moves to off:

1. The firmware finishes or cancels any pending save and closes open files on the SD card.
2. It turns off the display (backlight on GP13, then the screen's sleep command) and shuts down the amplifier.
3. It enters a low-power state and waits for GP6 to change back. Dormant mode can wake from a GPIO edge, and the RP2350's power manager (powman) has a lower-power state with assignable wake-up pins. Which of these the SDK 2.2 supports on the Pico 2 needs checking before building on it.
4. On wake it reboots, so it starts from a clean state.

The switch is handled by the power code, not the input interface, and is not available to games as a button. [plans/multicore.md](plans/multicore.md) says which core does what during shutdown.

Standby is not zero. The Pico's regulator, the screen controller, the amplifier and the SD card keep drawing a small current even with the processor asleep. On USB power this does not matter. On a battery it sets how long the device lasts switched off, and needs measuring. If it turns out to be too high, the switch can instead drive a latch circuit that cuts power completely, using a hold pin on one of the free GPIOs (GP0 or GP1). That is not part of the baseline design.

#### Saving data safely

The soft switch lowers the risk of corruption but cannot remove it, because power can still disappear unexpectedly (USB unplugged, a battery running flat). Corruption only happens if power is lost during a write, so:

- **Write rarely and briefly.** Save at set moments, such as leaving a game, and don't keep files open.
- **Make every save atomic.** Write to a temporary file, check it, then rename it over the old one. Or keep two save slots with a checksum and a counter, and load the newer valid one. A half-finished write then leaves the previous save intact.
- **Watch the battery** if there is one. Read the supply voltage, and save and shut down when it gets low, before it fails.

Games don't write files directly. They save through an engine function that does the atomic write (see [plans/lua.md](plans/lua.md), section 5).

## 3 - Hardware Specifications

### 3.1 - Raspberry Pi Pico Pinout

Pin numbers are GPIO numbers (GPn) with the physical header pin in the Pin column. Power and ground connections are not listed in the tables.

#### Display and touch (Waveshare Pico-ResTouch-LCD-2.8)

The ST7789 screen, the XPT2046 touch controller and the microSD slot share `spi1` and are told apart by their chip select lines. The first eight signals match the `PIN_*` defines in `PicoFirmware/src/display/display.c`.

| Signal | GPIO | Pin | Function |
| --- | --- | --- | --- |
| LCD_DC | GP8 | 11 | Data / command select |
| LCD_CS | GP9 | 12 | Screen chip select |
| SPI1 SCK | GP10 | 14 | SPI clock (screen, touch, SD) |
| SPI1 TX (MOSI) | GP11 | 15 | SPI data out (screen, touch, SD) |
| LCD_BL | GP13 | 17 | Backlight |
| LCD_RST | GP15 | 20 | Screen reset |
| TP_CS | GP16 | 21 | XPT2046 chip select |
| SD_CS | GP22 | 29 | microSD chip select |
| SPI1 RX (MISO) | GP12 | 16 | SPI data in (touch, SD) |
| TP_IRQ | GP17 | 22 | XPT2046 pen interrupt, low while the screen is touched |

MISO and TP_IRQ are not used by the firmware yet. All pin assignments above are taken from the [Waveshare wiki](https://www.waveshare.com/wiki/Pico-ResTouch-LCD-2.8). The board is powered from the Pico's VSYS pin.

The microSD slot is also wired for SDIO, which takes GP5 (SDIO_CLK), GP18 (SDIO_CMD), GP19 - GP21 (SDIO data 0 - 2) and GP22 (SD_CS / data 3). Those pins are reserved even if SD is used in SPI mode, so nothing else is assigned to them.

#### Controls

| Part | Part pin | GPIO | Pin | Notes |
| --- | --- | --- | --- | --- |
| Button A | signal | GP2 | 4 | Internal pull-up |
| Button B | signal | GP3 | 5 | Internal pull-up |
| Menu button | signal | GP4 | 6 | Internal pull-up |
| Joystick | VRX | GP26 | 31 | ADC0, X axis |
| Joystick | VRY | GP27 | 32 | ADC1, Y axis |
| Joystick | SW | GP14 | 19 | Pushbutton, internal pull-up |
| 3-pin switch | middle pin | GP6 | 9 | Internal pull-up. Soft power switch, see section 2.3 |

The buttons, the joystick's SW pin and the switch all use the Pico's internal pull-up resistors (`gpio_pull_up()`), so no external resistors are needed. Each input reads high when idle and low when pressed or switched on.

The joystick will run on 3.3V, not 5V. Its VRX and VRY outputs swing between 0V and whatever the module is powered from, and the Pico's ADC pins only tolerate 3.3V. The module's `+5V` pin therefore goes to the Pico's 3V3(OUT) pin, not to VBUS. The module works fine at 3.3V and the full ADC range is still used.

The switch is a soft power switch: the firmware reads GP6 and puts the device into standby, rather than the switch cutting power (section 2.3). If standby drain proves too high, it can drive a latch circuit that cuts power fully. That needs one more pin for the latch's hold line, and GP0 and GP1 are free for it. GP6 stays the switch input either way.

#### Reserved

| Use | GPIO | Pin | Notes |
| --- | --- | --- | --- |
| Audio out | GP7 | 10 | PWM output to the PAM8302A amplifier (not wired yet) |

#### Pin summary

| GPIO | Use | | GPIO | Use |
| --- | --- | --- | --- | --- |
| GP0 | Free | | GP12 | SPI1 RX (MISO) |
| GP1 | Free | | GP13 | LCD_BL |
| GP2 | Button A | | GP14 | Joystick SW |
| GP3 | Button B | | GP15 | LCD_RST |
| GP4 | Menu button | | GP16 | TP_CS |
| GP5 | SDIO_CLK (SD slot) | | GP17 | TP_IRQ |
| GP6 | Power switch (soft) | | GP18 - GP21 | SDIO (SD slot) |
| GP7 | Audio (reserved) | | GP22 | SD_CS |
| GP8 | LCD_DC | | GP26 | Joystick VRX (ADC0) |
| GP9 | LCD_CS | | GP27 | Joystick VRY (ADC1) |
| GP10 | SPI1 SCK | | GP28 | Free (ADC2) |
| GP11 | SPI1 TX (MOSI) | | | |

GP23, GP24, GP25 and GP29 are used internally by the Pico 2 W's wireless chip and are not available.

### 3.2 - Component Details

## 4 - Software Specifications

### 4.1 - Language, Interface and SDK used

Status: planned. Writing games in Lua depends on the spike in [plans/lua.md](plans/lua.md). Until that passes, C is the fallback for game code.

- **Engine (firmware):** C11 with the Raspberry Pi Pico SDK 2.2.0, built for the `pico2_w` board (RP2350). Covers the display driver, canvas, input, audio and asset loading. C is used only for low-level hardware interaction and per-pixel engine functions.
- **Games and menu:** the launcher, the global menu, settings screens and every game are Lua, never C. Lua 5.4, built with 32-bit integers and floats (`LUA_32BITS`), running on core 0 only. Scripts reach the engine through a small API (`canvas.*`, `input.*`, `audio.*`, `assets.*`, `time.*`).
- **Tooling:** Python 3.10+ for the asset scripts in `scripts/` (Pillow) and for the desktop simulator (pygame, with Lupa to run the Lua scripts).
- **Interface to games:** the Lua API, written down once in a reference that the C and Python sides both follow.

### 4.2 - Program Structure

Status: planned.

The firmware is the engine plus a launcher. `main.c` sets up the hardware, starts the Lua interpreter and runs a game script. A script defines `init()`, called once, then `update(dt)` and `draw()`, called every frame, and the engine presents the canvas after `draw()`. Heavy per-pixel work (fills, sprite blits, tilemaps, text) is done by engine functions in C, so a script makes a few hundred calls per frame rather than touching pixels itself. The work is spread over both cores: core 0 runs the game, and core 1 runs the display, input sampling and audio. See [plans/multicore.md](plans/multicore.md). An app runs in one of two display modes, half-res with two buffers or full-res with a single buffer, and the Menu button opens a global menu from either (see [plans/display-modes.md](plans/display-modes.md)).

### 4.3 - Debug and Test

Status: planned.

- **Desktop:** the pygame simulator runs the same Lua scripts through Lupa, against Python versions of the engine functions. It has no speed or memory limits, so it shows whether a game works, not whether it is fast enough. It does not simulate hardware such as the Wi-Fi radio or the SD card driver; it gives the Lua side small stand-ins instead ([plans/lua.md](plans/lua.md), section 6).
- **Conformance scripts:** small Lua scenes that print a checksum of the canvas. They are run in the simulator and on the Pico and the numbers compared, to catch the two engines drifting apart.
- **Input:** replayed sample streams checked against expected outputs in both the C and Python implementations ([plans/input-library.md](plans/input-library.md)).
- **On the device:** the benchmark prints fps and frame time over USB serial, and script errors are sent there with the file and line.

### 4.4 - Compatibility with alternative devices

## 5 - CAD Model and Chassis

### 5.1 - Design

## Notes to be reassigned later

- The inputs are polled (every 5 to 10 ms) rather than interrupt driven, because buttons can be held down for actions and an interrupt only reports a press or release, not that the button is still held.
