#version 330 core
#include "depth.glsl"
uniform sampler2D roadDepth;
uniform mat3 rays;
in vec2 screen;
flat in vec4 origin;
flat in vec4 guide;
out vec4 pixel;
void main(){
    float z=metricZ(texture(roadDepth,.5+.5*screen).r);
    if(guide.z==0.){
        vec2 q=(screen-origin.xy)/guide.xy;
        q.x*=sign(guide.w);
        float band=q.x+.66*abs(q.y);
        float d=max(abs(q.y)-.397,min(abs(band+.081),abs(band-.358))-.11);
        float aa=clamp(fwidth(d)*.71,.003,.121);
        float arrow=1.-smoothstep(-aa,aa,d);
        float fade=1.-smoothstep(.55,.87,length(vec2(q.x,q.y*.97)));
        vec3 ink=abs(guide.w)>1.5?vec3(1.,.686,.147):vec3(.27,1.,.922);
        float a=smoothstep(-.04,.12,z-origin.z);
        pixel=vec4(mix(vec3(.007,.039,.054),ink,arrow),max(fade*.84,arrow)*a*origin.w);
        return;
    }
    vec3 p=(rays*vec3(screen,1.))*z-origin.xyz;
    float side=abs(dot(p.xz,vec2(-guide.y,guide.x)))/abs(guide.z);
    float along=dot(p.xz,guide.xy)/abs(guide.z);
    float stretch=mix(1.09,2.32,smoothstep(2.8,13.,z/max(.7,abs(origin.y))));
    float dist=max(side-.687,abs(along/stretch-.35+side*1.05)-.20);
    vec3 c=mix(vec3(.24,1.,.895),vec3(1.,.564,.128),guide.w);
    if(guide.z<0.){
        dist=abs(length(vec2(side,along))-.668)-.078;
        c=vec3(1.,.716,.18);
    }
    float edge=clamp(fwidth(dist)*.63,.01,.20);
    float alpha=1.-smoothstep(-edge,edge,dist);
    float fill=1.-smoothstep(.05-edge,.05+edge,dist);
    float height=1.-smoothstep(.142,.29,abs(p.y));
    pixel=vec4(mix(vec3(.01,.055,.061),c,alpha),fill*.84*height*origin.w);
}
