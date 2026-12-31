// The Earth view shares one frame across water, canopies, streets, the
// vehicle hull and their mirror passes. XY is a wrapped coordinate at
// the *actual* eye, before the floating origin or the mirror transform.
// Z is distance to cloud base in metres, W the local condensation level.
uniform vec4 cloudBank;
uniform vec4 airMass; // sky coverage, aerosol, estuary mix, layer visibility
const float bankWidth=57344.;
// Stable positive root of the ray / spherical cloud shell quadratic,
// ignoring h^2/R^2. It stays well behaved on the grazing horizon.
float toShell(float height,float up){
    return 2.*height/(up+sqrt(up*up+max(.0000001,height*(2./6371008.8))));
}
// Periodic oblique octaves. Use integer coefficients so a phase wrap
// cannot jump the detail or cast shadow.
vec2 bankDetail(vec2 p){return mat2(3.,2.,-2.,3.)*p+vec2(.252,.792);}
float bankDensity(vec2 p,float mip){
    return .754*textureLod(noiseMap,p,mip).g+.246*textureLod(noiseMap,bankDetail(p),mip+.48).g;
}
float shadowCloud(vec3 offset,vec3 light){
    if(airMass.w<=0.||light.y<=.005)return 0.;
    float h=max(0.,cloudBank.z+285.-offset.y);
    float t=toShell(h,light.y);
    vec2 p=cloudBank.xy+(offset.xz+light.xz*t)/bankWidth;
    float mass=bankDensity(p,.45);
    return airMass.w*smoothstep(.005,.081,light.y)*smoothstep(0.,319.,h)*
        smoothstep(cloudBank.w-.068,cloudBank.w+.106,mass);
}
vec3 terrestrialKey(float obscured){
    return vec3(1.,.929,.818)*(1.-.899*obscured);
}
vec3 terrestrialFill(float obscured) {
    // Open shade, atmospheric diffusion and ground bounce. The foliage
    // and PBR passes use the same factors on their own linear scales.
    return mix(vec3(.496,.591,.705),vec3(.782,.831,.892),.32*airMass.x+.68*obscured);
}
float groundMist(float distanceM,float altitude){
    float h=max(0.,altitude);
    float extinction=(.000172+.000117*exp(-distanceM*.0018))*(1.+1.21*airMass.y);
    float density=mix(.55,1.,exp(-.00037*h));
    float scatter=1.-exp(-distanceM*extinction*density);
    return max(scatter,smoothstep(12800.,19200.,distanceM));
}
vec3 skyHaze(vec3 ray,vec3 key,float day,float warm){
    float cosine=max(0.,dot(ray,key));
    float arc=cosine*cosine;
    arc*=arc*cosine;
    float fog=airMass.y*airMass.w;
    vec3 clearSky=mix(vec3(.057,.091,.168),mix(vec3(.787,.846,.884),vec3(.738,.755,.757),fog),day);
    clearSky+=vec3(.241,.185,.116)*arc*day*(1.-fog);
    vec3 duskBand=vec3(.892,.401,.185)+vec3(.479,.271,.117)*arc;
    duskBand=mix(duskBand,vec3(.449,.409,.398)+vec3(.253,.172,.139)*arc,fog);
    return mix(clearSky,duskBand,warm*(.72+.24*arc));
}
// All rays meeting Earth's geometric horizon use this same shoulder.
// Apply it once, after blending the sky or before mixing distant fog.
vec3 shoulder(vec3 c) {
    vec3 knee=max(c-.834,vec3(0.));
    return c-knee*knee/(knee+.178);
}
vec3 groundAir(vec3 ray,vec3 key,float day,float warm){
    return shoulder(skyHaze(ray,key,day,warm));
}
