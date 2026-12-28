// Keep the sea, land, horizon and streets on one daylight curve. The
// exaggerated local aerosol density falls off outside the first kilometre.
float groundMist(float distanceM,float altitude){
    float h=max(0.,altitude);
    float extinction=.000204+.000119*exp(-distanceM*.0018);
    float density=mix(.65,1.,exp(-.00037*h));
    float scatter=1.-exp(-distanceM*extinction*density);
    return max(scatter,smoothstep(12800.,19200.,distanceM));
}
vec3 groundAir(vec3 ray,vec3 key,float day,float warm){
    float cosine=max(0.,dot(ray,key));
    float arc=cosine*cosine;
    arc*=arc*cosine;
    vec3 clearSky=mix(vec3(.057,.091,.168),vec3(.747,.831,.871),day);
    clearSky+=vec3(.26,.20,.126)*arc*day;
    vec3 duskBand=vec3(.892,.401,.185)+vec3(.479,.271,.117)*arc;
    return mix(clearSky,duskBand,warm*(.72+.24*arc));
}
