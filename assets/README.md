<p align="right">
  <a href="README.zh_CN.md">简体中文</a> · <strong>English</strong>
</p>

# Assets

This directory stores reusable fonts, images, music, sound effects, and battery profiles, organized by asset type.

Keep each asset in the matching subdirectory and document its destination, naming, integration method, and source/license. Do not mix binary assets with Markdown documentation.

## Fonts

Store reusable font files and generated font sources in `fonts/`.

- Use descriptive names that include the family, weight, size, and format when relevant.
- Document the source, license, character range, conversion command, and expected destination.
- Check Flash and internal-RAM impact before adding a font; the ESP32-C3 has no PSRAM.
- Do not commit fonts whose license does not permit redistribution.

## Images

Store reusable source images and generated display assets in `images/`.

| File | Dimensions and format | Use and source |
| --- | --- | --- |
| [`images/home.jpg`](images/home.jpg) | 3840 × 2160, JPEG | Product hero image embedded in both project README files to foreground AI Passport and its open, maker-oriented identity. |
| [`images/readme-hardware-specs.png`](images/readme-hardware-specs.png) | 2172 × 724, PNG RGBA | Optional technical infographic retained as a reference asset; it is no longer used as the homepage hero. Generated for this repository with the built-in image generation tool on 2026-09-17; the six labels and values were checked against the documented hardware contract. |
| [`images/logo-wordmark.png`](images/logo-wordmark.png) | 1648 × 336, PNG RGBA | Transparent black wordmark extracted from the repository's original `images/logo.png`; embedded in both project README files for light backgrounds. |
| [`images/logo-wordmark-dark.png`](images/logo-wordmark-dark.png) | 1648 × 336, PNG RGBA | White version of the extracted wordmark, used by the README `<picture>` element when GitHub is in dark mode. |

- Use descriptive names and document dimensions, pixel format, conversion steps, and destination.
- Prefer formats suitable for the 240 × 320 RGB565 display and account for Flash and internal RAM.
- Preserve editable sources where licensing permits, and record the source and license.
- Never commit device QR secrets, credentials, or personal data in images.

The official POKE RGB logo ZIP supplies two local build files. `tools/pack_poke_brand.py` creates `images/poke-card-lockup.png` (128 × 33 RGBA) for the profile page and `main/poke_brand_assets.c` at the repository root with the 47 × 24 header and 144 × 114 splash masks (LVGL A8). [Brand and page generation](../README.md#personalize-the-badge)

## POKE ROBOTICS animations

| Local asset | Purpose |
| --- | --- |
| `models/body1014/body1014.stp` | The user-supplied model, exported by Siemens NX as STEP AP214. The original file is 81,750,585 bytes with SHA-256 `2c678cf25f1ecb51281f50c00841e38e07024c39b071419abb1c1db693d18647`. |
| `models/body1014/poke_v0_3_1_simplified/` | Articulated arm and Aipom hand URDF with its visual STL files, from robot-descriptions revision `6c5338e3ad53`. |
| `images/body1014/turntable.rgb565` | 144 full 160 × 216 RGB565 reference views of a 12-second wave and orbit, used for host verification. |
| `images/body1014/turntable.tiles.rgb565`, `turntable.tiles.inc` | Wave pixels, offsets and rectangles used by the build-time packer. Each frame has two horizontal bands cropped to the robot and drawn at their original coordinates. |
| `images/body1014/heart.rgb565` | 30 front-facing frames from the wave to the two-handed heart pose with its translucent pixel heart, totaling 2,073,600 bytes. The firmware reuses them in reverse for the return movement. |
| `images/body1014/pulse.rgb565` | 22 local 80 × 80 RGB565 views of the translucent heartbeat blended with the chest. During the hold, the firmware displays one patch every 50 ms at (40, 84) within the pose image. The pack occupies 281,600 bytes. |
| `images/body1014/azimuth.u16le` | The camera angle shown for each wave frame, stored as 144 little-endian 16-bit integers in degrees. |
| `images/body1014/manifest.json` | Frame geometry, camera angles, pixel format and SHA-256 hashes of the source, all three frame packs and individual frames. |

Firmware and desktop builds run `tools/body1014/pack_strips.py` on the rendered RGB565 inputs. Each build generates `turntable.strips.bin` and its descriptor table in its own build directory. The current pack occupies 2,111,050 bytes for all three animations, including the strip offsets. Each eight-row strip can be decoded independently, so the heart can play in either direction.

The model and its rendered views are local development assets. No redistribution license was supplied. Both asset directories are Git-ignored. See the branch README for the local rendering and build commands. [POKE ROBOTICS](../README.md)

## Music and sound effects

Store reusable music and sound-effect sources in `music/`.

- Document the source, license, sample rate, bit depth, channels, conversion command, and destination.
- Prefer 16 kHz, 16-bit mono PCM when it matches the current BSP audio path.
- Check Flash and internal-RAM cost before embedding audio; stream or chunk long recordings.
- Do not commit media without redistribution permission.

## Battery profiles

[`battery/wanli-500mah-profile2-xil40x-20261020.txt`](battery/wanli-500mah-profile2-xil40x-20261020.txt)
contains the supplied CW2017 profile for the Wanli New Energy 500 mAh cell
(profile2, XIL40X, 2026-10-20). It is an unchanged copy of the project-supplied
file, retained at the maintainer's request for this firmware update. Its
original filename is recorded in the paired Chinese document. No separate
license was included in the supplied file.

The format is 80 lines of two hexadecimal digits, one byte per line in register
order. The BSP embeds those bytes in `components/bsp/src/bsp_battery.c`; the
host gate checks the source file and initializer for an exact match. Text-file
SHA-256: `7ea96eba4634f4495a37c25ffacd54c1deaa0693b162c892d671a2ba68460919`.
Decoded 80-byte SHA-256:
`fa7365671093ef449c5bdcfb4adb279e3d275f888109f50b6b2f21e9b96220d5`.
This is a fuel-gauge profile, not a charging configuration or a generic profile
for every 500 mAh cell; see the [hardware guide](../docs/hardware-design/AI_HARDWARE_DEVELOPMENT_GUIDE.md#9-cw2017-fuel-gauge).
