vec3 stars(vec3 d,int side){
    vec2 q=sphereUV(d);
    vec3 s=side==0?textureLod(skyA,q,0.).rgb:side==2?textureLod(skyC,q,0.).rgb:textureLod(skyB,q,0.).rgb;
    vec3 n=normalize(vec3(.32,.76,.57));
    // Cartesian projections keep the dust continuous across the longitude seam.
    vec3 u=vec3(dot(d,vec3(.89,-.47,.08)),dot(d,n),dot(d,vec3(-.37,-.48,.81)));
    float warp=fb(u.zx*.52);
    float nebula=.58*fb(u.xy*vec2(.37,.54)+warp*.069)+.42*fb(u.zy*vec2(.32,.47)+warp*.033);
    float band=exp(-pow(abs(u.y+nebula*.075)*3.9,1.33));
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
vec3 lensModel(vec3 d,vec3 axis){
    float forwardDot=dot(d,hole);
    float alpha=acos(clamp(forwardDot,-1.,1.));
    vec3 t=normalize(d-hole*forwardDot+vec3(1.e-8));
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
vec3 lens(vec3 d){return lensModel(d,normalize(vec3(.095,1.,-.53)));}
