#version 330 core
in vec3 P,N,shadowPos;
flat in vec4 mat;
uniform sampler2DShadow shadow;
uniform sampler2D noiseMap;
uniform vec3 eye,sun;
uniform int pass,world;
out vec4 pixel;
float hash(vec2 s){
    vec3 p=fract(vec3(s.xyx)*vec3(.1031,.1030,.0973));
    p+=dot(p,p.yzx+33.33);
    return fract((p.x+p.y)*p.z);
}
float visibility(float cosine){
    float edge=max(abs(shadowPos.x-.5),abs(shadowPos.y-.5));
    if(edge>.498 || cosine<=0.)return 1.;
    vec3 q=shadowPos-vec3(0,0,.00021+.00055*(1.-cosine));
    float s=texture(shadow,q);
    if(pass==0){
        s=.25*(s+textureOffset(shadow,q,ivec2(1,0))+textureOffset(shadow,q,ivec2(0,1))+textureOffset(shadow,q,ivec2(1,1)));
    }
    return mix(s,1.,smoothstep(.415,.49,edge));
}
float edge(vec2 coord,float thickness){
    vec2 f=abs(fract(coord+.5)-.5)/max(fwidth(coord),vec2(.0001));
    return 1.-smoothstep(.0,thickness,min(f.x,f.y));
}
void main(){
    if(pass==3){
        float k=dot(normalize(N),normalize(vec3(-.18,.73,.55)));
        vec3 body=mat.rgb*(.34+.53*max(k,0.));
        float rim=pow(1.-abs(dot(normalize(P),normalize(N))),4.);
        body+=vec3(.29,.41,.52)*(rim*.46+.18*max(N.y,0.));
        pixel=vec4(mat.w==1.?mat.rgb:body,1);return;
    }

    vec3 E=eye;
    if(pass==1)E.y=-4.-E.y;
    vec3 ray=P-E;
    float dist=length(ray);
    ray/=dist;
    vec3 n=normalize(N),base=mat.rgb;
    vec3 ref=reflect(ray,n);
    int kind=int(mat.w+.5);
    float ndl=max(dot(n,sun),0.);
    float vis=visibility(ndl);
    float spec=.075,shine=46.;
    float fres=pow(max(.0,1.-abs(dot(n,ray))),4.);
    vec3 light=vec3(0);
    if(kind==3 && abs(n.y)<.8){
        vec2 q=vec2(abs(n.x)>.5?P.z:P.x,P.y);
        vec2 a=q/vec2(2.25,3.61);
        vec2 f=fract(a);
        float win=smoothstep(.07,.13,f.x)*(1.-smoothstep(.94,.99,f.x))*smoothstep(.18,.22,f.y)*(1.-smoothstep(.88,.94,f.y));
        win=mix(win,.64,smoothstep(170.,510.,dist));
        float key=hash(floor(a)+floor(abs(n.x)>.5?P.x:P.z)*.001);
        base*=.68+.42*key;
        base=mix(base*.72,base*vec3(.8,1.,1.14)+vec3(.238,.32,.384)*max(.0,ref.y+.25),win);
        light+=vec3(1.,.72,.34)*step(.906,key)*win*.66;
        light+=vec3(.16,.28,.324)*win*fres;
        spec=.6*win;shine=139.;
    }else if(kind==2){
        base*=.48;
        light+=vec3(.19,.32,.39)*(.24+fres+max(0.,ref.y)*.7);
        spec=.66;shine=95.;
    }else if(kind==4 || kind==5){
        vec2 st=abs(n.y)>.6?P.xz:vec2(P.x+P.z,P.y);
        vec2 noise=texture(noiseMap,st*.027).rg;
        base*=.883+.079*noise.r+.16*noise.g;
        if(kind==4 && dist<95.){
            vec2 coord=st/vec2(2.75,3.72);
            float fade=1.-smoothstep(41.,88.,dist);
            float seam=edge(coord,1.35);
            vec2 q=abs(fract(coord)-.5);
            float bolt=1.-smoothstep(.007,.013,length(q-vec2(.46)));
            base*=1.-(.42*seam+.64*bolt+.07*hash(floor(coord)))*fade;
            base+=.04*edge(coord-.007,1.)*fade;
            base*=1.-.17*exp(-abs(P.x+6.8)*2.);
            base*=1.-.16*exp(-abs(P.x-7.)*.93);
        }
        spec=kind==4?.14:.055;
        shine=18.;
    }else if(kind==12){
        vec2 uv=P.xz+P.y*.13;
        vec3 s=texture(noiseMap,uv*.092).rgb;
        float tint=texture(noiseMap,uv*.012).g;
        float ripple=.04*sin(P.y*24.+uv.x*5.+s.g*6.);
        base*=.45+.57*s.g+.31*s.r+.64*tint+ripple;
        spec=.025;
    }else if(kind==7 || kind==11){
        vec2 st=vec2(P.x+P.z,P.z*.3+P.y);
        vec2 detail=texture(noiseMap,st*.097).rg;
        if(kind==11){
            base*=.51+.69*detail.r+.32*detail.g;
            light+=vec3(.17,.149,.021)*pow(max(.0,dot(ray,sun)),4.)*detail.g;
        }else{
            base*=.53+.58*detail.g+.37*texture(noiseMap,st*.017).r;
            base*=.62+.38*smoothstep(-2.,.5,P.y+detail.g);
        }
        spec=.025;
    }else if(kind==8){
        base*=1.-edge(vec2(P.x+P.z,P.y)/vec2(.28,1.),1.4)*.48;
    }else if(kind==0){spec=.26;shine=67.;}
    vec3 key=world==0?vec3(1.,.874,.68):vec3(1.,.61,.32);
    vec3 ambient=world==2?vec3(.547,.351,.324):world==0?vec3(.47,.578,.69):vec3(.21,.291,.38);
    vec3 result=base*(ambient*(.71+.20*n.y)+key*(ndl*vis*.76+.066));
    result+=light+vis*key*spec*pow(max(0.,dot(sun,ref)),shine);
    if(kind==1)result=mat.rgb*1.21+.12;
    float h=max(0.,P.y);
    float fog=1.-exp(-dist*(world==0?.00365:.0024)*exp(-.0045*h));
    vec3 haze=world==2?vec3(.755,.39,.24):world==0?vec3(.738,.829,.865):vec3(.258,.304,.38);
    haze+=key*pow(max(0.,dot(ray,sun)),6.)*(world==0?.24:.13);
    result=mix(result,haze,fog);
    pixel=vec4(result,1.);
}
