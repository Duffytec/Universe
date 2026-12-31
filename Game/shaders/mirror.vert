#version 330 core
#include "depth.glsl"
uniform vec4 panes[9];
uniform mat3 camera;
uniform vec2 fov;
out vec2 uv;
flat out vec3 lens;
void main(){
    const vec2 quad[6]=vec2[6](vec2(-1,-1),vec2(1,-1),vec2(1,1),
                               vec2(-1,-1),vec2(1,1),vec2(-1,1));
    uv=quad[gl_VertexID%6];
    int k=3*(gl_VertexID/6);
    vec4 a=panes[k],dx=panes[k+1],dy=panes[k+2];
    lens=vec3(a.w,dx.w,dy.w);
    vec3 c=transpose(camera)*(a.xyz+dx.xyz*uv.x+dy.xyz*uv.y);
    gl_Position=vec4(c.xy/fov,linearClip(c.z),c.z);
}
