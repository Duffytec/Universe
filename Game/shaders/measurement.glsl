// The ocean beyond the small dynamic mesh is shaded by the background at
// the analytic sea plane. Reproduce that intersection only for clear depth.
uniform vec3 rayHeight;
uniform float seaDrop;
float measured(float d,vec2 xy) {
    if(d>=1. && seaDrop>0.){
        float down=-dot(rayHeight,vec3(xy,1.));
        if(down>0.)return seaDrop/down;
    }
    return nearMetres/((1.-d)+d*(nearMetres/farMetres));
}
