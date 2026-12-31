"""Compare consecutive scene captures from the E06 bench (Pillow and NumPy)."""
import argparse
from pathlib import Path

import numpy as np
from PIL import Image


def read(folder, index, kind):
    with Image.open(folder / f"{index}-{kind}.ppm") as image:
        return np.asarray(image.convert("RGB"), dtype=np.int16)


def compare(folder):
    previous = None
    for path in sorted(folder.glob("*-generated.ppm"), key=lambda p: int(p.stem.split("-")[0])):
        index = path.stem.split("-")[0]
        drawn, scene, generated = (read(folder, index, kind)
                                   for kind in ("drawn", "hudless", "generated"))
        if drawn.shape != scene.shape or drawn.shape != generated.shape:
            raise ValueError(f"{index}: inconsistent dimensions")
        clean = np.abs(drawn - scene).max(axis=2) <= 1
        delta = np.abs(generated - drawn)
        print(index, "scene RGB MAE", delta[clean].mean(axis=0).round(2))
        if previous is not None and int(index) == previous[0] + 1:
            # Restrict to stable colored pixels outside the HUD in both frames.
            stable = clean & previous[2] & (np.abs(previous[1] - drawn).max(axis=2) <= 2)
            mask = stable & (np.abs(drawn[:, :, 0] - drawn[:, :, 2]) > 30)
            if mask.any():
                rgb = delta[mask].mean(axis=0)
                print(index, "stable pixels", mask.sum(), "RGB MAE", rgb.round(2))
                yield rgb
        previous = int(index), drawn, clean


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("shots", type=Path)
    parser.add_argument("--max-error", type=float, help="maximum per-channel mean on stable pixels")
    args = parser.parse_args()
    samples = list(compare(args.shots))
    if not samples:
        parser.error("no consecutive captures with stable colored pixels")
    if args.max_error is not None and np.max(samples) > args.max_error:
        raise SystemExit("Stable color error exceeds limit")
