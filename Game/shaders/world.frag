#version 330 core
in vec3 P,N,shadowPos,modelPos;
in vec4 paintedSurface;
in float obscured;
#ifdef HEIGHTFIELD
in vec4 paving;
in float canopyCover;
#endif
#ifdef HEIGHTFIELD
uniform vec2 holdingOrigin,holdingBase;
uniform sampler2D pavingMap,rootMap;
uniform vec3 rootGrid;
uniform sampler2DArray horizonLeaves;
uniform vec3 streetGrid;
uniform vec2 yardGrid,streetPhase,yardPhase;
vec2 pavementAt(vec2 uv){
    // Keep the same world-space phase when the atlas rolls forward.
    // One copied row at either end spans the vertical filtering seam.
    vec2 p=uv+streetPhase;
    return textureLod(pavingMap,vec2(p.x,(1.+fract(p.y)*960.)/1540.),0.).rg;
}
uint plotSeed(ivec2 cell){
    uvec2 c=uvec2(cell);
    uint a=c.x*1597334677u ^ c.y*3812015801u ^ 0x859a674bu;
    a=(a^(a>>16))*0x7feb352du;
    a=(a^(a>>15))*0x846ca68bu;
    return a^(a>>16);
}
// Exact metric parcel edges independent of mesh spacing. Same subdivisions
// as farmAt in Landscape.cpp. The local origin is split before rounding.
vec3 fieldPattern(float amount,vec2 position){
    vec2 q=mat2(.918,-.391,.391,.918)*position+holdingOrigin;
    vec2 tile=floor(q/586.);
    ivec2 at=ivec2(tile+holdingBase);
    uint seed=plotSeed(at+ivec2(597,-86));
    vec2 side=586./vec2(3u+seed%3u,2u+(seed>>6)%4u);
    if((seed&1u)!=0u)side=side.yx;
    vec2 p=q-tile*586.;
    float wall=min(p.x,586.-p.x);
    int j=int(p.y/side.y);
    p.x+=side.x*.503*float((seed>>9)&uint(j)&1u);
    ivec2 cell=ivec2(p/side);
    uint code=plotSeed(at*ivec2(17,19)+cell+ivec2(-19,71));
    vec2 within=p-vec2(cell)*side;
    vec2 d=min(within,side-within);
    float border=min(wall,min(d.x,d.y));
    float chance=float(code&65535u)*(1./65536.);
    float farm=smoothstep(.0,.113,amount-chance);
    return vec3(farm,.026+float(code>>16)*(.946/65536.),border);
}
#endif
vec4 mat;
uniform sampler2DShadow shadow;
uniform sampler2D noiseMap,snowMap;
uniform sampler2D trackField;
uniform int hasTracks;
uniform float trackHeight;
uniform vec2 trackOffset,trackCenter;
uniform sampler2DArray soilColor,soilSlope;
uniform float seaLevel;
uniform vec3 tide;
uniform float time;
#include "waves.glsl"
uniform vec2 climate,geoShift,habitat;
uniform vec3 eye,sun;
#include "lamps.glsl"
uniform int pass,world,ascending,homePort;
#ifdef EARTH_VIEW
// Main camera on streamed Earth. Other bodies, ascent and reflections
// use the general path. The vertex stage still consumes these uniforms.
#define world 0
#define pass 0
#define ascending 0
#endif
uniform vec2 rainFilm; // retained film, use spare alpha in opaque main pass
#include "gantry.glsl"
uniform float clearance,draft;
uniform vec4 contacts[16];
uniform int footprints,poleCount;
uniform vec3 streetPoles[10];
uniform sampler2D streetGlow;
uniform vec4 lampGrid;
uniform float lantern;
uniform float crossingTime;
out vec4 pixel;
float hash(vec2 s){
    vec3 p=fract(vec3(s.xyx)*vec3(.1031,.1030,.0973));
    p+=dot(p,p.yzx+33.33);
    return fract((p.x+p.y)*p.z);
}
#include "horizon.glsl"
#ifdef HEIGHTFIELD
vec3 woodedSurface(vec2 p,float dist,float sunHeight){
    // World-space repetition is exactly periodic across a 4096 m rebase.
    // This is the same canopy bake at all ground LODs. Sample the height
    // toward the light to shade the sheltered sides of the tree crowns.
    vec2 uv=mat2(8.,1.,-1.,8.)*p/4096.;
    float level=clamp(log2(max(1.,dist*.00093)),0.,7.);
    vec4 t=textureLod(horizonLeaves,vec3(fract(uv),4.),level);
    vec2 top=uv+mat2(8.,1.,-1.,8.)*sun.xz*(4.05/4096.);
    float h=textureLod(horizonLeaves,vec3(fract(top),4.),level).a;
    float lee=smoothstep(-.114,.131,h-t.a-.126*max(0.,sunHeight));
    float glint=smoothstep(.495,.88,t.a);
    float light=.834-.45*lee+.326*glint;
    return vec3(.095,.151,.106)*(.51+.617*t.rgb)*light;
}
#endif
#include "skyline.glsl"
float visibility(float cosine){
    float edge=max(abs(shadowPos.x-.5),abs(shadowPos.y-.5));
    if(cosine<=0.)return 1.;
    if(edge>.498)return cityLight(P,cosine);
    vec3 q=shadowPos-vec3(0,0,.00021+.00055*(1.-cosine));
    float s=texture(shadow,q);
    if(pass==0){
        s=.25*(s+textureOffset(shadow,q,ivec2(1,0))+textureOffset(shadow,q,ivec2(0,1))+textureOffset(shadow,q,ivec2(1,1)));
    }
    if(edge<.41)return s;
    return mix(s,cityLight(P,cosine),smoothstep(.415,.49,edge));
}
#ifndef HEIGHTFIELD
flat in vec3 faceData;
#include "facade.glsl"
#include "lettering.glsl"
#include "avenue.glsl"
#endif
uniform vec3 cabinLight,dial,ram;
uniform float eclipse;
// The utility cab cluster is geometry in the vehicle, also visible in
// the camera feed. Glyphs are evaluated only on this one small panel.
float numeral(vec2 p,int digit,float aa) {
    int codes[10]=int[10](63,6,91,79,102,109,125,7,127,111);
    int bits=codes[clamp(digit,0,9)];
    vec2 q=abs(p);
    int bar=q.y<.248?64:(p.y>0.?1:8);
    int upright=p.x>0.?(p.y>0.?2:4):(p.y>0.?32:16);
    float a=max(q.x-.216,min(q.y,abs(q.y-.5))-.047);
    float b=max(abs(q.y-.25)-.196,abs(q.x-.246)-.047);
    float d=min((bits&bar)==0?1.:a,(bits&upright)==0?1.:b);
    return 1.-smoothstep(-aa,aa,d);
}
float speedDigits(vec2 p,float value,float aa){
    int speed=int(clamp(floor(abs(value)+.5),0.,999.));
    int columns=speed>=100?3:speed>=10?2:1;
    float x=p.x-.395*float(columns-1);
    float ink=0.;
    for(int i=0;i<columns;++i){
        ink=max(ink,numeral(vec2(x,p.y),speed%10,aa));
        speed/=10;x+=.79;
    }
    return ink;
}
float dashGear(vec2 p,float speed,float aa){
    // Drive, park, reverse. Distinct shapes as well as colour.
    float r=abs(p.y);
    float top=max(abs(p.y-.41),max(0.,abs(p.x+.03)-.23));
    float stem=max(abs(p.x+.27),r-.41);
    float glyph=min(top,stem);
    if(speed>.36){
        float outer=length(vec2(p.x,max(0.,abs(p.y)-.16)));
        glyph=min(glyph,min(max(abs(outer-.25),-p.x),max(abs(r-.41),abs(p.x+.14)-.13)));
    }else{
        float curve=length(vec2(p.x,p.y-.195));
        glyph=min(glyph,min(max(abs(curve-.214),-p.x),max(abs(p.y+.02),abs(p.x+.14)-.13)));
        if(speed<-.36)
            glyph=min(glyph,max(abs((p.x-.018)+p.y*.68)*.837,abs(p.y+.217)-.19));
    }
    return 1.-smoothstep(.05-aa,.05+aa,glyph);
}
const vec3 coldDial=vec3(.127,.906,.866), hotDial=vec3(1.,.542,.163), ivoryDial=vec3(.909,.957,1.);
vec3 speedDisplay(vec3 data){
    vec2 p=modelPos.xy*vec2(3.38,1.);
    vec3 c=vec3(.006,.019,.029)+vec3(.014,.029,.042)*smoothstep(-.81,.6,p.y);
    float aa=clamp(fwidth(p.x)*.57,.008,.089);
    c+=ivoryDial*speedDigits(vec2(p.x,p.y-.078),data.x,aa);
    float side=abs(p.x);
    bool reverse=data.x<-.36,brake=data.y<-.1;
    vec3 ink=reverse?hotDial:coldDial;
    if(p.x<-1.61){
        vec2 q=vec2((p.x+2.19)*1.18,p.y);
        float box=length(max(abs(q)-vec2(.207,.286),vec2(0.)));
        c+=ink*.71*(1.-smoothstep(.021,.021+aa,abs(box-.273)));
        c+=ivoryDial*dashGear(q*1.26,data.x,aa);
    }
    if(p.x>1.58){
        float amount=clamp(abs(data.y)*.138,.0,1.);
        float level=clamp((p.y+.607)/1.21,.0,1.);
        float stripes=1.-smoothstep(.305,.496,abs(fract(level*7.)-.5));
        float bar=stripes*step(side,2.61+p.y*.4)*step(abs(p.y),.61);
        c+=(brake?hotDial:coldDial)*bar*(.172+.782*step(level,amount));
    }
    c+=ink*.6*(1.-smoothstep(.018,.019+aa,abs(p.y+.73)))*(1.-smoothstep(.15,1.,side));
    float slip=smoothstep(.027,.356,data.z);
    c+=hotDial*slip*step(side,1.14)*step(abs(p.y-.852),.062);
    return c;
}
vec3 analogCluster(vec3 data,int id){
    vec2 p=vec2(modelPos.x,-modelPos.z);
    float aa=clamp(length(fwidth(p))*.47,.007,.085);
    float radius=length(p);
    float angle=atan(p.x,p.y);
    float u=clamp(.5+angle/4.72,0.,1.);
    bool centre=id==66,left=id==67;
    float level=centre?abs(data.x)/240.:left?.133*abs(data.y):data.z;
    vec3 needleColour=(left && data.y<-.1)||(!left && !centre && data.z>.076)?hotDial:coldDial;
    vec3 c=vec3(.014,.033,.051)+vec3(.012,.024,.032)*(p.y*.53+.5);
    float lane=1.-smoothstep(2.32,2.39,abs(angle));
    float ticks=centre?36.:16.;
    float graduated=1.-smoothstep(.13,.22,abs(fract(u*ticks+.5)-.5));
    float major=1.-smoothstep(.092,.21,abs(fract(u*ticks*.25+.5)-.5));
    float marks=graduated*smoothstep(.781-.08*major-aa,.806-.08*major+aa,radius);
    float outline=1.-smoothstep(.018,.018+aa,abs(radius-.861));
    float sweep=1.-smoothstep(-.01,.006,u-clamp(level,0.,1.));
    c+=lane*(ivoryDial*(.15+.62*major)*marks+needleColour*outline*(.235+.765*sweep));
    float alpha=(clamp(level,0.,1.)-.5)*4.72;
    vec2 arm=vec2(sin(alpha),cos(alpha));
    vec2 projection=vec2(dot(p,arm),abs(dot(p,vec2(arm.y,-arm.x))));
    float needle=(1.-smoothstep(.017,.034+aa,projection.y))*step(centre?.64:-.166,projection.x);
    c+=hotDial*needle;
    if(centre) {
        float size=abs(data.x)>99.49?.534:.672;
        c+=ivoryDial*speedDigits((p-vec2(0.,.051))/size,data.x,aa/size);
        c+=(data.x<-.36?hotDial:coldDial)*dashGear((p+vec2(0.,.621))*2.79,data.x,aa*2.4);
    } else{
        c+=ivoryDial*(1.-smoothstep(.05,.14,radius))*.58;
        c+=needleColour*step(abs(p.y+.594),.052)*step(abs(p.x),.27)*(.26+.67*level);
    }
    float edge=1.-smoothstep(.932,.995,radius);
    return mix(vec3(.061,.086,.113),c,edge);
}
vec3 panelColor(){
    vec2 q=modelPos.xy;
    // Aspect compensation for a physical panel in cockpit coordinates.
    vec2 st=vec2(q.x*(mat.r<.03?1.88:3.22),q.y);
    float value=P.x<0.?dial.x:dial.y;
    vec3 teal=mix(vec3(.084,.78,.831),vec3(1.,.55,.166),dial.z);
    vec3 glass=vec3(.014,.054,.087);
    float d=length(st);
    float arc=atan(st.x,st.y);
    float sweep=(value-.5)*4.5;
    float ticks=smoothstep(.24,.44,fract(arc*4.24+.49));
    float ring=1.-smoothstep(.036,.10,abs(d-.716));
    ring*=1.-smoothstep(2.27,2.37,abs(arc));
    float pct=1.-smoothstep(sweep-.018,sweep+.018,arc);
    vec2 dir=vec2(sin(sweep),cos(sweep));
    float needle=(1.-smoothstep(.017,.053,abs(st.x*dir.y-st.y*dir.x)))*smoothstep(.02,.14,dot(st,dir));
    float mark=smoothstep(.76,.85,d)*(1.-smoothstep(.88,.97,d));
    vec3 c=teal*(ring*(.24+.76*pct)+mark*ticks*.51+needle*(1.-smoothstep(.58,.72,d)));
    c+=teal*(1.-smoothstep(.044,.143,d));
    vec2 stripes=fract(vec2(q.x*7.,q.y*4.));
    if(abs(q.x)>.45&&abs(q.x)<.93&&abs(q.y)<.79&&stripes.y>.4&&stripes.x>.262)
        c+=teal*(q.y<value*1.55-.77?.76:.16);
    c+=teal*.45*(1.-smoothstep(.024,.072,abs(q.y+.615)))*step(abs(q.x),.249);
    return glass+c;
}
// Markings and panel joints stay fixed in the vehicle's object frame.
// Filter joints before distant undersampling, independent of camera motion.
vec3 panels(vec3 source,vec3 norm,vec3 ref,float fres,float direct){
    bool glass=source.b>source.r*2.1&&source.g>source.r*1.48;
    if(glass){
        float horizon=smoothstep(-.26,.27,ref.y);
        vec3 reflected=mix(vec3(.062,.128,.171),vec3(.398,.624,.788),horizon);
        float stripe=pow(max(0.,1.-abs(ref.y-.28)),31.);
        return source*.37+reflected*(.27+.78*fres+.55*stripe)*(.34+.66*direct);
    }
    if(mat.w==16.){
        vec2 p=vec2((modelPos.x+modelPos.y*.164)*5.31,modelPos.z*7.5);
        vec2 span=max(vec2(.0001),fwidth(p));
        vec2 d=abs(fract(p+.15)-.5);
        vec2 line=(1.-smoothstep(vec2(.002),vec2(.005)+span*.87,d))*(1.-smoothstep(vec2(.01),vec2(.058),span));
        float joint=max(line.x,line.y);
        vec2 st=vec2(modelPos.x+.419*modelPos.z,modelPos.y+.518*modelPos.z);
        float scuff=texture(noiseMap,st*vec2(1.1,3.15)).r;
        source*=.951+.093*scuff-.264*joint;
        float hot=smoothstep(.47,.92,modelPos.z)*smoothstep(.21,.39,abs(modelPos.x))*(1.-smoothstep(.68,.91,abs(modelPos.x)));
        source*=1.-.19*hot;
    }
    return source+vec3(.25,.46,.66)*(.18*fres+.067*direct*smoothstep(.0,.65,ref.y));
}
// 12 x 6 cells, passivated metal lines, bus bars and clipped corners.
// Filter at pixel footprint so there is no shimmer along the coast.
bool photovoltaic(vec3 base){
    return mat.w==21. && base.b>base.r*4.6 && base.b>base.g*1.92;
}
vec3 silicon(vec3 base,vec3 ref,float edge) {
    vec2 uv=(modelPos.xz+vec2(.961,.927))*vec2(6.244,3.366);
    vec2 q=abs(fract(uv)-.5);
    vec2 span=max(fwidth(uv),vec2(.0001));
    float wid=max(span.x,span.y);
    float near=1.-smoothstep(.048,.33,wid);
    float gap=max(max(q.x,q.y)-.482,(q.x+q.y-.87)*.708);
    float metal=smoothstep(-.007-wid*.5,-.002+wid*.6,gap)*near;
    float line=abs(fract(uv.x*4.)-.5);
    float bus=(1.-smoothstep(.013,.031+span.x*3.6,line))*(1.-smoothstep(.02,.123,span.x));
    float lamella=cos(uv.y*6.283185*24.)*(1.-smoothstep(.007,.023,span.y));
    float tone=dot(fract(floor(uv)*vec2(.691,.827)),vec2(.042,.033));
    vec3 color=base*(.673+.071*lamella+tone)+vec3(.079,.155,.319)*(.089+.17*q.y);
    color=mix(color,vec3(.554,.617,.749),metal*.87+bus*.487*(1.-metal));
    vec3 sky=mix(vec3(.059,.102,.137),vec3(.364,.578,.771),smoothstep(-.11,.268,ref.y));
    return color+sky*(.183+.43*edge)+vec3(.272,.4,.593)*exp(-47.*abs(ref.y-.29));
}
#ifdef HEIGHTFIELD
uniform sampler2D elevation;
vec3 slopeFilter(vec3 n){
    // Only approach an edge by the available margin. Atlas neighbours
    // can belong to different places, scales and even different biomes.
    vec2 d=min(.53,modelPos.z)/vec2(textureSize(elevation,0));
    vec2 a=modelPos.xy-d,b=modelPos.xy+d;
    vec2 q=textureLod(elevation,a,0.).yw+textureLod(elevation,b,0.).yw+
           textureLod(elevation,vec2(a.x,b.y),0.).yw+textureLod(elevation,vec2(b.x,a.y),0.).yw;
    q*=.25;
    vec3 r=vec3(q.x,sqrt(max(.001,1.-dot(q,q))),q.y);
    return normalize(mix(n,r,modelPos.z));
}
// A wave texel contains a band-limited height (G) and signed slopes
// (BA). Wrap integral numbers of times per 4096 metres on both axes,
// so moving the floating origin never moves a seam in the rock.
vec3 alpineRock(vec3 p, inout vec3 n, float dist){
    if(textureSize(shadow,0).x>=2048 && modelPos.z>.001)n=slopeFilter(n);
    vec2 f=p.xz/4096.;
    float slope=1.-smoothstep(.55,.978,n.y);
    vec3 fold=texture(noiseMap,mat2(4.,3.,-3.,4.)*f+p.y*vec2(.00027,-.00034)).gba-.5;
    vec2 warp=f+vec2(.0042,-.003)*fold.x;
    vec3 spur=texture(noiseMap,mat2(13.,-7.,7.,13.)*warp+p.y*vec2(-.0007,.0011)).gba-.5;
    vec2 seam=f*37.+vec2(.035,-.057)*spur.x+vec2(.025,-.012)*fold.x;
    vec3 x=texture(noiseMap,vec2(seam.x,.0026*p.y+.031*fold.x+.017*spur.x)).gba-.5;
    vec3 z=texture(noiseMap,vec2(seam.y,.0021*p.y-.021*fold.x+.037*spur.x)).gba-.5;
    float blend=smoothstep(-.48,.48,abs(n.x)-abs(n.z));
    float ribs=mix(x.x,z.x,blend);
    vec2 drape=mat2(56.,-29.,29.,56.)*f+.036*vec2(ribs,spur.x)+p.y*vec2(.004,.003);
    vec3 debris=texture(noiseMap,drape).gba-.5;
    vec2 overhang=mat2(12.,-8.,-3.,4.)*f+
                  vec2(-.001,.0064)*p.y+vec2(.024*ribs,.013*spur.x);
    vec3 layer=texture(noiseMap,overhang).gba-.5;
    float fracture=max(0.,1.-abs(spur.x+.23*ribs)*4.4);
    float age=layer.x+.62*debris.x;
    float cover=n.y+.162*fold.x+.314*spur.x+.339*ribs+.183*debris.x+.151*age;
    cover-=fracture*fracture*.062*slope;
    float snow=smoothstep(.526,.655,cover);
    vec3 stone=mix(vec3(.143,.143,.164),vec3(.421,.409,.391),
                   clamp(.403+1.15*age+.736*fold.x,0.,1.));
    stone*=clamp(1.+1.03*ribs+.69*spur.x+.614*debris.x+.215*layer.z,.53,1.46);
    vec3 ice=mix(vec3(.608,.732,.851),vec3(.903,.924,.968),
                 smoothstep(.415,.905,cover));
    ice*=clamp(.965+.119*fold.x+.083*spur.x+.035*age,.84,1.038);
    if(textureSize(shadow,0).x>=1024 && dist<980.){
        vec2 q=mat2(131.,-87.,87.,131.)*f+p.y*vec2(.008,-.003)
               +.047*vec2(age,ribs);
        vec3 grit=texture(noiseMap,q).gba-.5;
        float fine=1.-smoothstep(428.,980.,dist);
        float scree=grit.x*1.14+.43*grit.y;
        snow=mix(snow,smoothstep(.494,.654,cover+.191*scree),fine);
        stone*=clamp(1.+fine*(1.38*scree+.46*grit.z),.431,1.724);
        ice*=1.+fine*scree*(.081+.162*slope);
        n=normalize(n+vec3(grit.y,.43*grit.x,grit.z)*(1.-snow*.8)*fine*.778);
    }
    vec2 crack=vec2(x.y*(1.-blend),z.y*blend);
    vec2 large=vec2(.8*fold.y+.6*fold.z,-.6*fold.y+.8*fold.z);
    vec2 small=vec2(.81*spur.y-.42*spur.z,.42*spur.y+.81*spur.z);
    vec3 detail=vec3(crack.x,0.,crack.y)*1.4*slope;
    detail.xz+=large*.84+small*.94;
    detail+=vec3(debris.y,layer.z,debris.z)*.66;
    n=normalize(n+detail*mix(.671,.101+.315*slope,snow));
    return mix(stone,ice,snow);
}
#endif
void main(){
#if defined(EARTH_VIEW) && defined(HEIGHTFIELD)
    // drawLand submits soil (15). The remote cover (44) returns below.
    mat=vec4(paintedSurface.rgb,15.);
#else
    mat=vec4(paintedSurface.rgb,floor(paintedSurface.a+.5));
#endif
    if(mat.w==64. || mat.w==65.) {
        // Moulded end collars and recessed filling plug. The narrow
        // reflective ring on a fixed buoy is readable without a HUD.
        float z=abs(modelPos.z);
        float aa=max(.003,min(.16,fwidth(z)*.53));
        float collar=1.-smoothstep(.057-aa,.057+aa,abs(z-.69));
        float stripe=1.-smoothstep(.016-aa,.016+aa,abs(z-.591));
        float cap=smoothstep(.946-aa,.962+aa,z);
        float d=length(modelPos.xy);
        float plug=1.-smoothstep(.25-aa,.29+aa,d);
        float rubber=1.-smoothstep(.031-aa,.031+aa,abs(d-.69));
        vec3 alloy=mat.w==65.?vec3(.71,.83,.78):vec3(.206,.231,.255);
        vec3 outer=mix(mat.rgb*.91,vec3(.043,.059,.069),collar);
        outer=mix(outer,alloy,stripe);
        vec3 inner=mix(mat.rgb*.39,vec3(.06,.072,.09),clamp(.81*rubber+plug,0.,1.));
        inner=mix(inner,alloy,1.-smoothstep(.106-aa,.106+aa,d));
        mat=vec4(mix(outer,inner,cap),0.);
    }
    if(mat.w>=66. && mat.w<=68.) {
        pixel=vec4(analogCluster(mat.rgb,int(mat.w)),1.);
        return;
    }
    if(mat.w==63.) {
        pixel=vec4(speedDisplay(mat.rgb),1.);
        return;
    }
    if(pass==4){
        vec3 n=normalize(N),view=normalize(eye-P);
        vec3 rim=normalize(vec3(.63,.77,-.81));
        vec3 key=normalize(vec3(-.68,.83,.43));
        float wrap=max(0.,dot(n,key)*.8+.22);
        float spec=pow(max(0.,dot(reflect(-view,n),key)),39.);
        float edge=pow(1.-abs(dot(view,n)),3.);
        vec3 refl=reflect(-view,n);
        vec3 base=mat.rgb;
        if(photovoltaic(base))base=silicon(base,refl,edge);
        else if(mat.w>=16.){
            vec3 vault=mix(vec3(.04,.077,.119),vec3(.274,.491,.613),smoothstep(-.1,.27,refl.y));
            float lamp=exp(-86.*abs(abs(refl.y)-.283))*smoothstep(-.8,.31,refl.z);
            if(base.b>base.r*1.95&&base.g>base.r*1.42)
                base=base*.38+vault*(.61+.51*edge)+vec3(.479,.77,.81)*lamp;
            else base+=.24*lamp+.15*vault*edge;
        }
        vec3 paint=base*(.413+.57*wrap+.164*n.y);
        paint+=vec3(.27,.47,.68)*pow(max(0.,dot(n,rim)),3.)*.67;
        paint+=vec3(.19,.42,.55)*edge*.81+vec3(.97,.88,.67)*spec*.44;
        if(draft>-.99) {
            float dy=P.y-draft;
            float w=max(fwidth(P.y),.00043);
            float submerged=1.-smoothstep(-w,w,dy);
            paint=mix(paint,paint*vec3(.21,.58,.72)+vec3(.01,.093,.185),submerged);
            paint=mix(paint,vec3(.191,.932,1.),1.-smoothstep(.42*w,1.49*w,abs(dy)));
        }
        pixel=vec4(mat.w==1.?mat.rgb*1.2:paint,1.);
        return;
    }
    if(pass==3){
        vec3 normal=normalize(N),ray=normalize(P);
        vec3 warm=mix(world==1?vec3(1.,.489,.186):vec3(1.,.795,.537),vec3(.52,.789,1.),dial.z);
        vec3 rimRay=reflect(ray,normal);
        float stripe=pow(max(0.,1.-abs(rimRay.y+.19)),12.);
        float edge=pow(max(0.,1.-abs(dot(ray,normal))),3.);
        float gloss=pow(max(0.,dot(rimRay,cabinLight)),27.);
        float grain=texture(noiseMap,vec2(P.x+P.z,P.y-P.z)*vec2(6.34,10.37)).g;
        vec3 body=mat.rgb*(.325+.192*normal.y+warm*(.222+.47*max(0.,dot(normal,cabinLight))));
        body+=vec3(.236,.429,.61)*(.32*edge+.079*stripe+.128*max(0.,normal.y));
        body+=warm*(.047*max(0.,-normal.z)+.44*gloss+.36*dial.z*edge);
        body*=.854+.29*grain;
        if(mat.w>=16.){
            float lit=max(0.,dot(normal,cabinLight));
            body=panels(mat.rgb,normal,rimRay,edge,lit)*(.214+.097*normal.y+warm*(.24+.62*lit));
            body+=warm*gloss*.38+vec3(.34,.61,.76)*(.154*edge+.092*stripe);
        }
        body*=mix(vec3(.195,.285,.412),vec3(1.),eclipse);
        float heat=length(ram);
        if(heat>.001){
            float upwind=clamp(.37-.67*dot(normal,ram/heat),0.,1.);
            float hot=pow(upwind,2.)+.27*edge;
            vec3 bounce=vec3(1.,.29,.067)*(.066+.44*upwind+.58*hot);
            body+=heat*(bounce*(.37+.63*mat.rgb)+vec3(.027,.023,.019));
        }
        if(mat.w==1.)body=mat.rgb*1.19;
        if(mat.w==14.)body=panelColor();
        pixel=vec4(body,1);return;
    }

    vec3 E=eye;
    if(pass==1)E.y=2.*seaLevel-E.y;
    vec3 ray=P-E;
    float dist=length(ray);
    ray/=dist;
    vec3 n=normalize(N),base=mat.rgb;
    vec3 ref=reflect(ray,n);
    int kind=int(mat.w+.5);
    float pavement=kind==45||kind==19||kind==48?1.:(kind==4||kind==5||kind==6||kind==35||kind==37||kind==61||kind==62?.64:0.);
    float ndl=max(dot(n,sun),0.);
    float vis=(world==0||world==3)&&sun.y<=-.151?1.:visibility(ndl);
    float spec=.075,shine=46.;
    vec3 brine=vec3(0.);
    float fres=pow(max(.0,1.-abs(dot(n,ray))),4.);
    bool terra=world==0||world==3;
    float day=terra?smoothstep(-.151,.207,sun.y):1.;
    float warm=terra?smoothstep(-.215,-.035,sun.y)*(1.-smoothstep(.015,.245,sun.y)):0.;
    vec3 light=vec3(0);
#ifndef HEIGHTFIELD
    if(kind>=69 && kind<=71) {
        if(kind==70) {
            // Local millimetres. One mirrored pattern fits either hand.
            vec3 p=modelPos*vec3(120.*mat.x,120.,120.);
            float u=p.z-.28*p.y-.16*p.x;
            float aa=clamp(fwidth(u)*.52,.31,2.9);
            vec3 hide=vec3(.113,.144,.177);
            vec3 weave=vec3(.282,.341,.378);
            float top=smoothstep(9.,35.,p.z);
            float fabric=smoothstep(-14.,3.,p.x)*top;
            float seam=1.-smoothstep(.47-aa,.7+aa,abs(u-62.));
            float zone=smoothstep(-7.,3.,p.x);
            float seamMask=zone*smoothstep(29.,41.,p.z);
            float pad=length(vec2((p.z-24.)*.84,mod(p.y-1.,20.1)-10.05));
            float raised=(1.-smoothstep(6.-aa,7.+aa,pad))*smoothstep(22.,36.,p.x);
            float rim=1.-smoothstep(.63-aa,.88+aa,abs(pad-7.3));
            base=mix(hide,weave,fabric);
            base=mix(base,vec3(.056,.077,.093),raised*.84);
            base+=rim*smoothstep(23.,40.,p.x)*vec3(.059,.074,.086);
            float panelArea=smoothstep(28.,38.,u)*(1.-smoothstep(49.-aa,50.+aa,u))*zone;
            base*=1.-.412*panelArea;
            float thread=smoothstep(-.67,.04,cos(2.2*(p.x+.24*p.y)));
            base=mix(base,vec3(.832,.911,.898),seamMask*seam*(.36+.497*thread));
            float stripe=1.-smoothstep(1.53-aa,1.76+aa,abs(u-54.));
            base=mix(base,vec3(.992,.419,.113),stripe*seamMask);
            float edge=1.-smoothstep(.68-aa,.81+aa,abs(p.x-.16*p.z+9.));
            base=mix(base,vec3(.083,.118,.132),edge*top);
            float detail=smoothstep(.24,1.43,1./aa);
            base*=1.+.063*detail*sin(2.1*p.z+1.7*p.y)*sin(1.923*p.z-1.632*p.y);
        } else if(kind==71) {
            // Narrow woven seam, reflective tape and locking ring. The
            // coordinates run down the forearm and survive steering.
            float y=.5+.5*modelPos.y;
            float x=mat.x*modelPos.x;
            float aa=clamp(.56*fwidth(y),.0007,.009);
            float a=smoothstep(.598-aa,.598+aa,y);
            float b=smoothstep(.724-aa,.724+aa,y);
            float cuff=smoothstep(.806-aa,.806+aa,y);
            float seal=1.-smoothstep(.007-aa,.007+aa,abs(y-.837));
            float piping=1.-smoothstep(.003-aa,.003+aa,abs(y-.676));
            float edge=1.-smoothstep(.013,.035,abs(x-.31));
            float rib=sin(612.*y)*smoothstep(.34,.91,modelPos.z);
            base=mix(vec3(.674,.708,.717),vec3(.371,.453,.493),smoothstep(.496,.531,x));
            base*=1.-.364*edge;
            base=mix(base,vec3(.862,.306,.076),a);
            base=mix(base,vec3(.983,.744,.355),piping);
            base=mix(base,vec3(.092,.134,.149),b);
            base=mix(base,vec3(.183,.217,.245),cuff);
            base+=vec3(.321,.422,.516)*seal;
            base*=1.+.041*rib*(1.-smoothstep(.002,.004,aa));
        }
        // Soft interior fill from the windshield and roof lining.
        float viewSky=clamp(.61+.38*n.y+.17*abs(n.x),.21,1.);
        vec3 fill=mix(vec3(.072,.111,.142),vec3(.65,.742,.831),day)*viewSky;
        vec3 surf=base*(fill+vec3(1.,.878,.74)*ndl*vis*.53);
        surf+=vec3(.34,.48,.58)*(.037+.091*day)*fres;
        pixel=vec4(surf,1.);
        return;
    }
#endif
#ifdef HEIGHTFIELD
    if(paintedSurface.w>43.5){
        // Only a filtered cover colour and urban fraction remain in the
        // remote rings. No local material arrays, lamp loops or shadows.
        vec2 ground=P.xz;
        vec2 broad=textureLod(noiseMap,ground*(4./4096.),1.).rg-.5;
        vec2 grain=textureLod(noiseMap,ground*(29./4096.),clamp(log2(dist*.00145),1.,7.)).rg-.5;
        float slope=smoothstep(.48,.85,n.y+.24*broad.y);
        vec3 field=mix(vec3(.339,.349,.324),paving.rgb,slope);
        field*=.979+.259*broad.x+.17*grain.r;
        float cover=smoothstep(.128,.836,-paving.a+.31*broad.y+.28*grain.r);
        if(cover>.012){
            vec3 canopy=woodedSurface(ground,dist,sun.y);
            field=mix(field,canopy*(1.21+.25*broad.r+.26*grain.r),cover*slope);
        }
        if(P.y>climate.x+2. && paving.b>.552){
            vec3 ridgeN=n;
            vec3 rock=alpineRock(P,ridgeN,dist);
            float snowLine=smoothstep(2.,51.,P.y-climate.x)*smoothstep(.552,.782,paving.b);
            field=mix(field,rock,snowLine);
            n=normalize(mix(n,ridgeN,snowLine));
            ndl=max(0.,dot(n,sun));
        }
        float rolloff=smoothstep(1840.,4750.,dist);
        float town=smoothstep(.268,.79,paving.a+.46*broad.y+.61*grain.y)*rolloff;
        field=mix(field,vec3(.364,.351,.338)*(.891+.36*grain.r),town*.72);
        float shore=1.-smoothstep(.61,4.14,P.y+.71*grain.x);
        field=mix(field,vec3(.59,.518,.383),slope*shore);
        vec3 key=terrestrialKey(obscured);
        vec3 result=field*(terrestrialFill(obscured)*(.71+.20*n.y)+key*(ndl*.76+.066));
        result=mix(field*vec3(.121,.206,.302)+vec3(.122,.057,.012)*warm,result,day);
        result+=town*vec3(.635,.378,.172)*smoothstep(.02,.33,grain.x)*(1.-day);
        pixel=vec4(mix(result,groundAir(ray,sun,day,warm),groundMist(dist,P.y)),1.);
        return;
    }
#endif
#ifndef HEIGHTFIELD
    if(kind==45){
        // Distance to edge markings in deck coordinates. Antialias thin
        // paint and remove the transverse joints before they can shimmer.
        base=vec3(.422,.416,.392);
        if(n.y>.72) {
            float q=abs(modelPos.x-.5*modelPos.z);
            float w=.5*modelPos.z-mat.z;
            float aa=max(.016,fwidth(q)*.67);
            float edge=(1.-smoothstep(.072-aa,.072+aa,abs(w-.291-q)));
            float dash=abs(fract(modelPos.y/faceData.y*3.)-.5);
            float center=(1.-smoothstep(.062-aa,.062+aa,q))*(1.-smoothstep(.266,.315,dash));
            vec3 fine=texture(noiseMap,(P.xz+geoShift)*.169).rgb;
            vec3 coarse=texture(noiseMap,(P.xz+geoShift)*.027).rgb;
            float patch=texture(soilColor,vec3(P.xz*.235,2.)).r;
            float tracks=abs(abs(q-.49*w)-.883);
            base=vec3(.213,.218,.226)*(.592+.342*fine.r+.392*coarse.g+.276*patch);
            base-=.021*(1.-smoothstep(.076,.39,tracks));
            float chalk=(.69+.279*fine.y)*(1.-smoothstep(.14,1.1,aa));
            base=mix(base,vec3(.822,.837,.829),edge*chalk);
            base=mix(base,vec3(.92,.74,.34),center*chalk);
            float joint=min(modelPos.y,faceData.y-modelPos.y);
            base*=1.-.423*(1.-smoothstep(.014,.071,joint))*(1.-smoothstep(31.,89.,dist));
            base*=1.-.22*smoothstep(w-.124,w+.82,q);
            spec=.038;shine=25.;
        }
    }else if(kind==53||kind==54){
        // Solution-dyed canvas. Preserve average colour outside the
        // resolvable range of the narrow stripes and stitched hems.
        float x=modelPos.x;
        float count=max(1.,floor(faceData.x*2.76+.5));
        float q=x*count/max(.02,faceData.x);
        float fw=max(.0001,fwidth(q));
        float area=1.-smoothstep(.33,.91,fw);
        float strip=1.-smoothstep(.244-.5*fw,.244+.5*fw,abs(fract(q)-.5));
        float seam=1.-smoothstep(.012-.5*fw,.012+.5*fw,abs(fract(q+.5)-.5));
        vec2 dust=texture(noiseMap,modelPos.xy*vec2(.61,.393)).rb;
        if(kind==54)base=mix(base,vec3(.797,.767,.664),mix(.477,strip,area)*.875);
        base*=.92+.19*dust.x-.12*dust.y-.178*seam*area;
        spec=.034;
        shine=12.;
    }else if(kind==56){
        shopPanel(base,light,day,dist,n);
        spec=.087;shine=38.;
    }else if(kind==57){
        // Painted timber leaf, raised stiles and recessed slats.
        vec2 p=modelPos.xy;
        vec2 fw=max(.5*fwidth(p),vec2(.0001));
        vec2 e=min(p,faceData.xy-p);
        float inset=smoothstep(.033-fw.x,.061+fw.x,e.x)*smoothstep(.059-fw.y,.099+fw.y,e.y);
        float wear=texture(noiseMap,p*vec2(.74,.113)).b;
        float slat=(fract(p.y/.072)-.5)*.072;
        float blade=(lineAA(slat+.022,.011,fw.y)*.48-lineAA(slat-.018,.012,fw.y)*.69);
        float rail=lineAA(p.y-.49*faceData.y,.042,fw.y);
        base*=1.04+.23*wear+inset*(1.-rail)*(-.299+blade*(1.-smoothstep(.015,.056,fw.y)));
        spec=.029;shine=19.;
    }else if(kind==62&&n.y>.68){
        base=avenueSurface(modelPos.xz,faceData,dist);
        spec=.041;
        shine=24.;
    }else if(kind==61&&n.y>.68){
        // Brushed non-slip steel panels. Use the same plate coordinates on
        // both sides of the date line without world-space precision loss.
        vec2 p=modelPos.xz;
        vec2 dw=max(.5*fwidth(p),vec2(.0007));
        float aa=max(dw.x,dw.y);
        vec2 dim=vec2(2.4,1.8);
        vec2 edge=abs(fract(p/dim)-.5)*dim;
        float seam=max(lineAA(edge.x,.009,dw.x),lineAA(edge.y,.009,dw.y));
        float bolt=1.-smoothstep(.016-aa,.018+aa,length(edge-.058));
        vec3 wear=texture(noiseMap,p*.168).rgb;
        float grit=texture(noiseMap,p*2.87).g;
        float patch=texture(noiseMap,(floor(p/dim+.5)+.5)*.017).r;
        base*=.762+.201*grit+.222*wear.g+.114*patch-.38*seam*(1.-smoothstep(.017,.13,aa))-.52*bolt*(1.-smoothstep(.015,.06,aa));
        vec2 a=abs(p);
        float r=length(p);
        float circle=lineAA(r-6.52,.118,aa);
        float bars=lineAA(min(a.x,a.y),.14,aa)*step(5.93,max(a.x,a.y))*step(max(a.x,a.y),7.98);
        float hazard=abs(max(a.x,a.y)-8.94);
        float band=1.-smoothstep(.304-aa,.304+aa,hazard);
        float diag=smoothstep(.45-aa,.52+aa,fract(.874*(p.x+p.y)));
        vec3 warn=mix(vec3(.119,.133,.157),vec3(.934,.689,.164),diag);
        base=mix(base,warn,band*(.56+.4*grit)*(1.-smoothstep(.24,.61,aa)));
        base=mix(base,vec3(.91,.88,.774),max(circle,bars)*(.55+.44*grit)*(1.-smoothstep(.17,.411,aa)));
        // Two tank seats and the partial shadow at the base of the cabin.
        float pipes=length(vec2(p.x+14.,abs(p.y+10.)-3.09))-2.91;
        float wall=max(abs(p.x-13.)-3.45,abs(p.y+10.)-6.42);
        base*=.51+.49*smoothstep(-.03,.75,min(pipes,wall));
        spec=.113;shine=28.;
    }else if(kind==60){
        // A single antialiased playing surface, laid out in metres from
        // the baseline. Two colours, a lane and weathered court paint.
        vec2 q=vec2(abs(modelPos.x),7.-modelPos.z);
        vec2 width=max(.5*fwidth(q),vec2(.0001));
        float f=max(width.x,width.y);
        float worn=texture(noiseMap,q*.127+vec2(.031,.6)).g;
        float edge=max(q.x-7.5,abs(q.y-7.)-7.);
        float paint=lineAA(edge,.038,f);
        float lane=max(q.x-2.45,q.y-5.80);
        float arc=length(q-vec2(0.,1.346));
        if(edge<0.){
            vec3 coat=mix(vec3(.183,.305,.34),vec3(.491,.258,.197),step(base.r,base.g));
            float three=q.y<4.?q.x-6.24:arc-6.765;
            base=mix(base,coat,lane<0.?.83:three<0.?.082:.305);
            paint=max(paint,lineAA(three,.033,f));
            paint=max(paint,lineAA(lane,.038,f));
            paint=max(paint,lineAA(length(q-vec2(0.,5.8))-1.8,.035,f));
            paint=max(paint,lineAA(q.y>=1.346?arc-1.25:q.x-1.25,.035,f));
        }
        base=mix(base,vec3(.893,.877,.781),paint*(1.-smoothstep(.085,.389,f)));
        base*=.769+.39*worn;
        spec=.028;
        shine=18.;
    }else if(kind==58){
        // Wall-mounted condenser. Fan grille is resolved in metres
        // instead of a ring of thin tubes on every house.
        vec2 p=modelPos.xy;
        vec2 fw=max(.5*fwidth(p),vec2(.0001));
        vec2 e=min(p,faceData.xy-p);
        float weld=1.-smoothstep(.004,.027+fw.y,min(e.x,e.y));
        float wear=texture(noiseMap,p*vec2(.778,.129)).r;
        base*=.889+.227*wear-.29*weld;
        if(faceData.x>.81&&abs(n.y)<.62){
            vec2 fan=p-vec2(.331,.306);
            float r=length(fan),f=max(fw.x,fw.y);
            float disc=1.-smoothstep(.219-f,.233+f,r);
            float prongs=lineAA((fract(r/.029)-.5)*.029,.0035,f);
            float support=lineAA(min(min(abs(fan.x),abs(fan.y)),abs(abs(fan.x)-abs(fan.y))),.004,f);
            float centre=1.-smoothstep(.042-f,.051+f,r);
            float ring=lineAA(r-.244,.011,f);
            base*=1.-.248*ring;
            base=mix(base,base*(.152+.656*max(max(prongs,support),centre)),disc);
            base*=1.-.34*lineAA(p.x-.635,.006,f);
            float label=smoothstep(.663,.676,p.x)*(1.-smoothstep(.85,.86,p.x))*lineAA(p.y-.495,.029,f);
            base=mix(base,vec3(.106,.218,.272),label);
        }
        spec=.056;shine=34.;
    }else if(kind==55){
        // A painted metal rail with pressed panels and square stiles.
        // One instanced strip instead of a draw item for each upright.
        vec2 q=modelPos.xy;
        vec2 fw=max(fwidth(q),vec2(.0002));
        float x=q.x*max(1.,floor(faceData.x/1.96+.5))/max(.02,faceData.x);
        float post=lineAA(fract(x+.5)-.5,.017,max(.0001,fwidth(x))*.53);
        float rib=lineAA(fract(q.x*10.)-.5,.108,.52*fw.x*10.);
        float cap=1.-smoothstep(.042-fw.y,.053+fw.y,min(q.y,faceData.y-q.y));
        float gap=1.-smoothstep(.068-fw.y,.079+fw.y,abs(q.y-.81));
        float shadow=(1.-smoothstep(.078,.174,q.y))*.23;
        vec3 rail=vec3(.175,.187,.198)*(.91+.181*cap);
        base*=1.-shadow-.194*rib*(1.-smoothstep(.025,.17,fw.x));
        base=mix(base,rail,max(max(cap,post),gap*.787));
        spec=.147;
        shine=52.;
    }else if(kind==52){
        // Stretcher bond. Brick colour is per unit, the mortar is
        // filtered separately in each direction at grazing angles.
        if(dist<76. && abs(n.y)<.55){
            vec2 brick=modelPos.xy*vec2(4.,12.5);
            vec2 foot=max(fwidth(brick),vec2(.0001));
            brick.x+=.5*mod(floor(brick.y),2.);
            vec2 joint=.5-abs(fract(brick)-.5);
            vec2 cover=vec2(1.)-smoothstep(vec2(.024,.067)-foot*.5,vec2(.024,.067)+foot*.5,joint);
            cover*=min(vec2(1.),vec2(.089,.219)/foot);
            float shade=hash(floor(brick))-.5;
            float fade=1.-smoothstep(18.,76.,dist);
            vec2 grit=texture(noiseMap,P.xz*.345+P.yy*.296).rg;
            base*=1.+(.31*shade+.31*grit.r+.16*grit.g-.235)*fade;
            base=mix(base,vec3(.529,.489,.427),max(cover.x,cover.y)*fade*.826);
        }
        spec=.063;
        shine=9.;
    }else if(kind==38||kind==39){
        vec2 q=modelPos.xy-vec2(.23,.635);
        float t=mod(crossingTime+(kind==39?24.:0.),48.);
        vec3 bulb=t<20.?vec3(.12,1.,.49):t<23.?vec3(1.,.63,.07):vec3(1.,.063,.024);
        float signalY=t<20.?-.379:t<23.?0.:.379;
        float fw=max(.001,fwidth(q.y));
        float radius=length(q-vec2(0.,signalY));
        base*=.56;
        light+=bulb*(1.-smoothstep(.112-fw,.14+fw,radius))*1.68;
        light+=bulb*exp(-radius*6.23)*(.382-.32*day);
    }else if((kind>=26&&kind<=40)||kind==46||kind==47||(kind>=49&&kind<=51)){
        architecture(base,light,spec,shine,n,ray,ref,dist,fres,day,warm,kind);
    }else if((kind==3||kind==18)&&abs(n.y)<.8){
        curtainWall(base,light,spec,shine,n,ray,ref,dist,fres,day,warm,kind==18);
    }else if(kind==48){
        quayStreet(base,light,n,spec,shine,dist,day);
        ndl=max(0.,dot(n,sun));ref=reflect(ray,n);
    }else if(kind==19 && n.y>.75){
        street(base,light,n,spec,shine,dist,day,ref);
        ndl=max(0.,dot(n,sun));ref=reflect(ray,n);
    }else
#endif
    if(kind==2){
        base*=.48;
        light+=vec3(.19,.32,.39)*(.24+fres+max(0.,ref.y)*.7);
        spec=.66;shine=95.;
    }else if(kind==4 || kind==5){
        vec2 st=abs(n.y)>.6?P.xz:vec2(P.x+P.z,P.y);
        vec2 noise=texture(noiseMap,st*.027).rg;
        base*=.883+.079*noise.r+.16*noise.g;
        if(kind==4 && dist<95.){
            vec2 coord=st/vec2(2.75,3.72);
            float fade=1.-smoothstep(41.,88.,dist);
            float seam=edge(coord,1.35);
            vec2 q=abs(fract(coord)-.5);
            float bolt=1.-smoothstep(.007,.013,length(q-vec2(.46)));
            base*=1.-(.42*seam+.64*bolt+.07*hash(floor(coord)))*fade;
            base+=.04*edge(coord-.007,1.)*fade;
            base*=1.-.17*exp(-abs(P.x+6.8)*2.);
            base*=1.-.16*exp(-abs(P.x-7.)*.93);
        }
        spec=kind==4?.14:.055;
        shine=18.;
#ifdef HEIGHTFIELD
    // Do not evaluate the forest, farm and lane materials beneath a
    // continuous snowpack. Preserve the common track, lamp and fog paths.
    }else if(kind==15 && paving.z<-.51 && P.y>max(19.,climate.x+50.)){
        base=alpineRock(P,n,dist);
        if(dist<90.){
            vec2 t=P.xz+P.y*vec2(.32,.12);
            vec3 crust=texture(snowMap,t*(524./4096.)).rgb;
            float weight=(1.-smoothstep(15.,89.,dist))*smoothstep(.54,.81,n.y);
            base*=1.+weight*.48*(crust.b-.84);
            n=normalize(n+vec3(crust.r-.5,0.,crust.g-.5)*(.54*weight));
        }
        ndl=max(0.,dot(n,sun));ref=reflect(ray,n);
        spec=.053;
    }else if(kind==15){
        vec2 geo=P.xz+geoShift;
#ifdef HEIGHTFIELD
        float inset=paving.z*15.875;
        float d=length(paving.xy)*15.875;
        float clear=max(0.,paving.w);
#else
        float inset=-100.,d=100.,clear=0.;
#endif
        float ds=clamp(length(fwidth(P.xz))*.42,.001,3.);
        float road=smoothstep(-.21-ds,.19+ds,inset);
        pavement=road;
        vec2 t=P.xz+P.y*vec2(.32,.12);
        vec3 fine=texture(noiseMap,t*(586./4096.)).rgb-.5;
        vec3 coarse=texture(noiseMap,t*(46./4096.)).rgb-.5;
        float field=texture(noiseMap,t*(6./4096.)).g;
        float grain=.24*fine.r+.31*fine.g+.39*coarse.r;
        float soil=smoothstep(.68,.9,n.y+grain*.19);
        vec3 meadow=mix(vec3(.159,.266,.123),vec3(.584,.552,.294),smoothstep(.11,.86,field+coarse.g*.66));
        meadow=mix(meadow,vec3(.648,.438,.257)+.19*coarse.rgb,climate.y);
        vec3 stone=mix(vec3(.131,.162,.17),vec3(.55,.498,.389),.53+.56*coarse.g);
        vec2 cliffUV=vec2(abs(n.z)>abs(n.x)?P.x:P.z,P.y)*(463./4096.);
        vec2 mixUV=P.xz*(147./4096.)+P.y*vec2(.022,-.021);
        vec2 smallUV=mat2(687.,-824.,824.,687.)*P.xz/4096.;
        vec3 cliff=texture(soilColor,vec3(cliffUV,2.)).rgb;
        vec3 turf=texture(soilColor,vec3(mixUV,1.)).rgb;
        float close=1.-smoothstep(35.,177.,dist);
        vec3 herbs=texture(soilColor,vec3(smallUV,.0)).rgb;
        vec3 canopy=meadow*mix(vec3(1.),turf*1.79+.246,.808)*mix(vec3(1.),herbs*1.47+.38,.86*close);
        // Tile-local forest cover matches the stand sampler. The broad
        // shadow layer remains as the last crown groups taper off.
#ifdef HEIGHTFIELD
        float woodland=clamp(canopyCover+coarse.g*.19+(field-.5)*.143,0.,1.);
#else
        float woodland=smoothstep(.27,.94,habitat.x);
#endif
        vec3 broad=mix(vec3(.139,.237,.115),vec3(.081,.166,.121),habitat.y);
        float remote=smoothstep(76.,414.,dist);
        vec3 distant=broad*(.919+.727*coarse.r+.225*fine.g);
        canopy=mix(canopy,distant,woodland*(.351+.629*remote));
#ifdef HEIGHTFIELD
        if(dist>124. && woodland>.09){
            float cover=smoothstep(.108,.834,woodland);
            float farWeight=smoothstep(389.,1250.,dist);
            vec3 crowns=woodedSurface(P.xz,dist,sun.y);
            vec3 woodlandBase=crowns*(.77+.39*farWeight+.357*coarse.g+.188*(field-.5));
            canopy=mix(canopy,woodlandBase,cover*smoothstep(124.,327.,dist));
        }
#endif
        // Parcel identity and strength are in spare off-road channels. Sample
        // bent furrows only when visible. Mip-sized terrain already has a base.
#ifdef HEIGHTFIELD
        float cropCover=0.;
        if(paving.w<-.007 && n.y>.942){
            vec3 f=fieldPattern(-paving.w,P.xz);
            // The crop decision belongs to the parcel, not the last
            // vertex outside a road. Leave room for the unploughed bank.
            float edge=-inset+.28*fine.r+.65*coarse.g;
            float farm=f.x*smoothstep(.944,.996,n.y)*smoothstep(4.54-ds,5.7+ds,edge);
            cropCover=farm;
            float cover=f.y;
            vec3 feed=mix(vec3(.169,.332,.107),vec3(.457,.474,.167),smoothstep(.116,.614,cover));
            vec3 wheat=mix(feed,vec3(.662,.549,.278),smoothstep(.492,.855,cover));
            vec3 earth=mix(wheat,vec3(.368,.261,.163),smoothstep(.848,.952,cover));
            float row=dot(P.xz,mix(vec2(3655.,1557.),vec2(-1557.,3655.),step(.51,cover)))/4096.;
            float rows=cos((row+.106*fine.g)*6.283)*.092*(1.-smoothstep(.098,.63,ds));
            float textureScale=.648+.46*turf.r+.352*field+.34*grain+rows-.081*coarse.g;
            float lane=1.-smoothstep(.88-ds,2.41+ds,f.z-.58*coarse.g);
            float hedge=1.-smoothstep(.41-ds,.86+ds,abs(f.z-2.62)+.83*coarse.b);
            vec3 fieldMaterial=mix(earth*textureScale,vec3(.369,.314,.203)*(.91+.67*grain),lane*.74);
            fieldMaterial=mix(fieldMaterial,vec3(.093,.203,.083)*(.91+.51*grain),hedge*.79);
            canopy=mix(canopy,fieldMaterial,farm*.936);
        }
#endif
        float arid=climate.y*smoothstep(.627,.892,n.y);
        vec3 dune=mix(vec3(.64,.447,.273),vec3(.86,.688,.427),field);
        float ripple=cos(dot(P.xz,vec2(25861.,13184.)*(6.2831853/4096.))+2.218*coarse.r);
        canopy=mix(canopy,dune*(.941+coarse.r*.112+close*ripple*.052*(1.-smoothstep(.023,.081,ds))),arid*1.025);
        base=mix(stone*(.134+2.09*cliff),canopy,soil);
        vec2 slopes=mix(texture(soilSlope,vec3(cliffUV,2.)).rg,texture(soilSlope,vec3(smallUV,0.)).rg,soil)-.5;
        fine.rg+=slopes*1.56;
#ifdef HEIGHTFIELD
        float root=0.;
        if(rootGrid.z>0.&&dist<31.){
            vec2 offset=P.xz-rootGrid.xy;
            float margin=max(abs(offset.x),abs(offset.y));
            root=textureLod(rootMap,.5+offset*rootGrid.z,0.).r*(1.-smoothstep(16.,23.,margin));
        }
        if(dist<121.&&inset<.28&&soil>.08&&climate.y<.785&&cropCover<.99){
            float landBlend=(1.-smoothstep(.12,.785,climate.y))*soil*(1.-smoothstep(53.,121.,dist));
            // Natural gaps in the leaf litter reveal grass. Scale and rotate
            // the scans independently with exactly periodic world-space UVs.
            vec2 warping=.152*coarse.gb+.227*coarse.br;
            vec2 lawnUV=mat2(1489.,688.,-688.,1489.)*P.xz/4096.+warping;
            vec2 fallenUV=mat2(2918.,-751.,751.,2918.)*P.xz/4096.-warping.yx;
            vec2 oblique=mat2(802.,2491.,-2491.,802.)*P.xz/4096.+warping.yx;
            float mulch=smoothstep(.19,.84,woodland+root*.82+coarse.g*.625+fine.g*.235);
            float wear=smoothstep(.16,.89,field+coarse.r*.48+fine.r*.12);
            vec3 cover=texture(soilColor,vec3(lawnUV,5.)).rgb;
            vec3 living=mix(vec3(.43,.543,.299),vec3(.785,.746,.513),wear)*cover;
            living*=(.801+.606*herbs+.527*coarse.r)*(.95+.277*field);
            vec2 bumps=texture(soilSlope,vec3(lawnUV,5.)).rg-.5;
            if(mulch>.015){
                float clump=smoothstep(-.14,.198,coarse.r+.811*coarse.b+.113*fine.r);
                vec3 leaves=texture(soilColor,vec3(fallenUV,4.)).rgb;
                leaves=mix(leaves,texture(soilColor,vec3(oblique,4.)).rgb,clump);
                vec3 litter=leaves*(.864+.67*grain+.694*coarse.r)*vec3(.774,.674,.517);
                float green=smoothstep(-.159,.275,coarse.b+.36*coarse.g-root*.78-.146);
                living=mix(living,litter,mulch*(.947-.744*green));
                vec2 twigs=texture(soilSlope,vec3(fallenUV,4.)).rg-.5;
                vec2 drift=texture(soilSlope,vec3(oblique,4.)).rg-.5;
                bumps=mix(bumps,mix(twigs,vec2(drift.y,-drift.x),clump),mulch);
            }
            float natural=landBlend*(1.-smoothstep(.68,.93,arid))*(1.-cropCover);
            base=mix(base,living,natural*.877);
            fine.rg=mix(fine.rg,bumps*2.09,natural*.76);
        }
#endif
        float sand=1.-smoothstep(.64,3.9,P.y+grain*1.27);
        base=mix(base,vec3(.664,.583,.423),sand*soil);
#ifdef HEIGHTFIELD
        // Sand between buildings is compacted ground, not a field of
        // regular dune ripples. A second orientation of the gravel and
        // lawn scans breaks the pattern at eye height. The integer
        // transforms keep the same texel when the world origin moves.
        if(dist<94.&&inset<.18&&soil>.09&&cropCover<.8){
            float prox=(1.-smoothstep(32.,94.,dist))*soil*(1.-cropCover);
            vec2 offset=mat2(311.,-591.,591.,311.)*P.xz/4096.;
            vec2 patch=texture(noiseMap,offset+.043*coarse.gb).bg-vec2(.5);
            float dry=smoothstep(.43,.92,climate.y);
            float mark=smoothstep(-.097,.181,patch.x+.73*coarse.r+.124*fine.g);
            vec2 rotate=mat2(2549.,1297.,-1297.,2549.)*P.xz/4096.+.087*coarse.rg;
            vec3 cover=texture(soilColor,vec3(rotate,dry>.53?2.:5.)).rgb;
            float flakes=clamp(dot(cover,vec3(.443,1.324,.219)),.41,1.53);
            vec3 faded=base*(.732+.31*flakes)+vec3(.057,.028,-.009);
            vec3 grit=vec3(.621,.514,.371)*(.407+1.11*cover+.195*mark);
            vec3 ground=mix(faded,grit,dry);
            base=mix(base,ground,prox*mix(.19+.42*mark,.84,dry));
            base*=1.+prox*(.42*patch.x+.51*patch.y+.181*coarse.g-.51*root);
            if(dry>.53)fine.rg+=prox*.81*patch;
        }
        // A coarse occupied-block sample suppresses farmland inside the
        // city. Actual hardscape and lane edges are drawn over this layer.
        // Reuse two existing vegetation scans at different physical scales.
        if(streetGrid.z>0. && dist<94. && inset<-.09 && soil>.14){
            vec2 chart=.5+(P.xz-streetGrid.xy)*streetGrid.z;
            float planted=smoothstep(.026,.181,pavementAt(chart).r)*soil;
            planted*=smoothstep(.28,1.32,P.y)*(1.-smoothstep(41.,94.,dist));
            if(planted>.006){
                vec2 uv=mat2(759.,1191.,-1191.,759.)*P.xz/4096.+.062*coarse.rb;
                vec3 sod=texture(soilColor,vec3(uv,5.)).rgb;
                float dry=smoothstep(.177,.825,climate.y+.257*(field-.5)+.207*coarse.b);
                float cover=smoothstep(.129,.732,field+.38*coarse.g+.119*fine.b+.323*(turf.b-.417));
                vec3 green=mix(vec3(.135,.211,.092),vec3(.327,.352,.163),cover);
                vec3 fading=mix(vec3(.381,.317,.222),vec3(.537,.462,.301),cover);
                vec3 meadow=mix(green,fading,dry);
                float grit=dot(sod-vec3(.418),vec3(1.72,.761,.32));
                float stems=dot(herbs-vec3(.418),vec3(.81,1.39,.62));
                float spots=smoothstep(.021,.297,grit-.144*coarse.g+.072*fine.r);
                vec3 colour=mix(meadow,vec3(.416,.354,.243),spots*.386);
                colour*=clamp(1.+1.21*grit+.812*stems+.41*grain+.309*coarse.r,.42,1.58);
                base=mix(base,colour,planted*.936);
            }
        }
        base*=1.-.69*root;
#endif
        // Worn gravel at the lane edge, a damp drainage strip, then an
        // irregular lip of taller grass. All distances are from the same
        // signed pavement field used for tyre contact.
#ifdef HEIGHTFIELD
        if(inset<-.12 && inset>-8.4 && dist<277. && d+inset>3.56 && n.y>.8){
            float border=-inset+.26*fine.g+.51*coarse.b;
            float grass=smoothstep(.72,1.98,border)*(1.-smoothstep(4.54,6.81,border));
            float drain=1.-smoothstep(.08+ds,.72+ds,abs(border-3.57));
            float mixIn=grass*smoothstep(3.56,3.89,d+inset)*smoothstep(.8,.96,n.y)*(1.-smoothstep(93.,277.,dist));
            vec3 bank=mix(vec3(.32,.373,.194),vec3(.61,.484,.293),climate.y);
            float fleck=clamp(.37+1.17*turf.g+.75*herbs.g+.25*grain,.41,1.43);
            base=mix(base,bank*fleck,.52*mixIn);
            base*=1.-mixIn*(.057+.217*drain);
        }
#endif
        base*=.96+(.68-.452*arid)*grain;
        base*=.64+.36*smoothstep(-1.96,-.45,P.y+.36*grain);
        float snow=smoothstep(climate.x-5.,climate.x+45.,P.y+coarse.r*59.+fine.g*13.)*smoothstep(.53,.87,n.y+grain*.39);
#ifdef HEIGHTFIELD
        if(P.y>max(3.,climate.x-22.) && road<.999){
            vec3 ridgeN=n;
            vec3 rock=alpineRock(P,ridgeN,dist);
            float f=smoothstep(-12.,46.,P.y-climate.x+6.*coarse.r)*smoothstep(3.,19.,P.y);
            base=mix(base,rock,f);
            n=normalize(mix(n,ridgeN,f));
            snow*=1.-f;
            if(dist<80.){
                vec3 crust=texture(snowMap,t*(524./4096.)).rgb;
                float strength=(1.-smoothstep(22.,80.,dist))*f*smoothstep(.55,.87,n.y);
                base*=1.+strength*.51*(crust.b-.819);
                fine.rg+=strength*(crust.rg-.5);
            }
        }
#endif
        if(snow>0.){
            vec4 ice=texture(snowMap,t*(524./4096.));
            base=mix(base,vec3(.833,.912,.992)*(.145+.705*ice.b),snow);
            fine.rg+=ice.rg-.5;
        }
        float edgeLine=(1.-smoothstep(.049,.119+ds*.56,abs(inset-.416)))*min(1.,.141/ds)*clear;
        // A 6.14 m neighbourhood street gets a flush concrete footway
        // following the measured lane edge, including bends and junctions.
        // No independent strip meshes, terrain offsets or z fighting.
        float localLane=1.-smoothstep(.161,.397,abs(d+inset-2.98));
        edgeLine*=1.-.94*localLane;
        float mainRoute=smoothstep(3.69,4.52,d+inset);
        float dashed=(1.-smoothstep(.044,.117+ds*.63,abs(d-.116)))*min(1.,.117/ds)*clear*mainRoute;
#ifdef HEIGHTFIELD
        // The triangle wave in the unused half of the canopy channel
        // remains continuous across narrow road segments and tile seams.
        float phase=-canopyCover;
        float rural=smoothstep(.04,.19,phase)*(1.-smoothstep(96.,208.,dist));
        float centre=(1.-smoothstep(.04,.099+ds*.61,d))*min(1.,.147/ds);
        float stroke=smoothstep(.536-.086*ds,.733+.086*ds,phase);
        dashed=mix(dashed,centre*stroke*clear,rural);
#else
        float rural=0.;
#endif
        float wheel=.026*exp(-abs(abs(d-(inset+d)*.475)-.96)*3.);
        vec2 roadUV=P.xz*vec2(889.,922.)/4096.;
        vec3 bitumen=texture(soilColor,vec3(roadUV,3.)).rgb;
        float coat=.92+.14*coarse.g+.181*coarse.b;
        float dust=smoothstep(.513,1.32,coarse.g+fine.r*.86+.57);
        float shoulder=exp(-max(0.,inset)*1.185);
        float gravel=smoothstep(-2.94,-.86,inset+fine.g*.32)*(1.-smoothstep(-.24,.19,inset));
        float chalk=clamp(.864+fine.b*.336+.261*coarse.r,.31,1.);
        vec3 asphalt=vec3(.226,.233,.245)*(.463+1.624*bitumen)*coat+grain*.112-wheel;
        asphalt+=vec3(.053,.047,.038)*(dust*.67+shoulder);
        // Repairs and road wear, fixed in the floating world frame.
        if(road>.001&&dist<95.){
            vec2 seams=P.xz*vec2(331.,187.)/4096.+.006*vec2(fine.g,coarse.r)+.029*coarse.bg;
            vec2 block=fract(seams);
            vec2 border=min(block,1.-block)*vec2(12.375,21.905);
            float tar=(1.-smoothstep(.021,.044+ds,min(border.x,border.y)))*min(1.,.04/ds);
            vec2 zone=floor(seams);
            float patch=hash(mod(zone+vec2(9.,4.),vec2(331.,187.)));
            float blend=(1.-smoothstep(38.,95.,dist))*smoothstep(.06,.49,clear);
            asphalt*=1.+blend*(.193*(patch-.5)-tar*(.115+.345*patch));
        }
        base=mix(base,mix(vec3(.284,.263,.215),bitumen,.496)+grain*.172,gravel*.86);
        fine.rg=mix(fine.rg,(texture(soilSlope,vec3(roadUV,3.)).rg-.5)*1.85,road);
        asphalt=mix(asphalt,vec3(.81,.846,.849),edgeLine*chalk);
        asphalt=mix(asphalt,mix(vec3(1.,.751,.268),vec3(.911,.872,.74),rural),dashed*chalk);
        asphalt+=.019*(1.-smoothstep(.0,.88,abs(inset-.36)));
        if(dist>40.)asphalt=mix(asphalt,vec3(.241,.249,.261),smoothstep(40.,360.,dist)*.48);
#ifdef HEIGHTFIELD
        // The nearest junction owns the half-block. Its four physical
        // branches come from the same street masks as the route planner.
        if(streetGrid.z>0. && dist<215. && road>.03 && localLane>.02 && P.y>.05){
            vec2 delta=P.xz-streetGrid.xy;
            vec2 cell=floor(delta/96.+.5);
            vec2 q=delta-96.*cell;
            bool east=abs(q.x)>abs(q.y);
            float s=east?abs(q.x):abs(q.y);
            float side=east?-sign(q.x)*q.y:sign(q.y)*q.x;
            int gate=east?(q.x<0.?1:2):(q.y<0.?4:8);
            if(s>3.05 && abs(side)<2.875 && max(abs(cell.x),abs(cell.y))<15.){
                ivec2 node=ivec2(round(texelFetch(pavingMap,ivec2(cell)+ivec2(594,978),0).rg*255.));
                if((node.x&gate)!=0){
                    bool crossing=(node.y&8)!=0;
                    bool through=(node.y&(east?1:2))!=0;
                    bool stop=(node.y&4)!=0 && (crossing||!through);
                    float at=crossing?8.68:5.44;
                    float ink=0.;
                    if(crossing && s<8.4){
                        float stripe=abs(fract(side/.774+.5)-.5)*.774;
                        float edge=max(abs(s-6.06)-1.538,max(abs(side)-2.578,stripe-.216));
                        ink=(1.-smoothstep(-ds,ds,edge))*min(1.,.401/ds);
                    }
                    if(stop){
                        float edge=max(abs(s-at)-.167,abs(side-1.419)-1.285);
                        ink=max(ink,(1.-smoothstep(-ds,ds,edge))*min(1.,.334/ds));
                    }
                    if((through||stop) && s>at && abs(side)<.55){
                        // 15 dash periods in a block. The dashed line keeps
                        // its phase when the nearer endpoint changes.
                        float gaps=abs(fract(s/6.4+.5)-.5)*6.4-1.19;
                        if(stop&&s<at+6.15)gaps=-.4;
                        float edge=max(gaps,abs(side)-.062);
                        float stripe=(1.-smoothstep(-ds,ds,edge))*min(1.,.12/ds);
                        ink=max(ink,stripe*(through?1.:1.-smoothstep(at+5.8,at+7.2,s)));
                    }
                    float age=.824-.014*float(node.y>>4);
                    float wear=clamp(age+.415*grain+.456*fine.b+.221*coarse.r,.13,.923);
                    float visible=localLane*clear*(1.-smoothstep(99.,215.,dist));
                    asphalt=mix(asphalt,vec3(.86,.847,.781),ink*wear*visible);
                }
            }
        }
#endif
        if(homePort!=0 && abs(P.x)<408. && abs(P.z)<307. && P.y<2.31){
            // The earth fill between the waterfront foundations is dry
            // hardstanding. It used to inherit the sea-level beach material.
            vec2 rear=abs(P.xz+vec2(32.,218.))-vec2(370.,85.);
            vec2 bank=abs(vec2(abs(P.x)-247.,P.z-53.))-vec2(86.,175.);
            float a=max(rear.x,rear.y),b=max(bank.x,bank.y);
            float surface=(1.-smoothstep(-1.,4.,min(a,b)))*smoothstep(-1.72,-.16,P.y)*smoothstep(.697,.882,n.y);
            float rearLane=abs(mod(P.z+193.,41.)-20.5);
            float bankLane=abs(mod(abs(P.x)-189.,43.)-21.5);
            float crossStreet=abs(mod(P.z+100.,33.)-16.5);
            float narrow=a<b?rearLane:min(bankLane,crossStreet*1.245);
            float width=a<b?2.92:2.47;
            float sealed=1.-smoothstep(width-.17-ds,width+.19+ds,narrow);
            vec2 grating=abs(fract(P.xz/vec2(2.25,3.65))-.5);
            float seam=(1.-smoothstep(.007,.016+ds*.52,min(grating.x,grating.y)))*min(1.,.027/ds);
            float curb=(1.-smoothstep(.021,.117+ds,abs(narrow-width-.133)))*min(1.,.176/ds);
            float stain=smoothstep(-.32,.47,coarse.b+fine.g*.21);
            vec3 yard=(vec3(.34,.337,.309)+.196*bitumen+.22*grain)*(1.-.29*seam-.11*stain);
            yard=mix(yard,asphalt*.94,sealed);
            yard*=1.-.362*curb;
            base=mix(base,yard,surface*(1.-road));
        }
        base=mix(base,asphalt,road);
        if(localLane>.015 && inset<.391 && inset>-2.55 && dist<244.){
            float a=localLane*(1.-smoothstep(151.,244.,dist));
            float gutter=1.-smoothstep(.109,.137+ds,abs(inset-.056));
            float foot=smoothstep(-.14-ds,.126+ds,-inset)*(1.-smoothstep(1.69-ds,1.844+ds,-inset+.052*fine.g));
            vec2 tile=abs(fract(P.xz*.75)-.5);
            float joint=(1.-smoothstep(.006,.018+ds,min(tile.x,tile.y)))*min(1.,.025/ds);
            float edge=1.-smoothstep(.019,.043+ds,abs(inset+.229));
            float slab=.955+.166*fine.g+.174*coarse.b-.273*joint-.335*edge;
            vec3 walk=mix(vec3(.443,.422,.387),vec3(.359,.362,.351),dust);
            vec2 walkUV=mat2(1872.,825.,-825.,1872.)*P.xz/4096.;
            walk*=clamp(.28+1.706*texture(soilColor,vec3(walkUV,6.)).rgb,.532,1.489);
            base=mix(base,walk*slab,a*foot);
            base=mix(base,(.513+.27*grain)*walk,a*gutter*.917);
#ifdef HEIGHTFIELD
            if(dist<58. && streetGrid.z>0.) {
                // The tangent is snapped to each projected 96 m edge.
                // Keep the gratings outside crossings and driveway mouths.
                vec2 along=P.xz-streetGrid.xy;
                vec2 lane=along-96.*floor(along/96.+.5);
                float u=max(abs(lane.x),abs(lane.y));
                float g=abs(abs(u-24.)-9.);
                float gravel=smoothstep(-.19,.26,.41*coarse.r+grain+.26*fine.b);
                float stain=1.-smoothstep(.06,.38,abs(inset+.171));
                base*=1.-a*(.28*stain+.077)*gravel;
                float shade=1.-smoothstep(.42-ds,.51+ds,g);
                if(shade>.004) {
                    float fw=min(.5,ds*10.);
                    float slots=1.-smoothstep(.252-fw,.252+fw,abs(fract(g*10.)-.5));
                    float frame=1.-smoothstep(.136,.171+ds,abs(inset-.021));
                    float hole=frame*shade*(1.-smoothstep(21.,58.,dist))*a;
                    base=mix(base,vec3(.168,.17,.173)*(.91-.68*slots+.25*grain),hole);
                }
            }
#endif

        }
#ifdef HEIGHTFIELD
        // A filtered street map survives patches much coarser than a lane.
        if(streetGrid.z>0. && dist>44. && P.y>1.1){
            vec2 offset=(P.xz-streetGrid.xy)*streetGrid.z;
            float extent=max(abs(offset.x),abs(offset.y));
            if(extent<.5){
                vec2 uv=offset+.5;
                vec2 info=pavementAt(uv);
                if(info.r>.018){
                    float fade=smoothstep(44.,126.,dist)*(1.-smoothstep(.40,.496,extent))*smoothstep(.011,.247,info.r);
                    float pavement=smoothstep(.259,.523,info.r);
                    float lane=smoothstep(.643,.839,info.r);
                    vec3 grass=mix(base,vec3(.198,.252,.149),.66);
                    vec3 yard=mix(grass,vec3(.401,.39,.364),pavement);
                    yard=mix(yard,vec3(.203,.213,.227),lane);
                    vec2 along=streetGrid.z*sun.xz/max(.28,sun.y);
                    float roof=pavementAt(clamp(uv+along*8.1,.000521,.999456)).g;
                    float higher=pavementAt(clamp(uv+along*23.6,.000521,.999456)).g;
                    float contact=smoothstep(.016,.113,info.g);
                    float shade=max(smoothstep(.031,.115,roof),smoothstep(.146,.228,higher));
                    yard*=(1.-.29*contact-.258*shade*day)*(.94+.29*coarse.r+.41*grain);
                    base=mix(base,yard,fade*(1.-.87*road));
                }
            }
        }
        // Metre-scale yard samples share the road atlas. The red channel
        // is the sealed fraction and green gives the dry material value.
        // Preserve painted roads, steep banks, snow and the active shore.
        if(streetGrid.z>0. && dist<199. && P.y>.05){
            vec2 yard=P.xz-yardGrid;
            if(max(abs(yard.x),abs(yard.y))<286.5){
                vec2 pixel=yard+288.+yardPhase;
                pixel-=576.*step(vec2(576.),pixel);
                vec2 uv=(pixel+vec2(1.,963.))/vec2(960.,1540.);
                vec2 code=textureLod(pavingMap,uv,0.).rg;
                if(code.r>.02){
                    // Keep the antialiasing band around the paved edge a few
                    // centimetres wide at walking distance. At longer ranges
                    // it approaches the original smoothly filtered metre mask.
                    float closeYard=1.-smoothstep(44.,96.,dist);
                    float width=mix(.471,clamp(.036+ds,.036,.471),closeYard);
                    float weight=smoothstep(.5-width,.5+width,code.r)*(1.-road)*(1.-smoothstep(127.,198.,dist));
                    weight*=smoothstep(.79,.973,n.y)*(1.-snow)*smoothstep(.06,.91,P.y);
                    float value=code.g/code.r;
                    // Distinct values mark the axis of a parking row. The
                    // 8/3 m pitch divides a 96 m cell and the 4096 m rebase.
                    // Bilinear interpolation of two material codes can yield an
                    // unrelated third material. At joins, use the category at
                    // the actual pixel centre while retaining fractional cover.
                    if(dist<96. && ((value>.038 && value<.32)||(value>.464&&value<.634)||
                                     (value>.637&&value<.955))){
                        vec2 exact=texelFetch(pavingMap,ivec2(floor(pixel))+ivec2(1,963),0).rg;
                        if(exact.r>.1)value=mix(value,exact.g/exact.r,closeYard);
                    }
                    float row=max(1.-smoothstep(.114,.298,value),smoothstep(.659,.914,value));
                    bool alongX=value<.5;
                    value=mix(value,.32157,row);
                    float cement=smoothstep(.279,.621,value);
                    vec2 pitch=abs(fract((P.xz+vec2(3.149,1.97))*.25)-.5)*4.;
                    float joint=(1.-smoothstep(.011,.038+ds,min(pitch.x,pitch.y)))*min(1.,.047/ds);
                    float stain=smoothstep(.087,.538,coarse.g+fine.g*.32);
                    float worn=smoothstep(.376,.874,dust*.53+.39*field);
                    vec3 mineral=mix(vec3(.284,.291,.302),vec3(.466,.451,.413),cement);
                    mineral*=.743+.504*value+.31*grain+.183*coarse.b-.095*stain;
                    mineral*=1.-joint*(.129+.192*cement)-.116*(1.-code.r);
                    vec3 traffic=mix(asphalt*(.86+.21*worn),mineral,.76+.24*cement);
                    bool smallStone=value>.435&&value<.498;
                    if((smallStone||(value>.592&&value<.655)) && dist<118.){
                        // Short courses for concrete pavers, longer ones for
                        // flagstones. Both bond patterns repeat over 4096 m.
                        vec2 rate=smallStone?vec2(3.5,7.):vec2(1.5,3.);
                        vec2 tiling=P.xz*rate;
                        tiling.x+=mod(floor(tiling.y),2.)*.5;
                        vec2 edge=(.5-abs(fract(tiling)-.5))/rate;
                        float gap=(1.-smoothstep(.001,.007+ds,min(edge.x,edge.y)))*min(1.,.013/ds);
                        float stone=hash(mod(floor(tiling),4096.*rate));
                        float near=1.-smoothstep(.036,.213,ds);
                        vec3 tile=smallStone?
                            mix(vec3(.328,.323,.307),vec3(.521,.503,.475),.293*field+.661*stone):
                            mix(vec3(.456,.425,.372),vec3(.634,.597,.516),.37*field+.51*stone);
                        tile*=.891+.29*grain+.22*coarse.r-.071*dust;
                        vec2 chipUV=mat2(2221.,-817.,817.,2221.)*P.xz/4096.;
                        vec3 chips=texture(soilColor,vec3(chipUV,6.)).rgb;
                        tile*=clamp(.329+1.429*chips+.143*stone,.652,1.349);
                        tile*=1.-gap*.351-.031*joint;
                        traffic=mix(traffic,tile,(smallStone?.136:.46)+near*(smallStone?.864:.54));
                    }
                    if(row>.001){
                        float t=alongX?P.x:P.z;
                        float pitch=abs(fract(t*.375+.5)-.5)/.375;
                        float roadAxis=alongX?P.z-streetGrid.y:P.x-streetGrid.x;
                        float depth=abs(abs(roadAxis-96.*floor(roadAxis/96.+.5))-7.27);
                        float end=abs(depth-2.428);
                        float stripe=min(pitch,max(end,pitch-.404));
                        float mark=(1.-smoothstep(.031,.062+ds,stripe))*min(1.,.081/ds);
                        float closeRow=row*closeYard;
                        if(closeRow>.005){
                            // Oil staining between two parallel, worn tracks.
                            // Pitch and wheel locations are in physical metres.
                            float within=1.333333-pitch;
                            float tire=exp(-abs(within-.839)*6.1);
                            float spot=(1.-smoothstep(.17,.842,within))*(1.-smoothstep(.4,2.32,depth));
                            float rub=.184*tire+.25*spot*(.42+.58*stain);
                            float join=1.-smoothstep(.016,.052+ds,abs(depth-2.584));
                            vec3 plain=vec3(.202,.207,.216)*(.376+1.94*bitumen)*coat;
                            plain=plain*(1.043-rub-.56*join)+.081*grain+.022*dust;
                            float edge=smoothstep(2.568-ds,2.627+ds,depth);
                            traffic=mix(traffic,mix(plain,mineral*.845,edge),closeRow);
                        }
                        float flake=smoothstep(.113,.417,bitumen.r+grain*.79+.164);
                        traffic=mix(traffic,vec3(.789,.761,.658),row*mark*(.872+.23*grain-.17*stain)*(.514+.486*flake));
                    }
                    base=mix(base,traffic,weight);
                    pavement=max(pavement,.72*weight);
                    fine.rg*=1.-weight*.58;
                }
            }
        }
        // Recover distant streets after terrain grid points diverge by
        // more than the width of a lane. Close to the player only the
        // signed metric paving field determines the interaction boundary.
        if(townVector.y!=0. && dist>82. && insideSkyline(P.xz)){
            vec2 uv=skylineUV(P.xz);
            float parcel=textureLod(skyline,uv,0.).g;
            float remote=smoothstep(82.,217.,dist)*smoothstep(.009,.178,parcel);
            float built=smoothstep(.273,.539,parcel);
            float lane=smoothstep(.661,.898,parcel);
            vec3 surface=mix(vec3(.162,.229,.115),vec3(.375,.364,.336),built);
            surface=mix(surface,vec3(.169,.178,.191),lane)*(.91+.176*coarse.r+.154*field);
            base=mix(base,surface,remote);
            float lights=lane*(1.-smoothstep(.11,.49,day));
            light+=remote*lights*vec3(.181,.132,.077);
        }
#endif
        if(geo.y< -120.&&geo.y> -300.&&abs(geo.x)<401.&&road<.1&&P.y<0.){
            vec2 bp=abs(mod(geo-vec2(0.,-152.),vec2(32.,41.))-vec2(16.,20.5));
            float st=1.-smoothstep(3.24,3.37,bp.y);
            st*=smoothstep(-295.,-278.,geo.y);
            float curb=1.-smoothstep(.0,.155,abs(bp.y-3.12));
            float sep=(1.-smoothstep(.035,.097,bp.y))*(1.-smoothstep(.22,.28,abs(fract(geo.x*.14)-.5)));
            vec3 paved=vec3(.391,.423,.44)+grain*.173-.058*edge(geo/vec2(2.7,2.2),1.37);
            base=mix(paved,asphalt+vec3(.31,.195,.08)*sep+vec3(.31)*curb,st);
        }
        n=normalize(n+vec3(fine.r,0.,fine.g)*(.41-.21*road)*close);
        ndl=max(0.,dot(n,sun));ref=reflect(ray,n);
        spec=.043+.08*road;
#endif
    }else if(kind==12){
        vec2 uv=P.xz+P.y*.13;
        vec3 s=texture(noiseMap,uv*.092).rgb;
        float tint=texture(noiseMap,uv*.012).g;
        float ripple=.04*sin(P.y*24.+uv.x*5.+s.g*6.);
        base*=.45+.57*s.g+.31*s.r+.64*tint+ripple;
        spec=.025;
    }else if(kind==7 || kind==11){
        vec2 st=vec2(P.x+P.z,P.z*.3+P.y);
        vec2 detail=texture(noiseMap,st*.097).rg;
        if(kind==11){
            base*=.51+.69*detail.r+.32*detail.g;
            light+=vec3(.17,.149,.021)*pow(max(.0,dot(ray,sun)),4.)*detail.g;
            if(world==3){
                float cover=smoothstep(.18,.34,n.y+detail.r*.29-.16);
                base=mix(base,vec3(.816,.891,.928)*(.78+.36*detail.g),cover);
            }
        }else{
            base*=.53+.58*detail.g+.37*texture(noiseMap,st*.017).r;
            base*=.62+.38*smoothstep(-2.,.5,P.y+detail.g);
        }
        spec=.025;
    }else if(kind==8){
        base*=1.-edge(vec2(P.x+P.z,P.y)/vec2(.28,1.),1.4)*.48;
    }else if(kind==0){spec=.26;shine=67.;}
    if(world>0 && (kind==12 || kind==7)){
        vec2 rock=P.xz+((world==2||world==3)?mod(geoShift,1000.):vec2(0.));
        vec2 coord=rock+P.y*vec2(.32,.21);
        float bands=texture(noiseMap,coord*.018).g;
        float fine=texture(noiseMap,coord*.092).g;
        if(world==1){
            float wet=1.-smoothstep(seaLevel-.1,seaLevel+3.7,P.y+1.2*fine);
            float film=0.,age=0.,foot=0.;
            if(pass==0 && dist<179. && max(abs(rock.x),abs(rock.y))<222. && tide.y>1.){
                float d=wavePhase(rock);
                age=d/tide.z;
                // The sequence wraps offshore while a previous wash can
                // still be draining. Keep local age continuous for 30 s.
                if(age< -46.)age+=92.;
                if(age> -3. && age<31.){
                    float summit=tide.y*shelfGain(rock);
                    float front=pulseEnvelope(min(age*tide.z,0.));
                    float high=seaLevel+summit*front;
                    float trace=1.-smoothstep(-.51,.71,P.y-high+.87*(fine-.63));
                    float reach=1.-smoothstep(82.,179.,dist);
                    float dry=smoothstep(2.5+3.*bands,19.+11.*fine,age);
                    film=trace*(1.-dry)*reach;
                    wet=max(wet,film);
                    float m=coast(rock);
                    foot=P.y-seaLevel-tide.y*m-windWave(rock,m);
                }
            }
            base=mix(vec3(.095,.104,.125),vec3(.337,.31,.296),bands*.52+fine*.46);
            base*=.77+.23*smoothstep(.05,.78,n.y)+.053*sin(19.*P.y+bands*11.);
            // Fine basalt striations. Use the same resident rock sample as
            // the terrestrial cliffs, without allocating a planetary copy.
            if(dist<91.){
                vec2 uv=(coord*mat2(.67,.74,-.74,.67)+vec2(P.y*.45,-P.y*.26))*.226;
                vec3 fleck=texture(soilColor,vec3(uv,2.)).rgb;
                vec2 slope=texture(soilSlope,vec3(uv,2.)).rg-.5;
                vec2 s2=texture(soilSlope,vec3(coord*.053,2.)).gr-.5;
                float close=1.-smoothstep(33.,90.,dist);
                vec2 bump=(slope*1.63+s2*.84)*close;
                n=normalize(n+vec3(bump.x,.0,bump.y));
                ndl=max(dot(n,sun),0.); ref=reflect(ray,n);
                base*=mix(vec3(1.),.262+2.17*fleck,close);
                wet=max(wet,.34*close*smoothstep(.18,.716,fine+.41*bands));
            }
            if(kind==7 && dist>=41.) {
                // Two intersecting joint families, in world metres. Project
                // down the cliff rather than stretching a top view over it.
                float u=dot(rock,vec2(.707,-.707))+.095*P.y;
                float v=dot(rock,vec2(.707,.707))-.18*P.y;
                vec2 cleft=texture(noiseMap,vec2(u,v)*.025+P.y*vec2(.003,.004)).rg;
                vec2 seam=texture(noiseMap,vec2(v,u)*.112+P.y*vec2(-.019,.012)).rg;
                float fracture=smoothstep(.006,.087,abs(.61*cleft.x+.39*seam.x-.514));
                float vein=smoothstep(.12,.56,seam.y+.11*cleft.y);
                float coast=smoothstep(-18.,7.,P.y+mix(-8.,8.,cleft.y));
                float strength=smoothstep(41.,92.,dist);
                base*=mix(1.,(.27+1.23*cleft.y)*(.56+.31*vein+.42*fracture)*(.61+.49*coast),strength);
                n=normalize(n+strength*(vec3(cleft.x,seam.y,cleft.y)-.5)*.59);
                ndl=max(dot(n,sun),0.);ref=reflect(ray,n);
            }
            base*=1.-.37*wet;
            spec=.19+.41*wet;shine=36.;
            if(film>.007){
                // Retained water in depressions reflects the same sky that
                // the sea samples. Runoff streaks thin and fragment uphill.
                float drain=smoothstep(.0,6.6,age);
                vec2 scroll=vec2(.018*age,age*(.39-.82*drain));
                vec3 flow=texture(noiseMap,rock*vec2(.149,.068)+scroll*.19+.033*bands).rgb;
                float pool=smoothstep(.46,.774,n.y+.17*flow.x-.32*fine);
                float streak=smoothstep(.19,.728,.61*flow.y+.32*bands+.23*fine);
                vec3 coat=normalize(mix(n,vec3(0.,1.,0.),.27*pool)+vec3(flow.y-.5,0.,flow.z-.5)*.14);
                vec3 reflected=reflect(ray,coat);
                vec2 env=vec2(atan(reflected.z,reflected.x)*.15915494+.5,
                              asin(clamp(abs(reflected.y),.0,1.))*.63661977);
                vec3 light=textureLod(streetGlow,env,0.).rgb;
                float grazing=1.-clamp(abs(dot(coat,ray)),.0,1.);
                float fres=.036+.89*grazing*grazing*grazing;
                vec3 sheen=vec3(.023,.051,.064)*(.59+.42*flow.g)+light*(.34+fres*1.31);
                brine=film*(.34+.61*pool)*streak*sheen;
                // Foam left in rock fissures, dissipating after inundation.
                float rivulet=.31*flow.g+.24*flow.r+.18*fine+.27*bands;
                float froth=(1.-smoothstep(.012,.109,abs(rivulet-.52)))*smoothstep(.24,.66,flow.b);
                float retreat=1.-smoothstep(.09,1.29+.87*streak,abs(foot)+fine*.57);
                float lip=1.-smoothstep(.12,.76,abs(foot)+(flow.x-.5)*.81);
                brine+=vec3(.69,.81,.84)*film*(.19+.81*pool)*
                    (.21*lip+.32*froth*retreat+.066*froth*(1.-smoothstep(2.2,10.,age)));
            }
        }else{
            float cap=world==3?1.:smoothstep(18.,39.,P.y+18.*(bands-.5)+6.*(fine-.5));
            float settle=smoothstep(.45,.742,n.y+.364*(bands-.5)+.166*(fine-.5));
            float snow=cap*settle;
            if(world==2){
                // Frost in sheltered gullies and across high, wind-scoured ridges.
                float drift=texture(noiseMap,vec2(.015*rock.x-.023*rock.y,.16*P.y)+.036*bands).g;
                snow=cap*mix(.23,.99,smoothstep(.216,.61,n.y+.72*(drift-.52)+.312*(bands-.51)));
                // Iron oxide sand, olivine seams and exposed darker rock.
                // All detail uses the resident terrestrial mineral arrays.
                float shelf=smoothstep(.23,.84,n.y);
                float ash=smoothstep(.43,.79,.25*bands+.46*fine+.29*drift);
                vec3 rust=mix(vec3(.164,.099,.082),vec3(.694,.354,.218),.24*bands+.37*fine+.39*drift);
                base=mix(base*vec3(.69,.843,1.04),rust,.394+.29*(1.-shelf)+.25*ash);
                base*=.749+.37*drift;
                if(dist<75.&&snow<.985){
                    vec2 uv=(coord*mat2(.817,.576,-.576,.817)+vec2(-.488,.203)*P.y)*.23;
                    float silt=texture(soilColor,vec3(uv,2.)).g;
                    vec2 micro=texture(soilSlope,vec3(uv,2.)).rg-.5;
                    float nearby=(1.-smoothstep(29.,75.,dist))*(1.-snow);
                    base*=mix(1.,.176+2.31*silt,nearby);
                    vec2 q=texture(soilSlope,vec3(coord*.059,2.)).gr-.5;
                    micro=(micro*1.466+q*.97)*nearby;
                    n=normalize(n+vec3(micro.x,0.,micro.y));
                    ndl=max(dot(n,sun),0.);ref=reflect(ray,n);
                }
            }
            // On level runs the substrate is fully occluded. Avoid the
            // dependent rock samples on the largest part of the frame.
            if(world==3&&n.y>=.95)snow=1.;
            else if(world==3){
                // Broad, wind-facing ribs remain visible beyond the point
                // where the millimetre-scale normal map has mip-filtered out.
                float distant=smoothstep(138.,691.,dist);
                float striae=texture(noiseMap,vec2(rock.x*.013-rock.y*.021,P.y*.016+rock.y*.007)+.052*bands).g;
                float fracture=texture(noiseMap,vec2(rock.x*.029+rock.y*.042,P.y*.166+rock.y*.012)+.055*bands).g;
                striae=mix(striae,fracture,.35);
                float ribs=.6*(striae-.5)+.4*(bands-.5);
                snow=mix(snow,smoothstep(.371,.834,n.y+.465*ribs+.233*(fine-.5)),distant);
                base=mix(vec3(.097,.11,.145),vec3(.483,.453,.419),.42*bands+.35*fine+.23*striae);
                base*=.43+.69*striae+.16*fine;
                // Wind-scoured rock faces. The slope and noise are shared
                // with snow deposition so edges follow the strata.
                float ridge=1.-smoothstep(.58,.916,n.y);
                snow*=1.-ridge*smoothstep(.478,.745,.37*bands+.26*fine+.37*fracture);
                snow=mix(snow,1.,smoothstep(.872,.95,n.y));
                if(snow<.995&&dist<221.){
                    vec2 xz=rock*mat2(.781,.624,-.624,.781);
                    vec2 seam=mix(vec2(xz.y,-P.y),vec2(xz.x,P.y),smoothstep(-.56,.64,n.x*n.z*2.));
                    vec2 slant=(seam+coord*.32)*vec2(.144,.426);
                    vec2 grit=texture(soilSlope,vec3(slant,2.)).rg-.5;
                    float weight=(1.-snow)*(1.-smoothstep(121.,221.,dist));
                    vec3 normal=vec3(grit.x,grit.y,grit.x*.69);
                    n=normalize(n+(normal-n*dot(n,normal))*weight*1.34);
                    base*=1.+weight*(.54*grit.x+.27*grit.y);
                    ndl=max(dot(n,sun),0.);ref=reflect(ray,n);
                }
            }
            if(snow>.008){
                vec4 pack=texture(snowMap,coord*.18);
                // Wind-carved ridges and close grain share a pair of
                // filtered samples. No separate micro-normal texture.
                vec2 wind=(coord*mat2(.862,.507,-.507,.862))*vec2(.051,.191);
                vec4 nearG=texture(snowMap,world==3?wind:vec2(coord.y,-coord.x)*.65);
                float e=1.-smoothstep(13.,64.,dist);
                vec2 relief=(pack.xy-.5)*1.55;
                if(world==3)relief+=mat2(.862,.507,-.507,.862)*(nearG.xy-.5)*1.31;
                else relief+=vec2(-nearG.y+.5,nearG.x-.5)*e;
                n=normalize(n+vec3(relief.x,0.,relief.y)*(.71*snow));
                ndl=max(dot(n,sun),0.);ref=reflect(ray,n);
                float grain=mix(pack.z,nearG.z,.35*e);
                vec3 ice=vec3(.965,1.,1.06)*(grain*.99+.082);
                if(world==2)ice=ice*vec3(.96,1.43,1.70);
                if(world==3)ice*=vec3(1.037,1.015,.982)*(.887+.132*bands+.109*fine);
                base=mix(base,ice,snow);spec=mix(spec,.039+.15*(1.-pack.a),snow);
                shine=27.+38.*(1.-pack.a);
            }
        }
    }
    // One filtered roughness mask in road coordinates, independent of
    // the camera or terrain LOD. Only asphalt and flat masonry retain water.
    float film=0.;
    if(rainFilm.x>.001 && pavement>.001 && n.y>.928 && dist<207.) {
        vec2 area=P.xz+mod(geoShift,1024.);
        vec3 a=texture(noiseMap,area*(3./1024.)).rgb;
        vec3 b=texture(noiseMap,area*(23./1024.)).rgb;
        float bowl=smoothstep(.307,.691,a.x*.49+a.z*.33+b.g*.18+.10*(rainFilm.x-.73));
        float amount=rainFilm.x*pavement*(1.-smoothstep(124.,205.,dist))*smoothstep(.928,.997,n.y);
        film=amount*(.506+.494*bowl);
        base*=1.-.226*amount-.147*film;
        spec+=film*.56;
        shine=mix(shine,135.,film);
        light+=vec3(.129,.16,.205)*film*(.18+.82*day)*(.19+.74*fres);
    }
    // Signed near-field displacement. A negative sample lifts a powder
    // ridge. Reconstruct the cross-section and cavity shading per fragment.
    if(hasTracks==2 && world==0 && n.y>.64 && (kind==15||kind==12||kind==4||kind==5||kind==19||kind==45||kind==6||kind==37||kind==48||kind==35||kind==61||kind==62)){
        vec2 q=P.xz-trackCenter;
        float dd=dot(q,q);
        if(dd<462.25 && abs(P.y-trackHeight)<4.){
            vec2 uv=(P.xz+trackOffset)*(1./48.);
            float rubber=textureLod(trackField,uv,0.).r*(1.-smoothstep(285.,462.25,dd));
            base*=1.-rubber*.648;
            spec+=.019*rubber;
        }
    }
    if(hasTracks==1 && (kind==15 || kind==12 || kind==7)){
        vec2 q=P.xz-trackCenter;
        float dd=dot(q,q);
        if(dd<462.25){
            vec2 uv=(P.xz+trackOffset)*(1./48.);
            float z=textureLod(trackField,uv,0.).r;
            if(abs(z)>.002){
                float fade=1.-smoothstep(285.,462.25,dd);
                vec2 slope=ray.xz/max(.31,-dot(ray,n));
                vec2 uv2=uv+slope*clamp(z,-.272,.58)*(.034/48.);
                z=mix(z,textureLod(trackField,uv2,0.).r,.67);
                vec2 ex=vec2(1./1536.,0.);
                vec2 grad=vec2(textureLod(trackField,uv2+ex,0.).r-textureLod(trackField,uv2-ex,0.).r,
                    textureLod(trackField,uv2+ex.yx,0.).r-textureLod(trackField,uv2-ex.yx,0.).r);
                n=normalize(n+vec3(grad.x,0.,grad.y)*1.48*fade);
                ndl=max(dot(n,sun),0.);
                ref=reflect(ray,n);
                float cut=clamp(z*1.4,0.,1.)*fade;
                if(world==3||world==2)cut*=.61;
                base*=mix(vec3(1.),vec3(.41,.59,.772),cut)+vec3(max(0.,-z)*.66*fade);
                spec+=.184*cut;shine+=43.*cut;
                vis*=1.-.51*cut;
            }
        }
    }
    vec3 key=(world==0||world==3)?vec3(1.,.874,.68):vec3(1.,.61,.32);
    vec3 ambient=world==2?vec3(.547,.351,.324):(world==0||world==3)?vec3(.47,.578,.69):vec3(.21,.291,.38);
    if(world==0){key=terrestrialKey(obscured);ambient=terrestrialFill(obscured);}
    if(world==2){
        key*=smoothstep(-.034,.083,sun.y);
        ambient=mix(vec3(.071,.109,.172),ambient,smoothstep(-.188,.154,sun.y));
    }
    if(photovoltaic(base)){
        base=silicon(base,ref,fres);spec=.64;shine=115.;
    }else if(kind==16 || kind==17 || kind==21){
        base=panels(base,n,ref,fres,day);
        spec=.43;shine=61.;
    }
    vec3 result=base*(ambient*(.71+.20*n.y)+key*(ndl*vis*.76+.066));
    if(world==4)result=base*(vec3(.153,.169,.206)*(.78+.32*n.y)+vec3(1.,.973,.928)*(1.13*vis*ndl+.02)*smoothstep(-.021,.017,sun.y)+deckLight(P,n));
    if(world==3)result=base*(vec3(.329,.458,.636)*(.67+.21*n.y)+vec3(1.,.864,.682)*(.79*vis*ndl+.082));
    if(terra&&day<1.){
        vec3 shade=world==3?vec3(.151,.237,.348):vec3(.197,.292,.393);
        float direct=smoothstep(-.013,.052,sun.y);
        vec3 fill=base*(shade*(.524+.25*n.y)+vec3(.461,.139,.058)*warm*(.28+.72*vis*ndl*direct));
        result=mix(fill,result,day);
        result*=vec3(1.,1.-.155*warm,1.-.211*warm);
        if(homePort!=0&&P.y<7.41&&P.y>-2.31&&max(abs(P.x),abs(P.z))<283.){
            // Pole centres follow the same 24 metre bays as the deck mesh.
            // Use the nearest column in each direction, even on distant
            // paving, without walking a list of lamps per fragment.
            float x=-149.+24.*clamp(floor((P.x+161.)/24.),0.,12.);
            float z=-114.+24.*clamp(floor((P.z+126.)/24.),0.,P.x<0.?3.:13.);
            vec2 side=vec2(abs(P.x)-155.616,P.z-z);
            vec2 quay=vec2(P.x-x,P.z+122.779);
            float roll=1.-smoothstep(4.4,7.41,P.y);
            float height=smoothstep(-2.31,.17,P.y)*roll;
            float pool=exp(-.039*dot(side,side))+step(12.,abs(x-14.))*exp(-.039*dot(quay,quay));
            float lanePole=-138.15-25.29*clamp(floor((-P.z-125.505)/25.29),0.,5.);
            vec2 avenue=vec2(abs(P.x-14.)-6.618,P.z-lanePole);
            pool+=exp(-.039*dot(avenue,avenue));
            float strips=exp(-.33*abs(P.z+130.14))*smoothstep(7.9,19.,abs(P.x-14.));
            strips*=1.-smoothstep(136.,148.,abs(P.x));
            float rail=exp(-.279*abs(P.z+81.))*(1.-smoothstep(94.,103.,abs(P.x+97.)));
            float lane=exp(-.05*abs(P.z+126.6))*exp(-.31*abs(P.x-14.));
            vec3 fill=vec3(1.,.753,.501)*(1.514*pool+.798*strips+.489*lane);
            fill+=vec3(.69,.773,.895)*(.26*rail);
            light+=base*fill*(1.-day)*height*(.365+.637*max(.0,n.y));
        }
        if(homePort!=0&&P.y>2.4&&P.y<56. && abs(P.z+81.)<10. && abs(P.x+97.)<111.){
            vec2 delta=vec2(min(abs(P.x+53.),abs(P.x+142.)),abs(P.z+81.)-3.);
            float cap=exp(-.184*dot(delta,delta));
            float beams=.163+.737*exp(-.105*abs(P.y-10.));
            float station=exp(-.278*abs(P.y-9.1))*(1.-smoothstep(2.61,5.69,abs(P.z+81.)));
            float torch=mod(P.x+197.+10.,20.)-10.;
            float guides=station*(.174+.522*exp(-.057*torch*torch));
            light+=base*vec3(.73,.811,.921)*(1.-day)*(beams*cap+guides);
        }
        if(homePort!=0&&P.y<4.&&abs(P.z)<111.){
            float lamppost=mod(P.z+97.1+8.6,17.2)-8.6;
            vec2 d=vec2(P.x-10.,lamppost);
            vec2 pier=vec2(P.x+6.8,mod(P.z+112.,4.)-2.);
            vec2 desk=P.xz+vec2(5.5,7.);
            // Lights are repeated on the same spacings as their physical poles.
            vec3 local=vec3(.34,.732,1.)*(.96*exp(-dot(d,d)*.038)+.54*exp(-dot(pier,pier)*.55));
            local+=vec3(1.,.589,.249)*(.64*exp(-dot(desk,desk)*.067));
            vec2 foot=abs(mod(P.xz-vec2(35.,-77.)+vec2(14.5,21.5),vec2(29.,43.))-vec2(14.5,21.5))-vec2(10.,15.);
            if(P.x>18.&&P.x<108.&&P.z> -97.&&P.z<72.){
                float wall=max(foot.x,foot.y);
                vec3 hue=mix(vec3(.35,.639,.918),vec3(.938,.611,.284),smoothstep(.32,.73,hash(floor((P.xz+vec2(7.,12.))/vec2(7.,7.)))));
                float leak=exp(-max(.0,wall)*.483);
                local+=hue*leak*(.12+1.04*max(0.,n.y));
            }
            light+=base*local*(1.-day)*smoothstep(-.23,.45,P.y+1.2)*(.72+.28*n.y);
        }
    }
    if(world==0 && insideSkyline(P.xz) && P.y-skylineOrigin.y<8. && dist<2010. &&
       (kind==4||kind==19||kind==5||kind==6||kind==15||kind==35||kind==37||kind==48||kind==12)){
        float walls=roofAt(P.xz,2.2);
        float deep=roofAt(P.xz,4.1);
        result*=1.-.235*smoothstep(.12,12.,walls)-.171*smoothstep(1.,21.,deep);
#ifndef HEIGHTFIELD
        if(kind==4&&n.y>.87&&dist<61.&&streetDetail>0){
            vec2 uv=P.xz*.28;
            vec3 grain=texture(soilColor,vec3(uv,2.)).rgb;
            result*=.92+.335*grain;
        }
#endif
    }
    if(world==0&&kind==15)result*=.935-.103*smoothstep(.73,1.,max(result.r,result.g));
    result+=light+vis*key*spec*pow(max(0.,dot(sun,ref)),shine)*(terra?smoothstep(.0,.18,sun.y):1.);
    if(world==3 && (kind==7 || kind==12 || kind==11)){
        // Preserve powder relief on sun-facing slopes. Compress the peak
        // before the colour attachment and leave headroom for post contrast.
        float peak=max(max(result.r,result.g),result.b);
        float excess=max(0.,peak-.713);
        result*=1.-excess*excess/((excess+.281)*max(peak,.001));
    }
    if(world==1)result+=brine;
    if(footprints>0 && dist<44. && n.y>.48 && (kind==62 || kind==61 || kind==45 || kind==15 || kind==4 || kind==5 || kind==19 || kind==12 || kind==7)){
        float ao=0.;
        for (int k=0;k<footprints;k++) {
            vec4 c=contacts[2*k];
            vec2 d=P.xz-c.xy;
            float lift=abs(P.y-c.z);
            if(lift>.66)continue;
            vec4 axes=contacts[2*k+1];
            vec2 q=vec2(dot(d,axes.xy),dot(d,axes.zw));
            if(c.w< -1.) {
                // Finite contact runs and soft ground clearance. This is
                // one stamp for the pair; no per-link shadow decals.
                vec2 a=abs(q);
                float gap=1.-smoothstep(.23,.545,abs(a.x-1.));
                float belt=gap*(1.-smoothstep(.636,.86,a.y));
                float pan=(1.-smoothstep(.72,1.62,a.x))*(1.-smoothstep(.55,1.,a.y));
                ao=max(ao,(1.-smoothstep(.15,.56,lift))*max(.48*pan,.907*belt));
            } else if(c.w<0.) {
                // A soft floor pan with four darker contact patches directly
                // below the 1.678 m track and 2.79 m wheelbase.
                vec2 a=abs(q);
                float footprint=1.-smoothstep(.36,.995,max(a.x,a.y));
                vec2 tyre=(a-vec2(.631,.5))*vec2(3.91,5.78);
                float contact=1.-smoothstep(.054,1.,dot(tyre,tyre));
                ao=max(ao,(1.-smoothstep(.141,.581,lift))*max(-c.w*footprint,.926*contact));
            } else {
                ao=max(ao,c.w*max(1.-lift*1.52,0.)*(1.-smoothstep(.06,1.30,dot(q,q))));
            }
        }
        result*=1.-ao*(1.-smoothstep(29.,42.,dist));
    }
    if(yardLight[1].w>.5 && kind!=1) result+=(base+.035)*yardPool(P,n)*(1.-day)*.867;
    // Nearby walls and the car use the live 3D lights. On horizontal
    // street surfaces one filtered sample replaces the distant lamp loop.
    float pooled=0.;
    if(lampGrid.w>0. && dist>26. && n.y>.36 && (kind==15 || kind==19 || kind==5 || kind==35 ||
       kind==37 || kind==45 || kind==48 || kind==6)){
        pooled=smoothstep(26.,54.,dist);
        vec2 uv=(P.xz-lampGrid.xy)*lampGrid.z;
        float r=length(P.xz-eye.xz)/lampGrid.w;
        if (r<1.){
            float flux=3.2*textureLod(streetGlow,uv,0.).r;
            float fall=1.-smoothstep(.663,1.,r);
            result+=(base+.048)*vec3(1.,.802,.619)*(flux*lantern*fall*pooled*n.y);
        }
    }
    if(poleCount>0 && dist<87. && kind!=1 && pooled<1.){
        vec3 pool=vec3(0.);
        for(int i=0;i<poleCount;++i){
            vec3 gap=streetPoles[i]-P;
            float sq=dot(gap,gap);
            if (sq>=513.||gap.y<=-.1)continue;
            float focus=max(.0,dot(n,gap))*inversesqrt(sq+.01);
            pool+=vec3(1.,.802,.619)*(focus*smoothstep(-.1,4.,gap.y)/(1.+.0194*sq))*(1.-smoothstep(236.,513.,sq));
        }
        result+=(base+.048)*pool*lantern*2.69*(1.-smoothstep(56.,87.,dist))*(1.-pooled);
    }
    if(streetLamps>0 && dist<157.){
        bool surface=pavement>0. || kind==12||kind==15||kind==7;
        if(surface || kind==55 || kind==52 || kind==46 || kind==10 || (kind>=26&&kind<=33))
            result+=(.04+base)*roadProjectors(P,n,dist,surface)*1.69;
    }
    if(world==1 && dist<91.){
        float ring=exp(-6.1*abs(dot(ref,normalize(vec3(.095,1.,-.53)))));
        float back=smoothstep(.0,.81,dot(sun,ray));
        float edge=pow(1.-clamp(abs(dot(n,ray)),0.,1.),2.);
        // The extended source covers much more than the central key light.
        vec3 orange=vec3(1.,.589,.246);
        vec3 bath=vec3(.231,.418,.595)*(.262+.44*max(0.,n.y));
        if(kind==0||kind==9||kind==2||kind>=16){
            result+=base*(bath+.064*orange);
            result+=mix(vec3(.31,.535,.773),orange,smoothstep(-.21,.42,ref.y))*edge*(.39+.63*back);
            result+=orange*(.23*ring+.29*edge)*back;
        }else if(kind==12||kind==7){
            result+=orange*ring*(.16+.48*edge)*back*spec;
            result+=vec3(.009,.011,.023)*max(.0,n.y);
        }
    }
    if(padLight.w>0.&&pass<2)result+=(base+.071)*serviceLight(P,n,-ray);
    if(kind==1)result=mat.rgb*1.21+.12;
    if(kind==42)result=mix(result,mat.rgb*1.21+.12,lantern);
#ifndef HEIGHTFIELD
    if(kind==20 && n.y>.83){
        vec2 p=modelPos.xy;
        float r=length(p), aa=max(.002,fwidth(r)), near=1.-smoothstep(48.,121.,dist);
        vec2 a=abs(p), q=abs(fract(p*.5)-.5);
        float grid=smoothstep(.494-aa*.25,.5,max(q.x,q.y));
        result*=.788-.266*grid*near;
        vec3 grit=texture(noiseMap,p*2.9).rgb;
        float worn=.58+.42*grit.b;
        float ring=1.-smoothstep(.058-aa,.058+aa,abs(r-1.796));
        float h=1.-smoothstep(-aa,aa,min(max(abs(a.x-.371)-.092,a.y-.724),max(a.y-.087,a.x-.339)));
        float bar=1.-smoothstep(-aa,aa,max(min(a.x,a.y)-.073,abs(max(a.x,a.y)-2.259)-.243));
        vec3 chalk=vec3(.927,.891,.769)*(.22+.69*day)*(.59+.41*vis);
        result=mix(result,chalk,clamp(worn*max(h,ring),0.,1.));
        result+=vec3(.906,.574,.116)*bar*(.47+.54*(1.-day));
        result+=vec3(.28,.81,.636)*(1.-day)*exp(-abs(r-1.766)*5.)*.288;
        if(dist<41.) {
            // Four short arcs mark the 862 mm charging tolerance and leave
            // the landing letter legible. The seams are in physical metres.
            float arc=(1.-smoothstep(.019-aa,.019+aa,abs(r-.862)))*smoothstep(.264,.296,min(a.x,a.y));
            result=mix(result,vec3(.42,.805,.712)*(.51+.448*vis),arc*worn*.855);
            vec2 tile=fract(p*.5);
            vec2 d=.5-abs(tile-.5);
            float bolt=1.-smoothstep(.006,.011+aa,length(d-.032));
            float seam=1.-smoothstep(.001,.004+aa,min(d.x,d.y));
            float band=max(a.x,a.y);
            float trim=1.-smoothstep(.083,.096+aa,abs(band-2.434));
            float paint=mod(floor((p.x+p.y)*5.6),2.);
            trim*=smoothstep(.47,.76,min(a.x,a.y));
            result=mix(result,mix(vec3(.11,.133,.126),vec3(.936,.669,.219),paint)*(.215+.692*day)*(.53+.47*vis),
                       trim*worn*(1.-smoothstep(.04,.14,aa)));
            vec3 mineral=texture(noiseMap,p*.28).rgb;
            float dust=smoothstep(.438,.882,mineral.r*.76+grit.g*.38);
            float speckle=texture(noiseMap,p*8.3).g;
            result*=.819+.136*mineral.b+.174*grit.r+.119*speckle-.138*dust-.324*seam-.46*bolt;
            float shade=0.;
            for(int k=0;k<footprints;++k) {
                vec4 c=contacts[2*k],axes=contacts[2*k+1];
                vec2 rel=P.xz-c.xy;
                float fade=1.-smoothstep(.018,.56,abs(P.y-c.z));
                vec2 q=vec2(dot(rel,axes.xy),dot(rel,axes.zw));
                shade=max(shade,fade*max(c.w,0.)*exp(-dot(q,q)*2.54));
            }
            result*=1.-shade;
        }
    }
#endif
    if(world==0 && ascending==0) {
        // Surveys keep the complete alpha channel for traffic rejection.
        pixel=vec4(mix(result,groundAir(ray,sun,day,warm),groundMist(dist,P.y)),1.-.68*film*rainFilm.y);
        return;
    }
    float h=max(0.,P.y);
    float inland=world==0?smoothstep(210.,451.,max(abs(eye.x),abs(eye.z))):0.;
    float fog=1.-exp(-dist*(world==0?mix(.00116,.00108,inland):.0024)*exp(-.0031*h));
    if(world==0)fog=max(max(fog,smoothstep(1510.,2170.,dist)),1.-exp(-dist*.00044));
    if(world==0 && townVector.y!=0.)fog=urbanHaze(dist,P.y-skylineOrigin.y);
    vec3 haze=world==2?vec3(.755,.39,.24):world==0?vec3(.738,.829,.865):vec3(.258,.304,.38);
    haze+=key*pow(max(0.,dot(ray,sun)),6.)*(world==0?.24:.13);
    if(world==3){haze=vec3(.574,.689,.838);fog=1.-exp(-dist*.00103);}
    if(terra&&day<1.){
        float s=pow(max(0.,dot(ray,sun)),3.);
        haze=mix(vec3(.027,.062,.124),haze,day);
        haze+=vec3(.572,.175,.041)*(.32+.68*s)*warm;
        fog*=.83+.17*day;
    }
    if(world==2){
        fog*=.69;
        haze=mix(vec3(.048,.061,.091),haze,smoothstep(-.188,.154,sun.y));
    }
    if(world==4)fog=0.;
    float opacity=(world==2||world==3)?1.-smoothstep(980.,2060.,dist):1.;
    if(ascending!=0&&pass==0){
        float lift=smoothstep(97.,622.,clearance);
        opacity=1.-max(lift,smoothstep(597.,1693.,dist)*smoothstep(94.,345.,clearance));
        fog*=mix(1.,.13,smoothstep(60.,289.,clearance));
    }
    result=mix(result,haze,fog);
    pixel=vec4(result,opacity);
}
