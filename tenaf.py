#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Prepare, inspect and install Ricoh AI Autofocus on a regular GR IV 1.21 SD card."""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
import zipfile
from pathlib import Path

from tools.build import prepare
from tools.common import MODES, SetupError, load_stage


def parser():
    p = argparse.ArgumentParser(description=__doc__)
    sub = p.add_subparsers(dest="command", required=True)
    b = sub.add_parser("prepare", help="build and verify a folder on your computer")
    group = b.add_mutually_exclusive_group(required=True)
    group.add_argument(
        "--firmware",
        type=Path,
        help="local unmodified GR IV 1.21 ZIP or fwdc248b.bin, read only",
    )
    group.add_argument(
        "--package", type=Path, help="owner-supplied prebuilt AI Autofocus package ZIP"
    )
    b.add_argument(
        "--mode",
        choices=MODES,
        default="B",
        help="B: display only (default). M: display and AF",
    )
    b.add_argument(
        "--enable-scripts",
        action="store_true",
        help="include the two official files for first-time MENU activation",
    )
    b.add_argument(
        "--pinned",
        action="store_true",
        help="download the verified v1.8.2 directly instead of asking GitHub for latest",
    )
    b.add_argument(
        "--grkit-zip", type=Path, help="use a local official GRKit v1.8.2 GR IV archive"
    )
    b.add_argument(
        "--source",
        type=Path,
        help="existing upstream Git repository containing the pinned tag",
    )
    b.add_argument(
        "--offline",
        action="store_true",
        help="use a local ZIP, Git clone and Cargo cache",
    )
    b.add_argument("--clang", default="clang")
    b.add_argument("--lld", help="optional path to ld.lld")
    inspect = sub.add_parser("check", help="validate a prepared folder without a card")
    install = sub.add_parser(
        "install", help="preview or install onto a mounted macOS SD card"
    )
    verify = sub.add_parser(
        "verify", help="verify a newly installed card before camera boot"
    )
    restore = sub.add_parser(
        "restore", help="preview or undo a previous installation on the same card"
    )
    for a in [b, inspect, install, verify]:
        a.add_argument(
            "--out",
            type=Path,
            default=Path("out"),
            help="prepared folder (default: ./out)",
        )
    for a in [install, verify, restore]:
        a.add_argument(
            "--card",
            required=True,
            type=Path,
            help="exact mounted removable card root under /Volumes",
        )
    for a in [install, restore]:
        a.add_argument(
            "--apply",
            action="store_true",
            help="write the verified plan, then verify and eject. Default is preview",
        )
    install.add_argument(
        "--replace",
        action="store_true",
        help="back up an existing script setup and replace it",
    )
    restore.add_argument(
        "--backup", required=True, help="on-card backup name printed at installation"
    )
    return p


def main(argv=None):
    os.umask(0o077)
    p = parser()
    args = p.parse_args(argv)
    try:
        if args.command == "prepare":
            prepare(args)
        elif args.command == "check":
            info, files = load_stage(args.out)
            print(
                f"Verified {len(files)} files · {info['target']} · {info['mode']} · activation: {info['enable_scripts']}"
            )
        else:
            from tools.card import card_command

            card_command(args)
    except (
        SetupError,
        ValueError,
        OSError,
        KeyError,
        subprocess.CalledProcessError,
        zipfile.BadZipFile,
    ) as exc:
        print("TENAF stopped:", exc, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
