"""Compare motion-vector scale hypotheses against adjacent HUD-free E06 frames."""
import argparse
from pathlib import Path

import numpy as np
from PIL import Image

from fg_color import read


def measure(folder, index, region):
    previous = read(folder, index - 1, "hudless")
    current = read(folder, index, "hudless")
    height, width = current.shape[:2]
    if previous.shape != current.shape:
        raise ValueError("Scene dimensions changed")
    with Image.open(folder / f"{index}-motion.ppm") as preview:
        mw, mh = preview.size
    vectors = np.fromfile(folder / f"{index}-motion.ppm.f32", dtype="<f4").reshape(mh, mw, 2)
    x, y, w, h = region
    if min(x, y) < 0 or min(w, h) < 1 or x + w > width or y + h > height:
        raise ValueError("Invalid scene region")
    yy, xx = np.mgrid[y:y+h, x:x+w]
    # Pixel centers in the scene, nearest motion sample, then convert host pixels to scene pixels.
    flow = vectors[((yy + .5) * mh / height).astype(int),
                   ((xx + .5) * mw / width).astype(int)] * [width / mw, height / mh]
    if not np.isfinite(flow).all():
        raise ValueError("Non-finite motion")
    scales = (0, 1, -1, .5, 2)
    mask = np.ones(xx.shape, dtype=bool)
    # Keep identical source pixels for every hypothesis, including reversed motion.
    for scale in scales:
        u = np.rint(xx + scale * flow[:, :, 0])
        v = np.rint(yy + scale * flow[:, :, 1])
        mask &= (u >= 0) & (u < width) & (v >= 0) & (v < height)
    if not mask.any():
        raise ValueError("No common pixels")
    print(index, "common pixels", mask.sum(), "of", mask.size)
    for scale in scales:
        u = np.rint(xx[mask] + scale * flow[:, :, 0][mask]).astype(int)
        v = np.rint(yy[mask] + scale * flow[:, :, 1][mask]).astype(int)
        error = np.abs(previous[v, u] - current[yy[mask], xx[mask]])
        print(scale, "RGB MAE", round(float(error.mean()), 2))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("frames", type=int, nargs="+")
    parser.add_argument("--region", type=int, nargs=4, required=True, metavar=("X", "Y", "W", "H"))
    args = parser.parse_args()
    for frame in args.frames:
        measure(args.folder, frame, args.region)
