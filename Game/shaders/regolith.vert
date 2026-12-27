#version 330 core
uniform usampler2D terrain;
uniform mat3 toMoon,camera;
uniform vec2 ring,fov,poles,source;
uniform int around;
uniform vec3 eye;
uniform float limit;
out vec3 pos,geo;
out float loft;
const float R=1737400.;
const float PI=3.141592654;
#include "lola.glsl"
void main(){
    int layer=gl_VertexID/around;
    float angle=2.*PI*float(gl_VertexID%around)/float(around);
    float radius=min(limit,(exp(float(layer)*ring.y)-1.)*ring.x);
    float r=source.x+R;
    vec2 local=eye.xz+vec2(sin(angle),cos(angle))*radius;
    float radial=length(local);
    vec3 n=normalize(vec3(local.x,r,local.y));
    geo=toMoon*n;
    vec2 ll=vec2(atan(-geo.z,geo.x),atan(geo.y,length(geo.xz)));
    // This curved surface and MoonGround::floor share a tangent projection.
    float c2=dot(local,local)/(r*r);
    float sag=-c2/(1.+c2+sqrt(1.+c2));
    vec3 delta=toMoon*vec3(n.x,sag,n.z);
    loft=elevation(ll,vec2(n.x,-n.z))+detail(delta*R,max(radius,source.y*.91));
    pos=vec3(local.x,loft-source.x+(R+loft)*sag,local.y);
    // A gnomonic projection gets too wide at orbital height. Keep the far
    // silhouette on the actual sphere outside the collision neighbourhood.
    pos.xz=mix(local,n.xz*(R+loft),smoothstep(760.,40000.,radial));
    vec3 cp=transpose(camera)*(pos-eye);
    float scale=max(1.,source.y*.046);
    float z=source.y<120.?cp.z*.999985-.16:cp.z*.999985-.16*scale;
    gl_Position=vec4(cp.xy/fov,z,cp.z);
}
