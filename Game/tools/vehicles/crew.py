"""Spacecraft components. Keep hatches and propulsion units independently placeable."""
from dataclasses import replace
import numpy as np
from PIL import Image
from bank import Finish, albedo
from exploration import nasa
from readers import extent


def tiles(bank, name, images):
    # An atlas of four 496 px tiles. Pad each island to contain bilinear
    # footprints and keep enough bleed for the first three mipmaps.
    atlas=np.zeros((1024,1024,3),'u1')
    for k,im in enumerate(images):
        if im is None:
            continue
        tile=im.convert('RGB').resize((496,496), Image.Resampling.LANCZOS)
        x,y=k%2*512,k//2*512
        atlas[y:y+512,x:x+512]=np.pad(np.asarray(tile),((8,8),(8,8),(0,0)),mode='edge')
    return bank.texture(name,Image.fromarray(atlas))


def mapped(p,k):
    origin=(8.5+k%2*512,8.5+k//2*512)
    return replace(p,uv=(np.clip(p.uv,0.,1.)*495.+origin)/1024.)


def orbiter(bank,root):
    f=nasa(root,'Space Shuttle (D)')
    # New plain game livery replaces agency and country identifiers on
    # wing top and side panels. No door texture lookup at runtime.
    use=[2,4,5,6,1,9,10,11]
    layers=[tiles(bank,'STS'+str(i),[f.image(j) for j in use[i*4:i*4+4]]) for i in range(2)]
    def primary(p):
        return f.materials[p.material].get('pbrMetallicRoughness',{}).get('baseColorTexture',{}).get('index')
    def paint(p):
        layer=primary(p)
        if layer in use:
            return Finish(rough=.563,metal=.105,layer=layers[use.index(layer)//4])
        if p.mat in ('wingtop','side stb','side prt'):
            return Finish((.924,.939,.939),.55,.15,effect=10)
        if 'glass' in p.mat or 'win-out' in p.mat:
            return Finish((.071,.134,.169),.093,.84)
        if p.mat=='nose tip' or 'flap' in p.mat:
            return Finish((.111,.117,.137),.78)
        pbr=albedo(f.materials[p.material])
        return replace(pbr,rgb=np.maximum(pbr.rgb,(.077,.081,.094)),rough=max(.21,pbr.rough))
    # Local +X starboard, +Y dorsal, +Z aft.
    spin=np.array([[0.,-1.,0.],[0.,0.,1.],[-1.,0.,0.]])
    align=.008*spin
    offset=(0.,.213-.008*138.036,.008*29.465)
    hull=[]
    for p in f.iterate():
        if primary(p) in use:
            p=mapped(p,use.index(primary(p))%4)
        hull.append(p.transform(align,offset))
    bank.add('Orbiter',hull,paint,(21000,4960,880),14)
    def door(m):
        if 'inside' in m.mat:
            return Finish((.437,.526,.616),.278,.73,effect=11)
        if 'edge' in m.mat:
            return Finish((.162,.169,.197),.49,.56)
        return Finish((.902,.917,.934),.57,.157,effect=10)
    for name,suffix in [('HatchL','prt'),('HatchR','stb')]:
        d=nasa(root,'Space Shuttle (D) door-'+suffix)
        parts=[piece.transform(align,offset) for piece in d.iterate()]
        bank.add(name,parts,door,(300,135,48),8)
    eng=nasa(root,'Space Shuttle (D) eng')
    parts=list(eng.iterate())
    lo,hi=extent(parts)
    mid=.5*(lo+hi)
    offset=-align@np.array([hi[0],mid[1],mid[2]])
    bell=[p.transform(align,offset) for p in parts]
    def alloy(q):
        return Finish((.082,.092,.115) if q.mat.endswith('in') else (.322,.342,.386),.321,.517)
    bank.add('OrbiterEngine',bell,alloy,(3660,785,147),12)


def capsules(bank,root):
    f=nasa(root,'Gemini')
    a=nasa(root,'Apollo Soyuz')
    common=tiles(bank,'Service',[f.image(0),f.image(1),f.image(3),a.image(4)])
    # Omit the historical national markings.
    def gemini(p):
        if p.material in (0,3,7,9):
            return Finish(rough=.48,metal=.23,layer=common)
        if p.material==10:
            return Finish((.164,.199,.243),.57,.16,effect=8)
        m=albedo(f.materials[p.material])
        return replace(m,rgb=np.maximum(m.rgb,(.106,.111,.139)),metal=.196)
    body=[]
    for p in f.iterate():
        if p.material in (0,3,7,9):p=mapped(p,{0:0,3:1,7:0,9:2}[p.material])
        p=p.transform(.497*np.array([[1,0,0],[0,0,1],[0,-1,0]]),
                      (-.062*.497,.213+.01*.497,6.977*.497))
        body.append(p)
    bank.add('GeminiPod',body,gemini,(23200,4960,727),14)
    # Select just the command/service module from the joint ASTP model.
    # The Soviet craft and docking adapter are separate from this conversion.
    def csm(p):
        if p.material==12: return Finish((.812,.821,.862),.397,.57,effect=8)
        if p.material==13: return Finish(rough=.287,metal=.56,layer=common)
        if p.material==15: return Finish((.318,.32,.339),.49,.34)
        return Finish((.568,.51,.414) if p.material==17 else (.558,.575,.609),.388,.69)
    shell=[]
    motor=[]
    align=.66*np.array([[0.,0.,1.],[0.,1.,0.],[-1.,0.,0.]])
    for p in a.iterate():
        if p.material<12: continue
        if p.material==13:p=mapped(p,3)
        t=p.transform(align,(.0268*.66,.213-.23*.66,-6.34*.66))
        (motor if p.material==15 else shell).append(t)
    bank.add('ServicePod',shell,csm,(14400,4370,581),14)
    bank.add('ServiceBell',motor,csm,(870,295,85),12)



def surveyors(bank,root):
    # Compact game-scale buses. Split at the actual wing roots in source
    # coordinates so the covers can stay clear until the spring has fired.
    for lunar,name,indices,materials in [
        (False,'Mars Global Surveyor',[0,3,5,6],[0,4,6,7]),
        (True,'Lunar Reconnaissance Orbiter (B)',[1,2,4,5],[1,2,4,5])]:
        f=nasa(root,name)
        layer=tiles(bank,'LRO' if lunar else 'MGS',[f.image(i) for i in indices])
        def finish(p):
            if p.material in materials:
                return Finish(rough=.264 if 'panel' in p.mat else .482,metal=.26,layer=layer)
            if 'foil' in p.mat or 'krinkle' in p.mat:
                return Finish((.903,.669,.218) if 'gold' in p.mat else (.772,.765,.734),.367,.611)
            return Finish((.151,.153,.162) if 'grey' in p.mat else (.064,.063,.072),.59,.17)
        align=np.eye(3)*.235 if lunar else .35*np.array([[0,0,1],[1,0,0],[0,1,0]])
        origin=(0.,-.059,.054) if lunar else (0.,0.,0.)
        groups=[[],[]] if lunar else [[],[],[]]
        for p in f.iterate():
            if p.material<0:
                continue
            if p.material in materials:
                p=mapped(p,materials.index(p.material))
            v=p.pos[p.tri][:,:,0 if lunar else 2]
            masks=[v.max(1)>1.35] if lunar else [v.max(1)>1.25,v.min(1)<-1.25]
            masks.insert(0,~np.logical_or.reduce(masks))
            for group,mask in zip(groups,masks):
                if np.any(mask):
                    group.append(p.subset(mask).transform(align,origin))
        parts=['LunarImager','LunarWing'] if lunar else ['MapperBus','MapperR','MapperL']
        for i,(label,group) in enumerate(zip(parts,groups)):
            bank.add(label,group,finish,(4200,1160,242) if not i else (1600,308,63),10)
