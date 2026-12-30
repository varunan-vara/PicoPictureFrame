# Spec: audio assets (`.snd` files and the converter)

Status: draft. Nothing here is implemented. This file defines the sound file format the firmware plays, and the tool that makes those files from ordinary audio (WAV, MP3, Ogg, FLAC, M4A). It is the audio twin of the image pipeline: `convert_png_to_bin.py` makes `.bin` images, this makes `.snd` sounds. The playback side (PWM, DMA, mixing on core 1) is in [../plans/multicore.md](../plans/multicore.md), section 7.

## 1 - Why a conversion step

The board plays sound from one pin: `GP7` drives a PAM8302A amplifier (mono, class D) by PWM ([../Specification and Design.md](<../Specification and Design.md>), section 3.1). The firmware has no audio decoder and should not get one: decoding MP3 or Ogg costs flash, RAM and CPU that core 1 needs for mixing. So the converter does everything on the laptop, and the file on the card is raw samples the DMA can feed to the PWM with no decoding.

What the converter must therefore do:

- Mix down to mono, because there is one speaker.
- Resample to a rate the firmware plays (section 3).
- Cut the very low bass, which a small speaker cannot reproduce and which only wastes amplitude and makes pops (section 4).
- Make the level safe (no clipping, sensible loudness) and quantise to 8 bits with dither.
- Write the header with the loop points, so the file plays by itself.

## 2 - File format `PSF1`

"Pico Sound Format 1", the counterpart of PPF1. Little-endian throughout. A 20 byte header, then samples.

| Offset | Size | Field | Meaning |
| --- | --- | --- | --- |
| 0 | 4 | magic | `PSF1` |
| 4 | 2 | rate | Sample rate in Hz, 4000 to 48000 |
| 6 | 1 | format | `0` unsigned 8-bit PCM (silence is 128), `1` signed 16-bit PCM. `2` is reserved for 4-bit IMA ADPCM |
| 7 | 1 | flags | bit 0: loops. bit 1: stream from the card (do not load into RAM). The other bits are 0 |
| 8 | 4 | frames | Number of samples. There is one channel, so frames and samples are the same |
| 12 | 4 | loop_start | First sample of the loop. 0 if the flag is not set |
| 16 | 4 | loop_end | One past the last sample of the loop. `frames` if the flag is not set |
| 20 | | data | `frames` samples. 1 byte each, or 2 (little-endian) for format 1 |

Rules the firmware checks when it loads a file, and refuses the file if any fails (an error, not a crash):

- magic is `PSF1`, format is `0` or `1`, rate is in range;
- file size equals `20 + frames * bytes_per_sample`;
- `loop_start < loop_end <= frames` when the loop flag is set.

Sizes at the common settings, mono:

| Rate | 8-bit | 16-bit | One second of... |
| --- | --- | --- | --- |
| 11025 Hz | 11 KB/s | 22 KB/s | simple beeps, low-quality speech |
| 16000 Hz | 16 KB/s | 32 KB/s | speech, effects |
| 22050 Hz | 22 KB/s | 44 KB/s | **default**: effects and music |
| 32000 Hz | 32 KB/s | 64 KB/s | only if the speaker and the ear can tell |

## 3 - Choosing the settings

- **Default: 22050 Hz, 8-bit.** This matches the design in `multicore.md` (a DMA ring feeding PWM at about 22 kHz). The tiny speaker rarely reproduces anything above 8 kHz, so a higher rate buys nothing audible.
- **8-bit has a noise floor** around 48 dB below full scale, audible as hiss in quiet passages. Dither (section 4) turns the distortion into steady noise, which is much less objectionable. Use `--bits 16` for a source that fades out slowly, and let the firmware reduce it at output (it mixes in 16 bit anyway).
- **Lower the rate for effects** (`--rate 11025` or `16000`) to save card space and RAM. Short effects in RAM matter more than music, see section 6.
- The firmware accepts any rate from 4000 to 48000 and resamples on the fly by repeating or skipping samples (nearest, no filtering). So other rates work but sound worse than the converter's own resampling. Prefer the converter's rate.

## 4 - The converter, `scripts/convert_audio.py`

```
convert_audio.py INPUT [INPUT ...] [-o OUT_DIR] [options]
convert_audio.py FOLDER                       # every audio file in it, output next to it as <name>.snd
```

Input is a file or a folder. Decoding, resampling and filtering use `ffmpeg` (a system program, not a Python package). The rest (level, dither, header) is plain Python, with no extra packages, so the unit tests do not need numpy. If `ffmpeg` is not found the script stops with a message that says how to install it, and does nothing else.

Processing, in this order:

1. **Decode to mono** at the target rate (`ffmpeg`, with its resampler). Stereo is mixed `0.5 L + 0.5 R`. If the two channels cancel, which happens with some phase-inverted recordings, the script warns that the result is nearly silent.
2. **High-pass at 150 Hz** (`--no-highpass` turns it off). The speaker does nothing with it and the amplifier wastes headroom.
3. **Trim silence** at the start and the end (`--trim`, off by default, because a loop or a timed effect may need the silence).
4. **Level.** `--normalize peak` (default) scales so the loudest sample is at -1 dBFS. `--normalize none` keeps the level. `--gain DB` is applied after, and the script fails if it would clip, unless `--allow-clip` is given. Music with a few loud spikes can use `--limit`, a simple look-ahead limiter, so one spike does not make the whole track quiet.
5. **Fades.** A 2 ms fade in and out on every file that does not loop, so a sound neither starts nor ends with a click. The end is silence (128 for 8-bit), so the PWM returns to its middle value and does not pop when the voice stops.
6. **Loop** (`--loop`, optional `--loop-start SEC` and `--loop-end SEC`, default the whole file). The script checks the seam: if the sample at the end and the one at the start differ by more than 10 percent of full scale it warns, and `--crossfade MS` blends the last part of the loop into the first to hide the join.
7. **Quantise.** 8-bit uses TPDF dither (the sum of two random values, plus or minus one step). 16-bit needs none.
8. **Write** the `PSF1` header and data.

Options not already named: `--rate HZ` (default 22050), `--bits 8|16` (default 8), `--stream` (sets flag bit 1), `--max-seconds N` (default 30, an error above it, to catch a whole album by mistake).

It prints one line per file: name, duration, rate, bits, size, peak level, and any warning.

### Per-file settings

Settings apply to every file in a run. A file that needs different ones goes in an optional `sounds.txt` next to the audio, one line per file, with the same options as the command line:

```
coin: --rate 11025
theme: --loop --crossfade 200 --stream
```

Lines are split with `shlex` and parsed by the same `argparse` setup, so there is no second format to learn or test.

### Where the files live

Parallel to the art folder ([lua-app-package.md](lua-app-package.md), section 1):

```
apps/konpira/
  sound/*.wav|mp3|ogg|flac|m4a   source audio, never shipped
  sound/sounds.txt               optional per-file settings
  assets/*.snd                   made by scripts/build_assets.py (gitignored)
```

`build_assets.py` runs the converter over `sound/` in the same pass that converts `art/`, writes `assets/<name>.snd`, and copies them to the card with `--sd`. The launcher's built-in sounds (button clicks, if any) use the same path under `PicoFirmware/src/launcher/`. The packager lists the `.snd` files in the manifest's `files:` like any other asset.

## 5 - Lua API (proposal, to merge into [../plans/lua.md](../plans/lua.md), section 5)

```lua
local coin  = audio.load("coin")        -- assets/coin.snd, inside the app's own folder
local theme = audio.load("theme")

local voice = audio.play(coin)          -- returns a voice id, or nil if all voices are busy
audio.play(theme, { loop = true, volume = 0.6 })
audio.stop(voice)
audio.volume(0.8)                       -- master volume, 0 to 1
```

- `audio.load` follows the same sandbox rule as `assets.load` (own folder, plain names). A missing or invalid file is an error.
- The sound data lives outside the Lua heap, in memory the engine allocates, so a sound does not eat the script's 64 KB. The Lua value is a handle, and the data is freed when the handle is collected or the app ends.
- Four voices at once. A fifth `play` returns `nil` and the game carries on. Playing is a message to core 1 and never waits.
- `loop` is allowed only if the file was converted with `--loop`, otherwise it is an error. `volume` is applied by the mixer, so the file stays at full level.
- The master volume has a ceiling set by the firmware (see section 7, point 3) and is never above what the amplifier and speaker handle without distortion.

## 6 - Memory and the card

- **Effects load into RAM.** A sound up to 64 KB is read once by `audio.load` and plays without touching the card. That is 3 seconds of 22 kHz 8-bit. A larger file loaded without the stream flag is an error.
- **Music streams from the card.** A file with the stream flag is read in chunks by core 1. The screen, the touch controller and the card share one SPI bus ([../plans/multicore.md](../plans/multicore.md), section 6), so card reads happen between blits and the ring buffer must be long enough to ride out a blit. The SD read benchmark on the task list decides the ring size and whether streaming music is practical at full resolution at all. Until it is measured, treat streamed music as unproven.
- **Voices share one ring.** The mixer adds the active voices in 16 bit and shifts down to the PWM range, with a clamp. Four voices at full level will clip, so the mixer scales each voice by a quarter, or uses a soft limit. That is a mixer decision, noted here so the converter's -1 dBFS peak is understood as per voice.

## 7 - Open points

1. **PWM depth.** An 8-bit wrap at the full clock gives a carrier near 586 kHz. A 10-bit wrap gives about 146 kHz and two more bits of resolution, at the cost of a lower carrier. The PAM8302A has no output filter on this board. Try both once the amplifier is wired. The file format does not change: 16-bit files carry the extra bits.
2. **ADPCM (format 2).** Halves the size again at a small cost in quality and about 20 lines of C to decode. Add it if the card read benchmark or RAM limits ask for it. The converter would need an encoder (the standard IMA algorithm).
3. **Volume ceiling and the battery.** A full-scale square wave into the speaker draws far more current than a quiet sound. The ceiling for master volume, and whether low battery lowers it, are decided on the board.
4. **Speaker response.** The high-pass at 150 Hz is a guess. Measure with a sweep once the speaker is mounted, and adjust the default.
5. **Music that is not a recording.** Chiptune or tracker music would be far smaller than sampled audio. Out of scope for the first version.
6. **Stereo or headphones.** The hardware is mono. A headphone jack would change the format (a channel count field is not in the header, on purpose).

## 8 - Simulator

The simulator plays the converted `.snd` files, not the originals, through `pygame.mixer` (one `Sound` per file, built from the raw samples, mixed on the laptop in the same four voices). That way the 8-bit hiss, the filtered bass and the level are what the board will sound like, and a clipping or loop-seam problem is heard on the laptop. A small `read_snd()` function in `scripts/` parses and validates the header, and is shared by the simulator and the tests.

## 9 - Validation

Tests in `tests/test_audio.py`. They build short test signals in Python (sine waves, a click, silence) and write a WAV with the standard library, so they do not depend on any audio file in the repo. Those that run `ffmpeg` are skipped when it is missing, like the simulator tests when pygame is missing.

| What | Check |
| --- | --- |
| Header | Magic, rate, format, flags, `frames`, loop fields, and the file size formula |
| Round trip | A 440 Hz sine at 22050 Hz converts to a file whose samples, read back, have the right frequency (count the zero crossings) and a peak within one step of -1 dBFS |
| Silence | A silent input gives all 128 (8-bit) or all 0 (16-bit), and no warning about clipping |
| Fades | The first and last sample of a non-looping 8-bit file are 128 |
| Stereo | A left-only input is not louder than a mono input of the same signal. An input whose channels cancel warns |
| High-pass | A 30 Hz tone comes out at least 20 dB quieter than a 1 kHz tone of the same level |
| Clipping | `--gain 6` on a normalised file fails, and passes with `--allow-clip` |
| Loop | The loop fields are written. A seam with a large jump warns, and `--crossfade` removes the warning |
| Limits | A file over `--max-seconds` is an error. A rate outside 4000 to 48000 is an error |
| Dither | Two runs give the same bytes (the random source is seeded from the input), and the 8-bit error is within two steps of the 16-bit result |
| Bad input | A missing file, a non-audio file, and a missing `ffmpeg` each give a clear message and a non-zero exit code |
| Loader (C) | A host test of the firmware's `PSF1` parser with good files and each failing rule in section 2 |
