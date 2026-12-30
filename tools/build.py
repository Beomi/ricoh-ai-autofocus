# SPDX-License-Identifier: AGPL-3.0-only
"""Build the reviewed GR IV 1.21 SD application on the owner's computer."""

from __future__ import annotations

import importlib.util
import json
import os
import shlex
import shutil
import stat
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path, PurePosixPath

from . import upstream
from .common import (
    ACTIVATION,
    REF,
    ROOT,
    SCRIPTS,
    SHARED,
    STATE,
    file_sha,
    from_sd_zip,
    load_stage,
    manifest,
    require,
    save,
    save_json,
    setting,
    verify_payload,
)

SPARSE = [
    "crates",
    "resources",
    "runtime",
    "tests",
    "modules",
    "effects/sources",
    "fastboot/releases",
    "web/src/generated",
]
OFFICIAL_FILE = "fwdc248b.bin"


def firmware_file(path, work):
    """Accept just the exact stock input. Never open that input for writing."""
    require(path.is_file(), f"Firmware input not found: {path}")
    candidate = path
    if path.suffix.lower() == ".zip":
        with zipfile.ZipFile(path) as z:
            items = [
                v
                for v in z.infolist()
                if PurePosixPath(v.filename).name.casefold() == OFFICIAL_FILE
            ]
            require(
                len(items) == 1,
                "Expected exactly one fwdc248b.bin in the official GR IV archive",
            )
            row = items[0]
            require(
                not row.is_dir()
                and not stat.S_ISLNK(row.external_attr >> 16)
                and row.file_size == 38917288,
                "Unexpected GR IV firmware ZIP member",
            )
            candidate = work / OFFICIAL_FILE
            save(candidate, z.read(row))
    require(
        candidate.stat().st_size == 38917288
        and file_sha(candidate) == REF["firmware_sha256"],
        "This is not the verified GR IV 1.21 input. No card was written.",
    )
    return candidate.resolve()


def check_inputs():
    require(
        file_sha(ROOT / "weights/sd13.npz") == REF["sd13_model_sha256"],
        "The AI Autofocus model was changed",
    )
    for path, h in REF["source_files"].items():
        p = ROOT / path
        require(
            p.is_file() and not p.is_symlink() and file_sha(p) == h,
            "Unexpected source: " + path,
        )
    present = {
        p.relative_to(ROOT).as_posix()
        for p in (ROOT / "src").rglob("*")
        if p.is_file() and p.name != ".DS_Store"
    }
    require(
        present == {p for p in REF["source_files"] if p.startswith("src/")},
        "Extra or missing files in src/",
    )


def find_lld(work, explicit):
    if explicit:
        return os.path.abspath(explicit) if os.sep in explicit else explicit
    if importlib.util.find_spec("ziglang") is not None:
        shim = work / "ld.lld"
        save(
            shim,
            (
                "#!/bin/sh\nexec "
                + shlex.quote(sys.executable)
                + ' -m ziglang ld.lld "$@"\n'
            ).encode(),
        )
        shim.chmod(0o700)
        return str(shim)
    path = shutil.which("ld.lld")
    require(
        path,
        "Install ziglang==0.14.1 with this Python or provide --lld /path/to/ld.lld",
    )
    return path


def checkout(work, local):
    dst = work / "upstream"

    def git(*args, capture=False):
        res = subprocess.run(
            ["git", "-c", "core.autocrlf=false", *args],
            check=True,
            capture_output=capture,
            text=True,
        )
        return res.stdout.strip() if capture else None

    url = Path(local).resolve().as_uri() if local else upstream.SOURCE
    require(shutil.which("git"), "Git is required for a source build")
    print("Fetching the pinned GRKit source tree…", flush=True)
    git(
        "clone",
        "--quiet",
        "--no-checkout",
        "--depth=1",
        "--branch",
        upstream.TAG,
        *([] if local else ["--filter=blob:none"]),
        "--",
        url,
        str(dst),
    )
    require(
        git("-C", str(dst), "rev-parse", "HEAD", capture=True) == REF["commit"],
        "Unexpected upstream Git commit",
    )
    git("-C", str(dst), "sparse-checkout", "init", "--cone")
    git("-C", str(dst), "sparse-checkout", "set", *SPARSE)
    git("-C", str(dst), "checkout", "--quiet", "--detach", REF["commit"])
    return dst


def run_build(
    work, firmware, grkit_zip, source=None, clang="clang", lld=None, offline=False
):
    require(
        shutil.which("cargo") and shutil.which(clang),
        "Cargo and ARM-capable Clang are required. See docs/INSTALL.ko.md.",
    )
    if os.sep in clang:
        clang = os.path.abspath(clang)
    linker = find_lld(work, lld)
    src = checkout(work, source)
    target = work / "target"
    env = os.environ.copy()
    env["CARGO_TARGET_DIR"] = str(target)
    env.pop("GRKIT_UPDATE_GENERATED", None)
    env.setdefault("RUSTUP_TOOLCHAIN", "1.99.0")
    if offline:
        env["CARGO_NET_OFFLINE"] = "true"
    cli = target / "release/grkit"

    def run(*args, output=False):
        r = subprocess.run(
            [str(x) for x in args],
            cwd=src,
            env=env,
            check=True,
            stdout=subprocess.PIPE if output else None,
        )
        if output:
            return json.loads(r.stdout)

    def compile_cli():
        run("cargo", "build", "--locked", "--release", "--quiet", "-p", "grkit-cli")

    print("Checking the unmodified official package with upstream GRKit…", flush=True)
    compile_cli()
    verification = run(cli, "verify", grkit_zip, output=True)
    require(
        verification.get("valid")
        and verification.get("signed") == "official"
        and verification.get("camera") == "gr4"
        and REF["target"] in verification["targets"],
        "Official GRKit verification failed",
    )
    print(
        "Preparing AI Autofocus locally. The firmware input stays on this computer.",
        flush=True,
    )
    example = src / "crates/grkit-build/examples/tenaf_inputs.rs"
    save(example, (ROOT / "tools/bind_121.rs").read_bytes())
    run(
        "cargo",
        "run",
        "--locked",
        "--release",
        "--quiet",
        "-p",
        "grkit-build",
        "--example",
        "tenaf_inputs",
        "--",
        firmware,
    )
    run("git", "apply", "--check", ROOT / "src/grkit.patch")
    run("git", "apply", ROOT / "src/grkit.patch")
    for p in sorted((ROOT / "src/runtime").rglob("*.h")):
        dst = src / p.relative_to(ROOT / "src")
        require(not dst.exists(), "Overlay name collision: " + dst.name)
        save(dst, p.read_bytes())
    run(
        "cargo",
        "test",
        "--quiet",
        "--locked",
        "-p",
        "grkit-core",
        "--test",
        "generated",
    )
    compile_cli()
    print("Compiling the SD runtime and TENAF module…", flush=True)
    build = work / "camera"
    args = ["--clang", clang, "--lld", linker]
    run(
        cli,
        "build",
        "--target",
        REF["target"],
        "--firmware",
        firmware,
        "--out",
        build,
        *args,
        output=True,
    )
    module = work / "module/TENAF.GRM"
    module.parent.mkdir()
    run(
        cli,
        "module",
        "build",
        "--dir",
        ROOT / "src/TENAF",
        "--out",
        module,
        *args,
        output=True,
    )
    # Exercise the real GRKit settings planner on a simulated in-memory card.
    print("Checking registration and both M/B state files…", flush=True)
    tester = work / "test-install"
    run(
        clang,
        "-std=c11",
        "-O2",
        "-pthread",
        "-Wno-int-to-pointer-cast",
        "-Wno-int-to-void-pointer-cast",
        "-Wno-pointer-to-int-cast",
        "-DGRKIT_HOST_ADDRESSES",
        "-DGRKIT_TARGET_GR4_121",
        "-Iruntime",
        "-Iruntime/sdk",
        "-Itests/runtime",
        ROOT / "tests/install_test.c",
        "-o",
        tester,
    )
    run(tester, module)
    metadata = json.loads((build / "build.json").read_text())
    require(
        metadata["target"] == REF["target"]
        and metadata["firmware_sha256"] == REF["firmware_sha256"],
        "Unexpected build target",
    )
    result = {
        f.relative_to(build / "sd").as_posix(): f.read_bytes()
        for f in (build / "sd").rglob("*")
        if f.is_file()
    }
    result["SCRIPT/GRKIT/MODULES/TENAF.GRM"] = module.read_bytes()
    result["SCRIPT/GRKIT/PACKAGE.TXT"] = b"TENAF.GRM\n"
    return result


def assemble(code, official, mode, activate):
    files = dict(code)
    for key in SHARED:
        if key in files:
            require(
                files[key] == official[key], "Mismatch in shared installation files"
            )
        files[key] = official[key]
    require(
        manifest(files) == SCRIPTS,
        "The compiled application differs from the tested release. Check Clang, LLD and the pinned source. No card was written.",
    )
    files[STATE] = setting(mode)
    if activate:
        for key in ACTIVATION:
            files[key] = official[key]
    verify_payload(files, mode, activate)
    return files


def from_package(path):
    require(
        path.is_file() and file_sha(path) == REF["sd13_archive_sha256"],
        "Expected the exact local AI Autofocus package ZIP, not the GRKit ZIP or repository source ZIP",
    )
    return from_sd_zip(path, SCRIPTS)


def save_stage(dest, files, mode, activate):
    digest = verify_payload(files, mode, activate)
    dest = dest.absolute()
    require(
        not dest.exists() and not dest.is_symlink(),
        "Choose a new --out directory. Existing builds are never overwritten.",
    )
    dest.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=dest.parent, prefix=".tenaf-") as tmp:
        directory = Path(tmp) / "package"
        for key, data in files.items():
            save(directory / "SD_ROOT" / key, data)
        info = {
            "sd": 13,
            "target": REF["target"],
            "grkit": REF["version"],
            "mode": mode,
            "enable_scripts": activate,
            "files": digest,
            "weights": REF["sd13_model_sha256"],
        }
        save_json(directory / "manifest.json", info)
        require(
            load_stage(directory) == (info, files), "Staged data could not be verified"
        )
        require(not dest.exists(), "Output changed while building")
        directory.rename(dest)
    print(
        f"Prepared {len(files)} verified files in {dest / 'SD_ROOT'} · mode {mode}. No card was written."
    )


def prepare(a):
    check_inputs()
    dst = a.out.absolute()
    require(
        not dst.exists() and not dst.is_symlink(),
        "Output already exists. Choose a new --out path.",
    )
    if sys.platform == "darwin":
        require(
            not dst.resolve().is_relative_to(Path("/Volumes")),
            "Prepare on this Mac, not on a removable volume",
        )
    require(
        not a.offline
        or (a.package and not a.enable_scripts)
        or (a.grkit_zip and (a.package or a.source)),
        "--offline requires --grkit-zip and either --package or --source",
    )
    with tempfile.TemporaryDirectory(prefix="tenaf-") as temp:
        work = Path(temp).resolve()
        if a.package:
            code = from_package(a.package)
            if a.enable_scripts or a.grkit_zip:
                official = upstream.get(work, a.grkit_zip, a.pinned)
            else:
                official = {k: code[k] for k in SHARED}
        else:
            fw = firmware_file(a.firmware, work)
            official = upstream.get(work, a.grkit_zip, a.pinned)
            zip_path = a.grkit_zip.resolve() if a.grkit_zip else work / upstream.ASSET
            code = run_build(work, fw, zip_path, a.source, a.clang, a.lld, a.offline)
            require(
                file_sha(fw) == REF["firmware_sha256"],
                "Firmware input changed during the build",
            )
        files = assemble(code, official, a.mode, a.enable_scripts)
    save_stage(dst, files, a.mode, a.enable_scripts)
