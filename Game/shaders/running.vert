#version 330 core
#include "depth.glsl"
uniform sampler2D surfaceDepth;
uniform vec2 pixelSize;
uniform vec4 emit[192];
out vec2 offset;
flat out vec4 light;
flat out float radius;
void main(){
    vec4 lamp=emit[2*gl_InstanceID],data=emit[2*gl_InstanceID+1];
    vec2 uv=.5+.5*lamp.xy;
    float z=metricZ(textureLod(surfaceDepth,uv,0.).r);
    // Cover the footprint of the decimated bumper. The centre has to be
    // visible, even if part of the diffraction halo peeks over a wall.
    float skin=.062+smoothstep(16.,68.,lamp.z)*.155;
    float visible=1.-smoothstep(skin,skin+.096,lamp.z-z);
    light=vec4(vec3(data.z>.96?.859:1.,data.yz)*(data.x*visible),data.w);
    radius=lamp.w;
    vec2 quad=vec2((gl_VertexID&1)*2-1, (gl_VertexID>>1)*2-1);
    offset=quad*(5.+4.31*radius);
    // A fully occluded emitter must not rasterize a quad, even on
    // fixed-point targets using dithering and additive blending.
    gl_Position=lamp.z-z>=skin+.096 ? vec4(2.,2.,2.,1.) : vec4(lamp.xy+offset*pixelSize,0.,1.);
}
