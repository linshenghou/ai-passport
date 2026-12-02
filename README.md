**English** · [简体中文](README.zh_CN.md)

# POKE ROBOTICS

After the 1.2-second POKE splash, the profile shows the wearer's portrait, name and official horizontal POKE / 破壳机器人 logo in brand pink (`#F7C9D7`). Press OK to open the contact page. The vCard QR sits at the top, with the original mascot in its own space below. A compatible phone camera can scan the code offline to save the wearer's name and phone number.

A fresh clone can run `./tools/validate.sh --static`. A full firmware build also needs the local robot model and rendered frames, the two brand files generated from the official POKE logo ZIP, and the wearer's personalized profile and contact pages.

The badge has three function buttons, UP, DOWN and OK. The separate power button controls power.

| Page | Button | Action |
| --- | --- | --- |
| Profile | Tap OK | Show the contact QR code |
| Contact or robot | Tap OK | Return to the profile |
| Any badge page | Tap DOWN | Show the waving robot |
| Any badge page | Tap UP | Show the heart gesture once, then continue waving |
| Any badge page | Double-click UP | Launch PokeWalk |

After 30 seconds of inactivity the profile dims but stays visible. The contact page dims after 30 seconds and turns off after two minutes. The first gesture on a dimmed or dark screen restores brightness.

## PokeWalk

The device boots into the badge. Double-click UP on any badge page to open PokeWalk and choose a starter on your first visit. On the game's home screen, use UP or DOWN to select `Badge` and press OK, or hold DOWN to save and restart into the badge. The next visit loads your progress. During the opening and starter selection, hold UP to return early.

The first build fetches Luobata's game at revision `e1986592c5cd` and applies the local badge-return patch. The game and its assets are built together from that revision. See the upstream project for asset credits. [PokeWalk source](https://github.com/Luobata/ESP32-PokemonGo/tree/e1986592c5cd93ea40099098c381d0a8113ebb0a)

## Robot animation

POKE waves with both hands, then alternates which hand leads. Each hand leads for just over two seconds. The other hand takes about 1.7 seconds to lower from beside the face to chest height, with the elbow still bent. The camera slows near the front so you can see the thumb, index finger and broad finger segment on each Aipom hand, then pulls back to show the full rotation. Tap UP for a closer front view as the robot forms a heart with its index fingers and thumbs. A translucent pixel heart expands over the hands. The fingers show through its matte brand-pink face, and a darker stepped edge on the lower right gives it depth. The heart pulses twice, then fades as the hands part. The body and background keep their usual lighting. The body comes from the supplied STEP model. Each seven-axis arm and six-joint hand follows the POKE v0.3.1 URDF.

The wave completes a 12-second revolution at 12 frames per second. Each 160 × 216 wave view uses two cropped bands. The ESP32-C3 decodes the visible RGB565 pixels from Flash in lossless strips of up to eight rows, using at most 2,560 bytes of pixel scratch space per open image. The heart uses 30 front-facing frames, holds its final pose while a 80 × 80 region plays the heartbeat, then plays the pose frames in reverse to return to the wave. Both clips share their opening pose. The angle readout follows the camera through its changes in speed.

## Personalize the badge

Place the portrait and original mascot PNG in the Git-ignored `assets/private/poke_card/` directory. Set `CONTACT_NAME` locally to the display name and `CONTACT_PHONE` to the international number, including `+` and country code. The official RGB logo ZIP supplies the horizontal logo for the profile and the logo masks used by the firmware. From the repository root, generate the two brand files before packing the pages.

```sh
python3.12 -m venv build/poke-card-venv
build/poke-card-venv/bin/python -m pip install -r tools/poke_card/requirements.txt
build/poke-card-venv/bin/python tools/pack_poke_brand.py /path/to/POKE-logos.zip
build/poke-card-venv/bin/python tools/poke_card/pack.py \
  --photo assets/private/poke_card/portrait.jpg --name "$CONTACT_NAME" \
  --mascot assets/private/poke_card/mascot.png --phone "$CONTACT_PHONE"
```

`pack.py` generates `home.rgb565` and `contact.rgb565` for the firmware and a PNG preview of each page. To use an existing contact QR, replace `--phone "$CONTACT_PHONE"` with `--qr-image assets/private/poke_card/code.png`. Use `--font` to select a font or `--output` to choose a different output directory.

## Share a contact by NFC

To prepare the same name and number for NFC, run the following command.

```sh
python3 tools/poke_card/nfc.py --phone "$CONTACT_PHONE" --name "$CONTACT_NAME" --vcard-tag
```

The board's passive NTAG213 is programmed separately from the firmware. The NFC command prepares files under `build/poke-card/nfc/`. Use an NFC-capable phone or external writer to write one NDEF message and read it back. Choose `phone.ndef` to offer the phone number or `contact.ndef` to share a vCard on phones that support it. The same folder contains a portable `contact.vcf`. For a writer that accepts Type 2 user-data bytes, the matching `.tlv` starts at page 4. If you have a public contact page, `python3 tools/poke_card/nfc.py --url "$CARD_URL"` prepares an HTTPS link instead.

## Build and test

The STEP file, POKE description meshes and rendered assets stay local. Generate both clips before building firmware. See the [asset inventory](assets/README.md#poke-robotics-animations).

To regenerate the views, use the supplied STEP and a local checkout of the pinned robot-descriptions revision. [POKE robot model](https://github.com/songshuguifish/robot-descriptions/tree/6c5338e3ad530884491a3e76c8324c8dc7121087/models/poke_v0_3_1_simplified)

```sh
mkdir -p assets/models/body1014
cp "/path/to/本体1014.stp" assets/models/body1014/body1014.stp
git -C "/path/to/robot-descriptions" archive 6c5338e3ad530884491a3e76c8324c8dc7121087 \
  models/poke_v0_3_1_simplified/poke_v0_3_1_simplified.urdf \
  models/poke_v0_3_1_simplified/assets/visual | tar -x -C assets/models/body1014 --strip-components 1
python3.12 -m venv build/body1014-venv
build/body1014-venv/bin/python -m pip install -r tools/body1014/requirements.txt
build/body1014-venv/bin/python tools/body1014/render.py
```

Activate ESP-IDF 5.5.3 in the project directory and run the full gate.

```sh
./tools/validate.sh
```

The gate checks the frame geometry, hashes and clear margins, runs host tests, builds for the 8 MB ESP32-C3 and verifies the merged image at `build/FoloToy-AI-Passport-full.bin`.

## Desktop preview

After the firmware build has installed LVGL, the host renderer can capture the same screen and frame buffers used by the application. Exporting the PNG and animated GIF requires Pillow.

```sh
cmake -S tools/turntable_preview -B build/turntable-host
cmake --build build/turntable-host --parallel
mkdir -p build/turntable-preview
build/turntable-host/turntable_preview build/turntable-preview
python3 tools/turntable_preview/export.py
```

Open `build/turntable-preview/poke-robotics.gif` to see the splash, profile and robot gestures. Battery values in these captures are simulated.

## Flash the badge and game

The full gate prints the verified bundle directory under `build/pokewalk-bundles/`. In the active ESP-IDF environment, set `BUNDLE` to that directory and `ESPPORT` to the device's USB serial port. Run from the repository root.

```sh
python tools/pokewalk/check_bundle.py --verify "${BUNDLE:?}" &&
    (cd "$BUNDLE" && python -m esptool --chip esp32c3 --port "${ESPPORT:?}" write_flash @flash_args)
```

The five segments update the bootloader, partition table, badge, boot selection and game. With this layout, the save, Wi-Fi, identity and recovery regions are preserved. Write only an application image when the installed bootloader and partition table already match this layout and the other application is installed. Writing the merged image continuously from `0x0` overwrites the intervening data regions. [Flashing and stored data](docs/development/engineering/firmware-layout.md#flashing-and-stored-data)

On the board, choose a starter, save and return to the badge, then reopen the game and check that the starter is still there.
