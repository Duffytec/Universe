// The ocean beyond the small dynamic mesh is shaded by the background at
// the analytic sea plane. Reproduce that intersection only for clear depth.
uniform vec3 rayHeight;
uniform float seaDrop;
uniform int lunarProjection;
float measured(float d,vec2 xy) {
    if(d>=1. && seaDrop>0.){
        float down=-dot(rayHeight,vec3(xy,1.));
        if(down>0.)return seaDrop/down;
    }
    // The ground-level lunar pass projects past the local horizon.
    // Undo its different clip coefficients before quantising position.
    if(lunarProjection!=0)
        return .08/max(1.e-7,(1.-d)-.0000075);
    return nearMetres/((1.-d)+d*(nearMetres/farMetres));
}
