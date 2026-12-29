// Surface task lights. One analytic beam, a broad landing floodlight and
// a near-ground exhaust contribution, all evaluated only on the Moon.

// Analytic night pools in the berth frame. One nearest light in each
// row, independent of the number of installed towers or moving vehicles.
uniform vec4 yardLight[2];
vec3 yardPool(vec3 p,vec3 n){
    vec2 u=yardLight[0].zw;
    vec2 d=p.xz-yardLight[0].xy;
    vec2 v=vec2(-u.y,u.x);
    vec2 q=vec2(dot(d,u),dot(d,v));
    if(abs(q.x)>122. || abs(q.y-21.)>64.)return vec3(0.);
    vec3 normal=vec3(dot(n.xz,u),n.y,dot(n.xz,v));
    vec2 lamp=vec2(clamp(floor(q.x/101.+.5),-1.,1.)*101.,45.4);
    vec3 ray=vec3(lamp.x-q.x,31.17+yardLight[1].z-p.y,lamp.y-q.y);
    float r2=dot(ray,ray)+.01;
    float c=smoothstep(.36,.81,ray.y*inversesqrt(r2));
    float a=max(0.,dot(normal,ray))*inversesqrt(r2);
    vec3 pool=vec3(.866,.94,1.)*(a*c*1220./(492.+r2));
    float first=yardLight[1].x, second=yardLight[1].y;
    float gx=abs(q.x-first)<abs(q.x-second)?first:second;
    ray=vec3(gx-q.x,35.6+yardLight[1].z-p.y,clamp(q.y,-12.,23.)-q.y);
    r2=dot(ray,ray)+.01;
    c=smoothstep(.53,.913,ray.y*inversesqrt(r2));
    a=max(0.,dot(normal,ray))*inversesqrt(r2);
    pool+=vec3(1.,.743,.47)*(a*c*1320./(530.+r2));
    float fade=smoothstep(0.,9.,q.y+43.)*(1.-smoothstep(77.,85.,q.y));
    return pool*(fade*(1.-smoothstep(108.,122.,abs(q.x))));
}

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