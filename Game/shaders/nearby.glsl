// X right, Y above the local contact patch, Z forward.
// Lateral displacement from the arc swept out by the front bumper.
uniform vec4 hull;  // half width, full height, half length, rear axle
uniform vec2 bend;  // curvature, colour look-ahead
float reach(){return max(8.,2.25*hull.z);}
float across(vec2 p) {
    float k=bend.x;
    float a=2.*p.x-k*(p.x*p.x+(p.y-hull.z)*(p.y+hull.z+2.*hull.w));
    return a/(1.+sqrt(max(0.,1.-k*a)));
}
