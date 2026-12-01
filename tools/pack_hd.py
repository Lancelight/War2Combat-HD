"""Build the display atlas and indexed templates from the installed assets."""
import json
from pathlib import Path
import struct
import sys
from collections import Counter
from PIL import Image

art, grp, dest = map(Path,sys.argv[1:])
dest.mkdir(exist_ok=True)
side = 608
for kind,mode,suffix in [('sprites','RGBA',''),('masks','L','_team')]:
    base = art / ('units_human_common_' + kind)
    table = json.loads(base.with_suffix('.json').read_text())['frames']
    with Image.open(base.with_suffix('.png')) as source:
        atlas = Image.new(mode,(side*8,side*8))
        for i in range(60):
            info = table[f'grunt_{i}{suffix}']
            assert not info['rotated'] and info['sourceSize']=={'w':side,'h':side}
            rect, offset = info['frame'],info['spriteSourceSize']
            x,y,w,h = (rect[k] for k in ('x','y','w','h'))
            tile = source.crop((x,y,x+w,y+h)).convert(mode)
            atlas.paste(tile,(i%8*side+offset['x'],i//8*side+offset['y']))
        atlas.save(dest/(kind+'.png'),compress_level=2)
b=grp.read_bytes()
n,W,H=struct.unpack_from('<3H',b)
assert (n,W,H)==(60,72,72)
templates=[]
for i in range(n):
    x,y,w,h,base=struct.unpack_from('<4BI',b,6+i*8)
    im=Image.new('L',(W,H))
    for row in range(h):
        pos=base+struct.unpack_from('<H',b,base+row*2)[0]
        line=bytearray()
        while len(line)<w:
            tag=b[pos];pos+=1
            if tag&128:line.extend(bytes(tag&127))
            elif tag&64:line.extend(bytes([b[pos]])*(tag&63));pos+=1
            else:line.extend(b[pos:pos+tag]);pos+=tag
        assert len(line)==w
        im.paste(Image.frombytes('L',(w,1),bytes(line)),(x,y+row))
    templates.extend((im,im.transpose(Image.Transpose.FLIP_LEFT_RIGHT)))
def keys(im):
    pixels=im.tobytes()
    for y in range(H):
        for x in range(W-3):
            key=pixels[y*W+x:y*W+x+4]
            if len(set(key))>=3 and min(key)>0 and max(key)<208:
                yield key,x,y
counts=Counter(k for t in templates for k,x,y in keys(t))
with (dest/'frames.bin').open('wb') as out:
    for im in templates:
        candidates=sorted(keys(im),key=lambda e:(counts[e[0]],abs(e[1]-34)+abs(e[2]-36)))
        picks=[]
        for key,x,y in candidates:
            if all(abs(x-a)+abs(y-b)>7 for _,a,b in picks):
                picks.append((key,x,y))
                if len(picks)==3:break
        assert len(picks)==3
        for key,x,y in picks:out.write(key+bytes((x,y)))
        out.write(im.tobytes())
