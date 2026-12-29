vec3 stars(vec3 d,int side){
    vec2 q=sphereUV(d);
    vec3 s=side==0?textureLod(skyA,q,0.).rgb:side==2?textureLod(skyC,q,0.).rgb:textureLod(skyB,q,0.).rgb;
    // The diffuse Gaia + galaxy field is already in these three maps.
    return s+vec3(.0052,.0095,.0197);
}
#ifdef REMOTE_SKY
uniform mat3 remoteBasis;
vec3 seaBackground(vec3 ray){
    // Meter for the bright accretion disk, with a small blue contribution
    // from the local gravitational frequency shift of distant sources.
    vec3 field=stars(remoteBasis*ray,1);
    float source=smoothstep(.099,.428,max(field.b,max(field.r,field.g)));
    return field*vec3(.713,.839,1.)*(.42+.582*source);
}
#else
vec3 seaBackground(vec3 ray){return stars(ray,1);}
#endif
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
vec3 disk(float r,vec3 p,vec3 axis,float angularMomentum,float detail,float invLapse2){
    vec3 east=normalize(cross(axis,abs(axis.y)<.98?vec3(0,1,0):vec3(1,0,0)));
    float az=atan(dot(p,cross(axis,east)),dot(p,east));
    float omega=inversesqrt(r*r*r);
    float theta=(65536./492.54909476)*omega;
    float a=stream(r,az,(diskPhase-.5)*theta,detail);
    float b=stream(r,az,(fract(diskPhase+.5)-.5)*theta,detail);
    float density=mix(a,b,smoothstep(.22,.48,abs(diskPhase-.5)));
    // Ratio of photon energies at the circular emitter and a stationary
    // local stationary observer. The moving camera applies its own boost.
    float g=sqrt((1.-3./r)*invLapse2)/max(.32,1.-omega*angularMomentum);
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
    if(exitAngle>0.)result=seaBackground(radial*cos(exitAngle)+t*sin(exitAngle));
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
            vec3 radiance=disk(r,p,axis,angularMomentum,i==0?1.:.13,1.2);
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

#ifdef SKY_CRUISE
// Universal orbit atlas, with two independent half-width charts on either
// side of the separatrix. The first row is u at the radial turning point,
// the next 257 rows are phi(u), then 257 rows give u(phi / phi_max).
uniform vec3 circular,orbitView; // reference beta, (M/r, lapse, shadow angle)
float lookupRay(float x,float y){
    return textureLod(bending,vec2(x,(y+.5)/515.),0.).r;
}
vec3 travellingLens(vec3 local) {
    float b2=dot(circular,circular),gamma=inversesqrt(1.-b2);
    float mu=dot(local,circular);
    float shift=1./(gamma*(1.-mu));
    vec3 d=normalize(local+circular*(mu*gamma*gamma/(gamma+1.)-gamma));
    float cosine=clamp(dot(d,hole),-1.,1.);
    vec3 perp=d-hole*cosine;
    float sine=length(perp);
    vec3 tangent=perp/max(1.e-8,sine);
    float b=sine/(orbitView.x*orbitView.y);
    const float critical=5.19615242;
    bool turn=b>critical;
    float q=turn?critical/b:b/critical;
    float a=sqrt(q);
    float u=a/(a+sqrt(max(0.,1.-q)));
    float pos=clamp(u,.5/768.,1.-.5/768.);
    float x=turn?.5*pos:1.-.5*pos;
    float peak=lookupRay(x,0.);
    float stop=lookupRay(x,257.);
    float s=orbitView.x;
    // Use cos(alpha) close to tangency. Subtracting two almost equal
    // reciprocal radii causes a visible seam at perpendicular incidence.
    float diff=peak+s-2.*(peak*peak+s*peak+s*s);
    float root=turn?abs(cosine)*sqrt(peak*(1.-2.*peak)/max(1.e-9,diff)):
                    sqrt(max(0.,1.-s/peak));
    float start=lookupRay(x,1.+256.*(1.-min(1.,root)));
    bool incoming=cosine>0.;
    float deflection=incoming?2.*stop-start:start;
    vec3 radial=-hole;
    // The disk normal is fixed in the global chart, not attached to the camera.
    vec3 axis=normalize(vec3(.113,1.,-.218));
    float momentum=b*dot(cross(tangent,radial),axis);
    vec3 color=vec3(.001,.002,.005);
    if(turn||!incoming) {
        vec3 source=radial*cos(deflection)+tangent*sin(deflection);
        color=stars(source,1)*pow(1./orbitView.y,.63);
    }
    float foreground=0.;
    float node=mod(atan(-dot(radial,axis),dot(tangent,axis)),PI);
    vec3 halo=vec3(0.);
    for (int k=1;k>=0;--k) {
        float phi=node+float(k)*PI;
        float path=incoming?start+phi:start-phi;
        if(turn) path=min(path,2.*stop-path);
        if(path<=0.||path>=stop) continue;
        float h=lookupRay(x,258.+256.*path/stop);
        if(h>.074&&h<.201) {
            float fade=smoothstep(0.,.078,phi);
            float falloff=max(0.,abs(h-.126)-.036);
            halo+=vec3(1.,.55,.27)*exp2(-falloff*142.)*(k==0?.069:.091)*fade;
            if(h>.087&&h<.167) {
                float r=1./h;
                vec3 point=radial*cos(phi)+tangent*sin(phi);
                float opacity=fade*smoothstep(6.,6.54,r)*(1.-smoothstep(9.26,11.48,r));
                if(k==0)foreground=opacity;
                vec3 light=disk(r,point,axis,momentum,k==0?1.:.13,1./(orbitView.y*orbitView.y));
                color=mix(color,light,opacity*.95);
            }
        }
    }
    float alpha=atan(sine,cosine);
    float edge=abs(alpha-orbitView.z);
    float rim=.84*exp(-edge*612.)+.18*exp(-edge*68.);
    float glow=exp(-abs(dot(axis,d))*12.)*smoothstep(.65,1.18,alpha/orbitView.z)*.123;
    color+=halo+vec3(1.,.626,.274)*(rim*(1.-foreground*.88)+glow);
    return color*pow(shift,.86)*mix(vec3(1.,.673,.49),vec3(1.),smoothstep(.18,.99,shift))*
        mix(vec3(1.),vec3(.72,.89,1.),smoothstep(1.,2.7,shift));
}
#endif
