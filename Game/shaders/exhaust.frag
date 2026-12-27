#version 330 core
uniform sampler2D noiseMap;
uniform vec3 power;
in vec2 uv;
out vec4 pixel;
void main(){
    vec2 q=vec2(uv.x*.038,uv.y*.24-power.x);
    float noise=texture(noiseMap,q).g*.6+texture(noiseMap,q*2.7).r*.4;
    float t=uv.y,w=abs(uv.x)+(.5-noise)*(.19+.39*t);
    if(power.z<0.){
        float fibril=.62+.41*noise+.21*sin(73.*uv.x+18.*noise+uv.y*9.);
        float f=exp(-2.72*w*w-t*3.)*fibril;
        float emissive=exp(-10.*w*w-t*3.6)*(.25+1.5*noise);
        vec3 sheet=vec3(1.,.21,.025)*f*1.7+vec3(1.,.74,.46)*emissive;
        pixel=vec4(sheet*power.y*(1.-smoothstep(.70,.99,t))*(1.-smoothstep(.8,1.,w)),0.);
        return;
    }
    float shock=cos(26.*log(1.+t*3.));
    float d=max(0.,w)*(1.+(.15+.14*power.z)*shock);
    float hot=exp(-9.*d*d-3.*t)*(1.+.56*shock);
    float light=exp(-4.35*d*d-1.8*t)*(.53+.84*noise);
    vec3 outer=mix(vec3(1.,.28,.068),vec3(.112,.525,1.),power.z);
    vec3 col=outer*light*1.26+mix(vec3(1.,.83,.45),vec3(.55,.84,1.),power.z)*hot*1.84;
    pixel=vec4(col*(1.-smoothstep(.55,.99,t))*(1.-smoothstep(.78,1.,w))*power.y,0.);
}