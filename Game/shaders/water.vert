#version 330 core
uniform vec3 eye,tide;
uniform mat3 camera;
uniform vec2 fov;
uniform float seaLevel,time;
out vec3 wavePos;
out vec3 waveNormal;
out vec2 breaker;
// Explicit vertices and a depth test put real occlusion between shore, sea and sky.
#include "waves.glsl"
void main(){
    vec2 id=vec2(gl_VertexID%193,gl_VertexID/193);
    vec2 a=(id-vec2(96.,80.))/vec2(96.,144.);
    vec2 p=a*(vec2(102.,181.)+vec2(1210.,1360.)*a*a);
    float m=coast(p);
    float gradient=tide.y*(coast(p+vec2(0,.6))-m)/.6;
    float gx=tide.y*(coast(p+vec2(.6,0))-m)/.6;
    float h=seaLevel+tide.y*m;
    float brk=smoothstep(.47,.993,m)*smoothstep(2.,32.,tide.y);
    h+=windWave(p,brk);
    wavePos=vec3(p.x,h,p.y);
    waveNormal=normalize(vec3(-gx,1.,-gradient));
    breaker=vec2(brk,m);
    vec3 c=transpose(camera)*(wavePos-eye);
    gl_Position=vec4(c.xy/fov,c.z*1.00007273-.160006,c.z);
}
