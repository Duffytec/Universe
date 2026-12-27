#version 330 core
// A screen-space triangle at the depth of a horizontal plane.
// Clip above the horizon. Bias far depth closer to keep even small
// gaps to the open sea. The material pass still draws the real waves.
uniform vec3 slope;
uniform float inverseHeight;
void main() {
    vec2 p = vec2((gl_VertexID<<1)&2, gl_VertexID&2)*2.-1.;
    float y = dot(vec3(p,1.),slope);
    gl_ClipDistance[0] = -y;
    gl_Position = vec4(p,1.+inverseHeight*y,1.);
}
