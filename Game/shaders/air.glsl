// Ground-intersecting and grazing rays have different endpoints, even for
// neighbouring pixels. Table halves meet at the geometric horizon, without
// ever filtering one solution into the other. Distances are in kilometres.
uniform sampler2D airProfile,cityLight;
const float ER=6371., ATM=6471.;
vec4 columns(float altitude,float mu,bool hit){
    float h=clamp(altitude,0.,100.);
    float horizon=-sqrt(h*(2.*ER+h))/(ER+h);
    float a=hit?1.-sqrt(saturate((horizon-mu)/(1.+horizon))):
                   sqrt(saturate((mu-horizon)/(1.-horizon)));
    vec2 st=vec2(((hit?.5:160.5)+159.*a)/320.,(.5+159.*sqrt(h*.01))/160.);
    return textureLod(airProfile,st,0.);
}
const vec3 rayleigh=vec3(.005802,.013558,.0331);
const vec3 absorption=vec3(.000650,.001881,.000085);
vec3 extinction(vec3 col){
    return rayleigh*col.x+vec3(.00444*col.y)+absorption*col.z;
}
uniform sampler2DArray overflight;
uniform int selene;
uniform mat3 portAxes;
vec4 localCoast(vec3 loc, vec3 background, float distance) {
    if(selene>=0)return vec4(background,0.);
    vec3 q=transpose(portAxes)*loc;
    if(q.y<.99996)return vec4(background,0.);
    vec2 p=q.xz*6371000.;
    float metres=max(abs(p.x),abs(p.y));
    if(metres>32760.)return vec4(background,0.);
    float lod=clamp(floor(log2(max(1.,metres/500.))*.5)+1.,1.,3.);
    if(metres<500.)lod=0.;
    float extent=512.*exp2(lod*2.);
    float blur=max(.0,log2(distance*1000.*fov.y/(resolution.y*exp2(lod*2.))));
    vec4 a=textureLod(overflight,vec3(.5+p/(extent*2.),lod),blur);
    vec4 b=vec4(background,0.);
    if(lod<3.)b=textureLod(overflight,vec3(.5+p/(extent*8.),lod+1.),max(0.,blur-2.));
    vec4 cache=mix(a,b,smoothstep(.68,.97,metres/extent));
    float cover=smoothstep(.02,.16,cache.a);
    cache.rgb=mix(mix(cache.rgb,background,.334),cache.rgb,cover);
    return cache;
}
// Longitude wavelengths are integral so the antimeridian is continuous.
// Scale short detail with orbital footprint; don't project a sphere onto
// a slanted plane, which stretches cloud bands near its tangent.
vec3 cloudCover(vec3 loc,float distance,float cosine,float lit){
    vec2 st=sphereUV(loc);
    float footprint=distance/(1.+cosine*5.)/resolution.y;
    float field=cloudMask(st,max(0.,log2(max(.01,footprint))));
    vec2 drift=.16*weather.xz;
    vec2 macro=st*vec2(19.,9.5)+drift*.1;
    float low=fb(macro);
    vec2 warp=(textureLod(noiseMap,st*vec2(46.,23.)+drift*.25,0.).rg-.5);
    vec2 uv=st*vec2(251.,125.5)+warp.y*vec2(.15,.083)+drift;
    float small=smoothstep(.15,.85,abs(loc.y));
    vec2 polar=loc.zx*40.+warp.y*.129+drift;
    // A coarser coverage field groups many cells into a coherent front.
    float bridge=fb(st*vec2(72.,36.)+.069*low+drift*.34);
    float group=.28*low+.23*bridge+.49*field;
    float a=mix(fb(uv),fb(polar),small);
    float b=fb(uv*3.+a*.043);
    float fine=1.-smoothstep(.18,1.15,footprint);
    float c=mix(.5,fb(uv*9.+b*.038),fine);
    float edge=mix(.5,fb(uv*25.+c*.035),fine);
    float body=.28*a+.24*b+.15*c+.08*edge+.25*bridge;
    float density=body+.34*(group-.362);
    float cover=smoothstep(.472,.609,density);
    vec3 l=toGeo*solarAxis;
    vec3 east=normalize(vec3(-loc.z,.000001,loc.x)), north=cross(east,loc);
    vec2 dir=vec2(dot(east,l),dot(north,l));
    vec2 shadeUV=uv+dir*.0028;
    float neighbor=fb(shadeUV);
    float shade=.5*(neighbor-a)+.34*(fb(shadeUV*3.+neighbor*.043)-b);
    float glint=saturate(.53-2.8*shade+.78*(edge-.46)+.28*(low-.5));
    float high=smoothstep(.55,.743,.74*fb(st*vec2(126.,136.)+.15*low+drift*.6)+.26*c+.12*(field-.23));
    return vec3(cover,.54+.64*glint+.18*cover,high*.38);
}
// VIIRS intensities select the lit districts. The sub-pixel grain and
// narrow road structure are artistic detail below the satellite resolution.
vec3 streetLights(vec2 st,float lod,float metres, float coverage) {
    float lamps=textureLod(cityLight,st,lod).r;
    float glow=textureLod(cityLight,st,lod+2.3).r;
    if(lamps<.009&&coverage<.001)return vec3(.876,.31,.102)*glow*.095;
    float field=smoothstep(.009,.66,lamps);
    vec2 p=st*vec2(12288.,6144.);
    vec2 grid=floor(p);
    vec3 seed=texelFetch(noiseMap,ivec2(grid)&ivec2(511),0).rgb;
    vec2 jitter=(seed.xz-.5)*.59;
    vec2 delta=fract(p)-.5-jitter;
    float d=clamp(metres/3260.,.037,1.);
    float area=.0022+.28*d*d;
    float dotLight=exp(-dot(delta,delta)/area)*(.04/area);
    vec2 cluster=fract(p*3.)-.5;
    vec3 secondary=texelFetch(noiseMap,ivec2(floor(p*3.))&ivec2(511),0).rgb;
    cluster-=(secondary.xy-.5)*.63;
    float glint=exp(-dot(cluster,cluster)/(.011+d*d))*.038/(.011+d*d);
    float streets=textureLod(noiseMap,st*vec2(161.,80.5),0.).g;
    float lines=pow(saturate(1.-3.*abs(streets-.483)),13.);
    float lit=smoothstep(.02,.614,lamps);
    float windows=(.036+.42*dotLight+.52*glint+.73*lines)*saturate(secondary.r+.25);
    float density=mix(windows,.52,smoothstep(1350.,4300.,metres));
    vec3 col=mix(vec3(1.,.495,.161),vec3(.83,.917,1.),pow(secondary.b,3.));
    return vec3(.894,.303,.101)*glow*.064+col*density*(.28*sqrt(lamps)+.74*lit+.47*coverage);
}
vec3 earthRadiance(vec3 d,vec3 rel,float b,float t) {
    float factor=ER/rad;
    b*=factor;t*=factor;
    if(b>ATM||t<=-sqrt(max(0.,ATM*ATM-b*b)))return solar(d);
    float entry=max(0.,t-sqrt(max(0.,ATM*ATM-b*b)));
    vec3 origin=-rel*factor+d*entry;
    float r=length(origin);
    vec3 start=origin/r;
    float mu=dot(start,d),height=max(0.,r-ER);
    bool hit=t>0.&&b<=ER;
    vec4 profile=columns(height,mu,hit);
    vec3 depth=extinction(profile.xyz);
    vec3 T=exp(-depth);
    vec3 samplePoint=origin+d*profile.w;
    float columnHeight=max(0.,length(samplePoint)-ER);
    vec3 above=normalize(samplePoint);
    float muS=dot(above,solarAxis);
    float horizon=-sqrt(columnHeight*(2.*ER+columnHeight))/(ER+columnHeight);
    vec3 lightDepth=extinction(columns(columnHeight,muS,false).xyz);
    vec3 direct=exp(-lightDepth)*smoothstep(horizon-.021,horizon+.029,muS);
    float day=smoothstep(-.18,.18,muS);
    if(hit&&muS<-.225){
        float z=t-sqrt(max(0.,ER*ER-b*b));
        vec3 n=normalize(origin+(z-entry)*d);
        if(dot(n,solarAxis)<-.186){
            // No direct sunlight. A single cloud lookup is enough to veil
            // the night lights. Skip daylight albedo and all lit-cloud taps.
            vec3 loc=toGeo*n;
            vec2 st=sphereUV(loc);
            float inc=max(0.,-dot(d,n));
            float lod=max(0.,log2(max(.01,z/(2.+inc*10.)*1.65/resolution.y)));
            float roof=localCoast(loc,vec3(0.),z).a;
            float land=textureLod(coast,st,lod).r;
            float cloud=cloudMask(st,lod);
            vec3 radiance=vec3(.012,.028,.069)+land*vec3(.008,.014,.026);
            radiance+=streetLights(st,lod,z*2000.*fov.y/resolution.y,roof)*(1.-.78*cloud);
            radiance+=vec3(.016,.023,.044)*cloud;
            return radiance*T+vec3(.009,.027,.051)*(1.-T);
        }
    }
    float angle=dot(d,solarAxis);
    float phase=.75+.75*angle*angle;
    // A forward Mie lobe; broad fill approximates multiple scattering.
    float mie=.51*inversesqrt(pow(max(.057,1.5476-1.48*angle),3.));
    vec3 molecular=phase*rayleigh*profile.x;
    vec3 aerosol=vec3(.003996*profile.y*(.36+mie));
    vec3 incoming=(direct+.116*day)*(molecular+aerosol)/max(depth,vec3(.00001));
    vec3 sky=(1.-T)*incoming;
    vec3 mist=vec3(.055,.147,.329)*day*(1.-T.r);
    vec3 spaceTint=vec3(.006,.019,.042);
    vec3 result;
    if(hit){
        float distance=max(0.,t-sqrt(max(0.,ER*ER-b*b)));
        vec3 n=normalize(origin+(distance-entry)*d);
        vec3 loc=toGeo*n;
        float sunlit=dot(n,solarAxis);
        float illum=smoothstep(-.08,.08,sunlit);
        float incidence=max(.0,-dot(d,n));
        vec2 st=sphereUV(loc);
        float lod=max(0.,log2(max(.01,distance/(2.+incidence*10.)*1.65/resolution.y)));
        float land=textureLod(coast,st,lod).r;
        vec3 albedo=mapColor(2,st,lod);
        vec3 regional=textureLod(earthRaster,st,lod).rgb;
        vec2 patch=loc.zx+loc.y*vec2(.23,.72);
        float rough=.62*fb(patch*94.)+.38*fb(patch*428.);
        vec3 terrain=mix(albedo,regional*.96,.19)*(.74+.48*rough);
        float glint=pow(max(0.,dot(reflect(d,n),solarAxis)),148.);
        vec3 sea=vec3(.012,.083,.173)*(.82+.44*rough)+albedo*.34;
        sea+=vec3(.945,.842,.653)*glint*(.38+.58*rough);
        vec3 surface=mix(sea,terrain,land);
        vec4 local=localCoast(loc,surface,distance);
        surface=local.rgb;
        surface*=vec3(1.02,1.,.96)*(.036+illum*(.32+.96*sqrt(max(.0,sunlit))));
        vec3 night=vec3(.007,.016,.034)+land*vec3(.005,.009,.016);
        float lit=1.-smoothstep(-.17,.067,sunlit);
        surface+=night*1.76;
        if(lit>.001)surface+=lit*streetLights(st,lod,distance*2000.*fov.y/resolution.y,local.a);
        vec3 cloud=vec3(0.);
        float cr=ER+1.79;
        if(length(rel)*factor>cr){
            float tc=t-sqrt(max(0.,cr*cr-b*b));
            vec3 nc=normalize(origin+d*(tc-entry));
            cloud=cloudCover(toGeo*nc,tc,incidence,sunlit);
            cloud.x*=smoothstep(1.82,2.94,length(rel)*factor-ER);
            cloud.z*=smoothstep(5.,12.,length(rel)*factor-ER);
        }
        vec3 cloudRGB=vec3(.97,.982,1.)*cloud.y*(.089+illum*(.41+.79*sqrt(max(0.,sunlit))));
        cloudRGB=mix(cloudRGB,cloudRGB*vec3(1.46,.90,.57),1.-smoothstep(-.01,.18,sunlit));
        surface=mix(surface,cloudRGB,cloud.x*.93);
        surface=mix(surface,cloudRGB,cloud.z);
        // Above the first few kilometres there is less air between the
        // observer and cloud top than between the observer and the ocean.
        vec3 surfaceT=pow(T,vec3(1.-.27*cloud.x));
        float air=1.-smoothstep(10.,41.,length(rel)*factor-ER);
        sky*=mix(.39,.92,air);
        result=surface*surfaceT+sqrt(max(vec3(0.),sky))*vec3(.53,.67,.85)+.43*mist;
        result+=vec3(.042,.139,.349)*illum*pow(1.-incidence,7.);
    }else{
        float night=1.-smoothstep(-.21,.05,muS);
        float stars=mix(smoothstep(8.,46.,height),1.,night);
        vec3 background=solar(d);
        float glare=smoothstep(.97,.9999,angle);
        vec3 space=background*mix(stars,1.,glare);
        vec3 scattered=sqrt(max(vec3(0.),sky))*vec3(.77,.863,1.04)+mist;
        result=space*T+scattered+spaceTint*(1.-T);
    }
    return result;
}
