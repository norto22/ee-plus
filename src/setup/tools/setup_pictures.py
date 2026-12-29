"""Setup's two pictures (wizard.bmp, 164x314, and header.bmp, 150x57) in the look of the original game: dark stone in a
silver frame, the title in red and gold.
usage: setup_pictures.py <a bold serif .ttf> <a plain sans .ttf> [<out folder>]"""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

S = 4                                                     # drawn at four times the size, then made smaller: smooth edges
STONE, SILVER, SHADE, TITLE, GOLD, LIGHT = (47, 45, 37), (195, 200, 189), (86, 83, 74), (143, 31, 22), (236, 220, 174), (221, 216, 196)


def stone(w, h):
    """dark stone: soft patches and a fine grain, always the same"""
    rng = np.random.default_rng(12)
    grain = rng.normal(0, 5, (h, w))
    for size, k in ((40, 9), (12, 5)):
        small = Image.fromarray(rng.normal(0, k, (h // size + 2, w // size + 2)).astype(np.float32))
        grain += np.asarray(small.resize((w, h), Image.BICUBIC))
    return Image.fromarray((np.array(STONE) + grain[:, :, None]).clip(0, 255).astype(np.uint8))


def framed(w, h):
    img = stone(w, h).resize((w * S, h * S), Image.LANCZOS)
    d = ImageDraw.Draw(img)
    for i, c in ((3, SHADE), (4, SILVER), (6, SHADE)):
        d.rectangle([i * S, i * S, (w - i) * S - 1, (h - i) * S - 1], outline=c, width=S)
    return img, d


def text(d, middle, line, **look):
    d.text((middle[0] * S, middle[1] * S), line, anchor='mm', **look)


def main(serif, sans, out):
    img, d = framed(164, 314)
    big, mark, plain = ImageFont.truetype(serif, 31 * S), ImageFont.truetype(serif, 24 * S), ImageFont.truetype(sans, 10 * S)
    for y, line in ((62, 'EMPIRE'), (94, 'EARTH')):
        text(d, (82, y), line, font=big, fill=TITLE, stroke_width=S, stroke_fill=GOLD)
    d.line([34 * S, 118 * S, 130 * S, 118 * S], fill=SILVER, width=S)
    text(d, (82, 140), 'EE+', font=mark, fill=GOLD)
    for y, line in ((206, 'The original look,'), (221, 'sharp up to 4K'), (245, 'Shadows, water, weather'), (269, 'Report after every match')):
        text(d, (82, y), line, font=plain, fill=LIGHT)
    img.resize((164, 314), Image.LANCZOS).save(os.path.join(out, 'wizard.bmp'))
    img, d = framed(150, 57)
    text(d, (75, 22), 'EMPIRE EARTH', font=ImageFont.truetype(serif, 15 * S), fill=GOLD)
    text(d, (75, 40), 'EE+', font=ImageFont.truetype(serif, 13 * S), fill=LIGHT)
    img.resize((150, 57), Image.LANCZOS).save(os.path.join(out, 'header.bmp'))


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
