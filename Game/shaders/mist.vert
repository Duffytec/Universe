#version 330 core
#include "depth.glsl"
uniform vec3 eye,tide;
uniform float seaLevel,time;
uniform mat3 camera;
uniform vec2 fov;
out vec2 local;
out float thickness,seed;
#include "waves.glsl"
float hash(float x){return fract(sin(x*127.1)*43758.54);}
void main(){
    // A finite sheet of crest spray. No particles or per-frame state on the CPU.
    vec2 corners[6]=vec2[6](vec2(-1,-1),vec2(1,-1),vec2(1,1),vec2(-1,-1),vec2(1,1),vec2(-1,1));
    local=corners[gl_VertexID];
    float i=float(gl_InstanceID);
    seed=hash(i+75.1);
    float life=fract(time*(.54+.16*hash(i+4.))+seed*1.923);
    float x=(i-191.5)*1.53+hash(i)*2.+life*2.17;
    float z=tide.x-meander(x)+life*life*10.-1.1;
    float amount=coast(vec2(x,z));
    float h=seaLevel+tide.y*amount+windWave(vec2(x,z),amount)+5.55*life-1.46*life*life;
    vec3 pos=vec3(x,h,z);
    vec3 view=transpose(camera)*(pos-eye);
    float r=(.7+seed*2.58)*(1.+.59*life);
    view.xy+=local*vec2(r*1.32,r);
    gl_Position=vec4(view.xy/fov,linearClip(view.z),view.z);
    thickness=smoothstep(.0,.12,life)*(1.-smoothstep(.31,1.,life))*
        smoothstep(.45,.94,amount)*smoothstep(4.,41.,tide.y)*
        (1.-smoothstep(157.,546.,tide.x))*smoothstep(12.,44.,view.z);
}
