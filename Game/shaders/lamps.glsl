// Surface task lights. One analytic beam, a broad landing floodlight and
// a near-ground exhaust contribution, all evaluated only on the Moon.
uniform vec3 workOrigin,workAxis,workBeam,jetFlash;
vec3 deckLight(vec3 p,vec3 n){
    vec3 d=p-workOrigin;
    float d2=dot(d,d)+.001;
    vec3 ray=d*inversesqrt(d2);
    float along=dot(ray,workAxis);
    float cone=smoothstep(workBeam.x,workBeam.y,along);
    float angle=.12+.88*max(0.,-dot(ray,n));
    float keyed=workBeam.z*angle*(.68*cone+.32*cone*cone)/(.09+d2*.0125);
    vec3 v=jetFlash-p;
    float bounce=.32*max(0.,v.y)/(1.2+dot(v,v));
    float flux=(.805-.616*smoothstep(-.04,.15,sun.y))*keyed/(.91+keyed);
    return flux*vec3(.92,.96,1.)+bounce*vec3(.54,.81,1.);
}