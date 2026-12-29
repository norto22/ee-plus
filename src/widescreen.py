"""Build 16:9 2560x1440 versions of Empire Earth 4:3 menu backgrounds.

Centre: original art upscaled (FSRCNN + light unsharp) to fill the full height (4:3 -> 1920x1440).
Sides: the same art scaled to cover the full width, heavily blurred and darkened, with a soft
shadow where it meets the sharp centre, so the original framed artwork sits on a matching backdrop.
"""
from PIL import Image, ImageFilter, ImageDraw

from upscale import upscale

W, H = 2560, 1440


def fill(img: Image.Image, target_size):
    """AI 2x/3x upscale then exact resize to target, plus gentle sharpening."""
    tw, th = target_size
    scale = 3 if th / img.height > 2.2 else 2
    up = upscale(img.convert('RGB'), 'fsrcnn', scale, pad=0)
    up = up.resize((tw, th), Image.LANCZOS)
    return up.filter(ImageFilter.UnsharpMask(radius=1.2, percent=55, threshold=2))


def widescreen(img: Image.Image, blur=38, darken=0.42):
    img = img.convert('RGB')
    cw = round(H * img.width / img.height)          # centre width at full height (1920 for 4:3)
    centre = fill(img, (cw, H))

    # backdrop: cover-scale, blur, darken, slight warm vignette
    s = max(W / img.width, H / img.height)
    bg = img.resize((round(img.width * s), round(img.height * s)), Image.BICUBIC)
    l, t = (bg.width - W) // 2, (bg.height - H) // 2
    bg = bg.crop((l, t, l + W, t + H)).filter(ImageFilter.GaussianBlur(blur))
    bg = Image.eval(bg, lambda v: int(v * darken))

    # soft shadow behind the centre panel
    shadow = Image.new('L', (W, H), 0)
    x0 = (W - cw) // 2
    ImageDraw.Draw(shadow).rectangle((x0 - 6, 0, x0 + cw + 6, H), fill=200)
    shadow = shadow.filter(ImageFilter.GaussianBlur(28))
    bg = Image.composite(Image.new('RGB', (W, H), (0, 0, 0)), bg, shadow)

    bg.paste(centre, (x0, 0))
    return bg
