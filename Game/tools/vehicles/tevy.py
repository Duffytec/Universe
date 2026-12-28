"""Offline CC0 vehicle conversion. No Node requirement for the game itself."""
from dataclasses import replace
from hashlib import sha256
import struct
import subprocess
import tempfile
import numpy as np
from PIL import Image

from bank import Finish, albedo
from readers import File, Path, extent


class Tevy(File):
    def __init__(self, root, name, work):
        self.key=name
        super().__init__(next((root/'tevy'/name).glob('v*/lod0.glb')))
        decoder=Path(__file__).with_name('decode.cjs')
        identity=sha256(self.source.read_bytes()+decoder.read_bytes()).hexdigest()
        directory=work/('decode-'+identity)
        if not directory.is_dir():
            with tempfile.TemporaryDirectory(dir=work) as scratch:
                output=Path(scratch)/'art'
                output.mkdir()
                subprocess.run(['node',str(decoder),str(self.source),str(output)],check=True,
                               creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0))
                (output/'basis.cjs').unlink()
                output.rename(directory)
        self.cache=directory
        self.views={int(p.name[4:]):p.read_bytes() for p in directory.glob('view*')}

    def buffer(self, i):
        return self.views[i] if i in self.views else super().buffer(i)

    def image(self, i):
        b=(self.cache/f'tex{i}').read_bytes()
        w,h=struct.unpack_from('<II',b)
        return Image.frombytes("RGBA",(w,h),b[8:])

    def parts(self):
        # Published +Z forward. Rotate without mirroring winding or UVs.
        turn=np.diag([-1.,1.,-1.])
        return [q.transform(turn) for q in self.iterate()]

    def palette(self,bank):
        use={}
        for i,m in enumerate(self.materials):
            mat=albedo(m)
            pbr=m.get('pbrMetallicRoughness',{})
            if 'baseColorTexture' in pbr:
                j=pbr['baseColorTexture']['index']
                mat=replace(mat,rough=.47,metal=.213,layer=bank.texture(self.key+str(j),self.image(j)))
            elif 'KHR_materials_transmission' in m.get('extensions',{}) or 'glass' in m.get('name',''):
                mat=Finish((.089,.157,.19),.088,.79)
            elif 'emissiveFactor' in m:
                c=np.power(m['emissiveFactor'],1./2.2)
                mat=Finish(c,.234,.17,effect=3 if m['name']=='lamp' else 4 if m['name']=='red' else 6)
            use[i]=mat
        return lambda q: use[q.material]


def harbour(bank,root):
    boat=Tevy(root,'personal-watercraft',bank.work)
    parts=boat.parts()
    paint=boat.palette(bank)
    scale=np.diag([1.06/1.28,.96/1.42,2.52/3.6125])
    offset=-scale@np.array([0.,.49,.06375])
    bank.add('HydroJet',[p.transform(scale,offset) for p in parts if '_mesh' not in p.node],paint,
             (8880,1960,424),14)
    bar,thrust=parts[-2:]
    assert bar.node=='handlebars_mesh' and thrust.node=='jet_nozzle_mesh'
    # Keep the source steering pivot. For the twin drives use two instances
    # of the outlet part at the very same hardpoints as the force solver.
    bank.add('HydroYoke',[bar.transform(scale,offset)],paint,(341,128,27),10)
    bank.add('HydroBell',[thrust.transform(scale,-scale@np.array([0.,.04,1.68]))],paint,(144,61,16),10)
    rail=Tevy(root,'high-speed-train',bank.work)
    paint=rail.palette(bank)
    parts=rail.parts()
    axle=next(q for q in parts if q.node=='wheelset_1_mesh')
    parts=[q for q in parts if not q.node.startswith('wheelset_')]
    bank.add('RailPower',[p for p in parts if p.pos[:,2].mean()<.65],paint,(15920,3340,599),10)
    bank.add('RailCoach',[p for p in parts if p.pos[:,2].mean()>.65],paint,(14720,3100,454),10)
    bank.add('RailAxle',[axle],paint,(990,194,42),10)
    board=Tevy(root,'carving-skis',bank.work)
    pair=board.parts()[0]
    ski=pair.subset(pair.pos[pair.tri].mean(1)[:,0]>0.)
    bank.add('AlpineSki',[ski.transform(np.eye(3),(-.075,0.,0.))],board.palette(bank),(1300,440,87),12)
    for key,n,budget in [('bulldozer','EarthMover',12600),('pickup-truck','FlatTruck',14300),
                         ('wrecked-sedan','DonorEV',14200)]:
        f=Tevy(root,key,bank.work)
        bank.add(n,f.parts(),f.palette(bank),(budget,3190,475),10)


def launch_mount(bank,root):
    bridge=Tevy(root,'launch-tower',bank.work)
    pieces=bridge.parts()
    # Most of the paint is tileable rust-red steel. Skip the large separate
    # concrete, scorch and trench images for a tower on a floating platform.
    red=bank.texture('Gantry',bridge.image(0))
    finishes={
        'steel':Finish(rough=.558,metal=.477,layer=red),
        'cladding':Finish((.87,.884,.884),.388,.44),
        'grating':Finish((.371,.415,.438),.37,.62),
        'bumper_seal':Finish((.078,.119,.123),.56,.11),
        'arm_panel':Finish((.91,.927,.932),.451,.32),
        'beacon_red':Finish((.931,.126,.089),.126,.12,effect=3),
        'floodlight':Finish((.975,.889,.713),.21,.09,effect=3),
        'dark_window':Finish((.095,.176,.255),.106,.78)}
    def color(p):
        return finishes.get(p.mat,albedo(bridge.materials[p.material]))
    fixed=[q for q in pieces if q.node in ('tower','tower_lights')]
    bank.add('PadTower',fixed,color,(14440,5540,1150),12)
    arm=[q.transform(np.eye(3),(-.8,-50.,-7.)) for q in pieces if q.node=='crew_access_arm_mesh']
    bank.add('WhiteRoom',arm,color,(975,356,112),12)
    table=[q for q in pieces if q.node=='launch_table']
    bank.add('HoldDown',table,color,(370,134,59),10)
