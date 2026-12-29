#version 330 core
#include "depth.glsl"
layout(location=0) in vec3 local;
layout(location=1) in vec3 normal;
layout(location=2) in float material;
layout(location=3) in vec2 uv;
layout(location=4) in float cavity;
layout(location=5) in vec4 root;
layout(location=6) in vec4 orient;
uniform mat3 camera,lightFrame;
uniform vec4 bounds[63];
uniform vec3 eye,lightCenter,sun,shadowExtent;
uniform vec2 fov;
uniform float seaLevel,wind;
uniform int pass,sliced,site;
out vec3 P,leafUV,N,shadowPos;
out float ao,obscured;
uniform sampler2D noiseMap;
#include "horizon.glsl"
flat out vec2 variety;
void main(){
    vec3 x=vec3(orient.x,0,orient.y),y=vec3(0,1,0),z=vec3(-orient.y,0,orient.x);
    variety=orient.zw;
    float h=root.w;
    vec3 base=root.xyz;
    float spread=(site==0&&orient.w<1.5)?.827+.355*fract(orient.z*133.7):1.;
    if(sliced!=0) {
        bool stand=orient.w>3.5;
        vec3 centre=base+y*h*(stand?.45:.5);
        vec3 pos=eye;
        if(pass==1)pos.y=2.*seaLevel-pos.y;
        vec3 dir=pass==2?sun:normalize(pos-centre);
        float yaw=stand?atan(dir.x,dir.z)+orient.z*53.3:atan(dot(dir,x),dot(dir,z));
        float view=mod(floor(yaw*.63661977+.5),4.);
        vec3 a=normalize(cross(y,dir)+vec3(.00001,0,0)),b=cross(dir,a);
        if(dir.y>.927){
            view=8.;
            a=stand?vec3(1,0,0):x;
            b=stand?vec3(0,0,-1):-z;
        }else if(dir.y>.382)view+=4.;
        float layer=(stand?orient.w-1.:orient.w)*9.+view;
        vec4 crop=bounds[int(layer+.5)];
        vec2 c=mix(crop.xy,crop.zw,vec2(gl_VertexID&1,gl_VertexID>>1));
        leafUV=vec3(c,layer);
        vec2 off=(c-.5)*(orient.w==1.?1.5:1.25);
        vec2 span=(stand?vec2(44./30.,view<4.?1.:44./30.):vec2(1.))*off;
        span.x*=spread;
        if(view==8.)span.y*=spread;
        P=centre+h*(a*span.x+b*span.y);
        if(stand){
            // The copse follows its terrain tangent. Individual trees use
            // the same two bytes for yaw instead of the slope.
            P.y+=dot(P.xz-centre.xz,orient.xy);
            variety.y=orient.w<5.5?0.:1.;
            float d2=dot(centre.xz-eye.xz,centre.xz-eye.xz);
            P.y-=d2*(1./12742017.)*smoothstep(550.,3200.,sqrt(d2));
        }
        N=normalize(a*off.x*2.6+b*off.y*1.38+dir*.62+y*.32);
        ao=stand?mix(.66,1.04,smoothstep(.025,.628,c.y)):1.;
    }else{
        mat3 frame=mat3(x,y,z);
        P=base+h*(frame*(local*vec3(spread,1.,spread)));
        N=frame*normal;
        ao=cavity;
        leafUV=vec3(uv,material);
        float motion=sin(wind*1.3+dot(P.xz,vec2(.511,.312))+orient.z*2.2);
        float turn=orient.w>2.5?.141:orient.w>1.5?.029:.0041;
        P.xz+=h*turn*motion*local.y*local.y*vec2(.91,.42);
    }
    vec3 sh=transpose(lightFrame)*(P-lightCenter)/shadowExtent;
    gl_ClipDistance[0]=(pass==2||site>1)?1.:P.y-seaLevel;
    shadowPos=sh*.5+.5;
    if(pass==2){gl_Position=vec4(sh,1);return;}
    // The footprint varies over hundreds of metres. Sample at each
    // cluster's root to keep swaying leaves and their impostors coherent.
    obscured=site==0?shadowCloud(base-eye,sun):0.;
    vec3 p=P;
    if(pass==1)p.y=2.*seaLevel-p.y;
    vec3 c=transpose(camera)*(p-eye);
    gl_Position=vec4(c.xy/fov,linearClip(c.z),c.z);
}
