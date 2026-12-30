# SPDX-License-Identifier: AGPL-3.0-only
"""Reproduce the four AI Autofocus networks' integer C arrays. Optional, not needed to prepare an SD card."""

from __future__ import annotations

import argparse
import io
from pathlib import Path

import numpy as np
import torch

from .common import REF, ROOT, file_sha, require, save

ARCHIVE = ROOT / "weights/sd13.npz"
STRIDES = {
    "joint": (2, 2, 1, 2, 1, 1, 1, 1),
    "track": (2, 2, 1, 2, 1, 1, 1),
    "eye": (2, 1, 2, 1, 1, 1, 1, 1),
    "confirm": (2, 2, 1, 2, 1, 1, 1),
}
PREAMBLE = "// SPDX-License-Identifier: AGPL-3.0-only\n// TENAF SD 13 • Generated from weights/sd13.npz.\n"


def emit(stream, name, values, signed=False):
    typename = "s32" if signed else "u32"
    stream.write(f"static const {typename} {name}[] = {{\n")
    for start in range(0, len(values), 8):
        line = ", ".join(
            str(v) if signed else f"0x{v:08x}U" for v in values[start : start + 8]
        )
        stream.write("    " + line + ",\n")
    stream.write("};\n")


def tensors(archive):
    require(
        file_sha(archive) == REF["sd13_model_sha256"], "Unexpected AI Autofocus weight archive"
    )
    state = {}
    with np.load(archive, allow_pickle=False) as z:
        for name in z.files:
            t = z[name]
            require(
                t.dtype in (np.float32, np.int64) and np.isfinite(t).all(),
                "Invalid model array",
            )
            state[name] = torch.from_numpy(t)
    require(len(state) == 164, "Unexpected tensor inventory")
    return state


def emit_net(out, state, net):
    w, h = (80, 56) if net == "joint" else (32, 40) if net == "confirm" else (48, 48)
    src_b = net == "joint"
    rows = []
    macs = 0
    high = 0
    for i, stride in enumerate(STRIDES[net]):
        conv = f"{net}/{3 * i}."
        bn = f"{net}/{3 * i + 1}."
        weight = state.pop(conv + "weight")
        co, ci, k, k2 = weight.shape
        require(
            co % 4 == 0
            and k == k2
            and k in (1, 3, 5)
            and w % stride == 0
            and h % stride == 0,
            "Invalid network shape",
        )
        final = i + 1 == len(STRIDES[net])
        if final:
            require(k == 1, "Expected a 1×1 output layer")
            bias = state.pop(conv + "bias")
        else:
            weight, bias = torch.nn.utils.fuse_conv_bn_weights(
                weight,
                None,
                state.pop(bn + "running_mean"),
                state.pop(bn + "running_var"),
                1e-5,
                state.pop(bn + "weight"),
                state.pop(bn + "bias"),
            )
            state.pop(bn + "num_batches_tracked")
        a = np.rint(
            weight.detach().numpy().transpose(0, 2, 3, 1).reshape(co, -1) * 1024
        ).astype("i8")
        b = np.rint(bias.detach().numpy() * 262144).astype("i8")
        if a.shape[1] % 2:
            a = np.pad(a, ((0, 0), (0, 1)))
        limit = 8191 if net == "track" else 16383
        amplitude = 32768 if net == "eye" else limit if i else 768
        high = max(high, int((np.abs(a).sum(1) * amplitude + np.abs(b) + 512).max()))
        require(
            high < 2**31 and a.min() >= -32768 and a.max() <= 32767, "Integer overflow"
        )
        u = a & 65535
        packed = (
            (u[:, 0::2] | (u[:, 1::2] << 16))
            .reshape(co // 4, 4, -1)
            .transpose(0, 2, 1)
            .ravel()
        )
        prefix = {"eye": "", "confirm": "c"}.get(net, f"t6_{net}_")
        ww = f"{prefix}w{i}"
        bb = f"{prefix}b{i}"
        emit(out, ww, packed)
        emit(out, bb, b, True)
        cells = w * h // stride**2
        mac = co * ci * k * k
        row = [
            ww,
            bb,
            w,
            h,
            ci,
            co,
            k,
            stride,
            0 if final else limit,
            int(src_b),
            cells,
            mac,
            16384 // mac,
        ]
        rows.append("  {" + ", ".join(map(str, row)) + "},")
        w //= stride
        h //= stride
        src_b = not src_b
        macs += cells * mac
    if net in ("joint", "track"):
        out.write(
            "static const Ta5Layer t6_"
            + net
            + "_layers[]={\n"
            + "\n".join(rows)
            + "\n};\n"
        )
    if net == "eye":
        emit(out, "exptab", np.rint(np.exp(-np.arange(193) / 16) * 32768).astype(int))
    print(f"{net}: {macs:,} MAC · accumulator bound {high:,}")


def render():
    torch.set_num_threads(1)
    state = tensors(ARCHIVE)
    for name, nets in [
        ("t6_weights.h", ["joint", "track"]),
        ("ten_eye.h", ["eye"]),
        ("ten_confirm.h", ["confirm"]),
    ]:
        out = io.StringIO()
        out.write(PREAMBLE)
        for net in nets:
            emit_net(out, state, net)
        yield name, out.getvalue().encode("utf-8")
    require(not state, "Unexpected extra arrays in the model")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--out", type=Path, help="also save copies into a new directory")
    dest = p.parse_args().out
    if dest:
        dest.mkdir(parents=True, exist_ok=False)
    for name, data in render():
        if dest:
            save(dest / name, data)
        require(
            (ROOT / "src/runtime" / name).read_bytes() == data,
            "Header differs: " + name,
        )
    print("All 164 arrays accounted for. All three generated headers match.")


if __name__ == "__main__":
    main()
