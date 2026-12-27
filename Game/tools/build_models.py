"""Build the original, editable flight set in Blender 4.5. No add-ons.

blender -b --factory-startup -Y -t 3 --python-exit-code 1 \
    --python Game/tools/build_models.py -- build/v3/studio
In-game axes are +X right, +Y up, -Z forward. Blender axes are +X, +Z, +Y.
"""
from pathlib import Path
from math import cos, sin, pi
import sys
import bpy
import bmesh
from mathutils import Vector, Matrix

out = Path(sys.argv[sys.argv.index('--') + 1]).resolve()
out.mkdir(exist_ok=True, parents=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
palette = {
    'Porcelain':'D5DFE0', 'Ceramic':'A9B9BE', 'Titanium':'73878E',
    'Alloy':'3C525A', 'Graphite':'223138', 'Rubber':'121A20', 'Amber':'E88A29',
    'Copper':'A6613A','Lumen':'63EAFF','Frost':'AEDAE5','Solar':'1C384B','Hatch':'0B171C',
    'Burn':'EF5337', 'Glass':'194052', 'Sea':'3E8795'
}
materials = {}
for name, code in palette.items():
    c = tuple(int(code[j:j+2],16)/255 for j in (0,2,4))
    m = bpy.data.materials.new(name)
    m.diffuse_color = (*[v**2.2 for v in c], 1.)
    m.metallic = .58 if name in ('Titanium','Copper','Alloy') else .18
    m.roughness = .18 if name=='Glass' else .43
    materials[name] = m
scene = bpy.context.scene
scene.unit_settings.system='METRIC'
scene.render.engine='BLENDER_EEVEE_NEXT'
def coord(p):
    return Vector((p[0], -p[2], p[1]))
def game(v):
    return (v.x,v.z,-v.y)
def start(name,offset):
    global collection
    collection=bpy.data.collections.new(name)
    scene.collection.children.link(collection)
    collection['offset']=coord(offset)
def make(bm, material, pos, rotation=None, smooth=0.):
    if smooth>0.:
        bmesh.ops.bevel(bm,geom=list(bm.edges),offset=smooth,segments=1,affect='EDGES')
    bm.normal_update()
    mesh=bpy.data.meshes.new(material)
    bm.to_mesh(mesh)
    bm.free()
    obj=bpy.data.objects.new(material,mesh)
    collection.objects.link(obj)
    obj.location=coord(pos)+Vector(collection['offset'])
    if rotation is not None:
        obj.rotation_euler=rotation.to_euler()
    mesh.materials.append(materials[material])
    return obj
def plate(p,size,c='Titanium',edge=0.,tilt=0.):
    bm=bmesh.new()
    bmesh.ops.create_cube(bm,size=1.)
    bmesh.ops.scale(bm,vec=(size[0],size[2],size[1]),verts=list(bm.verts))
    return make(bm,c,p,Matrix.Rotation(tilt,3,'X'),edge)
def tube(a,b,r,c='Titanium',r2=None,n=12,box=False):
    v=coord(b)-coord(a)
    bm=bmesh.new()
    if box:
        bmesh.ops.create_cube(bm,size=1.)
        bmesh.ops.scale(bm,vec=(2*r,2*r,v.length),verts=list(bm.verts))
    else:
        bmesh.ops.create_cone(bm,cap_ends=True,segments=n,radius1=r,radius2=r if r2 is None else r2,depth=v.length)
    return make(bm,c,[(a[i]+b[i])*.5 for i in range(3)],v.to_track_quat('Z','Y'))
def hull(stations,mat):
    """Cross-section loft. station = rearward z, centre y, half width, half height."""
    bm=bmesh.new()
    rings=[]
    for z,y,x,h in stations:
        rings.append([bm.verts.new(coord((x*u,y+h*v,z))) for u,v in ((-1,-.5),(-.76,-1),(.76,-1),(1,-.5),(1,.42),(.69,1),(-.69,1),(-1,.42))])
    bm.faces.new(rings[0])
    for a,b in zip(rings,rings[1:]):
        for i in range(8):
            bm.faces.new((a[i-1],a[i],b[i],b[i-1]))
    bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    make(bm,mat,(0,0,0))
def dump():
    # Export only evaluated triangle geometry and material IDs; no runtime plug-in dependency.
    bpy.context.view_layer.update()
    at=0
    with (out/(collection.name+'.obj')).open('w',encoding='ascii') as f:
        for obj in collection.objects:
            world=obj.matrix_world.copy()
            world.translation-=Vector(collection['offset'])
            mesh=obj.data
            mesh.calc_loop_triangles()
            for v in mesh.vertices:
                f.write("v %.8g %.8g %.8g\n"%game(world@v.co))
            f.write('usemtl '+obj.data.materials[0].name+'\n')
            for tri in mesh.loop_triangles:
                f.write('f %d %d %d\n'%tuple(at+v+1 for v in tri.vertices))
            at+=len(mesh.vertices)
    print(collection.name,at,'source vertices')

# Traversable ice / regolith rover. Wheels are a separate instanced mesh.
start('Pathfinder',(0,0,0))
plate((0,.88,0),(1.46,.55,2.38),'Ceramic',.092)
plate((0,1.18,-.02),(1.56,.092,2.45),'Graphite',.032)
plate((0,.585,0),(1.19,.11,2.11),'Alloy',.04)
for z in (-.88,-.39,.1,.59,.96):
    plate((0,1.247,z),(1.44,.045,.34),'Porcelain',.014)
    plate((0,1.272,z),(1.18,.01,.245),'Solar')
    for j in range(5):
        plate((j*.235-.47,1.282,z),(.01,.013,.24),'Titanium')
for s in (-1,1):
    x=s*.84
    plate((s*.67,1.28,.13),(.096,.09,.98),'Amber',.02)
    for i in range(7):
        plate((s*.736,.93,i*.31-.92),(.054,.26,.231),'Alloy' if i%3 else 'Amber',.013)
        tube((s*.764,.94,i*.31-.92),(s*.785,.94,i*.31-.92),.036,'Titanium',n=8)
    # Rocker, bogie and damper.
    joint=(x,.82,-.3)
    rear=(x,.62,.66)
    tube((s*.56,.82,-.3),(s*.936,.82,-.3),.15,'Alloy')
    for a,b in ((joint,(x,.38,-1.17)),(joint,rear),(rear,(x,.38,1.17)),(rear,(x,.38,0))):
        tube(a,b,.067,'Ceramic',box=True)
        tube((a[0]+s*.04,a[1]+.06,a[2]),(b[0]+s*.04,b[1]+.06,b[2]),.024,'Graphite',n=8)
    for z in (-1.17,0.,1.17):
        tube((s*.71,.38,z),(s*1.025,.38,z),.093,'Alloy')
    tube((x,.72,.58),(x,.99,-.21),.038,'Copper')
    tube((x,.72,.58),(x,.87,.18),.063,'Amber')
    plate((s*.57,.83,-1.199),(.187,.078,.07),'Lumen',.017)
plate((0,.9,-1.19),(.74,.283,.19),'Graphite',.036)
for x in (-.24,0.,.24):
    tube((x,.89,-1.28),(x,.89,-1.31),.079,'Sea' if x else 'Rubber',n=10)
plate((0,.87,1.23),(.86,.32,.26),'Graphite',.04)
for i in range(8):
    plate((i*.105-.367,.87,1.36),(.039,.32,.088),'Titanium')
tube((-.51,1.26,-.88),(-.51,1.84,-.88),.059,'Titanium')
tube((-.51,1.28,-.88),(-.51,1.44,-.88),.112,'Alloy')
plate((-.51,1.87,-.93),(.612,.2,.223),'Ceramic',.05)
for x in (-.72,-.30):
    tube((x,1.87,-1.036),(x,1.87,-1.118),.072,'Graphite')
    tube((x,1.87,-1.118),(x,1.87,-1.122),.045,'Glass')
tube((.47,1.27,.82),(.47,1.73,.82),.016,'Titanium',n=8)
tube((.47,1.68,.82),(.47,1.76,.82),.028,'Amber',n=8)
dump()
start('Rim',(2.8,0,0))
tube((-.182,0,0),(.182,0,0),.342,'Rubber',n=22)
for s in (-1,1):
    tube((s*.181,0,0),(s*.196,0,0),.248,'Titanium',.21,n=18)
    tube((s*.196,0,0),(s*.202,0,0),.142,'Graphite')
    tube((s*.202,0,0),(s*.217,0,0),.063,'Amber')
for i in range(18):
    a=2*pi*i/18
    plate((0,.35*cos(a),.35*sin(a)),(.34,.05,.063),'Alloy',tilt=a)
dump()

# Recessed cockpit control deck, with physical bezels, guards, rotary knobs,
# switches and fasteners. Instrument content is live in the renderer.
start('FlightPanel',(0,1.,3.5))
plate((0,0,0),(1.32,.573,.26),'Graphite',.061)
plate((0,0,.129),(1.227,.502,.05),'Alloy',.024)
plate((0,0,.157),(1.146,.47,.024),'Hatch',.01)
plate((0,.032,.179),(.726,.306,.024),'Glass',.008)
for s in (-1,1):
    for i in range(4):
        x=s*(.424+.091*(i%2))
        y=.146-.139*(i//2)
        tube((x,y,.17),(x,y,.194),.041,'Rubber',n=10)
        tube((x,y,.19),(x,y,.229),.032,'Titanium',n=12)
        plate((x,y+.013,.231),(.007,.022,.004),'Frost')
    for y in (-.227,.227):
        tube((s*.596,y,.147),(s*.596,y,.174),.019,'Titanium',n=8)
    for x in (.545,.393):
        plate((s*x,-.141,.19),(.015,.12,.065),'Amber',.004)
    plate((s*.474,-.132,.201),(.073,.072,.062),'Burn',.012)
for i in range(11):
    x=(i-5)*.064
    plate((x,-.176,.186),(.052,.043,.048),'Titanium',.009)
    plate((x,-.168,.211),(.029,.007,.003),'Lumen' if i%3 else 'Amber')
for x in (-.396,.396):
    tube((x,.214,.174),(x,.214,.186),.013,'Lumen',n=8)
dump()
start('ThrustHandle',(2.5,1.,3.5))
plate((0,0,0),(.39,.1,.56),'Graphite',.032)
for s in (-1,1):
    x=s*.078
    plate((x,.053,0),(.079,.025,.453),'Hatch',.01)
    tube((x,.047,.092),(x,.211,-.054),.028,'Titanium',n=8)
    plate((x,.25,-.05),(.142,.099,.17),'Amber' if s==-1 else 'Porcelain',.029)
    for j in range(8):
        plate((s*.139,.056,j*.048-.17),(.017,.014,.014),'Sea' if j<6 else 'Amber')
dump()

# Original orbital tender. Common scales with the assembly dock and cargo spine.
start('Tender',(-6,0,0))
hull([(-3.27,1.2,.37,.24),(-2.48,1.35,1.,.59),(-1.56,1.51,1.25,.93),(1.55,1.41,1.35,.98),(2.9,1.41,.98,.76)],'Porcelain')
hull([(-2.68,1.53,.58,.13),(-1.43,2.04,1.05,.63),(-.68,2.16,1.11,.64),(.23,1.97,1.08,.56)],'Glass')
hull([(-1.54,2.62,.718,.052),(-.68,2.75,.875,.09),(.82,2.37,.86,.19)],'Titanium')
plate((0,2.42,1.1),(1.96,.32,1.89),'Graphite',.126)
plate((0,2.69,1.1),(1.68,.28,1.67),'Ceramic',.117)
for j in range(7):
    plate((0,2.85,.56+j*.18),(1.56,.04,.089),'Alloy')
for s in (-1,1):
    x=s*1.71
    tube((s*.24,1.61,-2.694),(s*.66,2.61,-1.48),.05,'Alloy',box=True)
    tube((s*.66,2.61,-1.48),(s*1.024,2.34,-1.2),.052,'Ceramic',box=True)
    tube((s*1.024,2.34,-1.2),(s*1.151,1.68,-1.82),.051,'Titanium',box=True)
    tube((s*.97,2.07,-1.54),(s*1.088,2.13,.19),.044,'Alloy',box=True)
    tube((s*.73,.69,-2.02),(s*3.04,.86,1.61),.197,'Ceramic',box=True)
    tube((s*.75,.72,-1.54),(s*3.04,.87,2.09),.17,'Graphite',box=True)
    plate((s*2.294,.89,1.96),(1.58,.321,.972),'Porcelain',.11)
    plate((s*3.01,.97,1.92),(.21,.211,1.21),'Amber',.07)
    tube((x,1.42,-1.94),(x,1.42,-1.211),.326,'Ceramic',.579,n=16)
    tube((x,1.42,-1.948),(x,1.42,-1.936),.26,'Graphite',n=16)
    tube((x,1.42,-1.22),(x,1.42,2.34),.585,'Porcelain',n=16)
    for i,z in enumerate((-1.12,-.96,-.42,.414,.52,.65,1.51,1.66,2.17)):
        tube((x,1.42,z),(x,1.42,z+.087),.608,('Alloy','Amber','Titanium')[i%3],n=16)
    tube((x,1.42,2.33),(x,1.42,2.64),.567,'Titanium',.37,n=16)
    tube((x,1.42,2.64),(x,1.42,2.97),.37,'Graphite',.569,n=16)
    tube((x,1.42,2.968),(x,1.42,2.982),.493,'Copper',n=16)
    tube((x,1.42,2.98),(x,1.42,2.99),.421,'Hatch',n=16)
    tube((s*2.05,1.93,-.89),(s*2.05,1.93,1.4),.04,'Alloy')
    tube((s*1.85,2.01,-.89),(s*1.85,2.01,1.4),.034,'Copper')
    for z in (-1.647,1.381):
        tube((s*.73,.94,z),(s*1.01,.14,z+.25),.085,'Graphite')
        tube((s*.93,.33,z+.19),(s*1.04,.09,z+.27),.107,'Titanium')
        plate((s*1.07,.071,z+.27),(.46,.142,.77),'Graphite',.061)
    plate((s*.784,1.46,-2.651),(.293,.099,.066),'Frost',.02)
    tube((s*2.07,1.05,1.75),(s*2.68,2.4,2.318),.108,'Alloy',box=True)
    tube((s*2.74,2.51,2.39),(s*2.84,2.75,2.48),.112,'Amber',box=True)
plate((0,1.47,2.919),(1.32,1.323,.151),'Titanium',.071)
plate((0,1.47,2.996),(1.08,1.163,.089),'Graphite',.044)
for i in range(7):
    plate((0,1.062+i*.13,3.051),(.9,.051,.066),'Alloy')
dump()
with (out/'studio.mtl').open('w',encoding='ascii') as f:
    for name,code in palette.items():
        f.write('newmtl '+name+'\nKd %.6f %.6f %.6f\n'%tuple(int(code[j:j+2],16)/255 for j in (0,2,4)))
bpy.ops.wm.save_as_mainfile(filepath=str(out/'FlightLab.blend'),compress=True)
