"""Pack the original Blender exports and selected Kenney CC0 OBJ assets.

Usage: python Game/tools/fleet.py build/v3/refs build/v3/studio [path/to/meshlevels]
The optional optimizer emits FTM2 with shared-vertex detail levels.
Inputs remain local. See data/NOTICE.md for original ZIPs and build_models.py
for the in-house cockpit, six-wheel rover and spacecraft. Requires numpy, Pillow.
"""
import hashlib
import io
from pathlib import Path
import struct
import subprocess
import sys
import zipfile

import numpy as np
from PIL import Image

kits = [
    ('car-kit','fac7dacac5c7874348cf19729af3ef205f3d366493edaf0a827d93f4fdf3d0c4',
     'sedan suv delivery truck-flat debris-drivetrain-axle tractor-shovel'),
    ('city-kit-industrial','5b381164e5760f3830a2dbee43b972deee38b2a695d091b56e238ab2910c96d2',
     'solar-panel-landscape building-g'),
    ('city-kit-commercial','f8b09b081c2bb88bcc126e2dec1cb40fd0dad7e7e591b6c26aaefe96fb35276b',
     'building-skyscraper-b'),
    ('space-kit','d5d7cdf2635ed5a43a9187deaf409b6f47484e402321128341d3c3698e9ef4d9',
     'craft_cargoA craft_miner satelliteDish_detailed machine_generatorLarge monorail_trainFront monorail_trainPassenger'),
    ('space-station-kit','215e79bd5415cff93665183390f0343ed9acf87780306331013b78520170c6d8',
     'computer-system chair-armrest-headrest')
]
original = 'Pathfinder Rim FlightPanel ThrustHandle Tender TenderFar CourierEV RoadWheel Kestrel KestrelFar Foundry FoundryFar LandingGear Flare LongArc Pressure Keel SurveyQuad SurveyRotor Helio EDrive PowerUnit CargoPod ParcelVan Carrier Shuttle Manta'

def unit(v):
    return v/np.maximum(1.e-12, np.linalg.norm(v,axis=-1,keepdims=True))

def pack(name,obj,mtl,image=None,reverse=False):
    palette={}
    for line in mtl.splitlines():
        t=line.split()
        if not t: continue
        if t[0]=='newmtl': group=t[1]
        if t[0]=='Kd': palette[group]=[round(float(v)*255) for v in t[1:4]]
    p,n,uv,tri,ink=[],[],[],[],[]
    for line in obj.splitlines():
        t=line.split()
        if not t: continue
        if t[0]=='v': p.append([float(v) for v in t[1:4]])
        if t[0]=='vn': n.append([float(v) for v in t[1:4]])
        if t[0]=='vt': uv.append((float(t[1]),1.-float(t[2])))
        if t[0]=='usemtl': group=t[1]
        if t[0]=='f':
            ids=[tuple(int(i)-1 if i else 0 for i in v.split('/')) for v in t[1:]]
            for j in range(2,len(ids)):
                face=(ids[0],ids[j-1],ids[j])
                tri.append(face)
                colour=palette[group]
                if image is not None:
                    # These assets use tiny constant-colour palette islands.
                    # Bake them to RGB per face so no texture has to stay resident.
                    st=np.mean([uv[a[1]] for a in face],axis=0)
                    pixel=np.clip(st*np.array(image.size),0,np.array(image.size)-1).astype(int)
                    colour=image.getpixel(tuple(pixel))
                ink.append(colour)
    tri=np.array(tri)
    pos=np.array(p)
    if reverse: pos[:,[0,2]]*=-1
    points=pos[tri[:,:,0]]
    smooth=None
    if image is None and uv and name in ("Tender","CourierEV","RoadWheel","Kestrel","Foundry","LandingGear","Flare","LongArc","Pressure","Keel","SurveyQuad","SurveyRotor"):
        # Interpolate visibility instead of baking a constant brightness on
        # each triangle. Fixed material seams and duplicated normals stay hard.
        shade=np.array(uv)[tri[:,0,1],0]
        groups=np.zeros(len(pos))
        counts=np.zeros(len(pos))
        for i in range(3):
            np.add.at(groups,tri[:,i,0],shade)
            np.add.at(counts,tri[:,i,0],1)
        gain=(groups/np.maximum(counts,1.))[tri[:,:,0]]
        smooth=np.rint(np.asarray(ink)[:,None,:]*gain[:,:,None]).astype(np.uint8)
    size=np.ptp(pos,axis=0)
    center=pos.min(axis=0)+.5*size
    xyz=np.rint(65534.*(points-center)/size).astype(np.int16)
    ab=points[:,1]-points[:,0]
    ac=points[:,2]-points[:,0]
    cross=np.cross(ab,ac)
    normals=np.repeat(unit(cross)[:,None,:],3,axis=1)
    if n and tri.shape[2]>2:
        src=np.array(n)[tri[:,:,2]]
        if reverse: src[:,:,[0,2]]*=-1
        normals=np.where((np.sum(src*normals,axis=-1)>.4)[:,:,None],src,normals)
    sn=np.rint(127.*unit(normals*size)).astype(np.int8)
    unique={}
    vertices=bytearray()
    indices=[]
    for i,face in enumerate(xyz):
        if np.dot(cross[i],cross[i])<1.e-21: continue
        for j,x in enumerate(face):
            binary=struct.pack('<3h3b3B',*x,*sn[i,j],*(ink[i] if smooth is None else smooth[i,j]))
            if binary not in unique:
                unique[binary]=len(unique)
                vertices.extend(binary)
            indices.append(unique[binary])
    assert len(unique)<65535 and len(indices)<200000
    print('%-25s %6d faces  %6d vertices  '%(name,len(indices)//3,len(unique)),size.round(4))
    return struct.pack('<II',len(unique),len(indices))+vertices+np.asarray(indices,dtype='<u2').tobytes()

def main(source,studio,optimizer=None):
    meshes=[]
    for key,expected,models in kits:
        path=source/(key+'.zip')
        if hashlib.sha256(path.read_bytes()).hexdigest()!=expected:
            raise ValueError('Unexpected archive '+key)
        with zipfile.ZipFile(path) as z:
            assert b'CC0' in z.read('License.txt')
            folder='Models/OBJ format/'
            img=folder+'Textures/colormap.png'
            image=Image.open(io.BytesIO(z.read(img))).convert('RGB') if img in z.namelist() else None
            for item in models.split():
                name=folder+item
                meshes.append(pack(item,z.read(name+'.obj').decode(),z.read(name+'.mtl').decode(),image, key=='car-kit'))
    for name in original.split():
        meshes.append(pack(name,(studio/(name+'.obj')).read_text(),(studio/'studio.mtl').read_text()))
    data=struct.pack('<4sI',b'FTM1',len(meshes))+b''.join(meshes)
    path=Path(__file__).resolve().parents[1]/'data/fleet.bin'
    if optimizer:
        raw=studio/'fleet.raw'
        raw.write_bytes(data)
        cooked=studio/'fleet.lod'
        subprocess.run([str(optimizer.resolve()),str(raw),str(cooked)],check=True,
                       creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
        data=cooked.read_bytes()
        if not data.startswith(b'FTM2'):
            raise ValueError('Invalid optimized stream')
    path.write_bytes(data)
    print(len(meshes),'meshes,',len(data),'bytes',hashlib.sha256(data).hexdigest())
if __name__=='__main__':
    main(*map(Path,sys.argv[1:]))
