// Paint is evaluated in local metres on one shared, almost flush draw.
// Directions are always relative to an approaching driver. Lane spacing
// and the median match Avenue in Districts.h.
float directionMark(vec2 p,bool straight,float turn,float aa){
    float f=abs(p.x);
    float stem=max(f-.131,max(-2.04-p.y,p.y-(straight?1.01:-.33)));
    if(straight) {
        float head=max(max(p.y-2.245,.742-p.y),f-(2.245-p.y)*.388);
        stem=min(stem,head);
    }
    if(turn!=0.){
        // Branch from the shared stem with a short diagonal elbow.
        vec2 k=vec2(turn*p.x,p.y+.35);
        float joint=max(abs(k.x-.536*k.y)-.143,max(-.109-k.y,k.y-1.035));
        float arrow=max(max(.376-k.x,k.x-1.255),abs(k.y-.944)-.584*(1.255-k.x));
        stem=min(stem,min(joint,arrow));
    }
    return 1.-smoothstep(-aa,aa,stem);
}
vec3 avenueSurface(vec2 p,vec3 data,float dist){
    const float pitch=3.28, median=.78;
    float s=abs(p.x),w=data.x;
    float aa=max(.009,.5*fwidth(p.x));
    float ay=max(.01,.5*fwidth(p.y));
    int count=int(round((w-median-.292)/pitch));
    int lane=clamp(int(floor((s-median)/pitch)),0,count-1);
    float delta=s-median-(float(lane)+.5)*pitch;
    float toStop=data.y+p.y*sign(p.x);
    bool drop=(int(data.z)&(p.x>0.?1:2))!=0;
    vec3 fine=texture(noiseMap,(P.xz+geoShift)*.163).rgb;
    vec3 grain=texture(soilColor,vec3(P.xz*vec2(889.,922.)/4096.,3.)).rgb;
    vec3 road=vec3(.221,.231,.245)*(.493+1.54*grain)*(.819+.322*fine.r);
    float wheel=abs(abs(delta)-.861);
    road*=.97-.138*(1.-smoothstep(.085,.337+aa,wheel))+.178*smoothstep(w-.492,w,s);
    float edge=lineAA(w-s-.293,.079,aa);
    float grey=lineAA(abs(delta)-.5*pitch,.068,aa);
    float dashed=1.-smoothstep(1.43-ay,1.49+ay,abs(mod(p.y+4.5,9.)-4.5));
    float split=step(median+1.,s)*step(s,w-.95);
    float stripes=max(edge,grey*split*max(dashed,1.-smoothstep(17.,17.73,toStop)));
    if(toStop<20. && dist<167. && s>median && s<w-.27){
        bool outer=lane==count-1;
        float branch=outer?1.:lane==0?-1.:0.;
        float mark=directionMark(vec2(delta,10.8-toStop),!drop||!outer,branch,max(aa,.41*ay));
        stripes=max(stripes,mark*(1.-smoothstep(.21,.92,max(aa,ay))));
    }
    float margin=lineAA(s-median,.093,aa);
    float hatching=1.-smoothstep(.122-max(ay,aa),.134+max(ay,aa),abs(mod(p.y-s*.83+1.45,2.9)-1.45));
    float yellow=max(margin,hatching*.747*(1.-smoothstep(.48,.57,s)));
    float chalk=(.68+.31*fine.g)*(1.-smoothstep(.135,.531,aa));
    road=mix(road,vec3(.94,.941,.909),stripes*chalk);
    return mix(road,vec3(.998,.742,.245),yellow*chalk);
}
