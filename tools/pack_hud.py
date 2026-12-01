"""Prepare the human sidebar and a palette reference captured with no selection."""
import json
from pathlib import Path
import sys
from PIL import Image
art, reference, destination = map(Path, sys.argv[1:])
frame=json.loads((art/'BG_Human.json').read_text())['frames']['TopLeft']['frame']
x,y,w,h=(frame[k] for k in ('x','y','w','h'))
with Image.open(art/'BG_Human.png') as png:
    png.crop((x,y,x+w,y+h)).convert('RGBA').save(destination/'sidebar.png')
with Image.open(reference) as shot:
    if shot.mode!='P' or shot.size!=(640,480):
        raise ValueError('Expected an indexed 640 by 480 Combat game capture')
    (destination/'sidebar.idx').write_bytes(shot.crop((0,0,176,464)).tobytes())
