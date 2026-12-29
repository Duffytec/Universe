// Shared by surface displacement, spray and the temporary wet line on rock.
// Retarded phase is in metres of travel before shelf refraction.
float meander(float x){return 7.*sin(.029*x)+2.3*sin(.081*x);}
float wavePhase(vec2 p) {
    float d=clamp(57.-p.y,0.,98.);
    return p.y-tide.x+meander(p.x)-d*d/53.;
}
float shelfGain(vec2 p){
    float wash=.307*smoothstep(-39.,-11.,p.y);
    float damping=mix(wash,1.,smoothstep(-4.,64.,p.y));
    return damping*(1.-.64*smoothstep(10.,19.,abs(p.x))*(1.-smoothstep(4.,31.,p.y)));
}
float pulseEnvelope(float delta){
    float inverseWidth=sqrt(3.*tide.y/(4.*88.*88.*88.));
    float q=clamp(inverseWidth*delta*(delta<0.?2.96:1.14),-15.,15.);
    float h=1./cosh(q);
    return h*h;
}
float coast(vec2 p) {
    return pulseEnvelope(wavePhase(p))*shelfGain(p)*smoothstep(-336.,-138.,tide.x)*(1.-smoothstep(1340.,1746.,tide.x));
}
