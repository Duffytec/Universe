#version 330 core
in vec2 offset;
flat in vec4 light;
flat in float radius;
out vec4 pixel;
void main(){
    vec2 p=offset/radius;
    float r=dot(p,p);
    float centre=exp2(-dot(p*p,vec2(.68,1.33)));
    float soft=.285*exp2(-.292*r)+.089*exp2(-.138*r);
    float spike=.123*exp2(-dot(p*p,vec2(.123,3.08)));
    pixel=vec4(light.rgb*(centre+(soft+spike)*light.a),0.);
}
