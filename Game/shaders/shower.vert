#version 330 core
#include "depth.glsl"
uniform mat3 camera;
uniform vec2 fov;
uniform vec3 motion,origin;
uniform vec4 weather; // seconds, daylight, nearest radius, height
out vec2 where;
flat out vec4 tint;
vec3 hash3(uint n) {
    uvec3 m=uvec3(n+8173u,n+739u,n+6223u)*uvec3(747796405u,2891336453u,1812433253u);
    m=(m^(m>>16))*0x7feb352du;
    m=(m^(m>>15))*0x846ca68bu;
    return vec3(m^(m>>16))*(1./4294967296.);
}
uniform int rainCount;
uniform vec4 wheels[12];
uniform float film;
const vec2 quad[6]=vec2[](vec2(-1.,-1.),vec2(1.,-1.),vec2(-1.,1.),vec2(-1.,1.),vec2(1.,-1.),vec2(1.,1.));
void wheelWake(int index) {
    int wheel=index/160;
    vec4 origin=wheels[wheel*2];
    vec4 direction=wheels[wheel*2+1];
    vec3 side=vec3(-direction.z,0.,direction.x)*((index&1)!=0?-1.:1.);
    vec3 r=hash3(uint(index+39));
    float age=fract(weather.x*4.+r.x);
    float strength=smoothstep(2.,16.,direction.w);
    bool mist=(index%5)==0;
    float t=age*.25;
    vec3 ray=origin.xyz+side*(origin.w+t*(.46+2.54*r.y)*strength);
    ray-=direction.xyz*(.137+direction.w*t*(.45+.51*r.z));
    ray.y+=t*((.76+3.14*r.y)*(.25+.75*strength)-4.9*t);
    vec3 p=transpose(camera)*ray;
    where=quad[gl_VertexID];
    float radius=mist?.095+.324*age:.009+.022*r.z;
    p.xy+=radius*where;
    if(!mist)p.xy+=where.y*vec2(.008,.028);
    float fade=smoothstep(.43,1.27,p.z)*(1.-smoothstep(32.,50.,p.z));
    float alpha=strength*film*(1.-age)*fade*smoothstep(.0,.15,age);
    tint=vec4(vec3(.758,.866,.943)*(.39+.53*weather.y),-alpha*(mist?.074:.286));
    gl_Position=vec4(p.xy/fov,linearClip(p.z),p.z);
}
void main() {
    if (gl_InstanceID>=rainCount){
        wheelWake(gl_InstanceID-rainCount);
        return;
    }
    int id=gl_InstanceID;
    // Every speed is a multiple of the wrapping cell width / 256.
    // A time rebase and a floating-origin rebase are both continuous.
    bool close=(id&7)<2;
    float size=close?8.:32.;
    vec3 r=hash3(uint(id));
    vec3 flow=vec3(1.625,-7.-.25*float((id>>3)&15),.625);
    vec3 ray=(fract(r+(flow*weather.x-origin)/size+.5)-.5)*size;
    vec3 p=transpose(camera)*ray;
    float edge=max(abs(ray.x),max(abs(ray.y),abs(ray.z)));
    float a=(1.-smoothstep(.364,.498,edge/size))*smoothstep(weather.z,weather.z+.66,p.z);
    if(!close)a*=smoothstep(2.8,4.2,edge);
    if(a<.005 || any(greaterThan(abs(p.xy),fov*(p.z+.81)))){
        gl_Position=vec4(-2.,-2.,-2.,1.);
        return;
    }
    vec2 coord=quad[gl_VertexID];
    vec3 rel=transpose(camera)*(flow-motion);
    vec2 slope=rel.xy-p.xy*(rel.z/p.z);
    vec2 tangent=slope*inversesqrt(.001+dot(slope,slope));
    vec2 side=vec2(-tangent.y,tangent.x);
    float width=p.z*fov.y/weather.w;
    float radius=max(1.32*width,.00145);
    p.xy+=slope*(coord.x*(.0042+.0033*r.y))+side*coord.y*radius;
    where=coord;
    float falling=.54+.46*weather.y;
    tint=vec4(vec3(.81,.91,1.)*falling,a*(.137+.176*r.z)*clamp(.0034/radius,.54,1.));
    gl_Position=vec4(p.xy/fov,linearClip(p.z),p.z);
}