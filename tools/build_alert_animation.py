#!/usr/bin/env python3
"""Build alert v3 exports and its editable LibreSprite animation project."""
from __future__ import annotations

import os
import shutil
import struct
import subprocess
from pathlib import Path

from PIL import Image


ROOT = Path(__file__).resolve().parents[1]
ACTION_DIR = ROOT / "assets/concepts/sakura-green/actions/alert"
FRAME_SOURCES = (
    ROOT / "assets/concepts/sakura-green/actions/meeting/meeting-v2-01.png",
    ACTION_DIR / "alert_1.png",
    ACTION_DIR / "alert_3.png",
    ACTION_DIR / "alert_4.png",
)
DURATIONS = (500, 500, 1000, 1000)
VERSION = "v3"


def find_libresprite() -> str:
    configured = os.environ.get("LIBRESPRITE")
    executable = configured or shutil.which("libresprite")
    if executable:
        return executable
    mac_app = Path("/Applications/libresprite.app/Contents/MacOS/libresprite")
    if mac_app.exists():
        return str(mac_app)
    raise RuntimeError("LibreSprite was not found; set LIBRESPRITE to its executable.")


def update_frame_durations(path: Path) -> None:
    data = bytearray(path.read_bytes())
    frame_count = struct.unpack_from("<H", data, 6)[0]
    if frame_count != len(DURATIONS):
        raise ValueError(f"Expected {len(DURATIONS)} frames, got {frame_count}.")

    offset = 128
    for duration in DURATIONS:
        if struct.unpack_from("<H", data, offset + 4)[0] != 0xF1FA:
            raise ValueError(f"Invalid frame header at byte {offset}.")
        frame_size = struct.unpack_from("<I", data, offset)[0]
        struct.pack_into("<H", data, offset + 8, duration)
        offset += frame_size
    if offset != len(data):
        raise ValueError("ASE frame sizes do not match the file length.")
    path.write_bytes(data)


def main() -> None:
    frames = [Image.open(path).convert("RGBA") for path in FRAME_SOURCES]
    if any(frame.size != (67, 120) for frame in frames):
        raise ValueError("Alert source poses must all be 67x120 RGBA.")

    ACTION_DIR.mkdir(parents=True, exist_ok=True)
    for index, frame in enumerate(frames, start=1):
        frame.save(ACTION_DIR / f"alert-{VERSION}-{index:02}.png")

    sprite_sheet = Image.new("RGBA", (67 * len(frames), 120), (0, 0, 0, 0))
    for index, frame in enumerate(frames):
        sprite_sheet.paste(frame, (67 * index, 0))
    sprite_sheet.save(ACTION_DIR / f"alert-{VERSION}.png")

    frames[0].save(
        ACTION_DIR / f"alert-entry-{VERSION}.gif",
        save_all=True,
        append_images=frames[1:2],
        duration=list(DURATIONS[:2]),
        disposal=2,
    )
    frames[2].save(
        ACTION_DIR / f"alert-observe-{VERSION}.gif",
        save_all=True,
        append_images=frames[3:],
        duration=list(DURATIONS[2:]),
        loop=0,
        disposal=2,
    )

    ase_path = ACTION_DIR / f"alert-animation-{VERSION}.ase"
    libresprite = find_libresprite()
    subprocess.run(
        [libresprite, "--batch", str(ACTION_DIR / f"alert-{VERSION}-01.png"),
         "--save-as", str(ase_path)],
        check=True,
    )
    update_frame_durations(ase_path)


if __name__ == "__main__":
    main()
