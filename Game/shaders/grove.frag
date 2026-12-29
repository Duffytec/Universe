#version 330 core
uniform sampler2D noiseMap;
#include "horizon.glsl"
in vec3 P,leafUV,N,shadowPos;
in float ao,obscured;
flat in vec2 variety;
uniform sampler2DArray leaf,crown;
uniform sampler2DShadow shadow;
uniform vec3 eye,sun;
uniform float seaLevel;
uniform int pass,sliced,site;
out vec4 pixel;
void main(){
    bool bark=sliced==0&&leafUV.z>3.5;
    vec4 sampleColor=sliced!=0?texture(crown,leafUV):bark?vec4(.32,.233,.163,1.):texture(leaf,leafUV);
    if(sampleColor.a<(sliced!=0?.261:.39))discard;
    if(pass==2)return;
    vec3 e=eye;
    if(pass==1)e.y=2.*seaLevel-e.y;
    vec3 to=P-e;
    float d=length(to);
    vec3 ray=to/d;
    vec3 n=normalize(N);
    float day=smoothstep(-.151,.207,sun.y);
    float l=dot(n,sun);
    float edge=max(abs(shadowPos.x-.5),abs(shadowPos.y-.5));
    float vis=1.;
    if(edge<.5&&sun.y>-.151) {
        float t=texture(shadow,shadowPos-vec3(0,0,.0013));
        vis=mix(t,1.,smoothstep(.414,.496,edge));
    }
    float tone=.167+.666*variety.x;
    if(sliced!=0){
        // The cutout is an sRGB canopy, with transparent border texels
        // averaged by the mip filter. Restore only the lost edge energy.
        sampleColor.rgb*=.675+.351*(1.-sampleColor.a);
        vis=.69+.25*vis;
    }
    vec3 color=sampleColor.rgb*ao*mix(vec3(.692,.807,.81),vec3(1.08,.916,.676),tone);
    if(!bark){
        color*=variety.y<.5?vec3(.818,.935,1.192):variety.y>2.5?vec3(1.09,1.186,.891):vec3(.885,.931,.979);
    }
    if(site==0&&!bark&&variety.y<1.5){
        // Cool, sheltered leaves and warmer sunlit tops share one tint
        // range across the mesh and its directional representatives.
        color*=mix(vec3(.625,.784,.914),vec3(1.037,1.039,1.013),smoothstep(.09,.9,tone));
    }
    if(site==3&&!bark){
        float dust=smoothstep(.29,.75,n.y+.28*(tone-.5));
        color=mix(color,vec3(.68,.785,.905)*(.37+.626*ao),dust);
    }
    if(variety.y>2.5)color=mix(color,vec3(.295,.392,.131),.67);
    float wrap=.474+.448*l;
    vec3 key=vec3(1.,.914,.69);
    vec3 fill=vec3(.388,.491,.61);
    if(site==0){
        key=terrestrialKey(obscured);
        fill=.84*terrestrialFill(obscured)+.079*obscured;
    }
    vec3 lit=color*(fill*(.86+.185*n.y)+vis*key*(.16+.93*wrap));
    float scatter=pow(max(.0,dot(ray,sun)),5.);
    if(!bark)lit+=.37*color*key*scatter*vis*max(.0,.7-.5*l);
    lit=mix(color*vec3(.147,.209,.337),lit,day);
    float fog=1.-exp(-d*.00131);
    vec3 haze=mix(vec3(.025,.057,.121),vec3(.732,.816,.864)+key*.25*scatter,day);
    if(site==0){
        float warm=smoothstep(-.215,-.035,sun.y)*(1.-smoothstep(.015,.245,sun.y));
        haze=groundAir(ray,sun,day,warm);
        fog=groundMist(d,P.y);
    }
    pixel=vec4(mix(lit,haze,fog),1.);
}
