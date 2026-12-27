vec3 stars(vec3 d,int side){
    vec2 q=sphereUV(d);
    vec3 s=side==0?textureLod(skyA,q,0.).rgb:side==2?textureLod(skyC,q,0.).rgb:textureLod(skyB,q,0.).rgb;
    // The diffuse Gaia + galaxy field is already in these three maps.
    return s+vec3(.0052,.0095,.0197);
}
uniform float diskPhase; // (coordinate seconds / 65536) modulo one
// Differential rotation in Schwarzschild coordinate time. Use overlapping
// intervals to keep the turbulent pattern continuous at the time wrap.
float stream(float r,float phi,float speed,float detail){
    vec2 p=vec2(r,(phi-speed)/6.283185307);
    float knots=fb(p*vec2(.093,1.));
    float stripes=fb(p*vec2(.347,1.)+vec2(.043*knots,.012*knots));
    float curl=fb(p*vec2(1.259,2.)+vec2(.091*stripes,.017*knots));
    float lace=fb(p*vec2(3.24,4.)+vec2(.127*stripes,.009*curl));
    return .512*knots+.36*stripes+.18*curl-.024+detail*(.32*lace-.16);
}
vec3 disk(float r,vec3 p,vec3 axis,float angularMomentum,float detail){
    vec3 east=normalize(cross(axis,abs(axis.y)<.98?vec3(0,1,0):vec3(1,0,0)));
    float az=atan(dot(p,cross(axis,east)),dot(p,east));
    float omega=inversesqrt(r*r*r);
    float theta=(65536./492.54909476)*omega;
    float a=stream(r,az,(diskPhase-.5)*theta,detail);
    float b=stream(r,az,(fract(diskPhase+.5)-.5)*theta,detail);
    float density=mix(a,b,smoothstep(.22,.48,abs(diskPhase-.5)));
    // Ratio of photon energies at the circular emitter and a stationary
    // observer at 12 M. Leave the final colour in the display's range.
    float g=sqrt((1.-3./r)*1.2)/max(.32,1.-omega*angularMomentum);
    float flow=mix(.54,density,.79);
    float flux=pow(6./r,2.48)*pow(g,2.29)*(.44+2.17*flow);
    float T=smoothstep(.20,1.17,flux+.147*(flow-.5));
    vec3 warm=mix(vec3(1.,.354,.138),vec3(1.,.737,.466),T);
    warm=mix(warm,vec3(1.,.974,.873),smoothstep(.91,2.23,flux));
    float corona=exp(-abs(r-6.21)*4.84);
    float heat=1.-exp(-max(0.,flux)*1.87);
    return warm*heat*(.592+.762*flow)+vec3(1.,.719,.383)*(.195*corona+.087*heat);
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
    float impact=sqrt(max(0.,1.-forwardDot*forwardDot))*(12./sqrt(5./6.));
    float angularMomentum=impact*dot(cross(t,radial),axis);
    vec3 halo=vec3(0.);
    float angle=mod(atan(-dot(radial,axis),dot(t,axis)),PI);
    for(int i=1;i>=0;i--){
        float phi=angle+float(i)*PI;
        float u=textureLod(bending,vec2(x,(phi*(511./(2.*PI))+.5)/513.),0.).r;
        // Model stray light around the two distorted images locally.
        if(u>.074 && u<.201){
            float falloff=max(0.,abs(u-.126)-.036);
            halo+=vec3(1.,.524,.238)*exp2(-falloff*142.)*(i==0?.069:.091);
        }
        if(u>.087 && u<.167){
            float r=1./u;
            vec3 p=radial*cos(phi)+t*sin(phi);
            float opacity=smoothstep(6.,6.54,r)*(1.-smoothstep(9.26,11.48,r));
            if(i==0)foreground=opacity;
            vec3 radiance=disk(r,p,axis,angularMomentum,i==0?1.:.13);
            result=mix(result,radiance,opacity*.95);
        }
    }
    float edge=abs(alpha-.40638);
    float rim=.82*exp(-edge*569.)+.19*exp(-edge*64.);
    float bleed=exp(-abs(dot(axis,d)) * 10.) * smoothstep(.25,.46,alpha)*.16;
    result+=halo;
    result+=vec3(1.,.609,.277)*(rim*(1.-foreground*.88)+bleed);
    return result;
}
vec3 lens(vec3 d){return lensModel(d,normalize(vec3(.095,1.,-.53)));}
