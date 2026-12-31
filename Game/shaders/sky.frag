#version 330 core
#ifdef TIDAL_GRID
in vec3 wavePos,waveNormal;
in vec2 breaker;
in float whitewater;
#else
in vec2 uv;
#endif
out vec4 pixel;
uniform mat3 camera,starBasis,earthBasis,toGeo;
uniform vec4 groundMoon,weather;
uniform vec2 cirrus;
uniform float fogDrift,darkGain;
uniform vec3 solarAxis;
uniform vec4 flareSource;  // direction and sine of the geometric half-angle
uniform vec2 metering;     // unocculted area, on-axis exposure weight
vec3 moonDisc(vec3 d,vec3 background,float scale);
uniform vec2 fov;
uniform vec3 eye,sun,hole,mouth,planet;
uniform vec2 skyPosition;
uniform float portDistance;
uniform float time,rad,throat,alt;
uniform int world,space,quality,other,site,inCruise,wideFinder;
uniform vec3 earthDisc;
uniform int lunarFar;
uniform sampler2D relief,earthRaster,spectrumTable;
uniform vec3 boostVelocity,tide,localObserver;
uniform vec3 dive;
uniform float inThroat,seaLevel;
uniform vec2 resolution;
uniform int wakeCount;
uniform vec2 wakeFlow[8];
#ifdef SKY_TIDE
uniform vec4 keel[8];
float contactOcclusion=0.;
#endif
uniform vec4 wake[8]; // x,z, effective radius and recently transferred momentum
uniform vec4 systemBody[10];
uniform mat3 lunarBasis,marsBasis;
uniform int redPlanet;
uniform vec3 marsEye;
uniform int bodyCount;
uniform vec4 bodySun[10];
uniform sampler2D noiseMap,skyA,skyB,skyC,coast,mirrorMap;
const float PI=3.14159265;
// Specialise once at link time. The host still uses identical texture units;
// declarations that are provably unused disappear from that executable.
#if defined(SKY_EARTH) || defined(SKY_PORT_PATCH)
#define world 0
#elif defined(SKY_NIGHT) || defined(SKY_TIDE) || defined(SKY_GLOSS)
#define world 1
#elif defined(SKY_RED)
#define world 2
#endif
#if defined(SKY_EARTH) || defined(SKY_NIGHT) || defined(SKY_RED) || defined(TIDAL_GRID)
#define IN_SPACE 0
#else
#define IN_SPACE space
#endif
float saturate(float v){return clamp(v,0.,1.);}
vec2 sphereUV(vec3 d){return vec2(atan(d.z,d.x)*(.5/PI)+.5,asin(clamp(d.y,-1.,1.))/PI+.5);}
float fb(vec2 p){return textureLod(noiseMap,p,0.).g;}
#include "stellar.glsl"
#define REMOTE_SKY
#include "optics.glsl"
// The scene uses a limited-range display. Meter the visible solar disc,
// suppress dim stars near it and add the visor's veiling scatter. This
// affects the background only. Direct lighting and the map stay legible.
vec3 visor(vec3 d, vec3 catalog){
    vec3 diff=d-flareSource.xyz;
    float gap=length(diff);
    float radius=flareSource.w;
    float spill=metering.x;
    float local=1.-smoothstep(radius,radius+.54,gap);
    float dim=max(.954*metering.y,local*spill);
    vec3 color=catalog*((1.-dim)*darkGain);
    if(spill<.0001||gap>1.4)return color;
    float energy=sqrt(spill)*sqrt(min(1.,radius/.00465));
    float edge=max(0.,gap-radius);
    float halo=energy*(.137*exp(-3.74*edge)+.317*exp(-13.6*edge)+.77*exp(-57.*edge));
    halo+=(1.-smoothstep(.0,.0055,edge))*.62*energy;
    if(edge<.45){
        // Low amplitude diffraction from the six edges of the optics.
        // Tangents use the observer frame so roll doesn't rotate the sky.
        vec3 tangent=d*dot(flareSource.xyz,camera[2])-flareSource.xyz*dot(d,camera[2]);
        vec2 p=vec2(dot(tangent,camera[0]),dot(tangent,camera[1]));
        vec3 e=abs(vec3(p.y,.8660254*p.x+.5*p.y,.8660254*p.x-.5*p.y));
        float q=min(min(e.x,e.y),e.z);
        float rays=exp2(-q/(.00061+edge*.019)-edge*11.4);
        float ribbon=exp2(-e.x/(.00033+edge*.0031)-edge*5.73);
        halo+=energy*(.56*rays+.23*ribbon)*(1.-smoothstep(.25,.45,edge));
    }
    float protect=1.-smoothstep(.015,.12,radius);
    float fade=mix(.19,1.,protect);
    vec3 warm=mix(vec3(1.,.814,.623),vec3(1.,.981,.949),smoothstep(.28,1.3,halo));
    return color+warm*(halo*fade*(1.-smoothstep(1.,1.4,gap)));
}
// Resolve individual HYG sources to an angular point-spread function.
// Reuse the reflection texture slot as a cell map only in space. The
// low-frequency wings carry the unresolved pairs and extreme aberration.
vec3 opticalField(vec3 eq,vec3 d){
    // A short daylight exposure records no faint catalogue stars. Skip
    // the atlas and all four point-source taps when below display black.
    if(darkGain<.012 && inThroat<0.)return vec3(0.);
    if(IN_SPACE==0 || inThroat>=0.)return stars(eq,0);
    vec2 coord=sphereUV(eq);
    vec4 chart=textureLod(skyA,coord,0.);
    vec3 black=vec3(.0052,.0095,.0197);
    float D=inversesqrt(max(.0001,1.-dot(boostVelocity,boostVelocity)))*(1.+dot(d,boostVelocity));
    float sharp=smoothstep(.13,.47,length(eq.xz))*(1.-smoothstep(1.18,2.53,D*fov.y));
    sharp*=1.-smoothstep(.71,.945,metering.y);
    if(sharp<=.003)return chart.rgb+black;
    float gain=clamp(.74/fov.y,1.,6.);
    float retain=mix(.45,.082,smoothstep(1.,2.5,gain))*sharp+(1.-sharp);
    vec3 soft=chart.rgb*min(1.,chart.a/max(.001,dot(chart.rgb,vec3(.25,.5,.25))));
    vec3 col=mix(soft,chart.rgb,retain);
    const vec2 cells=vec2(1024.,512.);
    vec2 uv=coord*cells;
    ivec2 base=ivec2(floor(uv-.5));
    vec2 span=vec2(length(eq.xz),1.)*(2.*PI/1024.);
    float px=max(.000095,fov.y*2./resolution.y*D);
    float zoom=1.+.21*log2(gain);
    for(int j=0;j<4;++j){
        ivec2 cell=base+ivec2(j&1,j>>1);
        vec4 star=texelFetch(mirrorMap,cell & ivec2(1023,511),0);
        if(star.z==0.)continue;
        vec2 offset=(vec2(cell)+star.xy-uv)*span;
        float dist2=dot(offset,offset)/(px*px);
        if(dist2>39.)continue;
        float mag=8.5-(star.z*255.-1.)*(10.5/254.);
        float ci=star.w*2.8-.4;
        float light=min(3.5,.104*exp2(.723*(8.-mag))*zoom);
        vec3 rgb=mix(vec3(.61,.77,1.),vec3(1.,.978,.932),saturate((ci+.25)/.89));
        rgb=mix(rgb,vec3(1.,.54,.268),saturate((ci-.64)/1.52));
        float weight=exp2(-dist2/(.53+.181*light))+.027*light*exp2(-.21*dist2);
        col+=rgb*(sharp*light*weight);
    }
    return black+col;
}
vec3 solar(vec3 d){
    vec3 c=visor(d,opticalField(starBasis*d,d));
    vec3 axis=flareSource.xyz;
    if(dot(d,axis)>.998){
        vec3 x=normalize(cross(axis,vec3(0,1,0)));
        vec2 p=vec2(dot(x,d),dot(cross(x,axis),d))/flareSource.w;
        c+=stellarDisc(p,false,x,cross(x,axis),axis);
    }
    return world==0&&redPlanet==0&&(site!=4||lunarFar!=0)?moonDisc(d,c,1.):c;
}
#ifdef SKY_MARS
uniform int marsGround;
uniform usampler2D terrain;
uniform vec2 poles;
#include "altimeter.glsl"
#include "mars.glsl"
// Above the terrain rings, evaluate the actual radial limb. No aerial
// perspective is applied in empty space on the way to the horizon.
vec3 marsView(vec3 d){
    const float R=3389.5,H=10.8;
    vec3 loc=marsEye;
    float r=length(loc);
    vec3 up=loc/r;
    float h=r-R;
    float co=dot(d,up);
    float s=dot(sun,up);
    float c=dot(d,sun);
    float t=-dot(d,loc);
    float b=length(loc+d*t);
    if(lunarFar!=0 && t>0. && b<R){
        float dist=t-sqrt(max(0.,(R-b)*(R+b)));
        vec3 normal=normalize(loc+d*dist);
        vec3 local=transpose(marsBasis)*normal;
        vec2 uv=vec2(.5-atan(local.z,local.x)*(.5/PI),asin(clamp(local.y,-1.,1.))/PI+.5);
        float lod=log2(max(1.,(dist/R)*2048.*fov.y/(PI*resolution.y)));
        vec3 alb=marsAlbedo(mapColor(3,uv,lod));
        float lit=max(.0,dot(normal,sun));
        float reliefM=0.;
        if(marsGround!=0) {
            vec3 q=planetGrade(uv);
            reliefM=q.z;
            vec3 east=normalize(vec3(local.z,0.,-local.x)+vec3(1.e-7));
            vec3 grade=marsBasis*normalize(local-3.76*(east*q.x+cross(local,east)*q.y));
            float contrast=smoothstep(-.03,.19,dot(normal,sun));
            float slope=max(.0,dot(grade,sun))*contrast;
            float detail=.4*fb(uv*13.)+.38*fb(uv*47.)+.22*fb(uv*167.);
            alb*=clamp(.59+(detail-.5)*.44+.41*smoothstep(-2900.,3700.,reliefM),.49,1.2);
            lit=mix(lit,slope,.94*(1.-smoothstep(1200.,14000.,h)));
        }
        vec3 rgb=alb*(.076+1.07*sqrt(lit));
        return airOverMars(rgb,dist,h,reliefM*.001,d,normal,sun);
    }
    float tau;
    if(co>=0. || h<.03) {
        // Grazing limit of a spherical exponential layer.
        tau=.432*exp(-max(-8.,h)/H)/sqrt(max(.002,co*max(0.,co)+.002));
    } else {
        float low=max(0.,b-R);
        vec3 tangent=normalize(loc+d*min(t,r*.97));
        s=mix(s,dot(sun,tangent),smoothstep(2.,82.,h));
        tau=.432*exp(-low/H)*(22.2+22.2*smoothstep(0.,440.,t));
        if(lunarFar==0 && b<R && t>0.)tau=max(tau,5.);
    }
    vec3 air=ochreSky(co,s,c);
    float trans=exp(-tau);
    float exposure=1.-smoothstep(-.087,.105,s)*smoothstep(.018,.24,tau);
    vec3 beyond=vec3(0.);
    if((trans>.008 && exposure>.01) || c>.97)
        beyond=solar(d)*mix(exposure,1.,smoothstep(.974,.999,c));
    // The forward component survives longer than the diffuse field.
    float glint=max(0.,dot(d,flareSource.xyz));
    float aureole=exp(-max(0.,1.-glint)*1300.);
    vec3 direct=vec3(.43,.612,.95)*aureole+vec3(2.4,2.25,2.07)*(1.-smoothstep(.0021,.0045,length(d-flareSource.xyz)));
    direct*=pow(max(.0,metering.x),.33)*exp(-.057*tau)*(1.-trans);
    return mix(air,beyond,trans)+direct;
}
#endif
// Radius/distance at .04856 au. Use an angular disc in space and a
// separate low-sun dust layer only for rays which cross the atmosphere.
uniform vec3 localDwarf;
vec3 dwarfDisc(vec3 d,vec3 s){
    float gap=length(d-s);
    if(gap>.34)return vec3(0.);
    const float radius=.014768;
    float fw=clamp(fov.y/max(1.,resolution.y),.000013,.0035);
    float dr=gap/radius;
    float limb=sqrt(max(0.,1.-dr*dr));
    float cover=1.-smoothstep(radius-fw,radius+fw,gap);
    vec3 star=vec3(1.,.626,.342)*cover*(1.27+.812*limb);
    return star+vec3(1.,.386,.142)*(.32*exp(-32.*gap)+.35*exp(-112.*abs(radius-gap)));
}
vec3 redSky(vec3 d){
    float mu=max(.0,dot(d,localDwarf));
    return stars(remoteBasis*d,2)*(.822-.73*pow(mu,22.))+dwarfDisc(d,localDwarf);
}
vec3 redAir(vec3 d){
    float up=max(0.,d.y);
    float mu=dot(d,localDwarf);
    float forwardSun=max(.0,mu);
    float lift=localDwarf.y;
    float day=smoothstep(-.188,.154,lift);
    float sunUp=smoothstep(-.035,.003,lift);
    float density=exp(-max(0.,eye.y)*.000132);
    float horizon=exp(-up*7.);
    float depth=density*inversesqrt(.011+up*up);
    vec3 transmission=exp(-vec3(.118,.16,.206)*depth);
    float sunColumn=density*inversesqrt(.0086+max(0.,lift)*max(0.,lift));
    vec3 insolation=exp(-vec3(.081,.153,.264)*sunColumn);
    // Clear, dark zenith above a shallow aerosol layer. The dust
    // forward lobe follows the local star and thickens at grazing angles.
    float phase=.58+.41*mu*mu;
    float aureole=pow(forwardSun,8.)+.67*pow(forwardSun,153.);
    vec3 dusk=vec3(.012,.016,.048);
    vec3 gas=mix(dusk,vec3(.358,.372,.589),day);
    vec3 scatter=gas*phase+day*insolation*vec3(.858,.671,.413)*(.43+.71*aureole);
    vec3 light=(1.-transmission)*scatter;
    if(horizon>.003){
        vec2 p=d.xz/max(.061,.056+up);
        float strata=fb(p*.037+cirrus)+.39*fb(p*.124+cirrus*2.1);
        vec3 dust=mix(vec3(.039,.036,.074),vec3(.742,.351,.202),day);
        light+=dust*horizon*density*(.334+.474*strata+.28*aureole);
    }
    float veil=day*density;
    float visible=(.96-.851*veil)*(1.-.772*veil*forwardSun*forwardSun);
    vec3 field=stars(remoteBasis*d,2);
    // Bright neighbouring stars break through the dust before the diffuse field.
    float glints=smoothstep(.153,.68,max(field.r,max(field.g,field.b)));
    vec3 direct=dwarfDisc(d,localDwarf)*sunUp;
    direct+=day*insolation*vec3(.939,.332,.096)*(.29*pow(forwardSun,49.)+.592*pow(forwardSun,486.));
    return light+transmission*(direct+field*(visible+.126*glints*veil));
}
// The terrestrial branch is resolved exactly once in flight(). Reached
// through an alien mouth, side zero observes Saturn via gateSky().
vec3 cosmos(vec3 d,int side){return side==1?lens(d):redSky(d);}
#include "air.glsl"
vec3 globe(vec3 d,vec3 p,int side,vec3 ro){
    vec3 rel=p-ro;
    float t=dot(rel,d);
    float b=length(rel-t*d);
    vec3 ld=side==1?hole:side==2?normalize(vec3(.21,.14,1.)):solarAxis;
    vec3 haze=side==2?vec3(.825,.328,.142):side==1?vec3(.55,.261,.097):vec3(.154,.53,.95);
    if(t<=0. || b>rad){
        vec3 bg=cosmos(d,side);
        if(t>0.)bg+=haze*exp(-max(b-rad,0.)*.35)*.42*smoothstep(0.,45.,t);
        return bg;
    }
    vec3 n=(d*(t-sqrt(max(0.,rad*rad-b*b)))-rel)/rad;
    vec3 loc=vec3(n.y,-n.z,n.x);
    vec2 q=sphereUV(loc);
    vec2 wind=q*vec2(3.,5.)+vec2(time*.00043,0.)+.044*textureLod(noiseMap,q*1.4,0.).rg;
    float cloud=.7*fb(wind)+.2*fb(wind*3.7)+.1*fb(wind*11.);
    float l=max(dot(n,ld),0.);
    vec3 rgb=exoColor(side==2?12:10,exoHeight(loc),loc);
    rgb=mix(rgb,vec3(.887,.91,.94),smoothstep(.506,.71,cloud)*(side==2?.17:.41));
    rgb*=.21+min(1.,l*1.52);
    rgb+=haze*pow(saturate(b/rad),48.)*(.22+.54*l);
    rgb+=vec3(.87,.67,.5)*pow(max(0.,dot(reflect(d,n),ld)),87.)*.4;
    return rgb;
}
// Complete elliptic integral K by four arithmetic-geometric means.
float elliptic(float k){
    float a=1.,b=sqrt(max(1.e-6,1.-k*k));
    for(int j=0;j<4;j++){float c=sqrt(a*b);a=.5*(a+b);b=c;}
    return PI*.5/a;
}
vec3 gateSky(vec3 d);
vec3 flight(vec3 ray,vec3 ro){
    vec3 a=mouth-ro;
    float separation=max(.0001,length(a));
    vec3 axis=a/separation;
    float co=dot(ray,axis);
    vec3 tangent=ray-axis*co;
    float b=length(tangent)*separation/throat;
    vec3 body=planet-ro;
    // Near-side occultation of Earth and gate by the lunar limb.
    if(world==0 && groundMoon.w>.012 && dot(ray,groundMoon.xyz)>0. &&
       length(body)*groundMoon.w>rad*.27272 &&
       length(cross(ray,groundMoon.xyz))<groundMoon.w) {
        return moonDisc(ray,vec3(.003,.005,.009),1.);
    }
    if(world==0)return earthRadiance(ray,body,length(body-ray*dot(body,ray)),dot(body,ray));
    float along=dot(body,ray),gap=rad*rad-dot(body,body)+along*along;
    bool occulted=along>0. && gap>0. && along-sqrt(max(0.,gap))<separation*co-throat;
    int source=world;
    vec3 path=ray,observer=ro;
    float rim=0.;
    if(co>0. && b<=5. && !occulted){
        vec3 t=normalize(tangent+vec3(1.e-8));
        float alpha=acos(clamp(co,-1.,1.));
        if(b<1.){
            float farWeight=smoothstep(1.,1.85,separation/throat);
            float theta=mix(alpha,2.*b*elliptic(b)-alpha,farWeight);
            vec3 side=normalize(cross(axis,abs(axis.y)<.995?vec3(0,1,0):vec3(0,0,1)));
            vec3 transported=t-2.*dot(t,side)*side;
            path=transported*sin(theta)-axis*cos(theta);
            observer=mouth-axis*(throat+.2);
            source=other;
        }else{
            float theta=alpha-(2.*elliptic(1./b)-PI)*(1.-smoothstep(2.,5.,b));
            path=axis*cos(theta)+t*sin(theta);
        }
        float ring=abs(b-1.);
        rim=.16*exp(-ring*26.)+.86*exp(-ring*265.);
    }
    // One evaluation of the resolved sky regardless of which path was selected.
    return (source==0?gateSky(path):globe(path,planet,source,observer))+vec3(.61,.84,1.)*rim;
}
#include "horizon.glsl"
float solarDay(){return smoothstep(-.151,.207,sun.y);}
float dusk(){return smoothstep(-.215,-.035,sun.y)*(1.-smoothstep(.015,.245,sun.y));}
// A low-amplitude unresolved crater field supplements the measured slopes.
// The fine pattern is fixed to the Moon and fades below a screen pixel.
vec3 bowl(vec2 p,float footprint){
    vec2 id=floor(p);
    vec3 a=fract(vec3(id.xyx)*vec3(.1031,.1030,.0973));
    a+=dot(a,a.yzx+33.33);
    vec3 v=fract((a.xxy+a.yzz)*a.zyx);
    float r=.017+.241*v.z*v.z*v.z*v.z*v.z;
    vec2 q=(fract(p)-(.04+1.28*r+v.xy*(.92-2.56*r)))/r;
    q+=.089*vec2(q.y*v.x,q.x*v.y);
    float d=length(q);
    float rim=exp(-79.*(d-.934)*(d-.934));
    float grade=(1.-smoothstep(.51,.984,d))*.291-6.52*(d-.934)*rim;
    return vec3(q*grade,rim*.083-.069*(1.-smoothstep(.44,1.,d)))*
        (1.-smoothstep(.16,.66,footprint/r))*smoothstep(.022,.087,r)*(.18+.82*v.x);
}
vec3 lunarGround(vec3 n,vec3 light,vec3 view,float cell){
    vec2 st=sphereUV(n);
    st.x=1.-st.x;
    float inc=max(0.,dot(n,-view));
    float level=log2(max(.33,cell))+.52*log2(1./max(.07,inc))-float(selene);
    float albedo=textureLod(overflight,vec3(st,0.),level).r;
    vec2 slope=(vec2(textureLod(overflight,vec3(st,1.),level).r,textureLod(overflight,vec3(st,2.),level).r)*255.-128.)/235.;
    if(cell<.86){
        vec2 xy=st*vec2(4096.,2048.);
        vec3 fine=bowl(xy*.27,cell*.27)+.88*bowl(xy*.62+1.4,cell*.62)+.64*bowl(xy*1.8,cell*1.8);
        fine.xy+=.175*(vec2(fb(xy*.051),fb(xy*.069+17.))-.48)+.11*(vec2(fb(xy*.238),fb(xy*.159+2.))-.48);
        float fade=(1.-smoothstep(.23,.86,cell))*smoothstep(.11,.66,length(n.xz));
        slope+=fine.xy*fade*.67;
        albedo+=fade*(fine.z+.083*(fb(xy*.013)-.49)+.119*(fb(xy*.4)-.48));
    }
    vec3 east=normalize(vec3(n.z,0.,-n.x)+vec3(1.e-7));
    vec3 north=cross(n,east);
    vec3 normal=normalize(n-1.29*(east*slope.x+north*slope.y));
    float lit=max(dot(normal,light),0.);
    float horizon=smoothstep(-.071,.014,dot(n,light));
    float reflectance=clamp((albedo-.47)*1.078+.089,.078,.935);
    float sun=horizon*(.47*lit+.76*lit/(lit+inc+.178));
    return reflectance*(vec3(.097,.114,.143)*(.44+.56*max(0.,n.x))+vec3(1.,.965,.923)*sun*1.67);
}
// A perspective ray hit from the actual pilot position is essential near
// the Moon. The distant phase still needs just one filtered albedo lookup.
vec3 moonDisc(vec3 d,vec3 background,float scale){
    float a=dot(d,groundMoon.xyz);
    float angular=groundMoon.w;
    if(a<=0. || 1.-a*a>angular*angular*1.15+.000356)return background;
    if(angular>.012){
        float pixel=2.*fov.y/resolution.y;
        float b=length(d-groundMoon.xyz*a);
        float cover=1.-smoothstep(-pixel*.6,pixel*.6,b-angular);
        if(cover<=0.)return background;
        float h=sqrt(max(0.,angular*angular-b*b));
        float t=(1.-angular*angular)/max(.001,a+h);
        vec3 n=normalize(t*d-groundMoon.xyz);
        mat3 frame=transpose(lunarBasis);
        float lod=max(0.,log2(244.46*pixel*t/angular));
        vec3 rock=selene>=0?lunarGround(frame*n,frame*solarAxis,frame*d,651.899*pixel*t/angular):
            planetSurface(13,frame*n,frame*solarAxis,frame*d,lod);
        rock+=vec3(.018,.022,.034)*smoothstep(-.8,.36,dot(n,lunarBasis[0]));
        return mix(background,rock,cover*scale);
    }
    vec3 tangent=(d-groundMoon.xyz*a)/max(.0001,groundMoon.w);
    float r2=dot(tangent,tangent);
    float px=clamp(2.*fov.y/(max(.0001,groundMoon.w)*resolution.y),.04,.97);
    if(r2>1.+2.*px)return background;
    float z=sqrt(max(0.,1.-r2));
    vec3 n=tangent-groundMoon.xyz*z;
    vec3 x=normalize(cross(groundMoon.xyz,abs(groundMoon.y)>.99?vec3(0,0,1):vec3(0,1,0)));
    vec3 local=vec3(z,dot(n,cross(x,groundMoon.xyz)),dot(n,x));
    vec2 st=sphereUV(local);
    vec3 rock=mapColor(8,vec2(1.-st.x,st.y),log2(244.46*px));
    float lit=smoothstep(-.025,.104,dot(n,solarAxis));
    vec3 surface=(rock*1.34+.22)*mix(vec3(.023,.056,.112),vec3(.948,.986,1.08),lit);
    return mix(background,surface,scale*(1.-smoothstep(1.-px,1.+px,r2)));
}
// The two channels hold opacity and light integrated over the layer.
// Follow the bank between refreshes, keeping the sun and moon subpixel.
uniform vec4 skyWarp,skyNext;
uniform vec2 skyMix;
vec2 domeSample(vec3 d,vec4 shift){
    vec2 p=d.xz+shift.xz*d.y;
    p/=abs(p.x)+abs(p.y)+shift.y*d.y;
    vec2 xy=.5+.5*vec2(p.x+p.y,p.x-p.y);
    vec2 st=clamp(xy,skyMix.y,1.-skyMix.y);
    return textureLod(skyC,vec2(st.x,st.y*.5+shift.w),0.).rg;
}
vec3 coastalSky(vec3 d,vec3 sky,float day,float warm,float mu,inout float direct){
    float u=max(.0001,d.y);
    float vis=airMass.w*smoothstep(.003,.081,u);
    if(vis<.001)return sky;
    vec2 light=domeSample(d,skyWarp);
    if(skyMix.x>0.)light=mix(light,domeSample(d,skyNext),skyMix.x);
    float veil=airMass.x;
    float grey=smoothstep(.36,.97,veil);
    float arc=mu*mu;arc*=arc*mu;
    float daylight=smoothstep(-.237,.129,sun.y);
    vec3 blue=mix(vec3(.067,.135,.223),vec3(.585,.657,.734),daylight);
    vec3 alt=mix(blue,vec3(.723,.727,.732)*daylight+.021,.74*grey);
    sky=mix(sky,alt,vis*(.27*airMass.y+.38*grey));
    // Very thin high clouds cross the lower bank at a faster speed.
    vec2 high=cirrus+d.xz*(toShell(7400.+cloudBank.z,u)/114688.);
    float curl=fb(high)-.524;
    float crystal=fb(mat2(1.,1.,-1.,5.)*high+curl*.051);
    float frost=smoothstep(.474,.787,crystal+.6*curl)*(.139+.409*veil);
    vec3 clearTop=mix(vec3(.139,.175,.233),vec3(.961,.966,.982),daylight);
    clearTop=mix(clearTop,vec3(.967,.611,.415)*(.67+.48*arc),warm);
    sky=mix(sky,clearTop,frost*vis*(1.-grey*.63));
    float weight=vis*light.x;
    direct*=1.-weight;
    float rim=clamp(light.y/max(.014,light.x),.0,1.);
    float halo=1.-light.x;
    float bright=clamp(.116+.924*rim+.103*halo+.082*mu-.066*grey,.0,1.);
    vec3 base=mix(vec3(.361,.443,.549),vec3(.351,.396,.461),grey);
    vec3 cap=mix(vec3(1.014,1.002,.986),vec3(.882,.897,.908),grey);
    vec3 cloud=mix(base,cap,bright);
    cloud+=vec3(1.,.904,.759)*arc*(.067+.42*halo);
    cloud=mix(vec3(.064,.094,.142)*(.72+.56*bright),cloud,daylight);
    vec3 rose=mix(vec3(.213,.212,.304),vec3(.793,.412,.248),.46*bright+.45*arc);
    rose+=vec3(.691,.347,.143)*rim*(.31+.69*arc);
    cloud=mix(cloud,rose,warm*(.95-.163*grey));
    cloud=mix(groundAir(d,sun,day,warm),cloud,smoothstep(.016,.342,u));
    return mix(sky,cloud,weight);
}
vec3 daylight(vec3 d){
    float up=saturate(d.y);
    float mu=clamp(dot(sun,d),0.,1.);
    float day=solarDay(),warm=dusk();
    float horizonBand=exp(-6.1*up);
    vec3 zenith=site==0?mix(vec3(.132,.336,.564),vec3(.43,.532,.648),airMass.y):vec3(.115,.389,.671);
    vec3 horizon=vec3(.829,.897,.913);
    vec3 sky=mix(horizon,zenith,pow(up,.43));
    sky+=vec3(1.,.73,.47)*(.38*pow(mu,9.)+.48*pow(mu,79.));
    vec3 dark=vec3(.013,.034,.087)+vec3(.076,.105,.149)*horizonBand;
    if(day<.986&&up>.015){
        float through=smoothstep(.017,.293,up)*(1.-smoothstep(-.174,.015,sun.y));
        dark+=stars(starBasis*d,0)*through*(site==3?.92:.55);
    }
    sky=mix(dark,sky,day);
    float arc=pow(mu,5.);
    vec3 sunset=mix(vec3(.199,.241,.429),vec3(.975,.408,.151),clamp(horizonBand*1.24+.33*arc,0.,1.));
    sunset+=vec3(.6,.387,.164)*(1.35*horizonBand+.126)*arc;
    sky=mix(sky,sunset,warm*(.64+.35*arc));
    if(site==0)sky=mix(groundAir(d,sun,day,warm),sky,smoothstep(0.,.092,up));
    float moonDot=max(dot(groundMoon.xyz,d),0.);
    sky+=vec3(.235,.32,.44)*(.17*pow(moonDot,221.)+.37*pow(moonDot,4231.))*(1.-day)*up;
    sky=moonDisc(d,sky,(1.-day*.91)*smoothstep(.008,.124,up));
    float direct=1.;
    if(site==0)sky=coastalSky(d,sky,day,warm,mu,direct);
    else if(up>.008){
        vec2 local=d.xz/(up+.031)*.086+vec2(0.,.037);
        vec2 q=local+vec2(weather.x,0.);
        float w=fb(local*.56+weather.yz);
        float v=fb(q+w*.12);
        float m=.74*v+.26*fb(local*2.51+vec2(weather.w,0.)+.025*w);
        float cover=smoothstep(.469,.65,m)*smoothstep(.008,.085,up);
        float shade=fb(q+w*.12+sun.xz*.008);
        float rim=saturate((v-shade)*4.);
        vec3 cloud=mix(vec3(.63,.72,.813),vec3(1.,.993,.936),saturate(.48+rim-m*.31+mu*.4));
        cloud*=mix(vec3(.087,.143,.229),vec3(1.),day);
        cloud=mix(cloud,vec3(.44,.31,.445)*(.87-w*.58)+vec3(.873,.382,.14)*(.29*mu+rim+.12)*(.27+.73*arc),warm);
        sky=mix(sky,cloud,cover*.84);
        sky+=.18*vec3(1.,.88,.71)*rim*cover*day;
    }
    if(site==0){
        vec3 knee=max(sky-.834,vec3(0.));
        sky-=knee*knee/(knee+.178);
    }
    vec3 disc=mix(vec3(1.,.394,.128),vec3(1.,.86,.63),smoothstep(.014,.213,sun.y));
    sky+=direct*disc*((site==0?.37:.82)*pow(mu,site==0?2230.:1250.)+1.6*smoothstep(.99998,.999995,mu))*smoothstep(-.031,.035,sun.y);
    return sky;
}
vec3 air(vec3 d){
    if(world==0)return daylight(d);
    if(world==2){
        // Below the ridge silhouette the high altitude view looks down
        // on dusty plains, even after the streamed height rings run out.
        if (d.y<-.003) {
            float range=max(53.,eye.y)/max(.003,-d.y);
            vec2 p=(skyPosition+d.xz*range)*.00027;
            float ridge=abs(fb(p+fb(p*.51)*.33)-.47);
            float light=fb(p*4.17)+ridge*.87;
            vec3 floorCol=mix(vec3(.27,.066,.035),vec3(.73,.267,.092),light);
            vec3 haze=vec3(.744,.354,.205)+vec3(.23,.131,.077)*pow(max(0.,dot(sun,d)),6.);
            return mix(floorCol,haze,.49+.51*smoothstep(1510.,5790.,range))*mix(vec3(.062,.089,.17),vec3(1.),smoothstep(-.188,.154,sun.y));
        }
        return redAir(d);
    }
#ifdef SKY_TIDE
    vec2 angle=sphereUV(d);
    vec3 dusk=textureLod(skyC,vec2(angle.x,angle.y*2.-1.),0.).rgb;
#else
    vec3 dusk=lens(d);
#endif
    vec3 sky=mix(dusk,vec3(.435,.31,.249),.29*exp(-max(d.y,0.)*13.));
    float edge=.006+.03*smoothstep(40.,670.,eye.y);
    return mix(vec3(.246,.238,.27),sky,smoothstep(-.002,edge,d.y));
}
vec3 mountain(vec3 sky,vec3 d){
    // The Earth horizon follows the streamed relief. Keep the panoramic
    // ridges only for sites with their own mountain backdrop.
    if(world==0&&site==0)return sky;
    float slope=d.y/max(.01,length(d.xz));
    float scale=site==3?mix(.94,.42,smoothstep(74.,479.,eye.y)):world==0?.39:world==2?mix(.71,.40,smoothstep(20.,119.,eye.y)):.23;
    if(world==1)scale*=.23+.76*smoothstep(.24,.96,abs(d.x));
    float altitude=max(0.,eye.y);
    if(site==3)altitude*=.386;
    else if(site==2)altitude*=.56;
    float pitch=(slope/scale+.19+.00031*altitude)/.99;
    if(site==3)pitch+=.227*smoothstep(119.,799.,eye.y);
    if(pitch>1. || pitch<.01 || altitude>910.)return sky;
    float heading=site==3?.504:site==2?.773:.31+.23*float(site);
    vec2 st=vec2(sphereUV(d).x+heading,pitch);
    // Never let a multi-continental trip fold the cylindrical panorama
    // over itself. The maximum azimuth derivative of the offset is < 0.43.
    vec2 p=(site==2||site==3)?skyPosition:eye.xz;
    st.x+=dot(p,vec2(-d.z,d.x))*.000027*inversesqrt(1.+dot(p,p)/6250000.);
    vec4 m=textureLod(relief,st,clamp(log2(2060./resolution.x),0.,1.7));
    if(m.a<.001)return sky;
    vec3 t=m.rgb/max(m.a,.04);
    float light=t.r;
    vec3 stone=vec3(.139,.166,.228)+vec3(.538,.50,.39)*light;
    vec3 snowC=vec3(.273,.389,.588)+vec3(.686,.555,.418)*light;
    vec3 tint=world==2?vec3(.756,.296,.152):world==1?vec3(.428,.32,.284):vec3(.791,.87,.974);
    if(world==1){stone=vec3(.054,.069,.103)+vec3(.229,.11,.05)*light;snowC=vec3(.167,.235,.346)+vec3(.842,.545,.28)*light;}
    if(world==2){stone=vec3(.29,.119,.064)+vec3(.57,.32,.185)*light;snowC=vec3(.414,.346,.386)+vec3(.65,.567,.551)*light;}
    float ribs=(fb(st*vec2(28.,5.))-.5)*.26;
    float cap=world==2?smoothstep(.073,.212,slope/scale+.126*ribs):1.;
    vec3 color=mix(stone,snowC,saturate(t.g*1.13+ribs)*cap)*(1.+ribs*.38);
    float fog=clamp((.12+.29*t.b+.23*(1.-smoothstep(.06,.44,slope/scale)))*(site==3?.69:1.),0.,.69);
    if(world==2){
        float day=smoothstep(-.188,.154,sun.y);
        fog=.18+fog*.65;
        color*=mix(vec3(.096,.151,.257),vec3(.867,.855,.904),day);
        tint=mix(vec3(.051,.067,.103),vec3(.619,.359,.278),day);
        float glare=pow(max(0.,dot(sun,d)),6.);
        color*=1.-.27*glare*day;
        tint+=vec3(.282,.144,.086)*day*glare;
        fog+=.152*day+.17*glare;
    }
    if(site==3){
        fog=clamp(.059+.42*t.b+.31*(1.-smoothstep(-.065,.37,slope)),.0,.75);
        float layer=fb(vec2(st.x*7.43,st.y*.85)+vec2(-fogDrift,.25));
        fog+=.34*smoothstep(.51,.758,layer)*(1.-smoothstep(.22,.356,slope));
    }
    if(world==0){
        float warmth=dusk(),day=solarDay();
        vec3 influence=mix(vec3(.148,.221,.341),vec3(1.),day);
        color*=influence+vec3(.842,.233,.046)*(warmth*(.31+.69*light));
        tint=mix(vec3(.069,.103,.197),tint,day);
        tint+=vec3(.613,.275,.131)*warmth;
    }
    float extent=m.a*(1.-smoothstep(250.,910.,altitude));
    if(site==2 || site==3)extent*=smoothstep(.012,.118,pitch);
    return mix(sky,mix(color,tint,min(.89,fog)),extent);
}
vec3 openSky(vec3 d){
    return mountain(air(d),d);
}
// The upward field of view through a water-air interface is compressed
// into Snell's window. Outside it, the interface is a mirror.
vec3 fromBelow(vec3 ray){
    vec3 dark=world==1?vec3(.024,.146,.199):vec3(.026,.198,.213);
    if(ray.y<-.09) return dark*(.671+.31*ray.y);
    vec2 pos=eye.xz+ray.xz*min(42.,dive.y/max(.12,ray.y));
    vec2 wave=texture(noiseMap,pos*.019+time*vec2(.021,-.011)).rg-.5;
    wave+=.47*(texture(noiseMap,pos*.071+time*vec2(-.028,.016)).ba-.5);
    vec3 inward=normalize(vec3(-dive.x,-1.,-dive.z)+vec3(wave.x,0.,wave.y)*.243);
    float cosine=-dot(inward,ray);
    float eta=1.333;
    float discriminant=1.-eta*eta*(1.-cosine*cosine);
    float glint=sin(4.*pos.x+time+wave.y*2.)*sin(2.7*pos.y+wave.x*4.);
    vec3 bounce=dark*(.79+.26*glint+.52*max(ray.y,0.));
    if(cosine<=0.||discriminant<=.0)return bounce;
    vec3 through=eta*ray+inward*(eta*cosine-sqrt(discriminant));
    float f=.0204+.9796*pow(1.-sqrt(discriminant),5.);
    vec3 sky=openSky(through);
    return mix(bounce,sky*vec3(.651,.87,.936),smoothstep(0.,.045,discriminant)*(1.-f));
}
// Inverse aberration takes an observed camera ray to the local stationary chart.
vec3 restDirection(vec3 d,out float factor) {
    float b2=dot(boostVelocity,boostVelocity);
    if(b2<1.e-12){factor=1.;return d;}
    float g=inversesqrt(1.-b2),p=dot(d,boostVelocity);
    factor=1./(g*(1.-p));
    return normalize(d+boostVelocity*((g-1.)*p/b2-g));
}
vec4 thermal(float octave){
    return textureLod(spectrumTable,vec2(((octave/9.+.5)*512.+.5)/513.,.5),0.);
}
vec3 shifted(vec3 rgb,float D,float temp){
    // For blackbody light D^3 B(nu/D,T) = B(nu,D*T). The other objects
    // have only three stored channels, so use a fitted colour temperature.
    if(abs(D-1.)<.0001)return rgb;
    float shift=log2(D);
    float peak=max(rgb.g,max(rgb.b,rgb.r));
    if(peak<.0001)return rgb;
    vec3 tint=rgb/peak;
    float rest=temp>0.?log2(temp/5772.):clamp((tint.b-tint.r)*1.06,-1.,1.2);
    vec4 light=thermal(rest+shift);
    float exposure=temp>0.?light.a-thermal(rest).a:3.*shift;
    float blend=smoothstep(.0,.84,abs(shift))*(temp>0.?.985:.722);
    vec3 color=mix(tint,light.rgb,blend);
    // The cockpit display has limited range. Retain contrast on a luminous
    // disk and compress extreme exposures before the 8-bit framebuffer.
    float gain=exp2(clamp(exposure,-14.,14.)*mix(.27,.13,smoothstep(.19,.48,peak)));
    float outPeak=peak*gain/(1.+max(0.,gain-1.)*(.37+.62*peak));
    if(temp>0.){
        float lum=dot(rgb,vec3(.24,.65,.11));
        float value=.23*peak+.77*lum;
        float response=exposure<0.?gain:1.+.19*(1.-1./gain);
        outPeak=mix(outPeak,.985*(1.-exp(-value*1.62))*response,smoothstep(.0,.91,abs(shift)));
    }
    return color*outPeak;
}
vec3 deepFlight(vec3 d,out float temperature) {
    temperature=0.;
    vec3 eq=vec3(d.x,.917482*d.y-.397777*d.z,-.397777*d.y-.917482*d.z);
    vec3 col=world==0?visor(d,opticalField(eq,d)):stars(d,world);
#ifdef SKY_CRUISE
    if(world==1) col=travellingLens(d);
#endif
    for(int i=0;i<bodyCount;i++) {
        vec4 body=systemBody[i];
        float mu=dot(d,body.xyz);
        if(mu<=0.)continue;
        float r=body.w;
        int planetID=int(bodySun[i].w+.5);
        bool star=planetID==0||planetID==11;
        vec3 t=d-mu*body.xyz;
        float spread=length(t);
        float cutoff=star?5.5:planetID==6?2.4:1.03;
        float px=resolution.y*.5/fov.y;
        if(spread>max(3./px,cutoff*r))continue;
        if(r*px<.76 && !star) {
            col+=vec3(.956,.872,.724)*exp(-spread*spread*px*px*.53)*clamp(r*px,.25,1.);
            continue;
        }
        vec3 x=normalize(cross(body.xyz,abs(body.y)<.99?vec3(0.,1.,0.):vec3(1.,0.,0.)));
        vec3 y=cross(x,body.xyz);
        vec2 p=vec2(dot(t,x),dot(t,y))/max(1.e-9,r);
        vec3 light=bodySun[i].xyz,northern=body.xyz;
        if(planetID==13||planetID==3||planetID==4){
            mat3 f=transpose(planetID==3?earthBasis:planetID==4?marsBasis:lunarBasis);
            x=f*x;y=f*y;light=f*light;northern=f*northern;
        }
        vec4 c=bodyDisc(planetID,p,light,x,y,northern,r*px);
        if(planetID==0 && length(p)<1.)
            c.rgb=mix(c.rgb,vec3(1.235,1.167,1.116),1.-smoothstep(.016,.117,r));
        if(star&&length(p)<1.47)temperature=world==0?5772.:3040.;
        else if(c.a>.5)temperature=0.;
        col=col*(1.-c.a)+c.rgb;
    }
    return col;
}
#include "throat.glsl"

// A bounded set of sources transferred by the contact solver. Branch away
// before evaluating trigonometry for all but the nearest few fragment groups.
// The two hulls leave breaking shoulders, narrow jet wash and an outer
// gravity-wave envelope. Compress the path to a tangent and signed
// curvature so the visible trail bends through the turns.
uniform int boatCount;
uniform vec4 launches[3]; // XZ waterline centre, direction of travel
uniform vec4 runout[3];   // signed across-track offsets at 10, 20, 30 m
float shipWake(vec2 p,float distanceToEye,inout vec2 slope){
    if(boatCount==0 || distanceToEye>258.)return 0.;
    float foam=0.;
    for(int j=0;j<boatCount;++j){
        vec4 item=launches[j];
        vec2 d=p-item.xy;
        if(dot(d,d)>1260.)continue;
        vec2 side=vec2(-item.w,item.z);
        float s=-dot(d,item.zw);
        if(s< -6.4 || s>30.)continue;
        float age=max(0.,s*.1);
        vec3 off=runout[j].xyz;
        float a=clamp(age,0.,1.);
        float bend=a*a*off.x;
        if(age>1.)bend=mix(off.x,off.y,clamp(age-1.,0.,1.));
        if(age>2.)bend=mix(off.y,off.z,age-2.);
        float x=dot(d,side)-bend;
        if(abs(x)>4.7+.37*s) continue;
        float taper=runout[j].w*(1.-smoothstep(12.,30.,s))*smoothstep(-5.9,-4.26,s);
        vec2 noise=textureLod(noiseMap,p*.041+vec2(.049,-.067)*time,0.).bg-.5;
        float froth=textureLod(noiseMap,p*.121+noise*.13+vec2(.085,.112)*time,0.).r;
        float v=abs(x);
        // The 0.354 slope is tan(asin(1/3)). The thin shoulder crests
        // emerge from the bow. The aerated jets start at the transoms.
        float edge=v-1.55-.354*(s+4.5)+noise.y*.45;
        float fromProp=s-4.44;
        float wash=abs(v-1.55+noise.x*(.52+.04*s))/(.58+max(0.,fromProp)*.053);
        float bow=exp(-abs(edge)*1.91);
        float jet=smoothstep(-.76,.2,fromProp)*exp(-wash*wash);
        float ridge=smoothstep(-3.55,0.,edge)*(1.-smoothstep(.13,.88,edge));
        float front=taper*(.75*bow+.214*ridge+.625*jet);
        float crest=cos(edge*6.32+noise.x*.77);
        slope+=front*(.18*noise+.214*crest*side*sign(x)-.077*item.zw);
        float bubbles=smoothstep(.25,.887,noise.y*.56+froth+.11*noise.x);
        float broken=textureLod(noiseMap,p*.48-noise*.281-vec2(.019,.048)*time,0.).b;
        bubbles*=smoothstep(.007,.912,broken+.134*crest);
        foam+=taper*max(0.,(.091+1.17*bubbles)*(.899*jet+.72*bow)+.159*ridge*crest);
    }
    return min(1.,foam*(1.-smoothstep(155.,258.,distanceToEye)));
}
float disturbance(vec2 p, float distanceToEye, inout vec2 slope){
    if(wakeCount==0||distanceToEye>92.)return 0.;
    float foam=0.;
    for(int i=0;i<wakeCount;i++){
        vec4 wave=wake[i];
        vec2 q=p-wave.xy;
        float r=dot(q,q);
        if(wave.z<0.) {
            // Aerated annuli expand under each individual rotor. Use
            // dimensionless radius so they merge as the aircraft climbs.
            float size=-wave.z;
            if(r>size*size*12.)continue;
            float d=sqrt(max(.00001,r));
            vec2 v=q/size;
            vec2 normal=q/d;
            vec2 tangent=vec2(-normal.y,normal.x);
            float u=d/size;
            float shear=dot(wakeFlow[i],normal)*.22;
            vec2 drift=(p*.91+vec2(time*.095,-time*.158)+v*.067);
            vec3 noise=textureLod(noiseMap,drift*.086,0.).rgb-.5;
            vec3 fine=textureLod(noiseMap,v*.124+noise.gb*.14-time*vec2(.13,.19),0.).rgb-.5;
            float radius=u+.16*noise.x+.12*fine.g;
            float envelope=wave.w*(1.-smoothstep(.92,3.28,radius))*smoothstep(.09,.68,radius);
            float phase=radius*24.8-time*(16.8+3.3*wave.w)+2.*noise.g+shear;
            float band=sin(phase)+.36*sin(phase*1.624+3.*noise.b);
            slope+=envelope*(normal*(.072*band+.11*noise.x)+tangent*(.092*noise.y+.14*fine.x));
            float ridge=smoothstep(.42,1.4,band+fine.y)*smoothstep(-.015,.37,noise.z+.64*fine.y);
            foam+=envelope*(.014+.32*ridge+.055*smoothstep(.19,.45,fine.z));
            continue;
        }
        // A submerged outlet transfers momentum down its own axis. The
        // converging stream at each intake cannot draw a hull wake upstream.
        if(wave.w<0.) {
            if(r>15.) continue;
            vec2 flow=wakeFlow[i];
            vec2 f=flow*inversesqrt(max(.0001,dot(flow,flow)));
            float a=dot(f,q);
            if(a<-.12) continue;
            vec2 side=vec2(f.y,-f.x);
            float w=.114+a*.163;
            float b=dot(q,side)/w;
            if(abs(b)>2.6) continue;
            vec3 flake=textureLod(noiseMap,p*.156-flow*time*.08,0.).rgb-.5;
            b+=flake.r*.64;
            float core=exp(-b*b)*smoothstep(-.12,.24,a)*(1.-smoothstep(.55,3.8,a));
            float strength=(-wave.w)*core;
            slope+=strength*(flake.gb*.61+side*b*.34);
            foam+=strength*(.61+.51*flake.g);
            continue;
        }
        float radius=wave.z+6.;
        if(r>=radius*radius)continue;
#ifdef SKY_TIDE
        // Reuse the near-wake loop. Only a wet collider at this elevation
        // can occlude light, even when a large crest passes behind the hull.
        if(r<8. && keel[i].z>0.){
            vec4 b=keel[i];
            vec2 e=vec2(dot(q,b.xy),dot(q,b.yx*vec2(-1.,1.))*b.z);
            float dx=dot(e,e);
            float wet=1.-smoothstep(.12,1.32,abs(wavePos.y-b.w));
            contactOcclusion=max(contactOcclusion,(1.-smoothstep(.29,2.65,dx))*wet);
        }
#endif
        vec2 v=wakeFlow[i];
        float speed=length(v);
        vec2 f=v/max(.001,speed);
        float along=-dot(q,f);
        float lateral=abs(dot(q,vec2(-f.y,f.x)));
        float trail=smoothstep(.2,3.8,speed)*smoothstep(-.1,1.,along);
        vec2 uvw=q*.19+vec2(.123,-.172)*time;
        vec2 eddy=textureLod(noiseMap,uvw*.11,0.).gb-.5;
        float bubbles=fb((uvw+eddy*.2)*.46);
        float d=sqrt(max(.0001,r));
        float u=d-wave.z;
        float wakeEdge=abs(lateral-.28*along-wave.z*.51);
        float envelope=wave.w*(1.-smoothstep(0.,radius,d));
        float bow=exp(-abs(u)*2.79);
        float roll=exp(-wakeEdge*3.5)*trail;
        float phase=(mix(u,wakeEdge,trail)+.45*eddy.y)*7.-time*5.3;
        slope+=envelope*(.1*q/d*(bow+roll)*cos(phase)+.16*eddy);
        float lace=smoothstep(.33,.76,bubbles+.26*eddy.x);
        foam+=envelope*(bow*.82+roll+.21*trail*exp(-lateral*.76))*(.18+.87*lace);
    }
    return clamp(foam,0.,1.);
}
#include "ocean.glsl"
// Estimate the metres spanned by a pixel at this grazing angle. Components
// finer than the footprint transition to rough specular rather than aliasing.
vec3 water(vec3 d,vec2 coord,vec2 patchPos,vec2 localGradient){
#ifdef TIDAL_GRID
    float t=length(wavePos-eye);
    vec2 p=patchPos;
#else
    float t=(seaLevel-eye.y)/min(-.0001,d.y);
    if(world==0 && t>=19200.)return groundAir(d,sun,solarDay(),dusk());
    vec2 p=(eye+d*t).xz;
#endif
    float extent=2.*fov.y*max(1.,t)/(resolution.y*max(.085,abs(d.y)));
    float gravityA=1.-smoothstep(.84,5.1,extent);
    float gravityB=1.-smoothstep(.38,2.17,extent);
    float ripples=1.-smoothstep(.18,1.35,extent);
    vec3 phases=surfacePhases(p);
    float phase1=phases.x,phase2=phases.y;
    float gravityC=1.-smoothstep(3.,17.,extent);
    float elevation=.073*sin(phase1)*gravityA+.043*sin(phase2)*gravityB+.071*sin(phases.z)*gravityC;
#ifndef TIDAL_GRID
    p+=d.xz*elevation/min(-.085,d.y);
#endif
    vec2 wind=time*vec2(.034,.016);
    float falloff=1.-smoothstep(21.,420.,t);
    vec2 drift=texture(noiseMap,p*.00198+vec2(time*.00057,.123)).gb-.5;
    vec2 q=p+drift*1.32;
    const mat2 yaw=mat2(.831,.556,-.556,.831);
    vec2 sw=texture(noiseMap,q*.014+wind*.21).ba-.5;
    sw+=.56*ripples*(texture(noiseMap,yaw*q*.058-wind*.66).ba-.5);
    if(quality>0)sw+=.26*falloff*ripples*(texture(noiseMap,q*.146+wind*1.2).ba-.5);
    sw+=ripples*vec2(.089*sin(q.x*1.35+q.y*.77+time*1.18),.113*sin(q.y*2.32+q.x*.6+time*1.63));
    sw*=.283*(.44+.56*falloff);
    sw+=.115*(texture(noiseMap,q*.0046+wind*.145).ba-.5);
    sw+=.133*(1.-.72*falloff)*(texture(noiseMap,yaw*p*.00078+wind*.014).ba-.5);
    sw-=(gravityA*.073*cos(phase1)*vec2(.64,.32)+gravityB*.043*cos(phase2)*vec2(-.43,1.43))*(.58+.42*falloff);
    sw-=gravityC*.071*cos(phases.z)*vec2(.17,.06);
    sw+=localGradient;
    float churn=disturbance(p,t,sw);
    churn=max(churn,shipWake(p,t,sw));
#ifdef TIDAL_GRID
    if(whitewater>.005){
        // A burst leaves a world-space trail even after the nozzle turns.
        // The vertex shader already fetched the mask with the wave height.
        vec2 lace=p*.176+wind*.46+sw*.052;
        float cells=fb(lace)+.41*fb(lace*3.17-wind);
        float fizz=smoothstep(.42,1.08,cells+.172*whitewater);
        churn=max(churn,min(.965,whitewater*(.194+1.32*fizz)));
        sw+=whitewater*vec2(cells-.72,.49-fizz)*.26;
    }
#endif
    vec3 n=normalize(vec3(sw.x,1.,sw.y));
    vec3 reflected=reflect(d,n);
    reflected.y=abs(reflected.y);
    vec3 sky=openSky(reflected);
    if(quality>0){
        vec4 above=texture(mirrorMap,clamp(coord+sw*vec2(.09,.34),.001,.999));
        sky=sky*(1.-above.a)+above.rgb;
    }
    vec3 deep=world==0?mix(vec3(.009,.144,.182),vec3(.182,.211,.179),airMass.z):vec3(.013,.057,.092);
    float shadowing=world==0?shadowCloud(d*t,sun):0.;
    float strength=world==0?mix(.245,1.-.37*shadowing,solarDay()):1.;
    deep*=strength;
    float f=world==0?.051+.916*pow(1.-saturate(-dot(d,n)),4.38):.105+.875*pow(1.-saturate(-dot(d,n)),world==1?1.7:3.6);
    vec3 waterColor=mix(deep*(1.+.31*sw.y),sky,f);
    float glint=pow(max(0.,dot(reflected,sun)),mix(94.,465.,ripples))*(.35+.65*ripples);
    waterColor+=vec3(1.,.832,.587)*glint*(world==0?.87*(1.-.96*shadowing)*smoothstep(-.005,.11,sun.y):.17);
    if(world==0){
        waterColor+=vec3(.026,.049,.043)*strength*falloff*fb(p*.044+wind);
        float lunar=.5*(1.-dot(solarAxis,groundMoon.xyz));
        float shine=pow(max(0.,dot(reflected,groundMoon.xyz)),820.);
        waterColor+=vec3(.52,.679,.925)*shine*lunar*(1.-solarDay())*smoothstep(-.03,.12,groundMoon.y);
    }
    waterColor=mix(waterColor,vec3(.67,.82,.79)*strength,churn);
    float edge=world==0?(portDistance>310.?100.:abs(p.x+7.)):max(abs(p.x)-8.,abs(p.y)-22.);
    if(edge<1.43 && t<90.){
        float foam=smoothstep(.52,.77,fb(p*.16+wind)+elevation)*exp(-max(.0,edge)*2.8);
        waterColor+=strength*foam*(world==0?vec3(.58,.66,.69):vec3(.24,.18,.11));
    }
    vec3 haze=world==0?mix(vec3(.081,.122,.218),vec3(.80,.87,.89),solarDay())+dusk()*vec3(.512,.194,.078):vec3(.246,.238,.27);
    if(world==0)return mix(waterColor,groundAir(d,sun,solarDay(),dusk()),groundMist(t,0.));
    return mix(waterColor,haze,smoothstep(550.,2800.,t));
}
#ifdef TIDAL_GRID
void main() {
    vec3 ray=wavePos-eye;
    float dist=length(ray);
    ray/=dist;
    if(world==0){
        pixel=vec4(water(ray,gl_FragCoord.xy/resolution,wavePos.xz,waveNormal.xz),1.);return;
    }
    vec2 p=wavePos.xz;
    vec2 wind=time*vec2(.026,.016);
    float nearField=1.-smoothstep(25.,291.,dist);
    vec2 flow=texture(noiseMap,p*.0027+wind*.041).gb-.5;
    vec2 local=p+flow*1.25;
    vec2 swell=texture(noiseMap,local*.0052+wind*.143).ba-.5;
    vec2 small=texture(noiseMap,local*.016+wind*.241).ba-.5;
    small+=.63*(texture(noiseMap,local*.061-wind*.39).ba-.5)*nearField;
    // Crossed wave packets with spatially varying phase. The short ripples
    // vanish with distance so grazing highlights don't become a moire pattern.
    float phase=dot(local,vec2(.63,.27))-time*2.61+2.3*flow.x;
    float phaseB=dot(local,vec2(-.49,1.62))-time*4.09+1.7*swell.y;
    float phaseC=dot(local,vec2(1.27,-.57))-time*3.72+2.7*flow.y;
    vec2 travelling=.044*vec2(.63,.27)*cos(phase)+.028*vec2(-.49,1.62)*cos(phaseB)
                    +.031*vec2(1.27,-.57)*cos(phaseC);
    vec2 ripple=small*(.106+.18*nearField)+.164*swell-travelling*(.19+.81*nearField);
    ripple+=vec2(.028*cos(dot(p,vec2(.22,-.18))-time*1.76),
                 .025*sin(dot(p,vec2(.15,.26))-time*1.68));
    float churn=max(disturbance(p,dist,ripple),whitewater*.97);
    vec3 n=normalize(waveNormal+vec3(ripple.x,0.,ripple.y));
    vec3 reflected=reflect(ray,n);
    reflected.y=abs(reflected.y);
    vec3 sky=openSky(reflected);
    if(quality>0 && breaker.y<.19){
        vec4 above=texture(mirrorMap,clamp(gl_FragCoord.xy/resolution+ripple*vec2(.076,.29),.001,.999));
        sky=mix(sky,above.rgb,above.a*(1.-smoothstep(.014,.19,breaker.y)));
    }
    float fres=.044+.941*pow(1.-saturate(-dot(ray,n)),2.68);
    vec3 deep=mix(vec3(.009,.066,.089),vec3(.042,.216,.24),saturate(breaker.y*.96+.15));
    vec3 color=mix(deep*(.92+.28*small.y),sky,fres);
    float scatter=pow(saturate(dot(ray,sun)),5.)*breaker.y;
    float lightLeak=smoothstep(.27,.86,breaker.y)*(.59+.34*flow.x+.25*swell.y);
    color+=vec3(.028,.275,.281)*lightLeak;
    color+=vec3(.387,.206,.078)*scatter*lightLeak;
    vec2 st=vec2(p.x*.035,p.y*.026+time*.21+wavePos.y*.029);
    float swash=fb(st*.33+small*.06)*.45+.55*fb(st+small*.079);
    float fil=fb(p*.12+wind*.28+swash*.092);
    float crest=smoothstep(.49,.91,breaker.x*.72+.48*swash+.23*fil-.10);
    float curling=fb(vec2(p.x*.052+.024*swash,wavePos.y*.012-time*.093)+.021*small);
    float bubbles=fb(st*2.84+vec2(.097*swash,-.035*time)+swell*.09);
    float streak=smoothstep(.62,.87,curling*.75+bubbles*.3+fil*.19)*
                    smoothstep(.44,.82,breaker.y)*smoothstep(7.,29.,tide.y);
    float spray=smoothstep(.72,.98,breaker.y*.46+.38*swash+.36*fil+.072*small.r)*smoothstep(3.,30.,tide.y);
    float froth=saturate(churn*(.28+fil)+crest*(.32+.66*fil)+spray*.73+.58*streak);
    // Advect torn strands of foam over the flooded basalt. The contact line
    // follows the same height field as the terrain mesh, including backwash.
    if(max(abs(p.x),abs(p.y))<252. && dist<238.){
        float depth=wavePos.y-textureLod(earthRaster,p/514.+.5,0.).r;
        float ramp=smoothstep(.12,3.72,wavePos.y-seaLevel);
        float bank=1.-smoothstep(.13,1.43+4.05*ramp,depth+small.y*.55);
        float lip=1.-smoothstep(.09,.58+ramp*.62,depth+.27*small.x);
        float breakerFoam=ramp*(1.-smoothstep(17.,61.,p.y))*
                          (1.-smoothstep(6.,23.,depth))*(1.-smoothstep(22.,53.,abs(p.x)));
        vec2 u=p*vec2(.223,.115)+vec2(.016,.247)*time+small*.119+vec2(.14,-.37)*bubbles;
        vec2 ragged=texture(noiseMap,u*.221).gb;
        float fray=.41*ragged.x+.21*ragged.y+.26*fil+.12*bubbles;
        float lace=1.-smoothstep(.017,.145,abs(fray-.527));
        float surge=bank*(.093+.385*ramp)+.384*lip+.555*breakerFoam;
        float air=smoothstep(.448,.807,fray+.125*surge+.14*small.y);
        froth=max(froth,saturate((.763*air+.359*lace+.056)*surge+
                 .085*lip*ramp)*(1.-smoothstep(86.,230.,dist)));
        color+=vec3(.015,.097,.119)*breakerFoam*(1.-froth);
    }
    color=mix(color,vec3(.882,.904,.875)*(.54+.48*swash)+vec3(.32,.156,.03)*scatter,froth);
    color+=vec3(1.,.86,.691)*.32*pow(saturate(dot(reflected,sun)),327.);
#ifdef SKY_TIDE
    color*=1.-.63*contactOcclusion;
#endif
    color=mix(color,vec3(.205,.237,.265),smoothstep(520.,1930.,dist));
    float edge=length(p)/1310.;
    if(edge>.61)
        color=mix(color,water(ray,gl_FragCoord.xy/resolution,p,vec2(0.)),smoothstep(.61,.97,edge));
    if(alt>0.)color=mix(color,air(ray),smoothstep(0.,.29,alt));
    pixel=vec4(color,1.);
}
#else
void main(){
    vec3 ray=normalize(camera*vec3((uv*2.-1.)*fov,1.));
#if defined(SKY_GLOSS)
    float az=(uv.x-.5)*(2.*PI),lat=uv.y*(.5*PI);
    vec3 incoming=vec3(cos(az)*cos(lat),sin(lat),sin(az)*cos(lat));
    pixel=vec4(lens(incoming),1.);
#elif defined(SKY_TUNNEL)
    vec3 base=throatPass(ray,inThroat);
    if(world!=0 && inThroat<.18){
        float weight=1.-smoothstep(0.,.18,inThroat);
        if(weight>.001)base=mix(base,flight(ray,eye),weight);
    }
    pixel=vec4(shifted(base,1.,0.),1.);
#elif defined(SKY_CRUISE)
    if(wideFinder!=0) {
        vec2 p=(uv*2.-1.)*fov;
        float q=dot(p,p);
        ray=camera*vec3(2.*p,1.-q)/(1.+q);
    }
    float D=1.,temperature=0.,rim=0.;
    vec3 direction=restDirection(ray,D);
    bool through=false;
    if(world==0)direction=approachGate(direction,through,rim);
    vec3 base;
    if(through)base=beyond(direction,other,-saturnGate.xyz);
    else base=deepFlight(direction,temperature);
    base+=vec3(.69,.844,.96)*rim;
    pixel=vec4(shifted(base,D,temperature),1.);
#elif defined(SKY_MARS)
    float D=1.;
    vec3 dir=restDirection(ray,D);
    pixel=vec4(shifted(marsView(dir),D,0.),1.);
#elif defined(SKY_ORBIT)
    if(site==4){
        float t=dot(earthDisc,ray);
        pixel=vec4(earthRadiance(ray,earthDisc,length(earthDisc-t*ray),t),1.);
    }else{
        float D=1.;
        vec3 direction=restDirection(ray,D);
        pixel=vec4(shifted(flight(direction,eye),D,0.),1.);
    }
#else
    vec3 base=vec3(0.);
    if(alt<.999)base=dive.y>.035?fromBelow(ray):site<2&&ray.y<0.?water(ray,uv,vec2(0.),vec2(0.)):openSky(ray);
    if(alt>.001)base=mix(base,flight(ray,localObserver),alt);
    pixel=vec4(base,1.);
#endif
}
#endif
