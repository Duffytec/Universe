#version 330 core
uniform sampler2D feed;
uniform vec2 passing;
in vec2 uv;
flat in vec3 lens;
out vec4 pixel;
void main(){
    vec2 q=(abs(uv)-1.)*vec2(lens.z,1.)+lens.y;
    float d=length(max(q,0.))+min(max(q.x,q.y),0.)-lens.y;
    float aa=max(fwidth(d),.004);
    if(d>0.)discard;
    // Reflect left/right in the image plane, not in the world transform.
    // The wing lenses cover the adjacent lanes with a convex projection.
    vec2 angle=vec2(.731*uv.x,.731*uv.y/lens.z+.104);
    if(lens.x!=0.){
        float azimuth=.578*lens.x+.416*uv.x;
        angle=vec2(tan(azimuth),(.382*uv.y/lens.z+.022)/cos(azimuth));
    }
    vec2 st=.5+angle*vec2(-.5/1.575,.5/.50625);
    vec3 scene=texture(feed,clamp(st,.002,.998)).rgb;
    vec3 rgb=scene*vec3(.838,.942,.983)+vec3(.018,.031,.036);
    rgb*=1.-.071*dot(uv,uv);
    vec3 lip=mix(vec3(.056,.069,.085),vec3(.18,.224,.256),smoothstep(-.1,0.,d)*max(uv.y,0.));
    rgb=mix(rgb,lip,smoothstep(-.056-aa,-.056+aa,d));
    // Central monitors report both sides, wing mirrors only their own.
    // The small etched triangle heats up if the turn signal is on.
    float side=lens.x!=0.?lens.x:sign(uv.x);
    float alert=side<0.?passing.x:passing.y;
    vec2 e=vec2((uv.x*side-1.)*lens.z,.0);
    e.x+=lens.x==0.?.47:.55;
    e.y=uv.y-(lens.x==0.?.38:.33);
    float indicator=max(-e.y-.155,.868*abs(e.x)+.5*e.y-.139);
    float band=clamp(fwidth(indicator),.017,.13);
    if(alert>0.){
        vec3 signal=alert>1.5?vec3(1.,.19,.032):vec3(1.,.67,.082);
        float shell=1.-smoothstep(.032,.052+band,indicator);
        float led=1.-smoothstep(-.6*band,.6*band,indicator);
        rgb=mix(rgb,vec3(.046,.032,.025),.86*shell);
        rgb=mix(rgb,signal,led);
    }
    pixel=vec4(rgb,1.);
}
