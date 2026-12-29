#version 330 core
uniform mat3 lightFrame,toMoon;
uniform vec4 plane;
uniform vec2 macroUV,fineUV,chipUV,flakeUV,grainUV;
uniform vec3 eye,sun,lightCenter,shadowExtent,lander,buggy,walker;
uniform vec2 trackCenter;
#include "lamps.glsl"
uniform sampler2D trackField,noiseTex;
uniform sampler2DArray sourceTex,rock,slope;
uniform sampler2DShadow shadow;
uniform int lunarShadows,hasTracks,detail;
in vec3 pos,geo;
in float loft;
out vec4 pixel;
const float PI=3.141592654;
float shade(vec3 p) {
    vec3 q=(transpose(lightFrame)*(p-lightCenter)/shadowExtent)*.5+.5;
    float e=max(abs(q.x-.5),abs(q.y-.5));
    if(lunarShadows==0 || e>.496 || q.z>.999 || q.z<.001)return 1.;
    q.z-=.00041;
    float v=texture(shadow,q);
    v+=textureOffset(shadow,q,ivec2(-1,0))+textureOffset(shadow,q,ivec2(0,-1))+textureOffset(shadow,q,ivec2(-1,-1));
    return mix(v*.25,1.,smoothstep(.41,.49,e));
}
float contact(vec3 p,float s){
    vec3 d=pos-p;return exp(-dot(d,d)/(s*s));
}
void main(){
    vec3 ray=pos-eye;
    float dist=length(ray);
    ray/=max(.001,dist);
    vec3 dx=dFdx(pos),dy=dFdy(pos);
    vec3 n=normalize(cross(dx,dy));
    if(n.y<0.)n=-n;
    float footprint=max(length(dx),length(dy));
    vec3 g=normalize(geo);
    vec2 coord=vec2(.5-atan(g.z,g.x)*(.5/PI),asin(g.y)/PI+.5);
    float level=max(0.,log2(max(1.,footprint*.000376)));
    float alb=.7;
    if(detail>=0)alb=textureLod(sourceTex,vec3(coord,0.),level-float(detail)).r;
    float base=clamp((alb-.5)*.885+.231,.142,.79);
    if(detail>=0 && dist>6200.){
        vec2 grade=vec2(textureLod(sourceTex,vec3(coord,1.),level-float(detail)).r,
             textureLod(sourceTex,vec3(coord,2.),level-float(detail)).r);
        grade=(grade*255.-128.)/235.;
        vec3 east=normalize(vec3(g.z,0.,-g.x)+vec3(1.e-7));
        vec3 slopeNormal=normalize(transpose(toMoon)*(g-1.47*(grade.x*east+grade.y*cross(g,east))));
        n=normalize(mix(n,slopeNormal,.93*smoothstep(6200.,27000.,dist)));
    }
    vec2 uv=mat2(plane.xy,plane.zw)*pos.xz;
    vec3 macro=texture(noiseTex,uv*.000235+macroUV).rgb;
    vec3 fine=texture(noiseTex,uv*.0055+fineUV).rgb;
    base*=.72+.26*macro.g+.28*fine.b;
    if(dist<820.){
        const mat2 skew=mat2(.848,-.53,.53,.848);
        vec2 a=uv*.21+chipUV;
        vec2 b=skew*uv*.0463+flakeUV;
        vec3 chip=texture(rock,vec3(a,2.)).rgb;
        vec3 flake=texture(rock,vec3(b,2.)).rgb;
        float w=1.-smoothstep(183.,820.,dist);
        float foot=1.-smoothstep(2.,84.,dist);
        vec2 normal=texture(slope,vec3(b,2.)).rg-.5;
        normal+=skew*(texture(slope,vec3(a,2.)).rg-.5)*.68;
        float grains=texture(rock,vec3(skew*uv*1.52+grainUV,2.)).g;
        float albedo=.31+.69*chip.g+.61*flake.g+foot*(grains-.38)*.65;
        base*=mix(1.,clamp(albedo,.31,1.68),w);
        n=normalize(n+vec3(normal.x,0.,normal.y)*(.72+.31*foot)*w);
    }
    if(hasTracks!=0 && dist<35.){
        vec2 d=pos.xz-trackCenter;
        float fade=1.-smoothstep(285.,462.25,dot(d,d));
        vec2 q=pos.xz/48.;
        vec2 dp=vec2(1./1536.,0.);
        float h=textureLod(trackField,q,0.).r;
        if(abs(h)>.001){
            q+=ray.xz/max(.3,-dot(ray,n))*h*(.024/48.);
            float v=textureLod(trackField,q,0.).r;
            vec2 grad=vec2(textureLod(trackField,q+dp,0.).r-textureLod(trackField,q-dp,0.).r,
                textureLod(trackField,q+dp.yx,0.).r-textureLod(trackField,q-dp.yx,0.).r);
            n=normalize(n+vec3(grad.x,0.,grad.y)*fade*1.31);
            base*=1.-clamp(v,-.31,.78)*.84*fade;
        }
    }
    float reflected=smoothstep(-.041,.013,dot(sun,normalize(vec3(pos.x,1737400.,pos.z))));
    float lit=max(0.,dot(n,sun))*reflected;
    float incidence=max(.027,-dot(ray,n));
    float direct=(.59*lit+.81*lit/(lit+incidence+.065))*shade(pos);
    float back=pow(max(0.,-dot(sun,ray)),83.);
    vec3 bounce=vec3(.052,.069,.102)*(.68+.32*n.y);
    vec3 dust=vec3(1.,.968,.916)*direct*(1.02+.33*back);
    vec3 result=base*(bounce+dust+deckLight(pos,n));
    if(dist<50.)result*=1.-.62*contact(lander,2.16)-.48*contact(buggy,1.34)-.66*contact(walker,.43);
    pixel=vec4(max(vec3(.001),result),1.);
}
