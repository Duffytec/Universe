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
uniform vec3 eye,lightCenter,sun,shadowExtent;
uniform vec2 fov;
uniform float seaLevel,wind;
uniform int pass,sliced,site;
out vec3 P,leafUV,N,shadowPos;
out float ao;
flat out vec2 variety;
void main(){
    vec3 x=vec3(orient.x,0,orient.y),y=vec3(0,1,0),z=vec3(-orient.y,0,orient.x);
    variety=orient.zw;
    float h=root.w;
    vec3 base=root.xyz;
    if(sliced!=0) {
        vec3 centre=base+y*h*.5;
        vec3 pos=eye;
        if(pass==1)pos.y=2.*seaLevel-pos.y;
        vec3 dir=pass==2?sun:normalize(pos-centre);
        float yaw=atan(dot(dir,x),dot(dir,z));
        float view=mod(floor(yaw*.63661977+.5),4.);
        vec3 a=normalize(cross(y,dir)+vec3(.00001,0,0)),b=cross(dir,a);
        if(dir.y>.927){
            view=8.;
            a=x;
            b=-z;
        }else if(dir.y>.382)view+=4.;
        vec2 c=vec2(gl_VertexID&1,gl_VertexID>>1);
        leafUV=vec3(c,orient.w*9.+view);
        vec2 off=(c-.5)*1.25;
        P=centre+h*(a*off.x+b*off.y);
        N=normalize(a*off.x*2.6+b*off.y*1.38+dir*.62+y*.32);
        ao=1.;
    }else{
        mat3 frame=mat3(x,y,z);
        P=base+h*(frame*local);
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
    vec3 p=P;
    if(pass==1)p.y=2.*seaLevel-p.y;
    vec3 c=transpose(camera)*(p-eye);
    gl_Position=vec4(c.xy/fov,linearClip(c.z),c.z);
}
