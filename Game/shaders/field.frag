#version 330 core
#include "depth.glsl"
#include "measurement.glsl"
#include "parking.glsl"
in vec2 uv;
out vec4 pixel;
uniform sampler2D image,depthMap;
uniform mat3 view;
uniform int mode;
uniform vec3 eye, normal;
uniform vec2 tangent;
uniform float time,floorLevel;
float hair(float t) {
    float m=max(.0002,fwidth(t));
    return (1.-smoothstep(.02,.89,abs(fract(t+.5)-.5)/m))*(1.-smoothstep(.11,.49,m));
}
float light(vec3 c) {return dot(c,vec3(.235,.67,.095));}
float noise(vec2 p){return fract(52.982*fract(dot(p,vec2(.0671,.00584))))-.5;}
vec3 space(vec2 coord){
    vec3 dir=view*vec3(coord*tangent,1.);
    vec3 base=vec3(.012,.029,.052)+vec3(.018,.044,.055)*(1.-min(1.,length(coord)*.76));
    float m=dot(dir,normal);
    float level=dot(eye,normal)+floorLevel;
    float t=-level/(abs(m)<.0001?.0001:m);
    vec3 p=eye+dir*clamp(t,.0,240.);
    vec3 dx=normalize(vec3(1.,0.,0.)-normal*normal.x);
    vec3 dz=cross(dx,normal);
    vec2 plane=vec2(dot(p,dx),dot(p,dz));
    float r=length(plane);
    float ring=hair(r*.1);
    float cell=max(hair(plane.x*.2),hair(plane.y*.2));
    float crosshairs=1.-smoothstep(.0,.88,min(abs(plane.x)/max(fwidth(plane.x),.0002),abs(plane.y)/max(fwidth(plane.y),.0002)));
    float grid=ring*.43+cell*.15+crosshairs*.37;
    vec3 color=vec3(.153,.407,.48)*grid*(1.-smoothstep(15.,107.,r));
    float source=1.-smoothstep(.043,.18,r);
    color+=vec3(.83,.91,.82)*(source+.44*exp(-3.*r)+.55*hair(r*.5)*(1.-smoothstep(.4,3.,r)));
    return base+(t>0.?color:vec3(.0));
}
vec3 depthDisplay(vec2 coord, vec2 st) {
    float r=measured(texture(depthMap,st).r,coord)*length(vec3(coord*tangent,1.));
    float t=clamp(log2(1.+r)*.125,0.,1.);
    vec3 col=mix(vec3(1.,.95,.71),vec3(1.,.53,.24),smoothstep(.04,.32,t));
    col=mix(col,vec3(.87,.19,.32),smoothstep(.32,.48,t));
    col=mix(col,vec3(.38,.175,.54),smoothstep(.48,.62,t));
    col=mix(col,vec3(.073,.25,.49),smoothstep(.62,.76,t));
    col=mix(col,vec3(.011,.027,.081),smoothstep(.76,1.,t));
    float contour=hair(r*.2);
    float edge=clamp(fwidth(t)*13.,.0,.6);
    col+=vec3(.15,.19,.24)*(.43*contour+edge);
    return r>248.?vec3(.009,.024,.051):col;
}
vec3 guidelines(vec3 color,vec2 st,vec2 coord){
    float d=measured(texture(depthMap,st).r,coord);
    vec3 p=bumperPoint(coord,d,tangent);
    float lateral=course(p.xz);
    float margin=abs(lateral)-parking.y;
    float m=min(min(abs(p.z-.5),abs(p.z-1.)),min(abs(p.z-2.),abs(p.z-4.)));
    float aa=clamp(fwidth(lateral),.003,.027);
    float dz=clamp(fwidth(p.z),.002,.034);
    float rail=1.-smoothstep(.014,.015+aa,abs(margin));
    float wide=step(.35,fract(p.z*3.2));
    float edge=smoothstep(.08,.38,fwidth(d));
    float tick=(1.-smoothstep(.009,.012+dz,m))*(.42+.58*smoothstep(-.325,-.174,margin))*
               (1.-smoothstep(.025,.034+aa,margin));
    vec3 signal=p.z<.77?vec3(1.,.206,.156):p.z<1.53?vec3(1.,.677,.158):vec3(.153,.958,.815);
    float mask=smoothstep(.084,.235,p.z)*(1.-smoothstep(4.08,5.55,p.z))*
               (1.-smoothstep(.095,.151,abs(p.y)));
    // The overlay stops at the obstacle instead of shining through it.
    float mark=max(max(tick,rail),.20*step(margin,0.)*step(p.z,.5));
    float shadow=1.-smoothstep(.018,.033+aa,abs(margin));
    color=mix(color,vec3(.015,.023,.028),.57*shadow*mask);
    color=mix(color,signal,mark*.89*mask);
    if(inWay(p,lateral)){
        float warning=1.-smoothstep(1.5,5.8,p.z);
        color=mix(color,vec3(1.,.204,.087),warning*(.075+.100*wide+.31*edge));
    }
    return color;
}
void main(){
    vec2 st=parking.x>0.?vec2(1.-uv.x,uv.y):uv;
    vec2 coord=st*2.-1.;
    if(mode==2){pixel=vec4(space(coord),1.);return;}
    if(mode==5){
        vec3 c=depthDisplay(coord,st);
        pixel=vec4(parking.x>0.?guidelines(c,st,coord):c,1.);
        return;
    }
    vec3 col=texture(image,st).rgb;
    vec2 stepUV=1./vec2(textureSize(image,0));
    float f=max(.0,1.-.116*dot(coord,coord));
    float gray=light(col);
    if(mode==1){
        col=(mix(col,gray*vec3(.64,.91,1.13),.53)*.51+vec3(.0,.019,.036))*f;
    }else{
        vec3 h=texture(image,st+stepUV*vec2(1.,0.)).rgb+texture(image,st-stepUV*vec2(1.,0.)).rgb;
        vec3 v=texture(image,st+stepUV*vec2(0.,1.)).rgb+texture(image,st-stepUV*vec2(0.,1.)).rgb;
        vec3 diff=col-(h+v)*.25;
        if(mode==4){
            float grain=noise(floor(gl_FragCoord.xy*.75)+floor(time*17.));
            float s=1.-exp(-5.62*gray);
            float l=.012+.88*s+light(diff)*1.15+grain*(.103-.048*s);
            col=mix(vec3(.004,.025,.026),vec3(.66,1.,.84),l)+vec3(.29,.057,.14)*smoothstep(.7,1.,s);
            col*=f*f;
        }else{
            col=(col+diff*.42-.39)*1.091+.40;
            col*=.71+.31*f;
        }
    }
    if(parking.x>0.)col=guidelines(col,st,coord);
    pixel=vec4(col,1.);
}
