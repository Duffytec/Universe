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
    'Cell':'0C2252', 'Tin':'9DA8A9', 'Canopy':'102F43',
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
def dump(detail=False):
    """Write a renderer-only interchange. UV.x stores baked cavity visibility.
    Source materials and named geometry stay editable in the .blend file."""
    bpy.context.view_layer.update()
    points=[]
    faces=[]
    normals=[]
    colours=[]
    for obj in collection.objects:
        world=obj.matrix_world.copy()
        world.translation-=Vector(collection['offset'])
        mesh=obj.data
        mesh.calc_loop_triangles()
        at=len(points)
        points.extend(world@v.co for v in mesh.vertices)
        rotation=world.to_3x3()
        for tri in mesh.loop_triangles:
            faces.append(tuple(at+v for v in tri.vertices))
            colours.append(obj.data.materials[0].name)
            if detail:
                normals.append([rotation@mesh.corner_normals[i].vector for i in tri.loops])
    if detail:
        from mathutils.bvhtree import BVHTree
        from math import sqrt
        tree=BVHTree.FromPolygons(points,faces,all_triangles=True)
        count=24
        dirs=[]
        for j in range(count):
            phi=j*2.39996322972865
            u=(j+.5)/count
            dirs.append(Vector((sqrt(1-u)*cos(phi),sqrt(1-u)*sin(phi),sqrt(u))))
        def cavity(face):
            a,b,c=(points[i] for i in face)
            n=(b-a).cross(c-a).normalized()
            center=(a+b+c)/3.+n*.0017
            q=n.to_track_quat('Z','Y')
            radius=.53 if collection.name in ('Tender','Kestrel','Foundry') else .271
            blocked=0.
            for ray in dirs:
                hit=tree.ray_cast(center,q@ray,radius)[-1]
                if hit is not None:
                    blocked+=(1.-hit/radius)
            return round(24*(1.-.65*blocked/count))/24.
    with (out/(collection.name+'.obj')).open('w',encoding='ascii') as f:
        for p in points:
            f.write("v %.8g %.8g %.8g\n"%game(p))
        if detail:
            for tri in normals:
                for n in tri:
                    f.write('vn %.7g %.7g %.7g\n'%game(n))
            for face in faces:
                f.write('vt %.6f 0\n'%cavity(face))
        previous=''
        for i,face in enumerate(faces):
            if previous!=colours[i]:
                previous=colours[i]
                f.write('usemtl '+previous+'\n')
            if detail:
                f.write('f '+' '.join(f'{v+1}/{i+1}/{3*i+j+1}' for j,v in enumerate(face))+'\n')
            else:
                f.write('f %d %d %d\n'%tuple(v+1 for v in face))
    print(collection.name,len(points),'source vertices,',len(faces),'triangles')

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
start('TenderFar',(-6,0,0))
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
    plate((s*.784,1.46,-2.651),(.293,.099,.066),'Frost',.02)
    tube((s*2.07,1.05,1.75),(s*2.68,2.4,2.318),.108,'Alloy',box=True)
    tube((s*2.675,2.385,2.309),(s*2.84,2.75,2.48),.112,'Amber',box=True)
plate((0,1.47,2.919),(1.32,1.323,.151),'Titanium',.071)
plate((0,1.47,2.996),(1.08,1.163,.089),'Graphite',.044)
for i in range(7):
    plate((0,1.062+i*.13,3.051),(.9,.051,.066),'Alloy')
dump()
# Hard-surface foreground vehicles. All coordinates are in metres.
# Medium-distance shuttle geometry above is retained as a separate LOD.
def shell(rows,material,smooth=True,close=True):
    bm=bmesh.new()
    bands=[[bm.verts.new(coord(v)) for v in layer] for layer in rows]
    if close:
        bm.faces.new(bands[0])
    for a,b in zip(bands,bands[1:]):
        for i in range(len(a)):
            face=bm.faces.new((a[i-1],a[i],b[i],b[i-1]))
            face.smooth=smooth
    if close:
        bm.faces.new(bands[-1])
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    return make(bm,material,(0,0,0))
def profile(stations,material,section,**opts):
    return shell([[(sx*w,y+sy*h,z) for sx,sy in section] for z,y,w,h in stations],material,**opts)
def cylinder(a,b,r,material,r2=None,n=28):
    obj=tube(a,b,r,material,r2,n=n)
    for face in obj.data.polygons:
        face.use_smooth=len(face.vertices)==4
    return obj
def strut(a,b,r,material):
    return tube(a,b,r,material,n=7)
def sheet(points,width,material):
    return shell([points,[(p[0]+width[0],p[1]+width[1],p[2]+width[2]) for p in points]],material,False)
def pipe(points,r,material):
    for a,b in zip(points,points[1:]):
        strut(a,b,r,material)
def annulus(origin,axis,radii,material,n=32):
    # Closed circular shell with an actual open nozzle or vent.
    layers=[]
    for depth,r in radii:
        layers.append([(origin[0]+(depth if axis==0 else r*cos(i*2.*pi/n)),
                     origin[1]+r*sin(i*2.*pi/n),origin[2]+(depth if axis==2 else r*cos(i*2.*pi/n)))
                     for i in range(n)])
    bm=bmesh.new()
    bands=[[bm.verts.new(coord(p)) for p in row] for row in layers]
    for i,ring in enumerate(bands):
        a,b=bands[i-1],ring
        for j in range(n):
            face=bm.faces.new((a[j-1],a[j],b[j],b[j-1]))
            face.smooth=abs(radii[i][0]-radii[i-1][0])>.004
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    return make(bm,material,(0,0,0))
def outline(samples):
    return samples+[(-x,y) for x,y in reversed(samples) if x>0.]
lifting=outline([(0.,-1.),(.6,-.98),(.85,-.84),(.962,-.59),(1.,-.22),(.992,.18),(.927,.60),
                 (.732,.844),(.4,.971),(0.,1.)])
windshield=outline([(0.,-1.),(.81,-.95),(.972,-.6),(1.,-.104),(.892,.47),(.684,.876),(.31,.993),(0.,1.)])

start('Tender',(-6.,0.,-8.))
motor_objects=set()
mainbody=[(-3.23,1.271,.212,.206),(-3.14,1.293,.452,.327),(-2.95,1.32,.745,.42),
          (-2.54,1.36,1.029,.547),(-1.87,1.402,1.265,.666),(-1.02,1.413,1.352,.784),
          (-.32,1.427,1.393,.863),(.44,1.418,1.392,.87),(1.693,1.38,1.383,.876),
          (2.53,1.40,1.18,.831),(2.89,1.45,.96,.767)]
profile(mainbody,'Porcelain',lifting)
profile([(-3.27,1.238,.176,.181),(-3.197,1.243,.359,.279),(-3.106,1.246,.544,.341),
         (-2.385,1.162,1.16,.423),(-1.84,1.078,1.292,.461),(-.81,1.019,1.408,.52),
         (.24,1.013,1.419,.54),(1.91,.98,1.338,.495),(2.79,1.064,1.132,.437),
         (2.953,1.172,.906,.326)],'Graphite',lifting)
# The raised, recessed bridge and sealed canopy.
canopy=[(-2.638,1.797,.58,.119),(-2.36,1.872,.89,.277),(-1.508,2.109,1.13,.608),
        (-1.058,2.13,1.159,.681),(-.626,2.13,1.142,.666),(-.14,2.112,1.09,.537),(.276,1.84,.984,.489)]
profile([(z-.05,y-.021,w+.055,h+.022) for z,y,w,h in canopy],'Alloy',windshield)
profile([(z,y+.032,w+.064,h+.048) for z,y,w,h in canopy],'Glass',windshield)
profile([(-1.66,2.633,.568,.04),(-1.36,2.746,.77,.059),(-.828,2.793,.878,.075),
         (-.406,2.718,.901,.109),(.68,2.406,1.034,.18)],'Ceramic',lifting)
pipe([(0,1.91,-2.698),(0,2.216,-2.35),(0,2.769,-1.48),(0,2.841,-.86)],.039,'Titanium')
plate((0.,2.23,1.31),(1.967,.448,2.278),'Graphite',.108)
plate((0.,2.497,1.15),(1.914,.242,2.134),'Ceramic',.081)
plate((0.,2.646,1.21),(1.768,.149,1.914),'Alloy',.042)
plate((0.,2.735,1.26),(1.516,.08,1.697),'Hatch',.035)
for j in range(14):
    plate((0.,2.784,.488+j*.113),(1.477,.041,.078),'Titanium' if j%3 else 'Graphite',tilt=-.28)
# Service airlock and modular loading rails.
plate((0.,1.456,2.875),(1.744,1.51,.197),'Graphite',.081)
plate((0.,1.466,2.951),(1.411,1.46,.114),'Ceramic',.055)
annulus((0.,1.496,2.991),2,[(0.,.684),(.045,.664),(.046,.588),(-.012,.57)],'Alloy')
annulus((0.,1.496,3.015),2,[(0.,.594),(.061,.558),(.061,.496),(-.015,.494)],'Titanium')
cylinder((0.,1.496,2.973),(0.,1.496,3.049),.492,'Rubber')
plate((0,1.43,3.048),(.765,.461,.045),'Alloy',.022)
for i in range(9):
    plate((0.,1.269+i*.041,3.074),(.642,.019,.02),'Titanium')
for j in range(12):
    theta=j*pi/6
    x=.633*cos(theta);y=1.496+.633*sin(theta)
    cylinder((x,y,3.03),(x,y,3.056),.039,'Amber' if j%3==0 else 'Porcelain',n=8)
for s in (-1,1):
    # Window frames follow the profile instead of cutting straight through it.
    pipe([(s*.57,1.882,-2.619),(s*.802,2.174,-2.37),(s*.831,2.652,-1.51),
          (s*.896,2.756,-1.087),(s*.894,2.707,-.61)],.042,'Titanium')
    pipe([(s*1.127,2.032,-1.523),(s*1.112,2.38,-1.482),(s*.808,2.739,-1.381)],.041,'Graphite')
    pipe([(s*1.173,2.056,-.808),(s*1.14,2.38,-.753),(s*.765,2.755,-.746)],.043,'Ceramic')
    pipe([(s*.557,1.87,-2.68),(s*1.002,1.89,-2.382),(s*1.217,1.983,-1.527),
          (s*1.246,2.006,-.712),(s*1.161,2.046,-.198)],.046,'Porcelain')
    plate((s*.857,2.732,1.234),(.088,.192,1.975),'Porcelain',.016)
    for j in range(4):
        plate((s*.859,2.804,.423+j*.536),(.112,.091,.122),'Amber',.014)
    plate((s*1.039,2.278,1.315),(.219,.343,1.842),'Titanium',.036)
    for j in range(7):
        plate((s*1.047,2.449,.606+j*.219),(.156,.024,.167),'Solar')
    # Carbon heat shield and swept, thick delta wings.
    wing=[(s*1.036,.932,-1.955),(s*1.438,.914,-1.613),(s*3.129,1.065,1.118),
          (s*3.21,1.08,2.269),(s*2.291,1.044,2.461),(s*.871,.949,2.221)]
    sheet(wing,(0.,-.202,0.),'Graphite')
    sheet(wing,(0.,.062,0.),'Ceramic')
    wingtip=[(s*2.26,1.08,.416),(s*3.088,1.136,1.286),(s*3.142,1.143,2.179),(s*2.323,1.12,2.36)]
    sheet(wingtip,(0.,.018,0.),'Alloy')
    for j in range(6):
        plate((s*2.659,1.166,1.259+j*.138),(.503,.029,.069),'Titanium')
    # Cantilevered dorsal fins. The painted tips remain attached to the spars.
    sheet([(s*2.486,1.063,.893),(s*2.866,2.423,2.096),(s*2.905,2.51,2.479),
           (s*2.498,1.074,2.307)],(s*.112,0.,0.),'Ceramic')
    sheet([(s*2.838,2.318,2.013),(s*2.879,2.452,2.119),(s*2.921,2.541,2.504),
           (s*2.857,2.313,2.47)],(s*.128,0.,0.),'Amber')
    pipe([(s*2.51,1.063,.87),(s*2.89,2.417,2.101)],.043,'Graphite')
    plate((s*3.144,1.102,1.687),(.103,.129,.954),'Burn' if s<0 else 'Sea',.032)
    static=set(collection.objects)
    # Cryogenic nacelles with exposed manifold, insulated wraps and open bell.
    x=s*1.71
    def band(z,end,r,mat,r2=None,n=28):
        cylinder((x,1.453,z),(x,1.453,end),r,mat,r2,n)
    band(-2.152,-1.873,.229,'Graphite',.431)
    band(-2.158,-2.144,.135,'Alloy')
    band(-1.876,-1.47,.438,'Ceramic',.565)
    band(-1.47,-1.236,.568,'Alloy',.623)
    band(-1.24,1.917,.612,'Graphite')
    for j,(a,b) in enumerate([(-1.207,-.843),(-.803,-.329),(-.289,.47),(.56,1.051),(1.111,1.746)]):
        band(a,b,.644,'Porcelain' if j!=1 else 'Ceramic')
        band(a+.01,a+.049,.648,'Amber' if j%2==0 else 'Titanium')
        band(b-.046,b-.027,.646,'Titanium')
    band(1.78,2.304,.618,'Alloy',.548)
    for j in range(4):
        z=1.84+j*.107
        band(z,z+.026,.628-j*.014,'Titanium')
    band(2.305,2.446,.546,'Porcelain',.493)
    band(2.408,2.608,.471,'Alloy',.375)
    band(2.564,2.615,.353,'Hatch')
    annulus((x,1.453,0),2,[(2.57,.353),(2.774,.433),(2.978,.567),(2.983,.521),
                             (2.796,.406),(2.57,.314)],'Graphite',32)
    annulus((x,1.453,0),2,[(2.914,.562),(2.996,.58),(3.006,.527),(2.972,.529)],'Titanium')
    annulus((x,1.453,0),2,[(2.84,.487),(2.882,.517),(2.899,.482),(2.857,.45)],'Copper')
    for j in range(14):
        cs,sn=cos(pi*j/7),sin(pi*j/7)
        strut((x+.611*cs,1.453+.611*sn,1.80),(x+.513*cs,1.453+.513*sn,2.376),.017,'Copper' if j%2 else 'Titanium')
        strut((x+.386*cs,1.453+.386*sn,2.64),(x+.579*cs,1.453+.579*sn,2.951),.016,'Titanium')
    for j,angle in enumerate((.39,.815,1.34)):
        u,v=cos(angle)*s,sin(angle)
        c=x+u*.671;h=1.453+v*.671
        pipe([(c-u*.112,h-v*.112,-1.39),(c,h,-1.194),(c,h,1.706),
              (c-u*.1,h-v*.1,2.073)],.025 if j else .043,'Copper' if j==2 else 'Alloy')
        for z in (-1.093,-.487,.301,.962,1.52):
            cylinder((c,h,z),(c,h,z+.062),.053,'Titanium',n=8)
    motor_objects.update(set(collection.objects)-static)
    # Service panels and clearance lights.
    plate((s*.781,1.531,-2.625),(.356,.127,.138),'Graphite',.039)
    plate((s*.763,1.531,-2.69),(.248,.068,.038),'Frost',.009)
    static=set(collection.objects)
    for u in range(3):
        band(-1.686+u*.057,-1.652+u*.057,.524+.013*u,'Titanium')
    motor_objects.update(set(collection.objects)-static)
    for y in (1.,1.318,1.63,1.95):
        plate((s*.82,y,2.941),(.135,.125,.105),'Titanium',.014)
    plate((s*.916,1.421,2.875),(.074,.582,.139),'Burn',.017)
dump(True)



# Manufacturing previews and the in-world dry dock share real airframe
# geometry. Omit the two turbopump and engine assemblies before step five.
shell_base=collection
start('Pressure',(-6.,0.,-18.))
for source in shell_base.objects:
    if source in motor_objects:
        continue
    item=source.copy()
    item.location+=Vector(collection['offset'])-Vector(shell_base['offset'])
    collection.objects.link(item)
for s in (-1,1):
    for z in (-1.21,1.11):
        # Exposed saddles where the main pods bolt to the wing.
        annulus((s*1.71,1.453,z),2,[(-.067,.672),(.067,.672),(.067,.618),(-.067,.618)],'Titanium',24)
        plate((s*1.69,1.084,z),(.23,.18,.27),'Amber',.024)
    pipe([(s*1.09,1.624,.61),(s*1.58,1.431,.781),(s*1.59,1.421,.91)],.063,'Copper')
dump(True)

# The unfinished fuselage has nine frames, two longerons per side, diagonal
# bracing and cable trays. It occupies the same hard points as Tender.
start('Keel',(-14.,0.,-18.))
stations=[(-3.18,.331,.281),(-2.55,.969,.591),(-1.82,1.164,.697),(-1.09,1.324,.711),
          (-.39,1.37,.788),(.396,1.335,.812),(1.314,1.299,.773),(2.071,1.225,.75),(2.918,.869,.657)]
rows=[]
for i,(z,w,h) in enumerate(stations):
    row=[(w*x,1.386+h*y,z) for x,y in ((.75,1.),(1.,.44),(1.,-.44),(.75,-1.),(-.75,-1.),(-1.,-.44),(-1.,.44),(-.75,1.))]
    for j,point in enumerate(row):
        tube(point,row[j-1],.048,'Titanium' if i%3 else 'Amber',box=True)
    if rows:
        for j in (0,2,5,7):
            tube(row[j],rows[-1][j],.052,'Alloy',box=True)
        for j in (1,5):
            a,b=(j,j+1) if i%2 else (j+1,j)
            tube(row[a],rows[-1][b],.034,'Ceramic',box=True)
    rows.append(row)
plate((0.,.873,.066),(1.71,.116,4.514),'Graphite',.044)
for j in range(9):
    plate((0.,.964,j*.49-1.89),(1.521,.07,.432),'Titanium' if j%2 else 'Alloy',.028)
for s in (-1,1):
    for i in range(2):
        x=s*(.82+.131*i)
        pipe([(x,1.102,-1.714),(x,1.16,-.54),(x,1.16,1.92),(x*.71,1.102,2.42)],.035,'Copper' if i else 'Amber')
    for j in range(5):
        t=j*.25
        a=(s*1.084,.898,-1.722+3.969*t)
        b=(s*3.21,1.039,1.117+1.215*t)
        tube(a,b,.055,'Titanium' if j in (0,4) else 'Alloy',box=True)
        if j:
            tube(b,prev,.043,'Amber' if j==4 else 'Ceramic',box=True)
            tube(a,prev,.026,'Graphite',box=True)
        prev=b
    tube((s*2.737,1.026,2.22),(s*2.828,2.396,2.224),.06,'Titanium',box=True)
    tube((s*2.55,1.021,.973),(s*2.828,2.396,2.224),.056,'Ceramic',box=True)
    for z in (-1.64,1.35):
        plate((s*.946,.755,z),(.494,.223,.393),'Ceramic',.039)
        plate((s*.977,.796,z),(.514,.088,.355),'Amber')
        tube((s*1.032,.831,z),(s*1.879,.959,z+.441),.064,'Graphite',box=True)
dump(True)


# Reconnaissance quad. Rotor axes mirror Game/Quad.h exactly.
start('SurveyQuad',(7.,0.,-13.))
hull([(-.214,.013,.057,.036),(-.161,.014,.087,.059),(-.052,.019,.111,.074),
      (.095,.016,.102,.063),(.17,.026,.083,.043),(.192,.021,.066,.032)],'Ceramic')
hull([(-.198,-.013,.067,.027),(-.096,-.026,.109,.038),(.124,-.024,.098,.043),(.193,-.003,.079,.026)],'Graphite')
plate((0.,.077,.045),(.141,.058,.228),'Alloy',.014)
plate((0.,.11,.051),(.133,.021,.212),'Porcelain',.007)
plate((0.,.12,.063),(.117,.003,.023),'Amber')
for i in range(6):
    plate((0.,.12,.012-i*.011),(.071,.004,.004),'Graphite')
for s in (-1,1):
    x=s*.326
    plate((s*.057,.023,-.187),(.05,.029,.054),'Hatch',.006)
    cylinder((s*.057,.023,-.211),(s*.057,.023,-.218),.011,'Sea',n=16)
    plate((s*.091,.046,.035),(.013,.025,.147),'Amber',.004)
    for k in (-1,1):
        z=k*.246
        cylinder((s*.062,.012,k*.061),(x,.036,z),.021,'Graphite',.018,12)
        cylinder((s*.091,.014,k*.084),(s*.142,.018,k*.113),.026,'Titanium',.023,12)
        cylinder((s*.246,.027,k*.189),(s*.269,.029,k*.207),.020,'Amber' if k<0 else 'Ceramic',n=12)
        strut((s*.121,.034,k*.072),(x,.053,z),.004,'Copper')
        cylinder((x,-.009,z),(x,.027,z),.023,'Alloy',.036,16)
        cylinder((x,.027,z),(x,.061,z),.036,'Graphite',n=16)
        cylinder((x,.034,z),(x,.044,z),.037,'Copper',n=16)
        cylinder((x,.061,z),(x,.068,z),.035,'Titanium',.024,16)
        cylinder((x,.066,z),(x,.083,z),.014,'Graphite',n=12)
        cylinder((x,-.018,z),(x,-.008,z),.018,'Burn' if k>0 else 'Lumen',n=12)
        tube((s*.077,-.034,k*.108),(s*.132,-.145,k*.086),.008,'Alloy',n=9)
    cylinder((s*.132,-.143,-.169),(s*.132,-.143,.154),.009,'Graphite',n=10)
    plate((s*.091,-.073,-.156),(.016,.079,.037),'Alloy',.004)
    cylinder((s*.062,-.088,-.156),(s*.106,-.088,-.156),.022,'Titanium',n=12)
    tube((s*.043,.051,.158),(s*.066,.153,.213),.0046,'Graphite',n=6)
plate((0.,-.081,-.153),(.137,.097,.104),'Titanium',.016)
cylinder((0.,-.083,-.201),(0.,-.083,-.228),.044,'Graphite',n=20)
cylinder((0.,-.083,-.227),(0.,-.083,-.233),.036,'Lumen',n=20)
cylinder((0.,-.083,-.232),(0.,-.083,-.234),.032,'Glass',n=20)
cylinder((0.,-.083,-.234),(0.,-.083,-.235),.021,'Solar',n=16)
dump(True)
start('SurveyRotor',(7.,0.,-14.))
cylinder((0.,-.01,0.),(0.,.01,0.),.019,'Titanium',.011,16)
for s in (-1,1):
    def blade(r,w,c,k=0.):
        return [(s*r,k+.002,s*(c-w)),(s*r,k+.006,s*(c+w)),(s*r,k+.002,s*(c+w)),(s*r,k-.001,s*(c-w))]
    shell([blade(.009,.008,0.),blade(.051,.019,.002),blade(.113,.017,.003),
           blade(.16,.013,.005),blade(.172,.012,.005)],'Graphite')
    shell([blade(.172,.012,.005),blade(.183,.011,.005),blade(.189,.007,.004)],'Amber')
dump(True)

# Autonomous utility crossover. The front and rear arches are cut into the
# station profiles, keeping tyre clearance with turned wheels.
from math import sqrt
start('CourierEV',(1,0,-8))
stations=[-2.249,-2.226,-2.142,-2.053,-1.87,-1.834]
for s in (-1,1):
    stations.extend([s*1.395+.421*cos(a*pi/16.) for a in range(17)])
    stations.extend([s*j for j in (.21,.462,.625,.941,1.887,2.054,2.15,2.237)])
stations=sorted(set(stations))
def extent(z):return .927-.28*max(0.,abs(z)-1.942)**.68
def skirt(z):
    dz=abs(abs(z)-1.395)
    return .191 if dz>.421 else .356+sqrt(max(0.,.421*.421-dz*dz))
def belt(z):return .937+.033*z-.091*max(0.,-z-1.581)
def siding(z):
    w=extent(z)
    lo=skirt(z)
    top=belt(z)
    section=[(0.,lo),(.82,lo),(.95,lo+.026),(.988,lo+.048),(1.,lo*.43+top*.57),
             (1.008,top-.036),(.98,top),(.894,top+.054),(.5,top+.084),(0.,top+.088)]
    return [(w*x,y,z) for x,y in outline(section)]
shell([siding(z) for z in stations],'Porcelain')
# Battery shield and lower air guides
plate((0.,.246,.041),(1.498,.16,3.806),'Rubber',.054)
plate((0.,.267,0.),(1.89,.166,1.924),'Graphite',.049)
canopy=[(-1.552,1.008,.704,.042),(-1.351,1.059,.796,.127),(-.62,1.229,.814,.329),
        (-.401,1.278,.82,.371),(-.12,1.292,.834,.405),(.578,1.319,.831,.386),(.974,1.299,.837,.372),
        (1.281,1.253,.836,.322),(1.634,1.201,.83,.229),(1.933,1.166,.764,.095)]
profile(canopy,'Glass',outline([(0.,-1.),(.91,-.99),(1.,-.814),(.989,-.327),(.911,.562),(.84,.784),(.758,.906),(.38,.984),(0.,1.)]))
profile([(-.608,1.566,.568,.016),(-.363,1.632,.626,.025),(-.03,1.68,.611,.023),
         (.598,1.69,.612,.024),(.964,1.651,.632,.026),(1.249,1.553,.619,.029)],'Graphite',lifting)
for s in (-1,1):
    # One continuous strip follows the cantrail. Visible door frames are
    # structural geometry even when the vehicle is stationary.
    rail=[(s*.789,1.033,-1.46),(s*.758,1.206,-1.084),(s*.682,1.501,-.593),
          (s*.664,1.612,-.343),(s*.665,1.658,-.054),(s*.669,1.67,.548),
          (s*.689,1.632,.924),(s*.697,1.553,1.274),(s*.738,1.378,1.693),(s*.788,1.099,1.998)]
    pipe(rail,.037,'Porcelain')
    pipe([(p[0]+s*.016,p[1]-.046,p[2]) for p in rail],.021,'Alloy')
    sheet([(s*.823,1.057,.131),(s*.699,1.635,.173),(s*.722,1.619,.299),(s*.834,1.067,.232)],(s*.033,0.,0.),'Hatch')
    sheet([(s*.831,1.048,1.257),(s*.686,1.617,.989),(s*.703,1.573,1.182),
           (s*.834,1.082,1.685)],(s*.046,0.,0.),'Ceramic')
    pipe([(s*.811,.987,-1.456),(s*.863,1.019,-.749),(s*.865,1.057,.21),
          (s*.879,1.104,1.221),(s*.801,1.124,1.932)],.027,'Titanium')
    # Doors, camera pods, marker lights and sills.
    plate((s*.935,.314,-.02),(.073,.162,1.807),'Graphite',.029)
    plate((s*.967,.362,-.023),(.017,.029,1.75),'Copper',.006)
    for z in (-.821,.209,.882):
        pipe([(s*.931,.39,z-.032),(s*.938,.693,z),(s*.943,belt(z)-.036,z+.044)],.006,'Graphite')
    for z in (.028,.875):
        plate((s*.936,.803,z),(.026,.048,.182),'Alloy',.009)
        plate((s*.951,.809,z),(.018,.029,.135),'Ceramic',.006)
    tube((s*.842,1.023,-.782),(s*.993,1.133,-.74),.032,'Graphite',box=True)
    plate((s*1.016,1.14,-.731),(.133,.091,.183),'Porcelain',.031)
    plate((s*1.021,1.136,-.633),(.123,.069,.018),'Hatch',.009)
    for z in (-1.395,1.395):
        rings=[]
        for j in range(25):
            a=(-.164+j*1.328/24.)*pi
            rings.append([(s*x,.356+r*sin(a),z+r*cos(a)) for x,r in ((.889,.373),(.962,.377),(.965,.408),(.929,.431),(.877,.423))])
        shell(rings,'Graphite')
        plate((s*.911,.343,z+.422),(.109,.253,.059),'Rubber',.021)
        cylinder((s*.573,.351,z),(s*.749,.351,z),.262,'Hatch',n=20)
    plate((s*.636,.693,-2.194),(.418,.136,.131),'Graphite',.041)
    plate((s*.647,.701,-2.264),(.311,.058,.034),'Frost',.012)
    for j in range(3):
        plate((s*(.52+.069*j),.703,-2.287),(.052,.042,.016),'Lumen',.003)
    plate((s*.657,.498,-2.185),(.226,.168,.148),'Rubber',.027)
    for j in range(3):
        plate((s*.657,.446+.048*j,-2.259),(.189,.017,.019),'Titanium')
    plate((s*.666,.854,2.197),(.459,.137,.146),'Graphite',.047)
    plate((s*.675,.879,2.271),(.336,.061,.019),'Burn',.008)
    plate((s*.701,.431,2.207),(.245,.082,.096),'Rubber',.028)
    plate((s*.618,.316,2.226),(.117,.056,.074),'Burn',.019)
plate((0.,.342,-2.183),(1.671,.181,.169),'Graphite',.064)
plate((0.,.462,-2.25),(.98,.213,.119),'Rubber',.034)
for i in range(8):
    plate((0.,.371+i*.024,-2.311),(.888,.015,.019),'Alloy')
plate((0.,.697,-2.254),(1.138,.111,.073),'Graphite',.026)
plate((0.,.704,-2.292),(.869,.034,.014),'Frost')
plate((0.,.479,2.236),(1.496,.249,.104),'Graphite',.051)
plate((0.,.537,2.295),(.466,.124,.042),'Hatch',.011)
plate((0.,.876,2.241),(1.438,.152,.099),'Graphite',.029)
plate((0.,.892,2.294),(1.219,.046,.014),'Burn')
plate((0.,1.117,1.998),(1.569,.072,.278),'Porcelain',.029)
plate((0.,1.151,2.032),(1.381,.022,.142),'Titanium',.009)
# Forward camera and roof lidar.
plate((0.,1.713,.321),(.406,.082,.392),'Rubber',.034)
cylinder((0.,1.729,.305),(0.,1.822,.305),.154,'Titanium',.134)
cylinder((0.,1.746,.305),(0.,1.797,.305),.153,'Hatch')
cylinder((0.,1.823,.305),(0.,1.842,.305),.108,'Frost')
dump(True)
start('RoadWheel',(3.,0,-8))
annulus((0.,0.,0.),0,[(-.119,.226),(-.122,.296),(-.094,.334),(-.064,.344),(.064,.344),(.094,.334),(.121,.296),(.117,.226)],'Rubber',36)
cylinder((-.085,0.,0.),(.085,0.,0.),.226,'Graphite',n=28)
for s in (-1,1):
    annulus((0.,0.,0.),0,[(s*.08,.216),(s*.123,.227),(s*.127,.218),(s*.094,.201)],'Titanium',32)
    cylinder((s*.089,0,0),(s*.135,0.,0.),.061,'Alloy',n=16)
    cylinder((s*.129,0,0),(s*.138,0.,0.),.035,'Copper',n=12)
    for j in range(10):
        a=j*pi/5.
        sheet([(s*.115,r*sin(a+u),r*cos(a+u)) for u,r in ((-.14,.041),(.018,.211),(.19,.218),(.155,.054))],(s*.009,0.,0.),'Ceramic')
dump(True)

# The two interchangeable airframes share fixed engine centres and cargo
# anchors. Far variants keep the planform but omit lamps, joints and ducts.
def twin(s, y, detailed, freighter=False):
    x = 1.71*s
    def band(z,end,r,mat,r2=None):
        cylinder((x,y,z),(x,y,end),r,mat,r2,24 if detailed else 9)
    a = -2.34 if freighter else -.818
    band(a-.17,a+.38,.343,'Graphite',.566)
    band(a+.37,2.09,.564,'Titanium' if freighter else 'Porcelain')
    band(2.074,2.625,.572,'Graphite',.332)
    if detailed:
        for i in range(4):
            z=a+.42+i*(1.62-a)/4
            band(z,z+.064,.578,'Amber' if i in (0,3) else 'Graphite')
            band(z+.084,z+.106,.575,'Porcelain')
        for j in range(6):
            z=2.135+j*.061
            band(z,z+.029,.561-.021*j,'Titanium')
        annulus((x,y,0.),2,[(2.54,.332),(2.72,.427),(2.961,.561),(2.966,.506),(2.71,.373),(2.54,.302)],'Alloy')
        annulus((x,y,0.),2,[(2.87,.535),(2.963,.578),(2.973,.509),(2.906,.512)],'Copper')
        for j in range(13):
            cs=cos(2*pi*j/13);sn=sin(2*pi*j/13)
            strut((x+.531*cs,y+.531*sn,2.16),(x+.379*cs,y+.379*sn,2.51),.024,'Alloy' if j%2 else 'Copper')
            strut((x+.345*cs,y+.345*sn,2.576),(x+.551*cs,y+.551*sn,2.926),.017,'Titanium')
        for j in (.52,1.11,2.18):
            side=cos(j)*s;up=sin(j)
            pipe([(x+.5*side,y+.5*up,a+.42),(x+.617*side,y+.617*up,a+.63),
                  (x+.617*side,y+.617*up,1.882),(x+.5*side,y+.51*up,2.126)],.029,'Copper' if j<1.1 else 'Alloy')
    else:
        band(2.59,2.97,.341,'Graphite',.561)

def kestrel(detailed):
    start('Kestrel' if detailed else 'KestrelFar', (6. if detailed else 6., 0, -8. if detailed else 1.))
    # Soot-dark re-entry surface under a continuous swept lifting body.
    sect = lifting if detailed else outline([(0,-1.),(.96,-.61),(1,.36),(.47,.96),(0,1)])
    profile([(-4.17,1.055,.091,.07),(-3.871,1.073,.352,.236),(-3.047,1.124,.692,.377),
            (-1.84,1.163,1.045,.536),(-.766,1.216,1.218,.746),(.361,1.243,1.229,.786),
            (2.183,1.304,.989,.622),(2.798,1.287,.86,.481)],'Porcelain',sect)
    profile([(-4.17,1.032,.102,.063),(-3.67,.978,.461,.193),(-1.95,.905,1.011,.327),
            (-.746,.824,1.212,.4),(.719,.824,1.231,.425),(2.781,1.092,.889,.391)],'Graphite',sect)
    canopy=[(-3.031,1.474,.398,.122),(-2.324,1.657,.652,.361),(-1.409,1.832,.791,.706),
            (-.992,1.854,.812,.745),(-.371,1.9,.723,.61),(.456,1.82,.671,.309)]
    profile(canopy,'Glass',windshield if detailed else sect)
    profile([(-1.218,2.554,.342,.048),(-.891,2.574,.515,.071),(-.454,2.506,.622,.107),
             (.478,2.076,.664,.17),(1.82,1.81,.56,.19)],'Ceramic',sect)
    if detailed:
        pipe([(0,1.593,-3.044),(0,2.081,-2.32),(0,2.562,-1.409),(0,2.628,-1.)],.034,'Alloy')
        plate((0,1.894,1.45),(1.186,.201,1.887),'Graphite',.061)
        for j in range(13):
            plate((0,1.996,.654+.125*j),(1.048,.061,.088),'Titanium',tilt=.34)
        annulus((0,1.274,2.82),2,[(-.048,.398),(.043,.422),(.091,.341),(-.006,.331)],'Titanium')
        cylinder((0,1.274,2.77),(0,1.274,2.84),.329,'Graphite')
    for s in (-1,1):
        twin(s,1.435,detailed)
        # Delta planform, two separately insulated elevons and canted tails.
        def wing(samples,depth,c):sheet([(s*x,y,z) for x,y,z in samples],(0.,-depth,0.),c)
        wing([(.688,1.071,-3.01),(1.687,1.138,-1.353),(3.814,1.28,1.586),
              (3.822,1.28,2.273),(2.18,1.236,1.786),(.741,1.233,2.077)],.21,'Graphite')
        wing([(.686,1.133,-2.832),(1.619,1.192,-1.388),(3.767,1.323,1.649),
              (3.765,1.323,1.99),(2.18,1.302,1.499),(.741,1.276,1.981)],.081,'Ceramic')
        sheet([(s*2.103,1.258,.399),(s*2.817,2.701,2.205),(s*2.811,2.751,2.69),
               (s*2.122,1.273,2.364)],(s*.093,0.,0.),'Alloy')
        if detailed:
            for offset,c in ((0.,'Amber'),(.071,'Titanium')):
                pipe([(s*(.732+offset),1.174,-2.75),(s*(1.677+offset),1.222,-1.323),
                      (s*(3.735+offset),1.318,1.584)],.037,c)
            wing([(2.246,1.306,1.569),(3.644,1.338,1.992),(3.651,1.337,2.193),(2.252,1.307,1.761)],.047,'Porcelain')
            wing([(2.301,1.337,-.356),(2.454,1.343,-.141),(2.455,1.343,1.542),(2.298,1.337,1.486)],.107,'Amber')
            sheet([(s*2.755,2.514,2.062),(s*2.848,2.716,2.203),(s*2.852,2.763,2.689),
                   (s*2.748,2.512,2.636)],(s*.062,0,0),'Amber')
            plate((s*3.803,1.212,1.96),(.073,.118,.591),'Sea' if s>0 else 'Burn',.021)
            pipe([(s*.36,1.539,-3.006),(s*.601,1.841,-2.317),(s*.624,2.254,-1.409),
                  (s*.451,2.533,-.992)],.036,'Alloy')
            pipe([(s*.762,1.671,-1.619),(s*.806,1.985,-1.41),(s*.68,2.356,-1.318),
                  (s*.548,2.52,-1.213)],.047,'Ceramic')
            strut((s*.389,1.518,-3.008),(s*.892,1.645,-1.014),.047,'Titanium')
            for j in range(3):
                plate((s*.38,1.042,-3.699+j*.059),(.103,.049,.039),'Lumen')
    dump(detailed)

def freighter(detailed):
    start('Foundry' if detailed else 'FoundryFar', (15.,0.,-8. if detailed else 1.))
    def slab(p,size,c,edge=.058):
        plate(p,size,c,edge if detailed else 0)
    # A blunt tug with two pressure decks and a lower armoured keel.
    sect=outline([(0,-1.),(.707,-.96),(.937,-.768),(1.,-.468),(1.,.529),(.866,.869),(.649,.988),(0,1)])
    profile([(-4.83,1.086,.398,.223),(-4.572,1.194,.892,.557),(-4.31,1.293,1.143,.792),
             (-3.638,1.322,1.312,.971),(-2.452,1.334,1.372,.996),(-2.078,1.421,1.222,.852)],'Ceramic',sect,smooth=False)
    profile([(-4.744,1.538,.397,.182),(-4.389,1.856,.895,.484),(-3.646,2.157,1.149,.825),
             (-2.841,2.211,1.177,.834),(-2.467,2.125,1.144,.774)],'Glass',sect,smooth=False)
    profile([(-3.924,2.792,.707,.043),(-3.648,2.931,1.037,.125),(-2.853,3.026,1.141,.143),
            (-2.414,2.958,1.121,.169),(-2.241,2.674,1.026,.288)],'Porcelain',sect,smooth=False)
    slab((0.,1.061,.307),(2.477,1.467,5.039),'Graphite',.168)
    slab((0.,1.718,-2.309),(2.87,2.316,.407),'Amber',.116)
    slab((0.,1.493,2.528),(2.632,2.114,.615),'Alloy',.086)
    slab((0.,1.533,2.841),(1.876,1.861,.131),'Ceramic',.041)
    if detailed:
        pipe([(0,1.754,-4.735),(0,2.366,-4.414),(0,3.021,-3.654)],.054,'Titanium')
        cylinder((0,1.419,2.871),(0,1.419,2.939),.772,'Graphite')
        annulus((0,1.419,2.941),2,[(-.076,.791),(.014,.792),(.037,.717),(-.051,.692)],'Titanium')
        cylinder((0,1.419,2.917),(0,1.419,2.944),.642,'Alloy')
        slab((0,1.419,2.952),(.762,.214,.029),'Amber',.012)
        slab((0.,1.688,-4.747),(1.471,.167,.152),'Graphite')
        for z in (-2.967,-2.68):
            slab((0.,3.177,z),(1.33,.082,.102),'Titanium',.02)
    for j in range(3):
        z=-1.408+1.435*j
        slab((0.,2.113,z),(2.354,1.529,1.309),'Amber' if j==1 else 'Ceramic',.092)
        slab((0.,2.882,z),(2.004,.061,1.135),'Alloy',.025)
        if detailed:
            for i in range(7):slab((0.,2.925,z-.45+.151*i),(1.878,.039,.102),'Titanium' if i%2 else 'Solar',.011)
    for s in (-1,1):
        twin(s,1.429,detailed,True)
        # Side trusses carry separate outrigger tool packs.
        slab((s*1.244,2.788,.289),(.152,.208,4.836),'Graphite')
        slab((s*2.324,1.243,-.158),(1.198,.311,3.781),'Alloy')
        slab((s*2.676,1.561,-.16),(.574,1.338,3.881),'Porcelain' if s>0 else 'Ceramic',.126)
        if detailed:
            pipe([(s*.658,1.687,-4.657),(s*.875,2.254,-4.424),(s*.852,2.914,-3.76)],.053,'Alloy')
            pipe([(s*1.132,1.834,-3.846),(s*1.202,2.393,-3.656),(s*.98,2.943,-3.518)],.043,'Porcelain')
            slab((s*.563,1.702,-4.823),(.191,.091,.052),'Lumen',.011)
            for j in range(4):
                z=-2.077+j*1.436
                slab((s*1.216,2.177,z),(.178,1.451,.093),'Porcelain',.022)
                if j<3:
                    strut((s*1.31,1.796,z+.076),(s*1.31,2.752,z+1.326),.058,'Titanium')
                    strut((s*1.309,2.743,z+.067),(s*1.309,1.797,z+1.346),.048,'Alloy')
                    slab((s*2.956,1.681,z+.491),(.067,.636,1.034),'Graphite',.03)
                    for i in range(6):
                        slab((s*3.002,1.691,z+.101+i*.154),(.035,.539,.068),'Titanium',.014)
            for z in (-1.891,1.526):
                slab((s*2.711,2.209,z),(.469,.104,.157),'Amber')
                slab((s*2.654,1.374,z),(.723,.616,.131),'Alloy')
            pipe([(s*1.211,2.828,-1.693),(s*1.423,2.915,-1.52),(s*1.422,2.914,1.852),
                  (s*1.172,2.842,2.026)],.051,'Copper')
    dump(detailed)

for func in (kestrel,freighter):
    func(True)
    func(False)


# Undercarriage and the two optional thrust chambers remain independent
# objects at run time. All mounts share the same twin delivery manifold.
start('LandingGear',(-6.,0.,-8.))
for s in (-1,1):
    # Main gear pylons and hydraulic cylinders.
    for z in (-1.641,1.346):
        cylinder((s*.79,.719,z),(s*1.093,.154,z+.19),.104,'Alloy',.072,12)
        cylinder((s*.91,.574,z+.041),(s*1.104,.179,z+.166),.087,'Titanium',n=12)
        pipe([(s*1.257,.83,z+.021),(s*1.25,.412,z+.072),(s*1.116,.189,z+.192)],.046,'Graphite')
        cylinder((s*.951,.55,z-.407),(s*1.098,.107,z+.202),.036,'Titanium',n=8)
        plate((s*1.09,.08,z+.17),(.489,.159,.748),'Graphite',.062)
        plate((s*1.09,.162,z+.187),(.379,.071,.51),'Alloy',.029)
        for j in (-1,1):
            plate((s*1.089,.045,z+.17+j*.266),(.468,.085,.087),'Rubber',.027)
dump(True)

for economy in (False,True):
    start('LongArc' if economy else 'Flare', (-8. if economy else -10., 0., -14.))
    end=.928 if economy else .676
    radius=.699 if economy else .435
    cylinder((0.,0.,0.),(0.,0.,.292),.43,'Graphite',.386)
    cylinder((0.,0.,.202),(0.,0.,.248),.567,'Copper')
    cylinder((0.,0.,.254),(0.,0.,.298),.529,'Titanium')
    cylinder((0.,0.,.297),(0.,0.,.307),.318,'Hatch')
    wall=[(.274,.362),(.337,.38),(.41,.423),(.451 if economy else .476,.435 if economy else .422),
          (end-.059,radius-.017),(end,radius),(end,radius-.047),(end-.058,radius-.082),
          (.468,.323),(.329,.304),(.274,.294)]
    annulus((0.,0.,0.),2,wall,'Graphite',36)
    for z,r,mat in ((end-.052,radius-.009,'Titanium'),(end-.133,radius-.057,'Copper'),(.366,.406,'Alloy')):
        annulus((0.,0.,0.),2,[(z-.023,r-.016),(z-.023,r+.019),(z+.021,r+.031),(z+.022,r-.016)],mat,36)
    for j in range(24):
        d=2*pi*j/24
        x,y=cos(d),sin(d)
        strut((.396*x,.396*y,.331),((radius-.02)*x,(radius-.02)*y,end-.057),.013,'Titanium' if j%3 else 'Copper')
        if not economy and j%4==0:
            a=.524*x;b=.524*y
            cylinder((a,b,.251),(a,b,.48),.114,'Titanium',.096,n=16)
            annulus((a,b,0.),2,[(.475,.093),(.573,.134),(.589,.112),(.461,.074)],'Copper',16)
            cylinder((a,b,.48),(a,b,.487),.082,'Hatch',n=16)
            cylinder((a,b,.247),(a,b,.284),.116,'Burn',n=16)
    dump(True)

# Keep the harbour source beside this file, in the same editable scene.
import runpy
runpy.run_path(str(Path(__file__).with_name('port_models.py')),init_globals=globals())
runpy.run_path(str(Path(__file__).with_name('watercraft_model.py')),init_globals=globals())

with (out/'studio.mtl').open('w',encoding='ascii') as f:
    for name,code in palette.items():
        f.write('newmtl '+name+'\nKd %.6f %.6f %.6f\n'%tuple(int(code[j:j+2],16)/255 for j in (0,2,4)))
bpy.ops.wm.save_as_mainfile(filepath=str(out/'FlightLab.blend'),compress=True)
