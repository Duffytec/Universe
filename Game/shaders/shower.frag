#version 330 core
in vec2 where;
flat in vec4 tint;
out vec4 pixel;
void main(){
    if(tint.a<0.) {
        float alpha=1.-smoothstep(.01,1.,dot(where,where));
        pixel=vec4(tint.rgb,-tint.a*alpha);
        return;
    }
    pixel=vec4(tint.rgb,tint.a*(1.-abs(where.y))*(1.-where.x*where.x));
}