#!/usr/bin/env python3
# -*- coding: utf-8 -*-

import argparse
import binascii
import re
import struct
from dataclasses import dataclass
from pathlib import Path


MAGIC = 0x000555AA
VERSION = 1
HEADER_SIZE = 64
ENTRY_SIZE = 64
ALIGNMENT = 4

TYPE_OPUS = 1
TYPE_GIF = 2

ASSET_FMT_RAW = 0
ASSET_FMT_RGB565_ANIM = 1

ANIM_MAGIC = b"R5AN"
ANIM_PIXEL_FORMAT_RGB565 = 1
ANIM_HEADER_STRUCT = struct.Struct("<4sHHHHHHII")
ANIM_FRAME_STRUCT = struct.Struct("<III")

ANIM_OP_SKIP = 0
ANIM_OP_RUN = 1
ANIM_OP_LITERAL = 2

DEFAULT_GIF_WIDTH = 160
DEFAULT_GIF_HEIGHT = 160
DEFAULT_GIF_FPS = 10
DEFAULT_GIF_PIXEL_FORMAT = "rgb565"

HEADER_STRUCT = struct.Struct("<IHHIIIIII8I")
ENTRY_STRUCT = struct.Struct("<32sIIIIIIII")


@dataclass
class Asset:
    name: str
    type_id: int
    data: bytes
    flags: int = 0


@dataclass
class GifConfig:
    width: int = DEFAULT_GIF_WIDTH
    height: int = DEFAULT_GIF_HEIGHT
    fps: int = DEFAULT_GIF_FPS
    pixel_format: str = DEFAULT_GIF_PIXEL_FORMAT


def align_up(value: int, alignment: int = ALIGNMENT) -> int:
    return (value + alignment - 1) & ~(alignment - 1)


def crc32(data: bytes) -> int:
    return binascii.crc32(data) & 0xFFFFFFFF


def _strip_define_value(value: str) -> str:
    value = value.split("//", 1)[0].strip()
    while value.startswith("(") and value.endswith(")"):
        value = value[1:-1].strip()
    return value.strip('"').strip("'")


def read_gif_config(top: Path) -> GifConfig:
    config = GifConfig()
    config_path = top / "project" / "iwo_device" / "cfg" / "proj_config.h"
    if not config_path.exists():
        return config

    values: dict[str, str] = {}
    pattern = re.compile(r"^\s*#define\s+(CFG_ASSET_GIF_[A-Z0-9_]+)\s+(.+?)\s*$")
    for line in config_path.read_text(encoding="utf-8").splitlines():
        match = pattern.match(line)
        if match:
            values[match.group(1)] = _strip_define_value(match.group(2))

    config.width = int(values.get("CFG_ASSET_GIF_WIDTH", config.width), 0)
    config.height = int(values.get("CFG_ASSET_GIF_HEIGHT", config.height), 0)
    config.fps = int(values.get("CFG_ASSET_GIF_FPS", config.fps), 0)
    config.pixel_format = values.get("CFG_ASSET_GIF_PIXEL_FORMAT", config.pixel_format).lower()

    if config.width <= 0 or config.height <= 0:
        raise ValueError("CFG_ASSET_GIF_WIDTH/HEIGHT must be positive")
    if config.fps <= 0:
        raise ValueError("CFG_ASSET_GIF_FPS must be positive")
    if config.pixel_format != DEFAULT_GIF_PIXEL_FORMAT:
        raise ValueError(f"unsupported CFG_ASSET_GIF_PIXEL_FORMAT: {config.pixel_format}")
    return config


def opus_asset_name(array_name: str) -> str:
    base = array_name
    if base.endswith("_opus"):
        base = base[:-5]
    return "OPUS_" + base.upper()


def gif_asset_name(path: Path) -> str:
    return "GIF_" + path.stem.upper()


def parse_c_array_values(body: str, path: Path, array_name: str) -> bytes:
    body = re.sub(r"/\*.*?\*/", "", body, flags=re.S)
    body = re.sub(r"//.*", "", body)
    values = []
    for token in body.split(","):
        token = token.strip()
        if not token:
            continue
        try:
            value = int(token, 0)
        except ValueError as exc:
            raise ValueError(f"{path}: invalid byte token in {array_name}: {token!r}") from exc
        if value < 0 or value > 0xFF:
            raise ValueError(f"{path}: byte token out of range in {array_name}: {token!r}")
        values.append(value)
    return bytes(values)


def parse_opus_header(path: Path) -> list[Asset]:
    text = path.read_text(encoding="utf-8")
    pattern = re.compile(
        r"static\s+const\s+(?:unsigned\s+)?(?:char|uint8_t)\s+"
        r"(?P<name>[A-Za-z_][A-Za-z0-9_]*)\s*\[\s*\]\s*=\s*\{(?P<body>.*?)\}\s*;",
        re.S,
    )
    assets = []
    for match in pattern.finditer(text):
        array_name = match.group("name")
        data = parse_c_array_values(match.group("body"), path, array_name)
        assets.append(Asset(opus_asset_name(array_name), TYPE_OPUS, data))
    if not assets:
        raise ValueError(f"{path}: no static const opus arrays found")
    return assets


def _rgb565_from_rgba(r: int, g: int, b: int, a: int) -> int:
    if a != 255:
        r = (r * a) // 255
        g = (g * a) // 255
        b = (b * a) // 255
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def _gif_frame_pixels(frame, config: GifConfig) -> list[int]:
    try:
        from PIL import Image
    except ImportError as exc:
        raise SystemExit("Pillow is required to package GIF assets. Install it with: python3 -m pip install Pillow") from exc

    resample = getattr(Image, "Resampling", Image).LANCZOS
    frame = frame.convert("RGBA").resize((config.width, config.height), resample)
    pixels = frame.get_flattened_data() if hasattr(frame, "get_flattened_data") else frame.getdata()
    return [_rgb565_from_rgba(r, g, b, a) for r, g, b, a in pixels]


def _append_anim_op(out: bytearray, op: int, count: int, color: int | None = None, pixels: list[int] | None = None) -> None:
    if count <= 0:
        return
    if op == ANIM_OP_SKIP:
        out.extend(struct.pack("<BH", ANIM_OP_SKIP, count))
    elif op == ANIM_OP_RUN:
        out.extend(struct.pack("<BHH", ANIM_OP_RUN, count, color))
    elif op == ANIM_OP_LITERAL:
        out.extend(struct.pack("<BH", ANIM_OP_LITERAL, count))
        out.extend(struct.pack(f"<{count}H", *pixels))
    else:
        raise ValueError(f"unknown animation op: {op}")


def _same_color_run(pixels: list[int], pos: int) -> int:
    color = pixels[pos]
    end = pos + 1
    while end < len(pixels) and pixels[end] == color and end - pos < 0xFFFF:
        end += 1
    return end - pos


def _encode_anim_frame(pixels: list[int], previous: list[int] | None) -> bytes:
    out = bytearray()
    total = len(pixels)
    i = 0

    while i < total:
        if previous is not None and pixels[i] == previous[i]:
            start = i
            while i < total and pixels[i] == previous[i] and i - start < 0xFFFF:
                i += 1
            _append_anim_op(out, ANIM_OP_SKIP, i - start)
            continue

        run_len = _same_color_run(pixels, i)
        if run_len >= 3:
            _append_anim_op(out, ANIM_OP_RUN, run_len, color=pixels[i])
            i += run_len
            continue

        literal: list[int] = []
        while i < total and len(literal) < 0xFFFF:
            if previous is not None and pixels[i] == previous[i]:
                break
            run_len = _same_color_run(pixels, i)
            if run_len >= 3:
                break
            literal.append(pixels[i])
            i += 1
        _append_anim_op(out, ANIM_OP_LITERAL, len(literal), pixels=literal)

    return bytes(out)


def encode_gif_animation(path: Path, config: GifConfig) -> bytes:
    try:
        from PIL import Image, ImageSequence
    except ImportError as exc:
        raise SystemExit("Pillow is required to package GIF assets. Install it with: python3 -m pip install Pillow") from exc

    frames = []
    previous = None
    with Image.open(path) as image:
        for frame in ImageSequence.Iterator(image):
            pixels = _gif_frame_pixels(frame.copy(), config)
            frames.append(_encode_anim_frame(pixels, previous))
            previous = pixels

    if not frames:
        raise ValueError(f"{path}: no gif frames found")
    if len(frames) > 0xFFFF:
        raise ValueError(f"{path}: too many gif frames: {len(frames)}")

    frame_table_offset = ANIM_HEADER_STRUCT.size
    data_offset = frame_table_offset + ANIM_FRAME_STRUCT.size * len(frames)
    duration_ms = max(1, int(1000 / config.fps))
    payload = bytearray(
        ANIM_HEADER_STRUCT.pack(
            ANIM_MAGIC,
            config.width,
            config.height,
            config.fps,
            ANIM_PIXEL_FORMAT_RGB565,
            len(frames),
            0,
            frame_table_offset,
            data_offset,
        )
    )

    frame_data_offset = data_offset
    for frame in frames:
        payload.extend(ANIM_FRAME_STRUCT.pack(frame_data_offset, len(frame), duration_ms))
        frame_data_offset += len(frame)
    for frame in frames:
        payload.extend(frame)
    return bytes(payload)


def collect_assets(asset_dir: Path, gif_config: GifConfig) -> list[Asset]:
    assets: list[Asset] = []
    for path in sorted(asset_dir.iterdir(), key=lambda p: p.name.lower()):
        if path.is_dir():
            continue
        suffix = path.suffix.lower()
        if suffix == ".gif":
            assets.append(Asset(gif_asset_name(path), TYPE_GIF, encode_gif_animation(path, gif_config), ASSET_FMT_RGB565_ANIM))
        elif suffix == ".h" and path.name.lower().startswith("opus_"):
            assets.extend(parse_opus_header(path))

    names = set()
    for asset in assets:
        if len(asset.name.encode("ascii")) >= 32:
            raise ValueError(f"asset name too long: {asset.name}")
        if asset.name in names:
            raise ValueError(f"duplicated asset name: {asset.name}")
        names.add(asset.name)
    return sorted(assets, key=lambda item: item.name)


def pack_header(total_size: int, entry_count: int, entry_offset: int, data_offset: int,
                header_crc: int, image_crc: int) -> bytes:
    return HEADER_STRUCT.pack(
        MAGIC,
        VERSION,
        HEADER_SIZE,
        total_size,
        entry_count,
        entry_offset,
        data_offset,
        header_crc,
        image_crc,
        0, 0, 0, 0, 0, 0, 0, 0,
    )


def build_image(assets: list[Asset]) -> bytes:
    entry_offset = HEADER_SIZE
    data_offset = align_up(HEADER_SIZE + ENTRY_SIZE * len(assets))
    entries = []
    payload = bytearray()

    for asset in assets:
        rel_offset = data_offset + len(payload)
        name = asset.name.encode("ascii")
        entries.append(
            ENTRY_STRUCT.pack(
                name + b"\0" * (32 - len(name)),
                asset.type_id,
                rel_offset,
                len(asset.data),
                crc32(asset.data),
                asset.flags,
                0,
                0,
                0,
            )
        )
        payload.extend(asset.data)
        pad = align_up(len(payload)) - len(payload)
        if pad:
            payload.extend(b"\xFF" * pad)

    metadata = b"".join(entries)
    total_size = data_offset + len(payload)
    header = pack_header(total_size, len(assets), entry_offset, data_offset, 0, 0)
    image = bytearray(header + metadata)
    if len(image) < data_offset:
        image.extend(b"\xFF" * (data_offset - len(image)))
    image.extend(payload)

    header_crc = crc32(bytes(image[:data_offset]))
    image[:HEADER_SIZE] = pack_header(total_size, len(assets), entry_offset, data_offset, header_crc, 0)
    image_crc = crc32(bytes(image))
    image[:HEADER_SIZE] = pack_header(total_size, len(assets), entry_offset, data_offset, header_crc, image_crc)
    return bytes(image)


def verify_image(image: bytes) -> list[tuple[str, int, int, int]]:
    if len(image) < HEADER_SIZE:
        raise ValueError("image too small")
    fields = HEADER_STRUCT.unpack_from(image, 0)
    magic, version, header_size, total_size, entry_count, entry_offset, data_offset, header_crc, image_crc = fields[:9]
    if magic != MAGIC:
        raise ValueError(f"invalid magic: 0x{magic:08X}")
    if version != VERSION or header_size != HEADER_SIZE:
        raise ValueError("unsupported image version/header")
    if total_size != len(image):
        raise ValueError(f"size mismatch: header={total_size}, file={len(image)}")

    header_zero = bytearray(image[:HEADER_SIZE])
    HEADER_STRUCT.pack_into(header_zero, 0, magic, version, header_size, total_size, entry_count,
                            entry_offset, data_offset, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0)
    metadata = bytes(header_zero) + image[HEADER_SIZE:data_offset]
    if crc32(metadata) != header_crc:
        raise ValueError("header crc mismatch")

    image_zero = bytearray(image)
    HEADER_STRUCT.pack_into(image_zero, 0, magic, version, header_size, total_size, entry_count,
                            entry_offset, data_offset, header_crc, 0, 0, 0, 0, 0, 0, 0, 0, 0)
    if crc32(bytes(image_zero)) != image_crc:
        raise ValueError("image crc mismatch")

    records = []
    for i in range(entry_count):
        offset = entry_offset + i * ENTRY_SIZE
        name_raw, type_id, data_pos, size, data_crc, flags, _r0, _r1, _r2 = ENTRY_STRUCT.unpack_from(image, offset)
        name = name_raw.split(b"\0", 1)[0].decode("ascii")
        if data_pos + size > len(image):
            raise ValueError(f"{name}: data range out of image")
        if crc32(image[data_pos:data_pos + size]) != data_crc:
            raise ValueError(f"{name}: data crc mismatch")
        records.append((name, type_id, data_pos, size))
    return records


def main() -> int:
    top = Path(__file__).resolve().parents[2]
    default_asset_dir = top / "project" / "iwo_device" / "exflash" / "asset"
    default_output = top / "project" / "iwo_device" / "exflash" / "asset.bin"

    parser = argparse.ArgumentParser(description="Merge iwo external flash assets.")
    parser.add_argument("--asset-dir", type=Path, default=default_asset_dir)
    parser.add_argument("--out", type=Path, default=default_output)
    args = parser.parse_args()

    gif_config = read_gif_config(top)
    assets = collect_assets(args.asset_dir, gif_config)
    if not assets:
        raise SystemExit("no assets found")

    image = build_image(assets)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(image)
    records = verify_image(image)

    print(f"output: {args.out}")
    print(f"size: {len(image)} bytes")
    print(f"assets: {len(records)}")
    print(f"gif: {gif_config.width}x{gif_config.height} {gif_config.fps}fps {gif_config.pixel_format}")
    print("-" * 72)
    for name, type_id, offset, size in records:
        type_name = "OPUS" if type_id == TYPE_OPUS else "GIF"
        print(f"{name:<32} {type_name:<4} offset=0x{offset:08X} size={size}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
