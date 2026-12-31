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
// xy neighbouring azimuth, z elevation weight, w cutout coverage.
// The nine precomputed views share their centre and texture scale.
flat out vec4 shift;
out vec4 zenith;
flat out vec2 parallax;
vec4 combine(vec4 a,vec4 b){return vec4(min(a.xy,b.xy),max(a.zw,b.zw));}
void main(){
    vec3 x=vec3(orient.x,0,orient.y),y=vec3(0,1,0),z=vec3(-orient.y,0,orient.x);
    bool grass=orient.w>=3.&&orient.w<4.;
    float kind=grass?orient.w:floor(orient.w);
    variety=vec2(orient.z,kind);
    shift=vec4(0.);
    zenith=vec4(0.);
    parallax=vec2(0.);
    // Opposite ends of the same ordered mask select the mesh and
    // canopy. Leave the middle empty while a plant fades out of range.
    float hidden=grass?0.:fract(orient.w)*(8./7.);
    shift.w=sliced!=0?1.-hidden:hidden;
    float h=root.w;
    vec3 base=root.xyz;
    float spread=((site==0||site==3)&&kind<1.5)?.827+.355*fract(orient.z*133.7):1.;
    if(sliced!=0) {
        bool stand=kind>3.5;
        vec3 centre=base+y*h*(stand?.45:.5);
        vec3 pos=eye;
        if(pass==1)pos.y=2.*seaLevel-pos.y;
        vec3 dir=pass==2?sun:normalize(pos-centre);
        float yaw=dir.y>.98?0.:stand?atan(dir.x,dir.z)+orient.z*53.3:atan(dot(dir,x),dot(dir,z));
        float az=yaw*.63661977;
        float bank=mod(floor(az),4.);
        float turn=smoothstep(.10,.90,fract(az));
        float side=smoothstep(.246,.523,dir.y);
        float up=smoothstep(.871,.977,dir.y);
        float first=(stand?kind-1.:kind)*9.;
        if(pass!=0){
            turn=step(.5,turn);
            side=step(.5,side);
            up=step(.5,up);
        }
        float next=mod(bank+1.,4.);
        if(turn>=1.){bank=next;turn=0.;}
        float layer=first+bank;
        vec3 a=normalize(cross(y,dir)+vec3(.00001,0,0)),b=cross(dir,a);
        vec4 crop;
        if(up>=1.){
            layer=first+8.;
            a=stand?vec3(1,0,0):x;
            b=stand?vec3(0,0,-1):-z;
            crop=bounds[int(layer+.5)];
        }else{
            if(side>=1.)layer+=4.;
            int at=int(layer+.5);
            int other=at+int(next-bank);
            crop=bounds[at];
            if(turn>0.)crop=combine(crop,bounds[other]);
            if(side>0.&&side<1.){
                crop=combine(crop,bounds[at+4]);
                if(turn>0.)crop=combine(crop,bounds[other+4]);
            }
            if(turn>0.&&kind==1.){
                // The aspen leans away from its root. Horizontal offsets
                // between adjacent views of its trunk and the crown centre
                // in the 192 px bake. Keep the trunk single around bends.
                const vec2 lean[4]=vec2[4](vec2(1.,0.),vec2(0.,1.),vec2(-1.,0.),vec2(0.,-1.));
                parallax=(lean[int(next)]-lean[int(bank)])/192.;
                crop.x-=.116;crop.z+=.116;
            }
            if(up>0.)crop=vec4(-.11,-.11,1.11,1.11);
            shift.xyz=vec3(next-bank,turn,side<1.?side:0.);
        }
        vec2 c=mix(crop.xy,crop.zw,vec2(gl_VertexID&1,gl_VertexID>>1));
        leafUV=vec3(c,layer);
        vec2 off=(c-.5)*(kind==1.?1.5:1.25);
        vec2 span=(stand?vec2(44./30.,mix(1.,44./30.,side)):vec2(1.))*off;
        span.x*=spread;
        if(up>0.){
            span.y*=mix(1.,spread,up);
            if(up<1.){
                // The last card looks straight down. Align its texture
                // to the tree's own axes before closing the polar cap.
                vec2 v=stand?a.xz:vec2(dot(a,x),dot(a,z));
                zenith=vec4(.5+mat2(v.x,-v.y,v.y,v.x)*(c-.5),first+8.,up);
            }
        }
        P=centre+h*(a*span.x+b*span.y);
        if(stand){
            // The copse follows its terrain tangent. Individual trees use
            // the same two bytes for yaw instead of the slope.
            P.y+=dot(P.xz-centre.xz,orient.xy);
            variety.y=kind<5.5?0.:1.;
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
        float turn=kind>2.5?.141:kind>1.5?.029:.0041;
        P.xz+=h*turn*motion*local.y*local.y*vec2(.91,.42);
    }
    vec3 sh=transpose(lightFrame)*(P-lightCenter)/shadowExtent;
    gl_ClipDistance[0]=(pass==2||site>1)?1.:P.y-seaLevel;
    shadowPos=sh*.5+.5;
    if(pass==2){gl_Position=vec4(sh,1);return;}
    // The footprint varies over hundreds of metres. Sample at each
    // cluster's root to keep swaying leaves and their impostors coherent.
    obscured=site==0?shadowCloud(base-eye,sun):
             site==3?clamp((P.y-base.y)/max(h,.01),0.,1.):0.;
    vec3 p=P;
    if(pass==1)p.y=2.*seaLevel-p.y;
    vec3 c=transpose(camera)*(p-eye);
    gl_Position=vec4(c.xy/fov,linearClip(c.z),c.z);
}
