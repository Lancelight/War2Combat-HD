"""Build paged HD textures and Classic indexed references for the Combat renderer."""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import re
import struct
import shutil
from native import indexed, make_lut, save_grp
import numpy as np
from PIL import Image

SCALE, PAGE = 5, 256
BIOMES = [('forest','forest','Forest','f'),('winter','iceland','Ice','s'),('swamp','swamp','Swamp','l'),('xswamp','xswamp','XSwamp','x')]
SURFACE_SHIPS = {'battlshp', 'destroy', 'transp', 'tanker', 'tankero'}
RESAMPLE=Image.Resampling.LANCZOS

def periodic_water_channel(name, size):
    with Image.open(Path(__file__).with_name(name)) as source:
        pixels = np.asarray(source.convert('L').resize(size, RESAMPLE), dtype=float)
    # Periodic plus smooth decomposition. Remove the smooth component caused
    # by opposite edges disagreeing, preserving painted detail at the join.
    width, height = size
    boundary = np.zeros_like(pixels)
    boundary[0] = pixels[-1] - pixels[0]
    boundary[-1] = -boundary[0]
    horizontal_jump = pixels[:, -1] - pixels[:, 0]
    boundary[:, 0] += horizontal_jump
    boundary[:, -1] -= horizontal_jump
    eigenvalues = (2 * np.cos(2 * np.pi * np.fft.rfftfreq(width))[None, :]
                   + 2 * np.cos(2 * np.pi * np.fft.fftfreq(height))[:, None] - 4)
    eigenvalues[0, 0] = 1
    correction = np.fft.irfft2(np.fft.rfft2(boundary) / eigenvalues, s=pixels.shape, axes=(0, 1))
    return Image.fromarray(np.clip(np.rint(pixels - correction), 0, 255).astype('uint8'))


def pack_water_pattern(source, destination):
    with Image.open(source) as original:
        pattern = original.convert('RGBA')
    red = periodic_water_channel('wave-crests.png', pattern.size)
    blue = periodic_water_channel('ocean-surface.png', pattern.size)
    Image.merge('RGBA', (red, pattern.getchannel('G'), blue, pattern.getchannel('A'))).save(destination)


def forest_shore_distance(art, wet):
    from scipy.ndimage import distance_transform_edt

    rgb = np.asarray(art.convert('RGB'), dtype=np.int16)
    water = (np.asarray(wet) > 4) & (rgb[..., 2] - rgb[..., :2].max(axis=2) > 8)
    # The neighbouring tile is resolved from the live map in the shader.
    # Seed distance only from actual dry pixels inside this tile.
    if water.all():
        return Image.new('L', art.size, 236)
    distance = distance_transform_edt(water) / SCALE
    return Image.fromarray(np.rint(4 + np.minimum(distance, 32) * 7.25).astype('uint8'))


def grp_frames(path):
    data=path.read_bytes()
    n,width,height=struct.unpack_from('<3H',data)
    for i in range(n):
        x,y,w,h,base=struct.unpack_from('<4BI',data,6+i*8)
        image=np.zeros((height,width),dtype='uint8')
        if path.name=='charms.grp':
            image[y:y+h,x:x+w]=np.frombuffer(data[base:base+w*h],dtype='uint8').reshape(h,w)
            yield image
            continue
        for row in range(h):
            pos=base+struct.unpack_from('<H',data,base+row*2)[0]
            line=bytearray()
            while len(line)<w:
                tag=data[pos];pos+=1
                if not tag:raise ValueError((path,i,row,'zero length run'))
                if tag&128:line.extend(bytes(tag&127))
                elif tag&64:line.extend(bytes([data[pos]])*(tag&63));pos+=1
                else:line.extend(data[pos:pos+tag]);pos+=tag
            if len(line)!=w:raise ValueError((path,i,row,'bad row width'))
            image[y+row,x:x+w]=np.frombuffer(line,dtype='uint8')
        yield image

class Atlas:
    def __init__(self, file):
        self.image=Image.open(file.with_suffix('.png'))
        self.frames=json.loads(file.read_text())['frames']
    def crop(self, key, mode):
        item=self.frames[key]
        x,y,w,h=(item['frame'][k] for k in ('x','y','w','h'))
        assert not item['rotated']
        cropped=self.image.crop((x,y,x+w,y+h))
        return cropped.convert('RGBA').getchannel('A') if mode=='A' else cropped.convert(mode)
    def canvas(self,key,size,mode):
        channel='L' if mode=='A' else mode
        if key not in self.frames:return Image.new(channel,size)
        item=self.frames[key]
        orig=tuple(item['sourceSize'][k] for k in ('w','h'))
        im=Image.new(channel,orig)
        im.paste(self.crop(key,mode),tuple(item['spriteSourceSize'][k] for k in ('x','y')))
        return im.resize(size,RESAMPLE)

def portrait_team_mask(picture, mask, classic):
    # The HD sheets use purple team markings on faces, but other icons
    # use red. Identify the convention from the original player-color area.
    owner = Image.fromarray(((classic >= 208) & (classic <= 211)).astype(np.uint8))
    reference = np.asarray(owner.resize(mask.size, Image.Resampling.NEAREST)).astype(bool)
    weights = np.where(reference, np.asarray(mask), 0)
    red, green, blue = np.asarray(picture.convert('RGB')).transpose(2, 0, 1)
    purple = (blue > green) & (red > green)
    total = weights.sum()
    if not total or weights[purple].sum() < 0.9 * total:
        return mask
    return Image.fromarray(np.where(purple, np.asarray(mask), 0).astype(np.uint8))

def fit_sprite_frames(path, native, frames, reference_art=None):
    if not (path.startswith(('art/unit/human/', 'art/unit/orc/', 'art/unit/monster/')) or path.endswith('mine.grp')):
        return frames
    # Use one transform for every animated pose and its material masks. GRP
    # registration remains fixed, including the margins used for selection.
    target = Image.fromarray(native).getbbox()
    # The Giant Turtle's submerged body is translucent. Its armor alone is
    # too small to register the sprite against the classic silhouette.
    turtle = path in ('art/unit/orc/sub.grp', 'art/unit/orc/l_sub.grp', 'art/unit/orc/x_sub.grp')
    threshold = 24 if turtle else 96
    shapes = [reference_art] if reference_art is not None else [art for art, _ in frames]
    boxes = [art.getchannel('A').point(lambda a: 255 if a >= threshold else 0).getbbox() for art in shapes]
    boxes = [b for b in boxes if b]
    if not target or not boxes:
        return frames
    left, top = min(b[0] for b in boxes), min(b[1] for b in boxes)
    right, bottom = max(b[2] for b in boxes), max(b[3] for b in boxes)
    scale = min((target[2]-target[0])*SCALE/(right-left), (target[3]-target[1])*SCALE/(bottom-top))
    if scale <= 1.0:
        return frames
    cx, cy = (target[0]+target[2])*SCALE/2, (target[1]+target[3])*SCALE/2
    transform = (1/scale, 0, (left+right)/2-cx/scale, 0, 1/scale, (top+bottom)/2-cy/scale)
    return [tuple(im.transform(im.size, Image.Transform.AFFINE, transform, Image.Resampling.BICUBIC)
                  for im in pair) for pair in frames]

class Pages:
    def __init__(self,out):
        self.out=out;self.number=-1;self.image=None
        self.new()
    def new(self):
        self.flush()
        self.number+=1
        self.image=Image.new('RGBA',(PAGE*SCALE,)*2)
        self.mask=Image.new('RGB',self.image.size)
        self.x=self.y=self.row=0
    def flush(self):
        if self.image is not None:
            self.image.save(self.out/f'{self.number}.png',compress_level=1)
            self.mask.save(self.out/f'{self.number}m.png',compress_level=1)
    def put(self,im,mask):
        w,h=(s//SCALE for s in im.size)
        if not(0<w<=PAGE and 0<h<=PAGE):raise ValueError((w,h))
        if self.x+w>PAGE:self.x=0;self.y+=self.row;self.row=0
        if self.y+h>PAGE:self.new()
        x,y=self.x,self.y
        self.image.paste(im,(x*SCALE,y*SCALE));self.mask.paste(mask,(x*SCALE,y*SCALE))
        self.x+=w;self.row=max(self.row,h)
        return self.number,x,y

def anchors(image,spread=True):
    """Choose spatially separated, nontransparent runs unaffected by player colors."""
    h,w=image.shape
    if w<4:return []
    runs=np.lib.stride_tricks.sliding_window_view(image,4,axis=1)
    keep=np.all((runs>0)&((runs<208)|(runs>211)),axis=2)
    yy,xx=np.nonzero(keep)
    if not len(xx):return []
    values=runs[yy,xx]
    variation=np.sum(values[:,1:]!=values[:,:-1],axis=1)
    # Break ties by coverage. A row order tie break put all six probes on
    # the unit's head, where one overlapping object could hide every probe.
    distances=np.full(len(xx),w+h)
    out=[]
    for _ in range(6):
        eligible=distances>=max(2,min(w,h)//5)
        if not eligible.any():break
        score=variation*(w+h+1)+distances if spread else variation
        j=int(np.argmax(np.where(eligible,score,-1)))
        x,y=int(xx[j]),int(yy[j])
        out.append((values[j].tobytes(),x,y))
        distances=np.minimum(distances,np.abs(xx-x)+np.abs(yy-y))
    return out

def write_record(stream,kind,name,native,positions,coverage=None):
    h,w=native.shape
    keys=[] if kind==1 else anchors(native,spread=kind==0)
    raw=name.encode()
    stream.write(struct.pack('<BBHHHH',kind,len(keys),w,h,len(positions),len(raw))+raw)
    for page,x,y in positions:stream.write(struct.pack('<HBB',page,x,y))
    for pattern,x,y in keys:stream.write(pattern+bytes([x,y]))
    stream.write(native.tobytes())
    if coverage is not None:stream.write(np.packbits(coverage,bitorder="little").tobytes())

def native_tiles(root,era):
    folder=root/'art/bgs'/era
    sub=np.frombuffer((folder/(era+'.vr4')).read_bytes(),'uint8').reshape(-1,8,8)
    mega=np.frombuffer((folder/(era+'.vx4')).read_bytes(),'<u2').reshape(-1,4,4)
    for ids in mega[16:]:
        tile=np.empty((32,32),dtype='uint8')
        for (y,x),code in np.ndenumerate(ids):
            chunk=sub[int(code)>>2]
            if code&2:chunk=chunk[:,::-1]
            if code&1:chunk=chunk[::-1]
            tile[y*8:y*8+8,x*8:x*8+8]=chunk
        yield tile

def frame_keys(atlas,prefix,i,biome):
    base=prefix+str(i)
    seq=[]
    rx=re.compile(re.escape(base)+r'_f(\d+)(?:_b([flsx]))?$')
    for k in atlas.frames:
        m=rx.fullmatch(k)
        if m and (not m[2] or m[2]==biome):seq.append((int(m[1]),k))
    if seq:return [k for _,k in sorted(seq)]
    return [base] if base in atlas.frames else []

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for n in ('art','classic','footman','output'):ap.add_argument(n,type=Path)
    ap.add_argument("--stock-input",action="store_true",help="Match original Combat frames for live graphics switching")
    a=ap.parse_args()
    manifest=json.loads((a.art/'hd/sprites.json').read_text())
    out=a.output;out.mkdir(parents=True,exist_ok=True)
    audit=defaultdict(set);counts=Counter()
    native_dir=out/'native'
    palettes=[(a.classic/f'art/bgs/{b}/{b}.ppl').read_bytes() for _,b,_,_ in BIOMES]
    common_lut=make_lut(palettes[0],[i for i in range(32,200) if all(p[i*3:i*3+3]==palettes[0][i*3:i*3+3] for p in palettes)])
    pack_water_pattern(a.art/'hd/bgs/waterMasks.png', out/'waterMasks.png')
    written=set()
    def atlas_path(rel):return a.art.parent/rel
    for group in ['common']+[b[0] for b in BIOMES]:
        dst=out/group;dst.mkdir(exist_ok=True)
        checkpoint=dst/'coverage.json'
        before={k:set(v) for k,v in audit.items()}
        pages=Pages(dst)
        era,legacy,season,code=next((b for b in BIOMES if b[0]==group),BIOMES[0])
        with (dst/'records.bin').open('wb') as f:
            f.write(b'W2HDv002' if a.stock_input else b'W2HDv001')
            if group!='common':
                bgs=a.art/'hd/bgs';tile_art=Atlas(bgs/f'bgs_{season}.json');water=Atlas(bgs/f'bgs_water_{season}.json')
                tiles=list(native_tiles(a.classic,legacy))
                assert len(tiles)==len(tile_art.frames)
                for i,native in enumerate(tiles):
                    name=f'{legacy}_{i}';size=(32*SCALE,)*2
                    art=tile_art.canvas(name,size,'RGBA')
                    wet=water.canvas(name+'_water',size,'L')
                    if era == 'forest':
                        art.putalpha(forest_shore_distance(art, wet))
                    zero=Image.new('L',size)
                    pos=pages.put(art,Image.merge('RGB',(zero,wet,zero)))
                    write_record(f,1,name,native,[pos]);counts[group+'/tiles']+=1
                portrait_art=Atlas(a.art/'hd/HUD/Portrait-face.json')
                portrait_mask=Atlas(a.art/'hd/HUD/Portrait-mask.json')
                port_path='art/unit/portrait/'+{'forest':'portrait','winter':'s_port','swamp':'l_port','xswamp':'x_port'}[era]+'.grp'
                converted=[]
                for i,im in enumerate(grp_frames(a.classic/port_path)):
                    h,w=im.shape;size=(w*SCALE,h*SCALE);name=f'{season.lower()}_{i}'
                    assert name in portrait_art.frames
                    pic=portrait_art.canvas(name,size,'RGBA')
                    team_mask=portrait_mask.canvas(name+'_team',size,'L')
                    team_mask=portrait_team_mask(pic,team_mask,im)
                    z=Image.new('L',size);m=Image.merge('RGB',(team_mask,z,z))
                    native=im if a.stock_input else indexed(pic,m,(w,h),common_lut)
                    converted.append(native)
                    write_record(f,2,port_path+':'+str(i),native,[pages.put(pic,m)])
                    counts[group+'/portraits']+=1
                save_grp(native_dir/port_path,converted)
                del tile_art,water,portrait_art,portrait_mask
            for slot,atlas_def in manifest['eras'][era].items():
                if slot.endswith('_common')!=(group=='common'):continue
                art=Atlas(atlas_path(atlas_def['atlas']))
                team=Atlas(atlas_path(atlas_def['atlas_mask']))
                water=Atlas(atlas_path(atlas_def['atlas_water']))
                for path,info in manifest['sprites'].items():
                    if info['atlas']!=slot:continue
                    prefix=info['prefix']
                    if not frame_keys(art,prefix,0,code):continue
                    canonical=native_dir/path
                    previous=path in written
                    legacy_path=canonical if previous else (a.footman if path=='art/unit/human/grunt.grp' else a.classic/path)
                    converted=[]
                    if a.stock_input:legacy_path=a.classic/path
                    rotor_reference = {}
                    for i,native in enumerate(grp_frames(legacy_path)):
                        keys=frame_keys(art,prefix,i,code)
                        if not keys:
                            converted.append(native)
                            continue
                        h,w=native.shape;size=(w*SCALE,h*SCALE);base=prefix+str(i)
                        frames=[]
                        for key in keys:
                            if path.endswith('/charms.grp'):
                                # Combat blits this whole square over the unit. The HD source adds layout padding.
                                icon=art.crop(key,'RGBA')
                                graphic=icon.crop(icon.getchannel('A').getbbox()).resize(size,RESAMPLE)
                            else:
                                graphic=art.canvas(key,size,'RGBA')
                            if info.get('cycle_overlay') and base in art.frames:
                                graphic=Image.alpha_composite(art.canvas(base,size,'RGBA'),graphic)
                            mask=team.canvas((key if key+'_team' in team.frames else base)+'_team',size,'L')
                            wet=water.canvas((key if key+'_water' in water.frames else base)+'_water',size,'L')
                            wake=Image.new('L',size)
                            if Path(path).stem in SURFACE_SHIPS:
                                wake=water.canvas(base+'_water',size,'A')
                            frames.append((graphic,Image.merge('RGB',(mask,wet,wake))))
                        # Both rotor poses use the same authored hull coordinates for each heading.
                        reference_native, reference_art = native, None
                        if path == 'art/unit/human/orn.grp' and i < 10:
                            heading = i % 5
                            if i < 5:
                                rotor_reference[heading] = native, frames[0][0]
                            reference_native, reference_art = rotor_reference[heading]
                        frames=fit_sprite_frames(path,reference_native,frames,reference_art)
                        if not a.stock_input and not previous and path not in ('art/unit/human/grunt.grp','art/unit/other/charms.grp'):
                            native=indexed(frames[0][0],frames[0][1],(w,h),common_lut)
                        converted.append(native)
                        boxes=[Image.fromarray(native).getbbox()]+[im.resize((w,h),Image.Resampling.BOX).getchannel('A').getbbox() for im,_ in frames]
                        boxes.extend(mask.getchannel('B').resize((w,h),Image.Resampling.BOX).getbbox() for _,mask in frames)
                        boxes=[b for b in boxes if b]
                        audit[path].add(i)
                        if not boxes:continue
                        x,y=min(b[0] for b in boxes),min(b[1] for b in boxes)
                        r,b=max(b[2] for b in boxes),max(b[3] for b in boxes)
                        box=tuple(k*SCALE for k in (x,y,r,b))
                        positions=[pages.put(im.crop(box),m.crop(box)) for im,m in frames]
                        coverage=None
                        if a.stock_input:
                            coverage=np.zeros((b-y,r-x),dtype=bool)
                            for picture,material in frames:
                                alpha=np.asarray(picture.crop(box).getchannel('A')).reshape(b-y,SCALE,r-x,SCALE)
                                wake=np.asarray(material.crop(box).getchannel("B")).reshape(b-y,SCALE,r-x,SCALE)
                                coverage |= (alpha.max(axis=(1,3))>0) | (wake.max(axis=(1,3))>0)
                        write_record(f,0,path+':'+str(i),native[y:b,x:r],positions,coverage)
                        counts[group+'/frames']+=1
                        counts[group+'/HD poses']+=len(positions)
                    if not previous:
                        if path.endswith('/charms.grp'):
                            canonical.parent.mkdir(parents=True,exist_ok=True);canonical.write_bytes(legacy_path.read_bytes())
                        else:save_grp(canonical,converted)
                        if canonical.read_bytes()[:6] != (a.classic/path).read_bytes()[:6]:
                            raise ValueError((path, "GRP dimensions or frame count changed"))
                        written.add(path)
                del art,team,water
        pages.flush()
        checkpoint.write_text(json.dumps({'counts':{k:v for k,v in counts.items() if k.startswith(group+'/')},
                           'frames':{k:sorted(v) for k,v in audit.items() if v!=before.get(k)}}))
        print(group,dict((k,v) for k,v in counts.items() if k.startswith(group+'/')),pages.number+1,'pages',flush=True)
    for faction in ('human','orc'):
        folder=native_dir/'art/unit'/faction
        for prefix in ('s_','x_'):
            shutil.copyfile(folder/'found1.grp',folder/(prefix+'found1.grp'))
    for path in manifest['sprites']:
        n=struct.unpack_from('<H',(a.classic/path).read_bytes())[0]
        if audit[path]!=set(range(n)):raise ValueError((path,'unmapped frames',sorted(set(range(n))-audit[path])))
    from pack_font import build as build_hud_font
    build_hud_font(a.art.parent,out)
    from pack_dialog import pack_dialog
    pack_dialog(a.art.parent,out)
    if a.stock_input:
        (out/"live-switch").touch()
    (out/'coverage.json').write_text(json.dumps({'groups':dict(counts),'mapped_frames':{k:len(v) for k,v in sorted(audit.items())}},indent=2))
    (out/'palettes.bin').write_bytes(b''.join((a.classic/f'art/bgs/{b}/{b}.ppl').read_bytes() for _,b,_,_ in BIOMES))
    if a.stock_input:
        from pack_sprite_modes import build
        build(a.classic, out, out)
        from pack_direct import build as build_unit_bindings
        build_unit_bindings(a.classic, out)

if __name__=='__main__':main()
