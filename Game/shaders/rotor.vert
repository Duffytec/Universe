#version 330 core
// Four discs share a single draw call and the same hub coordinates as
// the rigid body. The shutter is integrated in the fragment shader.
uniform mat3 body;
uniform vec3 relative,span;
uniform vec2 fov;
uniform vec4 phases,omega;
out vec2 position;
flat out vec2 state;
void main(){
    const vec2 vertices[6]=vec2[6](vec2(-1,-1),vec2(1,-1),vec2(1,1),
                                   vec2(-1,-1),vec2(1,1),vec2(-1,1));
    int k=gl_InstanceID;
    vec2 sign=vec2(k>=2?1.:-1.,(k&1)==1?1.:-1.);
    position=vertices[gl_VertexID]*span.z;
    vec2 xz=sign*span.xy+position;
    vec3 p=relative+body*vec3(xz.x,.087,xz.y);
    gl_Position=vec4(p.xy/fov,p.z*1.00007273-.160006,p.z);
    state=vec2(phases[k],-sign.x*sign.y*omega[k]);
}
