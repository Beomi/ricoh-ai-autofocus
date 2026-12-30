# SPDX-License-Identifier: AGPL-3.0-only
"""Regression tests; no camera, firmware download, mounted card or user settings needed."""

from __future__ import annotations

import io
import json
import os
import tempfile
import unittest
import zipfile
from contextlib import ExitStack, redirect_stdout
from pathlib import Path
from unittest.mock import patch

from tools import build, card, common, mac, upstream
from tools.common import (
    ACTIVATION,
    REF,
    STATE,
    SetupError,
    load_stage,
    manifest,
    setting,
)


class FakeCard:
    def __init__(self, root):
        self.root = root
        self.uuid = "synthetic-1"
        self.events = []

    def guard(self, **options):
        self.events.append(("guard", options))

    def remount(self):
        self.events.append("read-only")

    def eject(self):
        self.events.append("ejected")


def put(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def walk(tree):
    return {
        p.relative_to(tree).as_posix(): p.read_bytes()
        for p in tree.rglob("*")
        if p.is_file()
    }


class TestStage(unittest.TestCase):
    def setUp(self):
        s = ExitStack()
        self.addCleanup(s.close)
        self.base = Path(s.enter_context(tempfile.TemporaryDirectory()))
        s.enter_context(redirect_stdout(io.StringIO()))
        s.enter_context(patch.object(os, "sync", lambda: None, create=True))
        self.media = FakeCard(self.base / "memory")
        self.root = self.media.root
        self.root.mkdir()
        put(self.root / "DCIM/100RICOH/keep.DNG", b"keep photo")
        put(self.root / "RICOH/sentinel", b"keep")
        put(self.root / "AFBAK13/SCRIPT/history.txt", b"keep older backup")
        self.photo = walk(self.root)
        self.backups = self.base / "backups"
        if "TENAF_STAGE" in os.environ:
            _, payload = load_stage(Path(os.environ["TENAF_STAGE"]))
            self.script = {k: v for k, v in payload.items() if k in common.SCRIPTS}
            self.act = {k: payload[k] for k in ACTIVATION}
        else:
            self.script = {k: k.encode() for k in common.SCRIPTS}
            self.script["SCRIPT/GRKIT/PACKAGE.TXT"] = b"TENAF.GRM\n"
            self.act = {k: k.encode() for k in ACTIVATION}
            for module in (common, card, build):
                s.enter_context(patch.object(module, "SCRIPTS", manifest(self.script)))
            s.enter_context(patch.dict(REF["grkit_files"], manifest(self.act)))
        self.stage = self.base / "out"
        self.files = self.script | {STATE: setting("M")}
        build.save_stage(self.stage, self.files, "M", False)

    def assert_untouched(self):
        d = walk(self.root)
        for k, v in self.photo.items():
            self.assertEqual(d[k], v)

    def legacy(self):
        for k in (
            "SCRIPT/STARTUP.TTL",
            "SCRIPT/old/data.txt",
            "GRKIT/STATE.TXT",
            "GRKIT/recipes/a",
            *ACTIVATION,
            "._SCRIPT",
            "._GRKIT",
            *["._" + n for n in ACTIVATION],
        ):
            put(self.root / k, ("old-" + k).encode())
        return card.inventory(self.root)

    def install(self, stage=None, replace=False):
        return card.install(
            self.media, stage or self.stage, True, replace, self.backups
        )

    def restore(self, name):
        return card.restore(self.media, name, True, self.backups)

    def test_no_change_on_preview_or_conflict(self):
        self.legacy()
        current = walk(self.root)
        card.install(self.media, self.stage)
        with self.assertRaises(SetupError):
            self.install()
        self.assertEqual(walk(self.root), current)
        self.assertFalse(self.backups.exists())

    def test_blank_and_restore(self):
        name = self.install()
        self.assertEqual(card.inventory(self.root), card.tree(self.files))
        self.assertEqual(self.media.events[-2:], ["read-only", "ejected"])
        self.restore(name)
        self.assertEqual(card.inventory(self.root), {})
        self.assert_untouched()

    def test_activation_layout(self):
        fresh = self.base / "fresh"
        data = self.files | self.act
        build.save_stage(fresh, data, "M", True)
        self.install(fresh)
        self.assertEqual(card.inventory(self.root), card.tree(data))
        self.assert_untouched()

    def test_activation_refuses_firmware(self):
        put(self.root / "update.BiN", b"do not replace")
        fresh = self.base / "fresh"
        build.save_stage(fresh, self.files | self.act, "M", True)
        before = walk(self.root)
        with self.assertRaises(SetupError):
            self.install(fresh)
        self.assertEqual(walk(self.root), before)

    def test_repeat_is_idempotent(self):
        self.install()
        contents = walk(self.root)
        self.install()
        self.assertEqual(walk(self.root), contents)

    def test_legacy_with_settings_after_boot(self):
        original = self.legacy()
        bid = self.install(replace=True)
        self.assertEqual(bid, "AF13B001")
        self.assertEqual(card.inventory(self.root / bid / "BEFORE"), original)
        self.assertEqual(len(list(self.backups.glob("*.zip"))), 1)
        (self.root / "SCRIPT/GRKIT/FRESH.TXT").unlink()
        put(self.root / "GRKIT/REPORT.TXT", b"booted")
        put(self.root / "GRKIT/STATE.TXT", setting("B"))
        self.restore(bid)
        self.assertEqual(card.inventory(self.root), original)
        self.assert_untouched()

    def test_tamper_on_backup(self):
        self.legacy()
        bid = self.install(replace=True)
        put(self.root / bid / "BEFORE/GRKIT/STATE.TXT", b"changed")
        before = walk(self.root)
        with self.assertRaises(SetupError):
            self.restore(bid)
        self.assertEqual(before, walk(self.root))

    def test_cross_card_restore_rejected(self):
        bid = self.install()
        self.media.uuid = "different"
        with self.assertRaises(SetupError):
            self.restore(bid)
        with self.assertRaises(SetupError):
            self.restore("../../DCIM")

    def test_symlink_or_unknown_tree(self):
        (self.root / "SCRIPT").symlink_to(self.root / "DCIM", target_is_directory=True)
        with self.assertRaises(SetupError):
            self.install(replace=True)
        self.assert_untouched()

    def test_tampered_stage_even_with_rewritten_manifest(self):
        put(self.stage / "SD_ROOT/GRKIT/STATE.TXT", b"other settings")
        m = json.loads((self.stage / "manifest.json").read_text())
        m["files"][STATE] = common.sha(b"other settings")
        (self.stage / "manifest.json").write_text(json.dumps(m))
        with self.assertRaises(SetupError):
            self.install()
        self.assert_untouched()

    def test_extra_sd_file(self):
        put(self.stage / "SD_ROOT/firmware.bin", b"no")
        with self.assertRaises(SetupError):
            self.install()

    def test_failure_at_each_rename(self):
        original = self.legacy()
        # Both cases: POSIX explicit companions and macOS implicit AppleDouble moves.
        original_move = card.move_one
        for implicit in [True, False]:
            for stop in range(1, 7 if implicit else 11):
                with self.subTest(implicit=implicit, stop=stop):
                    self._interrupt(original, implicit, stop, original_move)

    def _interrupt(self, original, implicit, stop, original_move):
        calls = 0

        def failing(src, dst, name):
            nonlocal calls
            calls += 1
            if calls == stop:
                raise OSError("simulated card write interruption")
            original_move(src, dst, name)
            if implicit and (src / ("._" + name)).exists():
                original_move(src, dst, "._" + name)

        with (
            patch.object(card, "move_one", failing),
            self.assertRaisesRegex(OSError, "simulated"),
        ):
            self.install(replace=True)
        self.assertEqual(card.inventory(self.root), original)
        self.assert_untouched()

    def test_read_only_recheck_does_not_eject_on_failure(self):
        def corrupt():
            put(self.root / "SCRIPT/STARTUP.TTL", b"wrong")

        self.media.remount = corrupt
        with self.assertRaises(SetupError):
            self.install()
        self.assertNotIn("ejected", self.media.events)


class TestProvenance(unittest.TestCase):
    def test_model_headers_and_overlay(self):
        build.check_inputs()
        self.assertEqual(len(REF["payload"]), 12)
        self.assertEqual(setting("M"), b"55959817\r\n4\r\n")
        self.assertEqual(setting("B"), b"55959817\r\n3\r\n")

    def test_latest_compatibility(self):
        asset = {
            "name": upstream.ASSET,
            "browser_download_url": upstream.DOWNLOAD,
            "digest": "sha256:" + REF["grkit_zip_sha256"],
        }
        release = {"tag_name": upstream.TAG, "assets": [asset]}
        upstream.check_latest(release)
        for changes in [
            {"tag_name": "v9.9.9"},
            {"prerelease": True},
            {"assets": []},
            {"assets": [asset | {"digest": "sha256:bogus"}]},
            {"assets": [asset | {"browser_download_url": "http://untrusted.invalid"}]},
        ]:
            with self.assertRaises(SetupError):
                upstream.check_latest(release | changes)

    def test_wrong_firmware_and_zip_names(self):
        with tempfile.TemporaryDirectory() as d:
            base = Path(d)
            fw = base / "fwdc248b.bin"
            fw.write_bytes(b"invalid")
            with self.assertRaises(SetupError):
                build.firmware_file(fw, base)
            archive = base / "wrong.zip"
            with zipfile.ZipFile(archive, "w") as z:
                z.writestr("Fwdc248b.bin", b"wrong file")
                z.writestr("fwdc248b.bin", b"wrong file")
                z.writestr("../escaped.bin", b"unsafe")
            with self.assertRaises(SetupError):
                build.firmware_file(archive, base)
            with self.assertRaises(SetupError):
                common.read_zip(archive, ["fwdc248b.bin"])
            with self.assertRaises(SetupError):
                upstream.official(archive)
            with self.assertRaises(SetupError):
                build.from_package(archive)
            self.assertFalse((base.parent / "escaped.bin").exists())

    def test_removable_devices_only(self):
        sample = {
            "OSInternalMedia": False,
            "Removable": True,
            "Ejectable": True,
            "BusProtocol": "Secure Digital",
            "Internal": True,
            "FilesystemType": "exfat",
            "IOKitSize": 256322306048,
            "VolumeUUID": "synthetic",
        }
        mac.removable(sample)
        mac.removable(sample | {"Internal": False, "BusProtocol": "USB"})
        for change in [
            {"Internal": True, "BusProtocol": "NVMe"},
            {"OSInternalMedia": True},
            {"Removable": False},
            {"FilesystemType": "apfs"},
            {"Ejectable": False},
            {"VolumeUUID": None},
        ]:
            with self.assertRaises(SetupError):
                mac.removable(sample | change)


if __name__ == "__main__":
    unittest.main()
