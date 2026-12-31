#version 330 core
in vec2 uv;
out vec4 pixel;
uniform vec2 screen,centre,viewOrigin,flatCenter;
uniform float pane,scale,time,seaLevel,survey;
uniform vec2 localBlend,walkOrigin,biome;
uniform mat3 basis;
uniform int layer,site,systemId,selected;
uniform vec4 place[9];
uniform int bodyCount;
uniform vec3 hole,moonLight,noon,targetScreen,stellarData;
uniform sampler2D noiseMap,skyA,skyB,skyC,coast,earthRaster,elevation;
const float PI=3.14159265;
float saturate(float v){return clamp(v,0.,1.);}
vec2 sphereUV(vec3 d){return vec2(atan(d.z,d.x)*(.5/PI)+.5,asin(clamp(d.y,-1.,1.))/PI+.5);}
float fb(vec2 p){return textureLod(noiseMap,p,0.).g;}
#include "stellar.glsl"
#include "optics.glsl"
float hair(vec2 p){
    vec2 a=abs(fract(p-.5)-.5)/max(fwidth(p),vec2(.00001));
    return 1.-smoothstep(.1,.98,min(a.x,a.y));
}
float bar(vec2 p,vec2 b){vec2 k=abs(p)-b;return 1.-smoothstep(-.55,.55,max(k.x,k.y));}
uniform sampler2D earthDEM,lotMap;
uniform vec3 lotGrid;
uniform sampler2DArray regionalLand;
// xy is the offset between chart centre and page centre, z is sample
// spacing in metres, w is coverage. CPU pages are read-only between uploads.
uniform vec4 landPage[6];
float earthHeight(vec2 st){
    float value=textureLod(earthDEM,st,0.).r*255.-128.;
    return .75*value*abs(value);
}
vec3 reliefMap(vec2 uvw){
    vec3 terrain=texture(earthRaster,uvw).rgb;
    float m=texture(coast,uvw).r;
    vec3 earth=clamp((terrain-.32)*1.48,vec3(.16,.272,.174),vec3(.953,.942,.863));
    vec3 sea=mix(vec3(.017,.112,.174),vec3(.107,.398,.484),
        saturate((dot(terrain,vec3(.2,.46,.34))-.43)*2.47));
    if(layer==9)return mix(sea,earth,m)+vec3(.18,.33,.34)*m*(1.-m);
    // Signed relief north-first, unlike the planet albedo map.
    vec2 st=vec2(uvw.x,1.-uvw.y);
    vec2 px=1./vec2(textureSize(earthDEM,0));
    float h=earthHeight(st);
    float a=earthHeight(st-px*vec2(1,0))-earthHeight(st+px*vec2(1,0));
    float b=earthHeight(st-px*vec2(0,1))-earthHeight(st+px*vec2(0,1));
    float shade=.72+.56*dot(normalize(vec3(-a,-b,1300.)),normalize(vec3(1.,.8,1.)));
    vec3 land=mix(vec3(.172,.378,.312),vec3(.784,.713,.531),smoothstep(35.,2100.,h));
    land=mix(land,vec3(.88,.95,.98),smoothstep(3500.,5900.,h+3200.*smoothstep(.3,.48,abs(st.y-.5))));
    land=mix(land,earth,.28);
    sea=mix(vec3(.016,.066,.128),vec3(.027,.218,.312),smoothstep(-6025.,-102.,h));
    sea+=vec3(.048,.138,.141)*exp(-abs(h)*.004);
    float coastLine=exp(-abs(h)*.083);
    vec3 result=mix(sea,land,smoothstep(-2.,2.,h))*clamp(shade,.41,1.43);
    return result+coastLine*vec3(.099,.15,.095);
}
float tapLand(vec2 pos,int page) {
    return textureLod(regionalLand,vec3(pos,float(page)),0.).r;
}
// All samples refer to the same pixel footprint. Interpolate in metres
// before deriving coastline, slope tint, scale-dependent contour spacing.
vec4 regional(vec2 meter,out float coverage){
    vec3 sum=vec3(0);
    float remain=1.;
    for(int i=0;i<6;i++){
        vec4 page=landPage[i];
        if(page.w<=.0001)continue;
        vec2 t=(meter+page.xy)/page.z;
        float weight=page.w*(1.-smoothstep(94.,125.,max(abs(t.x),abs(t.y))));
        if(weight<=.0001)continue;
        vec2 uvw=(t+128.5)/257.;
        vec2 s=vec2(1./257.,0.);
        float h=tapLand(uvw,i);
        float east=tapLand(uvw-s.xy,i)-tapLand(uvw+s.xy,i);
        float south=tapLand(uvw-s.yx,i)-tapLand(uvw+s.yx,i);
        sum+=weight*remain*vec3(h,vec2(east,south)*(.5/page.z));
        remain*=1.-weight;
        if(remain<.001)break;
    }
    coverage=1.-remain;
    sum/=max(coverage,.00001);
    return vec4(sum.x,normalize(vec3(sum.y,1.,sum.z)));
}
vec3 twilight(vec3 color,vec3 unitGeo){
    float l=dot(unitGeo,noon);
    float zone=smoothstep(-.18,.18,l);
    return color*mix(vec3(.404,.529,.67),vec3(1.),zone)+vec3(.229,.139,.046)*exp(-abs(l)*74.);
}
// Same rotating polar orbit as Survey.h. Invert both passes directly
// instead of storing a per-pixel mask, so a partial survey loads instantly.
#include "survey.glsl"
vec3 chartedWorld(vec2 st,vec3 n,float dt,bool detail) {
    if(dt<0.){
        float wire=hair(st*vec2(20.,10.));
        vec3 dark=vec3(.016,.058,.10)+wire*vec3(.045,.105,.144);
        if(survey>=0.)dark+=vec3(.05,.331,.315)*exp(455.*dt);
        return dark;
    }
    float h=exoHeight(n);
    vec3 rgb=exoColor(site==2?12:10,h,n);
    float shade=clamp((dFdx(h)+dFdy(h))*min(25.,scale*.019),-.436,.411);
    if(detail)rgb*=1.-shade;
    if(detail && scale>1100.) {
        float density=smoothstep(1000.,6400.,scale);
        vec2 micro=vec2(n.x+n.y*.526,n.z-n.y*.393);
        float g=fb(micro*8.+.3*fb(micro*2.));
        float e=fb(micro*27.+g*.095);
        rgb+=density*.092*(e+g-1.);
        rgb+=.059*density*hair(vec2(.5,h*54.+e*.5+g));
    }
    if(survey<1.) rgb+=vec3(.2,.952,.874)*exp(-dt*450.)+vec3(.069,.204,.176)*exp(-dt*61.);
    return rgb;
}
vec3 globeLayer(vec2 p,vec3 field){
    float r=length(p);
    vec3 edge=site==2?vec3(.93,.418,.196):vec3(.125,.62,.974);
    if(r>1.)return field+edge*(.49*exp(-145.*(r-1.))+.093*exp(-12.*(r-1.)));
    float z=sqrt(max(0.,1.-r*r));
    vec3 local=vec3(p.x,-p.y,z);
    vec3 n=basis*local;
    vec2 st=sphereUV(n);
    vec3 rgb;
    if(site==0 || site==3)rgb=twilight(reliefMap(st),n);
    else rgb=chartedWorld(st,n,survey<1.?survey-passTime(st):1.,true);
    float grid=hair(st*vec2(24.,12.)*exp2(floor(max(0.,log2(scale/450.)))));
    float light=dot(local,normalize(vec3(-.49,.46,.82)));
    return rgb*(.57+.47*max(0.,light))+.117*grid+edge*.38*pow(1.-z,3.3);
}
// Close Earth survey. Each 8 m vegetation cell stores one real collider
// or shrub. Check only the four cells whose crowns can cover the pixel.
vec3 sitePlan(vec3 ground,vec2 point,vec4 terrain,float span,float metre,float land){
    vec4 page=landPage[0];
    vec2 cell=(point+page.xy)*.125;
    float weight=page.w*(1.-smoothstep(47.,62.,max(abs(cell.x),abs(cell.y))))*land;
    float t=weight*lotGrid.x*(1.-smoothstep(710.,1395.,span));
    vec2 field=cell+64.;
    float level=clamp(log2(max(1.,span/206.)),0.,3.);
    float interval=exp2(floor(level));
    vec2 iz=vec2(terrain.x/interval,.5);
    float lines=mix(hair(iz),hair(iz*.5),fract(level));
    float thick=mix(hair(iz*.2),hair(iz*.1),fract(level));
    if(t<.001)return ground;
    vec2 aligned=cell+mod(floor((walkOrigin-page.xy)*.125+.5),128.);
    float grain=fb(aligned*(1./128.));
    float detail=1.-smoothstep(.27,1.08,metre);
    float ink=textureLod(noiseMap,cell*.0625,clamp(log2(metre*3.),0.,3.)).r;
    vec3 crownNoise=textureLod(noiseMap,aligned*(3./128.),clamp(log2(metre),0.,3.)).rgb-.5;
    float breakup=detail*(.34*crownNoise.r+.39*(ink-.5)+.27*crownNoise.b);
    float snow=smoothstep(biome.x-18.,biome.x+45.,terrain.x);
    vec3 meadow=mix(vec3(.134,.244,.213),vec3(.361,.292,.203),biome.y);
    vec3 soil=mix(meadow,vec3(.295,.395,.471),snow);
    vec3 normal=normalize(terrain.yzw*vec3(4.2,1.,4.2));
    float light=dot(normal,vec3(-.58,.61,-.54));
    soil*=.675+.427*light+.42*(grain-.5)+.202*breakup+.14*crownNoise.g;
    soil+=vec3(.39,.52,.476)*(.099*lines+.113*thick);
    // Bare steep faces show through the contour wash.
    float steep=1.-smoothstep(.880,.953,terrain.z);
    soil=mix(soil,vec3(.367,.31,.265)*(.733+.483*light),steep*.71);
    vec3 crown=vec3(0.);
    float top=0.,shadow=0.;
    ivec2 base=ivec2(floor(field-.5));
    float aa=.47*metre+.04;
    for(int j=0;j<4;j++){
        ivec2 tile=base+ivec2(j&1,j>>1);
        vec4 desc=texelFetch(lotMap,tile,0);
        if(desc.z<.001)continue;
        float h=desc.z*(255./8.);
        vec2 d=8.*(field-vec2(tile)-desc.xy);
        float kind=floor(desc.w*255.+.5);
        float tone=fract(kind/64.);
        bool rock=kind>=128. && kind<192.;
        bool scrub=kind>=192.;
        float rad=rock ? h*.78+.19 : scrub ? .24+h*.59 : clamp(h*(kind<64.?.14:.174),1.03,3.18);
        vec2 q=d/rad;
        q.y+=.24*(tone-.5)*q.x;
        q.x*=.896+.21*fract(3.75*tone);
        float edge=length(q);
        float clumps=.39*breakup+.361*crownNoise.r*detail;
        float silhouette=rock?max(abs(q.x)*.97,max(abs(q.y),.702*abs(q.x+q.y))):edge+clumps;
        float r=clamp(aa/rad,.035,.9);
        float contact=length(q-vec2(.46,.53))+.223*breakup;
        shadow=max(shadow,(1.-smoothstep(.58,1.27+r,contact))*(scrub?.37:.66));
        float alpha=1.-smoothstep(.89-r,1.+r,silhouette);
        if(alpha<=top)continue;
        top=alpha;
        float edgeLight=clamp(.51-dot(q,vec2(.376,.463))+.85*breakup+.63*clumps-.164*edge,0.,1.);
        vec3 pigment=rock?mix(vec3(.331,.347,.34),vec3(.522,.525,.472),tone)
                         :scrub?vec3(.226,.321,.199)
                         :mix(vec3(.071,.187,.167),vec3(.294,.423,.256),tone*.69+.245*step(64.,kind));
        crown=pigment*(.481+.991*edgeLight);
    }
    vec3 col=mix(soil*(1.-shadow),crown,top);
    return mix(ground,col,t);
}
vec3 streets(vec2 p,out float coverage){
    coverage=1.;
    float localScale=(layer==0||layer==5)?localBlend.y:scale;
    float span=screen.y/localScale;
    vec2 delta=(p-centre)/localScale+viewOrigin;
    float x=delta.x,z=delta.y;
    vec3 col;
    if(site==0||site==3||site==2){
        vec4 t=regional(delta,coverage);
        float v=clamp(dot(t.yzw,normalize(vec3(-.63,.62,-.47))),-.46,1.);
        float h=t.x;
        float fade=smoothstep(500.,19000.,span);
        float land=smoothstep(-2.44-1.85*fade,-1.8+1.85*fade,h);
        vec3 water=mix(vec3(.013,.057,.096),vec3(.062,.248,.301),smoothstep(-2340.,-22.,h));
        water*=.84+.16*smoothstep(-27.,-.2,h);
        water+=vec3(.028,.076,.084)*exp(-abs(h+2.)*.151);
        vec3 soil=mix(vec3(.134,.315,.276),vec3(.504,.443,.289),biome.y);
        soil=mix(soil,vec3(.409,.384,.337),smoothstep(.046,.615,1.-t.z));
        soil=mix(soil,vec3(.687,.793,.852),smoothstep(biome.x-13.,biome.x+38.,h));
        vec3 n=normalize(vec3(t.y*(1.+fade*2.),t.z,t.w*(1.+fade*2.)));
        v=mix(v,dot(n,normalize(vec3(-.66,.47,-.53))),fade);
        float level=clamp(log2(max(1.,span/1250.)),0.,6.);
        float interval=7.5*exp2(floor(level));
        float thin=hair(vec2((h+.05)/interval,.5));
        float wide=hair(vec2((h+.05)/(interval*2.),.5));
        float contour=mix(thin,wide,fract(level));
        // Preserve terrain hues in the countryside. Quiet the ground at
        // street level so that roof edges and the route stay legible.
        float closeMap=1.-smoothstep(1020.,6300.,span);
        if(site==0)soil=mix(soil,mix(vec3(.073,.128,.145),vec3(.152,.158,.138),biome.y),closeMap*.96);
        soil*=.67+.67*v;
        soil+=mix(.105,.041,closeMap)*contour;
        col=mix(water,soil,land)+vec3(.082,.272,.243)*exp(-abs(h+2.)*.81);
        if(site==3||site==2) {
            float rim=clamp(.68+.59*v,.18,1.3);
            vec3 ice=mix(vec3(.217,.286,.377),vec3(.629,.749,.824),smoothstep(.57,.978,t.z));
            if(site==2) {
                vec3 plain=mix(vec3(.419,.161,.095),vec3(.737,.426,.248),smoothstep(-181.,27.,h));
                col=mix(plain,ice*.883,.71*smoothstep(18.,45.,h)*smoothstep(.44,.862,t.z))*rim;
            }else col=ice*rim;
            col+=.081*contour;
        }else if(span<18000.){
        if(lotGrid.z<0. && span<1400.) col=sitePlan(col,delta,t,span,1./localScale,land);
        if(lotGrid.z>0. && span>1700. && span<9950.){
            vec2 grid=(delta-lotGrid.xy)*lotGrid.z;
            float reach=1.-smoothstep(.407,.5,max(abs(grid.x),abs(grid.y)));
            float footprint=textureLod(lotMap,grid+.5,0.).r;
            float weight=smoothstep(1700.,3270.,span)*(1.-smoothstep(4570.,9950.,span));
            col=mix(col,vec3(.446,.559,.602),weight*reach*footprint*.763);
        }
        x+=walkOrigin.x;
        z+=walkOrigin.y;
        vec2 absolute=vec2(x,z);
        // The vector overlay uses the same polylines as the tyre and height samplers.
        if(abs(x)<403.&&abs(z)<310.){
        delta=absolute;
        float edges=max(abs(z+10.)-100.,abs(x-59.5)-66.5);
        col=mix(col,vec3(.119,.184,.198),1.-smoothstep(-.43,.43,edges));
        col+=vec3(.211,.408,.443)*exp(-abs(edges)*1.75);
        vec2 r=abs(delta-vec2(64.,-10.));
        float lane=max((1.-smoothstep(4.7,5.,abs(r.x-50.)))*step(r.y,90.),
                       (1.-smoothstep(4.7,5.,abs(r.y-90.)))*step(r.x,52.));
        col=mix(col,vec3(.259,.396,.414),lane);
        // On Earth the elevation slot carries the same roof atlas used by
        // glass and ambient shadow. The port needs no second map buffer.
        vec2 quay=abs(delta-vec2(.0,-132.5))-vec2(169.,11.5);
        float south=x<0.?-6.8:219.;
        vec2 banks=abs(vec2(abs(x)-161.1,z-(south-121.)*.5))-vec2(7.9,(south+121.)*.5);
        float promenade=min(max(quay.x,quay.y),max(banks.x,banks.y));
        float ext=max(abs(z+220.)-85.,abs(x)-399.);
        float west=max(abs(z-54.)-179.,abs(abs(x)-248.)-86.);
        float front=min(ext,west);
        float fw=clamp(.59/localScale,.28,8.);
        float district=1.-smoothstep(-1.,4.+fw,front);
        col=mix(col,vec3(.122,.215,.217),district*.852);
        col=mix(col,vec3(.197,.288,.301),1.-smoothstep(-fw,fw,promenade));
        col+=vec3(.14,.28,.302)*(1.-smoothstep(.0,fw*1.42,abs(promenade)));
        float lod=clamp(log2(.5/localScale),.0,2.6);
        float built=255.*textureLod(elevation,absolute/1024.+.5,lod).r;
        float roof=255.*textureLod(elevation,(absolute-vec2(1.6,2.4))/1024.+.5,lod).r;
        float weight=1.-smoothstep(1270.,3980.,span);
        float dark=smoothstep(.0,5.,roof)*weight;
        vec3 tint=mix(vec3(.284,.408,.418),vec3(.551,.632,.658),smoothstep(.0,109.,built));
        col=mix(col,vec3(.052,.092,.12),dark*.821);
        col=mix(col,tint,weight*smoothstep(1.16,4.2,built));
        col+=weight*.107*max(.0,smoothstep(1.8,18.,built-roof));
        if(x<6.&&x>-6.&&r.y<96.)col+=vec3(.13,.14,.136);
        float rails=bar((delta-vec2(-97.,-81.))*localScale,vec2(103.,3.)*localScale);
        col=mix(col,vec3(.576,.608,.592),rails);
        if(abs(z+81.)<.62&&x<6.&&x>-200.)col*=.42;
        col+=.148*bar((delta-vec2(0.,-32.))*localScale,vec2(6.,6.)*localScale);
        }
        }
        delta=(p-centre)/localScale+viewOrigin+mod(walkOrigin,50.);
    }else{
        vec2 ij=(delta*.5+128.5)/257.;
        float shell=smoothstep(181.,256.,length(delta));
        vec4 t=texture(elevation,ij);
        vec3 light=normalize(vec3(-.54,.48,-.53));
        float land=smoothstep(-.29,.25,t.x-seaLevel);
        col=site==3?vec3(.553,.712,.793):site==2?vec3(.667,.368,.226):vec3(.422,.47,.452);
        col*=.59+.55*max(0.,dot(t.yzw,light));
        if(site==1)col=mix(vec3(.03,.19,.25)+vec3(.051,.137,.146)*smoothstep(-38.,seaLevel,t.x),col,land);
        float contour=hair(vec2(t.x/(site==1?1.5:4.),.5));
        col+=.119*contour*(site==1?.22+.78*land:1.);
        vec2 p=delta*.000091+vec2(.347,.682);
        float s=fb(p*.207+.042*fb(p))*.64+.22*fb(p*1.36)+.14*fb(p*2.03);
        vec3 farLand=site==3?mix(vec3(.261,.492,.641),vec3(.964,.968,.96),s)
                        :site==2?mix(vec3(.307,.139,.079),vec3(.898,.532,.289),s)
                        :mix(vec3(.013,.076,.141),vec3(.026,.243,.297),s);
        col=mix(col,farLand,shell);
        if(layer==0||layer==5)coverage*=1.-smoothstep(.37,.79,length(delta)/max(680.,span))*.42;
    }
    if(site==2 && survey<1.){
        // Never uncover an unscanned swath by dragging or zooming in.
        vec2 unit=(walkOrigin+(p-centre)/localScale)*vec2(1.,-1.)/6850000.;
        vec2 uv=unit/vec2(2.*PI,PI)+.5;
        coverage*=step(passTime(uv),survey);
    }
    float spacing=10.*exp2(floor(log2(max(1.,span/110.))));
    float shadeGrid=site==0?mix(.31,1.,smoothstep(480.,2300.,span)):1.;
    col+=shadeGrid*(.058*hair(delta/spacing)+.021*hair(delta/(spacing*.2)));
    return col;
}
// At the overview scale photospheric granules would be far below a
// pixel. Use a filtered limb and a low-frequency plume on that scale.
// The planet inspector and flight optics still resolve the detailed disc.
vec3 chartSun(vec2 p,vec3 field,float radius,bool red){
    float r=length(p);
    float u=max(0.,r-1.);
    vec3 edge=red?vec3(1.,.28,.065):vec3(1.,.53,.164);
    vec3 core=red?vec3(1.,.761,.53):vec3(1.,.978,.862);
    vec2 radial=p/max(r,.04);
    float arm=fb(radial*.19+.017*u+.0008*time);
    float stream=.44*arm+.56*fb(radial*.82+.047*arm+u*.1);
    vec3 hot=mix(edge,core,.48);
    field+=hot*(.72*exp(-u*19.)+.32*exp(-u*6.7)*stream);
    field+=edge*(.15+.32*arm)*(.34+stream)*exp(-u*1.77);
    if(r<1.14){
        float mu=sqrt(max(0.,1.-r*r));
        float plumes=fb(.061*p+vec2(.0016*time,.044));
        float grain=fb(.118*p+plumes*.018);
        vec3 disc=mix(edge,core,clamp(.02+.774*mu+.28*plumes+.192*(grain-.5),0.,1.));
        disc+=hot*.157*exp(-abs(1.-r)*radius*1.77);
        float cover=1.-smoothstep(-.68,.68,(r-1.)*radius);
        field=mix(field,disc,cover);
    }
    return field;
}
vec3 stellarItem(int id,vec2 p,vec3 field,bool detail,float radius){
    if(id==9){
        vec3 x=normalize(cross(hole,vec3(0,1,0))),y=cross(x,hole);
        vec3 ray=normalize(hole+.436*(x*p.x-y*p.y));
        float w=1.-smoothstep(1.72,2.57,length(p));
        vec3 axis=x*basis[2].z+y*basis[2].x+hole*basis[2].y;
        axis=normalize(axis+vec3(.000001));
        return mix(field,detail?lensModel(ray,axis):lens(ray),w);
    }
    if(layer==2&&radius<46.&&(id==0||id==11))return chartSun(p,field,radius,id==11);
    vec3 x=detail?basis[0]:vec3(1,0,0);
    vec3 y=detail?basis[1]:vec3(0,1,0);
    vec3 f=detail?-basis[2]:vec3(0,0,-1);
    // Planet shaders use a right-handed body frame. The globe chart's
    // longitude convention has the opposite handedness. Preserve east/west.
    if(detail){x.z=-x.z;y.z=-y.z;f.z=-f.z;}
    if(!detail && id==6){y=vec3(0,.958,-.287);f=vec3(0,-.287,-.958);}
    bool portrait=layer==2&&radius>41.&&id==selected&&abs(radius-targetScreen.z)<.005;
    if(portrait&&id!=6&&id!=9) {
        float a=mod(time*.043+float(id)*.78,2.*PI);
        x=vec3(cos(a),0.,sin(a));
        y=vec3(-.194*sin(a),.981,.194*cos(a));
        f=normalize(cross(y,x));
    }
    vec3 l=normalize(-x*.69+y*.42-f*.74);
    if(layer==2&&!portrait&&systemId==0&&id>0&&id<=8){
        vec2 aim=place[0].xy-place[id].xy;
        if(dot(aim,aim)>.01){
            vec2 side=normalize(vec2(aim.x,-aim.y));
            l=normalize(x*side.x+y*side.y-f*(.27+clamp(place[id].w,-.68,.92)));
        }
    }
    if(id==13&&detail)l=moonLight;
    if(layer==10||(layer==8&&id==4))l=vec3(noon.xy,-noon.z);
    if(layer==2&&!portrait&&id!=0&&id!=11&&radius<44.){
        float r=length(p);
        float dist=(r-1.)*radius;
        if(id!=6&&dist>1.5)return field;
        vec2 q=vec2(p.x,-p.y);
        if(id!=6&&r>1.)q*=.9999/r;
        vec4 bodyMark=bodyDisc(id,q,l,x,y,f,radius);
        float edge=exp(-abs(dist)*1.47);
        vec3 atmosphere=id==3?vec3(.22,.617,1.):id==4?vec3(.92,.375,.202):
                        id==7||id==8?vec3(.23,.516,.85):vec3(.737,.757,.74);
        float face=clamp(.53+dot(x*q.x+y*q.y,l)*.44,.036,1.);
        float coverage=id==6?bodyMark.a:1.-smoothstep(-.69,.69,dist);
        vec3 disc=bodyMark.rgb*1.109+.025*atmosphere;
        return mix(field,disc,coverage)+atmosphere*edge*(.093+.282*face);
    }
    vec4 object=bodyDisc(id,vec2(p.x,-p.y),l,x,y,f,radius);
    return field*(1.-object.a)+object.rgb;
}
void main(){
    vec2 p=vec2(uv.x,1.-uv.y)*screen;
    vec2 delta=p-centre;
    vec3 base=vec3(.012,.031,.055)+vec3(.012,.033,.042)*exp(-length(delta)/343.);
    if(p.x>pane){
        vec3 side=vec3(.026,.048,.078)+vec3(.017,.026,.042)*exp(-abs(p.x-pane)*.011);
        if(layer==3) {
            vec2 st=(p-vec2(pane+236.,145.))/42.;
            float ci=stellarData.x;
            float edge=length(st);
            vec3 hue=mix(vec3(.46,.69,1.),vec3(1.,.94,.79),smoothstep(-.36,.57,ci));
            hue=mix(hue,vec3(1.,.216,.063),smoothstep(.56,1.96,ci));
            if(stellarData.z==0.)hue=vec3(.73,.76,.81);
            float brightness=.85+.28*(1.-smoothstep(-3.,12.,stellarData.y));
            side+=hue*.126*exp(-edge*edge*.58);
            if(edge<1.98){
                vec3 raw=stellarDisc(st,ci>1.2,vec3(1.,0.,0.),vec3(0.,1.,0.),vec3(0.,0.,-1.));
                vec3 body=dot(raw,vec3(.49,.37,.14))*brightness*hue;
                body+=min(vec3(.32),raw.b*.46*hue);
                side=mix(body,side,smoothstep(1.46,1.97,edge));
            }
        }
        if(survey>=0.&&survey<1.&&(layer==5||layer==1||layer==0)){
            vec2 st=(p-vec2(pane+24.,491.))/vec2(269.,134.5);
            if(all(greaterThanEqual(st,vec2(0.)))&&all(lessThanEqual(st,vec2(1.)))){
                st.y=1.-st.y;
                vec2 a=(st-.5)*vec2(2.*PI,PI);
                vec3 n=vec3(cos(a.x)*cos(a.y),sin(a.y),sin(a.x)*cos(a.y));
                side=chartedWorld(st,n,survey-passTime(st),false);
            }
        }
        pixel=vec4(side,1.);return;
    }
    if(layer==1||layer==7){
        if(layer==7&&(p.y>screen.y-313.||p.x>pane*.553)){pixel=vec4(base,1.);return;}
        float coverage;
        vec3 map=streets(p,coverage);
        if(coverage<.999&&layer==1&&site!=1)
            base=globeLayer(delta/((site==2?6850000.:6371008.)*scale),base);
        pixel=vec4(mix(base,map,coverage),1.);return;
    }
    if(layer==6||layer==9){
        if(layer==9&&(p.y<72.||p.y>screen.y-106.)){pixel=vec4(base,1.);return;}
        vec2 st=flatCenter+delta*vec2(1.,-2.)/scale;
        st.x=fract(st.x);
        if(st.y>=0.&&st.y<=1.&&abs(delta.x)<scale*.5){
            vec2 a=(st-vec2(.5))*vec2(2.*PI,PI);
            base=twilight(reliefMap(st),vec3(cos(a.x)*cos(a.y),sin(a.y),sin(a.x)*cos(a.y)));
            base+=.087*hair(st*vec2(24.,12.));
            base+=vec3(.079,.197,.23)*(1.-smoothstep(.01,1.3,abs(st.y-.5)*scale*.5));
        }
    }else if(layer==0||layer==5) {
        base+=vec3(.018,.039,.042)*hair(delta/64.);
        if((layer==0||layer==5)&&localBlend.x>0.){
            float coverage;
            vec3 map=streets(p,coverage);
            float f=localBlend.x*coverage;
            if(f<.999)base=globeLayer(delta/scale,base);
            base=mix(base,map,f);
        }else base=globeLayer(delta/scale,base);
    }else{
        vec3 ray=normalize(vec3(delta.x,-delta.y,-screen.y*.9));
        float mist=fb(ray.xy*.41+.05*fb(ray.xy*.47));
        base+=vec3(.032,.053,.086)*mist*mist;
        if(layer!=3&&layer!=2)base+=textureLod(skyA,sphereUV(ray),0.).rgb*.47;
        if(layer==3){
            vec3 surveyRay=normalize(basis*ray);
            vec2 coord=sphereUV(surveyRay);
            float cloud=fb(coord*.71+.14*fb(coord*.355));
            float density=exp(-5.*abs(dot(surveyRay,vec3(-.868,-.198,.456))+.28*cloud));
            base+=mix(vec3(.006,.01,.022),vec3(.062,.09,.154),cloud)*density;
            base+=textureLod(skyA,coord,2.).rgb*.163;
        }
        if(layer==2){
            vec3 view=normalize(basis*ray);
            vec2 coord=sphereUV(view);
            float dust=fb(view.xz*.44+.16*fb(view.xy*.88));
            float haze=exp(-4.8*abs(.94*view.y+.61*view.x+.47*view.z+.26*dust));
            base+=mix(vec3(.013,.019,.048),vec3(.088,.162,.213),dust)*haze;
            vec3 stars=textureLod(skyA,coord,0.).rgb;
            base+=stars*(.38+.41*max(stars.r,stars.b));
            // A soft boundary lets foreground controls float over the
            // physical chart, without reducing the orbital field of view.
            base*=mix(.94,.125,smoothstep(targetScreen.x-215.,targetScreen.x-130.,p.x));
            if(p.x>targetScreen.x-151.){
                vec2 d=(p-targetScreen.xy)/targetScreen.z;
                float r=length(d);
                float frame=p.x-targetScreen.x+151.;
                base+=vec3(.016,.032,.047)*(.41+.59*exp(-frame*.012));
                base+=vec3(.027,.063,.097)*exp(-.79*r*r);
                base+=vec3(.056,.108,.117)*max(0.,1.-abs(frame-1.));
                if(r<3.8)base=stellarItem(selected,d,base,false,targetScreen.z);
                pixel=vec4(base,1.);
                return;
            }
        }
        if(layer==8||layer==10){
            vec2 dis=delta/scale;
            float limb=length(dis)-1.;
            vec3 hue=selected==13?vec3(.33,.36,.42):(site==2||selected==4)?vec3(.95,.42,.18):vec3(.07,.45,.94);
            base*=.72;
            base+=hue*(.34*exp(-101.*abs(limb))+.119*exp(-12.*abs(limb))+.042*exp(-2.*abs(limb)));
            if(limb<=0.)base=stellarItem(selected,dis,base,true,scale);
            if(layer==10){
                // Keep the limb a thin trace, even at close map scales.
                float d=abs(limb)*scale;
                vec2 f=abs(p-screen*.5)/screen;
                float edge=smoothstep(.26,.49,f.x)+.64*smoothstep(.25,.54,f.y);
                base=base*(1.-.78*clamp(edge,0.,1.));
                base+=hue*.28*exp(-.82*d);
            }
        }else if(layer==4){
            base=stellarItem(selected,delta/scale,base,true,scale);
        }else if(layer==2){
            for(int j=0;j<bodyCount;j++){
                int id=systemId==0?j:systemId==1?9+j:systemId==3?(j==0?3:13):11+j;
                vec2 a=(p-place[j].xy)/place[j].z;
                if(id==0||id==11){
                    float v=length(a);
                    base+=vec3(1.,.523,.194)*(.31*exp(-v*.72)+.21*exp(-abs(a.y)*15.-abs(a.x)*.36));
                    base+=vec3(.81,.817,.97)*.089*exp(-abs(a.y)*36.-abs(a.x)*.093);
                }
                // Allow a 1.5 pixel filter footprint around small discs.
                float limit=j==0?5.3:id==6?2.41:1.+1.5/place[j].z;
                if(dot(a,a)>limit*limit)continue;
                base=stellarItem(id,a,base,false,place[j].z);
            }
        }
    }
    base*=1.-.18*smoothstep(.6,1.5,length(delta)/(screen.y*.68));
    pixel=vec4(base,1.);
}
