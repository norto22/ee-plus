"""The super-resolution models (EEP_SR_MODELS), for every tool that makes a picture larger."""
import functools
import os

import cv2
import numpy as np
from PIL import Image

from paths import need


@functools.lru_cache(maxsize=None)
def model(kind, scale):
    # `make data` runs several of these side by side: with a thread for every core in each they only wait for each other
    cv2.setNumThreads(1)
    m = cv2.dnn_superres.DnnSuperResImpl_create()
    m.readModel(os.path.join(need('EEP_SR_MODELS'), f'{kind.upper()}_x{scale}.pb'))
    m.setModel(kind, scale)
    return m


def upscale(img, kind, scale, pad=4, wrap=False):
    """`img` at `scale` times its size: the colours by the model, the transparency (if any) by Lanczos. `pad`
    pixels are added around it first and cut off again, so that the model has no border to smear; `wrap` takes
    them from the other side, for tiles that must stay seamless."""
    rgb = np.asarray(img.convert('RGB'))
    if pad:
        rgb = np.pad(rgb, ((pad, pad), (pad, pad), (0, 0)), mode='wrap' if wrap else 'edge')
    up = cv2.cvtColor(model(kind, scale).upsample(cv2.cvtColor(rgb, cv2.COLOR_RGB2BGR)), cv2.COLOR_BGR2RGB)
    k, w, h = pad * scale, img.width * scale, img.height * scale
    out = Image.fromarray(up[k:k + h, k:k + w])
    if img.mode == 'RGBA':
        out.putalpha(img.getchannel('A').resize((w, h), Image.LANCZOS))
    return out
