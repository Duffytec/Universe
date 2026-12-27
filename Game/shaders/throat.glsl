// Optical ray transfer for an observer within a finite Ellis section.
// l/a and the four-vectors are dimensionless. All rotations are carried
// by the *physical* observer frame; a free yaw doesn't drag the sky along.
uniform mat3 throatFrame,throatTilt;
uniform vec4 tubeState; // l/a, camera arc x/r,y/r, transported torsion
uniform vec3 tubeDrift;
uniform vec4 saturnGate;
uniform vec4 hostDisc;
uniform vec3 hostLight;
vec3 surveyRay(vec3 d){
    return vec3(d.x,.917482*d.y-.397777*d.z,-.397777*d.y-.917482*d.z);
}
vec3 gateSky(vec3 d){
    vec3 sky=stars(surveyRay(d),0);
    vec3 axis=hostDisc.xyz;
    float mu=dot(d,axis), r=hostDisc.w;
    vec3 h=d-axis*mu;
    float s=length(h);
    if(mu>0.&&s<2.4*r){
        vec3 x=normalize(cross(axis,vec3(0.,1.,0.))), y=cross(x,axis);
        vec4 col=bodyDisc(6,vec2(dot(h,x),dot(h,y))/r,hostLight,x,y,axis,r*resolution.y*.5/fov.y);
        sky=mix(sky,col.rgb,col.a);
    }
    float a=length(d-hostLight);
    if(a<.2)sky+=vec3(1.,.851,.724)*(.026*exp(-13.*a)+.52*exp(-173.*a)+.00034/max(.000035,a));
    return sky;
}
vec3 beyond(vec3 d,int side,vec3 normal){
    if(side==0)return gateSky(d);
    return globe(d,planet,side,mouth+normal*(throat+.2));
}
// Local gravity lens in heliocentric space. The apparent disc is computed
// in double precision on the CPU before aberrating individual rays.
vec3 approachGate(vec3 d, out float temp) {
    vec3 axis=saturnGate.xyz;
    float co=dot(axis,d);
    if(co<0.||saturnGate.w<=0.)return deepFlight(d,temp);
    vec3 v=d-axis*co;
    float b=length(v)/saturnGate.w;
    if(b>5.)return deepFlight(d,temp);
    float a=acos(clamp(co,-1.,1.));
    vec3 t=normalize(v+vec3(1.e-10));
    float gap=abs(b-1.);
    vec3 col;
    temp=0.;
    if(b<1.){
        float k=smoothstep(1.,1.85,1./saturnGate.w);
        vec3 ex=normalize(cross(axis,abs(axis.y)<.995?vec3(0,1,0):vec3(1,0,0)));
        float angle=mix(a,2.*b*elliptic(b)-a,k);
        vec3 path=(t-2.*dot(ex,t)*ex)*sin(angle)-axis*cos(angle);
        col=beyond(path,other,-axis);
    }else{
        float theta=a-(2.*elliptic(1./b)-PI)*(1.-smoothstep(2.,5.,b));
        col=deepFlight(axis*cos(theta)+t*sin(theta),temp);
    }
    return col+vec3(.69,.844,.96)*(.081*exp(-gap*34.)+.42*exp(-gap*331.));
}
// Incomplete elliptic integral F(phi,k) via symmetric Carlson RF. The
// duplication steps converge even close to a ray's turning point. Reciprocal
// modulus keeps the three arguments positive for a grazing, returning ray.
float incomplete(float si,float k) {
    vec3 x=max(vec3(0.),vec3(1.-si*si,1.-k*k*si*si,1.));
    for(int i=0;i<4;++i){
        vec3 p=sqrt(x);
        float lam=dot(p,p.yzx);
        x=.25*(x+lam);
    }
    float m=max(1.e-8,(x.x+x.y+x.z)/3.);
    vec3 w=1.-x/m;
    float e=w.x*w.y-w.z*w.z;
    return si*(1.+e*(-.1+e/24.)+w.x*w.y*w.z/14.)*inversesqrt(m);
}
vec3 bridgeRay(vec3 l,bool farSide){
    vec3 d=throatTilt*l;
    if(farSide)d.xz=-d.xz;
    return throatFrame*d;
}
vec3 throatPass(vec3 ray,float s){
    vec3 view=transpose(throatFrame)*ray;
    float w=smoothstep(0.,.195,min(s,1.-s)),strength=sin(PI*s);
    // The finite chart is joined at its apparent (angular) aperture.
    // Blend the surface metric, not two pixels from different universes.
    float l=tubeState.x, r=mix(1.,sqrt(1.+l*l),w);
    float face=abs(view.z);
    float sine=length(view.xy);
    vec2 t=view.xy/max(1.e-7,sine);
    float k=sine*r;
    bool toward=(l<=0.?view.z<0.:view.z>0.);
    bool farSide=(l>0.)!=(toward&&k<1.);
    int side=farSide?other:world;
    float modK=min(k,1./max(k,1.e-7));
    float bend=k<=1.?k*incomplete(1./r,modK):incomplete(min(1.,sine),modK);
    if(toward)bend=2.*min(1.,k)*elliptic(modK)-bend;
    // At either exterior section match the flat observer's transported
    // tangent, including the image parity flip in the other universe.
    float edge=abs(k-1.);
    float wind=dot(t,tubeState.yz);
    float a=atan(sine,face);
    float swirl=w*(tubeState.w*.51+wind*1.91+(.127+.09*wind)*sin(2.64*bend+2.1*l));
    swirl+=strength*strength*.27*sin(2.7*l+1.7*k-3.*sine);
    vec2 raw=spin2(t,swirl);
    float theta=mix(a,bend,w);
    vec3 coord=vec3(raw*sin(theta),(farSide?-1.:1.)*cos(theta));
    vec3 path=bridgeRay(coord,farSide);
    vec3 radial=bridgeRay(vec3(0.,0.,farSide?-1.:1.),farSide);
    vec3 col=beyond(path,side,radial);
    // A 3-sphere in R4, changing observer position and rotating in two
    // independent planes. Project its folds back onto the celestial maps.
    // The field is inertial, not screen-centred or a timed movie overlay.
    float ring=exp(-edge*6.1);
    float rim=exp(-edge*93.);
    if(strength>.0005){
        vec3 p=vec3(view.xy*(1.22+.37*l*l)+tubeState.yz*1.6,
                    .77*l+.348*view.z+.092*dot(t,tubeDrift.xy));
        float inv=2./(1.+dot(p,p));
        vec4 q=vec4(p*inv,1.-inv);
        q.xw=spin2(q.xw,.89*l+tubeState.w*.69);
        q.yz=spin2(q.yz,-.64*l+.44*tubeState.w+.17*sin(tubeDrift.z));
        q.zw=spin2(q.zw,.271+.336*l);
        vec3 n=normalize(q.xyz+vec3(0.,0.,.00001));
        float folds=dot(q.xy,q.zw)+.19*q.w;
        float phase=3.21*folds+1.72*theta+.62*l;
        float arc=sin(phase);
        float stripe=exp(-17.7*abs(arc))+.36*exp(-114.*abs(arc));
        // Project small displacements of the Hopf fibres. Each light
        // sheet is driven by the same SO(4) planes as the star deflection.
        vec3 hopf=vec3(2.*(q.x*q.z+q.y*q.w),2.*(q.y*q.z-q.x*q.w),dot(q.xy,q.xy)-dot(q.zw,q.zw));
        float radial=length(view.xy+tubeState.yz*.972);
        float angle=atan(hopf.y,hopf.x);
        float depth=log(max(.01,radial));
        float fibre=4.2*depth+2.28*hopf.z+3.6*l+1.18*cos(angle+.584*l);
        vec2 flow=vec2(depth*.27-s*.79+.082*hopf.x,
                       .106*sin(angle)+.123*hopf.y+.034*depth+.06*folds);
        float noise=fb(flow*.67+q.zw*.157)-.5;
        float trail=fb(vec2(-.141*l,.84)+flow*vec2(.9,8.4)+q.xy*.421);
        float ridge=abs(sin(fibre+noise*.372+sin(3.*angle)*.121));
        float caustic=exp(-6.*ridge)+.315*exp(-48.*ridge);
        float stream=abs(hopf.z+.155*sin(2.*angle+2.2*l)+.262*noise);
        float fold=(.237*exp(-4.2*stream)+.427*exp(-26.*stream)+1.42*exp(-221.*stream));
        float veil=smoothstep(.018,.273,radial)*strength*strength;
        float streaks=fb(flow*vec2(1.3,41.)+q.xz*.781);
        vec3 veilTint=mix(vec3(.248,.53,.872),vec3(1.04,.587,.285),smoothstep(-.44,.44,hopf.x-.34*l));
        // Adjacent geodesics pull finite arcs from both sky maps. Limit
        // their contribution where many images pile into a single pixel.
        vec3 bleed=vec3(0.);
        vec3 filament=vec3(0.);
        for(int i=-2;i<=2;++i){
            float z=float(i);
            float u=theta+z*(.006+.049*ring)+.22*arc;
            vec3 local=vec3(raw*sin(u),-cos(u));
            vec3 echo=bridgeRay(local,true);
            vec3 src=bridgeRay(vec3(local.xy,-local.z),false);
            vec3 a0=stars(other==0?surveyRay(echo):echo,other);
            vec3 b0=stars(world==0?surveyRay(src):src,world);
            vec3 sampleColor=mix(a0,b0,smoothstep(-.49,.48,folds));
            bleed+=sampleColor*.2;
            filament=max(filament,sampleColor*vec3(1.+.09*z,1.,1.-.09*z));
        }
        vec3 warped=bridgeRay(n,true);
        vec3 field=stars(other==0?surveyRay(warped):warped,other);
        float grain=fb((q.xy*.42+q.zw*.67)+vec2(.011*l,.07));
        float bright=dot(filament,vec3(.24,.58,.18));
        float gain=clamp(.08+.46*ring+.076*abs(folds),.0,.66);
        vec3 tint=mix(vec3(.36,.674,.968),vec3(.975,.62,.391),smoothstep(-.31,.31,q.w+.71*q.z));
        col=mix(col,bleed,w*gain*.6);
        float dust=(.055+.205*streaks*streaks+.131*trail+.14*bright);
        vec3 streak=veilTint*(fold*.639+caustic*(.22+trail)+.091*stripe);
        col+=veil*(streak*dust*(.61+grain)+.58*pow(max(vec3(.0),filament-vec3(.096)),vec3(1.154))
                    +veilTint*.32*stripe*(.19+trail*.52)+(.43+.66*fold)*field);
        col+=strength*((.235+.044*grain)*field+
             (.31*stripe+.29*ring)*(bleed+filament)+
             tint*(.098+.86*bright)*(.27*stripe+rim*.73)*(.27+grain));
    }
    return col;
}
