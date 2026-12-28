#version 330 core
in vec2 position;
flat in vec2 state;
uniform float illumination;
uniform bool micro;
out vec4 pixel;
const float pi=3.14159265;
// Integral of a binary shutter with two blades per revolution.
float swept(float x,float halfAngle) {
    float t=x+halfAngle;
    return floor(t/pi)*(2.*halfAngle)+min(mod(t,pi),2.*halfAngle);
}
void main(){
    if(abs(state.y)<70.) discard;
    float r=length(position);
    float aa=clamp(fwidth(r),.00035,.019);
    if(r>.189+aa)discard;
    float w=mix(.008,.019,smoothstep(.009,.051,r))-.007*smoothstep(.060,.174,r)-.004*smoothstep(.176,.189,r);
    float a=asin(clamp(w/max(r,.009),.012,.99));
    float sweep=clamp(abs(state.y)*.0056,.0001,7.);
    float ang=atan(position.y,position.x+.000001)+state.x-sign(state.y)*sweep*.5-.029;
    float arc=max(sweep,aa/max(.02,r));
    float t=(swept(ang+.5*arc,a)-swept(ang-.5*arc,a))/arc;
    float line=1.-smoothstep(.189-aa,.189+aa,r);
    float hub=1.-smoothstep(.016-aa,.016+aa,r);
    float tip=smoothstep(.170-aa,.173+aa,r);
    float outer=smoothstep(.179-aa,.184+aa,r);
    vec3 blade=mix(vec3(.032,.044,.061),vec3(1.,.465,.093),tip);
    if(micro) blade=vec3(.791,.827,.933);
    vec3 colour=mix(blade,vec3(.456,.535,.58),hub)*illumination;
    float cover=mix(clamp(t*(1.1+.45*tip),0.,1.),1.,hub);
    // Filled tip cap and central bolts stay visible at speed.
    cover+=.043*outer*smoothstep(.4,2.,sweep);
    pixel=vec4(colour,min(1.,cover)*line);
}
