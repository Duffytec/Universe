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
// Differential rotation in the Kerr coordinate time. Use overlapping
// intervals to keep the turbulent pattern continuous at the time wrap.
float stream(float r,float phi,float speed,float detail){
    vec2 p=vec2(r,(phi-speed)/6.283185307);
    float knots=fb(p*vec2(.093,1.));
    float stripes=fb(p*vec2(.347,1.)+vec2(.043*knots,.012*knots));
    float curl=fb(p*vec2(1.259,2.)+vec2(.091*stripes,.017*knots));
    float lace=fb(p*vec2(3.24,4.)+vec2(.127*stripes,.009*curl));
    return .512*knots+.36*stripes+.18*curl-.024+detail*(.32*lace-.16);
}
uniform sampler2DArray bending;
uniform vec3 diskMetric; // (a, prograde ISCO in M, period scale)
uniform vec3 seaFrame,seaAim;
vec3 disk(float r,vec2 node,float angularMomentum,float detail,float localShift) {
    float az=atan(-node.y,node.x);
    float root=sqrt(r),omega=1./(r*root+diskMetric.x);
    float theta=diskMetric.z*omega;
    float a=stream(r,az,(diskPhase-.5)*theta,detail);
    float b=stream(r,az,(fract(diskPhase+.5)-.5)*theta,detail);
    float density=mix(a,b,smoothstep(.22,.48,abs(diskPhase-.5)));
    // Approximate tilted gas by prograde circular emitters at this
    // radius. Shift is the observed energy divided by the emitted one.
    float j=diskMetric.x/(r*root);
    float clock=sqrt(max(0.,1.-3./r+2.*j))/(1.+j);
    float g=localShift*clock/max(.12,1.-omega*angularMomentum);
    float flow=mix(.54,density,.79);
    float fade=max(.0,1.-sqrt(diskMetric.y/r));
    float flux=pow(4.91/r,2.63)*pow(g,2.51)*(.37+2.33*flow)*min(1.13,fade*5.);
    float T=smoothstep(.19,1.12,flux+.191*(flow-.5));
    vec3 warm=mix(vec3(1.,.265,.082),vec3(1.,.685,.392),T);
    warm=mix(warm,vec3(1.,.982,.909),smoothstep(.87,2.33,flux));
    float heat=1.-exp(-max(0.,flux)*1.95);
    return warm*heat*(.559+.819*flow)+vec3(1.,.715,.351)*(.116*heat);
}
vec3 pathColour(vec3 local,vec3 beta,vec3 metric,vec3 radial,vec3 up,vec3 east,vec3 pole, bool fixedSite) {
    // Undo the boost from the co-rotating pilot frame into a ZAMO.
    float gamma=inversesqrt(1.-dot(beta,beta));
    float mu=dot(local,beta);
    float boost=1./(gamma*(1.-mu));
    vec3 d=normalize(local+beta*(mu*gamma*gamma/(gamma+1.)-gamma));
    vec3 north=cross(radial,east);
    vec2 tangent=vec2(dot(d,north),dot(d,east));
    float theta=atan(length(tangent),-dot(d,radial));
    float row=atan(tangent.y,tangent.x+1.e-10)*(.5/PI);
    float edge=textureLod(bending,vec3(0.,row,0.),0.).w;
    float dist=theta-edge;
    float x=.25+(dist<0.?-.25*sqrt(-dist/edge):.75*sqrt(dist/(PI-edge)));
    float halfPixel=.5/float(textureSize(bending,0).x);
    x=dist<0.?min(x,.25-halfPixel):max(x,.25+halfPixel);
    x=max(x,3.*halfPixel);
    vec4 nodes=textureLod(bending,vec3(x,row,1.),0.);
    vec4 skyPath=textureLod(bending,vec3(x,row,0.),0.);
    vec3 color=vec3(.0007,.001,.0027);
    float ell=-metric.z*tangent.y;
    float E=metric.x+metric.y*ell;
    float momentum=ell/E;
    float shift=boost/E;
    if(dist>0.){
        vec3 v=skyPath.xyz;
        vec3 src=normalize(v+vec3(1.e-9));
        if(fixedSite)
            color=seaBackground(-hole*src.x+up*src.y-pole*src.z);
        else {
            vec3 direction=vec3(-east.z,0.,east.x)*src.x+vec3(0.,src.y,0.)-east*src.z;
            color=stars(direction,1);
        }
        color*=pow(shift,.72)*mix(vec3(1.,.594,.38),vec3(1.),smoothstep(.19,.97,shift))*
            mix(vec3(1.),vec3(.66,.815,1.),smoothstep(1.,2.32,shift));
    }
    float outer=11.23;
    float haze=0.,foreground=0.;
    float inner=diskMetric.y+.41;
    ivec2 grid=textureSize(bending,0).xy;
    ivec2 cell=min(ivec2(vec2(x,fract(row))*vec2(grid)),grid-1);
    vec4 nearest=texelFetch(bending,ivec3(cell,1),0);
    for(int k=1;k>=0;--k) {
        float weight=clamp(skyPath.w-float(k),0.,1.);
        if(weight<.001) continue;
        vec2 node=(k>0?nodes.zw:nodes.xy)/weight;
        float u=length(node);
        if (u>.073 && u<1./(inner-.51)) {
            // Disk nodes on opposite sides of a caustic may be an
            // entire revolution apart. Never filter across that gap.
            vec2 exact=k>0?nearest.zw:nearest.xy;
            if(dot(node-exact,node-exact)>.0009){
                node=exact;
                u=length(node);
                if(u<=.073 || u>=1./(inner-.51)) continue;
            }
            float r=1./u;
            float opacity=weight*smoothstep(inner,inner+.51,r)*(1.-smoothstep(9.28,outer,r));
            if(k==0) foreground=opacity;
            haze+=weight*exp2(-max(0.,max(inner+.51-r,r-9.9))*2.7)*(k==0?.039:.056);
            if(opacity>0.) {
                vec3 radiance=disk(r,node,momentum,k==0?1.:.21,shift);
                color=mix(color,radiance,opacity*.96);
            }
        }
    }
    float rim=.86*exp(-abs(dist)*521.)+.151*exp(-abs(dist)*62.);
    float glow=exp(-abs(dot(d,up))*14.)*smoothstep(.58,1.3,theta/edge)*.106;
    color+=vec3(1.,.573,.226)*(rim*(1.-foreground*.96)+haze+glow);
    vec3 hot=max(vec3(0.),color-.71);
    return min(color,vec3(.71))+.287*(1.-exp(-3.48*hot));
}
vec3 lensModel(vec3 d,vec3 axis) {
    // A surface camera and the chart's sample see the same orbit at
    // 12 M. Align the apparent shadow with the planet's local meridian.
    vec3 E=normalize(cross(hole,axis)+vec3(1.e-8));
    vec3 N=cross(E,hole);
    vec3 f=vec3(seaAim.x,0.,seaAim.y);
    vec3 local=f*dot(d,hole)+vec3(-f.z,0.,f.x)*dot(d,E)+vec3(0.,dot(d,N),0.);
    return pathColour(local,vec3(0.,0.,-seaAim.z),seaFrame,vec3(1.,0.,0.),N,vec3(0.,0.,-1.),E,true);
}
vec3 lens(vec3 d){return lensModel(d,normalize(vec3(.095,1.,-.53)));}
#ifdef SKY_CRUISE
uniform vec3 circular,orbitView;
vec3 travellingLens(vec3 local) {
    vec3 radial=-hole;
    vec3 east=dot(radial.xz,radial.xz)<1.e-15?vec3(0.,0.,-1.):normalize(vec3(radial.z,0.,-radial.x));
    return pathColour(local,circular,orbitView,radial,vec3(0.,1.,0.),east,east,false);
}
#endif
