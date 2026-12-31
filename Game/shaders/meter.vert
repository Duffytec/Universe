#version 330 core
#include "depth.glsl"
#include "measurement.glsl"
uniform sampler2D depthMap;
uniform vec2 target;
out vec2 distances;
void main(){
    // Each invocation writes two distances via transform feedback. No
    // readback or conversion of the scene depth attachment is required.
    vec2 uv=clamp(.5*target+.5,vec2(.001),vec2(.999));
    distances=vec2(measured(textureLod(depthMap,vec2(.5),0.).r,vec2(.0)),
                   measured(textureLod(depthMap,uv,0.).r,target));
    gl_Position=vec4(0.,0.,0.,1.);
}
