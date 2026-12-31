#version 330 core
in vec2 canvas;
flat in vec3 local;
flat in float wall,bright;
uniform int layer;
out vec4 result;
#include "nearby.glsl"
float stroke(float d){
    return 1.-smoothstep(.001,.014,abs(d));
}
void main(){
    const vec3 mint=vec3(.31,.93,.83);
    const vec3 frost=vec3(.86,.98,1.);
    if(layer!=0){
        vec2 q=2.*gl_PointCoord-1.;
        float soft=1.-smoothstep(.35,1.3,dot(q,q));
        float raised=smoothstep(.095,.54,local.y)*(.18+.82*wall);
        float amber=step(.54,wall)*step(.19,local.y)*step(local.y,hull.y+.28)*
            step(hull.z,local.z)*step(local.z,hull.z+bend.y)*
            step(abs(across(local.xz)),hull.x+.11);
        vec3 shade=mix(vec3(.072,.31,.40),mint,raised);
        shade=mix(shade,frost,smoothstep(1.,3.7,local.y)*.82);
        shade=mix(shade,vec3(.51,.84,1.),bright);
        vec3 hot=mix(vec3(1.,.35,.16),vec3(1.,.79,.31),smoothstep(1.45,5.,local.z-hull.z));
        float opacity=mix(.39,.98,max(max(raised,amber),.65*bright))*(1.-.64*smoothstep(.65,1.,length(canvas)));
        result=vec4(mix(shade,hot,amber),opacity*soft);
        return;
    }
    float r=length(canvas);
    if(r>=1.)discard;
    // Inverse projection on the road plane. Keep distance rings, the
    // chassis and the steering marks in the same metric coordinates.
    float y=canvas.y+.48;
    float z=y*reach()/(.71-.295*y);
    float span=reach()+.295*z;
    vec2 p=vec2(canvas.x*span,z);
    vec3 c=vec3(.014,.041,.067)+vec3(.01,.051,.065)*(1.-r);
    float ring=abs(mod(length(p)+5.,10.)-5.);
    c+=vec3(.069,.166,.21)*stroke(ring/span)*smoothstep(-.8,.25,canvas.y);
    if(z>hull.z+.37 && z<hull.z+bend.y && abs(bend.x)*(z+hull.w)<.97) {
        float mark=abs(across(p))-hull.x;
        c+=mint*(.43*stroke(mark/span)+.054*step(mark,0.))*(1.-smoothstep(.54,.96,r));
    }
    vec2 car=abs(p)/hull.xz;
    if(max(car.x,car.y)<1. && car.x+car.y<1.84) {
        c=mix(vec3(.32,.62,.69),frost,step(.74,car.x));
        if(car.y>.8)c=frost;
        if(car.x<.7 && car.y<.6)c=vec3(.07,.17,.20);
        if(car.y<.35 && car.x<.62)c=mint;
        if(p.y<0. && car.y>.83 && car.x>.46)c=vec3(1.,.38,.24);
    }
    c+=vec3(.22,.35,.41)*stroke(r-.984);
    result=vec4(c,.89*(1.-smoothstep(.99,1.,r)));
}
