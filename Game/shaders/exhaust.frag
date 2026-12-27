#version 330 core
uniform sampler2D noiseMap;
uniform vec3 power;
in vec2 uv;
in vec3 normalV,viewV;
flat in float shell;
out vec4 pixel;
void main(){
    if(power.z<0.){
        float angle=uv.x,t=uv.y;
        vec2 sector=vec2(cos(angle),sin(angle));
        float flick=power.x;
        // Advect fibrils along the shock. Sampling sin/cos across the
        // azimuth seam prevents a stationary vertical stripe.
        vec2 noiseUV=sector*(.115+.015*t)+vec2(t*.266-flick*.246,shell*.246);
        vec3 p=texture(noiseMap,noiseUV).rgb;
        float turbulence=.64*p.g+.36*texture(noiseMap,noiseUV*3.1+vec2(.028*p.r,0.)).r;
        float edge=1.-min(1.,abs(dot(normalize(normalV),normalize(viewV))));
        float hot=pow(edge,2.4);
        float bow=exp(-t*12.6)*(.8+.48*turbulence);
        float tail=exp(-t*3.4)*(1.-smoothstep(.45,1.,t));
        float plumes=.5+.5*cos(angle*13.+4.*p.g+2.3*sin(angle*3.+t*7.-flick*.9));
        float fibre=(.16+1.28*pow(plumes,3.))*smoothstep(.09,.261,t+.171*turbulence);
        float sheet=tail*(.052+.245*hot+.216*fibre)*(.26+1.36*turbulence);
        vec3 stream=vec3(1.,.204,.039)*sheet+vec3(.39,.32,.9)*fibre*tail*(.09+.2*hot);
        vec3 glow=(vec3(1.,.516,.105)+vec3(.44,.627,.971)*hot)*bow*(.093+1.96*hot);
        float grazing=1.-smoothstep(.51+.08*turbulence,.984,edge);
        float rim=mix(1.,1.-smoothstep(.6,.995,edge),smoothstep(.028,.24,t));
        vec3 corona=vec3(1.,.158,.058)*bow*(.13+1.22*hot)*grazing;
        vec3 col=mix((stream+glow)*rim,stream*vec3(.32,.32,.51)*grazing+corona,shell);
        pixel=vec4(col*power.y,0.);
        return;
    }
    vec2 q=vec2(uv.x*.038,uv.y*.24-power.x);
    float noise=texture(noiseMap,q).g*.6+texture(noiseMap,q*2.7).r*.4;
    float t=uv.y,w=abs(uv.x)+(.5-noise)*(.19+.39*t);
    float shock=cos(26.*log(1.+t*3.));
    float d=max(0.,w)*(1.+(.15+.14*power.z)*shock);
    float hot=exp(-9.*d*d-3.*t)*(1.+.56*shock);
    float light=exp(-4.35*d*d-1.8*t)*(.53+.84*noise);
    vec3 outer=mix(vec3(1.,.28,.068),vec3(.112,.525,1.),power.z);
    vec3 col=outer*light*1.26+mix(vec3(1.,.83,.45),vec3(.55,.84,1.),power.z)*hot*1.84;
    pixel=vec4(col*(1.-smoothstep(.55,.99,t))*(1.-smoothstep(.78,1.,w))*power.y,0.);
}