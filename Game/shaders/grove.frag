#version 330 core
uniform sampler2D noiseMap;
#include "horizon.glsl"
in vec3 P,leafUV,N,shadowPos;
in float ao,obscured;
flat in vec2 variety;
flat in vec4 shift;
in vec4 zenith;
flat in vec2 parallax;
uniform sampler2DArray leaf,crown;
uniform sampler2DShadow shadow;
uniform vec3 eye,sun;
uniform float seaLevel;
uniform vec3 boom;
uniform int pass,sliced,site;
out vec4 pixel;
void main(){
    bool bark=sliced==0&&leafUV.z>3.5;
    // The broadleaf bark reuses the unused half of its sprig sheet.
    vec2 px=floor(gl_FragCoord.xy);
    float mask=fract(52.982*fract(dot(px.yx,vec2(.06711056,.00583715))));
    vec4 sampleColor;
    if(sliced!=0){
        vec3 uv=leafUV;
        float t=clamp((uv.y-.184)*5.,0.,1.);
        vec2 lean=mix(vec2(6.1*t,-6.5*t*t),vec2(4.,-17.),smoothstep(.377,.489,uv.y));
        float dx=dot(parallax,lean);
        uv.x-=dx*shift.y;
        sampleColor=texture(crown,uv);
        if(shift.z>0.)sampleColor=mix(sampleColor,texture(crown,uv+vec3(0,0,4)),shift.z);
        if(shift.y>0.){
            uv+=vec3(dx,0.,shift.x);
            vec4 other=texture(crown,uv);
            if(shift.z>0.)other=mix(other,texture(crown,uv+vec3(0,0,4)),shift.z);
            sampleColor=mix(sampleColor,other,shift.y);
        }
        if(zenith.w>0.)sampleColor=mix(sampleColor,texture(crown,zenith.xyz),zenith.w);
        float seam=max(shift.y*(1.-shift.y),max(shift.z*(1.-shift.z),zenith.w*(1.-zenith.w)));
        float edge=.286+seam*(.459+.472*fract(dot(px,vec2(.754877666,.569840296))));
        if(sampleColor.a<edge)discard;
        sampleColor.rgb*=1.+seam*2.3*(1.-sampleColor.a);
    }else{
        sampleColor=leafUV.z>4.5?texture(leaf,vec3(leafUV.xy,1.)):
                    bark?vec4(.316,.256,.197,1.):texture(leaf,leafUV);
        if(!bark&&sampleColor.a<.39)discard;
    }
    if((mask<shift.w)!=(sliced!=0))discard;
    if(pass==2)return;
    vec3 e=eye;
    if(pass==1)e.y=2.*seaLevel-e.y;
    vec3 to=P-e;
    float d=length(to);
    // Only the third-person sight line is cleared. Shadows, the mirror and
    // neighbouring foliage retain their actual depth and normal density.
    float reach2=dot(boom,boom);
    if(reach2>0. && d*d<reach2) {
        float t=clamp(dot(to,boom)/reach2,0.,1.);
        vec3 gap=to-boom*t;
        float cover=1.-smoothstep(.4,2.6,dot(gap,gap)/(1.+.7*t));
        if(mask<cover*(1.-smoothstep(.69,1.,t)))discard;
    }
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
    float tone=.232+.536*variety.x;
    if(sliced!=0){
        // The cutout is an sRGB canopy, with transparent border texels
        // averaged by the mip filter. Restore only the lost edge energy.
        sampleColor.rgb*=.675+.351*(1.-sampleColor.a);
        vis=.69+.25*vis;
    }
    vec3 color=sampleColor.rgb*ao*mix(vec3(.692,.807,.81),vec3(1.08,.916,.676),tone);
    if(bark){
        color=sampleColor.rgb*ao*mix(vec3(.78,.827,.791),vec3(1.024,.943,.854),tone);
    }else{
        color*=variety.y<.5?vec3(.818,.935,1.192):variety.y>2.5?vec3(1.09,1.186,.891):vec3(.88,.938,.994);
    }
    if(variety.y>3.005 && variety.y<4.){
        // Fractional part of the grass ID carries dryness. It does not
        // require another texture, vertex attribute or draw call.
        float dry=smoothstep(.116,.817,fract(variety.y));
        float value=dot(color,vec3(.261,.624,.115));
        vec3 straw=value*vec3(1.38,1.145,.657);
        color=mix(color*vec3(1.212,1.062,.994),straw,dry);
        color+=mix(vec3(.046,.058,.023),vec3(.116,.096,.069),dry)*ao;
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
    if(variety.y>2.5){
        // A dark leaf base and lighter narrow tips anchor clusters in the soil.
        vec3 blade=mix(vec3(.093,.156,.064),vec3(.433,.494,.236),tone);
        color=mix(color,blade*ao,.72);
    }
    float wrap=.474+.448*l;
    vec3 key=vec3(1.,.914,.69);
    vec3 fill=vec3(.388,.491,.61);
    if(site==0){
        key=terrestrialKey(obscured);
        fill=.84*terrestrialFill(obscured)+.079*obscured;
    }
    if(bark)wrap=max(.0,l);
    vec3 lit=color*(fill*((bark?.946:.86)+.185*n.y)+vis*key*((bark?.03:.16)+.93*wrap));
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
