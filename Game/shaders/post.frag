#version 330 core
#include "depth.glsl"
in vec2 uv;
out vec4 pixel;
uniform sampler2D image,depthMap;
uniform int surface;
float zAt(vec2 st){return metricZ(texture(depthMap,st).r);}
float ambientPair(vec2 d,float z){
    vec2 delta=(z-vec2(zAt(uv+d),zAt(uv-d)));
    // Opposing taps cancel the depth ramp on a flat pavement.
    float h=max(.0,delta.x+delta.y-.009*z);
    float range=max(abs(delta.x),abs(delta.y));
    return h/(h+.064*z)*(1.-smoothstep(.22,1.6,range));
}
uniform float flash,glow;
uniform vec3 immersion,waterLight;
uniform mat3 waterView;
float droplet(vec2 p) {
    vec2 id=floor(p);
    float n=fract(52.982*fract(dot(id,vec2(.0671,.00584))));
    vec2 offset=fract(n*vec2(139.26,12.58))-.5;
    float d=length((fract(p)-.5-offset*.63)*vec2(1.,.82));
    return (1.-smoothstep(.2,.91,n))*(1.-smoothstep(.04,.134,d));
}
uniform int quality;
float intensity(vec3 c){return dot(c,vec3(.26,.62,.12));}
#ifdef WET_GLASS
#include "rain.glsl"
#endif
void main(){
    vec2 d=1./vec2(textureSize(image,0));
    vec4 surfaceData=texture(image,uv);
    vec3 c=surfaceData.rgb;
    if(quality>0){
        vec3 a=texture(image,uv+d*vec2(-.68,-.68)).rgb;
        vec3 b=texture(image,uv+d*vec2( .68,-.68)).rgb;
        vec3 e=texture(image,uv+d*vec2(-.68, .68)).rgb;
        vec3 f=texture(image,uv+d*vec2( .68, .68)).rgb;
        vec2 grad=vec2(intensity(a+b-e-f),intensity(b+f-a-e));
        if(dot(grad,grad)>.018){
            vec2 line=normalize(grad)*.69*d;
            vec3 smoothC=(texture(image,uv+line).rgb+texture(image,uv-line).rgb)*.5;
            c=mix(c,smoothC,.64);
        }
        c+=max(vec3(0.),(a+b+e+f)*.25-.85)*.25;
    }
    if(quality==2 && surface!=0){
        float z=zAt(uv);
        if(z>.19 && z<64.){
            vec2 radius=d*clamp(.085/(z*d.y),2.5,15.);
            float a=ambientPair(radius*vec2(.57,.57),z)+ambientPair(radius*vec2(-.57,.57),z);
            a+=ambientPair(radius*vec2(.32,0.),z)+ambientPair(radius*vec2(0.,.32),z);
            c*=1.-.102*a*(1.-smoothstep(32.,64.,z));
        }
    }
    vec2 xy=uv*2.-1.;
#ifdef WET_GLASS
    c=rainyView(c,xy,surfaceData.a);
#endif
    if(glow>.001){
        vec2 p=xy+vec2(0.,.146);
        float r=length(p),a=atan(p.y,p.x);
        float f=sin(27.*a+2.*sin(r*6.-immersion.z*11.))+sin(74.*a-r*4.+immersion.z*8.);
        c+=glow*(.07+smoothstep(.37,1.21,r)*(.68+.084*f))*vec3(1.,.25,.066);
    }
    if(immersion.x>-.22) {
        vec3 view=waterView*vec3(xy,1.);
        vec3 dir=normalize(view);
        float wet=smoothstep(-.082,.087,immersion.x-.103*view.y);
        // Red light is absorbed first. Preserve near objects against the
        // distant scattering colour, even when the view is below the crest.
        float z=min(68.,zAt(uv)*length(view));
        bool sky=z>62.;
        if(dir.y>.018)z=min(z,max(.05,immersion.x)/dir.y);
        float sun=smoothstep(-.13,.37,waterLight.y);
        float level=mix(.24,1.,sun)*exp(-.038*max(.0,immersion.x));
        float time=immersion.z;
        vec2 drift=.0025*vec2(sin(uv.y*31.+time*2.55),cos(uv.x*26.+time*2.68));
        vec3 transmission=exp(-vec3(.241,.084,.054)*z);
        vec3 caustics=texture(image,uv+drift).rgb*(.78+.12*sin(uv.y*11.+time));
        vec3 scatter=vec3(.009,.165,.19)*(.55+.65*uv.y+.12*sin(uv.x*6.3+time));
        scatter+=vec3(.016,.078,.087)*pow(smoothstep(.52,1.,uv.y),2.);
        scatter*=mix(.57,1.,level)*(.95+.52*dir.y);
        float beam=max(.0,dot(waterLight,dir))*smoothstep(-.16,.24,dir.y);
        vec2 t=dir.xz/max(.51,.8+dir.y);
        float shaft=.64+.13*sin(25.*t.x+5.*sin(2.*t.y+.63*time))+.23*cos(56.*t.x+1.7*sin(time+t.y*7.));
        scatter+=vec3(.062,.286,.323)*level*pow(beam,4.)*shaft;
        if(!sky) {
            float grit=sin(5.7*dir.x*z+time+1.89*sin(dir.y*z*6.-time));
            float caustic=smoothstep(.62,.99,grit)*smoothstep(.41,1.,cos(dir.z*z*4.7+time));
            caustics+=caustic*level*vec3(.047,.126,.093);
        }
        c=mix(c,transmission*caustics+scatter*(1.-transmission),wet);
    }
    if(immersion.y>.002 && immersion.x<.09){
        vec2 p=uv*vec2(22.,12.);
        float drop=droplet(p+vec2(0.,immersion.z*.29))+.51*droplet(2.17*p+immersion.z*.37);
        c=mix(c,texture(image,uv+vec2(.0035,-.013)*drop).rgb+.115*drop,
              clamp((.06+drop)*immersion.y,0.,1.));
    }
    c*=1.046-.077*dot(xy,xy);
    c=(c-.44)*1.058+.44;
    c+=vec3(.48,.85,1.)*flash*(.32+.5*dot(xy,xy));
    c+=(fract(52.982*fract(dot(gl_FragCoord.xy,vec2(.0671,.00584))))-.5)*.004;
    pixel=vec4(c,1.);
}
