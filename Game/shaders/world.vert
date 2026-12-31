#version 330 core
#include "depth.glsl"
// The depth-only and material links must agree on every opaque sample.
invariant gl_Position;
#ifdef HEIGHTFIELD
layout(location=0) in vec2 gridPoint;
layout(location=1) in vec4 patchOrigin;
uniform int streamed;
uniform vec2 terrainCentre;
uniform sampler2D elevation,roads;
out vec4 paving;
out float canopyCover;
uniform float spacing;
vec3 valleyParent(float code){
    vec2 q=(vec2(mod(code,4096.),floor(code/4096.))-2048.)*(1./2047.);
    return normalize(vec3(q.x,max(.0001,1.-abs(q.x)-abs(q.y)),q.y));
}
#else
layout(location=0) in vec3 local;
layout(location=1) in vec3 normal;
layout(location=2) in vec3 center;
layout(location=3) in vec3 ax;
layout(location=4) in vec3 ay;
layout(location=5) in vec3 az;
layout(location=7) in vec3 painted;
layout(location=10) in vec4 copyOffset;
// Linked out for the ordinary world and shadow shaders.
layout(location=8) in vec2 rawUV;
layout(location=9) in vec4 surface;
out vec2 texCoord;
flat out vec3 faceData;
flat out vec2 channel;
out vec2 finish;
out vec3 trim;
#endif
layout(location=6) in vec4 material;
uniform mat3 camera,lightFrame;
uniform vec3 eye,lightCenter,shadowExtent,sun;
uniform sampler2D noiseMap;
#include "horizon.glsl"
out float obscured;
uniform vec2 fov,cabinShift;
uniform int pass,world,subsea;
uniform float seaLevel;
out vec3 P,N,shadowPos,modelPos;
out vec4 paintedSurface;
void main(){
#ifdef HEIGHTFIELD
    vec2 xz;
    vec4 terrain;
    vec3 relief=vec3(0.);
    canopyCover=0.;
    paving=vec4(0.,0.,-1.,0.);
    if(streamed!=0){
        int slot=int(patchOrigin.w+.5);
        ivec2 coord=ivec2(gridPoint)+ivec2(slot%24,slot/24)*17;
        terrain=texelFetch(elevation,coord,0);
        if(pass!=2&&world==0)paving=texelFetch(roads,coord,0);
        xz=patchOrigin.xy+gridPoint*patchOrigin.z;
        // Collapse odd edge vertices onto the next coarser triangle before
        // the quadtree merges. Both sides converge to the same boundary.
        vec2 delta=abs(xz-terrainCentre);
        float radius=max(delta.x,delta.y)/(16.*patchOrigin.z);
        float start=patchOrigin.z>=64. ? 2.41:2.64;
        float morph=smoothstep(start,patchOrigin.z>=64. ? 3.:3.2,radius);
        bool peak=world==0 && patchOrigin.z<64. && pass!=2;
        if(peak && terrain.z>1.)terrain.z=0.;
        bool slopePair=(world==2||world==3)&&patchOrigin.z<64.&&pass!=2;
        if(slopePair)terrain.z=sqrt(max(.000001,1.-dot(terrain.yw,terrain.yw)));
        if(morph>0. && patchOrigin.z<(world==0?512.:64.)){
            ivec2 offset=(ivec2(gridPoint)&ivec2(1))*ivec2(1,-1);
            vec4 a=texelFetch(elevation,coord+offset,0);
            vec4 b=texelFetch(elevation,coord-offset,0);
            if(peak){
                // A sparse octahedral slope shares the cover channel.
                // Decode before interpolation, preserving the untagged
                // end of a woodland or road crossing.
                if(a.z>1.){ a.yw=valleyParent(a.z).xz; a.z=0.; }
                if(b.z>1.){ b.yw=valleyParent(b.z).xz; b.z=0.; }
            }
            vec4 coarse=(a+b)*.5;
            if(slopePair)coarse.yzw=(valleyParent(a.z)+valleyParent(b.z))*.5;
            terrain=mix(terrain,coarse,morph);
            if(pass!=2&&world==0)
                paving=mix(paving,(texelFetch(roads,coord+offset,0)+texelFetch(roads,coord-offset,0))*.5,morph);
        }
        if(world==0 && pass!=2 && patchOrigin.z<=64.){
            float edge=min(min(gridPoint.x,gridPoint.y),min(16.-gridPoint.x,16.-gridPoint.y));
            relief=vec3((vec2(coord)+.5)/vec2(textureSize(elevation,0)),min(1.,edge)*(1.-morph));
        }
        if(world==0 && patchOrigin.z<64.){
            canopyCover=terrain.z;
            terrain.z=sqrt(max(.0001,1.-dot(terrain.yw,terrain.yw)));
        }
        if(world==0&&patchOrigin.z==64.) {
            // The ungraded distant height reuses the up-normal component
            // at this transition only. Rebuild a positive surface normal.
            terrain.x=mix(terrain.x,terrain.z,morph);
            terrain.z=sqrt(max(.0001,1.-dot(terrain.yw,terrain.yw)));
        }
    }else{
        ivec2 coord=ivec2(gridPoint+patchOrigin.xy);
        terrain=texelFetch(elevation,coord,0);
        xz=vec2(coord-textureSize(elevation,0)/2)*spacing;
    }
    P=vec3(xz.x,terrain.x,xz.y);
#else
    mat3 basis=mat3(ax,ay,az);
    vec3 corner=local,axisNormal=normal;
    if(copyOffset.w>1.5){
        ivec3 bits=ivec3(int(copyOffset.w))&ivec3(2,4,8);
        vec3 signMask=mix(vec3(1.),vec3(-1.),greaterThan(bits,ivec3(0)));
        corner*=signMask;
        axisNormal*=signMask;
    }
    P=center+basis*(material.w<0.?(corner+copyOffset.xyz*(1./32767.))*.5:local);
    if(material.w==59.) {
        // Camera-facing conductor. The sag and supports are fixed in the
        // world; only the subpixel ribbon rotates about its tangent.
        vec3 strand=center+ax*local.x+ay*local.y;
        vec3 view=eye-strand;
        vec3 side=cross(view,ax+ay*(8.*local.x));
        side*=inversesqrt(max(1e-14,dot(side,side)));
        P=strand+side*(local.z*max(length(az),length(view)*.00107));
    }
    if(material.w==45.) {
        P.xz+=normalize(az.xz)*local.x*length(ax)*mix(material.x,material.y,local.z+.5);
    }
#endif
    vec3 sh=transpose(lightFrame)*(P-lightCenter)/shadowExtent;
    // Keep unused distances inside the clip volume on software drivers too.
    gl_ClipDistance[0]=(world<2 && pass<2)?P.y-seaLevel+(world==0&&pass==0&&length(eye.xz-P.xz)<12.?.39:0.):1.;
    if(subsea!=0 && pass==0)gl_ClipDistance[0]=seaLevel-P.y+.086;
    if(pass==2){gl_Position=vec4(sh,1);return;}
    shadowPos=sh*.5+.5;
    obscured=world==0&&pass<2?shadowCloud(P-eye,sun):0.;
#ifdef HEIGHTFIELD
    N=normalize(terrain.yzw);
#else
    N=normalize(basis*(axisNormal/vec3(dot(ax,ax),dot(ay,ay),dot(az,az))));
    if(material.w==45. && abs(normal.y)>.5) N=normalize(cross(az,ax))*sign(normal.y);
#endif
    paintedSurface=material;
    modelPos=vec3(0.);
#ifdef HEIGHTFIELD
    modelPos=relief;
    if(streamed!=0 && world==0 && patchOrigin.z>=64.)
        paintedSurface.a=44.;
#endif
#ifndef HEIGHTFIELD
    texCoord=rawUV;
    faceData=vec3(0.);
    channel=surface.xw;
    finish=surface.yz/255.;
    trim=painted;
    if(material.w==14.||material.w>=63.)modelPos=local*2.;
    if(material.w==60.||material.w==61.)modelPos=local*vec3(length(ax),1.,length(az));
    if(floor(material.w+.5)==62.){
        faceData=vec3(.5*length(ax),.5*length(az),floor(fract(material.w)*32.+.5));
        modelPos=local*vec3(2.*faceData.x,1.,2.*faceData.y);
    }
    if(material.w==20.)modelPos=vec3(P.x-center.x,P.z-center.z,center.y);
    if(material.w==3.||material.w==18.||(material.w>=26.&&material.w<59.)){
        // Local metres on the actual face, even on rotated plots 10000 km from home.
        float w=abs(normal.x)>.5?length(az):length(ax);
        float u=abs(normal.x)>.5?local.z*sign(normal.x):-local.x*sign(normal.z);
        float h=abs(ay.y);
        if(abs(normal.y)>.5){
            modelPos=vec3((local.x+.5)*length(ax),(local.z+.5)*length(az),length(ax));
        }else{
            modelPos=vec3((u+.5)*w,(local.y+.5)*h,w);
        }
        // Dimensions and seed are per face. Perspective interpolation before
        // hashing the seed makes lit windows break up into flickering pixels.
        faceData=vec3(modelPos.z,abs(normal.y)>.5 ? length(az) : h,
                      fract(length(ax)*.917+length(az)*.397+h*.311));
        // Keep the address code flat through clipping. Per-fragment
        // interpolation could change a title at the edge of a triangle.
        // Quarter of the interval between trades selects a second bay.
        if(floor(material.w+.5)==47.) faceData.z=fract(faceData.z+1.693*fract(material.w*32.));
        if(floor(material.w+.5)==56.) faceData.z=floor(fract(material.w)*65536.+.5);
        // Slope-local metres from the eave, including the triangular hip ends.
        if((material.w==49.||material.w==50.) && normal.y>.01){
            bool end=abs(normal.x)>.5;
            float run=end?length(ax)*.25:length(az)*.5;
            float along=end?length(az):length(ax);
            float rake=length(vec2(run,h));
            modelPos=vec3(((end?local.z:local.x)+.5)*along,(local.y+.5)*rake,along);
            faceData.xy=vec2(along,rake);
        }
    }
    if(paintedSurface.w<0.){
        // Architectural AO is an occlusion factor, not another paint layer.
        // Apply it once, with modest falloff at plaster/board seams.
        if(surface.w>=12.&&surface.w!=14.) {
            if(surface.w!=18.)trim=mix(vec3(1.),painted,.395);
        }else paintedSurface.rgb*=painted;
        paintedSurface.w=-1.-paintedSurface.w;
        modelPos=local;
    }
#endif
    vec3 p=P;
#ifdef HEIGHTFIELD
    if(world==0&&pass==0) {
        vec2 ground=P.xz-eye.xz;
        p.y-=dot(ground,ground)*(1./12742017.)*smoothstep(550.,3200.,length(ground));
    }
#endif
    if(pass==1)p.y=2.*seaLevel-p.y;
    vec3 c=transpose(camera)*(p-eye);
    gl_Position=vec4(c.xy/fov,linearClip(c.z),c.z);
    if(world==4 && pass==0)gl_Position.z=c.z*.999985-.16;
    if(pass==3)gl_Position.xy+=cabinShift*c.z;
}
