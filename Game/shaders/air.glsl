// Ground-intersecting and grazing rays have different endpoints, even for
// neighbouring pixels. Table halves meet at the geometric horizon, without
// ever filtering one solution into the other. Distances are in kilometres.
uniform sampler2D airProfile;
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
// Footprints and heights are kilometres. A nadir pixel subtends 2*tan(fov/2)/h.
// Near the limb widen the filter along the grazing ray. Advect the optical
// field in Earth coordinates, including the high-frequency detail.
float footprintKm(float range,float cosine){
    return range*(2.*fov.y/resolution.y)/(.19+.81*cosine);
}
float noiseAt(vec2 st,float lod){
    return textureLod(noiseMap,st,clamp(lod,0.,9.)).g;
}
vec2 tufts(vec2 p,float mip,float field) {
    // All multipliers give whole turns in longitude. The same detail repeats
    // at the dateline and when the cloud clock is wrapped.
    float ridge=noiseAt(.25*p,mip-2.);
    float body=noiseAt(p+.13*ridge,mip);
    float billow=noiseAt(p*3.75+body*.177,mip+1.9);
    float flake=noiseAt(p*12.5+billow*.049,mip+3.65);
    float ripple=(ridge-.5)*.22+(body-.5)*.52+(billow-.5)*.43+(flake-.5)*.30;
    // Below MODIS resolution separate translucent veils from opaque cumulus.
    float threshold=.152-.325*field;
    float plume=smoothstep(threshold-.064,threshold+.089,ripple);
    float column=.45*field+plume*(.41+.22*field);
    return vec2(column,.35*(billow-.5)+.34*(flake-.5));
}
vec3 cloudCover(vec3 loc,vec3 below,float km,float lit){
    vec2 st=sphereUV(loc);
    float eastKm=max(.07,length(loc.xz));
    float lod=log2(max(.001,.1023*km*inversesqrt(eastKm)));
    float field=blueMarble(st,lod);
    float detail=1.-smoothstep(1.25,10.,km);
    float column=field;
    float sculpt=0.;
    if(detail>.001){
        // Avoid a degenerate projection on the launch path. Use a periodic
        // cylinder at low latitudes and tangent coordinates over each pole.
        float polar=smoothstep(.72,.87,abs(loc.y));
        vec2 tuftsAt=vec2(0.);
        float mip=log2(max(.001,km*4.18));
        if(polar<1.)tuftsAt=tufts((st-vec2(cloudPhase,0.))*vec2(320.,160.),mip,field);
        if(polar>0.){
            float a=6.28318531*cloudPhase;
            vec2 q=mat2(cos(a),-sin(a),sin(a),cos(a))*loc.xz;
            tuftsAt=mix(tuftsAt,tufts(q*51.,mip,field),polar);
        }
        column=mix(field,tuftsAt.x,detail);
        sculpt=detail*tuftsAt.y;
    }
    float cover=saturate(column*1.202+.06*smoothstep(.26,.66,column));
    float shade=0.;
    float shadow=0.;
    if(lit>.012){
        // Cast a short ray from the receiver toward the Sun and intersect
        // the same shell. No screen-space advection or global shadow map.
        vec3 sun=toGeo*solarAxis;
        float distance=1.79/max(.091,lit);
        vec3 origin=below+sun*(distance/ER);
        vec2 sampleUV=sphereUV(normalize(origin));
        shadow=blueMarble(sampleUV,max(.0,lod+.31));
        shade=field-shadow;
    }
    float silver=clamp(.76+.25*field+sculpt+.24*shade,.58,1.035);
    return vec3(cover,silver,shadow);
}
// VIIRS intensities select the lit districts. The sub-pixel grain and
// narrow road structure are artistic detail below the satellite resolution.
vec3 streetLights(vec2 st,float lod,float metres, float coverage) {
    float lamps=textureLod(earthLayers,vec3(st,0.),lod).r;
    float glow=textureLod(earthLayers,vec3(st,0.),lod+2.3).r;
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
            float cloud=blueMarble(st,lod);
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
        float km=footprintKm(distance,incidence);
        float mip=log2(max(.001,km*7.55));
        float rough=.62*noiseAt(patch*94.,mip)+.38*noiseAt(patch*428.,mip+2.19);
        vec3 terrain=mix(albedo,regional*.96,.19)*(.73+.32*rough);
        float glint=pow(max(0.,dot(reflect(d,n),solarAxis)),148.);
        vec3 sea=vec3(.011,.042,.079)*(.84+.37*rough)+albedo*.26;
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
            cloud=cloudCover(toGeo*nc,loc,footprintKm(tc,incidence),sunlit);
            cloud.x*=smoothstep(1.82,2.94,length(rel)*factor-ER);
            cloud.z*=smoothstep(5.,12.,length(rel)*factor-ER);
        }
        vec3 cloudRGB=vec3(.97,.982,1.)*cloud.y*(.084+illum*(.33+.615*sqrt(max(0.,sunlit))));
        surface*=1.-.37*cloud.z;
        cloudRGB=mix(cloudRGB,cloudRGB*vec3(1.46,.90,.57),1.-smoothstep(-.01,.18,sunlit));
        surface=mix(surface,cloudRGB,cloud.x*.98);
        // Above the first few kilometres there is less air between the
        // observer and cloud top than between the observer and the ocean.
        vec3 surfaceT=pow(T,vec3(1.-.27*cloud.x));
        float air=1.-smoothstep(10.,41.,length(rel)*factor-ER);
        sky*=mix(.39,.92,air);
        result=surface*surfaceT+sqrt(max(vec3(0.),sky))*vec3(.42,.57,.78)+.37*mist;
        result+=vec3(.032,.086,.195)*illum*pow(1.-incidence,7.);
        // Roll off sunlit cloud tops before the common display contrast
        // and bloom passes, leaving the lower exposure range untouched.
        vec3 bright=max(result-.62,vec3(0.));
        result-=bright*bright/(bright+.45);
    }else{
        float night=1.-smoothstep(-.21,.05,muS);
        float stars=mix(smoothstep(8.,46.,height),1.,night);
        vec3 background=solar(d);
        float glare=smoothstep(.97,.9999,angle);
        vec3 space=background*mix(stars,1.,glare);
        // At a grazing angle the slant column is long. Retain its spectral
        // contrast instead of saturating a white and blue strip on every limb.
        float vacuum=smoothstep(7.,55.,height);
        vec3 layer=sqrt(max(vec3(0.),sky));
        vec3 litAir=layer*vec3(.77,.863,1.04)+mist;
        vec3 limb=layer*vec3(.36,.565,.862)+mist*.37;
        limb*=smoothstep(0.,.42,layer.b)*.42+.58;
        vec3 scattered=mix(litAir,limb,vacuum);
        result=space*T+scattered+spaceTint*(1.-T);
    }
    return result;
}
