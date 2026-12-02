**English** · [简体中文](README.zh_CN.md)

# Taku Turntable

A pocket robot dossier for AI Passport: a white Taku model with a light face and
silver-gray joint housings rotates against a dark technical display, framed by
midnight-blue header and navigation panels with white and pale-blue text, view markers, an angle readout,
and battery status.
This branch boots directly into the application.

## Interaction

- On startup, play a continuous 360-degree turntable animation.
- Press **OK** to pause or resume.
- Press **UP / DOWN** to select the previous or next fixed view and pause.
- Hold **OK** to return to the front and resume playback.

Double-tapping UP/DOWN moves two views; double-tapping OK toggles playback once.
While paused, 30 seconds without input dims the backlight and two minutes turns
it off. The first key gesture restores brightness without changing the view.
This blanks the display; it does not put the MCU into deep sleep.

The screen uses English labels. `CONTROL / 100 Hz` describes Taku's whole-body
controller, and `MODEL / DYNA-2` names its world-action model, as documented in
section 2.2 of [Dyna's Taku introduction](https://www.dyna.co/dyna-2.1).
The 100 Hz value is the robot controller's output rate, not the AI Passport
animation frame rate; Dyna-2 is the action model, not the workflow orchestrator
or the name of the complete Dyna-2.1 stack.

## Rendering and resources

The model is assembled and rendered on a computer. The ESP32-C3 reads a packed
sequence of 72 RGB565 images from application Flash; it does not load the GLB or
allocate a complete animation in RAM. Each image is 160 × 216 pixels. The
4,976,640-byte sequence advances in 5-degree steps, targeting 12 frames per
second and one revolution every six seconds.

The application reuses the board's partial LVGL draw buffer. Rendering speed,
display quality, and current draw still require measurement on the device.
The default NVS / PHY / factory partition layout is retained. The application
does not require Wi-Fi, Bluetooth, audio playback, or saved settings.

Asset sources and regeneration are recorded in [the asset inventory](assets/README.md#taku-turntable).
The third-party Taku model and its rendered derivatives retain upstream rights;
no separate model redistribution license was supplied with the downloaded files.

## Build and test

This public branch contains application code, documentation, and asset tooling.
The original Taku model, joint/pose data, rendered images, animation frames, and
generated firmware remain local and are excluded from Git. A fresh clone does
not include the assets needed to build the Taku firmware.

For permitted local use, prepare the assets with **Node.js 20+** and an installed
Chrome/Chromium browser (set `CHROME_PATH` if needed):

```sh
npm --prefix tools/taku ci
npm --prefix tools/taku run fetch-assets
npm --prefix tools/taku run render
npm --prefix tools/taku run verify
```

The download step checks upstream files against the pinned source hashes. It
runs only when explicitly invoked; builds and CI do not download assets.
Existing local assets can be reused without downloading or rendering again.

Activate **ESP-IDF 5.5.3**, then run:

```sh
./tools/validate.sh --static
./tools/validate.sh
```

The complete gate includes application state tests, the retained BSP tests,
firmware compilation, merged-image verification, and an archive with matching
debug symbols. Its deliverable is `build/FoloToy-AI-Passport-full.bin`.
The static gate can run in a source-only clone and reports asset tests as skipped
when all assets are absent. Partial or invalid asset bundles fail validation.
The complete and firmware gates require the local assets; their outputs contain
the model's rendered frames and are not part of the public source upload.

To inspect the actual LVGL UI on a computer, use the pinned LVGL source installed
by the firmware build (or pass `-DTAKU_LVGL_SOURCE=/path/to/lvgl-9.5.0`):

```sh
cmake -S tools/taku_preview -B build/taku-host -DCMAKE_BUILD_TYPE=Debug
cmake --build build/taku-host --parallel
mkdir -p build/taku-preview
build/taku-host/taku_preview build/taku-preview
python3 tools/taku_preview/export.py
```

The last command requires Pillow and produces `build/taku-preview/taku-ui.gif`
and PNGs. These captures use the real UI source, fonts, RGB565 decoder and
rounded-screen geometry; their sample battery reading is illustrative.

Flashing requires explicit authorization. The merged image is written at `0x0`
and may reset stored data; see the [flashing policy](docs/development/engineering/firmware-layout.md#flashing-and-stored-data).
A successful build does not establish hardware acceptance.

On the board, verify the complete rotation and loop boundary, front/side/rear
selection, pause/resume, wake interaction, battery fallback, rounded-screen
clipping, and stable memory usage over repeated input and animation cycles.

Development rules: [AGENTS.md](AGENTS.md). Hardware and BSP references:
[documentation index](docs/README.md).
