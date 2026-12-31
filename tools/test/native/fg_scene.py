"""Check HUD preservation and scene changes in consecutive E06 race samples."""
import argparse
from pathlib import Path

import numpy as np
from fg_color import read


def check(drawn, clean, generated):
    if drawn.shape != clean.shape or drawn.shape != generated.shape:
        raise ValueError("Dimensions differ")
    layer = np.abs(drawn - clean).max(axis=2)
    error = np.abs(generated - drawn).max(axis=2)
    hud = layer > 40
    changed = (layer <= 1) & (error > 2)
    return int(hud.sum()), int((hud & (error > 2)).sum()), int(changed.sum())


def detail(image, region):
    x, y, width, height = region
    if min(x, y) < 0 or min(width, height) < 2 or x + width > image.shape[1] or y + height > image.shape[0]:
        raise ValueError("Invalid region")
    gray = image[y:y + height, x:x + width].mean(axis=2)
    return tuple(round(float(np.abs(np.diff(gray, axis=a)).mean()), 2) for a in (1, 0))


def inspect(folder, first, region=None):
    previous = None
    for index in range(first, first + 4):
        images = [read(folder, index, kind) for kind in ("drawn", "hudless", "generated")]
        hud, different, moving = check(*images)
        print(index, "HUD", hud, "different", different, "scene changes", moving)
        if region:
            if previous is not None:
                print("Adjacent pixel differences (x,y), previous / generated / current:",
                      previous, detail(images[2], region), detail(images[0], region))
            previous = detail(images[0], region)
        if hud < 1000 or different != 0 or moving < 1000:
            raise ValueError(f"Review frame {index}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("first", type=int, nargs="+", help="First frame of each four-frame race sample")
    parser.add_argument("--region", type=int, nargs=4, metavar=("X", "Y", "WIDTH", "HEIGHT"))
    args = parser.parse_args()
    for start in args.first:
        inspect(args.folder, start, args.region)
