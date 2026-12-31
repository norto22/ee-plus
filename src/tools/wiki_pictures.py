"""The pictures of the wiki (gen_wiki.py), out of the player's own copy of the game."""
import io
import os
import struct

PIC = 128


def pictures(names, folders, out):
    """pictures.dat: "EEWP", the count and the size of a side, then for each picture 256 colours (BGRA) and its pixels:
    the wiki reads the one it shows. The sharp picture of hdtex.py, or the game's own made larger. folders is
    [(unpacked data, hdtex.py's folder)], the first that has the texture gives it."""
    from PIL import Image
    from sst import read_sst
    from upscale import upscale
    with open(out, 'wb') as f:
        f.write(b'EEWP' + struct.pack('<II', len(names), PIC))
        for name in names:
            unpacked, hd = next(f for f in folders if os.path.exists(os.path.join(f[0], 'textures', name)))
            sharp = os.path.join(hd, name)
            path = sharp if os.path.exists(sharp) else os.path.join(unpacked, 'textures', name)
            img = Image.open(io.BytesIO(read_sst(path)[1]) if name.endswith('.sst') else path).convert('RGB')
            if img.width < PIC:
                img = upscale(img.convert('RGBA'), 'edsr', 4).convert('RGB')
            img = img.resize((PIC, PIC), Image.LANCZOS).quantize(256)
            rgb = (img.getpalette() + [0] * 768)[:768]
            f.write(b''.join(bytes((rgb[i + 2], rgb[i + 1], rgb[i], 255)) for i in range(0, 768, 3)) + img.tobytes())


def picture_names(entries, buttons, there):
    """gives each page the number of its picture (-1: none); returns the pictures' files"""
    there = {f.lower() for f in there}
    names = []
    for e in entries:
        stem = buttons.get(e.button, '').replace('/', '\\').split('\\')[-1].lower().removesuffix('.sst')
        # The Art of Conquest writes .sst behind the name and has a .tga
        name = next((stem + end for end in ('.sst', '.tga') if stem + end in there), None)
        if e.button <= 0 or not name:
            e.picture = -1
            continue
        if name not in names:
            names.append(name)
        e.picture = names.index(name)
    return names
