#version 330 core
// Transform feedback, run only on a change to the active damaged shell.
// Input is the immutable mesh, in normalized part coordinates. Both
// metal and glazing use the same metric displacement field, irrespective
// of their different pivots and index levels.
layout(location=0) in vec3 local;
layout(location=1) in vec3 normal;
layout(location=7) in vec3 painted;
uniform vec3 origin,extent,partCentre,partSpan;
uniform vec4 ends,sides;
uniform int singleBody;
out vec3 pressed;
flat out uvec2 coating;

vec3 press(vec3 v,out float mark) {
    vec3 p=partCentre+.5*v*partSpan;
    vec3 h=2.*(p-origin)/extent;
    vec2 endPair=h.z<0.?ends.xy:ends.zw;
    vec2 sidePair=h.x<0.?sides.xy:sides.zw;
    float nose=mix(endPair.x,endPair.y,smoothstep(-.58,.58,h.x));
    float door=mix(sidePair.x,sidePair.y,smoothstep(-.43,.43,h.z));
    float x=abs(h.x),z=abs(h.z);
    float low=1.-smoothstep(.82,1.68,p.y);
    // Single-piece meshes include the tyre/track and contact patch.
    // Keep the lower running gear fixed, allowing the panels above
    // the axle line to take a bounded crease.
    float guard=singleBody!=0?smoothstep(.029,.226,.5+.5*h.y):1.;
    if(singleBody!=0)low=1.-smoothstep(.475,.91,.5+.5*h.y);
    float cap=guard*nose*smoothstep(.48,.974,z)*low;
    float rail=guard*door*smoothstep(.30,.709,x)*(1.-smoothstep(.52,1.43,p.y))
               *(1.-smoothstep(.44,.897,z));
    // Allow the bonnet and boot lid to fold up, keeping the rigid
    // lamp/bumper envelope outside the rolling radius of the tyres.
    float buckle=sin(17.6*p.z+1.67*p.x+.45*sin(10.*p.x));
    float crease=sin(p.y*17.1+p.z*3.02+.85*p.x);
    float ridge=1.-abs(crease);
    float arch=smoothstep(.58,.84,x)*(1.-smoothstep(.12,.53,abs(abs(p.z)-1.395)))
               *(1.-smoothstep(.58,.77,p.y));
    float seam=1.-abs(buckle);
    vec3 d;
    d.z=-sign(h.z)*cap*(.355+.021*crease+.013*buckle)*(1.-.28*x*x)*(1.-.56*arch);
    d.y=cap*(.064+.047*buckle+.024*seam)*smoothstep(.37,.805,p.y);
    d.y+=rail*.018*crease;
    d.x=h.x*cap*.052-sign(h.x)*rail*(.121+.018*crease+.010*buckle)*(1.-.85*arch);
    mark=max(cap*(.58+.42*seam),rail*(.57+.43*ridge));
    return v+2.*d/partSpan;
}
uint bytes(ivec3 v) {
    uvec3 b=uvec3(v)&uvec3(255u);
    return b.x|(b.y<<8u)|(b.z<<16u);
}
void main() {
    float wear,unused;
    pressed=press(local,wear);
    vec3 n=normal;
    vec3 paint=painted;
    if(wear>.0001){
        // Differentiate the same field in the two tangent directions.
        // No adjacency lists, normal-map edits or split UV seams.
        vec3 t=.0019*normalize(cross(n,abs(n.y)<.82?vec3(0,1,0):vec3(1,0,0)));
        vec3 a=press(local+t,unused)-pressed;
        vec3 b=press(local+cross(n,t),unused)-pressed;
        vec3 q=cross(a,b);
        if(dot(q,q)>1.e-16) n=normalize(q);
        paint*=1.-.53*smoothstep(.12,.94,wear);
    }
    coating=uvec2(bytes(ivec3(round(n*127.))),bytes(ivec3(round(paint*255.))));
    gl_Position=vec4(pressed,1.);
}
