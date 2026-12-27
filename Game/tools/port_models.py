"""Original harbour details. Executed by build_models.py with its geometry helpers.
All dimensions are game metres. Every collection bakes to one indexed draw.
"""
# Framed bifacial module with two tilt stands, string leads and junction box.
start('Helio',(2., 0., -15.))
slope=-.468
def polar(x,y,z):
    return x,.468+y*cos(slope)-z*sin(slope),y*sin(slope)+z*cos(slope)
plate(polar(0.,0.,0.), (2.1,.062,1.206),'Porcelain',.011,slope)
plate(polar(0.,.032,0.), (2.067,.019,1.17),'Rubber',.006,slope)
plate(polar(0.,.042,0.), (2.018,.008,1.104),'Cell',.003,slope)
for s in (-1,1):
    plate(polar(s*1.029,.046,0.),(.033,.032,1.188),'Ceramic',.003,slope)
    plate(polar(0.,.045,s*.582),(2.064,.033,.024),'Titanium',.003,slope)
    x=.748*s
    for z in (-.459,.459):
        p=polar(x,-.038,z)
        plate((x,.017,p[2]),(.216,.034,.17),'Alloy',.007)
        for sign in (-1,1):
            cylinder((x+.079*sign,.029,p[2]),(x+.079*sign,.046,p[2]),.013,'Titanium',n=6)
        tube((x,.034,p[2]),p,.027,'Titanium',box=True)
        cylinder((x-.064,p[1],p[2]),(x+.064,p[1],p[2]),.032,'Graphite',n=10)
        cylinder((x-.069,p[1],p[2]),(x+.069,p[1],p[2]),.017,'Amber',n=6)
    tube((x,.053,-.493),(x,.053,.477),.021,'Ceramic',box=True)
    tube((x,.046,-.27),polar(x,-.051,.44),.013,'Alloy',box=True)
    plate(polar(x,-.048,0.),(.045,.041,1.12),'Titanium',0.,slope)
    pipe([polar(s*.114,-.092,.24),(s*.225,.313,.19),(s*.277,.14,.157),
          (s*.46,.084,.216),(s*.74,.074,.253)],.013,'Graphite' if s<0 else 'Copper')
plate(polar(0.,-.076,.254),(.261,.103,.198),'Alloy',.012,slope)
plate(polar(.041,-.13,.254),(.125,.01,.084),'Amber',0.,slope)
dump(True)

# Detached electric transaxle. Concentric shells include a bevelled gear
# cover, half shafts, outboard CV boots, annular discs and wheel flanges.
start('EDrive',(2.,0.,-17.))
def spool(x1,x2,r,mat,r2=None,n=16,y=.234,z=0.):
    cylinder((x1,y,z),(x2,y,z),r,mat,r2,n)
spool(-.277,.244,.153,'Alloy',.177)
spool(-.243,.129,.199,'Titanium',n=24)
spool(-.237,.109,.202,'Graphite',n=24)
for j in range(18):
    a=2*pi*j/18
    spool(-.22,.085,.012,'Titanium',n=6,y=.234+.206*sin(a),z=.206*cos(a))
plate((.071,.364,.143),(.226,.164,.278),'Alloy',.033)
plate((.072,.452,.161),(.216,.023,.234),'Amber',.008)
for s in (-1,1):
    spool(.093*s,.257*s,.21,'Ceramic',.151,22)
    spool(.105*s,.129*s,.216,'Copper',n=22)
    spool(.25*s,.302*s,.148,'Alloy',.111)
    spool(.298*s,.806*s,.047,'Titanium',n=14)
    spool(.345*s,.386*s,.063,'Amber',n=14)
    for t,sign in ((.285,1.),(.772,-1.)):
        for i in range(4):
            x=s*(t+sign*i*.028)
            spool(x,x+sign*s*.028,.098-i*.008,'Rubber',.077-i*.008,12)
    spool(.781*s,.86*s,.116,'Alloy',.145)
    annulus((0.,.234,0.),0,
            [(s*.829,.113),(s*.829,.195),(s*.844,.195),(s*.844,.112)],'Titanium',24)
    plate((s*.835,.324,.151),(.106,.155,.083),'Burn',.022)
    spool(.847*s,.907*s,.124,'Ceramic',.103)
    spool(.902*s,.985*s,.057,'Graphite',.046,12)
    for i in range(6):
        a=i*pi/3.
        spool(.899*s,.932*s,.011,'Copper',n=6,y=.234+.076*sin(a),z=.076*cos(a))
    pipe([(.132*s,.365,.235),(.21*s,.371,.209),(.36*s,.344,.158),(.43*s,.275,.09)],.017,'Amber')
dump(True)

# Traction-motor maintenance skid. Stator ribs, coolant lines, drive
# coupling, control drawers, terminal block and isolators.
start('PowerUnit',(5.,0.,-16.))
plate((0.,.142,0.),(2.74,.284,2.54),'Graphite',.056)
plate((0.,.274,0.),(2.69,.086,2.474),'Ceramic',.019)
for s in (-1,1):
    x=1.146*s
    for z in (-.921,.921):
        cylinder((x,.24,z),(x,.387,z),.147,'Rubber',n=12)
    plate((x,.59,0.),(.285,.461,2.223),'Alloy',.056)
    for k in range(3):
        plate((1.294*s,.554,(k-1)*.636),(.039,.14,.486),'Amber')
cylinder((0.,1.29,-.649),(0.,1.29,1.074),.802,'Alloy',n=28)
for j in range(22):
    a=j*pi/11.
    x=.815*cos(a);y=1.29+.815*sin(a)
    tube((x,y,-.62),(x,y,.897),.051,'Titanium',box=True)
for z in (-.637,.218,.86):
    cylinder((0.,1.29,z),(0.,1.29,z+.073),.891,'Ceramic',n=28)
cylinder((0.,1.29,-.65),(0.,1.29,-.764),.77,'Titanium',.646,28)
cylinder((0.,1.29,-.767),(0.,1.29,-.794),.566,'Hatch',n=28)
annulus((0.,1.29,0.),2,[(-.824,.538),(-.824,.573),(-.776,.571),(-.776,.538)],'Copper',24)
cylinder((0.,1.29,-.791),(0.,1.29,-.961),.38,'Alloy',.26,22)
cylinder((0.,1.29,-.924),(0.,1.29,-1.26),.22,'Titanium',n=18)
cylinder((0.,1.29,-1.266),(0.,1.29,-1.267),.127,'Hatch',n=16)
for j in range(12):
    a=j*pi/6.
    x=.596*cos(a);y=1.29+.596*sin(a)
    cylinder((x,y,-.749),(x,y,-.8),.026,'Copper',n=6)
for s in (-1,1):
    plate((1.082*s,1.418,.21),(.522,1.29,1.547),'Porcelain',.073)
    plate((1.105*s,1.485,-.566),(.385,.947,.064),'Alloy',.016)
    for k in range(6):
        plate((1.11*s,1.153+k*.069,-.599),(.31,.028,.023),'Hatch')
    plate((1.11*s,1.803,-.6),(.322,.076,.021),'Lumen')
    for k,mat in enumerate(('Copper','Amber')):
        x=s*(1.16-k*.1)
        pipe([(x,2.,-.248),(x,2.167,-.244),(.93*s,2.28,-.244),(.45*s,2.28,-.244),(.234*s,2.09,-.244)],.043,mat)
    plate((1.35*s,1.471,.262),(.026,.884,1.099),'Ceramic',.012)
    plate((1.368*s,1.678,.25),(.013,.128,1.081),'Amber')
plate((0.,2.149,.321),(1.086,.37,.857),'Graphite',.059)
for k in range(5):
    plate(((k-2)*.17,2.33,.32),(.11,.06,.639),'Titanium')
dump(True)

# Pressurised logistics pallet with lifting sockets and a transverse shutter.
start('CargoPod',(9.5,0.,-19.))
cargo=[(-1.,-.70),(-.74,-1.),(.74,-1.),(1.,-.70),(1.,.66),(.66,1.),(-.66,1.),(-1.,.66)]
profile([(-3.64,1.235,1.44,1.06),(-3.43,1.235,1.54,1.145),
         (3.43,1.235,1.54,1.145),(3.64,1.235,1.44,1.06)],'Graphite',cargo,smooth=False)
for k in range(4):
    z=(k-1.5)*1.726
    profile([(z+d,1.235,1.581,1.176) for d in (-.825,.825)],
            'Ceramic' if k%2 else 'Porcelain',cargo,smooth=False)
    for s in (-1,1):
        plate((s*1.578,1.37,z),(.042,.979,1.416),'Titanium',.014)
        for i in range(-2,3):
            plate((s*1.59,1.389,z+i*.273),(.025,.882,.191),'Ceramic')
        plate((s*1.589,.688,z),(.03,.155,1.653),'Amber')
        plate((s*1.597,1.878,z-.517),(.011,.091,.371),'Hatch')
        plate((s*1.598,1.878,z-.374),(.016,.05,.026),'Lumen')
    plate((0.,2.418,z),(1.83,.027,1.435),'Alloy')
    for s in (-1,1):
        plate((s*.45,2.443,z),(.774,.033,1.402),'Titanium')
for s in (-1,1):
    profile([(s*z,1.235,w,h) for z,w,h in ((3.336,1.585,1.166),(3.426,1.605,1.242),
        (3.645,1.605,1.242),(3.716,1.49,1.121))],'Alloy',cargo,smooth=False)
    plate((0.,1.211,s*3.716),(2.248,1.897,.06),'Rubber',.015)
    for i in range(11):
        plate((0.,.386+i*.152,s*3.744),(1.914,.141,.022),'Titanium')
    plate((0.,2.098,s*3.751),(1.207,.032,.016),'Frost')
    for t in (-1,1):
        plate((s*1.169,.091,t*2.382),(.372,.182,1.158),'Graphite',.042)
        plate((s*1.011,1.227,t*3.746),(.087,1.762,.034),'Amber')
        for z in (-2.54,-.88,.88,2.54):
            plate((s*1.485,.429,z),(.186,.18,.283),'Alloy',.026)
            cylinder((s*1.548,.44,z),(s*1.6,.44,z),.053,'Graphite',n=8)
dump(True)

# Driverless delivery pod and flatbed share a wheelbase and fender set.
def postal(cargo_bed):
    start('Carrier' if cargo_bed else 'ParcelVan',(-1.1 if cargo_bed else -4.,0.,-24.))
    plate((0.,.342,0.),(1.603,.321,4.41),'Hatch',.086)
    rings = [-2.37,-2.32,-2.15,-1.898,-1.834,-.966,-.73,.73,.966,1.834,1.898,2.12,2.32,2.36]
    for f in (-1,1):
        rings.extend(f*1.395+.411*cos(k*pi/10) for k in range(11))
    def flank(z):
        w=.962-max(0.,abs(z)-2.12)**2*2.21
        top=1.031-.093*max(0.,-z-1.4)
        h=skirt(z)
        return [(x*w,y,z) for x,y in outline([(0.,h),(.92,h),(.989,h+.036),
                (1.,top-.08),(.935,top),(0.,top+.043)])]
    shell([flank(z) for z in sorted(rings)],'Porcelain')
    profile([(-2.146,1.008,.79,.094),(-1.746,1.218,.874,.306),(-1.276,1.336,.849,.417),
        (-.574,1.331,.853,.428),(-.533,1.324,.763,.319)],'Canopy',cargo)
    plate((0.,1.779,-.967),(1.46,.098,.857),'Ceramic',.045)
    cylinder((0.,1.787,-.974),(0.,1.889,-.974),.151,'Alloy',.136,n=12)
    cylinder((0.,1.848,-.974),(0.,1.876,-.974),.148,'Hatch',n=12)
    if cargo_bed:
        plate((0.,1.03,.889),(1.937,.115,2.706),'Alloy',.036)
        for j in range(7):
            plate(((j-3)*.242,1.096,.889),(.146,.029,2.609),'Titanium')
        for s in (-1,1):
            plate((s*.896,1.264,.913),(.083,.338,2.627),'Ceramic',.027)
            plate((s*.939,1.324,.91),(.015,.082,2.619),'Amber')
        plate((0.,1.261,2.19),(1.743,.342,.064),'Porcelain',.014)
    else:
        plate((0.,1.599,.889),(1.951,1.456,2.934),'Ceramic',.149)
        for s in (-1,1):
            plate((s*.977,1.565,.91),(.018,1.241,2.499),'Porcelain')
            plate((s*.988,1.19,.909),(.012,.228,2.486),'Sea')
            plate((s*.991,1.25,.908),(.012,.058,2.486),'Frost')
            plate((s*.993,1.57,.017),(.012,.285,.045),'Graphite')
            plate((s*.428,1.544,2.35),(.804,1.222,.034),'Porcelain',.013)
            plate((s*.33,1.987,2.369),(.48,.052,.012),'Alloy')
            plate((s*.118,1.311,2.375),(.082,.159,.019),'Graphite')
    for s in (-1,1):
        plate((s*.887,.464,-.06),(.119,.138,1.935),'Titanium',.027)
        plate((s*.944,.682,-.368),(.075,.327,.976),'Alloy',.029)
        plate((s*.982,.692,-.368),(.02,.081,.746),'Amber')
        plate((s*.886,1.055,-1.447),(.087,.077,1.302),'Porcelain')
        tube((s*.878,1.074,-1.623),(s*.817,1.71,-1.224),.033,'Alloy',box=True)
        for z in (-1.395,1.395):
            # Open arch trim. Wheel instances rotate separately in game.
            for k in range(7):
                a=k*pi/7
                tube((s*.957,.348+.396*sin(a),z+.396*cos(a)),
                     (s*.957,.348+.396*sin(a+pi/7),z+.396*cos(a+pi/7)),.043,'Graphite',box=True)
    plate((0.,.692,-2.337),(1.565,.126,.068),'Rubber',.027)
    plate((0.,.469,-2.315),(1.258,.147,.092),'Graphite',.03)
    plate((0.,.712,2.304),(1.601,.201,.147),'Hatch',.033)
    plate((0.,.409,2.229),(1.617,.133,.18),'Alloy',.03)
    plate((0.,.698,2.38),(.376,.121,.014),'Amber')
    dump(True)
postal(False)
postal(True)


# A ten-metre electric passenger shuttle. Nominal waterline y=0.
# Two separate wave-piercing hulls, open boarding deck, rescue ladder and
# handrails. Coordinates are shared with the deck contacts in Marine.cpp.
start('Shuttle',(16.,0.,-24.))
chines=((-1.,.48),(-1.,.03),(-.76,-.61),(-.316,-.959),(0.,-1.),
        (.316,-.959),(.76,-.61),(1.,.03),(1.,.48),(.88,1.),(-.88,1.))
for s in (-1,1):
    x=s*1.55
    def lines(sec,mat):
        shell([[(x+u*w,y+r*v,z) for u,v in chines] for z,w,y,r in sec],mat,False)
    lines([(-5.26,.018,.285,.396),(-4.61,.254,.077,.578),
           (-3.25,.462,-.06,.676),(-1.47,.528,-.085,.684),
           (1.16,.535,-.084,.664),(3.56,.508,-.019,.63),(4.94,.455,.066,.517)],'Porcelain')
    lines([(-5.17,.055,.31,.061),(-4.58,.288,.228,.077),
           (-3.18,.472,.187,.077),(-1.44,.564,.184,.077),
           (1.21,.565,.184,.077),(3.56,.538,.184,.077),(4.947,.467,.189,.077)],'Sea')
    pipe([(x+s*.105,.479,-4.96),(x+s*.497,.421,-3.6),(x+s*.569,.428,3.38),
          (x+s*.461,.428,4.916)],.081,'Rubber')
    cylinder((x,-.333,3.843),(x,-.332,4.87),.274,'Alloy',.184,12)
    annulus((x,-.335,0),2,[(4.81,.224),(5.025,.247),(5.027,.184),(4.795,.121)],'Titanium',14)
    cylinder((x,-.337,4.887),(x,-.337,4.96),.097,'Graphite',n=8)
    plate((s*1.724,.66,-.326),(.476,.12,8.421),'Ceramic',.055)
    plate((s*1.962,.564,.125),(.141,.115,7.813),'Graphite',.03)
    # Rail, bollards, fenders.
    for a,b in ((-3.751,-2.723),(1.498,4.384)):
        for z in (a,(a+b)*.5,b):
            cylinder((s*1.946,.718,z),(s*1.946,1.536,z),.027,'Titanium',n=6)
        for y in (1.098,1.54):
            strut((s*1.946,y,a),(s*1.946,y,b),.029,'Porcelain')
    for z in (-3.56,3.82):
        cylinder((s*1.766,.719,z),(s*1.766,.828,z),.057,'Titanium',n=6)
        strut((s*1.766,.831,z-.134),(s*1.766,.831,z+.134),.034,'Titanium')
        cylinder((s*2.079,.231,z),(s*2.079,.797,z),.109,'Graphite',n=9)
        cylinder((s*2.081,.54,z),(s*2.081,.599,z),.112,'Amber',n=9)
        strut((s*1.946,1.539,z),(s*2.079,.769,z),.016,'Alloy')
    plate((s*1.35,.68,4.51),(1.13,.09,.699),'Ceramic',.041)
    # A line of soft orange aft seating, a rated 2.8 m opening at the stern.
    plate((s*1.612,.877,2.86),(.37,.316,2.044),'Titanium',.049)
    plate((s*1.58,1.089,2.86),(.475,.172,2.122),'Amber',.052)
    plate((s*1.852,1.268,2.86),(.097,.514,2.104),'Sea',.048)
    strut((s*.504,.791,4.279),(s*.504,.791,4.908),.038,'Titanium')
    strut((s*.504,.791,4.905),(s*.504,-.462,5.103),.041,'Titanium')
    plate((s*.572,.735,4.258),(.086,.031,.571),'Amber')
plate((0.,.549,0.),(3.937,.342,9.561),'Porcelain',.123)
plate((0.,.717,2.966),(3.76,.025,3.195),'Alloy')
for j in range(12):
    plate((0.,.736,1.501+j*.259),(3.42,.012,.215),'Titanium')
for j in range(4):
    strut((-.522,.453-.255*j,4.967+.038*j),(.522,.453-.255*j,4.967+.038*j),.041,'Hatch')
plate((0.,.727,4.48),(1.132,.026,.12),'Amber')
# Section loft around full-height windows and silver pillars.
def chamfer(x,front,aft,y,corner=.256):
    return [(x-corner,y,front),(x,y,front+corner),(x,y,aft-corner),(x-corner,y,aft),
            (-x+corner,y,aft),(-x,y,aft-corner),(-x,y,front+corner),(-x+corner,y,front)]
shell([chamfer(1.642,-3.311,1.461,.716),chamfer(1.688,-3.207,1.504,1.318)],'Porcelain',False)
shell([chamfer(1.68,-3.228,1.497,1.213),chamfer(1.709,-3.218,1.511,1.371)],'Sea',False)
low=chamfer(1.702,-3.181,1.511,1.362)
high=chamfer(1.426,-2.454,1.359,2.768)
shell([low,high],'Canopy',False)
for a,b in zip(low,high):
    tube(a,b,.043,'Ceramic',box=True)
for s in (-1,1):
    for z in (-2.136,-1.189,-.248,.697):
        tube((s*1.699,1.349,z),(s*1.442,2.818,z+.228),.042,'Ceramic',box=True)
    plate((s*1.693,1.067,-.665),(.038,.117,4.12),'Amber')
    tube((s*.717,1.341,-3.193),(s*.678,2.771,-2.482),.041,'Graphite',box=True)
    plate((s*.899,1.07,-3.281),(.581,.161,.05),'Glass')
    plate((s*.525,1.574,1.497),(.088,1.754,.114),'Titanium')
    plate((s*.224,1.608,1.521),(.433,1.727,.083),'Graphite')
    plate((s*.224,1.908,1.572),(.362,.924,.02),'Glass')
    plate((s*.225,1.077,1.578),(.432,.177,.017),'Amber')
    annulus((s*1.085,1.692,0.),2,[(1.555,.333),(1.625,.379),(1.708,.312),
              (1.708,.248),(1.632,.211),(1.555,.259)],'Burn',18)
    for j in (-1,1):
        plate((s*1.085+j*.299,1.692,1.683),(.16,.084,.063),'Porcelain',.016)
    strut((s*1.801,.718,-3.75),(s*1.801,1.547,-3.75),.029,'Titanium')
    pipe([(s*1.945,1.54,-3.75),(s*1.69,1.49,-4.371),(0.,1.461,-4.416)],.037,'Titanium')
shell([chamfer(1.754,-2.806,1.578,2.747),chamfer(1.781,-2.84,1.598,2.872),
       chamfer(1.66,-2.72,1.467,2.967)],'Porcelain',False)
plate((0.,2.985,-.64),(2.864,.048,3.785),'Alloy',.015)
for u in range(5):
    for w in range(6):
        plate((.557*(u-2),3.016,.609*(w-2.5)-.643),(.522,.021,.577),'Solar')
# Low radar mast and dual optical units clear the guideway below its cables.
for s in (-1,1):
    tube((s*1.536,2.94,-2.28),(s*1.265,3.582,-2.16),.067,'Alloy',box=True)
    cylinder((s*1.538,2.891,-1.2),(s*1.538,3.091,-1.2),.081,'Graphite',n=8)
    plate((s*1.79,2.813,-.65),(.047,.056,3.74),'Sea')
plate((0.,3.573,-2.16),(2.614,.119,.263),'Ceramic',.047)
cylinder((0.,3.627,-2.16),(0.,3.729,-2.16),.182,'Graphite',n=12)
cylinder((0.,3.729,-2.16),(0.,3.911,-2.16),.355,'Porcelain',.303,16)
plate((.0,3.96,-2.16),(.91,.094,.16),'Alloy',.035)
plate((.0,3.384,-2.16),(.436,.292,.243),'Rubber',.059)
cylinder((0.,3.404,-2.245),(0.,3.402,-2.362),.101,'Glass',n=10)
dump(True)
