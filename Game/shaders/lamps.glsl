// Surface task lights. One analytic beam, a broad landing floodlight and
// a near-ground exhaust contribution, all evaluated only on the Moon.

// Analytic night pools in the berth frame. One nearest light in each
// row, independent of the number of installed towers or moving vehicles.
uniform vec4 yardLight[2];
vec3 yardPool(vec3 p,vec3 n){
    vec2 u=yardLight[0].zw;
    vec2 d=p.xz-yardLight[0].xy;
    vec2 v=vec2(-u.y,u.x);
    vec2 q=vec2(dot(d,u),dot(d,v));
    if(abs(q.x)>122. || abs(q.y-21.)>64.)return vec3(0.);
    vec3 normal=vec3(dot(n.xz,u),n.y,dot(n.xz,v));
    vec2 lamp=vec2(clamp(floor(q.x/101.+.5),-1.,1.)*101.,45.4);
    vec3 ray=vec3(lamp.x-q.x,31.17+yardLight[1].z-p.y,lamp.y-q.y);
    float r2=dot(ray,ray)+.01;
    float c=smoothstep(.36,.81,ray.y*inversesqrt(r2));
    float a=max(0.,dot(normal,ray))*inversesqrt(r2);
    vec3 pool=vec3(.866,.94,1.)*(a*c*1220./(492.+r2));
    float first=yardLight[1].x, second=yardLight[1].y;
    float gx=abs(q.x-first)<abs(q.x-second)?first:second;
    ray=vec3(gx-q.x,35.6+yardLight[1].z-p.y,clamp(q.y,-12.,23.)-q.y);
    r2=dot(ray,ray)+.01;
    c=smoothstep(.53,.913,ray.y*inversesqrt(r2));
    a=max(0.,dot(normal,ray))*inversesqrt(r2);
    pool+=vec3(1.,.743,.47)*(a*c*1320./(530.+r2));
    float fade=smoothstep(0.,9.,q.y+43.)*(1.-smoothstep(77.,85.,q.y));
    return pool*(fade*(1.-smoothstep(108.,122.,abs(q.x))));
}

uniform vec3 workOrigin,workAxis,workBeam,jetFlash;
vec3 deckLight(vec3 p,vec3 n){
    vec3 d=p-workOrigin;
    float d2=dot(d,d)+.001;
    vec3 ray=d*inversesqrt(d2);
    float along=dot(ray,workAxis);
    float cone=smoothstep(workBeam.x,workBeam.y,along);
    float angle=.12+.88*max(0.,-dot(ray,n));
    float keyed=workBeam.z*angle*(.68*cone+.32*cone*cone)/(.09+d2*.0125);
    vec3 v=jetFlash-p;
    float bounce=.32*max(0.,v.y)/(1.2+dot(v,v));
    float flux=(.805-.616*smoothstep(-.04,.15,sun.y))*keyed/(.91+keyed);
    return flux*vec3(.92,.96,1.)+bounce*vec3(.54,.81,1.);
}
// Each pair shares one socket frame. No projected texture, shadow camera
// or light volume. Only the occupied car can open the long lobe.
uniform int streetLamps;
uniform vec4 streetCars[10];
uniform vec4 drivenExtent,lampMask;
vec3 tailPool(float behind,float x,float h,float rear){
    return vec3(1.,.081,.014)*exp2(-1.27*abs(behind)-1.17*abs(x)-1.75*abs(h+.38))*rear;
}
vec3 driverBeam(vec3 delta,vec4 axis,vec3 normal,bool surface){
    float u=dot(delta,axis.xyz);
    float d=u-drivenExtent.y+.24;
    if(d>148. || u<-drivenExtent.y-5.)return vec3(0.);
    float h=delta.y-axis.y*u;
    float x=dot(delta.xz,vec2(-axis.z,axis.x));
    if(d<=0.){
        if(!surface || u>-drivenExtent.y+1.65)return vec3(0.);
        return tailPool(u+drivenExtent.y+.24,abs(x)-drivenExtent.x,h,axis.w);
    }
    float v=x-drivenExtent.z*d;
    float spread=1.-smoothstep(.13,1.,abs(abs(v)-drivenExtent.x)/(.97+.33*d));
    if(spread<=0. || h>2.+.082*d || h<-2.5-.18*d)return vec3(0.);
    float cutoff=1.-smoothstep(-.19,(surface?.093:.46)+.006*d,h+.019*d-.17*smoothstep(.15,3.,v));
    float lower=smoothstep(-.31*d-.71,-.11*d-.27,h);
    float flux=spread*lower*cutoff*(1.-smoothstep(32.,66.,d))/(1.+.00237*d*d);
    if(drivenExtent.w>.001){
        float core=1.-smoothstep(.0,1.,abs(v)/(2.46+.148*d));
        float vertical=1.-smoothstep(.036,.103,abs(h+.004*d)/max(1.,d));
        flux+=1.22*core*vertical*smoothstep(3.,25.,d)*
              (1.-smoothstep(77.,148.,d))*drivenExtent.w/(1.+.000242*d*d);
    }
    // Two offset sources project the nearest silhouette independently.
    if(lampMask.w>0. && d>lampMask.x){
        float t=lampMask.x/d;
        float gap=drivenExtent.x*(1.-t);
        vec2 trace=abs(vec2(x*t-lampMask.y)+vec2(-gap,gap));
        float edge=.13+.41*(1.-t);
        vec2 dark=1.-smoothstep(vec2(lampMask.z-edge),vec2(lampMask.z+edge),trace);
        flux*=1.-.48*(dark.x+dark.y)*lampMask.w*smoothstep(.2,1.53,d-lampMask.x);
    }
    float incidence=surface?1.:max(0.,-dot(normal,axis.xyz))*.82;
    return vec3(.927,.976,1.)*(flux*incidence*smoothstep(.08,3.32,d)*-streetCars[0].w);
}
vec3 roadProjectors(vec3 point,vec3 normal,float distanceToEye,bool surface){
    bool driver=streetCars[0].w<0.;
    vec3 pool=driver?driverBeam(point-streetCars[0].xyz,streetCars[1],normal,surface):vec3(0.);
    // Do not carry driver-only state through the traffic loop.
    if(surface && distanceToEye<68. && streetLamps>int(driver)){
        float spill=0.,brake=0.;
        for(int i=int(driver);i<streetLamps;i++){
            vec4 origin=streetCars[2*i],axis=streetCars[2*i+1];
            vec3 delta=point-origin.xyz;
            float u=dot(delta,axis.xyz);
            // Reject whole lanes before the more expensive soft edges.
            if(u< -6. || u>53.)continue;
            float v=abs(dot(delta.xz,vec2(-axis.z,axis.x)))-.723;
            float d=max(.0,u-2.);
            if(abs(v)>mix(2.71,.92,step(-1.,u))+.304*d)continue;
            float h=delta.y-axis.y*u;
            if(h>.54 || h<-1.56-.31*d)continue;
            if(u<-1.){
                brake+=tailPool(u+2.56,v,h,axis.w).r;
            }else{
                float spread=1.-smoothstep(.16,1.,abs(v)/(.87+.303*d));
                float cutoff=1.-smoothstep(-.23,.12+.006*d,h+.021*d);
                spill+=origin.w*smoothstep(.06,3.21,d)*smoothstep(-.31*d-.71,-.11*d-.27,h)*
                      spread*cutoff*(1.-smoothstep(27.,51.,d))/(1.+.0031*d*d);
            }
        }
        pool+=(vec3(.927,.976,1.)*spill+vec3(1.,.081,.014)*brake)*(1.-smoothstep(48.,68.,distanceToEye));
    }
    return pool*(.71/(1.+.692*max(pool.r,pool.b)));
}
