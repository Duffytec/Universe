#version 330 core
in vec2 uv;
out vec4 pixel;
uniform mat3 camera;
uniform vec2 fov;
uniform vec3 eye,sun,hole,mouth,planet;
uniform float time,rad,throat,alt;
uniform int world,space,quality,other;
uniform sampler2D noiseMap,skyA,skyB,skyC,coast,bending,mirrorMap;
const float PI=3.14159265;
float saturate(float v){return clamp(v,0.,1.);}
vec2 sphereUV(vec3 d){return vec2(atan(d.z,d.x)*(.5/PI)+.5,asin(clamp(d.y,-1.,1.))/PI+.5);}
float fb(vec2 p){return textureLod(noiseMap,p,0.).g;}
vec3 stars(vec3 d,int side){
    vec2 q=sphereUV(d);
    vec3 s=side==0?textureLod(skyA,q,0.).rgb:side==2?textureLod(skyC,q,0.).rgb:textureLod(skyB,q,0.).rgb;
    vec3 n=normalize(vec3(.32,.76,.57));
    vec2 cell=vec2(atan(dot(d,vec3(.9,0,-.5)),dot(d,vec3(-.26,.68,-.65)))/PI,dot(d,n));
    float nebula=fb(cell*.51+fb(cell*.9)*.052);
    float band=exp(-pow(abs(cell.y+nebula*.075)*3.9,1.33));
    vec3 dust=mix(vec3(.103,.15,.245),vec3(.29,.186,.124),smoothstep(.45,.75,nebula));
    return vec3(.014,.027,.059)+s+band*dust*pow(max(.0,nebula*1.53),2.6);
}
vec3 disk(float r,vec3 p,vec3 tangent,vec3 axis){
    float az=atan(p.z,p.x);
    // Two phase-shifted patterns crossfade to keep shear bounded at long play times.
    float phase=fract(time/48.);
    float omega=.74*pow(6./r,1.5);
    float speed=(phase-.5)*48.*omega;
    vec2 uv1=vec2(r*.49,(az-speed)/6.283);
    float turbulence=fb(uv1*vec2(.29,1.)+vec2(.03*fb(uv1),.0));
    float wisps=fb(uv1*vec2(1.23,2.)+vec2(turbulence*.05,.0));
    vec2 uv2=vec2(uv1.x,(az-(fract(phase+.5)-.5)*48.*omega)/6.283);
    float blend=smoothstep(.22,.48,abs(phase-.5));
    turbulence=mix(turbulence,fb(uv2*vec2(.29,1.)+vec2(.03*fb(uv2),.0)),blend);
    wisps=mix(wisps,fb(uv2*vec2(1.23,2.)+vec2(turbulence*.05,.0)),blend);
    float ripples=sin(r*39.+turbulence*15.+2.*az-time*1.2);
    float striation=.35+.69*turbulence+.48*wisps+.093*ripples+.10*sin(r*91.+turbulence*9.);
    float approach=dot(normalize(cross(axis,p)),tangent);
    float beaming=1./(1.+.35*approach);
    float temp=pow(6./r,2.38)*beaming;
    vec3 tint=mix(vec3(.97,.226,.046),vec3(1.,.81,.5),saturate(temp*1.16));
    tint=mix(tint,vec3(1.,.976,.945),smoothstep(.81,1.36,temp));
    return tint*(.42+temp)*striation*beaming;
}
// Each column of the optical LUT is a ray in its own orbital plane.
// Rows 0..511 hold GM/(rc²) along that ray; row 512 holds its escape angle.
vec3 lens(vec3 d){
    float forwardDot=dot(d,hole);
    float alpha=acos(clamp(forwardDot,-1.,1.));
    vec3 t=normalize(d-hole*forwardDot+vec3(1.e-8));
    vec3 axis=normalize(vec3(.095,1.,-.53));
    vec3 radial=-hole;
    float x=alpha/PI;
    float exitAngle=textureLod(bending,vec2(x,512.5/513.),0.).r;
    vec3 result=vec3(.001,.002,.005);
    if(exitAngle>0.)result=stars(radial*cos(exitAngle)+t*sin(exitAngle),1);
    float foreground=0.;
    float angle=mod(atan(-dot(radial,axis),dot(t,axis)),PI);
    for(int i=1;i>=0;i--){
        float phi=angle+float(i)*PI;
        float u=textureLod(bending,vec2(x,(phi*(511./(2.*PI))+.5)/513.),0.).r;
        if(u>.087 && u<.167){
            float r=1./u;
            vec3 p=radial*cos(phi)+t*sin(phi);
            float opacity=smoothstep(6.,6.24,r)*(1.-smoothstep(9.6,11.48,r));
            if(i==0)foreground=opacity;
            vec3 radiance=disk(r,p,t,axis);
            result=mix(result,radiance,opacity*.95);
        }
    }
    float edge=abs(alpha-.40638);
    float rim=.9*exp(-edge*665.)+.174*exp(-edge*56.);
    float bleed=exp(-abs(dot(axis,d)) * 10.) * smoothstep(.25,.46,alpha)*.24;
    result+=vec3(1.,.609,.277)*(rim*(1.-foreground*.88)+bleed);
    return result;
}
vec3 solar(vec3 d){
    float a=max(0.,dot(d,normalize(vec3(-.52,.55,.39))));
    return stars(d,0)+vec3(1.,.83,.58)*(.045*pow(a,6.)+.21*pow(a,270.)+smoothstep(.99987,.99996,a));
}
vec3 redSky(vec3 d){
    float a=max(.0,dot(normalize(vec3(.21,.14,1.)),d));
    float mu=length(d-normalize(vec3(.21,.14,1.)));
    vec3 tint=vec3(.99,.295,.09);
    vec3 sky=stars(d,2)*.76+vec3(.092,.053,.083);
    sky+=tint*(.13*pow(a,4.)+.34*pow(a,77.)+.74*pow(a,680.));
    sky+=vec3(1.,.68,.35)*(1.-smoothstep(.014,.016,mu));
    return sky;
}
vec3 cosmos(vec3 d,int side){return side==1?lens(d):side==2?redSky(d):solar(d);}
vec3 globe(vec3 d,vec3 p,int side,vec3 ro){
    vec3 rel=p-ro;
    float t=dot(rel,d);
    float b=length(rel-t*d);
    vec3 ld=side==1?hole:side==2?normalize(vec3(.21,.14,1.)):normalize(vec3(-.52,.55,.39));
    vec3 haze=side==2?vec3(.825,.328,.142):side==1?vec3(.55,.261,.097):vec3(.154,.53,.95);
    if(t<=0. || b>rad){
        vec3 bg=cosmos(d,side);
        if(t>0.)bg+=haze*exp(-max(b-rad,0.)*.35)*.42*smoothstep(0.,45.,t);
        return bg;
    }
    vec3 n=(d*(t-sqrt(max(0.,rad*rad-b*b)))-rel)/rad;
    vec3 loc=vec3(n.y*.857167+n.z*.515038,n.y*.515038-n.z*.857167,n.x);
    vec2 q=sphereUV(loc);
    q+=vec2(.338889,0.);
    vec2 warp=textureLod(noiseMap,q*1.4,0.).rg;
    float a=fb(q*1.09+.039*warp)*.68+.2*fb(q*3.1)+.12*fb(q*9.4);
    vec2 wind=q*vec2(3.,5.)+vec2(time*.00043,0.)+warp*.044;
    float cloud=.7*fb(wind)+.2*fb(wind*3.7)+.1*fb(wind*11.);
    float l=max(dot(n,ld),0.);
    vec3 ocean=side==1?vec3(.034,.081,.122):vec3(.048,.205,.363);
    vec3 land=mix(vec3(.179,.336,.212),vec3(.617,.52,.353),smoothstep(.46,.65,a));
    if(side!=0)land=vec3(.32,.205,.16)*a;
    vec3 rgb=mix(ocean,land,smoothstep(.475,.496,a));
    if(side==0){
        float dry=pow(max(0.,1.-abs(abs(loc.y)-.39)*3.8),1.4);
        float mask=textureLod(coast,q,0.).r;
        vec3 earth=mix(vec3(.113,.234,.104),vec3(.672,.542,.327),saturate(dry*.8+a-.34));
        earth*=.69+.62*fb(q*11.);
        rgb=mix(ocean*(.74+.26*a),earth,mask);
        rgb=mix(rgb,vec3(.857,.91,.974),smoothstep(.879,.996,abs(loc.y)+.088*a));
    }else rgb=mix(rgb,vec3(.887,.91,.94),smoothstep(.57,.67,a+abs(loc.y)*.09));
    rgb=mix(rgb,vec3(.93),smoothstep(.49,.652,cloud)*(side==0?.88:.4));
    if(side==2)rgb=mix(vec3(.365,.174,.139),vec3(.98,.58,.29),a)*(.69+fb(q*12.)*.56);
    rgb*=.21+min(1.,l*1.52);
    rgb+=haze*pow(saturate(b/rad),48.)*(.22+.54*l);
    rgb+=vec3(.87,.67,.5)*pow(max(0.,dot(reflect(d,n),ld)),87.)*.4;
    return rgb;
}
// Complete elliptic integral K by four arithmetic-geometric means.
float elliptic(float k){
    float a=1.,b=sqrt(max(1.e-6,1.-k*k));
    for(int j=0;j<4;j++){float c=sqrt(a*b);a=.5*(a+b);b=c;}
    return PI*.5/a;
}
vec3 flight(vec3 ray,vec3 ro){
    vec3 a=mouth-ro;
    float separation=length(a);
    vec3 axis=a/separation;
    float co=dot(ray,axis);
    float b=length(ray-axis*co)*separation/throat;
    vec3 body=planet-ro;
    float along=dot(body,ray),gap=rad*rad-dot(body,body)+along*along;
    if(along>0. && gap>0. && along-sqrt(gap)<separation*co-throat)
        return globe(ray,planet,world,ro);
    if(co<=0. || b>5.)return globe(ray,planet,world,ro);
    vec3 t=normalize(ray-axis*co+vec3(1.e-8));
    float alpha=acos(clamp(co,-1.,1.));
    vec3 c;
    if(b<1.){
        // Transport the horizontal basis to the opposed mouth. Blend to the
        // actual exit camera in the last throat radius to avoid a mirrored cut.
        float farWeight=smoothstep(1.,1.85,separation/throat);
        float theta=mix(alpha,2.*b*elliptic(b)-alpha,farWeight);
        vec3 side=normalize(cross(axis,abs(axis.y)<.995?vec3(0,1,0):vec3(0,0,1)));
        vec3 transported=t-2.*dot(t,side)*side;
        vec3 exitRay=transported*sin(theta)-axis*cos(theta);
        c=globe(exitRay,planet,other,mouth-axis*(throat+.2));
    }else{
        float theta=alpha-(2.*elliptic(1./b)-PI)*(1.-smoothstep(2.,5.,b));
        c=globe(axis*cos(theta)+t*sin(theta),planet,world,ro);
    }
    float ring=abs(b-1.);
    c+=vec3(.61,.84,1.)*(.16*exp(-ring*26.)+.86*exp(-ring*265.));
    return c;
}
vec3 daylight(vec3 d){
    float up=saturate(d.y);
    float mu=clamp(dot(sun,d),0.,1.);
    vec3 zenith=vec3(.115,.389,.671);
    vec3 horizon=vec3(.829,.897,.913);
    vec3 sky=mix(horizon,zenith,pow(up,.43));
    sky+=vec3(1.,.73,.47)*(.38*pow(mu,9.)+.48*pow(mu,79.));
    if(up>.008){
        vec2 q=d.xz/(up+.031)*.086+vec2(time*.00086,.037);
        float w=fb(q*.56+vec2(.0,time*.00033));
        float v=fb(q+w*.12);
        float m=.74*v+.26*fb(q*2.51+.025*w);
        float cover=smoothstep(.469,.65,m)*smoothstep(.008,.085,up);
        float shade=fb(q+w*.12+sun.xz*.008);
        float rim=saturate((v-shade)*4.);
        vec3 cloud=mix(vec3(.63,.72,.813),vec3(1.,.993,.936),saturate(.48+rim-m*.31+mu*.4));
        sky=mix(sky,cloud,cover*.84);
        sky+=.18*vec3(1.,.88,.71)*rim*cover;
    }
    sky+=vec3(1.,.85,.63)*(.85*pow(mu,1250.)+1.5*smoothstep(.99982,.999953,mu));
    return sky;
}
vec3 air(vec3 d){
    if(world==0)return daylight(d);
    if(world==2){
        vec3 c=redSky(d);
        float dust=.4*exp(-max(0.,d.y)*8.);
        return c+vec3(1.,.52,.292)*dust*(1.+fb(d.xz/(.08+abs(d.y))*.081+time*.0005));
    }
    vec3 dusk=lens(d);
    return mix(dusk,vec3(.435,.31,.249),.29*exp(-max(d.y,0.)*13.));
}
vec3 water(vec3 d){
    float t=(-2.-eye.y)/min(-.0001,d.y);
    vec2 p=(eye+d*t).xz;
    // Refine the planar hit with two travelling gravity waves, then add
    // shorter filtered ripples. Avoid long shallow-ray corrections at the horizon.
    float phase1=dot(p,vec2(.64,.32))-2.65*time;
    float phase2=dot(p,vec2(-.43,1.43))-3.82*time;
    float elevation=.073*sin(phase1)+.043*sin(phase2);
    p+=d.xz*elevation/min(-.085,d.y);
    vec2 wind=time*vec2(.034,.016);
    float falloff=1.-smoothstep(21.,420.,t);
    vec2 sw=texture(noiseMap,p*.014+wind*.21).ba-.5;
    sw+=.56*(texture(noiseMap,p*.058-wind*.66).ba-.5);
    if(quality>0)sw+=.26*falloff*(texture(noiseMap,p*.146+wind*1.2).ba-.5);
    sw+=vec2(.103*sin(p.x*1.35+p.y*.77+time*1.18),.148*sin(p.y*2.32+p.x*.6+time*1.63));
    sw*=.24*(.36+.64*falloff);
    sw-=(.073*cos(phase1)*vec2(.64,.32)+.043*cos(phase2)*vec2(-.43,1.43))*(.45+.55*falloff);
    vec3 n=normalize(vec3(sw.x,1.,sw.y));
    vec3 reflected=reflect(d,n);
    reflected.y=abs(reflected.y);
    vec3 sky=air(reflected);
    if(quality>0){
        vec4 above=texture(mirrorMap,clamp(uv+sw*vec2(.09,.34),.001,.999));
        sky=sky*(1.-above.a)+above.rgb;
    }
    vec3 deep=world==0?vec3(.016,.261,.30):vec3(.013,.057,.092);
    float f=.105+.875*pow(1.-saturate(-dot(d,n)),world==1?1.7:3.6);
    vec3 waterColor=mix(deep*(1.+.31*sw.y),sky,f);
    float glint=pow(max(0.,dot(reflected,sun)),465.);
    waterColor+=vec3(1.,.832,.587)*glint*(world==0?.87:.17);
    if(world==0)waterColor+=vec3(.015,.083,.088)*falloff*fb(p*.044+wind);
    float edge=world==0?abs(p.x+7.):max(abs(p.x)-8.,abs(p.y)-22.);
    if(edge<1.43 && t<90.){
        float foam=smoothstep(.52,.77,fb(p*.16+wind)+elevation)*exp(-max(.0,edge)*2.8);
        waterColor+=foam*(world==0?vec3(.58,.66,.69):vec3(.24,.18,.11));
    }
    return mix(waterColor,world==0?vec3(.80,.87,.89):vec3(.246,.238,.27),smoothstep(550.,2800.,t));
}
void main(){
    vec3 ray=normalize(camera*vec3((uv*2.-1.)*fov,1.));
    vec3 c;
    if(space!=0)c=flight(ray,eye);
    else{
        c=world!=2 && ray.y<0.?water(ray):air(ray);
        if(alt>.001)c=mix(c,flight(ray,vec3(0,alt*6.,0)),alt);
    }
    pixel=vec4(c,1.);
}
