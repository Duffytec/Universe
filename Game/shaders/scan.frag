#version 330 core
#include "depth.glsl"
#include "measurement.glsl"
in vec2 uv;
layout(location=0) out uvec4 sample4;
uniform sampler2D image,depthMap;
uniform vec2 slope,vehicle,sideAxis;
uniform int panorama,trail;
uniform float rowPitch;
#include "beam.glsl"

// Uniform azimuth/elevation beams. Every accepted return carries its
// original pixel, axial depth in 1/256 m and RGB565. Zero depth is a miss.
void main() {
    vec2 p=castBeam(uv,gl_FragCoord.xy);
    sample4=uvec4(0u);
    if(any(greaterThanEqual(abs(p),vec2(1.)))) return;
    ivec2 size=textureSize(depthMap,0);
    for(int pass=0;pass<2;++pass) {
        ivec2 at=clamp(ivec2((p*.5+.5)*vec2(size)),ivec2(0),size-1);
        float d=texelFetch(depthMap,at,0).r;
        vec2 screen=(vec2(at)+.5)*2./vec2(size)-1.;
        float z=measured(d,screen);
        vec2 xy=screen*slope;
        float d2=z*z*(1.+dot(xy,xy));
        if(d2>248.*248.)return;
        vec4 rgba=texelFetch(image,at,0);
        float crossCar=(panorama==2?dot(sideAxis,vec2(xy.x,1.)):xy.x)*z;
        if(trail!=0&&vehicle.x>0.&&rgba.a<.5&&abs(crossCar)<vehicle.x){
            float rise=z*dot(rayHeight,vec3(screen,1.));
            if(d2-rise*rise-crossCar*crossCar<vehicle.y*vehicle.y){
                if(panorama==2)return; // a rotating beam cannot change azimuth
                // Don't scan through the bonnet. Spend a self-hit on a
                // different visible pixel, at most once per beam.
                if(pass>0)return;
                p=alternateBeam(p,gl_FragCoord.xy);
                continue;
            }
        }
        if(d2<.09)return;
        // X uses at most 15 bits. Transport and sea background returns are
        // visible in the current scan but never left in the static trail.
        if(trail!=0&&(rgba.a<.5||d>=1.))at.x|=32768;
        uvec3 c=uvec3(rgba.rgb*vec3(31.,63.,31.)+.5);
        sample4=uvec4(uvec2(at),uint(z*256.+.5),(c.r<<11u)|(c.g<<5u)|c.b);
        return;
    }
}
