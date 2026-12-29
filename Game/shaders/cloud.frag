#version 330 core
// The cache holds coverage and integrated scattered light, never the
// colour of the sky. Moon, sun, stars and exposure stay at display resolution.
uniform vec3 sun;
uniform vec2 slice;
uniform sampler2D noiseMap;
uniform sampler3D sculpture;
#include "horizon.glsl"
out vec2 radiance;
float field(vec2 p,float mip){return textureLod(noiseMap,p,mip).g;}
float shape(vec3 p,float mip){return textureLod(sculpture,p,mip).r-.5;}
void main(){
    vec2 st=(gl_FragCoord.xy*slice.x-vec2(0.,slice.y))*2.-1.;
    vec2 p=.5*vec2(st.x+st.y,st.x-st.y);
    vec3 d=normalize(vec3(p.x,max(0.,1.-abs(p.x)-abs(p.y)),p.y));
    if(d.y<.013){radiance=vec2(0.);return;}
    float grey=smoothstep(.37,.877,airMass.x);
    float deck=cloudBank.z;
    float depth=mix(1034.,671.,grey);
    float lo=toShell(deck,d.y),hi=toShell(deck+depth,d.y);
    const int count=36;
    float ds=(hi-lo)/float(count);
    float mip=clamp(log2(max(.01,ds/97.)),0.,3.5);
    float opacity=0.,scatter=0.;
    float scale=min(2.,.0178*ds);
    float broad=cloudBank.w-.074;
    // The 64-cubed brick is tiled on an integer grid. Sample its
    // two frequencies obliquely to suppress grid-aligned puff trails.
    const mat3 rot=mat3(2.,-2.,1., 1.,2.,2., -2.,-1.,2.);
    vec3 sunward=sun*(374./bankWidth);
    for(int i=0;i<count;++i){
        float h=(float(i)+.5)/float(count);
        float profile=.055-.241*h*h-.119*(1.-smoothstep(.0,.132,h));
        vec2 at=cloudBank.xy+d.xz*(mix(lo,hi,h)/bankWidth);
        float a=field(at,mip);
        if(a+profile<broad-.195)continue;
        float m=field(bankDetail(at),mip+.26);
        float body=.697*a+.303*m+profile-cloudBank.w;
        if(body<-.192)continue;
        vec3 pos=vec3(at.x,h*depth/bankWidth,at.y);
        pos.xz+=vec2(.0036,-.0019)*h+.013*(m-.479);
        float cell=shape(10.*pos,mip*.73);
        body+=.228*cell;
        if(body<-.09)continue;
        float flakes=shape(rot*(10.*pos)+vec3(.158,.363,.271),mip+.292);
        float fleck=shape(86.*pos,mip+1.19);
        float density=smoothstep(-.021,.155,body+.136*flakes+.075*fleck);
        if(density<.001)continue;
        // Two short probes approximate light scattered in from above
        // and extinction along the solar direction through the nearest lobe.
        float lightShape=shape(10.*(pos+sunward*.59),mip+.63);
        vec2 farther=at+sunward.xz*1.51;
        float cloud=bankDensity(farther,mip+.48)-cloudBank.w;
        float dh=h+sunward.y*(bankWidth/depth);
        float blocker=.755*cloud+.245*body+.146*lightShape+.092-.217*dh*dh;
        float shade=smoothstep(-.053,.145,blocker);
        float rim=smoothstep(-.064,.3,cell-lightShape);
        float light=clamp(.604+.261*h+.205*rim-.482*shade+.082*flakes+.082*(1.-density),.0,1.);
        float stepOpacity=1.-exp2(-density*scale);
        float deposited=(1.-opacity)*stepOpacity;
        scatter+=light*deposited;
        opacity+=deposited;
        if(opacity>.993)break;
    }
    float fade=smoothstep(.014,.13,d.y);
    radiance=vec2(opacity,scatter)*mix(.539,.995,fade);
}
