"""Prepare native Remastered world sprites and their matching HD atlas references."""
import argparse
from functools import lru_cache
from pathlib import Path
import struct
import tempfile

import numpy as np
from PIL import Image

from native import indexed, make_lut, save_grp
from pack_direct import MOBILE_STOCK, STRUCTURES
from pack import grp_frames, write_record


def records(source):
    with source.open('rb') as stream:
        if stream.read(8) != b'W2HDv002':
            raise ValueError(source)
        while header := stream.read(10):
            kind, keys, w, h, poses, length = struct.unpack('<BB4H', header)
            name = stream.read(length).decode()
            positions = list(struct.iter_unpack('<HBB', stream.read(4 * poses)))
            stream.read(6 * keys)
            pixels = np.frombuffer(stream.read(w * h), np.uint8).reshape(h, w)
            coverage = stream.read((w * h + 7) // 8) if kind == 0 else None
            yield kind, name, positions, pixels, coverage


@lru_cache(maxsize=8)
def page(path):
    with Image.open(path) as image:
        return image.copy()


def origin(full, cropped):
    fy, fx = np.nonzero(full)
    cy, cx = np.nonzero(cropped)
    if not len(fx) or not len(cx):
        return None
    x, y = int(fx.min() - cx.min()), int(fy.min() - cy.min())
    h, w = cropped.shape
    if not np.array_equal(full[y:y+h, x:x+w], cropped):
        raise ValueError('Sprite and atlas origins disagree')
    return x, y


def build(classic, atlas, output):
    palettes = np.fromfile(atlas/'palettes.bin', np.uint8).reshape(4, 256, 3)
    shared = [i for i in range(32, 200) if (palettes[:, i] == palettes[0, i]).all()]
    lut = make_lut(palettes[0].tobytes(), shared)
    # Combat can reuse the same GRP file between seasons. Keep its native
    # silhouette stable and use each season's own atlas for the detail pass.
    sprites = {}
    package = {}
    for group in ('common', 'forest', 'winter', 'swamp', 'xswamp'):
        folder = atlas/group
        dest = output/group
        dest.mkdir(exist_ok=True, parents=True)
        with (dest/'sprite-modes.bin').open('wb') as stream:
            stream.write(b'W2HDv002')
            for kind, name, positions, stock, coverage in records(folder/'records.bin'):
                path, _, number = name.rpartition(':')
                if kind or not path.startswith(('art/unit/human/', 'art/unit/orc/', 'art/unit/monster/')):
                    continue
                frame = int(number)
                if path not in sprites:
                    native = list(grp_frames(classic/path))
                    sprites[path] = native, [im.copy() for im in native], set()
                native, converted, done = sprites[path]
                xy = origin(native[frame], stock)
                if xy is None:
                    continue
                x, y = xy
                h, w = stock.shape
                if frame not in done:
                    p, ax, ay = positions[0]
                    box = (ax*5, ay*5, (ax+w)*5, (ay+h)*5)
                    art = page(folder/f'{p}.png').crop(box).convert('RGBA')
                    mask = page(folder/f'{p}m.png').crop(box).convert('RGB')
                    converted[frame].fill(0)
                    converted[frame][y:y+h,x:x+w] = indexed(art, mask, (w,h), lut)
                    done.add(frame)
                pixels = converted[frame][y:y+h,x:x+w]
                covered = np.unpackbits(np.frombuffer(coverage,np.uint8),bitorder='little')[:w*h].reshape(h,w)
                write_record(stream,0,name,pixels,positions,covered)
    with tempfile.TemporaryDirectory() as scratch:
        # Neutral structures and foundations use indexed references. Tighten their GRP
        # frame headers to the same ink bounds used by command placement.
        for stem in sorted(STRUCTURES):
            path = f'art/unit/other/{stem}.grp'
            frames = list(grp_frames(classic/path))
            sprites[path] = None, frames, None
        for path, (_, frames, _) in sprites.items():
            target = Path(scratch)/path
            save_grp(target,frames)
            stock = (classic/path).read_bytes()
            # Identical original files share a runtime identity.
            package.setdefault(stock,target.read_bytes())
    # Corpse commands already use the same tight GRP bounds as the stock atlas.
    for stem in sorted(MOBILE_STOCK):
        stock = (classic / 'art/unit/other' / (stem + '.grp')).read_bytes()
        package.setdefault(stock, stock)
    with (output/'sprite-modes.grpbin').open('wb') as stream:
        stream.write(b'W2MOD001'+struct.pack('<I',len(package)))
        for stock, remastered in package.items():
            stream.write(struct.pack('<II',len(stock),len(remastered))+stock+remastered)
    print(f'{len(sprites)} sprite files, {len(package)} unique native identities')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for argument in ('classic','atlas','output'):
        parser.add_argument(argument,type=Path)
    args=parser.parse_args()
    build(args.classic,args.atlas,args.output)
