"""Stage portable GPU blocks in the same order as the frame catalogs."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import json,shutil,sys
from PIL import Image
source,dest=map(Path,sys.argv[1:]);dest.mkdir(exist_ok=True,parents=True)
def convert(job):
    src,out=job
    fmt='DXT1' if src.stem.endswith('m') else 'DXT5'
    with Image.open(src) as im: im.save(out,format='DDS',pixel_format=fmt)
    expected=128+1280**2//(2 if fmt=='DXT1' else 1)
    if out.stat().st_size!=expected:raise ValueError(out)
jobs=[]
for name in ['common','forest','winter','swamp','xswamp']:
    folder=dest/name;folder.mkdir(exist_ok=True)
    shutil.copyfile(source/name/'records.bin',folder/'records.bin')
    if (source/'live-switch').is_file():
        shutil.copyfile(source/name/'sprite-modes.bin',folder/'sprite-modes.bin')
    for png in (source/name).glob('*.png'):jobs.append((png,folder/(png.stem+'.dds')))
with ThreadPoolExecutor(3) as pool:list(pool.map(convert,jobs))
for name in ['waterMasks.png','palettes.bin','coverage.json','hud-font.bin','hud-font.png','hud-top.idx','dialog-font.bin','dialog-panels.idx','dialog-skin.png']:shutil.copyfile(source/name,dest/name)
if (source/'live-switch').is_file():
    for name in ('live-switch','sprite-modes.grpbin','native-bodies.bin'):
        shutil.copyfile(source/name,dest/name)
shutil.copyfile(Path(__file__).with_name('sprite-match.comp'), dest/'sprite-match.comp')
print('Staged',len(jobs),'GPU textures')
