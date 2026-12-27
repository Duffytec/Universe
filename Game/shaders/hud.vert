#version 330 core
layout(location=0) in vec2 pos;
layout(location=1) in vec2 coords;
layout(location=2) in vec4 color;
out vec2 uv;
out vec4 col;
uniform vec2 screen;
void main(){
    uv=coords;col=color;
    gl_Position=vec4(pos/screen*vec2(2,-2)+vec2(-1,1),0,1);
}
