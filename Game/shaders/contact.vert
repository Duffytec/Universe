#version 330 core
uniform vec2 slope;
uniform vec4 car[192];
flat out vec4 axle, X, Z, centre;
out vec2 ray;
void main(){
    int i=4*gl_InstanceID;
    centre=car[i];X=car[i+1];Z=car[i+2];axle=car[i+3];
    vec3 y=cross(Z.xyz,X.xyz);
    // Project a thin box including road camber. Avoid horizon divisions
    // when a long truck straddles the near plane.
    vec2 lo=vec2(2.),hi=vec2(-2.);
    vec3 a=X.xyz*(X.w+.54),b=Z.xyz*(Z.w+.54),c=y*.44;
    for(int n=0;n<8;++n){
        vec3 p=centre.xyz+((n&1)==0?a:-a)+((n&2)==0?b:-b)+((n&4)==0?c:-c);
        vec2 q=p.xy/max(p.z,.001);
        lo=min(lo,q);
        hi=max(hi,q);
    }
    ray=clamp(vec2((gl_VertexID&1)==0?lo.x:hi.x,gl_VertexID<2?lo.y:hi.y),-slope,slope);
    gl_Position=vec4(ray/slope,0.,1.);
}
