uniform vec3 lattice[9],offsets[9];
uniform vec4 demCell;
uniform vec2 zero;
uniform int redPlanet;
uniform float duneStart;
#include "altimeter.glsl"
float elevation(vec2 a,vec2 displacement){
    vec2 p=vec2(a.x,-a.y)*(2880./PI)+vec2(2879.5,1439.5);
    bool local=dot(displacement,displacement)<.000003 && abs(zero.y)<1.51;
    if(local){
        float x=displacement.x,y=displacement.y,k=tan(zero.y);
        vec2 delta=vec2(x*(1.+k*y)/cos(zero.y),-y+.5*k*x*x);
        p=demCell.zw+delta*(2880./PI);
    }
    ivec2 c=ivec2(floor(p));
    if(local)c+=ivec2(demCell.xy);
    vec2 t=fract(p);
    if(c.y<0)t.y=max(0.,t.y*2.-1.);
    if(c.y>=2879)t.y=min(1.,t.y*2.);
    return mix(mix(sampleHeight(c),sampleHeight(c+ivec2(1,0)),t.x),
               mix(sampleHeight(c+ivec2(0,1)),sampleHeight(c+ivec2(1,1)),t.x),t.y);
}
uint hsh(uint n){
    n=(n^(n>>16u))*0x7feb352du;
    n=(n^(n>>15u))*0x846ca68bu;
    return n^(n>>16u);
}
float crater(vec3 p,float interval,uint seed,int k){
    vec3 q=p/interval+offsets[k];
    uvec3 c=uvec3(ivec3(floor(q)+lattice[k]));
    uint n=hsh(c.x*0xd1b54a35u+c.y*0x85ebca6bu+c.z*0x35a7469bu+seed);
    vec3 d=fract(q)-.29-.42*vec3(n&255u,(n>>8u)&255u,(n>>16u)&255u)/255.;
    float r=.126+.161*float(n>>24u)/255.;
    float t=dot(d,d)/(r*r);
    float b=max(0.,1.-t);
    return interval*r*b*b*(.96*t-.236);
}
float hill(vec3 p,float stepM,int k){
    vec3 q=p/stepM+offsets[k];
    uvec3 c=uvec3(ivec3(floor(q)+lattice[k]));
    const uint dx=0xbc8f1dabu,dy=0x8da6b343u,dz=0xd8163841u;
    uint a=c.x*dx+c.y*dy+c.z*dz;
    vec3 t=smoothstep(vec3(0.),vec3(1.),fract(q));
    vec4 row=mix(vec4(hsh(a),hsh(a+dy),hsh(a+dz),hsh(a+dy+dz)),
                 vec4(hsh(a+dx),hsh(a+dy+dx),hsh(a+dz+dx),hsh(a+dy+dz+dx)),t.x);
    return mix(mix(row.x,row.y,t.y),mix(row.z,row.w,t.y),t.z)/4294967296.-.5;
}
float detail(vec3 p,float meters){
    if(redPlanet!=0){
        if(meters>=18000.)return 0.;
        float shelf=hill(p,532.,0);
        float h=(89.*shelf+11.*(smoothstep(-.1,.1,shelf)-.5)+crater(p,1398.,1271u,4)*.48)*(1.-smoothstep(6300.,18000.,meters));
        if(meters>=3700.)return h;
        float ramp=hill(p,95.,1);
        h+=(13.*ramp+.23*crater(p,247.,17u,5))*(1.-smoothstep(930.,3700.,meters));
        if(meters>=740.)return h;
        float sand=hill(p,14.,2);
        float phase=duneStart+dot(p,vec3(.241,.073,-.103))+ramp*5.+sand*1.26;
        float dune=(sin(phase)+.23*sin(2.*phase))*(.36+.64*(1.-smoothstep(-.25,.25,shelf)));
        h+=(sand*.68+dune*.21+.11*crater(p,69.,97u,6))*(1.-smoothstep(146.,740.,meters));
        if(meters<191.)h+=.076*hill(p,2.45,3)*(1.-smoothstep(48.,191.,meters));
        return h;
    }
    float h=0.;
    if(meters<18000.)h+= (48.*hill(p,532.,0)+crater(p,1398.,1271u,4))*(1.-smoothstep(6300.,18000.,meters));
    if(meters<3700.)h+= (9.*hill(p,95.,1)+crater(p,247.,17u,5))*(1.-smoothstep(930.,3700.,meters));
    if(meters<740.)h+= (.93*hill(p,14.,2)+crater(p,69.,97u,6))*(1.-smoothstep(146.,740.,meters));
    if(meters<191.)h+= (.105*hill(p,2.45,3)+crater(p,15.,883u,7))*(1.-smoothstep(48.,191.,meters));
    if(meters<47.)h+=crater(p,3.7,409u,8)*(1.-smoothstep(15.,47.,meters));
    return h;
}
