// Only the wet-weather variant of the screen pass includes this code.
// Geometry and depth are reused. No second city render or reflection plane.
uniform vec4 drizzle; // rain, road film, seconds, windscreen
uniform vec3 glass; // pan, tilt, speed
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
vec2 wipe(vec2 p,float time) {
    float a=atan(p.x,p.y), r=length(p);
    float clock=fract(time*(205./256.));
    float ratio=.5-.5*cos(6.283185*clock);
    float turn=mix(-1.395,.269,ratio);
    float field=smoothstep(.04,.081,r)*(1.-smoothstep(.745,.776,r))*
        smoothstep(-1.412,-1.36,a)*(1.-smoothstep(.245,.28,a));
    float wet=1.-field*(1.-smoothstep(.015,.59,abs(a-turn))*.75);
    float dw=abs(a-turn)*r;
    float blade=(1.-smoothstep(.0036,.0068,dw))*smoothstep(.055,.064,r)*(1.-smoothstep(.751,.764,r));
    return vec2(wet,blade);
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
    if(drizzle.w>.5 && drizzle.x>.02 && z>1.37) {
        float aspect=length(waterView[0])/length(waterView[1]);
        vec2 p=(uv-.5)*vec2(aspect,1.)+glass.xy*vec2(.74,.81);
        vec2 a=wipe(p+vec2(.226,.355),drizzle.z);
        vec2 b=wipe(p+vec2(-.506,.355),drizzle.z);
        float wet=min(a.x,b.x);
        float drops=wet*drizzle.x*.885;
        vec3 lens=beads(p,23.,drops,1.232)+.65*beads(p,45.,drops*.76,2.67);
        if(lens.z>.014){
            vec3 ref=texture(image,uv-lens.xy*vec2(.007,.014)).rgb;
            c=mix(c,ref+.33*max(.0,-lens.y)+.054*day,.84*min(1.,lens.z));
        }
        c=mix(c,vec3(.027,.043,.061),max(a.y,b.y)*.929);
    }
    return c;
}
