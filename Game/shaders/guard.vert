#version 330 core
uniform vec2 slope,grid;
uniform int panorama,trail;
uniform float rowPitch;
#include "beam.glsl"
void main(){
    int w=int(grid.x);
    vec2 q=vec2(gl_VertexID%w,gl_VertexID/w)+.5;
    vec2 cell=q+vec2(0.,float(trail-1)*grid.y);
    vec2 p=castBeam(q/grid,cell);
    if(gl_InstanceID!=0)p=alternateBeam(p,cell);
    gl_Position=vec4(p,1.,1.);
    gl_PointSize=2.;
}
