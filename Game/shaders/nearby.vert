#version 330 core
#include "depth.glsl"
#include "measurement.glsl"
// kinematics: camera columns and origin in the local tyre contact frame.
// Units stay in metres even on a long drive.
uniform sampler2D depthMap, image;
uniform float tarmac;
uniform mat3 lens;
uniform vec3 origin;
uniform vec2 slope, raster;
uniform float pitchPx;
uniform int layer;
out vec2 canvas;
flat out vec3 local;
flat out float wall,bright;
#include "nearby.glsl"
float luma(ivec2 at) {
    return dot(texelFetch(image,at,0).rgb,vec3(.25,.67,.08));
}
vec3 contact(ivec2 at, ivec2 extent) {
    vec2 ray=(vec2(at)+.5)*2./vec2(extent)-1.;
    float depth=texelFetch(depthMap,at,0).r;
    return origin+lens*vec3(ray*slope,1.)*measured(depth,ray);
}
float upright(vec3 p, ivec2 at, ivec2 extent) {
    // Check the plane, not just height above the car. A visible uphill
    // road should remain drivable even after a sudden change in grade.
    ivec2 b=ivec2(at.x+2<extent.x?2:-2,at.y+2<extent.y?2:-2);
    vec3 dx=contact(at+ivec2(b.x,0),extent)-p;
    vec3 dy=contact(at+ivec2(0,b.y),extent)-p;
    vec3 normal=cross(dx,dy);
    float cosine2=normal.y*normal.y/max(dot(normal,normal),1.e-18);
    return 1.-smoothstep(.23,.66,cosine2);
}
void main(){
    wall=0.;bright=0.;
    gl_PointSize=1.;
    local=vec3(0.);
    if(layer==0){
        canvas=vec2(gl_VertexID==1?3.:-1.,gl_VertexID==2?3.:-1.);
        gl_Position=vec4(canvas,0.,1.);
        return;
    }
    gl_Position=vec4(3.,3.,0.,1.);
    int w=int(raster.x);
    vec2 q=(vec2(gl_VertexID%w,gl_VertexID/w)+.5)/raster;
    // Uniform azimuth, with a smaller vertical step near the horizon.
    q=2.*q-1.;
    q.y*=.65+.35*abs(q.y);
    vec2 uv=tan(q*atan(slope))/slope*.5+.5;
    ivec2 size=textureSize(depthMap,0);
    ivec2 texel=clamp(ivec2(uv*vec2(size)),ivec2(0),size-1);
    float d=texelFetch(depthMap,texel,0).r;
    if(d>=1.)return;
    vec2 screen=(vec2(texel)+.5)*2./vec2(size)-1.;
    float metres=measured(d,screen);
    vec3 p=origin+lens*vec3(screen*slope,1.)*metres;
    if (p.z < -hull.z-1.7 || p.z>68. || p.y< -1.75 || p.y>max(5.,hull.y+1.5))return;
    if (abs(p.x)<hull.x+.095 && abs(p.z)<hull.z+.135)return;
    float span=reach()+.295*p.z;
    canvas=vec2(p.x,.71*p.z+.88*p.y)/span-vec2(0.,.48);
    if(dot(canvas,canvas)>.985)return;
    local=p;
    if (tarmac>0. && abs(p.y)<.16){
        float chalk=luma(texel);
        if(chalk>tarmac) {
            // Paint is bright relative to its immediate surroundings.
            // Headlights and pools of reflected sky also brighten asphalt.
            int dx=int(clamp(.178*float(size.x)/(slope.x*metres),1.,float(max(1,size.x/10))));
            float a=luma(ivec2(max(0,texel.x-dx),texel.y));
            float b=luma(ivec2(min(size.x-1,texel.x+dx),texel.y));
            bright=smoothstep(tarmac,1.68*tarmac,chalk)*smoothstep(.08,.42,1.-(.5*a+.5*b)/chalk);
        }
    }
    if(p.y>.095 && p.z<42. && min(size.x,size.y)>4)wall=upright(p,texel,size);
    gl_PointSize=pitchPx*clamp(1.32-.015*p.z,.89,1.5);
    gl_Position=vec4(canvas,0.,1.);
}
