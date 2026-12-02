#!/usr/bin/env python3
"""Build the pinned upstream game in an isolated ESP-IDF project."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
UPSTREAM = "https://github.com/Luobata/ESP32-PokemonGo.git"
REVISION = "e1986592c5cd93ea40099098c381d0a8113ebb0a"


def run(*args, **kwargs):
    return subprocess.run(args, check=True, **kwargs)


def source_cache():
    cache = ROOT / "build" / "pokewalk-upstream"
    cache.parent.mkdir(parents=True, exist_ok=True)
    if not cache.exists():
        with tempfile.TemporaryDirectory(dir=cache.parent) as tmp:
            checkout = Path(tmp) / "upstream"
            run("git", "init", "--quiet", checkout)
            run("git", "-C", checkout, "remote", "add", "origin", UPSTREAM)
            run("git", "-C", checkout, "config", "remote.origin.promisor", "true")
            run("git", "-C", checkout, "config", "remote.origin.partialclonefilter", "blob:none")
            run("git", "-C", checkout, "fetch", "--depth=1", "--filter=blob:none", "origin", REVISION)
            try:
                checkout.rename(cache)
            except OSError:
                if not cache.is_dir():
                    raise
    run("git", "-C", cache, "cat-file", "-e", REVISION + "^{commit}")
    return cache


def prepare(build_dir):
    # Materialize committed blobs only. Local upstream edits never enter a release.
    source = build_dir / "pokewalk-source"
    with tempfile.TemporaryDirectory(dir=build_dir) as staging:
        stage = Path(staging)
        # Parallel badge builds can share the object cache and still have separate indexes.
        git_env = dict(os.environ, GIT_INDEX_FILE=str(stage / "upstream.index"))
        run("git", "-C", stage, "--git-dir", source_cache() / ".git", "--work-tree", stage,
            "restore", f"--source={REVISION}", "--worktree", "--ignore-skip-worktree-bits",
            "--", "firmware", "assets", env=git_env)
        # An independent git directory keeps git apply relative to the staged project.
        run("git", "init", "--quiet", stage)
        run("git", "-C", stage, "apply", Path(__file__).with_name("badge-return.patch").resolve())
        shutil.copyfile(ROOT / "partitions.csv", stage / "firmware/partitions.csv")
        for directory in ("assets", "firmware"):
            shutil.copytree(stage / directory, source / directory, dirs_exist_ok=True)
    return source / "firmware"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, required=True)
    args = parser.parse_args()
    build_dir = args.build_dir.resolve()
    project = prepare(build_dir)
    game_build = build_dir / "pokewalk-build"
    env = os.environ.copy()
    # The parent gate exports the badge defaults. The game needs its own Wi-Fi,
    # audio, memory and save configuration.
    env.pop("SDKCONFIG", None)
    env.pop("SDKCONFIG_DEFAULTS", None)
    run(sys.executable, Path(env["IDF_PATH"]) / "tools/idf.py", "-C", project,
        "-B", game_build, "-D", f"SDKCONFIG={game_build / 'sdkconfig'}",
        "-D", f"SDKCONFIG_DEFAULTS={project / 'sdkconfig.defaults'}",
        "-D", "CONFIG_POKEWALK_DEBUG_KEYS=OFF", "-D", f"PROJECT_VER={REVISION[:12]}",
        "app", env=env)


if __name__ == "__main__":
    main()
