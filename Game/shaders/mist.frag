#version 330 core
in vec2 local;
in float thickness,seed;
uniform sampler2D noiseMap;
uniform float time;
out vec4 pixel;
void main(){
    vec2 st=local*.16+vec2(seed*6.+time*.017,seed*5.-time*.145);
    float v=texture(noiseMap,st).g*.63+texture(noiseMap,st*2.3).g*.37;
    float density=smoothstep(.27,.78,v)*max(0.,1.-dot(local,local));
    pixel=vec4(mix(vec3(.483,.562,.63),vec3(1.,.905,.782),v),density*.65*thickness);
}
