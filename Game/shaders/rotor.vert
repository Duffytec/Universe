#version 330 core
#include "depth.glsl"
// Four discs share a single draw call and the same hub coordinates as
// the rigid body. The shutter is integrated in the fragment shader.
uniform mat3 body;
uniform vec3 relative,hubs[4];
uniform float radius;
uniform vec2 fov;
uniform vec4 phases,omega;
out vec2 position;
flat out vec2 state;
void main(){
    const vec2 vertices[6]=vec2[6](vec2(-1,-1),vec2(1,-1),vec2(1,1),
                                   vec2(-1,-1),vec2(1,1),vec2(-1,1));
    int k=gl_InstanceID;
    vec2 sign=vec2(k>=2?1.:-1.,(k&1)==1?1.:-1.);
    vec2 uv=vertices[gl_VertexID];
    position=uv*.189; // blade profile coordinates for the shutter integral
    vec3 p=relative+body*(hubs[k]+vec3(uv.x,0.,uv.y)*radius);
    gl_Position=vec4(p.xy/fov,linearClip(p.z),p.z);
    state=vec2(phases[k],-sign.x*sign.y*omega[k]);
}
