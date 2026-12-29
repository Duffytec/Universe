#include "swash.glsl"
float windWave(vec2 p,float crest){
    float a=sin(dot(p,vec2(.131,.092))-time*1.26);
    float b=.55*sin(dot(p,vec2(-.072,.237))-time*1.58);
    float scallop=sin(.4*p.x+.11*p.y-.46*time+.24*a)+.38*sin(1.15*p.x-time*.75);
    return (a+b)*(.146+.54*crest)+crest*(.94*scallop+.27*sin(p.y*.971+time));
}
