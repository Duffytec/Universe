#version 330 core
#include "depth.glsl"
uniform sampler2D roadDepth;
flat in vec4 axle,X,Z,centre;
in vec2 ray;
out vec4 attenuation;
void main(){
    float depth=texelFetch(roadDepth,ivec2(gl_FragCoord.xy),0).r;
    if(depth>=1. || depth<=0.)discard;
    vec3 delta=vec3(ray,1.)*metricZ(depth)-centre.xyz;
    float lift=dot(delta,cross(Z.xyz,X.xyz));
    if(abs(lift)>.435)discard;
    vec2 p=abs(vec2(dot(delta,X.xyz),dot(delta,Z.xyz)));
    vec2 halfSpan=vec2(X.w,Z.w);
    vec2 edge=p-halfSpan;
    if(max(edge.x,edge.y)>.53)discard;
    vec2 r=abs(p-axle.xy);
    float pan=0.,tyre=0.;
    if(axle.w==1.){
        vec2 t=r/vec2(.117,.261);
        tyre=.75*(1.-smoothstep(.02,1.,dot(t,t)));
    }else {
        vec2 q=max(edge+vec2(.41,.71),vec2(0.));
        float sdf=length(q)-.26;
        pan=.67*(1.-smoothstep(-.12,.65,sdf));
        if(axle.w>1.) {
            tyre=.87*(1.-smoothstep(.115,.417,r.x))*(1.-smoothstep(1.34,1.73,p.y));
        }else{
            vec2 t=r/(axle.z*vec2(1.11,1.59));
            tyre=.94*(1.-smoothstep(.021,1.,dot(t,t)));
        }
    }
    // Darkest at the road patch. Remove the upper spill before it reaches
    // doors and sills. Raised vehicles shed contact before the sun shadow.
    float ao=max(pan,tyre)*(1.-smoothstep(.057,.252,lift))*
             (1.-smoothstep(.102,.43,-lift))*centre.w;
    attenuation=vec4(1.-ao*vec3(1.,.986,.965),1.);
}
