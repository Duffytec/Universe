#version 330 core
in vec2 uv;
out vec4 pixel;
uniform sampler2D image,depthMap;
uniform int surface;
float zAt(vec2 st){return .080003/(1.00003637-texture(depthMap,st).r);}
float ambientPair(vec2 d,float z){
    vec2 delta=(z-vec2(zAt(uv+d),zAt(uv-d)));
    // Opposing taps cancel the depth ramp on a flat pavement.
    float h=max(.0,delta.x+delta.y-.009*z);
    float range=max(abs(delta.x),abs(delta.y));
    return h/(h+.064*z)*(1.-smoothstep(.22,1.6,range));
}
uniform float flash;
uniform int quality;
float intensity(vec3 c){return dot(c,vec3(.26,.62,.12));}
void main(){
    vec2 d=1./vec2(textureSize(image,0));
    vec3 c=texture(image,uv).rgb;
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
    c*=1.046-.077*dot(xy,xy);
    c=(c-.44)*1.058+.44;
    c+=vec3(.48,.85,1.)*flash*(.32+.5*dot(xy,xy));
    c+=(fract(52.982*fract(dot(gl_FragCoord.xy,vec2(.0671,.00584))))-.5)*.004;
    pixel=vec4(c,1.);
}
