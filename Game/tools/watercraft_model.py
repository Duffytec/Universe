"""Editable twin water jet saddle, X starboard, -Z bow. Built in build_models.py."""
start('Manta', (20., 0., -16.))
# Molded twin sponsons. Centre of each hydrostatics column is 411 mm off-axis.
section = [(0.,-1.),(-.68,-.70),(-.96,-.29),(-1.,.40),(-.8,.79),(-.47,1.),
           (.51,1.),(.88,.77),(1.,.21),(.97,-.31),(.68,-.68)]
stations = [(-1.24,.052,.015,.037),(-1.164,.006,.047,.119),(-.993,-.073,.084,.18),
            (-.73,-.145,.112,.236),(-.34,-.186,.119,.289),(.37,-.206,.119,.274),
            (.863,-.205,.119,.269),(1.099,-.178,.115,.224),(1.136,-.118,.091,.161)]
for s in (-1,1):
    x=.411*s
    shell([[(x+i*w,y+j*h,z) for i,j in section] for z,y,w,h in stations],'Alloy')
    # Lateral chines follow the spray rail, with segmented deck bumpers.
    for y0, r, mat in ((-.241,.013,'Sea'),(-.135,.015,'Rubber')):
        pipe([(s*.45,.022,-1.138),(s*.504,y0+.115,-.85),(s*.515,y0,-.27),
              (s*.514,y0,.412),(s*.514,y0+.014,1.036)],r,mat)
    shell([[(x+i*(w+.002),y+h*.5+j*.073,z) for i,j in section]
           for z,y,w,h in stations[1:-1]],'Amber')
    shell([[(x+i*w,y+h*.75+j*.111,z) for i,j in section]
           for z,y,w,h in stations[1:]],'Porcelain')
    # Two recessed, ducted pumps and reversing buckets.
    annulus((x,-.299,0.),2,[(.95,.083),(1.045,.111),(1.168,.111),(1.213,.093),(1.211,.075),(1.,.056)],'Titanium',20)
    cylinder((x,-.299,.996),(x,-.299,1.137),.078,'Hatch',n=18)
    cylinder((x,-.299,1.109),(x,-.299,1.189),.027,'Copper',.012,10)
    for angle in range(6):
        t=angle*pi/3.
        strut((x,-.299,1.144),(x+.075*cos(t),-.299+.075*sin(t),1.162),.006,'Graphite')
    plate((x,-.136,1.175),(.197,.055,.132),'Alloy',.018,.224)
    plate((x,-.082,1.144),(.175,.041,.085),'Burn',.009)
    for j in (-1,1):
        plate((x+j*.09,-.222,1.146),(.021,.167,.048),'Ceramic',.007)
    # Foot wells, vibration isolators, cleats and textured anti-slip plates.
    plate((.351*s,.003,.23),(.326,.098,1.254),'Graphite',.045)
    plate((.347*s,.057,.259),(.218,.037,.903),'Rubber',.014)
    for j in range(12):
        plate((.35*s,.077,.635-j*.069),(.175,.009,.014),'Titanium' if j in (0,11) else 'Alloy')
    for z in (.968,-.89):
        pipe([(s*.4,.116,z-.079),(s*.4,.17,z-.055),(s*.4,.17,z+.055),(s*.4,.116,z+.079)],.014,'Alloy')
# The battery lies low between the runners. The carbon saddle is above it.
plate((0.,-.163,.139),(.688,.361,1.772),'Graphite',.086)
plate((0.,-.311,.076),(.585,.096,1.483),'Titanium',.03)
profile([(-1.26,.087,.042,.047),(-1.085,.064,.241,.099),(-.696,.049,.434,.132),
         (-.308,.044,.363,.141),(.34,.059,.239,.128),(.987,.024,.313,.099),
         (1.12,.0,.272,.073)],'Sea',section)
profile([(-1.217,.139,.062,.038),(-1.031,.159,.255,.044),(-.754,.198,.379,.058),
         (-.467,.218,.334,.091),(-.229,.186,.198,.065),(-.109,.132,.17,.069)],'Porcelain',section)
profile([(-.148,.139,.193,.116),(.176,.157,.181,.143),(.579,.154,.204,.153),
         (.812,.136,.188,.144),(.883,.117,.146,.071)],'Porcelain',section)
profile([(-.122,.254,.139,.071),(.101,.262,.17,.057),(.374,.268,.191,.078),
         (.673,.296,.181,.081),(.873,.249,.162,.089)],'Graphite',section)
for s in (-1,1):
    pipe([(.177*s,.223,-.037),(.2*s,.217,.47),(.186*s,.249,.762)],.011,'Amber')
    pipe([(.178*s,.197,.603),(.266*s,.251,.761),(.241*s,.203,.968)],.019,'Titanium')
    for j in range(5):
        plate((.249*s,.231,-.829+j*.046),(.074,.041,.019),'Hatch',.006)
    plate((s*.25,.139,-.965),(.109,.041,.046),'Lumen',.013)
    plate((s*.072,.204,-.973),(.07,.011,.121),'Amber',.003,-.134)
# Rear recovery step and grab hoop.
plate((0.,.021,1.095),(.683,.121,.318),'Ceramic',.047)
plate((0.,.083,1.106),(.539,.026,.24),'Graphite',.01)
pipe([(-.178,.061,1.141),(-.15,.18,1.212),(.15,.18,1.212),(.178,.061,1.141)],.019,'Titanium')
for x in (-.205,0.,.205):
    plate((x,.023,1.251),(.076,.022,.016),'Amber')
# Digital dash and independent grips.
cylinder((0.,.199,-.562),(0.,.425,-.261),.072,'Titanium',.043,16)
plate((0.,.339,-.466),(.373,.219,.125),'Graphite',.039,-.49)
plate((0.,.36,-.407),(.297,.132,.015),'Canopy',.006,-.49)
for i in range(9):
    x=(i-4)*.027
    plate((x,.355,-.391),(.012,.039,.009),'Lumen' if i<6 else 'Amber',.002,-.49)
for s in (-1,1):
    strut((0.,.397,-.296),(.234*s,.44,-.27),.022,'Graphite')
    cylinder((.224*s,.441,-.272),(.362*s,.441,-.26),.033,'Rubber',n=14)
    cylinder((.214*s,.441,-.272),(.245*s,.441,-.269),.037,'Amber',n=14)
    plate((s*.216,.443,-.279),(.076,.074,.075),'Alloy',.021)
    pipe([(.227*s,.421,-.31),(.31*s,.422,-.344),(.362*s,.431,-.338)],.009,'Titanium')
dump(True)
