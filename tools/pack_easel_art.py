#!/usr/bin/env python3
"""Pack an indexed EASEL-1 illustration into the FM-1 4-bit asset format.

The output is 48 bytes of RGB palette (16 RGB triplets), followed by two
pixel indices per byte, high nibble first. Pillow is only needed by this
asset-authoring tool; it is not a firmware dependency.
"""
from __future__ import annotations

import argparse
from pathlib import Path

from PIL import Image


def pack(source: Path, destination: Path) -> tuple[int, int, int]:
    image = Image.open(source)
    if image.mode != "P":
        raise ValueError(f"{source}: expected an indexed PNG (mode P), got {image.mode}")
    image.load()
    width, height = image.size
    indices = list(image.getdata())
    used = max(indices, default=0) + 1
    if used > 16:
        raise ValueError(f"{source}: {used} palette entries used; 4-bit assets allow 16")
    raw_palette = image.getpalette()
    if raw_palette is None:
        raise ValueError(f"{source}: missing indexed colour palette")

    palette = bytes((raw_palette + [0] * 48)[:48])
    pixels = bytearray()
    for offset in range(0, len(indices), 2):
        high = indices[offset]
        low = indices[offset + 1] if offset + 1 < len(indices) else 0
        if high > 15 or low > 15:
            raise ValueError(f"{source}: pixel index outside 4-bit range")
        pixels.append((high << 4) | low)

    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_bytes(palette + pixels)
    return width, height, len(palette) + len(pixels)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path, help="indexed PNG source")
    parser.add_argument("output", type=Path, help="packed .bin destination")
    args = parser.parse_args()
    width, height, size = pack(args.input, args.output)
    print(f"{width}x{height}: wrote {size} bytes (48-byte palette + packed 4-bit pixels)")


if __name__ == "__main__":
    main()
