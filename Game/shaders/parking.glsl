// Local metres at the centre of the rear bumper, +X driver right, +Z
// aft. Projection samples the actual visible depth including other cars.
uniform vec4 parking; // height (zero outside backing mode), half width, curvature, rear overhang
uniform vec4 mounting; // sin(pitch), cos(pitch), body height, setback
vec3 bumperPoint(vec2 source,float metres,vec2 fov){
    vec2 xy=source*fov;
    vec3 ray=vec3(-xy.x,xy.y*mounting.y-mounting.x,xy.y*mounting.x+mounting.y);
    return ray*metres+vec3(0.,parking.x,mounting.w);
}
// Distance across the starting bumper that sweeps through a given point
// as the rear axle traces a circle. Rationalized to avoid division by k,
// including the straight-ahead limit k=0.
float course(vec2 p) {
    float k=parking.z;
    float a=2.*p.x-k*(dot(p,p)+2.*parking.w*p.y);
    return a/(1.+sqrt(max(0.,1.-k*a)));
}
bool inWay(vec3 p,float lateral) {
    return p.z>.028 && p.z<5.8 && p.y>.118 && p.y<mounting.z+.028 &&
          abs(lateral)<parking.y+.072;
}
