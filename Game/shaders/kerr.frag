#version 330 core
// Backwards null geodesics in Mino time. Normalise the photon by E at
// infinity. Each fragment handles a direction, not a screen pixel. The
// sky is axisymmetric about +Y except for the tilted luminous sheet.
in vec2 uv;
uniform vec3 observer,frame,axis; // (r, cos theta, a), (alpha, omega, sqrt(A/Sigma))
uniform sampler2D rim;
layout(location=0) out vec4 source;
layout(location=1) out vec4 crossings;
const float PI=3.141592653589793;
// The last coordinate is u=1/r. The angular coordinates form a unit
// vector in a frame rotated through the purely radial part of dphi.
// This removes both the turning-point branch and the pole singularity.
vec4 acceleration(vec4 x,vec4 k,float a2) {
    float v=x.w;
    return vec4(vec3(0.,a2*x.y,0.)-(k.x+2.*a2*x.y*x.y)*x.xyz,
                v*(k.y+v*(k.z+v*k.w)));
}
float drift(float u,float a,float l) {
    return -a*u*(2.-a*l*u)/(1.-2.*u+a*a*u*u);
}
vec3 rotateY(vec3 n,float p) {
    float c=cos(p),s=sin(p);
    return vec3(c*n.x+s*n.z,n.y,c*n.z-s*n.x);
}
vec4 hermite(vec4 x,vec4 y,vec4 v,vec4 w,float t) {
    return mix(x,y,t*t*(3.-2.*t))+t*(1.-t)*((1.-t)*v-t*w);
}
void main() {
    vec3 sight=vec3(0.);
    crossings=vec4(0.);
    float r=observer.x,mu=observer.y,a=observer.z,a2=a*a;
    float sine=sqrt(max(0.,1.-mu*mu)),sg=r*r+a2*mu*mu;
    float delta=r*r-2.*r+a2;
    float az=2.*PI*uv.y;
    float edge=texelFetch(rim,ivec2(int(gl_FragCoord.y),0),0).r;
    // Quadratic on both sides of the separatrix. Store each side in an
    // integral number of columns to avoid blending into captured paths.
    float x=uv.x-.25;
    float theta=edge+(x<0.?-edge*16.:(PI-edge)*(16./9.))*x*x;
    float north=sin(theta)*cos(az),east=sin(theta)*sin(az);
    float L=-frame.z*sine*east;
    float inv=1./(frame.x+frame.y*L);
    float l=L*inv;
    vec4 p=vec4(sine,mu,0.,1./r);
    vec4 v=vec4(vec3(-mu,sine,0.)*(north*sqrt(sg))-vec3(0.,0.,1.)*east*frame.z,
                cos(theta)*sqrt(delta*sg)/(r*r))*inv;
    float b2=dot(v.xyz,v.xyz)-a2*mu*mu;
    // (u')² = 1 + (a²-b²)u² + 2[Q+(lambda-a)²]u³ - a² Q u⁴
    vec4 coef=vec4(b2,a2-b2,3.*(b2+a2-2.*a*l),-2.*a2*(b2-l*l));
    float h=.127*inversesqrt(max(9.,b2+1.));
    float horizon=1./(1.+sqrt(1.-a2)+.24);
    float phi=0.,last=dot(p.xyz,axis);
    int hits=0;
    // The bright first two images are resolved before two complete
    // turns. A finer-than-texel residual falls inside the photon rim.
    for(int j=0;j<104;++j) {
        vec4 a0=acceleration(p,coef,a2);
        vec4 p1=p+(.5*h)*v;
        vec4 a1=acceleration(p1,coef,a2);
        vec4 p2=p1+(.25*h*h)*a0;
        vec4 a3=acceleration(p2,coef,a2);
        vec4 p3=p+h*v+(.5*h*h)*a1;
        vec4 a4=acceleration(p3,coef,a2);
        vec4 q=p+h*v+(h*h/6.)*(a0+a1+a3);
        vec4 w=v+(h/6.)*(a0+2.*(a1+a3)+a4);
        if(q.w>=horizon) break;
        float d0=drift(p.w,a,l),d3=drift(p3.w,a,l);
        float change=(h/6.)*(d0+2.*(drift(p1.w,a,l)+drift(p2.w,a,l))+d3);
        vec3 n=rotateY(q.xyz,phi+change);
        float next=dot(n,axis);
        if(hits<2 && last*next<0.) {
            float t=last/(last-next);
            vec4 m=hermite(p,q,h*v,h*w,t);
            float angle=phi+change*t*t*(3.-2.*t)+h*t*(1.-t)*mix(d0,-d3,t);
            vec3 mid=rotateY(m.xyz,angle);
            t=clamp(t+dot(mid,axis)/(last-next),0.,1.);
            m=hermite(p,q,h*v,h*w,t);
            angle=phi+change*t*t*(3.-2.*t)+h*t*(1.-t)*mix(d0,-d3,t);
            mid=rotateY(m.xyz,angle);
            vec2 node=normalize(mid.xz+vec2(1.e-10))*max(0.,m.w);
            if(hits==0) crossings.xy=node;
            else crossings.zw=node;
            ++hits;
        }
        if(q.w<=0.) {
            float t=p.w/(p.w-q.w);
            vec4 m=hermite(p,q,h*v,h*w,t);
            t=clamp(t+m.w/(p.w-q.w),0.,1.);
            m=hermite(p,q,h*v,h*w,t);
            float angle=phi+change*t*t*(3.-2.*t)+h*t*(1.-t)*mix(d0,-d3,t);
            sight=normalize(rotateY(m.xyz,angle));
            break;
        }
        if(hits==2 && x<0.) break;
        p=q;
        v=w;
        phi+=change;
        last=next;
    }
    // Interpolating a missing node as zero would invent a bright line
    // between the horizon and infinity. Store the hit count in the
    // otherwise repeated angle channel. Column zero is the rim itself.
    source=vec4(sight,gl_FragCoord.x<1.?edge:float(hits));
}
