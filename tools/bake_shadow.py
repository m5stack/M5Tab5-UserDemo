"""Integrate one rounded corner of the Tab5X card shadow into an RGB565 blend table."""
import math
from pathlib import Path
import sys

RADIUS = 36
REACH = 52
SIGMA = 18.0


def cdf(x):
    return 0.5 * math.erfc(-x / (math.sqrt(2) * SIGMA))


def corner(x, y):
    # Infinite quadrant minus the part missing from its rounded corner.
    value = cdf(x) * cdf(y)
    for row in range(RADIUS):
        inset = RADIUS - math.sqrt(RADIUS**2 - (RADIUS - row - 0.5) ** 2)
        value -= (cdf(x) - cdf(x - inset)) * (cdf(y - row) - cdf(y - row - 1))
    return round(max(0, value) * 255)


def blend(amount, quality):
    levels = (0, 0.5, 0.725, 1, 1.35, 1.8)
    sigma = levels[-1] * quality * min(1, 2 * amount)
    index = next(i for i in range(len(levels) - 1) if sigma <= levels[i + 1])
    lo, hi = levels[index:index + 2]
    t = (sigma - lo) / (hi - lo)
    if index == 0 and sigma > 0:
        def center(s):
            return (1 + 2 * math.exp(-0.5 / (s * s))) ** -2

        t = (1 - center(sigma)) / (1 - center(hi))
    gain = round(256 * (1 - 0.5 * amount))
    right = round(gain * t)
    return index, gain - right, right


if __name__ == "__main__":
    with Path(sys.argv[1]).open("w", encoding="ascii") as out:
        out.write(f"constexpr int reach = {REACH}, radius = {RADIUS};\n")
        end = RADIUS + REACH
        out.write(f"constexpr uint8_t coverage[][{end + REACH + 1}] = {{\n")
        for y in range(-REACH, end + 1):
            row = [corner(x + 0.5, y + 0.5) for x in range(-REACH, end + 1)]
            out.write("    {" + ", ".join(map(str, row)) + "},\n")
        out.write("};\n")

        out.write("constexpr Blend blends[][256] = {\n")
        for step in range(1, 9):
            out.write("    {\n")
            for i in range(256):
                out.write("        {%d, %d, %d},\n" % blend(i / 255, step / 8))
            out.write("    },\n")
        out.write("};\n")
