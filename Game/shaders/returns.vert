#version 330 core
#include "depth.glsl"
uniform usampler2D rays;
uniform vec2 source,slope,tangent;
uniform float density,time,groundDrop;
uniform mat3 view;
uniform vec3 eye;
uniform int mode,rows,probe,latest,natural,liveMask;
uniform mat4 toBase[12];
out vec3 signal;
void main(){
    ivec2 sz=textureSize(rays,0);
    ivec2 at=ivec2(gl_VertexID%sz.x,gl_VertexID/sz.x);
    uvec4 raw=texelFetch(rays,at,0);
    gl_Position=vec4(2.,2.,2.,1.);
    gl_PointSize=1.;
    signal=vec3(0.);
    if(raw.z==0u)return;
    int face=at.y/rows;
    bool history=latest>=0;
    bool ephemeral=(raw.x&32768u)!=0u;
    vec3 point;
    if(history){
        if(ephemeral&&(liveMask & (1<<face))==0)return;
        vec3 ray=vec3(vec2(raw.x&32767u,raw.y)+.5,1.);
        point=(toBase[face]*vec4(ray*(float(raw.z)/256.),1.)).xyz;
    }else{
        vec2 projected=(vec2(raw.xy)+.5)*2./source-1.;
        point=vec3(projected*slope,1.)*(float(raw.z)/256.);
        // Four quadrants share the same origin and exact quarter turns.
        if(face==1)point.xz=vec2(point.z,-point.x);
        if(face==2)point.xz=-point.xz;
        if(face==3)point.xz=vec2(-point.z,point.x);
    }
    vec3 offset=point-eye;
    vec3 clip=offset*view;
    if(clip.z<.18)return;
    gl_Position=vec4(clip.xy/tangent,linearClip(clip.z),clip.z);
    if(probe==1){
        gl_PointSize=2.7;
        signal=point;
        return;
    }
    float r=length(point);
    vec3 color=vec3(raw.w>>11u,(raw.w>>5u)&63u,raw.w&31u)/vec3(31.,63.,31.);
    float luma=dot(color,vec3(.24,.66,.10));
    if(history){
        float r0=length(point-toBase[face][3].xyz);
        float coverage=clamp((r0+5.)/clip.z,.412,1.5);
        float footprint=face==latest?1.09:1.;
        gl_PointSize=clamp(density*.535*coverage*footprint,1.67,5.6);
        if(natural!=0){
            signal=color*(1.2-.18*luma);
        }else{
            // Local relief bands above the ground under the scanner.
            float h=point.y+groundDrop;
            vec3 base=mix(vec3(.08,.39,.82),vec3(.21,.99,.82),smoothstep(0.,3.,h));
            base=mix(base,vec3(1.,.81,.27),smoothstep(3.,10.,h));
            base=mix(base,vec3(1.,.30,.16),smoothstep(10.,25.,h));
            if(ephemeral)base=vec3(1.,.26,.39);
            signal=mix(base,color,.15)*(.65+.69*luma)*(face==latest?1.17:1.);
        }
        return;
    }
    vec3 tint=mix(vec3(1.,.38,.14),vec3(1.,.83,.29),smoothstep(.5,5.,r));
    tint=mix(tint,vec3(.19,1.,.78),smoothstep(5.,15.,r));
    tint=mix(tint,vec3(.12,.73,1.),smoothstep(15.,36.,r));
    tint=mix(tint,vec3(.42,.49,1.),smoothstep(36.,94.,r));
    float band=fract(float(at.x)/float(sz.x)-time*.39);
    float flash=sz.y>rows?.0:1.-smoothstep(.0,.043,band);
    bool cloud=mode==2;
    float coverage=cloud?clamp((r+3.5)/clip.z,.43,1.68):.92;
    gl_PointSize=clamp(density*(cloud?.411:.235)*coverage,1.22,5.1)+flash*.74;
    signal=mix(tint,color,cloud?.19:.10)*(.66+.52*luma)+flash*vec3(.48,.52,.4);
}
