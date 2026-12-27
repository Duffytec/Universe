#version 330 core
uniform vec3 start,axis,wing,power;
uniform vec2 fov;
uniform vec3 settings;
out vec2 uv;
out vec3 normalV,viewV;
flat out float shell;
const vec2 quad[6]=vec2[6](vec2(-1,0),vec2(1,0),vec2(1,1),vec2(-1,0),vec2(1,1),vec2(-1,1));
// Geometric shock-layer proxy in the wind frame. Sample more rings around
// the bow than the long wake. No billboards for atmospheric entry.
void main(){
    uv=quad[gl_VertexID%6];
    vec3 p;
    shell=0.;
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
        vec3 side=cross(axis,start);
        side=length(side)<.0003?vec3(1,0,0):normalize(side);
        p=start+axis*settings.x*uv.y+side*uv.x*(settings.y+settings.z*uv.y);
    }
    viewV=p;
    gl_Position=vec4(p.xy/fov,p.z*1.00007273-.160006,p.z);
}
