#version 330 core
in vec2 uv;
out vec4 pixel;
uniform vec2 screen,centre,viewOrigin,flatCenter;
uniform float pane,scale,time,seaLevel;
uniform mat3 basis;
uniform int layer,site,systemId,selected;
uniform vec4 place[9];
uniform int bodyCount;
uniform vec3 hole,moonLight,noon;
uniform sampler2D noiseMap,skyA,skyB,skyC,coast,bending,earthRaster,elevation;
const float PI=3.14159265;
float saturate(float v){return clamp(v,0.,1.);}
vec2 sphereUV(vec3 d){return vec2(atan(d.z,d.x)*(.5/PI)+.5,asin(clamp(d.y,-1.,1.))/PI+.5);}
float fb(vec2 p){return textureLod(noiseMap,p,0.).g;}
#include "stellar.glsl"
#include "optics.glsl"
float hair(vec2 p){
    vec2 a=abs(fract(p-.5)-.5)/max(fwidth(p),vec2(.00001));
    return 1.-smoothstep(.1,.98,min(a.x,a.y));
}
float bar(vec2 p,vec2 b){vec2 k=abs(p)-b;return 1.-smoothstep(-.55,.55,max(k.x,k.y));}
vec3 reliefMap(vec2 uvw){
    float m=texture(coast,uvw).r;
    vec3 terrain=texture(earthRaster,uvw).rgb;
    float depth=dot(terrain,vec3(.2,.46,.34));
    vec3 sea=mix(vec3(.017,.112,.174),vec3(.107,.398,.484),clamp((depth-.43)*2.47,0.,1.));
    vec3 earth=clamp((terrain-.32)*1.48,vec3(.16,.272,.174),vec3(.953,.942,.863));
    return mix(sea,earth,m)+vec3(.18,.33,.34)*m*(1.-m);
}
vec3 twilight(vec3 color,vec3 unitGeo){
    float l=dot(unitGeo,noon);
    float zone=smoothstep(-.18,.18,l);
    return color*mix(vec3(.404,.529,.67),vec3(1.),zone)+vec3(.229,.139,.046)*exp(-abs(l)*74.);
}
vec3 globeLayer(vec2 p,vec3 field){
    float r=length(p);
    vec3 edge=site==2?vec3(.93,.418,.196):vec3(.125,.62,.974);
    if(r>1.)return field+edge*(.49*exp(-145.*(r-1.))+.093*exp(-12.*(r-1.)));
    float z=sqrt(max(0.,1.-r*r));
    vec3 local=vec3(p.x,-p.y,z);
    vec3 n=basis*local;
    vec2 st=sphereUV(n);
    vec3 rgb;
    if(site==0 || site==3)rgb=twilight(reliefMap(st),n);
    else {
        vec2 q=st*vec2(2.,1.);
        float f=.58*fb(q)+.287*fb(q*1.95+.027*fb(q))+.133*fb(q*6.);
        if(site==2)rgb=mix(vec3(.233,.089,.043),vec3(.928,.576,.325),smoothstep(.21,.83,f));
        else {
            rgb=mix(vec3(.023,.127,.213),vec3(.052,.412,.47),smoothstep(.3,.7,f));
            rgb=mix(rgb,vec3(.258,.274,.254),smoothstep(.686,.695,f));
        }
        rgb=mix(rgb,vec3(.846,.93,.97),smoothstep(.842,.962,abs(n.y)+.17*f));
        float lines=hair(vec2(f*24.,.5));
        rgb+=.045*lines;
    }
    float grid=hair(st*vec2(24.,12.));
    float light=dot(local,normalize(vec3(-.49,.46,.82)));
    return rgb*(.57+.47*max(0.,light))+.117*grid+edge*.38*pow(1.-z,3.3);
}
vec3 streets(vec2 p){
    vec2 delta=(p-centre)/scale+viewOrigin;
    float x=delta.x,z=delta.y;
    vec3 col;
    if(site==0){
        float edges=max(max(abs(z+10.)-100.,abs(x-59.5)-66.5),-122.);
        col=vec3(.039,.154,.214);
        col+=vec3(.023,.054,.07)*fb(delta*.004);
        col=mix(col,vec3(.119,.184,.198),1.-smoothstep(-.43,.43,edges));
        col+=vec3(.211,.408,.443)*exp(-abs(edges)*1.75);
        vec2 r=abs(delta-vec2(64.,-10.));
        float lane=max((1.-smoothstep(4.7,5.,abs(r.x-50.)))*step(r.y,90.),
                       (1.-smoothstep(4.7,5.,abs(r.y-90.)))*step(r.x,52.));
        col=mix(col,vec3(.259,.396,.414),lane);
        vec2 blocks=mod(delta-vec2(35.,-77.)+vec2(14.5,21.5),vec2(29.,43.))-vec2(14.5,21.5);
        if(r.x<42. && r.y<85.){
            float roof=bar(blocks*scale,vec2(10.,15.)*scale);
            col=mix(col,vec3(.066,.092,.116),bar((blocks-vec2(1.,1.7))*scale,vec2(10.,15.)*scale));
            col=mix(col,vec3(.277,.377,.382)+.075*fb(floor(delta/29.)*.01),roof);
            col+=.086*bar((blocks+vec2(0.,14.))*scale,vec2(9.5,.64)*scale);
        }
        if(x<6.&&x>-6.&&r.y<96.)col+=vec3(.13,.14,.136);
        float rails=bar((delta-vec2(-97.,-81.))*scale,vec2(103.,3.)*scale);
        col=mix(col,vec3(.576,.608,.592),rails);
        if(abs(z+81.)<.62&&x<6.)col*=.42;
        col+=.148*bar((delta-vec2(0.,-32.))*scale,vec2(6.,6.)*scale);
    }else{
        vec2 ij=(delta*.5+128.5)/257.;
        if(any(lessThan(ij,vec2(0)))||any(greaterThan(ij,vec2(1))))return vec3(.023,.041,.061);
        vec4 t=texture(elevation,ij);
        vec3 light=normalize(vec3(-.54,.48,-.53));
        float land=smoothstep(-.29,.25,t.x-seaLevel);
        col=site==3?vec3(.553,.712,.793):site==2?vec3(.667,.368,.226):vec3(.422,.47,.452);
        col*=.59+.55*max(0.,dot(t.yzw,light));
        if(site==1)col=mix(vec3(.03,.19,.25)+vec3(.051,.137,.146)*smoothstep(-38.,seaLevel,t.x),col,land);
        float contour=hair(vec2(t.x/(site==1?1.5:4.),.5));
        col+=.119*contour*(site==1?.22+.78*land:1.);
    }
    col+=.091*hair(delta/(scale>4.?10.:50.));
    col+=.028*hair(delta/(scale>4.?2.:10.));
    return col;
}
vec3 stellarItem(int id,vec2 p,vec3 field,bool detail,float radius){
    if(id==9){
        vec3 x=normalize(cross(hole,vec3(0,1,0))),y=cross(x,hole);
        vec3 ray=normalize(hole+.436*(x*p.x-y*p.y));
        float w=1.-smoothstep(1.72,2.57,length(p));
        vec3 axis=x*basis[2].z+y*basis[2].x+hole*basis[2].y;
        axis=normalize(axis+vec3(.000001));
        return mix(field,detail?lensModel(ray,axis):lens(ray),w);
    }
    vec3 x=detail?basis[0]:vec3(1,0,0);
    vec3 y=detail?basis[1]:vec3(0,1,0);
    vec3 f=detail?-basis[2]:vec3(0,0,-1);
    // Planet shaders use a right-handed body frame. The globe chart's
    // longitude convention has the opposite handedness. Preserve east/west.
    if(detail){x.z=-x.z;y.z=-y.z;f.z=-f.z;}
    if(!detail && id==6){y=vec3(0,.958,-.287);f=vec3(0,-.287,-.958);}
    vec3 l=normalize(-x*.69+y*.42-f*.74);
    if(id==13&&detail)l=moonLight;
    vec4 object=bodyDisc(id,vec2(p.x,-p.y),l,x,y,f,radius);
    return field*(1.-object.a)+object.rgb;
}
void main(){
    vec2 p=vec2(uv.x,1.-uv.y)*screen;
    vec2 delta=p-centre;
    vec3 base=vec3(.012,.031,.055)+vec3(.012,.033,.042)*exp(-length(delta)/343.);
    if(p.x>pane){pixel=vec4(.029,.057,.086,1.);return;}
    if(layer==1||layer==7){
        if(layer==7&&(p.y>screen.y-313.||p.x>pane*.553)){pixel=vec4(base,1.);return;}
        pixel=vec4(streets(p),1.);return;
    }
    if(layer==6){
        vec2 st=flatCenter+delta*vec2(1.,-2.)/scale;
        st.x=fract(st.x);
        if(st.y>=0.&&st.y<=1.&&abs(delta.x)<scale*.5){
            vec2 a=(st-vec2(.5))*vec2(2.*PI,PI);
            base=twilight(reliefMap(st),vec3(cos(a.x)*cos(a.y),sin(a.y),sin(a.x)*cos(a.y)));
            base+=.087*hair(st*vec2(24.,12.));
            base+=vec3(.079,.197,.23)*(1.-smoothstep(.01,1.3,abs(st.y-.5)*scale*.5));
        }
    }else if(layer==0||layer==5) {
        base+=vec3(.018,.039,.042)*hair(delta/64.);
        if(layer==0)base=globeLayer(delta/scale,base);
    }else{
        vec3 ray=normalize(vec3(delta.x,-delta.y,-screen.y*.9));
        float mist=fb(ray.xy*.41+.05*fb(ray.xy*.47));
        base+=vec3(.032,.053,.086)*mist*mist;
        if(layer!=3)base+=textureLod(skyA,sphereUV(ray),0.).rgb*.47;
        if(layer==4){
            base=stellarItem(selected,delta/scale,base,true,scale);
        }else if(layer==2){
            for(int j=0;j<bodyCount;j++){
                int id=systemId==0?j:systemId==1?9+j:systemId==3?(j==0?3:13):11+j;
                vec2 a=(p-place[j].xy)/place[j].z;
                if(dot(a,a)>(j==0?28.:id==6?6.:1.03))continue;
                base=stellarItem(id,a,base,false,place[j].z);
            }
        }
    }
    base*=1.-.18*smoothstep(.6,1.5,length(delta)/(screen.y*.68));
    pixel=vec4(base,1.);
}
