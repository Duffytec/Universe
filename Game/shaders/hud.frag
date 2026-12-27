#version 330 core
in vec2 uv;
in vec4 col;
uniform sampler2D atlas;
out vec4 pixel;
void main(){
    float coverage=uv.x<0.?1.:texture(atlas,uv).r;
    pixel=vec4(col.rgb,col.a*coverage);
}
