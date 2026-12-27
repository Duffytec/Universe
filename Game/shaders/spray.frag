#version 330 core
in vec2 disc;
flat in float alpha;
uniform float light;
out vec4 pixel;
void main(){
    float fog=max(0.,1.-dot(disc,disc));
    pixel=vec4(vec3(.88,.962,1.)*(light+.19*fog),fog*fog*alpha);
}
