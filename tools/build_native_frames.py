import argparse
import json
import struct
from functools import lru_cache
from pathlib import Path

from PIL import Image

args = argparse.ArgumentParser(description='Convert the remastered footman to the Combat frame layout.')
args.add_argument('art',type=Path,help='Remastered hd/unit directory')
args.add_argument('original_grp',type=Path,help='Combat art/unit/human/grunt.grp')
args.add_argument('palette_directory',type=Path,help='Extracted Combat art/bgs directory')
args.add_argument('output_grp',type=Path)
opts = args.parse_args()
art = opts.art
original = opts.original_grp.read_bytes()
count, width, height = struct.unpack_from('<HHH', original)
palettes = [p.read_bytes() for p in sorted(opts.palette_directory.glob('*/*.ppl'))]
if len(palettes) != 4 or any(len(p) != 768 for p in palettes):
    raise ValueError('Expected four Warcraft II tileset palettes')
palette = palettes[0]
# Use stable terrain-independent colors and reserve the player remapping ramp.
colors = {i: tuple(round(v*255/63) for v in palette[i*3:i*3+3])
          for i in range(32, 200) if all(p[i*3:i*3+3] == palette[i*3:i*3+3] for p in palettes)}
print('Shared palette indices', len(colors))

@lru_cache(maxsize=65536)
def nearest(rgb):
    return min(colors, key=lambda i: sum((a-b)**2 for a,b in zip(rgb,colors[i])))

def load_atlas(name):
    base = art / ('units_human_common_' + name)
    return Image.open(base.with_suffix('.png')), json.loads(base.with_suffix('.json').read_text())['frames']

def unpack(atlas, key, mode):
    image, frames = atlas
    info = frames[key]
    assert not info['rotated']
    rect, offset, size = (info[k] for k in ('frame','spriteSourceSize','sourceSize'))
    x, y = rect['x'], rect['y']
    cropped = image.crop((x,y,x+rect['w'],y+rect['h'])).convert(mode)
    canvas = Image.new(mode, (size['w'],size['h']))
    canvas.paste(cropped,(offset['x'],offset['y']))
    return canvas.resize((width,height),Image.Resampling.LANCZOS)

sprites = load_atlas('sprites')
masks = load_atlas('masks')
headers = bytearray()
data = bytearray()
expected = []
for n in range(count):
    image = unpack(sprites, f'grunt_{n}', 'RGBA')
    mask = unpack(masks, f'grunt_{n}_team', 'L')
    box = image.getchannel('A').point(lambda a: 255 if a>=96 else 0).getbbox()
    left,top,right,bottom = box
    w,h = right-left,bottom-top
    rows, offsets = bytearray(),bytearray()
    pixels = []
    for y in range(top,bottom):
        offsets.extend(struct.pack('<H',2*h+len(rows)))
        line = []
        for x in range(left,right):
            r,g,b,a = image.getpixel((x,y))
            team = mask.getpixel((x,y))
            if a<96: value=None
            elif team>=28: value=211-min(3,team*4//256)
            else: value=nearest((r,g,b))
            line.append(value)
        pixels.append(line)
        x=0
        while x<w:
            end=x+1
            while end<w and (line[end] is None)==(line[x] is None) and end-x<63:
                end+=1
            if line[x] is None: rows.append(128+end-x)
            else:
                rows.append(end-x)
                rows.extend(line[x:end])
            x=end
    expected.append(pixels)
    headers.extend(struct.pack('<4BI',left,top,w,h,6+8*count+len(data)))
    data.extend(offsets+rows)

output = opts.output_grp
output.parent.mkdir(parents=True,exist_ok=True)
output.write_bytes(original[:6]+headers+data)
# Reparse every scanline from its on-disk offset.
encoded = output.read_bytes()
for n,frame in enumerate(expected):
    x,y,w,h,base=struct.unpack_from('<4BI',encoded,6+8*n)
    assert x+w<=width and y+h<=height
    for row,wanted in enumerate(frame):
        pos = base+struct.unpack_from('<H',encoded,base+row*2)[0]
        decoded=[]
        while len(decoded)<w:
            tag=encoded[pos];pos+=1
            if tag&128: decoded.extend([None]*(tag&127))
            elif tag&64:
                decoded.extend([encoded[pos]]*(tag&63));pos+=1
            else: decoded.extend(encoded[pos:pos+tag]); pos+=tag
        assert decoded==wanted
print('Validated frames',count,'canvas',width,height,'file size',len(encoded))
