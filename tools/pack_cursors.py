"""Install Remaster pointers through Combat's HardwareCursor plugin in an HD profile."""
import argparse
import json
import os
from pathlib import Path
import shutil
import filecmp
import re
import struct
from PIL import Image

def riff(tag, data):
    return tag + struct.pack('<I', len(data)) + data + bytes(len(data) % 2)

def cursor_image(image, hotspot):
    w, h = image.size
    stride = ((w + 31) // 32) * 4
    mask = bytearray(stride * h)
    alpha = image.getchannel('A')
    for y in range(h):
        for x in range(w):
            if alpha.getpixel((x,y)) == 0:
                mask[(h-1-y)*stride+x//8] |= 128 >> (x%8)
    pixels = image.tobytes('raw','BGRA',0,-1)
    bitmap = struct.pack('<IiiHH6I',40,w,h*2,1,32,0,len(pixels)+len(mask),0,0,0,0)+pixels+mask
    icon = struct.pack('<3H4B2H2I',0,2,1,w,h,0,0,*hotspot,len(bitmap),22)+bitmap
    header = struct.pack('<9I',36,1,1,w,h,32,1,18,1)
    return riff(b'RIFF', b'ACON'+riff(b'anih',header)+riff(b'LIST',b'fram'+riff(b'icon',icon)))

def install(art, profile, size, original):
    entries=json.loads((art/'cursor_hotspots.json').read_text())
    folder=profile/'plugin'
    for index in range(22):
        stock=(original/f'cursor{index}.ani').read_bytes()
        cur=stock.index(b'icon')+8
        w,h=stock[cur+6:cur+8]
        hx,hy=struct.unpack_from('<HH',stock,cur+10)
        entry=entries.get(str(index),{})
        name=entry.get('filename','').split('\\')[-1].replace('_target','target')
        if index in (5,7,9):
            name=('otarget','otarget2','otarget3')[(index-5)//2]
        if index==12:name='watch.png'
        if index in (5,7,9):name+='.png'
        # Combat uses a crosshair for 11 and a menu pointer for 13.
        if index in (11,13):
            pos=cur+22+40
            im=Image.frombytes('RGBA',(w,h),stock[pos:pos+w*h*4],'raw','BGRA',0,-1)
        else:
            im=Image.open(art/name).convert('RGBA')
        if entry and index!=11:
            x,y=entry['x']/im.width,entry['y']/im.height
        else:x,y=hx/w,hy/h
        data=cursor_image(im.resize((size,size),Image.Resampling.LANCZOS),(round(x*size),round(y*size)))
        dest=folder/'Cursors'/f'cursor{index}.ani'
        tmp=dest.with_suffix('.tmp');tmp.write_bytes(data);os.replace(tmp,dest)
    conf=folder/'HardwareCursor.ini';raw=conf.read_bytes()
    tmp=conf.with_suffix('.tmp');tmp.write_bytes(re.sub(rb'(?m)^Size=[^\r\n]*',b'Size=0',raw));os.replace(tmp,conf)
    plugin=folder/'HardwareCursor.w2p'
    source=folder/'disabled/HardwareCursor.w2p'
    if not plugin.exists() or not filecmp.cmp(source,plugin,shallow=False):
        shutil.copyfile(source,plugin)

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    for key in ('art','profile','stock_cursors'):ap.add_argument(key,type=Path)
    ap.add_argument('size',type=int,choices=range(16,256),metavar='SIZE')
    a=ap.parse_args();install(a.art,a.profile,a.size,a.stock_cursors)
