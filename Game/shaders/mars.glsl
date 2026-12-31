// Martian dust in display space. Optical depth integrates a vertical
// exponential profile analytically between two heights (kilometres).
float dustColumn(float distanceKm,float h0,float h1){
    vec2 e=exp(-max(vec2(-9.),vec2(h0,h1))*(1./10.8));
    float column=abs(h1-h0)>.05?abs((e.x-e.y)*10.8/(h1-h0)):.5*(e.x+e.y);
    return .040*distanceKm*column;
}
vec3 ochreSky(float up,float zenith,float mu){
    float light=smoothstep(-.129,.135,zenith);
    float evening=1.-smoothstep(.04,.39,zenith);
    float nearSun=1.-clamp(mu,0.,1.);
    float halo=exp(-nearSun*5.7);
    float aureole=exp(-nearSun*27.);
    // Larger dust grains scatter a blue forward lobe towards the setting
    // Sun. The warmer diffuse component remains visible away from it.
    vec3 air=mix(vec3(.883,.697,.536),vec3(.863,.50,.299),evening*.7);
    air*=1.-.105*smoothstep(.01,.36,up);
    air*=.82+.18*smoothstep(-.41,.9,mu);
    vec3 blue=vec3(.48,.665,.795)+vec3(.174,.148,.137)*aureole;
    air=mix(air,blue,evening*(.62*halo+.38*aureole));
    air+=vec3(.155,.16,.161)*aureole*(1.-evening);
    return vec3(.007,.010,.016)+air*light*mix(.78,1.,smoothstep(.035,.36,zenith));
}
vec3 airOverMars(vec3 rgb,float distanceKm,float startHeight,float endHeight,vec3 ray,vec3 surface,vec3 light){
    float mu=dot(light,ray);
    float zenith=dot(surface,light);
    float loft=dot(-ray,surface);
    float tau=dustColumn(distanceKm,startHeight,endHeight);
    float dust=1.-exp(-tau);
    float horizon=1.-smoothstep(.03,.54,loft);
    float fromOrbit=smoothstep(9.,71.,startHeight);
    vec3 air=ochreSky(ray.y,zenith,mu);
    air*=mix(1.,.53+.43*horizon,fromOrbit);
    return mix(rgb,air,dust);
}
vec3 marsAlbedo(vec3 albedo) {
    float value=dot(albedo,vec3(.32,.55,.13));
    return mix(albedo,vec3(1.14,.846,.612)*value,.42);
}
