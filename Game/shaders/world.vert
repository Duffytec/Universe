#version 330 core
layout(location=0) in vec3 local;
layout(location=1) in vec3 normal;
layout(location=2) in vec3 center;
layout(location=3) in vec3 ax;
layout(location=4) in vec3 ay;
layout(location=5) in vec3 az;
layout(location=6) in vec4 material;
uniform mat3 camera,lightFrame;
uniform vec3 eye,lightCenter;
uniform vec2 fov;
uniform int pass;
out vec3 P,N,shadowPos;
flat out vec4 mat;
void main(){
    mat3 basis=mat3(ax,ay,az);
    P=center+basis*local;
    vec3 sh=transpose(lightFrame)*(P-lightCenter)/vec3(73.,73.,180.);
    if(pass==2){gl_Position=vec4(sh,1);return;}
    shadowPos=sh*.5+.5;
    N=normalize(basis*(normal/vec3(dot(ax,ax),dot(ay,ay),dot(az,az))));
    mat=material;
    gl_ClipDistance[0]=P.y+2.;
    vec3 p=P;
    if(pass==1)p.y=-4.-p.y;
    vec3 c=transpose(camera)*(p-eye);
    gl_Position=vec4(c.xy/fov,c.z*1.00007273-.160006,c.z);
}
