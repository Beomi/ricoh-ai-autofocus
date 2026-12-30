# SPDX-License-Identifier: AGPL-3.0-only
"""Swap only the SD application. Back up, re-read and roll back verified changes."""

from __future__ import annotations

import json
import os
import re
import uuid
import zipfile
from datetime import UTC, datetime
from pathlib import Path

from . import mac
from .common import (
    ACTIVATION,
    SCRIPTS,
    SetupError,
    file_sha,
    load_stage,
    manifest,
    require,
    save,
    save_json,
)

TOP = ("SCRIPT", "GRKIT", *ACTIVATION)
ALLOWED = set(TOP) | {"._" + n for n in TOP}
RESERVE = 32 * 1024**2


def inventory(root):
    """Only inspect owned top-level names. DCIM and all other folders are out of scope."""
    result = {}
    for item in sorted(root.iterdir()):
        if item.name.upper() not in ALLOWED:
            continue
        require(
            item.name in ALLOWED and not item.is_symlink(),
            "Nonstandard SD path: " + item.name,
        )
        if item.name in ("SCRIPT", "GRKIT"):
            require(item.is_dir(), "Expected a directory: " + item.name)
            paths = [item, *sorted(item.rglob("*"))]
        else:
            paths = [item]
        for path in paths:
            require(not path.is_symlink(), "Refusing links inside SD settings")
            name = path.relative_to(root).as_posix()
            if path.is_dir():
                require(
                    item.name in ("SCRIPT", "GRKIT"),
                    "Directory in place of a boot file",
                )
                result[name + "/"] = None
            else:
                require(path.is_file(), "Unexpected file type on the card")
                result[name] = file_sha(path)
    return result


def tree(files):
    d = manifest(files)
    for name in files:
        for p in Path(name).parents:
            if p != Path("."):
                d[p.as_posix() + "/"] = None
    return d


def backup_on_mac(root, current, directory, backup_id):
    """Retain a second copy outside the card, never under the code checkout."""
    if not current:
        return None
    dest = directory.expanduser()
    base = dest.resolve()
    require(
        not base.is_relative_to(root.resolve())
        and not base.is_relative_to(Path("/Volumes")),
        "Choose a local backup location",
    )
    dest.mkdir(parents=True, mode=0o700, exist_ok=True)
    when = datetime.now(UTC).strftime("%Y%m%dT%H%M%S")
    path = dest / f"{when}-{backup_id}-{uuid.uuid4().hex[:8]}.zip"
    with zipfile.ZipFile(
        path,
        "x",
        compression=zipfile.ZIP_DEFLATED,
        allowZip64=True,
        strict_timestamps=False,
    ) as z:
        for k, v in current.items():
            if v is None:
                z.writestr(k, b"")
            else:
                z.write(root / k, k)
    with zipfile.ZipFile(path) as z:
        require(
            len(z.namelist()) == len(current) and set(z.namelist()) == set(current),
            "Backup is incomplete",
        )
        for k, v in current.items():
            if v is None:
                continue
            import hashlib

            h = hashlib.sha256()
            with z.open(k) as f:
                for chunk in iter(lambda: f.read(1024**2), b""):
                    h.update(chunk)
            require(h.hexdigest() == v, "Mac backup differs: " + k)
    print(f"Local backup verified: {path}")
    return path


def collision(root, activate):
    bins = [
        p
        for p in root.iterdir()
        if p.name.casefold().endswith(".bin") and not p.name.startswith("._")
    ]
    if bins:
        require(
            not activate,
            "Remove root .bin files from the card before MENU activation. No firmware update is required.",
        )
        print(
            "Warning: root .bin files found. Only start normally. Never hold MENU with firmware files on the card."
        )


def move_one(source, dest, name):
    """macOS can rename AppleDouble files implicitly. Always move the owner first."""
    a, b = source / name, dest / name
    require(not b.exists() and not b.is_symlink(), f"Destination exists: {name}")
    a.rename(b)


def transfer(src, dst, names, log):
    for name in names:
        for member in (name, "._" + name):
            if (src / member).exists():
                move_one(src, dst, member)
                log.append((src, dst, member))


def rollback(log):
    # Reverse by owner to keep implicit companion-file renames consistent.
    for src, dst, name in reversed(log):
        if name.startswith("._") and (dst / name[2:]).exists():
            continue
        if (dst / name).exists():
            move_one(dst, src, name)
            if not name.startswith("._") and (dst / ("._" + name)).exists():
                move_one(dst, src, "._" + name)


def next_name(root):
    for i in range(1, 1000):
        name = f"AF13B{i:03}"
        if not (root / name).exists() and not (root / name).is_symlink():
            return name
    raise SetupError("No free AF13 backup name")


def swap(card, stage, saved, prior, desired):
    card.guard(write=True)
    root = card.root
    require(
        inventory(root) == prior and inventory(stage) == desired,
        "Configuration changed since staging",
    )
    require(not list(saved.iterdir()), "Backup is not empty")
    log = []
    try:
        transfer(root, saved, TOP, log)
        require(
            inventory(saved) == prior and not inventory(root),
            "Old setup failed readback",
        )
        transfer(stage, root, reversed(TOP), log)
        require(
            inventory(root) == desired and inventory(saved) == prior,
            "New setup failed readback",
        )
        os.sync()
        card.guard(write=True)
    except BaseException:
        card.guard(write=True)
        rollback(log)
        os.sync()
        require(
            inventory(root) == prior,
            "Rollback needs attention. Leave the camera off and use the Mac backup.",
        )
        print("Previous setup restored after interruption.")
        raise


def verify_and_eject(card, desired, saved=None, prior=None):
    card.remount()
    require(
        inventory(card.root) == desired,
        "Read-only verification failed. Do not use the card yet.",
    )
    if saved is not None:
        require(
            inventory(saved) == prior,
            "The saved copy on the card differs. Keep the local backup.",
        )
    card.eject()
    print("Read-only verification and safe eject completed.")


def replace(card, prior, desired, files, source=None, backup_dir=None):
    """Install a staged payload or restore an earlier setup. Do not merge trees."""
    root = card.root
    need = RESERVE + sum(map(len, files.values()))
    card.guard(write=True, space=need)
    name = next_name(root)
    location = root / name
    backup_on_mac(root, prior, backup_dir or Path.home() / "TENAF-backups", name)
    card.guard(write=True, space=need)
    require(inventory(root) == prior, "Input changed during backup")
    location.mkdir()
    saved = location / "BEFORE"
    saved.mkdir()
    if source is None:
        stage = location / "STAGING"
        stage.mkdir()
        for key, data in files.items():
            save(stage / key, data)
    else:
        stage = source
    info = {
        "format": 1,
        "volume": card.uuid,
        "before": prior,
        "after": desired,
        "sd": 13,
    }
    save_json(location / "CONTENTS.JSON", info)
    swap(card, stage, saved, prior, desired)
    save(location / "DONE.TXT", b"TENAF SD 13\n")
    os.sync()
    print(f"Previous setup on the card: {name}/BEFORE")
    verify_and_eject(card, desired, saved, prior)
    return name


def install(card, folder, apply=False, allow_replace=False, backup_dir=None):
    config, files = load_stage(folder)
    root = card.root
    require(
        not folder.resolve().is_relative_to(root.resolve()),
        "The source must be on your computer",
    )
    card.guard()
    collision(root, config["enable_scripts"])
    prior = inventory(root)
    desired = tree(files)
    print(
        f"Target: regular GR IV 1.21 · AI Autofocus · mode {config['mode']} · activation: {config['enable_scripts']}"
    )
    print(
        "Write only:",
        ", ".join(k for k in TOP if any(p.split("/")[0] == k for p in files)),
    )
    if prior == desired:
        print("Already installed. All files match.")
        if apply:
            verify_and_eject(card, desired)
        return
    if prior:
        print(
            "Existing startup/settings detected. A replacement archives both SCRIPT and GRKIT, including presets."
        )
    if not apply:
        print(
            "Preview only. Use --apply"
            + (" --replace" if prior else "")
            + " after confirming the card."
        )
        return
    require(
        not prior or allow_replace,
        "Existing configuration found. Preview, then use --replace with --apply if intended.",
    )
    return replace(card, prior, desired, files, backup_dir=backup_dir)


def restore(card, name, apply=False, backup_dir=None):
    card.guard()
    require(
        re.fullmatch(r"AF13B[0-9]{3}", name), "Use the exact backup ID, e.g. AF13B001"
    )
    where = card.root / name
    src = where / "BEFORE"
    require(
        where.is_dir()
        and not where.is_symlink()
        and src.is_dir()
        and not src.is_symlink(),
        "Missing backup",
    )
    for k in ["CONTENTS.JSON", "DONE.TXT"]:
        f = where / k
        require(
            f.is_file() and not f.is_symlink() and f.stat().st_size <= 8 * 1024**2,
            "Invalid backup metadata",
        )
    info = json.loads((where / "CONTENTS.JSON").read_text())
    require(
        info["format"] == 1 and info["sd"] == 13 and info["volume"] == card.uuid,
        "Not a TENAF backup for this card",
    )
    require((where / "DONE.TXT").read_bytes() == b"TENAF SD 13\n", "Incomplete backup")
    desired = inventory(src)
    require(desired == info["before"], "Backup is missing, changed or already restored")
    prior = inventory(card.root)
    # A normal boot removes FRESH.TXT and writes logs/settings. Validate
    # the immutable runtime instead of comparing those mutable files.
    require(
        all(
            prior.get(k) == v
            for k, v in SCRIPTS.items()
            if not k.endswith("/FRESH.TXT")
        ),
        "The active installation no longer matches AI Autofocus. Use your verified backup manually.",
    )
    collision(card.root, any(k in desired for k in ACTIVATION))
    print(
        f"Restore {name}: {sum(v is not None for v in desired.values())} previous files. Camera settings are separate."
    )
    if not apply:
        print("Preview only. Use --apply to restore and eject.")
        return
    return replace(card, prior, desired, {}, source=src, backup_dir=backup_dir)


def card_command(args):
    card = mac.select(args.card)
    if args.command == "install":
        install(card, args.out, args.apply, args.replace)
    elif args.command == "restore":
        restore(card, args.backup, args.apply)
    else:
        _, files = load_stage(args.out)
        require(
            inventory(card.root) == tree(files),
            "Card contents differ from the prepared folder",
        )
        print("Card matches the pre-boot folder. No changes made.")
