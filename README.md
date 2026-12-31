# MAGI-01 NERV

An Evangelion-inspired MAGI-01 / NERV tactical HUD watchface for the **Pebble Time 2 (`emery`)**, written in C using the Pebble SDK.

<p align="center">
  <img src="store/emery_main.png" alt="MAGI-01 NERV watchface screenshot on Pebble Time 2 (emery)" width="200" height="228">
</p>

## Features

- **MAGI-01 MELCHIOR Header & NERV Emblem**: Clean tactical header block paired with a hexagonal NERV emblem.
- **7-Segment Digital Clock**: Custom-rendered red 7-segment digits with live seconds counter, blinking colon, and automatic 12h/24h time format support.
- **Internal Battery Gauge**: 10-segment chevron meter (`主電源供給システム`) with exact percentage readout.
- **Bilingual Date HUD**: English + Japanese weekday (`THU // 木曜`) and Japanese date (`12月31日`).
- **Bluetooth Link Monitor**: Displays `NERV // NORMAL` / `LINK: OK` when connected, switches to `非常事態 // BT` / `LINK: ERR` with a double-pulse vibration alert on disconnect.
- **Live Weather**: Subscribes to the built-in Pebble Weather plugin (`weather/location`) via PebbleKit JS and caches the latest temperature on-watch for up to 6 hours.

## Supported Platforms

- **emery** — Pebble Time 2 (200×228, 64-color rectangular display)

## Permissions

Declared under `manifestVersion: 2` in [`package.json`](package.json):

- **`Location`**: Required by the built-in Pebble Weather plugin to provide local temperature readings. No third-party API keys or configuration page needed.

## Building & Testing Locally

Requires the Pebble SDK (`pebble-tool` + SDK 4.44+):

```sh
# Build the .pbw package
pebble build

# Install and test on the emery emulator
pebble install --emulator emery

# Stream watch & PebbleKit JS logs
pebble logs --emulator emery

# Capture a native screenshot
pebble screenshot --emulator emery --scale 1 --no-open screenshot.png
```

> In headless Linux environments without X11, append `--vnc` to emulator commands (`pebble install --emulator emery --vnc`, etc.).

## Publishing to the Repebble App Store

Pre-built listing assets are stored in [`store/`](store/):

- [`store/emery_main.png`](store/emery_main.png) & [`store/emery_low_battery.png`](store/emery_low_battery.png) — native 200×228 screenshots
- [`store/description.txt`](store/description.txt) — app store listing description
- [`store/release-notes.txt`](store/release-notes.txt) — v1.0.0 release notes

### Publish via CLI (`pebble publish`)

1. Authenticate with your Repebble developer account:

   ```sh
   pebble login
   ```

2. Publish interactively (recommended for first release):

   ```sh
   pebble publish --is-published --release-notes "$(cat store/release-notes.txt)"
   ```

   Or publish non-interactively using the checked-in screenshots (no `ffmpeg` required):

   ```sh
   pebble publish \
     --non-interactive \
     --is-published \
     --no-gif-all-platforms \
     --description "$(cat store/description.txt)" \
     --release-notes "$(cat store/release-notes.txt)" \
     --screenshots store/emery_main.png store/emery_low_battery.png
   ```

   > Tip: To auto-capture a 7-second rollover GIF showing the live seconds counter and minute rollover instead, install `ffmpeg` and omit `--no-gif-all-platforms` and `--screenshots`.

### Publish via Web Dashboard

Alternatively, upload `build/evangelion-watchface.pbw` along with the assets in `store/` through the [Repebble Developer Dashboard](https://appstore-api.repebble.com/dashboard).

## Project Structure

```text
src/c/main.c             Watchface rendering, state, and AppMessage handling
src/pkjs/index.js        PebbleKit JS Weather plugin subscription
resources/fonts/         PixelMplus10-Regular & PixelMplus12-Regular fonts
resources/images/        NERV emblem bitmap
store/                   Repebble App Store screenshots, description, and release notes
package.json             Pebble manifest (UUID, permissions, resources, platforms)
wscript                  Waf build script
```

## Credits & License

- Code is licensed under the **MIT License** — see [`LICENSE`](LICENSE).
- Fonts: **PixelMplus10-Regular** and **PixelMplus12-Regular** by Itou Hiroki (`itouhiro`), derived from M+ BITMAP FONTS (M+ FONTS PROJECT), licensed under the M+ FONT LICENSE.
- *Neon Genesis Evangelion*, *NERV*, and *MAGI* are trademarks of khara and their respective owners. This is an unofficial, non-commercial fan watchface.
