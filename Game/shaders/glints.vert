#version 330 core
#include "depth.glsl"
uniform vec4 emit[192];
uniform vec2 pixelSize;
uniform vec3 vertical;
uniform sampler2D surfaceDepth;
out vec2 q;
flat out vec3 flux;
void main() {
    vec4 light=emit[2*gl_InstanceID];
    vec4 colour=emit[2*gl_InstanceID+1];
    vec3 virtualSource=vec3(light.xy,1.)*light.z-2.*light.w*vertical;
    vec2 uv=.5+.5*light.xy;
    float depth=metricZ(textureLod(surfaceDepth,clamp(uv,.001,.999),0.).r);
    float exposed=1.-smoothstep(.24,.68,light.z-depth);
    if(virtualSource.z<1. || exposed<.001){
        gl_Position=vec4(-2.,-2.,-2.,1.);
        return;
    }
    bool pole=light.w>2.5;
    float py=1./pixelSize.y;
    vec2 centre=virtualSource.xy/virtualSource.z;
    vec2 ray=(centre-light.xy)/pixelSize;
    float span=length(ray);
    vec2 tangent=ray/max(.1,span);
    vec2 side=vec2(-tangent.y,tangent.x);
    float width=py*((pole?.334:.105)/light.z+(pole?.005:.004));
    float longAxis=min(py*.52,span*(pole?.157:.45)+width*1.2);
    vec2 corner=vec2((gl_VertexID&1)*2-1, (gl_VertexID>>1)*2-1);
    q=vec2(2.64*corner.x,corner.y<0.?-min(1.96,.43*span/longAxis):2.91);
    vec2 p=centre+pixelSize*(side*q.x*width+tangent*q.y*longAxis);
    flux=colour.rgb*(colour.a*exposed*smoothstep(2.,12.,span));
    gl_Position=vec4(p,0.,1.);
}