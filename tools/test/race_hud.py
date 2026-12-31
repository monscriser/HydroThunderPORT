#!/usr/bin/env python3
"""Recognize an advancing race HUD in the isolated 960x540 QA display."""

import argparse
import json
import os
from pathlib import Path
import time

from PIL import Image, ImageChops, ImageGrab


def yellow_mask(image, box):
    crop = image.crop(box).convert("RGB")
    mask = Image.new("1", crop.size)
    mask.putdata([255 if r >= 160 and g >= 100 and 2 * b < r and 2 * g >= r else 0
                  for r, g, b in crop.getdata()])
    return mask


def ink(mask):
    return mask.histogram()[255]


def race_hud(image):
    if image.size != (960, 540):
        raise ValueError("A prova do HUD exige o display virtual de 960×540 da bancada.")
    clock = yellow_mask(image, (177, 56, 264, 100))
    position = yellow_mask(image, (787, 53, 881, 100))
    if 200 <= ink(clock) <= 1150 and 250 <= ink(position) <= 850:
        return clock, position
    return None


def advancing(first, last):
    if first is None or last is None:
        return False
    clock_before, position_before = first
    clock_after, position_after = last
    change = ink(ImageChops.logical_xor(clock_before, clock_after))
    overlap = ink(ImageChops.logical_and(position_before, position_after))
    return change >= 65 and overlap >= 0.55 * min(ink(position_before), ink(position_after))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--timeout", type=int, default=40)
    args = parser.parse_args()
    if args.timeout <= 0:
        parser.error("--timeout precisa ser positivo.")
    output = args.output
    output.mkdir(parents=True, exist_ok=False)
    started = time.monotonic()
    previous = None
    while time.monotonic() - started < args.timeout:
        screen = ImageGrab.grab(xdisplay=os.environ["DISPLAY"])
        current = race_hud(screen)
        if previous and advancing(previous[0], current):
            previous[1].save(output / "hud-before.png")
            screen.save(output / "hud-after.png")
            (output / "hud.json").write_text(json.dumps({
                "source": "changing_race_hud", "resolution": [960, 540],
                "observed_seconds": round(time.monotonic() - previous[2], 3),
            }, indent=2) + "\n", encoding="utf-8")
            return 0
        if current is None:
            previous = None
        elif previous is None:
            previous = (current, screen, time.monotonic())
        time.sleep(2)
    screen.save(output / "hud-timeout.png")
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
