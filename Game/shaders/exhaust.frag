#version 330 core
uniform sampler2D noiseMap;
uniform vec3 power;
in vec2 uv;
flat in vec3 nozzle;
uniform vec3 settings;
uniform float expansion;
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
    // The viewer is on the near surface. Clip the line of sight against
    // the expanding cone and both end planes. A finite path avoids the
    // zero-width plume that a flat ribbon produces when viewed aft.
    vec3 axis=normalV;
    vec3 ray=normalize(viewV), rel=viewV-nozzle;
    float h=dot(rel,axis), inc=dot(ray,axis);
    float slope=settings.z/settings.x;
    vec3 b=rel-h*axis, v=ray-inc*axis;
    float outer=settings.y+h*slope, dr=slope*inc;
    float a=dot(v,v)-dr*dr, q=dot(v,b)-outer*dr;
    float c=min(0.,dot(b,b)-outer*outer);
    float cap=inc>.00001?(settings.x-h)/inc:inc<-.00001?-h/inc:1.e6;
    float exitDist=cap;
    if(a>.00001 || q>.00001){
        float disc=sqrt(max(0.,q*q-a*c));
        exitDist=q>0.?-c/max(.0000001,q+disc):(-q+disc)/max(a,.0000001);
    }
    float path=max(0.,min(cap,exitDist));
    float smoke=0., core=0.;
    float dt=path/6.;
    // Optical-depth proxy. The area term dilutes the core as the exhaust
    // expands. Near vacuum the shock-cell pattern goes away.
    float jitter=texture(noiseMap,gl_FragCoord.xy*.0027+vec2(power.x*.67,power.x)).g-.5;
    for(int i=0;i<6;i++) {
        float t=(float(i)+.5+.13*jitter)*dt;
        float z=clamp((h+t*inc)/settings.x,0.,1.);
        float R=settings.y+settings.z*z;
        vec3 offset=b+v*t;
        float d2=dot(offset,offset)/(R*R);
        float cell=(1.-expansion)*cos(24.*log(1.+z*3.));
        float width=1.+.28*cell+.09*jitter;
        float dilution=settings.y/R;
        float density=dilution*dilution*(1.-smoothstep(.53,.99,z))*(1.-smoothstep(.58,.98,d2));
        core+=density*exp2(-12.*width*d2-5.4*z)*(1.+.34*cell);
        smoke+=density*exp2(-4.8*d2-2.2*z);
    }
    float weight=dt/settings.y*power.y*(1.+.11*jitter);
    vec3 warm=mix(vec3(1.,.231,.038),vec3(.19,.46,.91),power.z);
    vec3 hot=mix(vec3(1.,.81,.39),vec3(.63,.88,1.),power.z);
    vec3 col=warm*smoke*mix(1.26,.48,expansion)+hot*core*mix(3.12,2.03,expansion);
    pixel=vec4(col*weight,0.);
}
