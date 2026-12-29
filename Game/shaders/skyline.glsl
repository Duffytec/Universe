uniform sampler2D skyline;
uniform vec3 skylineOrigin;
uniform vec2 skylineAxis;
vec2 skylineUV(vec2 pos){
    vec2 d=pos-skylineOrigin.xz;
    return vec2(dot(d,skylineAxis),dot(d,vec2(-skylineAxis.y,skylineAxis.x)))+.5;
}
bool insideSkyline(vec2 pos){
    vec2 uv=abs(skylineUV(pos)-.5);
    return max(uv.x,uv.y)<.5;
}
// One depth surface follows the sun over the whole active settlement.
// Only the dynamic inset needs a new rendering when the observer moves.
// A negative y still selects the street layer after dusk.
uniform sampler2DShadow sunBlocks;
uniform vec3 townVector;
uniform vec4 streetShade;
float cityLight(vec3 pos,float cosine){
    bool wide=streetShade.w>0.;
    if((!wide&&townVector.y<.5)||cosine<=0.)return 1.;
    vec3 q=pos-(wide?streetShade.xyz:skylineOrigin);
    vec2 uv=wide?(q.xz-q.y*townVector.xz)*streetShade.w+.5:skylineUV(pos.xz-q.y*townVector.xz);
    uv.y=1.-uv.y;
    vec2 edge=abs(uv-.5);
    float limit=max(edge.x,edge.y);
    if(limit>=.499)return 1.;
    float level=.5-(q.y+.24+1.29*(1.-cosine))/768.;
    float sampleVisibility=texture(sunBlocks,vec3(uv,level));
    return mix(sampleVisibility,1.,smoothstep(.476,.499,limit));
}
float urbanHaze(float dist, float h){
    // Suppress overexposure through the short view distance on clear days.
    float d=max(0.,dist);
    float optical=d*(.000515*exp(-.0025*max(0.,h))+.000044);
    return max(1.-exp(-optical),smoothstep(1340.,2010.,d));
}
float roofAt(vec2 pos,float level){
    return 255.*textureLod(skyline,skylineUV(pos),level).r;
}
float edge(vec2 coord,float thickness){
    vec2 f=abs(fract(coord+.5)-.5)/max(fwidth(coord),vec2(.0001));
    return 1.-smoothstep(.0,thickness,min(f.x,f.y));
}
#ifndef HEIGHTFIELD
float lineAA(float distanceM,float halfWidth,float filterWidth){
    float f=max(.0007,filterWidth);
    return (1.-smoothstep(max(0.,halfWidth-f),halfWidth+f,abs(distanceM)))*min(1.,halfWidth/f);
}

// Interior mapping. Each ray is intersected with one implicit room. There
// are no separate scene objects, interior buffers, or per-window draw calls.
vec3 recessed(vec2 cell,vec3 view,float lit,float seed,vec3 tint,float day,bool lobby){
    vec3 point=vec3(cell,0.);
    vec3 drive=view/vec3(lobby?4.2:4.8,lobby?3.37:3.62,4.85+seed*2.);
    vec3 target=step(vec3(0.),drive);
    vec3 path=abs((target-point)/max(abs(drive),vec3(.00001)));
    float travel=min(min(path.x,path.y),path.z);
    vec3 hit=point+drive*travel;
    float litCeiling=step(path.y,path.x)*step(path.y,path.z)*step(.5,hit.y);
    float flooring=step(path.y,path.x)*step(path.y,path.z)*step(hit.y,.5);
    vec3 wall=mix(vec3(.089,.141,.17),vec3(.282,.276,.237),seed);
    vec3 color=wall*(.44+.26*day+.74*lit);
    float shade=.93-.37*hit.z+.166*hit.y-.197*(1.-smoothstep(.01,.29,min(hit.y,1.-hit.y)));
    float vertical=1.-flooring-litCeiling;
    float side=step(path.x,path.z);
    vec2 uv=vec2(mix(hit.x,hit.z,side),hit.y);
    float rib=1.-smoothstep(.006,.017,abs(fract(uv.x*3.13)-.5));
    float baseboard=1.-smoothstep(.025,.042,uv.y);
    float closet=(1.-smoothstep(.29,.302,uv.y))*smoothstep(.061,.075,uv.x)*(1.-smoothstep(.93,.946,uv.x));
    float screen=(1.-smoothstep(.184,.19,abs(uv.x-.48)))*(1.-smoothstep(.135,.145,abs(uv.y-.491)));
    color*=shade*(1.-vertical*(.17*rib+.53*baseboard+.31*closet));
    color=mix(color,vec3(.014,.053,.084)+vec3(.032,.249,.314)*lit,screen*vertical*step(.29,seed)*(lobby?0.:1.));
    vec3 floorC=vec3(.158,.195,.203)*(.91-.175*edge(hit.xz*vec2(4.,7.),.92));
    color=mix(color,floorC*(.45+.34*day+.31*lit),flooring);
    vec2 lamps=abs(fract(hit.xz*vec2(2.,3.))-.5);
    float strip=(1.-smoothstep(.025,.078,lamps.x))*(1.-smoothstep(.32,.376,lamps.y));
    color=mix(color,vec3(.184,.213,.219)*(.52+.48*lit),litCeiling);
    color+=tint*lit*(litCeiling*(strip*1.414+.113)+.241*(1.-hit.z*.41));
    return color;
}

uniform int streetDetail;
vec3 surroundings(vec3 pos,vec3 refl,float day,float warm,float fine,float variant){
    // Trace a few footprints of the reflected ray through successively
    // coarser roof levels. The depth cue remains stable while strafing.
    float up=clamp(refl.y,0.,1.);
    vec3 cloud=mix(vec3(.61,.705,.767),vec3(.189,.337,.467),sqrt(up));
    float haze=airMass.y*airMass.w;
    cloud=mix(cloud,vec3(.728,.743,.764)-.226*up,haze);
    cloud=mix(cloud,vec3(.886,.488,.249),warm*exp(-5.*up)*(1.-.71*haze));
    vec3 color=mix(vec3(.025,.037,.064),cloud,day);
    vec3 road=mix(vec3(.015,.037,.063),vec3(.222,.277,.315),day);
    color=mix(road,color,smoothstep(-.297,.085,refl.y));
    if(fine>.01&&streetDetail>0){
        vec2 d=refl.xz/max(.02,length(refl.xz));
        float slope=refl.y/max(.02,length(refl.xz));
        vec2 p=pos.xz;
        float occ=0.,shade=0.;
        const float arcs[6]=float[6](9.,19.,34.,54.,98.,182.);
        for(int i=0;i<6;++i){
            float r=arcs[i];
            float y=pos.y-skylineOrigin.y+slope*r;
            float h=roofAt(p+d*r,max(0.,float(i)*.61-.83));
            float wall=smoothstep(.4,4.,h)*smoothstep(-2.,1.,h-y)*smoothstep(-1.,1.,y);
            float lit=.09+.39*smoothstep(.0,77.,y)+.24*fract(h*.157);
            shade+=lit*wall*(1.-occ);
            occ+=wall*(1.-occ);
        }
        vec3 buildings=vec3(.093,.102,.108)*occ+shade*vec3(.497,.519,.523);
        color=mix(color,buildings*mix(.19,.83,day),occ*.89*fine);
    }
    color+=(1.-.91*obscured)*(.115*day+.13*warm)*vec3(1.,.79,.61)*pow(max(dot(sun,refl),0.),24.);
    return color*mix(vec3(.817,.904,.952),vec3(.951,.91,.836),variant*.67);
}
#endif
