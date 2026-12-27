// The anchor phases are evaluated in double precision on the CPU. The
// renderer and the hydrostatic probes see the same travelling wave packets
// even when the local coordinate origin moves by kilometres.
uniform vec3 oceanPhase,oceanWarp;
vec3 surfacePhases(vec2 p){
    vec2 w=vec2(.126*p.x-.078*p.y,.079*p.x+.197*p.y)+oceanWarp.xy;
    vec2 c=sin(w);
    return oceanPhase+vec3(dot(p,vec2(.64,.32))+1.74*c.x+.82*c.y,
        dot(p,vec2(-.43,1.43))+2.26*c.y-.77*c.x,
        dot(p,vec2(.17,.06))+.63*sin(.045*p.x-.033*p.y+oceanWarp.z));
}
