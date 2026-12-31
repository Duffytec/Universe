#version 330 core
#include "depth.glsl"
uniform vec3 eye,tide;
uniform mat3 camera;
uniform vec2 fov;
uniform float seaLevel,time;
#include "ocean.glsl"
uniform int localPatch;
uniform vec3 field;
uniform sampler2D rippleField;
float displacement(vec2 pos){
    return textureLod(rippleField,(pos-field.xy)*field.z+.5,0.).r;
}
out float whitewater;
vec3 ripple(vec2 pos){
    whitewater=0.;
    if(field.z<=0.) return vec3(0.);
    vec2 d=(pos-field.xy)*field.z;
    if(max(abs(d.x),abs(d.y))>.5)return vec3(0.);
    const vec2 stepX=vec2(.28125,0);
    float x=displacement(pos-stepX)-displacement(pos+stepX);
    float y=displacement(pos-stepX.yx)-displacement(pos+stepX.yx);
    vec2 h=textureLod(rippleField,d+.5,0.).rg;
    whitewater=h.g*(1.-smoothstep(.38,.495,max(abs(d.x),abs(d.y))));
    return vec3(x/.5625,y/.5625,h.r);
}
out vec3 wavePos;
out vec3 waveNormal;
out vec2 breaker;
// Explicit vertices and a depth test put real occlusion between shore, sea and sky.
#include "waves.glsl"
void main(){
    if(localPatch!=0){
        vec2 id=vec2(gl_VertexID%97,gl_VertexID/97)-48.;
        vec2 p=(round(eye.xz/.28125)+id)*.28125;
        vec3 r=ripple(p);
        float h=dot(vec3(.073,.043,.071),sin(surfacePhases(p)));
        h+=r.z;
        wavePos=vec3(p.x,seaLevel+h,p.y);
        waveNormal=vec3(r.x,1.,r.y);
        breaker=vec2(0.);
        vec3 c=transpose(camera)*(wavePos-eye);
        gl_Position=vec4(c.xy/fov,linearClip(c.z),c.z);
        return;
    }
    vec2 id=vec2(gl_VertexID%193,gl_VertexID/193);
    // Reallocate the existing 43,425 vertices. Keep the entire inundated
    // landing cut within 37 cm cells; spread the rest offshore. A different
    // exponent in the lee retains the old coverage behind the ridge.
    vec2 d=id-vec2(96.,80.);
    vec2 q=max(abs(d)-vec2(34.,37.),0.)/vec2(62.,d.y<0.?43.:107.);
    vec2 sq=q*q;
    float z=q.y*sq.y;
    vec2 p=d*vec2(.362,.37)-vec2(0.,4.);
    p+=sign(d)*vec2(1277.248*sq.x*sq.x,d.y<0.?1436.*z*z:1491.72*z);
    float m=coast(p);
    float gradient=tide.y*(coast(p+vec2(0,.6))-m)/.6;
    float gx=tide.y*(coast(p+vec2(.6,0))-m)/.6;
    float h=seaLevel+tide.y*m;
    float brk=smoothstep(.47,.993,m)*smoothstep(2.,32.,tide.y);
    vec3 r=ripple(p);
    h+=windWave(p,m)+r.z;
    wavePos=vec3(p.x,h,p.y);
    waveNormal=normalize(vec3(r.x-gx,1.,r.y-gradient));
    breaker=vec2(brk,m);
    vec3 c=transpose(camera)*(wavePos-eye);
    gl_Position=vec4(c.xy/fov,linearClip(c.z),c.z);
}
