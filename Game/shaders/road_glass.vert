#version 330 core
uniform vec4 marks[72];
out vec2 screen;
flat out vec4 origin;
flat out vec4 guide;
void main(){
    int i=3*gl_InstanceID;
    origin=marks[i];
    guide=marks[i+1];
    vec4 box=marks[i+2];
    screen=mix(box.xy,box.zw,vec2(gl_VertexID%2,gl_VertexID/2));
    gl_Position=vec4(screen,0.,1.);
}
