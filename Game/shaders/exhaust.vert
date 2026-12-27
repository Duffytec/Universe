#version 330 core
uniform vec3 start,axis;
uniform vec2 fov;
uniform vec3 settings;
out vec2 uv;
void main(){
    const vec2 quad[6]=vec2[6](vec2(-1,0),vec2(1,0),vec2(1,1),vec2(-1,0),vec2(1,1),vec2(-1,1));
    uv=quad[gl_VertexID];
    vec3 side=cross(axis,start);
    side=length(side)<.0003?vec3(1,0,0):normalize(side);
    vec3 p=start+axis*settings.x*uv.y+side*uv.x*(settings.y+settings.z*uv.y);
    gl_Position=vec4(p.xy/fov,p.z*1.00007273-.160006,p.z);
}