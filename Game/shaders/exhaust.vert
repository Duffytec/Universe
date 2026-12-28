#version 330 core
#include "depth.glsl"
uniform vec3 start,axis,wing,power;
uniform vec2 fov;
uniform vec3 settings;
out vec2 uv;
flat out vec3 nozzle;
uniform vec3 ports[14],directions[14];
uniform int individual;
out vec3 normalV,viewV;
flat out float shell;
const vec2 quad[6]=vec2[6](vec2(-1,0),vec2(1,0),vec2(1,1),vec2(-1,0),vec2(1,1),vec2(-1,1));
// Geometric shock-layer proxy in the wind frame. Sample more rings around
// the bow than the long wake. No billboards for atmospheric entry.
void main(){
    uv=quad[gl_VertexID%6];
    vec3 p;
    shell=0.;
    nozzle=start;
    normalV=axis;
    if(power.z<0.){
        int cell=gl_VertexID/6;
        shell=float(cell/(48*28));
        float u=(float(cell%48)+uv.x*.5+.5)/48.;
        float v=(float((cell/48)%28)+uv.y)/28.;
        float ang=u*6.28318531;
        float t=v*v;
        vec2 belt=vec2(cos(ang),sin(ang));
        vec3 lift=normalize(cross(wing,axis));
        float w=length(settings.xz)*.114;
        float aft=t*23.*w;
        float radius=sqrt(max(0.,1.-exp(-aft*.61)))*(1.+.035*aft);
        float wave=.034*sin(ang*6.+aft*1.12-power.x*6.3)+.014*sin(ang*9.-aft*.97+power.x*4.9);
        radius*=1.+shell*.162+wave*smoothstep(.6,8.5,aft);
        vec2 span=vec2(settings.x*.536,settings.y*.281+settings.z*.281);
        vec3 radial=wing*belt.x*span.x+lift*belt.y*span.y;
        float tip=.56*settings.z+.11+shell*.43;
        p=start+axis*(aft-tip)+radial*radius;
        vec3 normal=wing*belt.x/span.x+lift*belt.y/span.y;
        float slope=.035+.305*exp(-.61*aft)/max(.004,radius);
        normalV=normalize(normal-axis*slope);
        uv=vec2(ang,t);
    } else {
        // Camera space is +Z forward. Inward winding puts the entry
        // surface of the closed cone on CCW faces, including both caps.
        nozzle=ports[gl_InstanceID];
        vec3 thrustAxis=individual!=0?directions[gl_InstanceID]:axis;
        normalV=thrustAxis;
        int cell=gl_VertexID/12, corner=gl_VertexID%12;
        const int corners[12]=int[12](0,2,3,0,3,1,4,0,1,5,3,2);
        int k=corners[corner];
        float z=k==5 || k==2 || k==3 ? 1.:0.;
        vec3 radial=vec3(0.);
        if(k<4){
            vec3 u=normalize(cross(thrustAxis,abs(thrustAxis.y)<.86?vec3(0,1,0):vec3(1,0,0)));
            float a=6.28318530718*(float(cell)+float(k%2))/16.;
            radial=u*cos(a)+cross(thrustAxis,u)*sin(a);
        }
        p=nozzle+thrustAxis*(settings.x*z)+radial*(settings.y+settings.z*z);
    }
    viewV=p;
    gl_Position=vec4(p.xy/fov,linearClip(p.z),p.z);
}
