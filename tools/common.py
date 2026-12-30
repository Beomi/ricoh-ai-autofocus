# SPDX-License-Identifier: AGPL-3.0-only
"""Closed file lists, reference checks and I/O shared by the builder and card tool."""

from __future__ import annotations

import hashlib
import json
import os
import stat
import zipfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
REF = json.loads((ROOT / "reference.json").read_text(encoding="utf-8"))
MODE_KEY = zlib.crc32(b"TENAF.MODE") % 1_000_000_000
MODES = {"B": 3, "M": 4}
STATE = "GRKIT/STATE.TXT"
ACTIVATION = ("00078560.636", "DEVELOP.MOD")
SHARED = ("SCRIPT/STARTUP.TTL", "SCRIPT/GRKIT/FRESH.TXT")
SCRIPTS = REF["payload"]


class SetupError(RuntimeError):
    """Refuse to stage or write an unrecognized setup."""


def require(ok, message):
    if not ok:
        raise SetupError(message)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def file_sha(file):
    h = hashlib.sha256()
    with file.open("rb") as f:
        for block in iter(lambda: f.read(1024**2), b""):
            h.update(block)
    return h.hexdigest()


def manifest(files):
    return {k: sha(v) for k, v in sorted(files.items())}


def save(file, data):
    file.parent.mkdir(parents=True, exist_ok=True)
    with file.open("xb") as f:
        f.write(data)
        f.flush()
        os.fsync(f.fileno())


def save_json(p, obj):
    save(
        p,
        (json.dumps(obj, indent=2, ensure_ascii=False, sort_keys=True) + "\n").encode(
            "utf-8"
        ),
    )


def read_zip(path, paths, limit=4 * 1024 * 1024):
    """Read exact, caller-supplied names into memory, never extract a ZIP tree."""
    require(len(set(paths)) == len(paths), "Duplicate input names")
    with zipfile.ZipFile(path) as z:
        names = {n.casefold() for n in paths}
        entries = [v for v in z.infolist() if v.filename.casefold() in names]
        require(
            len(entries) == len(paths) and {v.filename for v in entries} == set(paths),
            "Missing or ambiguous ZIP entry",
        )
        for v in entries:
            require(
                not stat.S_ISLNK(v.external_attr >> 16)
                and not v.is_dir()
                and v.file_size <= limit,
                "Unsupported ZIP entry",
            )
        return {n: z.read(n) for n in paths}


def from_sd_zip(path, names):
    return {
        k[8:]: v for k, v in read_zip(path, ["SD_ROOT/" + n for n in names]).items()
    }


def setting(mode):
    require(mode in MODES, "Choose B (display only) or M (display and AF)")
    return f"{MODE_KEY}\r\n{MODES[mode]}\r\n".encode("ascii")


def expected(mode, enable):
    result = {**SCRIPTS, STATE: sha(setting(mode))}
    if enable:
        result.update({k: REF["grkit_files"][k] for k in ACTIVATION})
    return result


def verify_payload(files, mode, enable):
    want = expected(mode, enable)
    got = manifest(files)
    bad = sorted(k for k in set(got) | set(want) if want.get(k) != got.get(k))
    require(
        not bad, "Not the verified AI Autofocus release. Mismatched files: " + ", ".join(bad)
    )
    require(
        files["SCRIPT/GRKIT/PACKAGE.TXT"] == b"TENAF.GRM\n", "Unexpected module list"
    )
    require(len(files) == 13 + 2 * int(enable), "Unexpected file count")
    return got


def inventory(root):
    """Only enumerate the explicit local staging tree. Never follow symlinks."""
    require(
        root.is_dir() and not root.is_symlink(), f"Invalid staging directory: {root}"
    )
    out = {}
    for item in root.rglob("*"):
        require(not item.is_symlink(), f"Symlink in staging tree: {item.name}")
        k = item.relative_to(root).as_posix()
        if item.is_dir():
            require(
                k in ("SCRIPT", "SCRIPT/GRKIT", "SCRIPT/GRKIT/MODULES", "GRKIT"),
                f"Unexpected directory: {k}",
            )
            continue
        require(
            k in SCRIPTS or k in ACTIVATION or k == STATE,
            f"Unexpected staged file: {k}",
        )
        require(
            item.is_file() and item.stat().st_size <= 2 * 1024**2,
            "Not a regular AI Autofocus file",
        )
        out[k] = item.read_bytes()
    return out


def load_stage(folder):
    info = json.loads((folder / "manifest.json").read_text(encoding="utf-8"))
    require(
        info["target"] == REF["target"]
        and info["sd"] == 13
        and info["weights"] == REF["sd13_model_sha256"]
        and info["grkit"] == REF["version"],
        "Wrong project or build",
    )
    require(
        type(info["enable_scripts"]) is bool and info["mode"] in MODES,
        "Unknown settings",
    )
    files = inventory(folder / "SD_ROOT")
    require(
        verify_payload(files, info["mode"], info["enable_scripts"]) == info["files"],
        "Stage manifest mismatch",
    )
    return info, files
