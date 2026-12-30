# SPDX-License-Identifier: AGPL-3.0-only
"""Prepare the browser GRKit adapter and unbound ARM assembly in a private build tree."""

import json
import os
import re
import shutil
import subprocess
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]


def adapter(upstream, work):
    crates = upstream / "crates"
    build = crates / "grkit-build/src"
    wasm = crates / "grkit-wasm/src"
    shutil.copy(HERE / "lib.rs", wasm)
    shutil.copytree(ROOT / "src/TENAF/tiles", wasm / "tiles", dirs_exist_ok=True)
    shutil.copy(build / "arm.rs", wasm)
    shutil.copytree(build / "arm", wasm / "arm", dirs_exist_ok=True)
    module = (build / "module.rs").read_text()
    convert = module[module.index("fn convert(") : module.index("/// `module.toml`")]
    (wasm / "convert.rs").write_text(
        'const DESCRIPTOR: &str = "grkit_module";\n' + convert
    )
    subprocess.run(
        [
            "cargo",
            "+1.99.0",
            "build",
            "--locked",
            "--release",
            "--target",
            "wasm32-unknown-unknown",
            "-p",
            "grkit-wasm",
            "--target-dir",
            work / "cargo",
        ],
        cwd=upstream,
        env={
            **os.environ,
            "CARGO_ENCODED_RUSTFLAGS": "\x1f".join(
                [
                    f"--remap-path-prefix={Path.home()}=/home/builder",
                    f"--remap-path-prefix={work}=/build",
                ]
            ),
        },
        check=True,
    )
    shutil.copy(
        work / "cargo/wasm32-unknown-unknown/release/grkit_wasm.wasm",
        work / "grkit.wasm",
    )


def assembly(objects, module, work):
    """Lower C to assembly, keeping owner-supplied data out of the sources."""
    runtime = work / "runtime"
    shutil.copytree(objects / "runtime", runtime, dirs_exist_ok=True)
    hooks = runtime / "hooks.h"
    original = hooks.read_text()
    addresses = dict(
        re.findall(r"^#define (HOOK_\w+) (0x\w+)$", original, re.MULTILINE)
    )
    hooks.write_text(
        re.sub(
            r"^#define (HOOK_\w+)_STOCK .*?$",
            lambda m: f"#define {m[1]}_STOCK INPUT_{addresses[m[1]]}",
            original,
            flags=re.MULTILINE,
        )
    )
    header = (objects / "module_payload.h").read_text()
    windows = [
        [int(a, 16), int(n)]
        for a, n in re.findall(
            r"^\{(0x\w+),\d+,(\d+),\d+,[01],[01]\},$", header, re.MULTILINE
        )
    ]
    inputs = {
        name: int(addr, 16)
        for addr, name in re.findall(
            r"^\{(0x\w+),4,0,(before_\d+),after_\d+\},$", header, re.MULTILINE
        )
    }
    if len(windows) != 450 or len(inputs) != 278:
        raise ValueError("Unrecognized GR IV input layout")
    sizes = {
        "stock_record": 84,
        "stock_tables": 456 * 3,
        "relocation_words": sum(n for _, n in windows) * 4,
        **dict.fromkeys(inputs, 4),
    }
    for size, index in re.findall(
        r"^\{0x\w+,(\d+),1,0,after_(\d+)\},$", header, re.MULTILINE
    ):
        sizes["after_" + index] = int(size)
    if len(sizes) != 284:
        raise ValueError("Unexpected component count")

    # Give each array distinct placeholder data before lowering. No original
    # firmware words, matching tables or compiled components go into the IR.
    cleared = set()

    def clear(m):
        name = m[2]
        if name not in sizes:
            return m[0]
        cleared.add(name)
        count = sizes[name] // (4 if name == "relocation_words" else 1)
        tag = list(sizes).index(name)
        return m[1] + "{" + f"{tag % 256},{tag // 256}," + "17," * (count - 2) + "};"

    clean = re.sub(
        r"^(static (?:const )?u(?:8|32) (\w+)\[\].*?= )\{[^\n]+\};$",
        clear,
        header,
        flags=re.MULTILINE,
    )
    if cleared != set(sizes):
        raise ValueError("Missing input bindings")
    (work / "module_payload.h").write_text(clean)
    sources = {}

    def lower(name, path, flags):
        mode = ["-E", "-P"] if path.suffix == ".S" else ["-S"]
        result = subprocess.check_output(
            ["clang", *flags, *mode, path, "-o", "-"], text=True
        )
        if name in ("linux", "fast"):
            found = set()

            def bind(m):
                label, size = m[1], int(m[2])
                if sizes[label] != size or label in found:
                    raise ValueError("Invalid assembly slot: " + label)
                found.add(label)
                return f'{label}:\n\t.incbin "{label}"\n\t.size\t{label}, {size}'

            result = re.sub(
                r"^(before_\d+|stock_tables|stock_record|relocation_words|after_[012]):\n.*?^\s*\.size\s+\1, (\d+)$",
                bind,
                result,
                flags=re.MULTILINE | re.DOTALL,
            )
            if found != set(sizes):
                raise ValueError("Missing assembly inputs: " + str(set(sizes) - found))
            # Restore Clang's constant placement after substituting the placeholders.
            result = re.sub(
                r"(\t\.type\tstock_record,.*?\.size\s+stock_record, 84\n\n)(\t\.type\tstock_tables,.*?\.size\s+stock_tables, 1368\n\n)",
                r"\2\1",
                result,
                flags=re.DOTALL,
            )
            # Changing a constant also renumbers a local symbol in the ELF string table.
            if name == "linux":
                result = result.replace(
                    ".Lswitch.table.start.172", ".Lswitch.table.start.173"
                )
        if name in ("menu", "framing"):
            # Match integrated A32 alignment when a Thumb function precedes it.
            result = re.sub(
                r"(\t\.p2align\t2\n\t\.type\t[^\n]+\n)(\t\.code\t32\n)", r"\2\1", result
            )
            result = result.replace(
                "\t.code\t32\n\t.p2align\t2\n", "\t.code\t32\n\t.p2alignw\t2, 0\n"
            )
        if name == "picture":
            # LLVM MC 19 needs explicit Thumb NOP fill before this literal pool.
            result = result.replace(
                "\t.p2align\t2\n@ %bb.8:\n.LCPI37_0:",
                "\t.p2alignw\t2, 0xbf00\n@ %bb.8:\n.LCPI37_0:",
            )
        if "/Users/" in result or str(work) in result:
            raise ValueError("Local path in assembly")
        sources[name + ".s"] = result

    arm = ["--target=arm-none-eabi", "-march=armv7-a", "-mfloat-abi=soft"]
    flags = ["-ffreestanding", "-fno-builtin", "-fno-stack-protector"]
    core = [
        *arm,
        *flags,
        "-fno-unwind-tables",
        "-fno-asynchronous-unwind-tables",
        "-mno-movt",
    ]
    target = ["-DGRKIT_TARGET_GR4_121", "-I", runtime]
    for name in ["menu", "picture", "framing"]:
        opts = ["-mthumb", "-Oz"] if name == "menu" else ["-marm", "-Os"]
        lower(name, runtime / (name + ".c"), [*core, *opts, *target])
    for name in ["processing", "menu", "picture", "framing"]:
        lower(
            name + "-asm",
            runtime
            / ("targets/gr4-processing.S" if name == "processing" else name + ".S"),
            [*arm, "-marm", *target],
        )
    for i, path in enumerate([module / "grkit_module.c", ROOT / "src/TENAF/module.c"]):
        lower(
            "tenaf" + str(i),
            path,
            [
                *core,
                "-mthumb",
                "-Os",
                "-fno-common",
                "-mlong-calls",
                "-I",
                runtime / "sdk",
                "-I",
                module,
            ],
        )
    linux = [
        "--target=armv7-linux-gnueabi",
        "-march=armv7-a",
        "-marm",
        "-O2",
        *flags,
        "-fomit-frame-pointer",
        "-fno-pic",
    ]
    fast = [
        *linux,
        "-DRTOS_NATIVE",
        "-DFAST_BASE=0x54c00000",
        "-DFAST_PLAN_MAX=441128U",
    ]
    lower("linux", runtime / "installer.c", [*linux, "-I", work])
    lower("fast", runtime / "installer.c", [*fast, "-I", work])
    for file in ("backend.c", "head.S"):
        lower(
            Path(file).stem,
            runtime / "fastboot" / file,
            [*fast, "-I", objects / "fastboot/F636121"],
        )
    for name in ["processing", "menu", "framing"]:
        sources[name + ".ld"] = (objects / ("module-" + name + ".ld")).read_text()
    sources["tenaf.ld"] = (module / "module.ld").read_text()
    sources["fast.ld"] = (runtime / "fastboot/fast.ld").read_text()
    return {"sources": sources, "windows": windows, "inputs": inputs}


def rust_notices(upstream):
    metadata = json.loads(
        subprocess.check_output(
            [
                "cargo",
                "+1.99.0",
                "metadata",
                "--locked",
                "--format-version",
                "1",
                "--filter-platform",
                "wasm32-unknown-unknown",
            ],
            cwd=upstream,
        )
    )
    nodes = {n["id"]: n for n in metadata["resolve"]["nodes"]}
    packages = {p["id"]: p for p in metadata["packages"]}
    pending = [key for key, p in packages.items() if p["name"] == "grkit-wasm"]
    seen = set()
    notices = []
    while pending:
        key = pending.pop()
        if key in seen:
            continue
        seen.add(key)
        pending.extend(
            dep["pkg"]
            for dep in nodes[key]["deps"]
            if any(t["kind"] is None for t in dep["dep_kinds"])
        )
        crate = packages[key]
        if not crate["source"]:
            continue
        folder = Path(crate["manifest_path"]).parent
        texts = [
            p.read_bytes()
            for p in sorted(folder.iterdir())
            if p.is_file()
            and p.name.lower().startswith(("license", "copying", "notice", "copyright"))
        ]
        if not texts:
            raise ValueError("Missing license for " + crate["name"])
        notices.append(
            f"{crate['name']} {crate['version']} ({crate['license']})\n".encode()
            + b"\n".join(texts)
        )
    return b"\n\n" + b"\n\n".join(sorted(notices))


def package(work, upstream, llvm, assembly_data):
    """Only permit toolchain code, assembly source and legal notices."""
    import gzip
    import hashlib

    dest = ROOT / ".cache/browser"
    dest.mkdir(parents=True, exist_ok=True)
    hashes = {}

    def add(name, data, compress=False):
        if b"/Users/" in data or str(work).encode() + b"/" in data:
            raise ValueError("Local path in " + name)
        if compress:
            name += ".gz"
        hashes[name] = hashlib.sha256(data).hexdigest()
        (dest / name).write_bytes(gzip.compress(data, mtime=0) if compress else data)

    for name in ["llvm-mc", "lld"]:
        tool = llvm / "wasm/bin" / name
        add(name + ".mjs", tool.with_suffix(".js").read_bytes())
        add(name + ".wasm", tool.with_suffix(".wasm").read_bytes(), True)
    add(
        "assembly.json", json.dumps(assembly_data, separators=(",", ":")).encode(), True
    )
    add("grkit.wasm", (work / "grkit.wasm").read_bytes(), True)
    add(
        "ThirdParty.txt",
        b"\n\n".join(
            p.read_bytes()
            for p in [
                llvm / "llvm-project-19.1.7.src/llvm/LICENSE.TXT",
                llvm / "llvm-project-19.1.7.src/lld/LICENSE.TXT",
                llvm / "emsdk/upstream/emscripten/LICENSE",
                upstream / "crates/grkit-core/assets/RobotoCondensed-LICENSE.txt",
                upstream / "resources/LICENSES.md",
            ]
        )
        + rust_notices(upstream),
    )
    (HERE / "assets.json").write_text(
        json.dumps(hashes, indent=2, sort_keys=True) + "\n"
    )


def main():
    import argparse
    import sys
    import tempfile

    sys.path.insert(0, str(ROOT))
    from tools import build, upstream

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--firmware", type=Path, required=True)
    parser.add_argument("--toolchain", type=Path, required=True)
    parser.add_argument("--source", type=Path)
    parser.add_argument("--grkit-zip", type=Path)
    args = parser.parse_args()
    build.check_inputs()
    with tempfile.TemporaryDirectory(prefix="tenaf-web-") as temp:
        work = Path(temp).resolve()
        fw = build.firmware_file(args.firmware, work)
        official = upstream.get(work, args.grkit_zip, pinned=True)
        code = build.run_build(
            work,
            fw,
            args.grkit_zip.resolve() if args.grkit_zip else work / upstream.ASSET,
            source=args.source,
        )
        build.assemble(code, official, "B", True)
        src = work / "upstream"
        ir = assembly(work / "camera/objects", work / "module/TENAF.objects", work)
        adapter(src, work)
        package(work, src, args.toolchain.resolve(), ir)


if __name__ == "__main__":
    main()
