#version 330 core
// The two-sided trim uses separate windscreen meshes. All individual solids
// remain opaque. Glass is submitted after the corresponding cabin.
in vec3 P,N,shadowPos,trim,modelPos;
in vec4 paintedSurface;
in float obscured;
in vec2 texCoord,finish;
flat in vec2 channel;
uniform sampler2DArray skin;
uniform sampler2D noiseMap;
uniform sampler2DShadow shadow;
uniform int pass, world,ascending,pilotCar;
#include "gantry.glsl"
uniform int poleCount;
uniform float lantern;
uniform vec3 streetPoles[10];
uniform vec3 eye,sun,cabinLight,ram,dial,planetDirection;
uniform float planetFlux;
uniform float eclipse,seaLevel,clearance,draft,cruise;
#include "lamps.glsl"
#include "horizon.glsl"
#include "skyline.glsl"
out vec4 pixel;

float visibility(float cosine){
    float edge=max(abs(shadowPos.x-.5),abs(shadowPos.y-.5));
    if(cosine<=0.)return 1.;
    if(edge>.498)return cityLight(P,cosine);
    vec3 q=shadowPos-vec3(0,0,.00017+.00038*(1.-cosine));
    float s=texture(shadow,q);
    if(pass==0){
        s=.25*(s+textureOffset(shadow,q,ivec2(1,0))+textureOffset(shadow,q,ivec2(0,1))+textureOffset(shadow,q,ivec2(1,1)));
    }
    if(edge<.41)return s;
    return mix(s,cityLight(P,cosine),smoothstep(.415,.49,edge));
}
vec3 environment(vec3 d,float rough,float outside,float day) {
    // Low-frequency irradiance plus long cabin and sky reflections. No
    // per-vehicle cubemap capture. The finish controls lobe width.
    float rim=abs(d.y);
    float horizon=exp(-rim*(17.-12.*rough));
    vec3 sky=mix(vec3(.76,.864,.946),vec3(.163,.362,.6),sqrt(max(0.,d.y)));
    vec3 ground=vec3(.092,.106,.133)+.085*horizon;
    vec3 result=mix(ground,sky,smoothstep(-.07,.04+.31*rough,d.y));
    if(pass==4){
        float panel=abs(abs(d.y*.94+d.z*.342)-.51);
        float softbox=exp(-panel*(75.-56.*rough));
        result=.48*result+softbox*vec3(1.8,1.84,1.91)+.13*horizon;
    }else if(world==4 || outside>.001){
        float blue=world==4?0.:1.;
        vec3 globe=mix(vec3(.28,.255,.219),vec3(.20,.415,.69),blue);
        float facing=pass==3?dot(d,planetDirection):-d.y;
        vec3 orbit=globe*(.26+.52*horizon)*smoothstep(-.06,.43,facing);
        if(pass==3)orbit*=sqrt(max(0.,planetFlux)*4.);
        result=mix(result,orbit,world==4?1.:outside);
    }else if(world==1){
        result=mix(vec3(.113,.205,.295),vec3(.966,.402,.095),exp(-7.6*abs(d.y+.2*d.x)));
    }else if(world==2){
        result=mix(vec3(.528,.231,.102),vec3(.989,.614,.397),smoothstep(-.45,.36,d.y));
    }
    return result*(.16+.84*day);
}
// The city height field already used for sun shadows doubles as a tiny
// reflection probe. Only near clearcoat and window samples walk the field.
// No per-car cubemap, screen history, or dependency on the camera direction.
vec3 roadReflection(vec3 ray,float day,float detail,float width) {
    float up=max(0.,ray.y);
    float warmth=(1.-smoothstep(.03,.39,abs(sun.y)))*day;
    float mist=airMass.y*airMass.w;
    vec3 sky=mix(vec3(.939,1.014,1.064),vec3(.222,.46,.751),sqrt(up));
    sky=mix(sky,vec3(.932,.955,.99)-.332*up,mist);
    sky=mix(sky,vec3(.99,.514,.232),warmth*exp(-7.*up)*.8);
    vec3 radiance=mix(vec3(.079,.108,.184),sky,day);
    vec3 asphalt=mix(vec3(.034,.037,.057),vec3(.147,.179,.205),day);
    radiance=mix(asphalt,radiance,smoothstep(-.115,.038,ray.y));
    if(detail>.005 && ray.y>-.22 && ray.y<.998){
        // Rotate into district space. The first occupied roof selects
        // a reflected band of rooms, with a filtered footprint at grazing
        // angles so window strips do not sparkle when driving.
        float inv=1./max(.03,length(ray.xz));
        vec2 d=ray.xz*inv;
        float slope=ray.y*inv;
        float occ=0.,storeys=0.,range=0.;
        const float arc[6]=float[6](5.4,10.,17.,26.,40.,66.);
        for(int i=0;i<6;++i){
            float r=arc[i];
            float y=P.y-skylineOrigin.y+r*slope;
            float h=roofAt(P.xz+d*r,.39*float(i));
            float wall=smoothstep(1.,5.,h)*smoothstep(-1.2,1.,h-y)*smoothstep(-1.1,.75,y);
            float weight=wall*(1.-occ);
            range+=weight*r;
            storeys+=weight*h;
            occ+=weight;
        }
        if(occ>.01) {
            float r=range/occ;
            vec3 q=P-skylineOrigin+ray*(r*inv);
            vec2 p=skylineAxis/max(.0000001,length(skylineAxis));
            vec2 room=vec2(dot(q.xz,p+vec2(-p.y,p.x))*.38,q.y*.293);
            float blur=clamp(width*r*inv*.5+.038,.053,.49);
            float band=abs(fract(room.y)-.5);
            float cell=abs(fract(room.x)-.5);
            float pane=(1.-smoothstep(.28-blur,.28+blur,band))*(1.-smoothstep(.41-blur,.41+blur,cell));
            vec2 id=floor(room);
            float seed=fract(52.982*fract(dot(id,vec2(.0671,.00584))));
            float albedo=.195+.201*fract(storeys*.163)+.081*smoothstep(2.,21.,q.y);
            vec3 wall=vec3(albedo)*mix(vec3(.96,.91,.83),vec3(.31,.459,.61),pane);
            float window=pane*mix(smoothstep(.62,.85,seed),.28,smoothstep(.16,.42,blur));
            vec3 lit=vec3(.048,.057,.084)+vec3(.85,.654,.403)*window;
            radiance=mix(radiance,mix(lit,wall,day),occ*detail);
        }
    }
    return radiance;
}
void main(){
    int effect=int(channel.y+.5), layer=int(channel.x+.5);
    vec3 albedo=vec3(1.);
    bool tile=effect>=32&&effect<48;
    bool panel=effect>=64&&effect<84;
    if(tile) {
        // Texture derivatives must not include the discontinuity at a
        // repeated brick. Each 256px tile has a four-texel wrap gutter.
        vec2 origin=vec2((effect-32)&3,(effect-32)>>2)*.25;
        vec2 uv=origin+vec2(4./1024.)+fract(texCoord)*(248./1024.);
        albedo=textureGrad(skin,vec3(uv,layer-1),dFdx(texCoord)*(248./1024.),dFdy(texCoord)*(248./1024.)).rgb;
    } else if(layer>0)albedo=texture(skin,vec3(texCoord,layer-1)).rgb;
    vec3 paint=trim*albedo;
    if(effect==1)paint=paintedSurface.rgb;
    if(effect==16)paint*=paintedSurface.rgb;
    bool building=effect==12||effect==13||effect==15||effect==18||panel||tile||effect==84;
    if(building)paint*=paintedSurface.rgb;
    int lamps=int(paintedSurface.w+.5);
    float metallic=finish.y,rough=max(.09,finish.x);
    bool cabin=pass==3, showcase=pass==4,glass=effect==2;
    bool terrestrial=world==0||world==3;
    float space=cabin?cruise:0.;
    vec3 E=eye;
    if(pass==1)E.y=2.*seaLevel-E.y;
    float dist=length(E-P);
    vec3 v=(E-P)/max(.0001,dist),n=normalize(N);
    if (!gl_FrontFacing) n=-n;
    if(building) {
        // Do not interpolate a chamfer's normals across an entire decimated
        // concrete sill. Retain the normals of pieces viewed almost edge-on.
        vec3 face=cross(dFdx(P),dFdy(P));
        vec3 flatNormal=face*inversesqrt(max(1e-23,dot(face,face)));
        if(dot(flatNormal,flatNormal)>.96)n=pass==1?-flatNormal:flatNormal;
    }
    float nv=abs(dot(n,v));
    vec3 l=showcase?normalize(vec3(.64,.85,-.49)):cabin?cabinLight:sun;
    float nl=max(dot(l,n),0.);
    float vis=showcase?1.:cabin?eclipse:visibility(nl);
    float daylight=showcase?1.:cabin?eclipse:terrestrial?smoothstep(-.15,.19,sun.y):world==4?smoothstep(-.021,.017,sun.y):1.;
    vec3 ray=reflect(-v,n);
    vec3 env=environment(ray,rough,space,daylight);
    float blur=length(fwidth(ray));
    // The hybrid is a baked paint atlas without an explicit finish id.
    bool lacquer=effect==0&&layer==4;
    if(lacquer){
        // The OSRF atlas packs lenses, chassis, badges and silver paint
        // together. Select the neutral body panels using the original UVs,
        // retaining the baked seams. Reverse/brake use the same material.
        vec2 uv=texCoord;
        bool panelUV=uv.x<.434 || (uv.x>.644 && uv.y>.814) ||
                     (uv.x>.645 && uv.y>.272 && uv.y<.325);
        vec2 p=930.*uv;
        // Bound the swept-back lens profiles, not their bounding boxes:
        // the fender and quarter panel fold into the same atlas islands.
        bool lamp=false;
        if(p.x>=250.&&p.x<333.&&p.y>=744.&&p.y<847.) {
            float rise=max(0.,p.y-739.);
            float high=261.+.0081*rise*rise;
            float low=251.+.0019*(p.y-763.)*(p.y-763.);
            float edge=clamp(275.+4.57*(p.y-826.),275.,332.);
            lamp=p.x>=min(low,257.) && p.x<min(high,edge) &&
                 (p.y<=826. || p.x<=269.+.43*(p.y-826.) || p.y<826.+.212*(p.x-275.));
        }
        if(p.y<=108.&&p.x>=118.&&p.x<=216.)
            lamp=p.y>=max(18.,21.+.0074*(p.x-175.)*(p.x-175.)-.124*(p.x-166.)) &&
                 p.x<=219.-.191*p.y &&
                 (p.y<39.+.0026*(p.x-162.)*(p.x-162.) || p.x>180.+.248*(p.y-39.));
        if(p.y>850.&&p.x>586.&&p.x<643.)
            lamp=p.x<min(640.,597.+.74*(p.y-850.));
        float lo=min(albedo.r,min(albedo.g,albedo.b));
        float hi=max(albedo.r,max(albedo.g,albedo.b));
        float mask=smoothstep(.115,.281,lo)*(1.-smoothstep(.115,.27,hi-lo));
        if(panelUV&&!lamp)
            paint*=mix(vec3(1.),1.047*paintedSurface.rgb,mask);
    }
    bool roadCoat=world==0&&pass==0&&(glass||effect==1||effect==16||lacquer);
    float sheen=roadCoat?1.-smoothstep(21.,59.,dist):0.;
    // Approximate GGX normal distribution, correlated visibility and Schlick
    // Fresnel on linear albedos. Bound the highlight for the 8-bit display.
    vec3 h=normalize(l+v);
    float nh=max(0.,dot(n,h)), vh=max(0.,dot(v,h));
    float a=rough*rough, aa=max(.0005,a*a);
    float k=nh*nh*(aa-1.)+1.;
    float D=aa/max(.000001,3.14159265*k*k);
    float V=.5/max(.021,nl*(nv*(1.-a)+a)+nv*(nl*(1.-a)+a));
    if(effect==8){
        // Saturn stage metalwork. Width-limited beads and insulation
        // courses become their mean albedo before subpixel aliasing.
        float rib=texCoord.x*144.;
        float ring=texCoord.y*13.;
        float az=abs(fract(rib)-.5);
        float seam=abs(fract(ring)-.5);
        float fade=1.-smoothstep(.15,.8,fwidth(rib));
        float hf=1.-smoothstep(.18,.86,fwidth(ring));
        float stiff=max(1.-smoothstep(.12,.14,texCoord.y),smoothstep(.868,.895,texCoord.y));
        paint*=.986+fade*(smoothstep(.18,.37,az)-.47)*(.068+.212*stiff);
        paint*=1.-.24*hf*smoothstep(.476,.494,seam);
    }
    if(effect==10 || effect==11) {
        vec2 p=texCoord*vec2(56.,24.);
        vec2 rim=abs(fract(p)-.5);
        vec2 line=smoothstep(vec2(.452),vec2(.493),rim)*(1.-smoothstep(vec2(.13),vec2(.76),fwidth(p)));
        paint*=1.-.282*max(line.x,line.y);
        if(effect==11)paint*=.75+.25*smoothstep(.036,.092,abs(fract(texCoord.x*8.)-.5));
    }
    if(effect==9) {
        float rib=texCoord.y*31.;
        paint*=1.-.24*(1.-smoothstep(.134,.657,fwidth(rib)))*smoothstep(.306,.454,abs(fract(rib)-.5));
    }
    vec3 base=paint*paint;
    vec3 f0=mix(vec3(.04),base,metallic);
    vec3 F=f0+(1.-f0)*pow(max(0.,1.-vh),5.);
    float edge=pow(max(.0,1.-nv),5.);
    vec3 indirect=mix(f0,vec3(1.-.66*rough),edge);
    vec3 key=world==1?vec3(1.,.548,.25):world==2?vec3(1.,.59,.382):vec3(1.,.934,.82);
    if(showcase)key=vec3(1.,.971,.93);
    float fill=max(.02,.19+.09*n.y)*(.12+.88*daylight);
    if(cabin)fill=mix(fill,.013,space)*(.45+.55*daylight);
    if(world==4&&!showcase)fill=.028;
    vec3 ambient=vec3(.67,.829,1.)*fill;
    if(terrestrial&&!cabin&&!showcase) {
        // Open-sky diffuse plus low warm bounce. Keep soft shade on the
        // hull when the sunlight is blocked by a building or service arm.
        float sky=.5+.5*n.y;
        ambient+=mix(vec3(.064,.058,.052),vec3(.122,.162,.216),sky)*daylight;
    }
    if(world==0&&!showcase&&!cabin){
        key*=1.-.966*obscured;
        ambient+=vec3(.174,.165,.151)*(.27*airMass.x+.73*obscured)*daylight*(.8+.2*n.y);
        env=mix(env,vec3(.747,.754,.771)*(.734+.266*ray.y),airMass.y*daylight*.69);
    }
    if(sheen>.001){
        float fine=streetDetail>0&&townVector.y!=0.&&insideSkyline(P.xz)?sheen:0.;
        vec3 street=roadReflection(ray,daylight,fine,blur);
        env=mix(env,street,sheen);
        ambient*=mix(1.,glass?.81:.85,sheen);
    }
    if(world==1)ambient+=vec3(.03,.055,.092);
    if(world==2){
        float warm=smoothstep(-.188,.154,sun.y);
        ambient=mix(vec3(.042,.063,.104),vec3(.321,.143,.09),warm)*(.63+.27*n.y);
        if(!cabin&&!showcase){
            daylight=smoothstep(-.034,.083,sun.y);
            env*=mix(vec3(.108,.138,.243),vec3(1.),warm);
        }
    }
    if(cabin) {
        float facing=dot(n,planetDirection);
        ambient+=vec3(.58,.801,1.)*planetFlux*(.21+.79*smoothstep(-.68,.933,facing));
    }
    if(showcase)ambient=vec3(.176,.222,.274)*(.91+.22*n.y);
    if(world==4&&!cabin&&!showcase)ambient+=deckLight(P,n);
    vec3 illumination=key*(nl*vis*daylight);
    vec3 result=base*(1.-.75*metallic)*(ambient+illumination*.81);
    result+=F*(D*V)*illumination;
    if(padLight.w>0.&&pass<2)result+=(base+.049)*serviceLight(P,n,v);
    if(world==0&&pass==0&&poleCount>0&&dist<95.){
        for(int i=0;i<poleCount;++i){
            vec3 gap=streetPoles[i]-P;
            float sq=dot(gap,gap);
            vec3 l=gap*inversesqrt(sq+.01);
            float irradiance=max(0.,dot(n,l));
            float focus=max(0.,dot(l,ray));
            float coat=pow(focus,46.)*(1.-.57*sheen);
            if(sheen>.002)coat+=sheen*4.8*pow(focus,318.);
            result+=vec3(1.,.797,.601)*(.58*base*irradiance+.371*coat)*lantern/(1.+.033*sq);
        }
    }
    if(pass==0 && streetLamps>0 && streetCars[0].w<0. && dist<157.)
        result+=(.05+base)*roadProjectors(P,n,dist,false)*1.45;
    if(yardLight[1].w>.5) result+=(base+.035)*yardPool(P,n)*(1.-daylight)*.94;
    result+=env*env*indirect*(1.-.58*rough);
    if(sheen>.001){
        float glaze=(glass?.158:lacquer?.019:.049)+.134*pow(max(0.,1.-nv),2.);
        result+=env*env*glaze*sheen;
    }
    if(effect==1||glass){
        float stripe=exp(-86.*abs(ray.y+.334*ray.x-.225))*(.37+.63*abs(ray.z));
        result+=vec3(.721,.858,1.)*(.039+.249*edge)*stripe*daylight*(1.-sheen);
        result+=.034*env*env;
    }
    if(showcase){
        float rimLight=max(0.,dot(n,normalize(vec3(-.72,.57,.53))));
        result+=vec3(.318,.532,.666)*pow(rimLight,3.)*(.18+.45*metallic);
    }
    result=sqrt(max(result,vec3(0.)));
    // Shoulder preserves a readable edge on the clearcoat.
    vec3 excess=max(result-.74,vec3(0.));
    result-=excess*excess/(excess+.39);
    if(effect==9 && lamps==23)result+=vec3(.244,.096,.022)*smoothstep(.758,1.408,texCoord.y);
    if(effect==13||effect==15||panel) {
        // Glazing is marked on the source geometry, before atlas filtering.
        float pane=1.-smoothstep(.18,.53,abs(n.y));
        float glow=effect==13||(panel&&(effect&1)!=0)?1.-daylight:0.;
        bool wide=texCoord.x<.5&&texCoord.y>.5;
        bool homes=texCoord.x>.5&&texCoord.y>.5;
        bool low=texCoord.x>.5&&!homes;
        vec3 span=wide?vec3(46.6012,70.9,29.3032):
            homes?vec3(30.24,22.32,17.3):low?vec3(54.26,16.45,12.446):vec3(20.02,14.75,20.40);
        // Per-source metres keep reflected rooms independent of the
        // atlas rectangle. The id is stored per face, never per draw.
        if(panel){
            const vec3 actual[10]=vec3[10](vec3(9.65,7.41,8.81),vec3(10.76,11.65,11.61),
                vec3(4.4,3.55,7.33),vec3(15.07,5.64,13.86),vec3(17.1,4.51,7.90),
                vec3(12.59,15.67,11.9),vec3(42.24,63.2,18.50),vec3(16.95,7.98,14.6),
                vec3(42.60,10.12,24.34),vec3(42.20,10.63,29.65));
            span=actual[(effect-64)/2];
            wide=false;
        }
        vec3 q=(modelPos+vec3(0.,1.,0.))*span*.5;
        vec3 g=cross(dFdx(q),dFdy(q));
        // Work in the source building's coordinates, so the fenestration
        // doesn't slide when a street is rotated or the origin is rebased.
        float u=abs(g.x)>abs(g.z)?q.z*sign(g.x):-q.x*sign(g.z);
        vec2 room=wide?vec2(u/4.5+.5,(q.y-9.59)/3.7):
                  homes?vec2(u/4.10+.5,(q.y-4.22)/3.):
                  low?vec2(u/2.30+.5,(q.y-.41)/2.65):vec2(u/3.21+.5,(q.y-.24)/3.);
        if(wide&&q.y<9.59)room.y=q.y<5.15?q.y/5.15-2.:(q.y-5.15)/4.44-1.;
        if(panel)room=vec2(u/3.35+.5,(q.y-.18)/3.078);
        vec2 fw=fwidth(room);
        if(pane>.015){
            float fine=(1.-smoothstep(75.,224.,dist))*float(insideSkyline(P.xz));
            vec2 id=floor(room);
            vec3 h=fract(vec3(id.xyx+vec3(.37,.51,.69))*vec3(.1031,.103,.0973));
            h+=dot(h,h.yzx+33.33);
            float seed=fract((h.x+h.y)*h.z);
            float warm=1.-smoothstep(.019,.42,abs(sun.y));
            vec3 street=surroundings(P,ray,daylight,warm,fine,seed);
            vec3 tint=mix(vec3(1.,.706,.412),vec3(.72,.866,1.),smoothstep(.56,.99,seed));
            float lit=glow*(.52+.47*seed);
            vec3 behind=tint*lit*.372+.113*result;
            if(fine>.015&&streetDetail>0&&pass==0){
                vec3 view=vec3(dot(-v.xz,vec2(-n.z,n.x)),-v.y,nv);
                vec3 interior=recessed(fract(room),view,lit,seed,tint,daylight,false);
                behind=mix(behind,interior,fine*min(1.,1.48*nv));
            }
            float panes=wide?3.:2.;
            float mullion=lineAA(fract(room.x*panes+.5)-.5,.021,fw.x*panes);
            float sill=lineAA(fract(room.y+.5)-.5,.032,fw.y);
            float trim=max(mullion,sill);
            if(!wide)trim*=.59;
            float blind=wide&&effect==15?1.-smoothstep(.11,.26,albedo.g):0.;
            vec3 shutters=mix(vec3(.10,.12,.15),vec3(.44,.50,.54),daylight)*(.86+.14*seed);
            vec3 glass=mix(mix(behind,shutters,blind),street,.269+.433*edge)+.275*street+.14*result;
            result=mix(result,mix(glass,vec3(.072,.086,.094)*(.3+.7*daylight),.85*trim),pane);
        }
        result+=albedo*glow*(1.-pane)*.769;
    }
    if(effect==84 && daylight<.999 && abs(n.y)<.62){
        // Same selected, lit apartments as the near surface, folded into
        // the bottom rows of the atlas. Keep mip footprints in that strip.
        float row=texCoord.y*2.;
        vec2 litUV=vec2((texCoord.x+floor(row))*.5,.875+fract(row)*.125);
        float light=textureLod(skin,vec3(litUV,layer-1),clamp(log2(1.+dist*.0018),0.,2.)).r;
        result+=(1.-daylight)*light*vec3(.175,.118,.062);
    }
    if(effect==14)result+=paint*paint*.54*(1.-daylight);
    if(lamps!=24){
        if(effect==3)result+=paint*(.62+.685*(1.-daylight));
        if(effect==17)result+=paint*(1.-smoothstep(.12,.7,daylight))*1.45;
        if(effect==4)result+=paint*((lamps==23||lamps==43)?1.36:.37+.16*(1.-daylight));
        if(effect==5)result+=paint*.092;
        if(effect==6)result=paint*(.82+.2*daylight);
        if(effect==7&&(lamps==25||lamps==43))result+=vec3(.84);
    }
    if(cabin){
        float speed=length(ram);
        if(speed>.001)result+=vec3(1.,.33,.08)*speed*(.18+.44*max(0.,-dot(n,ram/speed)));
        if(pilotCar!=0 && effect==6)result+=vec3(.012,.146,.165)*dial.x;
    }
    if(showcase&&draft>-.99){
        float dy=P.y-draft;
        float w=max(fwidth(P.y),.00043);
        result=mix(result*vec3(.21,.58,.72)+vec3(.01,.093,.185),result,smoothstep(-w,w,dy));
        result=mix(result,vec3(.191,.932,1.),1.-smoothstep(.42*w,1.49*w,abs(dy)));
    }
    float alpha=glass?min(.97,.46+.62*edge):1.;
    if(!showcase&&!cabin&&world!=4){
        float fog=1.-exp(-dist*(world==0?(building?.00115:.00214):world==3?.0011:.0022)*exp(-.0031*max(P.y,0.)));
        vec3 haze=terrestrial?mix(vec3(.023,.054,.111),vec3(.598,.741,.838),daylight):
            world==1?vec3(.263,.287,.326):vec3(.894,.573,.385);
        if(building) {
            haze=mix(vec3(.027,.062,.124),vec3(.738,.829,.865),daylight);
            fog=townVector.y!=0.?urbanHaze(dist,P.y-skylineOrigin.y):max(fog,smoothstep(1510.,2170.,dist));
        }
        if(world==2)haze=mix(vec3(.025,.033,.06),haze,smoothstep(-.188,.154,sun.y));
        if(building && world==0 && ascending==0){
            float warm=smoothstep(-.215,-.035,sun.y)*(1.-smoothstep(.015,.245,sun.y));
            haze=groundAir(-v,sun,daylight,warm);
            fog=groundMist(dist,P.y);
        }
        if(ascending!=0 && pass==0){
            float high=smoothstep(97.,622.,clearance);
            alpha*=1.-max(high,smoothstep(597.,1693.,dist)*smoothstep(94.,345.,clearance));
            fog*=mix(1.,.13,smoothstep(60.,289.,clearance));
        }
        result=mix(result,haze,fog);
    }
    pixel=vec4(result,alpha);
}
