"""The stone behind the Scenario Editor's tools (build_mod.py)."""
import os

from sstwrite import write_sst


def editor_ground(path):
    """the ground of the Scenario Editor's tools (src/renderer/editor.c): 256 x 256 of stone, the same at every edge,
    with the joint of a slab along its head"""
    import numpy as np                                      # only where a picture is made
    from PIL import Image
    rng = np.random.default_rng(7)
    grain = np.zeros((256, 256))
    for cells, weight in ((4, 7.0), (16, 5.0), (64, 4.0), (256, 3.0)):     # soft clouds down to fine specks
        k, at = rng.uniform(-1, 1, (cells, cells)), np.arange(256) * cells / 256
        i, f = at.astype(int), at % 1
        f, j = f * f * (3 - 2 * f), (i + 1) % cells
        rows = k[i] * (1 - f)[:, None] + k[j] * f[:, None]
        grain += weight * (rows[:, i] * (1 - f) + rows[:, j] * f)
    px = np.clip(np.array((0x96, 0x94, 0x87)) + grain[:, :, None], 0, 255)          # the stone of EE+'s own pages
    px[:3], px[3:5] = (0x26, 0x25, 0x1f), (0xcb, 0xc9, 0xbb)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    write_sst(path, Image.fromarray(px.astype('uint8'), 'RGB'))
