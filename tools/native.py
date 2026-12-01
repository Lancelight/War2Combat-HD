"""Encode native sprite fallbacks using the Combat palette and GRP format."""
import struct
import numpy as np
from PIL import Image

def make_lut(palette,indices):
    colors=np.frombuffer(palette,np.uint8).reshape(256,3).astype(np.int32)*4
    indices=np.asarray(indices)
    bins=np.indices((32,32,32)).reshape(3,-1).T*8+4
    table=np.zeros(len(bins),np.uint8)
    for p in range(0,len(bins),512):
        distances=((bins[p:p+512,None,:]-colors[indices][None,:,:])**2).sum(axis=2)
        table[p:p+512]=indices[distances.argmin(axis=1)]
    return table

def indexed(art,mask,size,lut):
    rgba=np.asarray(art.resize(size,Image.Resampling.LANCZOS)).astype('uint16')
    r,g,b=(rgba[:,:,i]>>3 for i in range(3))
    pixels=lut[(r<<10)|(g<<5)|b].copy()
    if mask is not None:
        team=np.asarray(mask.resize(size,Image.Resampling.LANCZOS))[:,:,0].astype('uint16')
        keep=team>=28
        pixels[keep]=211-np.minimum(3,team[keep]//64)
    pixels[rgba[:,:,3]<96]=0
    return pixels

def save_grp(path,frames):
    height,width=frames[0].shape
    headers=bytearray(struct.pack('<3H',len(frames),width,height));body=bytearray()
    for frame in frames:
        ys,xs=np.nonzero(frame)
        if len(xs):x,y,r,b=int(xs.min()),int(ys.min()),int(xs.max())+1,int(ys.max())+1
        else:x,y,r,b=0,0,1,1
        w,h=r-x,b-y
        headers.extend(struct.pack('<4BI',x,y,w,h,6+len(frames)*8+len(body)))
        offsets=bytearray();rows=bytearray()
        for line in frame[y:b,x:r]:
            offsets.extend(struct.pack('<H',2*h+len(rows)))
            line=line.tobytes();at=0
            while at<w:
                end=at+1
                while end<w and bool(line[end])==bool(line[at]) and end-at<63:end+=1
                if line[at]:rows.append(end-at);rows.extend(line[at:end])
                else:rows.append(128+end-at)
                at=end
        body.extend(offsets+rows)
    path.parent.mkdir(parents=True,exist_ok=True)
    path.write_bytes(headers+body)

