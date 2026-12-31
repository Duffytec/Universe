#version 330 core
#include "depth.glsl"
uniform usampler2D rays;
uniform vec2 source,slope,tangent;
uniform float density,time;
uniform mat3 view;
uniform vec3 eye;
uniform int mode,rows,probe;
out vec3 signal;
void main(){
    ivec2 sz=textureSize(rays,0);
    ivec2 at=ivec2(gl_VertexID%sz.x,gl_VertexID/sz.x);
    uvec4 raw=texelFetch(rays,at,0);
    gl_Position=vec4(2.,2.,2.,1.);
    gl_PointSize=1.;
    signal=vec3(0.);
    if(raw.z==0u)return;
    vec2 projected=(vec2(raw.xy)+.5)*2./source-1.;
    vec3 point=vec3(projected*slope,1.)*(float(raw.z)/256.);
    // Quadrants share the same optical centre. Rotate in the
    // front frame by exact quarter turns, as in the PLY encoder.
    int face=at.y/rows;
    if(face==1)point.xz=vec2(point.z,-point.x);
    if(face==2)point.xz=-point.xz;
    if(face==3)point.xz=vec2(-point.z,point.x);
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
