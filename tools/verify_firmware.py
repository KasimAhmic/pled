"""Check pico2_w UF2 page addresses and the flash region actually selected by ld."""

import gzip
import re
import struct
import sys
from pathlib import Path


def verify(build: Path, limit: int):
    mapping = (build / "pled.elf.map").read_text(encoding="utf-8")
    region = re.search(r"^FLASH\s+(0x[0-9a-f]+)\s+(0x[0-9a-f]+)", mapping, re.MULTILINE)
    if not region or int(region[1], 16) != 0x10000000 or int(region[2], 16) != limit:
        raise ValueError("Incorrect linker FLASH origin or length")

    image = (build / "pled.bin").read_bytes()
    uf2 = (build / "pled.uf2").read_bytes()
    pages = (len(image) + 255) // 256

    if not image or len(image) > limit or len(uf2) % 512:
        raise ValueError("Invalid output size")

    found: set[int] = set()

    for offset in range(0, len(uf2), 512):
        magic0, magic1, flags, target, size, index, count, family = struct.unpack_from(
            "<8I", uf2, offset
        )
        (end_magic,) = struct.unpack_from("<I", uf2, offset + 508)

        if (magic0, magic1, end_magic) != (0x0A324655, 0x9E5D5157, 0x0AB16F30):
            raise ValueError("Invalid UF2 magic")

        # Picotool emits a separate absolute-family workaround block outside the ARM-S image.
        if family == 0xE48BFF57 and flags == 0xA000 and target == 0x10FFFF00:
            continue

        start = index * 256

        if (
            family != 0xE48BFF59
            or flags != 0x2000
            or size != 256
            or count != pages
            or index >= pages
            or index in found
            or target != 0x10000000 + start
            or start + size > limit
        ):
            raise ValueError("Unexpected RP2350 ARM-S UF2 page")

        payload = uf2[offset + 32 : offset + 32 + size]

        if payload != image[start : start + size].ljust(size, b"\0"):
            raise ValueError("UF2 differs from linked binary")

        found.add(index)

    if len(found) != pages:
        raise ValueError("Missing firmware pages")

    assets = (build / "generated/web/web_assets.hpp").read_text(encoding="utf-8")
    arrays = {
        name: bytes(map(int, values.split(",")))
        for name, values in re.findall(r"uint8_t (\w+)\[\] = \{([\d,\s]+)\};", assets)
    }

    for name in ("index", "style", "script"):
        plain, compressed = arrays[name], arrays[name + "_gzip"]

        if (
            not plain
            or gzip.decompress(compressed) != plain
            or plain not in image
            or compressed not in image
        ):
            raise ValueError(f"Embedded {name} representations differ")

    print(
        f"{len(image)} firmware bytes in {pages} verified UF2 pages, partition limit {limit:#x}"
    )


if __name__ == "__main__":
    verify(Path(sys.argv[1]), int(sys.argv[2], 0))
