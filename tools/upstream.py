# SPDX-License-Identifier: AGPL-3.0-only
"""Fetch the supported upstream GR IV release and verify all bytes before use."""

from __future__ import annotations

import json
import shutil
import subprocess
from pathlib import Path

from .common import REF, file_sha, from_sd_zip, manifest, read_zip, require

REPO = "ahonn/GRKit"
TAG = "v" + REF["version"]
ASSET = f"GRKit-{REF['version']}-gr4.zip"
DOWNLOAD = f"https://github.com/{REPO}/releases/download/{TAG}/{ASSET}"
API = f"https://api.github.com/repos/{REPO}/releases/latest"
SOURCE = f"https://github.com/{REPO}.git"


def fetch(url, dst, limit):
    require(
        shutil.which("curl"),
        "curl is required to download GRKit. You may also supply --grkit-zip.",
    )
    subprocess.run(
        [
            "curl",
            "--disable",
            "--silent",
            "--show-error",
            "--fail",
            "--location",
            "--proto",
            "=https",
            "--proto-redir",
            "=https",
            "--max-redirs",
            "5",
            "--connect-timeout",
            "20",
            "--max-time",
            "180",
            "--retry",
            "2",
            "--max-filesize",
            str(limit),
            "--user-agent",
            "Ricoh-AI-Autofocus/1",
            "--output",
            str(dst),
            "--",
            url,
        ],
        check=True,
    )
    require(0 < dst.stat().st_size <= limit, "Unexpected download size")


def check_latest(meta):
    latest = meta.get("tag_name", "unknown")
    require(
        latest == TAG and not meta.get("prerelease") and not meta.get("draft"),
        f"Latest GRKit is {latest}. Only {TAG} has been validated. Review compatibility before using --pinned.",
    )
    candidates = [a for a in meta.get("assets", []) if a.get("name") == ASSET]
    require(
        len(candidates) == 1 and candidates[0].get("browser_download_url") == DOWNLOAD,
        "Unexpected release asset",
    )
    digest = candidates[0].get("digest")
    require(
        not digest or digest == "sha256:" + REF["grkit_zip_sha256"],
        "The upstream archive digest changed",
    )


def official(path):
    require(
        path.is_file()
        and path.stat().st_size <= 16 * 1024**2
        and file_sha(path) == REF["grkit_zip_sha256"],
        f"Expected the unchanged official {ASSET}. See reference.json.",
    )
    ver = json.loads(read_zip(path, ["RELEASE.JSON"])["RELEASE.JSON"])
    require(
        ver["camera"] == "gr4"
        and REF["firmware"] in ver["firmware"]
        and ver["version"] == REF["version"],
        "Wrong official camera or release",
    )
    inputs = from_sd_zip(path, REF["grkit_files"])
    require(
        manifest(inputs) == REF["grkit_files"], "Unexpected GRKit installation files"
    )
    return inputs


def get(work, local=None, pinned=False):
    if local is not None:
        return official(Path(local))
    if not pinned:
        print("Checking latest GRKit release…", flush=True)
        fetch(API, work / "latest.json", 1024**2)
        check_latest(json.loads((work / "latest.json").read_bytes()))
    print("Downloading and verifying " + ASSET, flush=True)
    dst = work / ASSET
    fetch(DOWNLOAD, dst, 16 * 1024**2)
    return official(dst)
