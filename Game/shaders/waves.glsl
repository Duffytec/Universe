// Keep these terms in sync with Tide::level. Height and crest position are
// evaluated from the planetary clock. Short wind waves are visual only.
float meander(float x){return 7.*sin(.029*x)+2.3*sin(.081*x);}
float coast(vec2 p) {
    float delta=p.y-tide.x+meander(p.x);
    float inverseWidth=sqrt(3.*tide.y/(4.*88.*88.*88.));
    float q=clamp(inverseWidth*delta*(delta<0.?2.96:1.14),-15.,15.);
    float h=1./cosh(q);
    return h*h*smoothstep(-5.,64.,p.y)*smoothstep(-336.,-138.,tide.x)*(1.-smoothstep(1340.,1746.,tide.x));
}
float windWave(vec2 p,float crest){
    float a=sin(dot(p,vec2(.131,.092))-time*1.26);
    float b=.55*sin(dot(p,vec2(-.072,.237))-time*1.58);
    float scallop=sin(.4*p.x+.11*p.y-.46*time+.24*a)+.38*sin(1.15*p.x-time*.75);
    return (a+b)*(.146+.54*crest)+crest*(.94*scallop+.27*sin(p.y*.971+time));
}
