"""Build small immutable vehicle buffers. See README.md for the source manifest."""
from dataclasses import dataclass
from hashlib import sha256
import json
import math
import struct
import subprocess
from pathlib import Path

import ispc_texcomp as bc
import numpy as np
from PIL import Image
from embreex.rtcore_scene import EmbreeScene
from embreex.mesh_construction import TriangleMesh

from readers import norm


@dataclass
class Finish:
    rgb: object = (1., 1., 1.)
    rough: float = .58
    metal: float = 0.
    layer: int = 0
    effect: int = 0


def albedo(m):
    pbr=m.get('pbrMetallicRoughness',{})
    rgb = np.power(np.maximum(.001, np.array(pbr.get('baseColorFactor',[1.,1.,1.,1.]))[:3]), 1./2.2)
    return Finish(rgb, pbr.get('roughnessFactor',1.), pbr.get('metallicFactor',1.))


def ambient(pos,nrm,tri,span,rays):
    # Deterministic cosine-weighted hemisphere. AO is baked onto shared vertices,
    # never cast against the whole town and never recomputed while driving.
    scene=EmbreeScene()
    mesh=TriangleMesh(scene,pos.astype('f4'),tri.astype('i4'))
    n=nrm.astype('f4')
    eps=span*.0004
    start=(pos+n*eps).astype('f4')
    tangent=norm(np.cross(n,np.where((np.abs(n[:,1])<.8)[:,None],(0.,1.,0.),(0.,0.,1.)))).astype('f4')
    bitangent=np.cross(n,tangent)
    occl=np.zeros(len(pos),'f4')
    for i in range(rays):
        r=(i+.5)/rays
        a=i*2.399963229728653
        d=(math.sqrt(1.-r)*n+math.sqrt(r)*(math.cos(a)*tangent+math.sin(a)*bitangent)).astype('f4')
        dist=scene.run(start,d,query='DISTANCE')
        occl+=np.maximum(0.,1.-np.minimum(dist,span)/(span*.137))
    return np.clip(1.-.59*occl/rays,.48,1.)


def rgb8(x):
    return np.rint(np.clip(x,0.,1.)*255.).astype('u1')


def interleave(parts,resolve,rays):
    prepared=[]
    for p in parts:
        f=resolve(p)
        if f is not None and len(p.tri):
            prepared.append((p,f))
    center=np.concatenate([p.pos for p,_ in prepared])
    lo,hi=center.min(0),center.max(0)
    extent=np.maximum(hi-lo,1.e-5)
    middle=(lo+hi)*.5
    dtype=np.dtype([('xyz','<f4',3),('normal','<f4',3),('uv','<f4',2),
                    ('rgb','u1',3),('layer','u1'),('rough','u1'),('metal','u1'),('effect','u1'),('ao','u1')])
    verts=np.empty(len(center),dtype=dtype)
    verts['xyz']=(center-middle)*2./extent
    indices=[]
    offset=0
    for p,f in prepared:
        v=verts[offset:offset+len(p.pos)]
        v['normal']=p.nrm
        v['uv']=p.uv if f.layer or f.effect in (8,9,10,11) else 0.
        v['rgb']=rgb8(f.rgb)
        v['layer']=f.layer
        v['effect']=f.effect
        v['rough']=rgb8(f.rough)
        v['metal']=rgb8(f.metal)
        indices.append(p.tri+offset)
        offset+=len(v)
    tri=np.concatenate(indices)
    if rays:
        verts['ao']=rgb8(ambient(center,verts['normal'],tri,max(extent),rays))
    else:
        verts['ao']=255
    assert np.all(np.isfinite(verts['xyz'])) and np.all(np.isfinite(verts['normal']))
    return middle,extent,verts.tobytes(),tri.astype('<u4').tobytes()


def dxt1(im,side):
    images=[]
    im=im.convert('RGBA').resize((side,side),Image.Resampling.LANCZOS)
    im.putalpha(255)
    while side:
        size=max(4,side)
        padded=im if side>=4 else im.resize((4,4),Image.Resampling.NEAREST)
        raw=bc.RGBASurface(padded.tobytes(),size,size)
        # ispc_texcomp reserves a larger output buffer for BC1. Keep only actual blocks.
        bits=bc.compress_blocks_bc1(raw)[:size*size//2]
        assert len(bits)==size*size//2
        images.append(bits)
        side//=2
        if side:
            im=im.resize((side,side),Image.Resampling.BOX)
    return images


class Bank:
    def __init__(self,work,tool):
        self.work=Path(work)
        self.work.mkdir(exist_ok=True,parents=True)
        self.tool=Path(tool).resolve()
        self.meshes={}
        self.layers={}
        self.side=1024
        self.report={}

    def texture(self,name,image):
        if name not in self.layers:
            self.layers[name]=(len(self.layers)+1,dxt1(image,self.side))
        return self.layers[name][0]

    def add(self,name,parts,resolve,limits=(30000,6200,800),rays=12):
        assert name not in self.meshes and name.isidentifier()
        parts=list(parts)
        # Cache the expensive occlusion and index streams by actual input.
        key=sha256(self.tool.read_bytes())
        key.update(Path(__file__).read_bytes())
        key.update(str((limits,rays)).encode())
        for p in parts:
            for x in (p.pos,p.nrm,p.uv,p.tri):
                key.update(x.tobytes())
            f=resolve(p)
            if f is not None:
                key.update(np.array(f.rgb,dtype='<f4').tobytes())
                key.update(struct.pack('<ffII',f.rough,f.metal,f.layer,f.effect))
        cache=self.work/(name+'-'+key.hexdigest()[:18]+'.mesh')
        if not cache.is_file():
            mid,size,v,t=interleave(parts,resolve,rays)
            src=self.work/(name+'.raw')
            out=self.work/(name+'.out')
            src.write_bytes(struct.pack('<5I',len(v)//40,len(t)//4,*limits)+v+t+struct.pack('<3f',*size))
            subprocess.run([str(self.tool),str(src),str(out)],check=True,
                           creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0))
            cache.write_bytes(struct.pack('<6d',*mid,*size)+out.read_bytes())
            src.unlink()
            out.unlink()
        stream=cache.read_bytes()
        mid_size=struct.unpack_from('<6d',stream)
        v,count,mid,far=struct.unpack_from('<4I',stream,48)
        assert len(stream)==64+20*v+2*(count+mid+far)
        self.meshes[name]=(mid_size,stream[48:])
        self.report[name]=dict(source=sum(len(p.tri) for p in parts),vertices=v,lod=[count//3,mid//3,far//3],
                               pivot=mid_size[:3],span=mid_size[3:],bytes=len(stream)-48)
        print(name,v,count//3,mid//3,far//3,flush=True)

    def finish(self,game):
        header=['// Generated offline by tools/vehicles. Pivot and full extent in metres.']
        output=bytearray(struct.pack('<4sIII',b'FVR1',len(self.meshes),len(self.layers),self.side))
        for name,(v,block) in self.meshes.items():
            header.append(f"VEHICLE({name}, "+', '.join(f'{x:.10g}' for x in v)+")")
            assert len(name)<24
            output+=struct.pack('<24s',name.encode('ascii'))+block
        for level in range(11):
            for index,blocks in self.layers.values():
                output+=blocks[level]
        binary=Path(game)/"data"/"vehicles.bin"
        binary.write_bytes(output)
        (Path(game)/"Vehicles.inc").write_text('\n'.join(header)+'\n',encoding='utf-8',newline='\n')
        info=dict(models=self.report,textures=list(self.layers.keys()),bytes=len(output),
                  sha256=sha256(output).hexdigest())
        (self.work/"report.json").write_text(json.dumps(info,indent=2)+'\n',encoding='utf-8')
        print(f"{len(self.meshes)} objects, {len(self.layers)} texture layers, {len(output)/1048576:.2f} MiB")
