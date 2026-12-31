#version 330 core
in vec3 signal;
uniform int probe;
out vec4 pixel;
void main(){
    vec2 d=gl_PointCoord*2.-1.;
    float r=dot(d,d);
    if(r>1.)discard;
    pixel=vec4(probe==1 ? signal : signal*(1.-.28*r),1.);
}
