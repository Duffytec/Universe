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
