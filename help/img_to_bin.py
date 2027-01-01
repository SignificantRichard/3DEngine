#!/bin/python

from math import floor
import os
from PIL import Image

FLAG_CHAIN_BODY = 0x0001
FLAG_G_IN_HEADER = 0x0002
CHAIN_BIT = 0x80
PAYLOAD_MASK = 0x7F
MAX_CHAIN_VALUE = 0x7FFF  # 14 bits across 2 bytes (7 + 7)
BASE_HEADER_LEN = 14  # header_len(2) + version(2) + payload_len(4) + width(2) + height(2) + rb_palette_count(2)
MAX_HEADER_PALETTE_COLORS = 64  # Put G in header when total unique colors is small


def enforceByte(value: int) -> int:
    return int(value) & 0xFF


def sample2x2(c1, c2, c3, c4):
    return tuple((c1[i] + c2[i] + c3[i] + c4[i]) / 4.0 for i in range(4))


def get_clamped_pixel(image: Image.Image, x: int, y: int):
    width, height = image.size
    cx = min(max(x, 0), width - 1)
    cy = min(max(y, 0), height - 1)
    return image.getpixel((cx, cy))


def pack_u16_le(val: int) -> bytes:
    return bytes([val & 0xFF, (val >> 8) & 0xFF])


def pack_u32_le(val: int) -> bytes:
    return bytes([
        val & 0xFF,
        (val >> 8) & 0xFF,
        (val >> 16) & 0xFF,
        (val >> 24) & 0xFF,
    ])


def encode_body_values(values: list[int], chain_enabled: bool) -> bytearray:
    """
    Encodes a stream of integer values into bytes.
    When chain_enabled is True:
      - Bit 7 (0x80) = 1 means the next byte is chained onto this number.
      - Bit 7 (0x80) = 0 means this byte terminates the number.
      - Lower 7 bits (0x7F) hold the value bits (big-endian 7-bit chunks).
    """
    out = bytearray()
    if not chain_enabled:
        for v in values:
            out.append(enforceByte(v))
        return out

    for raw_v in values:
        v = max(0, int(raw_v))
        if v <= PAYLOAD_MASK:
            out.append(v & PAYLOAD_MASK)
        else:
            clamped = min(v, MAX_CHAIN_VALUE)
            hi = (clamped >> 7) & PAYLOAD_MASK
            lo = clamped & PAYLOAD_MASK
            out.append(CHAIN_BIT | hi)
            out.append(lo)

    return out


def encode_rle_indexed(indices: list[int], chain_enabled: bool) -> bytearray:
    """
    Encodes a stream of values/indices as runs of:
      <run_length (without difference)>, <header_index_or_value>
    """
    if not indices:
        return bytearray()

    tokens: list[int] = []
    run_start = 0
    n = len(indices)

    while run_start < n:
        idx_val = indices[run_start]
        run_end = run_start + 1
        while run_end < n and indices[run_end] == idx_val:
            run_end += 1
        run_len = run_end - run_start
        tokens.append(run_len)
        tokens.append(idx_val)
        run_start = run_end

    return encode_body_values(tokens, chain_enabled)


def decode_chained_stream(data: bytes | bytearray, count: int, chain_enabled: bool) -> list[int]:
    """Reference decoder helper for verifying chained streams in tests or tools."""
    if not chain_enabled:
        return [b for b in data[:count]]

    decoded: list[int] = []
    idx = 0
    while len(decoded) < count and idx < len(data):
        acc = 0
        while idx < len(data):
            b = data[idx]
            idx += 1
            acc = (acc << 7) | (b & PAYLOAD_MASK)
            if (b & CHAIN_BIT) == 0:
                break
        decoded.append(acc)
    return decoded


def processImage(
    fileName: str,
    outPath: str | None = None,
    chain_enabled: bool = False,
):
    in_path = os.path.join("./source/res/raw_images", fileName)
    image = Image.open(in_path).convert("RGBA")
    width, height = image.size
    print(f"Processing {fileName}: {width}x{height} (chain={chain_enabled})")

    l_rb: list[tuple[int, int]] = []
    rb_values: list[int] = []
    g_values: list[int] = []
    a_values: list[int] = []
    unique_colors: set[tuple[int, int, int, int]] = set()

    alpha_enabled = False

    # Single scan for total unique colors, alpha flag, and 1x1 G stream
    for y in range(height):
        for x in range(width):
            color = image.getpixel((x, y))
            rgba = (
                int(floor(color[0])) & 0xFF,
                int(floor(color[1])) & 0xFF,
                int(floor(color[2])) & 0xFF,
                int(floor(color[3])) & 0xFF,
            )
            unique_colors.add(rgba)
            if rgba[3] != 255:
                alpha_enabled = True
            g_values.append(rgba[1])

    # 2x2 pass for RB (palette indices) and A (2x2 alpha color values)
    for y in range(0, height, 2):
        for x in range(0, width, 2):
            rba = sample2x2(
                get_clamped_pixel(image, x, y),
                get_clamped_pixel(image, x, y + 1),
                get_clamped_pixel(image, x + 1, y),
                get_clamped_pixel(image, x + 1, y + 1),
            )

            r = int(floor(rba[0])) & 0xFF
            b = int(floor(rba[2])) & 0xFF
            a = int(floor(rba[3])) & 0xFF

            pair = (r, b)
            if pair not in l_rb:
                l_rb.append(pair)
            rb_idx = l_rb.index(pair)
            rb_values.append(rb_idx)

            if alpha_enabled:
                a_values.append(a)

    total_colors = len(unique_colors)
    g_in_header = total_colors <= MAX_HEADER_PALETTE_COLORS

    g_header_bytes = bytearray()
    g_stream_values: list[int] = g_values
    if g_in_header:
        unique_g: list[int] = []
        for g in g_values:
            if g not in unique_g:
                unique_g.append(g)
        g_to_idx = {g: i for i, g in enumerate(unique_g)}
        g_stream_values = [g_to_idx[g] for g in g_values]
        g_header_bytes.extend(pack_u16_le(len(unique_g) & 0xFFFF))
        for g in unique_g:
            g_header_bytes.append(enforceByte(g))

    # Palette section: l_rb entries (R, B pairs)
    palette_bytes = bytearray()
    for r, b in l_rb:
        palette_bytes.extend((enforceByte(r), enforceByte(b)))

    # Body section: RB (2x2) -> G (1x1) -> A (2x2 if alpha_enabled), each as <run_len, index_or_val>
    body_bytes = bytearray()
    body_bytes.extend(encode_rle_indexed(rb_values, chain_enabled))
    body_bytes.extend(encode_rle_indexed(g_stream_values, chain_enabled))
    if alpha_enabled:
        body_bytes.extend(encode_rle_indexed(a_values, chain_enabled))

    payload = bytes(palette_bytes) + bytes(body_bytes)

    header_len = BASE_HEADER_LEN + len(g_header_bytes)
    version_code = (
        2
        | (FLAG_CHAIN_BODY if chain_enabled else 0)
        | (FLAG_G_IN_HEADER if g_in_header else 0)
    )

    header = bytearray()
    header.extend(pack_u16_le(header_len))
    header.extend(pack_u16_le(version_code))
    header.extend(pack_u32_le(len(payload)))
    header.extend(pack_u16_le(width & 0xFFFF))
    header.extend(pack_u16_le(height & 0xFFFF))
    header.extend(pack_u16_le(len(l_rb) & 0xFFFF))
    header.extend(g_header_bytes)

    if outPath is None:
        base_name = os.path.splitext(fileName)[0]
        outPath = os.path.join("./source/res/images", f"{base_name}.lif")

    with open(outPath, "wb") as f:
        f.write(header)
        f.write(payload)

    variant = "header-g" if g_in_header else "body-g"
    print(
        f"Wrote {outPath}: {len(header) + len(payload)} bytes "
        f"(variant={variant}, unique_colors={total_colors}, header={len(header)}, "
        f"{width}x{height}, palette_rb={len(l_rb)}, body={len(body_bytes)}, alpha={alpha_enabled})"
    )
    return outPath


def main():
    os.makedirs("./source/res/raw_images", exist_ok=True)
    for fileName in sorted(os.listdir("./source/res/raw_images")):
        if fileName.lower().endswith((".png", ".jpg", ".jpeg", ".webp")):
            processImage(fileName, chain_enabled=True)


if __name__ == "__main__":
    main()