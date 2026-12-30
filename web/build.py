# SPDX-License-Identifier: AGPL-3.0-only
"""Build the static site, or a separate private, offline installer."""

import argparse
import base64
import gzip
import hashlib
import json
import subprocess
import sys
from pathlib import Path

WEB = Path(__file__).resolve().parent
ROOT = WEB.parent
sys.path.insert(0, str(ROOT))
from tools.common import MODES, REF, load_stage, require, setting, sha


def encode(data):
    return base64.b64encode(data).decode("ascii")


def html(hashes, local=None):
    ref = {
        key: REF[key]
        for key in ("payload", "grkit_files", "sd13_archive_sha256", "firmware_sha256")
    }
    ref["settings"] = {
        m: {"text": setting(m).decode(), "hash": sha(setting(m))} for m in MODES
    }
    ref["assets"] = hashes
    script = "\n".join(
        [
            "const ref = " + json.dumps(ref),
            "const localPackage = " + json.dumps(local),
            (WEB / "installer.mjs").read_text(),
            (WEB / "app.mjs").read_text(),
        ]
    )
    page = (WEB / "index.html").read_text()
    if local:
        page = page.replace("connect-src 'self'", "connect-src 'none'")
    return (
        page.replace("@CAMERA@", encode((WEB / "camera.svg").read_bytes()))
        .replace("@CSS@", (WEB / "style.css").read_text())
        .replace("@HASH@", encode(hashlib.sha256(script.encode()).digest()))
        .replace("@JS@", script)
    ).encode()


def site():
    manifest = json.loads((WEB / "compiler/assets.json").read_text())
    assets = {}
    for name, expected in manifest.items():
        path = ROOT / ".cache/browser" / name
        content = (
            path.read_bytes()
            if path.exists()
            else subprocess.check_output(
                ["git", "show", "origin/gh-pages:" + name], cwd=ROOT
            )
        )
        raw = gzip.decompress(content) if name.endswith(".gz") else content
        require(sha(raw) == expected, "Build tool mismatch: " + name)
        assets[name] = content
    hashes = {k[:-3]: v for k, v in manifest.items() if k.endswith(".gz")}
    assets.update(
        {
            "index.html": html(hashes),
            "installer.mjs": (WEB / "installer.mjs").read_bytes(),
            "worker.mjs": (WEB / "compiler/worker.mjs").read_bytes(),
            "compile.mjs": (WEB / "compiler/compile.mjs").read_bytes(),
            "LICENSE.txt": (ROOT / "LICENSE").read_bytes(),
            "NOTICE.md": (ROOT / "NOTICE.md").read_bytes(),
            ".nojekyll": b"",
        }
    )
    dest = ROOT / "dist"
    dest.mkdir(exist_ok=True)
    require(not dest.is_symlink(), "Unexpected dist symlink")
    for item in dest.iterdir():
        require(
            item.name in assets and item.is_file() and not item.is_symlink(),
            "Unexpected file in dist: " + item.name,
        )
    for name, data in assets.items():
        require(Path(name).name == name and name not in (".", ".."), "Bad asset name")
        (dest / name).write_bytes(data)
    print(f"Built {len(assets)} public files in {dest}")


def offline(stage):
    info, files = load_stage(stage)
    require(
        info["enable_scripts"], "Prepare with --enable-scripts to support both flows"
    )
    dest = stage / "TENAF-offline.html"
    with dest.open("xb") as f:
        dest.chmod(0o600)
        f.write(html({}, {k: encode(v) for k, v in files.items()}))
    print(f"Private installer. Keep local: {dest}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--offline", type=Path, metavar="STAGE")
    args = parser.parse_args()
    if args.offline:
        offline(args.offline)
    else:
        site()
