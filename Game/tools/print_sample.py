"""Generate a printable part in STEP, STL, OBJ and Blender formats.

Run with FreeCAD's python first, then Blender, passing the same output
directory as the last argument. Each output uses its format's declared axes.
"""
import math
import struct
import sys
from pathlib import Path

root = Path(sys.argv[-1]).resolve()
root.mkdir(exist_ok=True, parents=True)
path = root/'Saddle'
tri = struct.Struct('<12fH')
if 'bpy' not in sys.modules:
    import FreeCAD as App
    import Part
    # A 200 x 96 mm flanged rail adapter with an 82 mm opening and stiffening webs and four bolt holes.
    s=Part.makeBox(200,96,16,App.Vector(-100,-48,0))
    for x in (-63,63):
        s=s.fuse(Part.makeBox(18,96,32,App.Vector(x-9,-48,16)))
    for x in (-87,87):
        for y in (-30,30):
            s=s.cut(Part.makeCylinder(6,22,App.Vector(x,y,-2)))
    s=s.cut(Part.makeCylinder(41,24,App.Vector(0,0,-4)))
    s=s.removeSplitter()
    analytic=(200*96*16+2*18*96*32-(4*36+41*41)*math.pi*16)/1.e6
    assert s.isValid() and abs(s.Volume/1.e6-analytic)<1.e-8
    print('Reference litres',analytic,flush=True)
    step=path.with_suffix('.step')
    s.exportStep(str(step))
    step.write_text('\n'.join(l.rstrip() for l in step.read_text().splitlines())+'\n',encoding='ascii')
    verts,faces=s.tessellate(.035)
    with path.with_suffix('.stl').open('wb') as f:
        f.write(struct.pack('<80sI',b'Far Tide / rail saddle, mm',len(faces)))
        for face in faces:
            pts=[verts[i] for i in face]
            n=(pts[1]-pts[0]).cross(pts[2]-pts[0])
            n.normalize()
            f.write(tri.pack(*n,*pts[0],*pts[1],*pts[2],0))
    with path.with_suffix('.obj').open('w',encoding='ascii') as f:
        f.write('# Far Tide / rail saddle in metres, Y up\n')
        for x,y,z in verts:
            f.write('v %.9g %.9g %.9g\n'%(x*.001,z*.001,-y*.001))
        for face in faces:
            f.write('f %d %d %d\n'%tuple(i+1 for i in face))
else:
    import bpy
    bpy.ops.wm.read_factory_settings(use_empty=True)
    p,faces={},[]
    with path.with_suffix('.stl').open('rb') as f:
        f.seek(84)
        while data:=f.read(tri.size):
            t=tri.unpack(data)
            face=[]
            for i in (3,6,9):
                key=tuple(t[k]/1000. for k in range(i,i+3))
                face.append(p.setdefault(key,len(p)))
            faces.append(face)
    mesh=bpy.data.meshes.new('Saddle')
    mesh.from_pydata(list(p),[],faces)
    mesh.update()
    part=bpy.data.objects.new('Saddle',mesh)
    bpy.context.scene.collection.objects.link(part)
    bpy.context.scene.unit_settings.system='METRIC'
    bpy.context.view_layer.objects.active=part
    part.select_set(True)
    for area in bpy.context.screen.areas:
        if area.type=='VIEW_3D':
            area.spaces.active.region_3d.view_distance=.41
            area.spaces.active.region_3d.view_location=(0,0,.013)
    bpy.ops.wm.save_as_mainfile(filepath=str(path.with_suffix('.blend')),compress=True)
