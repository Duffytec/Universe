"""Rig planetary wheels from the NASA reference geometry, offline only."""
from dataclasses import replace
import numpy as np
from PIL import Image
from readers import File
from bank import Finish, albedo


def nasa(root, name):
    return File(next((root/'nasa').rglob(name+'.glb')))


def perseverance(bank, root):
    f=nasa(root,'Mars 2020 Perseverance Rover')
    # 8 tiled textures in two layers. Keep an 8-pixel extrusion so the
    # trilinear sampler never reaches a neighbour until the vehicle is tiny.
    images=[1,5,9,15,17,23,29,35]
    layers={}
    for i in range(2):
        atlas=np.zeros((1024,1024,3),'u1')
        for k,source in enumerate(images[4*i:4*i+4]):
            j=next(j for j,t in enumerate(f.doc['textures']) if t['source']==source)
            tile=f.image(j).convert('RGB').resize((496,496),Image.Resampling.LANCZOS)
            x,y=k%2*512,k//2*512
            atlas[y:y+512,x:x+512]=np.pad(np.asarray(tile),((8,8),(8,8),(0,0)),mode='edge')
        layer=bank.texture('Mars2020-'+str(i),Image.fromarray(atlas))
        for k,source in enumerate(images[4*i:4*i+4]):
            layers[source]=(layer,(8.5+k%2*512,8.5+k//2*512))
    def source(p):
        m=f.materials[p.material].get('pbrMetallicRoughness',{})
        if 'baseColorTexture' not in m:
            return None
        return f.doc['textures'][m['baseColorTexture']['index']]['source']
    def shade(p):
        key=source(p)
        if key in layers:
            v=albedo(f.materials[p.material])
            return replace(v,rough=max(v.rough,.19),layer=layers[key][0])
        if key in (21,37): # unmarked panels, no insignia
            return Finish((.54,.56,.59),.56,.44)
        if key in (7,11,43):
            return Finish((.058,.112,.142),.123,.68)
        v=albedo(f.materials[p.material])
        if p.mat=='aluminum_black':
            return Finish((.169,.174,.183),.42,.72)
        return replace(v,rough=max(v.rough,.18))
    # The printed survey variant is an 80% scale rover, origin at axle
    # midpoint on the ground. Real middle wheels sit slightly further out.
    chassis=[]
    wheel=[]
    for part in f.iterate():
        key=source(part)
        if key in layers:
            part=replace(part,uv=(layers[key][1]+np.clip(part.uv,0,1)*495.)/1024.)
        p=part.transform(np.diag([-.8,.8,-.8]),(0,-.00062251,-.028))
        if part.node=='Wheels_objs':
            center=p.pos[p.tri].mean(1)
            wheel.append(p.subset((center[:,0]>0)&(center[:,2]<-.55)))
        else:
            chassis.append(p)
    bank.add('Prospector',chassis,shade,(32100,7600,1350),12)
    bank.add('ProspectorWheel',wheel,shade,(3600,768,145),9)


def moon_truck(bank,root,components):
    f=nasa(root,'Space Exploration Vehicle')
    p=next(f.iterate())
    m=f.materials[p.material]
    layer=bank.texture('SEV',f.image(m['pbrMetallicRoughness']['baseColorTexture']['index']))
    def shade(part):
        return Finish(rough=.49,metal=.17,layer=layer)
    # Select whole connected components. A naive plane cut here also
    # captures the suspension or severs the 40 separate tread bars.
    group=components(p)
    centers=np.zeros((group.max()+1,3))
    lo=np.full_like(centers,np.inf)
    hi=-lo.copy()
    np.minimum.at(lo,group,p.pos[p.tri].min(1))
    np.maximum.at(hi,group,p.pos[p.tri].max(1))
    mid=(lo+hi)*.5
    x,y,z=mid.T
    cx=1.701
    cz=np.array([.83151,-.86956,-2.57010])
    end=np.abs(z[:,None]-cz)
    wheels=(np.abs(np.abs(x)-cx)>.085)&(np.abs(np.abs(x)-cx)<.345)&(end.min(1)<.408)&(np.abs(y+1.859)<.406)&(lo[:,1]<-1.48)&(hi[:,1]<-1.45)
    pick=wheels&(x>0)&(end[:,0]<.41)
    assert pick.sum()>90 and wheels.sum()==6*pick.sum(),(pick.sum(),wheels.sum())
    scale=2.46/(cz[0]-cz[-1])
    rig=np.diag([-scale,scale,-scale])
    offset=np.array([0.,2.242092,.5*(cz[0]+cz[-1])])*scale
    frame=p.subset(~wheels[group]).transform(rig,offset)
    pair=p.subset(pick[group]).transform(rig,offset)
    bank.add('Sev', [frame],shade,(34200,8110,1590),12)
    bank.add('SevPair',[pair],shade,(4920,1220,207),10)
