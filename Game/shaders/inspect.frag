#version 330 core
#include "depth.glsl"
uniform sampler2D surface;
uniform mat3 rays;
in vec2 pixel;
flat in vec3 anchor, box;
flat in mat3 axes;
out float coverage;
void main(){
    ivec2 size=textureSize(surface,0);
    ivec2 cell=clamp(ivec2(vec2(pixel.x,1.-pixel.y)*vec2(size)),ivec2(0),size-1);
    float z=metricZ(texelFetch(surface,cell,0).r);
    vec2 uv=(vec2(cell)+.5)*(2./vec2(size))-1.;
    vec3 local=(rays*vec3(uv,1.)*z-anchor)*axes;
    // Account for quantisation of the original D24 buffer with distance.
    // The inset underneath a vehicle rejects the road in its footprint.
    float eps=min(.18,.081+z*z*7.5e-7);
    coverage=all(lessThan(abs(local),box+eps)) && local.y>.159-box.y ? 1. : 0.;
}
