// Only the wet-weather variant of the screen pass includes this code.
// Geometry and depth are reused. No second city render or reflection plane.
uniform vec4 drizzle; // rain, road film, seconds, windscreen
// Only the driver's view uses these uniforms, in physical cabin metres.
uniform mat3 carView;
uniform vec3 head,sweep; // head offset, blade extension and inset plus pass number
uniform vec4 sill; // centre, half width, drop, slant factor
uniform vec4 rake; // slope, base distance, height along glass, relative speed
uniform vec4 arms; // left/right pivot, radius, inverse angular range
uniform vec4 stroke; // clock, stroke duration, previous duration, dwell time
uniform vec2 offset;
float randomWet(vec2 p) {
    vec3 q=fract(p.xyx*vec3(.1031,.11369,.13787));
    q+=dot(q,q.yzx+19.19);
    return fract((q.x+q.y)*q.z);
}
// A reflection about a horizontal plane is a straight line in NDC. Walk
// it using inverse depth. Resolve the first crossing in two shorter steps
// and fade foreground disocclusion, misses and the edge of the viewport.
vec4 streetTrace(vec2 xy,vec3 ray,float z,vec2 noise) {
    vec3 up=vec3(waterView[0].y/dot(waterView[0],waterView[0]),
                 waterView[1].y/dot(waterView[1],waterView[1]),waterView[2].y);
    vec2 line=-ray.y*(up.xy-xy*up.z);
    float dir=1.-2.*ray.y*up.z;
    int steps=quality==2?11:6;
    vec2 start=uv+noise*vec2(.0018,.0036);
    float prev=0.;
    float hit=0.;
    vec2 point;
    float rayZ=0.;
    for(int i=1; i<=steps; ++i){
        float gap=float(i)/float(steps);
        float t=(.16+.775*gap)*gap;
        vec2 p=start+line*t;
        if(any(greaterThan(abs(p-.5),vec2(.5))))break;
        float scene=zAt(p);
        float depth=z/max(.05,1.-t*dir);
        if(scene<depth-max(.032,.0015*depth) && scene>min(z,depth)*.955) {
            point=p;
            hit=t;
            rayZ=scene;
            break;
        }
        prev=t;
    }
    if(hit==0.)return vec4(0.);
    for(int k=0;k<2;++k) {
        float t=.5*(prev+hit);
        vec2 p=start+line*t;
        float depth=z/(1.-t*dir);
        float scene=zAt(p);
        if(scene<depth && scene>min(z,depth)*.95) {
            hit=t;
            point=p;
            rayZ=scene;
        } else prev=t;
    }
    vec2 edge=smoothstep(vec2(.0),vec2(.067),.5-abs(point-.5));
    float thickness=z/(1.-hit*dir)-rayZ;
    float confidence=edge.x*edge.y*(1.-smoothstep(.52+z*.12,1.6+z*.49,thickness));
    vec3 c=texture(image,point).rgb;
    vec2 blur=vec2(.00044,.00187);
    vec3 side=.5*(texture(image,point-blur).rgb+texture(image,point+blur).rgb);
    c=mix(c,side,.456);
    return vec4(c+.49*max(vec3(.0),c-.42),confidence);
}
vec2 roadRipple(vec2 p,float t) {
    vec2 cell=p*2.;
    float q=randomWet(floor(cell));
    float age=fract(t*2.75+q*7.);
    vec2 d=fract(cell)-.5-(fract(vec2(23.32,64.72)*q)-.5)*.42;
    float r=length(d);
    float w=r-.255*age;
    float ring=(1.-smoothstep(.009,.043,abs(w)))*sign(w);
    return 2.76*ring*d*(1.-age)*step(.38,q);
}
vec3 wetRoad(vec3 c,vec3 view,float z,float mask,float day){
    float f=clamp((1.-mask)*(1./.68),0.,1.);
    vec2 q=offset+view.xz*z;
    vec2 r=vec2(randomWet(floor(q*31.)),randomWet(floor(q*21.)+32.7))-.5;
    if(quality==2 && z<24. && drizzle.x>.03)
        r+=roadRipple(q,drizzle.z)*drizzle.x*7.8;
    float incidence=max(.0,-normalize(view).y);
    float fresnel=.217+.612*pow(1.-incidence,3.);
    vec3 reflection=mix(vec3(.033,.061,.098),vec3(.364,.46,.568),day)*(.99+.155*r.x);
    if(quality>0 && z<99.) {
        vec4 test=streetTrace(2.*uv-1.,view,z,r);
        reflection=mix(reflection,test.rgb,test.a*(1.-smoothstep(72.,99.,z)));
    }
    float keep=smoothstep(.165,.61,intensity(c));
    float amount=clamp(f*fresnel,0.,.74);
    vec3 shown=mix(c,reflection,amount*(1.-.62*keep));
    return shown+max(vec3(0.),c-.237)*amount*.48;
}
// Round beads and long, thin rivulets in glass coordinates. A periodic
// blade clears the swept sector, which gathers beads again over time.
vec3 beads(vec2 pos,float scale,float wet,float seed){
    vec2 p=pos*vec2(scale,scale*.71)+seed;
    vec2 cell=floor(p);
    float n=randomWet(cell);
    vec2 q=fract(p)-.5;
    float age=fract(drizzle.z*.3125+n*29.67);
    q.x-=(fract(27.17*n)-.5)*.72;
    q.y-=(fract(71.29*n)-.5)*.38-.176*(age*age-.5);
    q.y*=1.21;
    float size=mix(.042,.136,fract(46.13*n))*(.47+.53*wet);
    vec2 rim=q/max(.01,size);
    float a=dot(rim,rim);
    float cover=(1.-smoothstep(.52,1.21,a))*smoothstep(.01,.19,age)*(1.-smoothstep(.77,.998,age));
    cover*=smoothstep(n-.09,n+.02,wet);
    return vec3(rim*cover,cover);
}
// Distance across the plane and elapsed time since the last blade contact.
// Invert the eased motion analytically. The return stroke cannot dry a
// region it has not reached yet, even when time is accelerated.
void blade(vec2 p,float pivot,inout vec2 result) {
    p-=vec2(pivot,-sweep.y);
    float r2=dot(p,p);
    if(r2<.000016||p.y<0.)return;
    float r=arms.z+sweep.x*p.y*p.y/r2;
    if(r2<.04*r*r||r2>r*r)return;
    float a=(1.449-atan(p.x,p.y))*arms.w;
    if(a<0.||a>1.)return;
    float e=sqrt(.5*min(a,1.-a));
    float outbound=(a<.5?e:1.-e)*.5;
    float home=1.-outbound;
    float age=stroke.x-stroke.y*home;
    float pass=sweep.z*2.+1.;
    if(age<0.) {
        age=stroke.x-stroke.y*outbound;
        pass-=1.;
        if(age<0.) {
            // Same number as the previous return pass, modulo 256 cycles.
            age=stroke.x+stroke.w+stroke.z*outbound;
            pass-=1.;
        }
    }
    if(age<result.x)result.xy=vec2(age,mod(pass+512.,512.));
}
// Raycast the actual chassis plane in the existing screen pass. A ray
// through the door has its own droplets and can never pick up a blade.
// The depth gate rejects the dashboard, hands and inner mirror.
vec3 glassView(vec3 c,vec2 xy,float z,float day) {
    vec3 ray=carView*vec3(xy,1.);
    vec3 origin=head+vec3(-sill.x,sill.z,0.);
    float dist=(rake.y-origin.z-origin.y*rake.x)/max(.001,ray.z+rake.x*ray.y);
    float side=(sill.y-sign(ray.x)*origin.x)/max(.001,abs(ray.x));
    vec3 panel=origin+dist*ray;
    vec2 p=vec2(panel.x,panel.y*sill.w);
    bool mainPane=dist<side && p.y>=0. && p.y<rake.z;
    float q=mainPane?dist:side;
    if(q<=.01 || q+.012>z || (mainPane && z<1.26) || q>2.8)return c;
    vec2 track=vec2(8.,0.);
    if(mainPane) {
        blade(p,arms.x,track);
        if(arms.y!=arms.x)blade(p,arms.y,track);
    } else {
        vec3 door=origin+side*ray;
        if(door.y<-.071||door.y>rake.z/sill.w+.145||door.z< -1.4||door.z>rake.y)return c;
        p=vec2(door.z*sign(door.x)+1.8,door.y);
    }
    // A faster car receives more impinging drops. A fresh pass starts
    // with a different bead population, leaving the glass briefly clear.
    float wet=drizzle.x*(mainPane?.84+.16*rake.w:.78);
    float age=track.x*(.47+.38*wet+.22*rake.w);
    float drops=wet*smoothstep(.016,1.02,age);
    if(drops>.006){
        float shift=track.y*.357;
        vec3 lens=beads(p,21.,drops,1.232+shift);
        if(quality>0)lens+=.62*beads(p,48.,drops*.78,2.67+shift);
        if(lens.z>.012){
            vec2 st=uv-lens.xy*vec2(.0043,.0087);
            vec3 ref=texture(image,st).rgb;
            vec3 caustic=(.21+.19*day)*vec3(.82,.94,1.)*max(.0,-lens.y);
            c=mix(c,ref+.043*day+caustic,.81*min(1.,lens.z));
        }
    }
    float residue=(1.-smoothstep(.0,.31,track.x))*wet;
    c+=vec3(.028,.036,.047)*residue*(.25+.75*day);
    return c;
}
vec3 rainyView(vec3 c,vec2 xy,float alpha) {
    vec3 view=waterView*vec3(xy,1.);
    float day=smoothstep(-.14,.237,waterLight.y);
    float z=zAt(uv);
    if(drizzle.y>.008 && alpha<.987 && alpha>.27 && z>.48 && z<164. && view.y<-.016)
        c=wetRoad(c,view,z,alpha,day);
    float haze=(1.-exp2(-.0039*max(.0,z-5.)*length(view)))*drizzle.x;
    vec3 air=mix(vec3(.064,.091,.146),vec3(.617,.704,.764),day);
    float sky=smoothstep(1100.,6900.,z);
    c=mix(c,air,clamp(haze*(.924-.42*sky),0.,1.));
    c*=mix(vec3(1.),vec3(.902,.954,1.),day*drizzle.x);
    if(drizzle.w>.5 && drizzle.x>.012)
        c=glassView(c,xy,z,day);
    return c;
}
