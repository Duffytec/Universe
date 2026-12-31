#version 330 core
uniform sampler2D feed;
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
    pixel=vec4(mix(rgb,lip,smoothstep(-.056-aa,-.056+aa,d)),1.);
}
