# SPDX-License-Identifier: AGPL-3.0-only
"""macOS volume selection and verification. Only use a filesystem exposed by diskutil."""

from __future__ import annotations

import os
import plistlib
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path

from .common import SetupError, require


def info(*args):
    try:
        return plistlib.loads(subprocess.check_output(["diskutil", *args]))
    except plistlib.InvalidFileException as e:
        raise SetupError("No usable diskutil response") from e


@dataclass(frozen=True)
class Volume:
    root: Path
    uuid: str
    partition: str
    disk: str
    size: int
    label: str

    def same(self, d):
        require(
            d.get("DeviceIdentifier") == self.partition
            and d.get("ParentWholeDisk") == self.disk
            and d.get("VolumeUUID") == self.uuid
            and d.get("IOKitSize") == self.size,
            "The card changed. Stop and inspect the media.",
        )
        removable(d)

    def guard(self, write=False, read_only=False, space=0):
        d = info("info", "-plist", self.partition)
        self.same(d)
        require(
            d.get("MountPoint") == str(self.root)
            and self.root.is_mount()
            and not self.root.is_symlink(),
            "The mount point changed",
        )
        single(self.disk, self.partition, self.root)
        if write:
            require(
                d.get("WritableMedia") and d.get("WritableVolume"),
                "The SD card or volume is read-only",
            )
            require(d.get("FreeSpace", 0) > space, "Not enough free space on card")
        if read_only:
            require(d.get("WritableVolume") is False, "Read-only remount failed")

    def remount(self):
        self.guard()
        os.sync()
        subprocess.run(["diskutil", "unmount", self.partition], check=True)
        d = info("info", "-plist", self.partition)
        self.same(d)
        require(not d.get("MountPoint"), "Still mounted")
        subprocess.run(["diskutil", "mount", "readOnly", self.partition], check=True)
        self.guard(read_only=True)

    def eject(self):
        self.guard(read_only=True)
        subprocess.run(["diskutil", "eject", self.disk], check=True)
        require(
            not self.root.is_mount(),
            "Still mounted. Check Disk Utility before removal.",
        )


def removable(d):
    # A built-in SDXC reader can be "Internal" while its card is removable.
    require(
        d.get("OSInternalMedia") is False
        and d.get("Removable")
        and d.get("Ejectable")
        and (d.get("BusProtocol") == "Secure Digital" or d.get("Internal") is False),
        "Select removable SD media, not a system or fixed disk",
    )
    require(
        d.get("FilesystemType") == "exfat"
        and d.get("VolumeUUID")
        and d.get("IOKitSize", 0) > 0,
        "This installer supports an existing exFAT SD volume with a UUID. It never formats disks.",
    )


def single(disk, partition, root):
    whole = info("info", "-plist", disk)
    require(
        whole.get("DeviceIdentifier") == disk
        and whole.get("VirtualOrPhysical") == "Physical"
        and whole.get("OSInternalMedia") is False
        and whole.get("Removable"),
        "Not a removable physical disk",
    )
    disks = info("list", "-plist", disk)["AllDisksAndPartitions"]
    require(
        len(disks) == 1
        and disks[0]["DeviceIdentifier"] == disk
        and not disks[0].get("OSInternal"),
        "Unexpected disk",
    )
    mounts = [
        (p["DeviceIdentifier"], p.get("MountPoint"))
        for p in disks[0]["Partitions"]
        if p.get("MountPoint")
    ]
    require(
        mounts == [(partition, str(root))], "Another volume is mounted on this disk"
    )


def select(root):
    require(
        sys.platform == "darwin",
        "Direct card operations require macOS. Other systems can use a prepared folder.",
    )
    require(
        root.parent == Path("/Volumes")
        and root.is_mount()
        and not root.is_symlink()
        and root.resolve() == root,
        "Use the mounted card root under /Volumes. Folders and symlinks are not accepted.",
    )
    d = info("info", "-plist", str(root))
    removable(d)
    card = Volume(
        root,
        d["VolumeUUID"],
        d["DeviceIdentifier"],
        d["ParentWholeDisk"],
        d["IOKitSize"],
        d.get("VolumeName", root.name),
    )
    card.guard()
    print(f"Card: {root} ({card.partition}, {card.size / 1e9:.1f} GB, exFAT)")
    return card
