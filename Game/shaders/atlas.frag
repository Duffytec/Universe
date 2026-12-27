#version 330 core
in vec2 uv;
out vec4 pixel;
uniform vec2 screen,centre,viewOrigin,flatCenter;
uniform float pane,scale,time,seaLevel,survey;
uniform vec2 localBlend,walkOrigin,biome;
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
// Ten stylized polar revolutions. The ascending and descending legs
// cover opposing meridian strips. Which terrain is known depends on
// geographic coordinates, never on the current view or zoom.
float passTime(vec2 st){
    float y=st.y;
    float u=fract(st.x-.5+.025*(y-.5)+.025);
    float strip=floor(20.*u);
    float k=mod(strip,10.);
    float rev=mod(k*7.,10.);
    float leg=strip<10.?y:2.-y;
    return (rev+.5*leg)/10.;
}
vec3 globeLayer(vec2 p,vec3 field){
    float r=length(p);
    vec3 edge=site==2?vec3(.93,.418,.196):vec3(.125,.62,.974);
    if(r>1.)return field+edge*(.49*exp(-145.*(r-1.))+.093*exp(-12.*(r-1.)));
    float z=sqrt(max(0.,1.-r*r));
    vec3 local=vec3(p.x,-p.y,z);
    vec3 n=basis*local;
    vec2 st=sphereUV(n);
    float dt=survey-passTime(st);
    if(layer==5&&dt<0.){
        float wire=hair(st*vec2(20.,10.));
        vec3 dark=vec3(.016,.058,.10)+vec3(.013,.056,.097)*z+wire*vec3(.056,.106,.139);
        if(survey>0.)dark+=vec3(.07,.51,.452)*exp(390.*dt);
        return dark+edge*.44*pow(1.-z,3.3);
    }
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
    if(layer==5)rgb+=vec3(.22,.95,.84)*exp(-dt*350.)+vec3(.08,.27,.23)*exp(-dt*68.);
    float grid=hair(st*vec2(24.,12.)*exp2(floor(max(0.,log2(scale/450.)))));
    float light=dot(local,normalize(vec3(-.49,.46,.82)));
    return rgb*(.57+.47*max(0.,light))+.117*grid+edge*.38*pow(1.-z,3.3);
}
vec3 streets(vec2 p){
    float localScale=layer==0?localBlend.y:scale;
    vec2 delta=(p-centre)/localScale+viewOrigin;
    float x=delta.x,z=delta.y;
    vec3 col;
    if(site==0){
        vec2 ij=(delta*.25+128.5)/257.;
        vec4 t=texture(elevation,ij);
        float v=clamp(dot(normalize(t.yzw),normalize(vec3(-.63,.62,-.47))),-.36,1.);
        float h=t.x;
        float land=smoothstep(-2.38,-1.79,h);
        vec3 water=mix(vec3(.023,.072,.124),vec3(.067,.284,.338),smoothstep(-21.,-1.,h));
        water+=vec3(.017,.038,.054)*fb(delta*.004);
        vec3 soil=mix(vec3(.134,.315,.276),vec3(.386,.387,.281),biome.y);
        soil=mix(soil,vec3(.363,.367,.331),smoothstep(.1,.72,1.-t.z));
        soil=mix(soil,vec3(.572,.718,.812),smoothstep(biome.x-13.,biome.x+38.,h));
        float contour=hair(vec2((h+.05)/7.5,.5));
        soil*=.65+.6*v;
        soil+=.119*contour;
        col=mix(water,soil,land)+vec3(.064,.228,.243)*exp(-abs(h+2.)*.9);
        x+=walkOrigin.x;
        z+=walkOrigin.y;
        vec2 absolute=vec2(x,z);
        float k=max(0.,abs(z)-385.);
        float highway=14.+smoothstep(0.,260.,k)*(63.*sin(k*.00311)+21.*sin(k*.0074));
        float d=abs(x-highway);
        float laneD=1.-smoothstep(4.22,5.48,d);
        col=mix(col,vec3(.343,.486,.53),laneD*(1.-smoothstep(15200.,15400.,abs(z))));
        col+=.14*exp(-2.*abs(d-4.4))*step(abs(z),15300.);
        if(abs(x)<403.&&abs(z)<310.){
        delta=absolute;
        float edges=max(abs(z+10.)-100.,abs(x-59.5)-66.5);
        col=mix(col,vec3(.119,.184,.198),1.-smoothstep(-.43,.43,edges));
        col+=vec3(.211,.408,.443)*exp(-abs(edges)*1.75);
        vec2 r=abs(delta-vec2(64.,-10.));
        float lane=max((1.-smoothstep(4.7,5.,abs(r.x-50.)))*step(r.y,90.),
                       (1.-smoothstep(4.7,5.,abs(r.y-90.)))*step(r.x,52.));
        col=mix(col,vec3(.259,.396,.414),lane);
        vec2 blocks=mod(delta-vec2(35.,-77.)+vec2(14.5,21.5),vec2(29.,43.))-vec2(14.5,21.5);
        if(r.x<42. && r.y<85.){
            float roof=bar(blocks*localScale,vec2(10.,15.)*localScale);
            col=mix(col,vec3(.066,.092,.116),bar((blocks-vec2(1.,1.7))*localScale,vec2(10.,15.)*localScale));
            col=mix(col,vec3(.277,.377,.382)+.075*fb(floor(delta/29.)*.01),roof);
            col+=.086*bar((blocks+vec2(0.,14.))*localScale,vec2(9.5,.64)*localScale);
        }
        if(x<6.&&x>-6.&&r.y<96.)col+=vec3(.13,.14,.136);
        float rails=bar((delta-vec2(-97.,-81.))*localScale,vec2(103.,3.)*localScale);
        col=mix(col,vec3(.576,.608,.592),rails);
        if(abs(z+81.)<.62&&x<6.)col*=.42;
        col+=.148*bar((delta-vec2(0.,-32.))*localScale,vec2(6.,6.)*localScale);
        }
        delta=(p-centre)/localScale+viewOrigin+mod(walkOrigin,50.);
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
    col+=.091*hair(delta/(localScale>4.?10.:50.));
    col+=.028*hair(delta/(localScale>4.?2.:10.));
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
    if(layer==6||layer==9){
        if(layer==9&&(p.y<72.||p.y>screen.y-106.)){pixel=vec4(base,1.);return;}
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
        base=globeLayer(delta/scale,base);
        if(layer==0&&localBlend.x>0.){
            float f=smoothstep(.06,.96,localBlend.x*1.31-length(delta)/screen.y*.29);
            base=mix(base,streets(p),f);
        }
    }else{
        vec3 ray=normalize(vec3(delta.x,-delta.y,-screen.y*.9));
        float mist=fb(ray.xy*.41+.05*fb(ray.xy*.47));
        base+=vec3(.032,.053,.086)*mist*mist;
        if(layer!=3)base+=textureLod(skyA,sphereUV(ray),0.).rgb*(layer==2?.69:.47);
        if(layer==2){
            vec3 dir=normalize(basis*ray);
            vec2 coord=sphereUV(dir);
            float dust=fb(coord*.58+.2*fb(coord*.93));
            float cloud=.54*dust+.28*fb(coord*2.1)+.18*fb(coord*4.3);
            float haze=exp(-4.*abs(.95*dir.y+.47*dir.x+.24*dust));
            base+=mix(vec3(.024,.029,.065),vec3(.11,.205,.27),cloud)*haze*cloud;
            base+=textureLod(skyA,coord,0.).rgb*.59;
        }
        if(layer==8){
            vec2 dis=delta/scale;
            float limb=length(dis)-1.;
            vec3 hue=selected==13?vec3(.33,.36,.42):site==2?vec3(.95,.42,.18):vec3(.07,.45,.94);
            base*=.72;
            base+=hue*(.34*exp(-101.*abs(limb))+.119*exp(-12.*abs(limb))+.042*exp(-2.*abs(limb)));
            if(limb<=0.)base=stellarItem(selected,dis,base,true,scale);
        }else if(layer==4){
            base=stellarItem(selected,delta/scale,base,true,scale);
        }else if(layer==2){
            for(int j=0;j<bodyCount;j++){
                int id=systemId==0?j:systemId==1?9+j:systemId==3?(j==0?3:13):11+j;
                vec2 a=(p-place[j].xy)/place[j].z;
                if(id==0||id==11){
                    float v=length(a);
                    base+=vec3(1.,.51,.173)*(.28*exp(-v*.74)+.23*exp(-abs(a.y)*13.-abs(a.x)*.36));
                    base+=vec3(.81,.817,.97)*.089*exp(-abs(a.y)*36.-abs(a.x)*.093);
                }
                if(dot(a,a)>(j==0?28.:id==6?6.:1.03))continue;
                base=stellarItem(id,a,base,false,place[j].z);
            }
        }
    }
    base*=1.-.18*smoothstep(.6,1.5,length(delta)/(screen.y*.68));
    pixel=vec4(base,1.);
}
