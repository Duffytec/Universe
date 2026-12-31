#version 330 core
in vec2 q;
flat in vec3 flux;
out vec4 pixel;
void main(){
    float n=fract(52.982*fract(dot(floor(gl_FragCoord.xy*vec2(.17,1.)),vec2(.0671,.00584))));
    vec2 d=q+vec2((n-.5)*.86,0.);
    float u=dot(d*d,vec2(2.39,1.26));
    float lobe=exp2(-u)+.29*exp2(-.432*u);
    pixel=vec4(flux*(lobe*(.49+.89*n)),0.);
}