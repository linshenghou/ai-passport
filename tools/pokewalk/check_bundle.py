#!/usr/bin/env python3
"""Check both app images and retain a segmented, save-preserving update for this badge."""
import argparse
import errno
import hashlib
from io import BytesIO
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory

from esptool.bin_image import ESP32C3FirmwareImage

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from archive_firmware import (APP, FULL_BIN, application_descriptor, parse_flash_args,
                              read_artifact, safe_path)
from verify_firmware import parse_partition_table

GAME = "PokeWalk"
BADGE_ELF = f"{APP}.elf"
GAME_ELF = f"pokewalk-build/{GAME}.elf"
GAME_BUILD_BIN = f"pokewalk-build/{GAME}.bin"
TABLE = "partition_table/partition-table.bin"
BOOT = "bootloader/bootloader.bin"
# These are integration requirements particular to PokeWalk. Its restore and
# save-bank code checks addresses, not just partition names or available size.
LAYOUT = {
    "nvs":            (1, 2,     0x009000, 0x006000),
    "phy_init":       (1, 1,     0x00F000, 0x001000),
    "factory":        (0, 0,     0x010000, 0x340000),
    "otadata":        (1, 0,     0x350000, 0x002000),
    "cardid":         (1, 2,     0x356000, 0x004000),
    "save_restore":   (1, 0x40,  0x360000, 0x010000),
    "wifi_config":    (1, 2,     0x370000, 0x006000),
    "pokewalk_store": (1, 0x41,  0x380000, 0x020000),
    "pokewalk":       (0, 0x10,  0x3A0000, 0x360000),
    "recovery":       (0, 0x20,  0x700000, 0x100000),
}


def check_layout(table):
    partitions, md5 = parse_partition_table(table)
    actual = {p.label: (p.kind, p.subtype, p.offset, p.size) for p in partitions}
    if not md5 or len(partitions) != len(LAYOUT) or actual != LAYOUT:
        raise ValueError("unexpected combined app, save, OTA or recovery partition layout")


def check_app(image, elf, project):
    descriptor = application_descriptor(image)
    if descriptor["project_name"] != project or not descriptor["idf_version"].startswith("v5.5.3"):
        raise ValueError(f"unexpected {project} application descriptor: {descriptor}")
    if (len(elf) < 52 or elf[:6] != b"\x7fELF\x01\x01" or elf[18:20] != b"\xf3\x00"
            or descriptor["embedded_elf_sha256"] != hashlib.sha256(elf).hexdigest()):
        raise ValueError(f"{project} ELF does not match its ESP32-C3 image")
    parsed = ESP32C3FirmwareImage(BytesIO(image))
    if parsed.chip_id != parsed.ROM_LOADER.IMAGE_CHIP_ID:
        raise ValueError(f"{project} is not an ESP32-C3 image")
    if (not parsed.append_digest or parsed.calc_digest != parsed.stored_digest
            or parsed.data_length + 32 != len(image) or parsed.checksum != parsed.calculate_checksum()):
        raise ValueError(f"{project} failed ESP image checksum, length or SHA-256 validation")
    return descriptor


def inspect(directory):
    args = read_artifact(directory, "flash_args")
    offsets = parse_flash_args(args)
    by_address = {address: name for name, address in offsets.items()}
    ota = LAYOUT["otadata"][2]
    game = LAYOUT["pokewalk"][2]
    if (len(offsets) != 5 or set(by_address) != {0, 0x8000, 0x10000, ota, game}
            or by_address[0] != BOOT or by_address[0x8000] != TABLE
            or by_address[0x10000] != f"{APP}.bin"):
        raise ValueError("flash_args must write only the bootloader, partition table, badge, OTA data and game")
    files = {name: read_artifact(directory, name) for name in offsets}
    files["flash_args"] = args
    for name in (GAME_ELF, BADGE_ELF):
        files[name] = read_artifact(directory, name)
    check_layout(files[TABLE])
    if (len(files[BOOT]) > 0x8000 or len(files[TABLE]) > 0x1000
            or len(files[by_address[0x10000]]) > LAYOUT["factory"][3]
            or len(files[by_address[game]]) > LAYOUT["pokewalk"][3]):
        raise ValueError("a flash segment exceeds its destination")
    if files[by_address[ota]] != b"\xff" * LAYOUT["otadata"][3]:
        raise ValueError("OTA data must be erased so a fresh install boots the badge")
    apps = {APP: check_app(files[f"{APP}.bin"], files[BADGE_ELF], APP),
            GAME: check_app(files[by_address[game]], files[GAME_ELF], GAME)}
    # IDF's default merge ends at the last app byte. Enforce erased gaps and
    # reconstruct the identity even when only the segmented update is available.
    merged = bytearray(b"\xff" * (game + len(files[by_address[game]])))
    for name, offset in offsets.items():
        merged[offset:offset + len(files[name])] = files[name]
    manifest = {
        "schema": 1,
        "full_bin_sha256": hashlib.sha256(merged).hexdigest(),
        "applications": apps,
        "segments": offsets,
        "files": {name: {"size": len(raw), "sha256": hashlib.sha256(raw).hexdigest()}
                  for name, raw in files.items()},
    }
    return manifest, files, merged


def verify_saved(directory):
    directory = safe_path(directory)
    manifest, _, _ = inspect(directory)
    if (directory.name != manifest["full_bin_sha256"]
            or json.loads(read_artifact(directory, "manifest.json")) != manifest):
        raise ValueError("segmented bundle identity or artifact manifest mismatch")
    return manifest


def create(build, output_root):
    build, output_root = safe_path(build), safe_path(output_root)
    manifest, files, merged = inspect(build)
    game_filename = next(k for k, v in manifest["segments"].items() if v == LAYOUT["pokewalk"][2])
    if game_filename != GAME_BUILD_BIN and files[game_filename] != read_artifact(build, GAME_BUILD_BIN):
        raise ValueError("game segment differs from the nested build's app image")
    if read_artifact(build, FULL_BIN) != merged:
        raise ValueError("merged bytes do not match the five verified segments and their padding")
    destination = safe_path(output_root / manifest["full_bin_sha256"])

    def check_existing():
        if verify_saved(destination) != manifest:
            raise ValueError("existing segmented archive belongs to a different build")

    if destination.exists():
        check_existing()
        return destination
    output_root.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=output_root, prefix=".bundle-") as staging:
        stage = Path(staging) / destination.name
        stage.mkdir(mode=0o700)
        for name, data in files.items():
            target = stage / name
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
        (stage / "manifest.json").write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n")
        verify_saved(stage)
        try:
            stage.rename(destination)
        except OSError as exc:
            if exc.errno not in (errno.EEXIST, errno.ENOTEMPTY):
                raise
            check_existing()
    return destination


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build_dir", type=Path, nargs="?")
    parser.add_argument("--output-root", type=Path)
    parser.add_argument("--verify", type=Path, metavar="BUNDLE")
    args = parser.parse_args()
    if args.verify and args.build_dir is None and args.output_root is None:
        verify_saved(args.verify)
        print(f"Verified badge and PokeWalk segmented bundle: {args.verify}")
    elif args.build_dir and args.output_root and not args.verify:
        print(f"Verified badge and PokeWalk segmented bundle: {create(args.build_dir, args.output_root)}")
    else:
        parser.error("provide BUILD_DIR --output-root DIR or --verify BUNDLE")


if __name__ == "__main__":
    main()
