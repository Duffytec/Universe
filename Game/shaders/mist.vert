#version 330 core
#include "depth.glsl"
uniform vec3 eye,tide;
uniform float seaLevel,time;
uniform sampler2D earthRaster;
uniform mat3 camera;
uniform vec2 fov;
out vec2 local;
out float thickness,seed;
#include "waves.glsl"
float hash(float x){return fract(sin(x*127.1)*43758.54);}
void main(){
    // A finite sheet of crest spray. No particles or per-frame state on the CPU.
    vec2 corners[6]=vec2[6](vec2(-1,-1),vec2(1,-1),vec2(1,1),vec2(-1,-1),vec2(1,1),vec2(-1,1));
    local=corners[gl_VertexID];
    float i=float(gl_InstanceID);
    seed=hash(i+75.1);
    float life=fract(time*(.54+.16*hash(i+4.))+seed*1.923);
    float x=(i-191.5)*1.53+hash(i)*2.+life*2.17;
    // Invert z - (57-z)^2/53 on the shoaling branch. The seaward
    // spray and the bore at the shoreline move with the actual crest.
    bool shore=gl_InstanceID>=384;
    if(shore){
        life=fract(time*(1.67+seed*.39)+1.333*seed);
        x=(i-511.5)*.255+1.91*(hash(i+4.)-.5)+life*.47;
    }
    float arrival=tide.x-meander(x);
    float lag=max(0.,57.-arrival);
    float z=arrival+lag-26.5*(sqrt(1.+lag*(4./53.))-1.);
    float slow=1./(1.+2.*max(0.,57.-z)/53.);
    if(shore){
        // Trace the advancing edge with two cheap local slope estimates.
        z-=(41.+9.*hash(i))*slow;
        for(int j=0;j<2;++j){
            vec2 p=vec2(x,z);
            float wet=seaLevel+tide.y*coast(p)-textureLod(earthRaster,p/514.+.5,0.).r;
            z-=clamp(wet*.84,-4.5,4.5);
        }
        z+=1.77*(seed-.5)-life*1.37;
    }else z+=slow*(life*life*10.-1.1);
    vec2 at=vec2(x,z);
    float amount=coast(at);
    float h=seaLevel+tide.y*amount+windWave(at,amount);
    float weight=smoothstep(.38,.92,amount);
    float lift=5.55*life-1.46*life*life;
    float r=(.7+seed*2.58)*(1.+.59*life);
    if(shore){
        float depth=h-textureLod(earthRaster,at/514.+.5,0.).r;
        weight=smoothstep(-1.9,.67,depth)*(1.-smoothstep(2.,7.1,depth))
               *smoothstep(.009,.13,amount)*smoothstep(-256.,-158.,tide.x)*(1.-smoothstep(30.,104.,tide.x));
        r=(.21+seed*.72)*(.56+.7*life);
        lift=(2.45+1.3*seed)*life-2.14*life*life;
    }
    vec3 pos=vec3(x,h+lift,z);
    vec3 view=transpose(camera)*(pos-eye);
    view.xy+=local*vec2(r*1.32,r);
    gl_Position=vec4(view.xy/fov,linearClip(view.z),view.z);
    thickness=smoothstep(.0,.12,life)*(1.-smoothstep(.31,1.,life))*
        weight*smoothstep(4.,41.,tide.y)*(1.-smoothstep(157.,546.,tide.x))*
        (shore?smoothstep(1.,6.,view.z):smoothstep(12.,44.,view.z));
    if(thickness<.002)gl_Position=vec4(2.,2.,2.,1.);
}
