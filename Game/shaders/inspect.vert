#version 330 core
// Each projected motor gets its own 16 x 16 tile. The viewport is
// 16 tiles wide by 8 high. gl_InstanceID always starts at zero.
layout(location=0) in vec4 bounds;
layout(location=1) in vec3 centre;
layout(location=2) in vec3 halfSize;
layout(location=3) in vec3 side;
layout(location=4) in vec3 up;
layout(location=5) in vec3 front;
out vec2 pixel;
flat out vec3 anchor, box;
flat out mat3 axes;
void main(){
    vec2 corner=vec2(gl_VertexID&1,gl_VertexID>>1);
    vec2 tile=vec2(gl_InstanceID&15,gl_InstanceID>>4);
    gl_Position=vec4((tile+corner)*vec2(.125,.25)-1.,0.,1.);
    pixel=mix(bounds.xy,bounds.zw,corner);
    anchor=centre;
    box=halfSize;
    axes=mat3(side,up,front);
}
