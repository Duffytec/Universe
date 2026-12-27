// Shared by deep-space flight and the instrument's resolved body view.
// Angular radii come from the orbit model. Texture coordinates stick to the sphere.
vec2 spin2(vec2 p,float a){
    return vec2(cos(a)*p.x-sin(a)*p.y,sin(a)*p.x+cos(a)*p.y);
}
vec2 cellHash(vec2 p){
    vec3 k=fract(p.xyx*vec3(.1031,.1030,.0973));
    k+=dot(k,k.yzx+33.33);
    return fract((k.xx+k.yz)*k.zy);
}
float convection(vec2 p){
    vec2 i=floor(p),f=fract(p);
    float a=2.,b=2.;
    for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++){
        vec2 j=vec2(x,y);
        vec2 r=j+.5+.41*sin(6.28*cellHash(i+j)+time*.17)-f;
        float d=dot(r,r);
        b=min(b,max(a,d));a=min(a,d);
    }
    return .5*smoothstep(.012,.19,b-a)+.5*exp(-a*4.);
}
// Keep latitude, magnetic regions and granular flow in the rotating body
// frame. Only limb darkening and the projected coronal falloff are view terms.
float activeRegion(vec3 n,vec3 center,float size,float filament){
    vec3 v=n-normalize(center);
    float r2=dot(v,v)/(size*size);
    if(r2>5.)return 0.;
    float r=sqrt(r2)+.18*(filament-.5);
    float outer=1.-smoothstep(.61,1.53,r);
    float umbra=1.-smoothstep(.34,.64,r);
    float penumbra=.41+.25*filament;
    return outer*mix(penumbra,.94,umbra);
}
vec3 stellarDisc(vec2 p,bool red,vec3 x,vec3 y,vec3 forward){
    float r=length(p);
    vec3 base=red?vec3(1.,.188,.058):vec3(1.,.505,.117);
    vec3 hot=red?vec3(1.,.715,.43):vec3(1.,.973,.797);
    if(r<=1.){
        float mu=sqrt(max(0.,1.-r*r));
        vec3 n=x*p.x+y*p.y-forward*mu;
        n.xz=spin2(n.xz,.008*time*(1.-.24*n.y*n.y));
        vec2 an=n.xy+vec2(.27,-.12)*n.z;
        vec2 bn=n.zy+vec2(-.18,.23)*n.x;
        float plume=.52*fb(an*.40+.04*sin(time*.04))+.48*fb(bn*.61);
        float v=.51*fb(an*.93+plume*.052)+.49*fb(bn*.81+plume*.053);
        float scale=.58*fb(bn*4.+.041*v)+.42*fb(n.xz*4.7+.027*v);
        vec2 seed=vec2(dot(n,vec3(.64,-.51,.57)),dot(n,vec3(.39,.83,.31)));
        float granule=convection(seed*124.+vec2(v,scale)*.86);
        float flux=.38*granule+.26*scale+.25*v+.11*plume;
        vec2 filamentUV=vec2(n.z-.61*n.y,n.y+.38*n.z);
        float twist=fb(filamentUV*.194+vec2(.066*plume,.061*scale));
        float filaments=fb(filamentUV*.82+.158*vec2(twist,v)+.023*scale);
        float facula=pow(max(0.,filaments*1.31),7.);
        float spotMask=activeRegion(n,vec3(.75,.32,-.58),.028,granule);
        spotMask=max(spotMask,activeRegion(n,vec3(.792,.307,-.525),.013,v));
        spotMask=max(spotMask,activeRegion(n,vec3(1.,-.27,.14),.021,granule));
        spotMask=max(spotMask,activeRegion(n,vec3(.983,-.29,.178),.009,scale));
        spotMask=max(spotMask,activeRegion(n,vec3(-.87,-.28,-.42),.024,filaments));
        float temp=clamp(flux*1.27+.27*mu-.445+facula*.57,0.,1.);
        vec3 body=mix(base*.69,hot,temp);
        body*=vec3(1.23,1.,.92)*(.437+.68*mu);
        body+=base*(.18+.137*pow(1.-mu,3.));
        body=mix(body,vec3(.167,.057,.024),spotMask);
        return body+hot*.28*exp(-abs(1.-r)*139.);
    }
    float edge=r-1.;
    if(edge>4.5)return vec3(0.);
    vec2 s=p/max(r,.01);
    vec3 tangent=x*s.x+y*s.y;
    tangent.xz=spin2(tangent.xz,time*.005);
    float pl=fb(tangent.xz*.48+tangent.y*.186+time*.0012);
    float rays=fb(s*3.16+edge*.102+.042*pl);
    float brush=fb(s*12.+edge*.21+time*.004);
    float spikes=pow(max(0.,brush*1.36),5.)*exp(-edge*19.);
    float streamer=.8*pow(max(0.,pl*1.72),2.)+.35*rays+.16*brush;
    vec3 c=base*(streamer*.18*exp(-edge*3.7)+.044*exp(-edge*1.18));
    c+=mix(base,hot,.24)*(.94*exp(-edge*98.)+.28*exp(-edge*18.)*(.38+rays*1.8)+spikes*.49);
    if(edge<.37){
        for(int j=0;j<4;j++){
            float i=float(j);
            float a=i*1.825+time*.003+.28+.23*sin(3.51*i+forward.x*1.54);
            vec2 w=spin2(p,-a);
            float loop=.072+.036*i+.019*sin(time*.16+i*2.);
            vec2 local=vec2((w.x-.978-.021*brush)*.91,w.y+(.22+.26*pl)*(w.x-1.));
            float u=length(local)-loop;
            float threads=exp(-abs(u+.017*rays)*145.)+.68*exp(-abs(u-.019*brush)*197.)+.33*exp(-abs(u)*33.);
            c+=mix(base,hot,.34)*threads*(.215+rays)*exp(-edge*3.34);
        }
    }
    return c;
}
uniform sampler2DArray planetLuma,planetChroma;
uniform sampler2D rings;
// 4x4 luminance tiles and quarter-size chroma, packed offline. Explicit LOD
// keeps the small discs stable even in divergent ray/planet intersections.
vec3 mapColor(int layer,vec2 st,float lod) {
    vec3 q=vec3(st,float(layer));
    float y=textureLod(planetLuma,q,lod).r;
    vec2 c=textureLod(planetChroma,q,max(lod-2.,0.)).rg-vec2(128./255.);
    return y+vec3(1.402*c.y,-.34414*c.x-.71414*c.y,1.772*c.x);
}
uniform sampler2DArray earthLayers;
uniform float cloudPhase;
float blueMarble(vec2 st,float lod) {
    st.x-=cloudPhase;
    return textureLod(earthLayers,vec3(st,1.),max(0.,lod)).r;
}
// Procedural relief shared by the orbital view, planet library and survey.
// Two oblique projections of the body-fixed unit vector have no meridian
// seam. No per-frame surface map needs to be baked.
float exoHeight(vec3 n) {
    vec2 p=vec2(n.x+.419*n.y-.111*n.z,n.z-.56*n.y);
    vec2 q=vec2(n.z+.35*n.x,n.y-.22*n.x);
    vec2 w=vec2(fb(.18*p+.12),fb(.25*q-.734))-.5;
    p+=.133*w;
    q+=.191*w.yx;
    float plate=.57*fb(.217*p+.382)+.43*fb(.19*q-.251);
    float ridges=1.-abs(2.*fb(.62*q-.245+.024*plate)-1.);
    float broken=fb(1.61*p+.026*ridges);
    return .5+1.21*(plate-.5)+.243*(ridges-.746)+.195*(broken-.5)+.096*(fb(4.7*q)-.5);
}
vec3 exoColor(int id, float h, vec3 n) {
    float cap=smoothstep(.899,.965,abs(n.y)+.167*(h-.5));
    vec3 c;
    if(id==12){
        c=mix(vec3(.251,.105,.068),vec3(.675,.321,.182),smoothstep(.19,.521,h));
        c=mix(c,vec3(.978,.739,.493),smoothstep(.48,.772,h));
        c*=.92+.11*smoothstep(.42,.432,h);
    }else{
        c=mix(vec3(.014,.075,.145),vec3(.049,.357,.387),smoothstep(.31,.69,h));
        c=mix(c,vec3(.378,.377,.305),smoothstep(.732,.742,h));
        c+=vec3(.156,.251,.171)*exp(-abs(h-.73)*136.);
    }
    return mix(c,vec3(.816,.912,.957),cap);
}
vec3 planetSurface(int i,vec3 n,vec3 l,vec3 viewDir,float lod){
    vec2 q=sphereUV(n);
    float lit=max(0.,dot(n,l)),mu=saturate(dot(n,-viewDir)),edge=1.-mu;
    float detail=lod+max(0.,log2(.57/(mu+.067)));
    vec3 color,haze;
    if(i<=8||i==13){
        vec2 geo=vec2(1.-q.x,q.y);
        geo.x+=(i==5||i==6)?.00031*time:(i==13||i==3)?0.:.000013*time;
        color=mapColor(i==13?8:i-1,geo,detail);
        haze=(i==1||i==13)?vec3(0.):i==2?vec3(.96,.65,.318):i==3?vec3(.12,.47,1.):
             i==4?vec3(.736,.266,.102):color*.71;
        if(i==3){
            float amount=blueMarble(geo,detail+1.415);
            color=clamp((color-.24)*1.126+.246,0.,1.);
            color=mix(color,vec3(.938,.969,1.),saturate(amount*1.17));
            float sea=1.-textureLod(coast,geo,detail).r;
            color+=vec3(.788,.644,.464)*(1.-amount)*sea*pow(max(0.,dot(reflect(viewDir,n),l)),62.);
        }else if(i==5||i==6){
            color=clamp((color-.42)*1.19+.412,0.,1.);
        }
    }else{
        vec3 local=vec3(n.x,n.y,-n.z);
        color=exoColor(i,exoHeight(local),local);
        haze=i==12?vec3(.736,.266,.102):vec3(.818,.39,.217);
    }
    float s=smoothstep(-.12,.19,dot(n,l));
    return color*(.054+.98*sqrt(lit))+haze*(.24+.76*s)*pow(edge,3.)*.68;
}
vec4 bodyDisc(int id,vec2 p,vec3 l,vec3 x,vec3 y,vec3 forward,float px){
    float r=length(p);
    if(id==0 || id==11) {
        vec3 rgb=stellarDisc(p,id==11,x,y,forward);
        return vec4(rgb,r<=1.?1.:clamp(max(rgb.r,rgb.g)*.33,0.,1.));
    }
    vec4 result=vec4(0.);
    float depth=sqrt(max(0.,1.-r*r));
    vec2 q=id==6?spin2(p,-.29):p;
    vec3 surface=x*q.x+y*q.y;
    float lod=log2(244.462/max(px,.1));
    if(r<=1.)result=vec4(planetSurface(id,surface-forward*depth,l,forward,lod),1.);
    if(id==6){
        // Intersect the sight line with Saturn's equatorial ring plane.
        float frontZ=surface.y/(abs(forward.y)<.001?.001:forward.y);
        vec3 inRing=surface-forward*frontZ;
        float d=length(inRing);
        if(d>=1.18 && d<2.34 && (r>=1. || frontZ>depth)){
            vec4 ring=textureLod(rings,vec2((d-1.18)/1.16,.5),log2(1766./max(1.,px)));
            float opacity=ring.a;
            vec3 belt=ring.rgb*1.28+vec3(.174,.141,.093);
            float shade=length(inRing-l*min(0.,dot(inRing,l)));
            belt*=.43+.57*smoothstep(.91,1.04,shade);
            result=vec4(mix(result.rgb,belt,opacity),max(opacity,result.a));
        }
    }
    return result;
}
