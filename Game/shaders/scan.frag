#version 330 core
#include "depth.glsl"
#include "measurement.glsl"
in vec2 uv;
layout(location=0) out uvec4 sample4;
uniform sampler2D image,depthMap;
uniform vec2 slope;
uniform int panorama;

// Uniform azimuth/elevation beams. Every accepted return carries its
// original pixel, axial depth in 1/256 m and RGB565. Zero depth is a miss.
void main() {
    vec2 angle=(2.*uv-1.)*atan(slope);
    // Only the common vertical field of all four 90 degree quadrants.
    if (panorama!=0) angle.y=(uv.y-.5)*1.0471975512;
    float ca=cos(angle.x);
    vec2 p=vec2(sin(angle.x),tan(angle.y))/(ca*slope);
    sample4=uvec4(0u);
    if(any(greaterThanEqual(abs(p),vec2(1.)))) return;
    ivec2 size=textureSize(depthMap,0);
    ivec2 at=clamp(ivec2((p*.5+.5)*vec2(size)),ivec2(0),size-1);
    float d=texelFetch(depthMap,at,0).r;
    vec2 screen=(vec2(at)+.5)*2./vec2(size)-1.;
    float z=measured(d,screen);
    vec2 xy=screen*slope;
    float d2=z*z*(1.+dot(xy,xy));
    if(d2>248.*248.||d2<.09) return;
    uvec3 c=uvec3(texelFetch(image,at,0).rgb*vec3(31.,63.,31.)+.5);
    sample4=uvec4(uvec2(at),uint(z*256.+.5),(c.r<<11u)|(c.g<<5u)|c.b);
}
