#version 330 core
in vec2 uv;
out vec4 pixel;
uniform usampler2D terrain;
uniform sampler2DArray sourceTex;
uniform vec2 screen,poles;
uniform mat3 basis;
uniform float radius,survey;
uniform vec3 sun;
uniform int layer;
const float PI=3.141592654;
const float R=1737400.;
#include "lola.glsl"
#include "survey.glsl"
float line(vec2 grid){
    vec2 w=abs(fract(grid+.5)-.5)/max(vec2(.00001),fwidth(grid));
    return 1.-smoothstep(.12,.88,min(w.x,w.y));
}
void main(){
    vec2 p=(uv-.5)*screen;
    vec2 xy=p/radius;
    float rho=length(xy);
    vec3 ink=vec3(.009,.022,.042)+.005*vec3(1.,1.5,1.9)*(1.-abs(uv.y-.5));
    if(rho>1.){
        float d=(rho-1.)*radius;
        float salt=fract(sin(dot(floor(p),vec2(123.17,31.49)))*17718.);
        vec3 pin=vec3(.486,.666,.871)*smoothstep(.9988,1.,salt)*.53;
        pixel=vec4(ink+pin+vec3(.073,.149,.258)*exp(-d*.073),1.);
        return;
    }
    float z=sqrt(max(0.,1.-rho*rho));
    vec3 n=normalize(basis*vec3(xy,z));
    vec2 ll=vec2(atan(-n.z,n.x),asin(clamp(n.y,-1.,1.)));
    vec2 st=ll*vec2(.5/PI,1./PI)+.5;
    float dt=survey>=1.?1.:survey-passTime(st);
    float wire=line(st*vec2(24.,12.))*(1.-smoothstep(2600.,8200.,radius));
    float rim=pow(1.-z,3.);
    vec3 dark=ink+vec3(.026,.058,.089)*(.35+.65*z)+wire*vec3(.048,.132,.198);
    float mpp=R/radius;
    if(dt<0. || layer<0){
        vec3 signal=survey<0.?vec3(0.):vec3(.09,.454,.52)*exp(dt*250.);
        pixel=vec4(dark+rim*.125+signal,1.);
        return;
    }
    float level=log2(max(1.,mpp/2666.))-float(layer);
    float v=textureLod(sourceTex,vec3(st,0.),level).r;
    vec2 slopes=(vec2(textureLod(sourceTex,vec3(st,1.),level).r,
            textureLod(sourceTex,vec3(st,2.),level).r)*255.-128.)/235.;
    float h=elevation(ll,xy);
    float local=1.-smoothstep(420.,1400.,mpp);
    if(local>.0)h+=detail(basis*vec3(xy,-dot(xy,xy)/(1.+z))*R,mpp*34.);
    vec2 grade=vec2(dFdx(h),dFdy(h))/mpp;
    vec3 normal=normalize(vec3(-mix(slopes,grade,local*mix(.63,1.,1.-smoothstep(3.,100.,mpp)))*2.65,1.));
    float highlight=max(0.,dot(normal,vec3(-.574,.636,.514)));
    float field=clamp(.17+(v-.38)*.727,.15,.63);
    vec3 tone=mix(vec3(.56,.726,.884),vec3(.896,.914,.937),smoothstep(-4400.,3200.,h));
    float night=.76+.24*smoothstep(-.19,.1,dot(n,sun));
    vec3 rgb=tone*(field*(.27+1.23*highlight)+.042)*night;
    float interval=pow(10.,ceil(log(max(.5,mpp*3.3))/log(10.)));
    float c=abs(fract(h/interval+.5)-.5)/max(.0001,fwidth(h)/interval);
    float contour=(1.-smoothstep(.14,1.,c))*(1.-smoothstep(.44,1.,fwidth(h)/interval));
    rgb+=vec3(.094,.158,.194)*(wire*.74+contour*.79*local);
    rgb=mix(rgb,dark,rim*.47)+rim*vec3(.16,.234,.284);
    if(survey<1.)rgb+=vec3(.165,.826,.903)*exp(-dt*418.);
    pixel=vec4(rgb,1.);
}
