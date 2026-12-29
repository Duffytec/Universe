"""Offline vehicle conversions, from audited files only."""
import argparse
import subprocess
import tempfile
import os
import json
from hashlib import sha256
from pathlib import Path
from dataclasses import replace
from fetch import verify
import numpy as np
from PIL import Image
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from bank import Bank, Finish, albedo
from readers import Part, File, obj


def components(p,decimals=5):
    _,index=np.unique(p.pos.round(decimals),axis=0,return_inverse=True)
    tri=index[p.tri]
    rows=tri.ravel()
    cols=np.roll(tri,1,axis=1).ravel()
    size=index.max()+1
    graph=coo_matrix((np.ones(len(rows),'u1'),(rows,cols)),shape=(size,size))
    _,group=connected_components(graph,directed=False)
    return group[tri[:,0]]


def skydio(bank,root):
    folder=root/'menagerie'/'skydio_x2'/'assets'
    p=obj(folder/'X2_lowpoly.obj')
    groups=components(p)
    keep=np.ones(len(p.tri),bool)
    for i,faces in enumerate(np.bincount(groups)):
        if faces!=80:
            continue
        piece=p.subset(groups==i)
        span=np.ptp(piece.pos,axis=0)
        if span[0]>26. and span[2]>26. and span[1]<.11:
            keep[groups==i]=False
    assert np.sum(~keep)==4*80
    skin=bank.texture('X2',Image.open(folder/'X2_lowpoly_texture_SpinningProps_1024.png'))
    # X2 mesh is in centimetres with its gimbal pointing along +X.
    # The centre of mass, not the skid plane, sits on the rigid-body origin.
    p=p.subset(keep).transform(.01*np.array([[0,0,1],[0,1,0],[-1,0,0]]),(.000352,-.05396,.000917))
    bank.add("X2Frame",[p],lambda _: Finish(rough=.45,metal=.19,layer=skin),
             (3200,965,267),18)


def concept(bank,root):
    from tail import coating,equipment
    folder=root/'khronos/Models/CarConcept/glTF-Binary'
    f=File(folder/'CarConcept.glb')
    # The reference is posed with turned front wheels. Use one straight
    # rear wheel, re-instance it on all four hubs, leave calipers fixed.
    p=list(f.iterate())
    tyre=bank.texture('conceptTyre',f.image(11))
    tex=None
    for node in p:
        if node.mat=='Dashboard':
            emissive=f.materials[node.material].get('emissiveTexture')
            if emissive:
                tex=bank.texture('conceptDisplay',f.image(emissive['index']))
    def shade(p):
        if p.node=="StreetEquipment":
            return coating[p.mat]
        v=albedo(f.materials[p.material])
        if p.mat.startswith("Paint 1"):
            return Finish((.965,.972,.982),.21,.39,effect=1)
        if p.mat.startswith("Paint 2"):
            return Finish((.16,.18,.208),.28,.51)
        if p.mat.startswith("Interior 3"):
            return Finish((.55,.224,.098),.67)
        if p.mat=='Glass':
            return Finish((.053,.137,.188),.115,.10,effect=2)
        if p.mat=='Headlight':
            return Finish((.84,.945,1.),.1,.26,effect=3)
        if p.mat=='Brakelight':
            return Finish((.94,.04,.01),.15,.1,effect=4)
        if p.mat=='Signallight':
            return Finish((1.,.41,.07),.23,.11,effect=5)
        if p.mat=='Dashboard' and tex:
            return Finish(layer=tex,rough=.38,effect=6)
        if p.mat=='Tireside':
            return Finish((.82,.83,.88),.67,layer=tyre)
        if p.mat=='Disc':
            return Finish((.51,.54,.55),.38,.83)
        if p.mat=='Rim1':
            return Finish((.36,.39,.415),.214,.87)
        if p.mat=='Rim2':
            return Finish((.92,.94,.93),.243,.93)
        if p.mat=='Mirror':
            return Finish((.18,.28,.29),.08,.96)
        return replace(v,rgb=np.maximum(v.rgb,(.075,.082,.091)),rough=max(v.rough,.17))
    def wheel(t):
        return t.node.startswith('Wheel') or t.mat in ('Tireside','Tiretread')
    # Fit the common in-game bogie. Omit trademark plates and steering badge.
    matrix=np.diag([-.857,.922,-2.79/2.8])
    frame=[q.transform(matrix,(0.,-.010,.086*2.79/2.8)) for q in p if not wheel(q) and q.node not in
           ('InteriorSteeringEmblem','License Plate','InteriorRearLogo')]
    # Keep exterior glass separate for the transparent pass and driver view.
    steering=[q for q in frame if q.node.startswith('InteriorSteeringWheel')]
    fixed=[q for q in frame if q.mat!='Glass' and not q.node.startswith('InteriorSteeringWheel')]
    fixed.extend(equipment(fixed))
    bank.add("Apex",fixed,shade,(37300,8980,1275),10)
    bank.add("ApexHand",steering,shade,(1700,318,85),8)
    bank.add("ApexGlass",[q for q in frame if q.mat=='Glass'],shade,(2250,620,142),0)
    wf=[q for q in p if q.node in ('99','WheelRearRRim','WheelRearRBrakeDisc')]
    wf=[q.transform(np.diag([-1.,1.,-1.])) for q in wf]
    bank.add("ApexTyre",wf,shade,(3600,810,149),12)
    wf=[q.transform(np.diag([-1.,1.,-1.])) for q in p if q.node=='WheelRearRBrakePad']
    bank.add("ApexPad",wf,shade,(590,138,52),8)


def prius(bank,root):
    folder=root/'osrf/prius_description/meshes'
    def parse(name):
        values={k:[] for k in ('v','vt','vn')}
        parts={}
        with (folder/(name+'.obj')).open(encoding='utf-8') as f:
            for row in f:
                key,_,data=row.strip().partition(' ')
                if key=='usemtl':
                    material=data
                elif key in values:
                    values[key].append(data.split())
                elif key=='f':
                    parts.setdefault(material,[]).append([[int(i)-1 for i in token.split('/')] for token in data.split()])
        for material,tri in parts.items():
            v,faces=np.unique(np.array(tri).reshape(-1,3),axis=0,return_inverse=True)
            uv=np.array(values['vt'],float)[v[:,1],:2]
            uv[:,1]=1.-uv[:,1]
            q=Part(name,material,0,np.array(values['v'],float)[v[:,0]],np.array(values['vn'],float)[v[:,2]],uv,faces.reshape(-1,3))
            yield q.transform(.01*np.array([[-1,0,0],[0,0,1],[0,1,0]]))
    layers={name:bank.texture(name,Image.open(folder/(name+'.png'))) for name in ('Hybrid','Hybrid_Interior','Wheels3')}
    def shade(p):
        if p.mat=='Windows':
            return Finish((.062,.132,.173),.148,.14,effect=2)
        return Finish(rough=.28 if p.mat=='Hybrid' else .57,metal=.19 if p.mat=='Hybrid' else .05,layer=layers[p.mat])
    frame=[q.transform(np.diag([1.056,1.018,2.79/2.86]),(0.,.038,-.01951)) for q in parse('hybrid_body')]
    bank.add("Hybrid",[q for q in frame if q.mat!='Windows'],shade,(4000,712,252),18)
    bank.add("HybridGlass",[q for q in frame if q.mat=='Windows'],shade,(350,114,43),0)
    bank.add("HybridTyre",list(parse("wheel")),shade,(500,0,42),20)
    bank.add("HybridHand",[q.transform(np.eye(3),(-.37777,1.044,-.632)) for q in parse('steering_wheel')],shade,(231,110,46),8)


def coach(bank,root,label,n,target):
    source=root/'blender-vehicles-729850699941bc641c798d1437df8554d34609e1'/'out'/n/(n+'.glb')
    f=File(source)
    assert f.doc['asset']['copyright']=='CC0-1.0'
    meta=next(t['extras']['vehicle'] for t in f.nodes if 'vehicle' in t.get('extras',{}))
    zmid=.5*(meta['wheels'][0]['position'][2]+meta['wheels'][2]['position'][2])
    sy=.344/meta['wheels'][0]['radius']
    q=np.diag([min(1.09,1.678/meta['track']),min(1.07,.5+.5*sy),2.79/meta['wheelbase']])
    offset=(0.,.344-meta['wheels'][0]['position'][1]*q[1,1],-zmid*q[2,2])
    p=[a.transform(q,offset) for a in f.iterate(1)]
    wheels=[a for a in p if '.wheel.' in a.node]
    body=[a for a in p if '.wheel.' not in a.node]
    dashboard=0
    def shade(p):
        kind=p.mat.split('.',1)[-1]
        if kind=='paint':
            return Finish((.972,.976,.984),.269,.24,effect=1)
        if kind in ('glass','lens_clear'):
            return Finish((.061,.157,.19),.147,.18,effect=2)
        if kind.startswith("light.headlamp"):
            return Finish((.812,.918,.98),.15,.5,effect=3)
        if kind.startswith('light.turn'):
            return Finish((.98,.38,.044),.2,.07,effect=5)
        if kind.startswith('light.tail'):
            return Finish((.97,.04,.026),.17,.12,effect=4)
        if kind.startswith('light.reverse'):
            return Finish((.617,.65,.71),.2,.19,effect=7)
        if kind=='instruments' and dashboard:
            return Finish(rough=.42,layer=dashboard,effect=6)
        if kind in ('chrome','alloy','steel','reflector'):
            return Finish((.71,.75,.78),.21,.914)
        m=albedo(f.materials[p.material])
        return replace(m,rgb=np.maximum(m.rgb,(.066,.072,.081)))
    if n=='evsedan24':
        # Keep the complete interior, split the moving controls away from it.
        original=[a.transform(q,offset) for a in f.iterate(0) if a.node.endswith(('.interior','.steering')) or '.needle.' in a.node]
        body=[a for a in body if not a.node.endswith(('.interior','.steering')) and '.needle.' not in a.node]+original
        dashboard=bank.texture('evInstruments',f.image(1))
    glass=lambda a: a.mat.endswith('.glass')
    hand=lambda a: a.node.endswith('.steering')
    fixed=[a for a in body if not glass(a) and not hand(a)]
    bank.add(label,fixed,shade,(target,4200 if target>14000 else 2920,638),10)
    if any(glass(a) for a in body):
        bank.add(label+"Glass",[a for a in body if glass(a)],shade,(950,289,118),0)
    if any(hand(a) for a in body):
        bank.add(label+"Hand",[a for a in body if hand(a)],shade,(630,174,62),8)
    bank.add(label+"Tyre",[a for a in wheels if '.wheel.front.right' in a.node],shade,(1490,380,92),8)


def main():
    p=argparse.ArgumentParser()
    p.add_argument("assets",type=Path)
    p.add_argument("work",type=Path)
    p.add_argument("tool",type=Path)
    p.add_argument("game",type=Path)
    p.add_argument("--pack",type=Path,required=True)
    opts=p.parse_args()
    bank=Bank(opts.work,opts.tool.resolve(strict=True))
    root=opts.assets
    verify(root)
    skydio(bank,root)
    concept(bank,root)
    prius(bank,root)
    for label,n in [('Saloon','evsedan24'),('Estate','wagon79'),('Scout','suv90'),
                    ('CargoVan','cargovan75'),('Minibus','fullvan75'),('Fastback','coupe72'),('CityCar','compact84')]:
        coach(bank,root,label,n,23900 if n=='evsedan24' else 12000)
    from exploration import perseverance,moon_truck
    perseverance(bank,root)
    moon_truck(bank,root,components)
    from launch import stack
    stack(bank,root)
    from crew import orbiter,capsules,surveyors
    orbiter(bank,root)
    capsules(bank,root)
    surveyors(bank,root)
    from tevy import harbour,launch_mount
    harbour(bank,root)
    launch_mount(bank,root)
    from tender import launch
    launch(bank,root)
    from quad import micro,cargo
    micro(bank,root)
    cargo(bank,root)
    from streets import streets
    # Build next to the destination. Only publish a verified, fully encoded
    # set. A failed bake never leaves the raw FVR1 file in the game folder.
    with tempfile.TemporaryDirectory(dir=opts.game) as scratch:
        work=Path(scratch)
        (work/"data").mkdir()
        streets(bank,root,work)
        from robots import robots
        robots(bank,root,work)
        from quay import quay
        quay(bank,root,work,components)
        from fittings import fittings
        fittings(bank,root)
        bank.finish(work)
        packed=work/"vehicles.bin"
        subprocess.run([str(opts.pack.resolve(strict=True)),str(work/"data"/"vehicles.bin"),str(packed)],
                       check=True,creationflags=getattr(subprocess,"CREATE_NO_WINDOW",0))
        info=bank.work/"report.json"
        report=json.loads(info.read_text(encoding="utf-8"))
        report.update(packed_bytes=packed.stat().st_size,packed_sha256=sha256(packed.read_bytes()).hexdigest())
        info.write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
        for name in ("Vehicles.inc","Roofs.inc","RobotJoints.inc","Mooring.inc"):
            (work/name).replace(opts.game/name)
        packed.replace(opts.game/"data"/"vehicles.bin")

if __name__=="__main__":
    main()
