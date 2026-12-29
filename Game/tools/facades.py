"""Compile CC0 modular meshes and ambientCG wall materials into two instanced arrays.
Run with the offline vehicle tooling environment. See data/NOTICE.md for sources.
"""
from pathlib import Path
import argparse
import hashlib
import io
import json
import struct
import urllib.request
import zipfile

import ispc_texcomp as bc
import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter

from vehicles.readers import File

ROOT = Path(__file__).resolve().parents[1]


def fetch(folder):
    manifest = json.loads(Path(__file__).with_suffix('.json').read_bytes())
    for name, (url, sha) in manifest.items():
        f = folder/name
        raw = f.read_bytes() if f.exists() else urllib.request.urlopen(url, timeout=70).read(14_000_000)
        if hashlib.sha256(raw).hexdigest() != sha:
            raise ValueError('Version mismatch: ' + name)
        if not f.exists():
            f.parent.mkdir(exist_ok=True, parents=True)
            f.write_bytes(raw)


class Kit(File):
    def __init__(self,path):
        self.source=Path(path)
        self.doc=json.loads((self.source/'main.gltf').read_bytes())
        self.data=memoryview((self.source/self.doc['buffers'][0]['uri']).read_bytes())
        self.nodes=self.doc['nodes']
        self.materials=self.doc['materials']
        self.paint={}
        for i,material in enumerate(self.materials):
            if 'glass' in material['name']:
                self.paint[i]=None
                continue
            tex=material['pbrMetallicRoughness']['baseColorTexture']['index']
            uri=self.doc['images'][self.doc['textures'][tex]['source']]['uri']
            self.paint[i]=np.asarray(Image.open(self.source/uri).convert('RGB'))
    def mesh(self,node):
        index=next(n['mesh'] for n in self.nodes if n['name']==node)
        return [self.primitive(p,node,np.eye(4)) for p in self.doc['meshes'][index]['primitives']]


def raster(kit, module, size=448):
    """Orthographic +Z material capture of a 3 m square, including the matching
    solid infill. Depth derivatives supply baked small-scale ambient occlusion."""
    parts = kit.mesh('wall_' + module) + kit.mesh(module)
    depth = np.full((size, size), -1., dtype=np.float32)
    rgb = np.full((size, size, 3), (40, 45, 46), dtype=np.float32)
    glass = np.zeros((size, size), dtype=np.float32)
    for part in parts:
        texture = kit.paint[part.material]
        projected = (part.pos[:, :2] + (3., 0.)) * (size/3.) - .5
        for tri in part.tri:
            a,b,c = projected[tri]
            d,e = b-a,c-a
            det = d[0]*e[1]-d[1]*e[0]
            if abs(det)<1.e-8:
                continue
            x0,y0 = np.maximum(np.ceil(np.minimum(np.minimum(a,b),c)),0).astype(int)
            x1,y1 = np.minimum(np.floor(np.maximum(np.maximum(a,b),c)),size-1).astype(int)
            if x1<x0 or y1<y0:
                continue
            yi,xi = np.ogrid[y0:y1+1, x0:x1+1]
            u=((xi-a[0])*e[1]-(yi-a[1])*e[0])/det
            v=((yi-a[1])*d[0]-(xi-a[0])*d[1])/det
            yy,xx = np.where((u>=-1.e-6)&(v>=-1.e-6)&(u+v<=1.000001))
            w=np.stack((1.-u[yy,xx]-v[yy,xx],u[yy,xx],v[yy,xx]),axis=-1)
            z=w@part.pos[tri,2]
            yy+=y0
            xx+=x0
            keep=z>depth[yy,xx]
            if not keep.any():
                continue
            xx,yy,w=xx[keep],yy[keep],w[keep]
            depth[yy,xx]=z[keep]
            glass[yy,xx]=float(texture is None)
            if texture is None:
                rgb[yy,xx]=[45.,51.,54.]
            else:
                height,width=texture.shape[:2]
                tex=(w@part.uv[tri])%1.
                rgb[yy,xx]=texture[(tex[:,1]*height).astype(int)%height,(tex[:,0]*width).astype(int)%width,:3]
                rgb[yy,xx]*=(.55+.45*np.clip(w@part.nrm[tri,2],0.,1.))[:,None]
    # Recesses remain in the colour channel, large directional shadows stay dynamic.
    dep = np.maximum(depth,-.23)
    for radius, strength in [(2,2.5),(10,3.),(28,1.85)]:
        rgb *= np.clip(1.-strength*(gaussian_filter(dep,radius,mode='wrap')-dep),.62,1.)[:,:,None]
    return np.concatenate((rgb,glass[:,:,None]*255.),axis=2).clip(0,255).astype(np.uint8)


def dwellings(kit, layout):
    modules = {k:raster(kit,'window_'+k) for k in sorted({s for line in layout for s in line})}
    data = np.concatenate([np.concatenate([modules[s] for s in row],axis=1) for row in layout],axis=0)
    return data


def wall(pack,shift):
    with zipfile.ZipFile(pack) as archive:
        def read(channel, mode):
            stream=io.BytesIO(archive.read(pack.stem+'_'+channel+'.jpg'))
            return np.asarray(Image.open(stream).convert(mode),dtype=np.float32)
        color=read('Color','RGB')
        glass=read('Metalness','L')
        occ=read('AmbientOcclusion','L')/255.
        norm=read('NormalGL','RGB')/127.5-1.
    color*=((.28+.72*occ)*(.91+.16*norm[:,:,1]+.09*norm[:,:,2]))[:,:,None]
    color+=np.array([6.,9.,11.])*(glass[:,:,None]/255.)
    image=np.concatenate((color,glass[:,:,None]),axis=-1).clip(0,255).astype(np.uint8)[::-1]
    return np.roll(image,shift,axis=(0,1))


def bc4(img):
    size=len(img)//4
    blocks=img.reshape(size,4,size,4).transpose(0,2,1,3).reshape(-1,16).astype(np.int32)
    hi,lo=blocks.max(1),blocks.min(1)
    fractions=(hi[:,None]-blocks)*7./np.maximum((hi-lo)[:,None],1.)
    codes=np.array([0,2,3,4,5,6,7,1],np.uint64)[np.rint(fractions).astype(int)]
    payload=(codes<<(3*np.arange(16,dtype=np.uint64))).sum(axis=1)<<16
    return (payload|hi.astype(np.uint64)|(lo.astype(np.uint64)<<8)).astype('<u8').tobytes()


def main():
    args=argparse.ArgumentParser(description=__doc__)
    args.add_argument('cache',type=Path)
    args.add_argument('--preview',action='store_true')
    args.add_argument('--assets',type=Path,required=True)
    args.add_argument('--work',type=Path,required=True)
    opts=args.parse_args()
    folder=opts.cache
    fetch(folder)
    a,b=Kit(folder/'apt'),Kit(folder/'mill')
    small='centered_small_01'
    big='centered_large_01'
    pair='centered_double_01'
    offset='offset_small_01'
    sources=[
        dwellings(a, [[big,pair,big],[pair,big,pair],[big,big,pair]]),
        dwellings(a, [[small,big,offset],[small,big,offset],[small,big,offset]]),
        dwellings(b, [[pair,big,pair],[big,big,big],[pair,big,pair]]),
        dwellings(b, [[small,'centered_medium_01',small],[small,big,small],[small,'centered_medium_01',small]]),
    ]
    for i,style in enumerate(['018A','020A','022A','025A']):
        sources.append(wall(folder/('Facade'+style+'_1K-JPG.zip'), (85,85) if i<2 else (0,0)))
    from elevations import extra_layers
    sources.extend(extra_layers(opts.assets,opts.work))
    from towers import layers
    sources.extend(layers())
    if opts.preview:
        sheet=Image.new('RGB',(4*212,((len(sources)+3)//4)*212))
        for i,data in enumerate(sources):
            img=Image.fromarray(data[::-1,:,:3]).resize((208,208),Image.Resampling.LANCZOS)
            sheet.paste(img,((i%4)*212,(i//4)*212))
        sheet.save(folder/'wall.png')
    blob=encode(sources)
    (ROOT/'data'/'walls.bin').write_bytes(blob)
    print(len(blob),'bytes',hashlib.sha256(blob).hexdigest())


def encode(sources):
    blob=bytearray(struct.pack('<8sIII',b'FTWALL01',len(sources),512,256))
    for mask,side in [(False,512),(True,256)]:
        mip=[Image.fromarray(q[:,:,3] if mask else q[:,:,:3]).resize((side,side),Image.Resampling.LANCZOS) for q in sources]
        while side:
            size=max(4,side)
            for img in mip:
                pad=img if side>=4 else img.resize((4,4),Image.Resampling.NEAREST)
                if mask:
                    blob.extend(bc4(np.array(pad)))
                else:
                    raw=bc.RGBASurface(pad.convert('RGBA').tobytes(),size,size)
                    blob.extend(bc.compress_blocks_bc1(raw)[:size*size//2])
            side//=2
            if side:
                mip=[q.resize((side,side),Image.Resampling.BOX) for q in mip]
    return blob


if __name__=='__main__':
    main()
