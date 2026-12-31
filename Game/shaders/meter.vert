#version 330 core
#include "depth.glsl"
#include "measurement.glsl"
#include "parking.glsl"
uniform vec2 tangent;
uniform sampler2D depthMap;
uniform vec2 target;
out vec2 distances;
void main(){
    // Each invocation writes two distances via transform feedback. No
    // readback or conversion of the scene depth attachment is required.
    vec2 uv=clamp(.5*target+.5,vec2(.001),vec2(.999));
    distances=vec2(measured(textureLod(depthMap,vec2(.5),0.).r,vec2(.0)),
                   measured(textureLod(depthMap,uv,0.).r,target));
    if(parking.x>0.){
        // Densify the middle (thin, distant bumper trims), while keeping
        // the same 32-lane readback for the entire swept path.
        float close=256.;
        for(int j=0;j<128;++j){
            float x=(float(gl_VertexID)+(float(j/64)+.5)*.5)/16.-1.;
            x*=.27+.73*abs(x);
            vec2 q=vec2(.5+.5*x,(float(j%64)+.25+.5*float(gl_VertexID%2))/64.);
            vec2 source=2.*q-1.;
            float m=measured(textureLod(depthMap,q,0.).r,source);
            vec3 p=bumperPoint(source,m,tangent);
            if(inWay(p,course(p.xz)))close=min(close,p.z);
        }
        distances.x=close;
    }
    gl_Position=vec4(0.,0.,0.,1.);
}
