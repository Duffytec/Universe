#version 330 core
#include "depth.glsl"
uniform mat3 camera;
uniform vec2 fov;
uniform vec4 emission[128];
out vec2 disc;
flat out float alpha;
vec3 dice(float x){
    vec3 p=fract(x*vec3(.1031,.11369,.13787));
    p+=dot(p,p.yzx+19.19);
    return fract((p.xxy+p.yzz)*p.zyx);
}
void main(){
    const vec2 vertex[6] = vec2[6](vec2(-1,-1),vec2(1,-1),vec2(1,1),
                                   vec2(-1,-1),vec2(1,1),vec2(-1,1));
    int i=(gl_InstanceID>>4)*2;
    vec4 start=emission[i],jet=emission[i+1];
    int bead=gl_InstanceID&15;
    bool slam=jet.w<0.;
    float seed=(slam?-jet.w-1.:jet.w)*16.+float(bead);
    vec3 r=dice(seed),q=dice(seed+71.23);
    float life=start.w+.025*r.y;
    float lift=(.61+1.48*r.x)*sqrt(jet.z)*(1.+.61*smoothstep(1.,2.6,jet.z));
    vec3 v=vec3(jet.x,lift,jet.y);
    v.xz*=.54+.67*r.z;
    v.xz+=(q.xy-.5)*3.55*jet.z;
    // A heavy impact splits the sheet along both sides of the hull.
    // Carry the droplets down-current on a short ballistic arc. The fan
    // shares the original particle and emitter budgets with harbour spray.
    if(slam){
        vec2 slip=jet.xy*inversesqrt(max(.001,dot(jet.xy,jet.xy)));
        vec2 axis=vec2(-slip.y,slip.x);
        float side=sign(q.x-.5);
        float reach=min(2.3,jet.z);
        v.xz=-jet.xy*(.26+.73*r.z)+axis*(q.x-.5)*4.21*reach;
        v.y=lift*.8+(.91+q.z*1.46)*sqrt(reach);
        start.xz+=axis*(.19+.31*r.y)*side;
    }
    vec3 ray=start.xyz+v*life;
    ray.xz+=(r.xz-.5)*vec2(.207);
    ray.y+=.06-4.905*life*life;
    vec3 p=transpose(camera)*ray;
    disc=vertex[gl_VertexID];
    float radius=(.008+.028*q.z)*(.45+.72*jet.z);
    // A few softly fading entrained mist droplets accompany each streak.
    bool mist=bead<6;
    if(mist)radius*=slam?4.12:3.24;
    else if(slam)radius*=1.16;
    vec2 drift=(transpose(camera)*(v-vec3(0.,9.81*life,0.))).xy;
    vec2 tangent=drift*inversesqrt(max(1.e-6,dot(drift,drift)));
    p.xy+=radius*tangent*disc.x+vec2(-tangent.y,tangent.x)*disc.y*radius;
    if(!mist)p.xy+=drift*disc.x*.004;
    gl_Position=vec4(p.xy/fov,linearClip(p.z),p.z);
    alpha=(mist?(slam?.19:.27):.84)*jet.z*smoothstep(.0,.043,life)*(1.-smoothstep(.20,.4,life))*
        smoothstep(-.03,.08,ray.y-start.y)*smoothstep(.18,.75,p.z);
}
