"""Render PaperStudio logo SVG sources to PNG/ICO with zero extra dependencies.

The SVG sources are deliberately restricted to a tiny subset that this script
can rasterize with the Python standard library (xml.etree) + PIL ImageDraw:
  - rect  with x/y/width/height/rx/fill/stroke/stroke-width
  - circle with cx/cy/r/fill
  - path  with M/L/H/V/Z commands, fill/stroke/stroke-width, round caps/joins
No <style>, CSS variables, gradients, filters, transform, opacity or <text>.

Usage:
    python tools/export_logo.py            # generate all PNGs + ICO
    python tools/export_logo.py --verify   # verify generated files
"""

from __future__ import annotations

import argparse
import io
import re
import struct
import xml.etree.ElementTree as ET
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
ICONS = ROOT / "resources" / "icons"
MAIN = ICONS / "paperstudio-logo.svg"
COMPACT = ICONS / "paperstudio-logo-compact.svg"

PNG_SIZES = (16, 32, 48, 64, 128, 256, 512)
ICO_SIZES = (16, 24, 32, 48, 64, 128, 256)
ALLOWED_COLORS = {"#2563EB", "#1D4ED8", "#EFF6FF", "#7C3AED", "#FFFFFF", "#94A3B8"}

_TOKEN = re.compile(r"[MLHVZmlhvz]|-?\d*\.\d+|-?\d+")


def color(value: str | None) -> tuple[int, int, int, int] | None:
    if not value or value.lower() == "none":
        return None
    value = value.strip().upper()
    if not re.fullmatch(r"#[0-9A-F]{6}", value):
        raise ValueError(f"unsupported color: {value}")
    return (int(value[1:3], 16), int(value[3:5], 16), int(value[5:7], 16), 255)


def parse_path(d: str, scale: float) -> list[tuple[float, float]]:
    tokens = _TOKEN.findall(d)
    pts: list[tuple[float, float]] = []
    i = 0
    x = y = 0.0
    while i < len(tokens):
        cmd = tokens[i].upper()
        i += 1
        if cmd == "M" or cmd == "L":
            x = float(tokens[i]) * scale
            y = float(tokens[i + 1]) * scale
            i += 2
            pts.append((x, y))
        elif cmd == "H":
            x = float(tokens[i]) * scale
            i += 1
            pts.append((x, y))
        elif cmd == "V":
            y = float(tokens[i]) * scale
            i += 1
            pts.append((x, y))
        elif cmd == "Z":
            if pts:
                pts.append(pts[0])
                x, y = pts[0]
        else:
            raise ValueError(f"unsupported path command: {cmd}")
    return pts


def render(svg_path: Path, n: int) -> Image.Image:
    """Render an SVG to an n x n RGBA image using supersampling."""
    s = 8 if n <= 64 else 4
    size = n * s
    im = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    scale = size / 512.0

    root = ET.parse(svg_path).getroot()
    for el in root.iter():
        tag = el.tag.split("}")[-1]
        fill = color(el.get("fill"))
        stroke = color(el.get("stroke"))
        sw = float(el.get("stroke-width", "0")) * scale

        if tag == "rect":
            x = float(el.get("x", "0")) * scale
            y = float(el.get("y", "0")) * scale
            w = float(el.get("width", "0")) * scale
            h = float(el.get("height", "0")) * scale
            rx = float(el.get("rx", "0")) * scale
            box = (x, y, x + w, y + h)
            if fill:
                if rx > 0:
                    d.rounded_rectangle(box, radius=rx, fill=fill)
                else:
                    d.rectangle(box, fill=fill)
            if stroke and sw > 0:
                if rx > 0:
                    d.rounded_rectangle(box, radius=rx, outline=stroke, width=int(round(sw)))
                else:
                    d.rectangle(box, outline=stroke, width=int(round(sw)))

        elif tag == "circle":
            cx = float(el.get("cx", "0")) * scale
            cy = float(el.get("cy", "0")) * scale
            r = float(el.get("r", "0")) * scale
            if fill:
                d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=fill)
            if stroke and sw > 0:
                d.ellipse((cx - r, cy - r, cx + r, cy + r), outline=stroke, width=int(round(sw)))

        elif tag == "path":
            pts = parse_path(el.get("d", ""), scale)
            if len(pts) < 2:
                continue
            if fill and len(pts) >= 3:
                d.polygon(pts, fill=fill)
            if stroke and sw > 0:
                width = max(1, int(round(sw)))
                d.line(pts, fill=stroke, width=width, joint="curve")
                # round caps / joins
                r = sw / 2.0
                for px, py in pts:
                    d.ellipse((px - r, py - r, px + r, py + r), fill=stroke)

    return im.resize((n, n), Image.Resampling.LANCZOS)


def source_for(n: int) -> Path:
    return COMPACT if n <= 48 else MAIN


def write_ico(images: dict[int, Image.Image], out: Path) -> None:
    entries: list[tuple[int, bytes]] = []
    for n in ICO_SIZES:
        buf = io.BytesIO()
        images[n].save(buf, format="PNG")
        entries.append((n, buf.getvalue()))

    header = struct.pack("<HHH", 0, 1, len(entries))
    offset = 6 + 16 * len(entries)
    dirs = bytearray()
    blobs = bytearray()
    for n, data in entries:
        dim = 0 if n == 256 else n
        dirs += struct.pack("<BBBBHHII", dim, dim, 0, 0, 1, 32, len(data), offset)
        offset += len(data)
        blobs += data
    out.write_bytes(header + bytes(dirs) + bytes(blobs))


def generate() -> None:
    ICONS.mkdir(parents=True, exist_ok=True)
    images: dict[int, Image.Image] = {}
    for n in PNG_SIZES:
        img = render(source_for(n), n)
        img.save(ICONS / f"paperstudio-{n}.png")
        images[n] = img
        print(f"PNG  paperstudio-{n}.png  {n}x{n}")
    for n in ICO_SIZES:
        if n not in images:
            images[n] = render(source_for(n), n)
    write_ico(images, ICONS / "paperstudio.ico")
    print(f"ICO  paperstudio.ico  {len(ICO_SIZES)} sizes")


def verify() -> None:
    errors: list[str] = []

    for svg in (MAIN, COMPACT):
        root = ET.parse(svg).getroot()
        if root.get("viewBox") != "0 0 512 512":
            errors.append(f"{svg.name}: viewBox mismatch")
        text = svg.read_text(encoding="utf-8")
        for forbidden in ("<style", "linearGradient", "radialGradient", "<text", "<image", "transform=", "opacity="):
            if forbidden in text:
                errors.append(f"{svg.name}: forbidden element {forbidden}")
        for found in set(re.findall(r"#[0-9A-Fa-f]{6}", text)):
            if found.upper() not in ALLOWED_COLORS:
                errors.append(f"{svg.name}: color outside token set: {found}")

    for n in PNG_SIZES:
        p = ICONS / f"paperstudio-{n}.png"
        if not p.exists():
            errors.append(f"missing {p.name}")
            continue
        im = Image.open(p)
        if im.size != (n, n) or im.mode != "RGBA":
            errors.append(f"{p.name}: size/mode {im.size}/{im.mode}")
        if im.getpixel((0, 0))[3] != 0:
            errors.append(f"{p.name}: corner not transparent")

    ico = ICONS / "paperstudio.ico"
    if not ico.exists():
        errors.append("missing paperstudio.ico")
    else:
        data = ico.read_bytes()
        if data[:4] != b"\x00\x00\x01\x00":
            errors.append("ICO header invalid")
        count = struct.unpack("<H", data[4:6])[0]
        if count != len(ICO_SIZES):
            errors.append(f"ICO entry count {count} != {len(ICO_SIZES)}")
        sizes = {s[0] for s in Image.open(ico).ico.sizes()}
        expected = set(ICO_SIZES)
        if sizes != expected:
            errors.append(f"ICO sizes {sorted(sizes)} != {sorted(expected)}")

    if errors:
        for e in errors:
            print(f"FAIL {e}")
        raise SystemExit(1)
    print(f"VERIFY PASS: 2 SVG, {len(PNG_SIZES)} PNG, ICO with {len(ICO_SIZES)} sizes")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--verify", action="store_true")
    args = parser.parse_args()
    if args.verify:
        verify()
    else:
        generate()
        verify()


if __name__ == "__main__":
    main()
