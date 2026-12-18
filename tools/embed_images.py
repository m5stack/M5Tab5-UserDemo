"""Embed one board's little-endian RGB565 and premultiplied ARGB8888 artwork."""
import argparse
from pathlib import Path
import re
import struct


def embed(path, out):
    match = re.fullmatch(r"([a-z][a-z0-9_]*)\.(\d+)x(\d+)\.(rgb565|argb8888)", path.name)
    if not match:
        raise ValueError(f"Invalid image name: {path}")
    name, width, height, fmt = match.groups()
    width, height = int(width), int(height)
    argb = fmt == "argb8888"
    size = 4 if argb else 2
    raw = path.read_bytes()
    if not (0 < width <= 32767 and 0 < height <= 32767 and len(raw) == width * height * size):
        raise ValueError(f"Invalid dimensions or byte count: {path}")
    out.write(f"alignas(4) static constexpr uint{size * 8}_t {name}_pixels[] = {{\n")
    for offset in range(0, len(raw), 16 * size):
        block = raw[offset:offset + 16 * size]
        pixels = struct.unpack(f"<{len(block) // size}{'I' if argb else 'H'}", block)
        out.write("    " + ", ".join(map(hex, pixels)) + ",\n")
    out.write("};\n")
    pixel_format = "kArgb8888" if argb else "kRgb565"
    out.write(f"const SurfaceView {name}{{{name}_pixels, {width}, {height}, "
              f"{width * size}, PixelFormat::{pixel_format}}};\n\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("images", nargs="+", type=Path)
    args = parser.parse_args()
    with args.output.with_suffix(".tmp").open("w", encoding="utf-8") as output:
        output.write('#include <assets/images.h>\nnamespace assets {\nusing namespace mcui::render;\n')
        for image in args.images:
            embed(image, output)
        output.write("}  // namespace assets\n")
    args.output.with_suffix(".tmp").replace(args.output)
