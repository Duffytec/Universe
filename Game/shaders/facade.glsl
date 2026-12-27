// Glass and the street beneath it share the same height field. Coordinates
// are in metres, centred on the harbour. Used by the solid geometry pass.
uniform sampler2D skyline;
uniform int streetDetail;

float lineAA(float distanceM,float halfWidth,float filterWidth){
    float f=max(.0007,filterWidth);
    return (1.-smoothstep(max(0.,halfWidth-f),halfWidth+f,abs(distanceM)))*min(1.,halfWidth/f);
}

float roofAt(vec2 pos,float level){
    return 255.*textureLod(skyline,pos/1024.+.5,level).r;
}
vec3 surroundings(vec3 pos,vec3 refl,float day,float warm,float fine,float variant){
    // Trace a few footprints of the reflected ray through successively
    // coarser roof levels. The depth cue remains stable while strafing.
    float up=clamp(refl.y,0.,1.);
    vec3 cloud=mix(vec3(.612,.772,.861),vec3(.106,.348,.606),sqrt(up));
    cloud=mix(cloud,vec3(.886,.488,.249),warm*exp(-5.*up));
    vec3 color=mix(vec3(.027,.067,.139),cloud,day);
    vec3 road=mix(vec3(.015,.037,.063),vec3(.222,.277,.315),day);
    color=mix(road,color,smoothstep(-.297,.085,refl.y));
    if(fine>.01&&streetDetail>0){
        vec2 d=refl.xz/max(.02,length(refl.xz));
        float slope=refl.y/max(.02,length(refl.xz));
        vec2 p=pos.xz;
        float occ=0.,shade=0.;
        const float arcs[6]=float[6](9.,19.,34.,54.,98.,182.);
        for(int i=0;i<6;++i){
            float r=arcs[i];
            float y=pos.y+slope*r;
            float h=roofAt(p+d*r,max(0.,float(i)*.61-.83));
            float wall=smoothstep(.4,4.,h)*smoothstep(-2.,1.,h-y)*smoothstep(-1.,1.,y);
            float lit=.09+.39*smoothstep(.0,77.,y)+.24*fract(h*.157);
            shade+=lit*wall*(1.-occ);
            occ+=wall*(1.-occ);
        }
        vec3 buildings=vec3(.087,.144,.18)*occ+shade*vec3(.37,.475,.563);
        color=mix(color,buildings*mix(.19,.83,day),occ*.89*fine);
    }
    color+=(.115*day+.13*warm)*vec3(1.,.79,.61)*pow(max(dot(sun,refl),0.),24.);
    return color*mix(vec3(.761,.923,1.),vec3(.992,.896,.797),variant*.42);
}
// Interior mapping. Each ray is intersected with one implicit room. There
// are no separate scene objects, interior buffers, or per-window draw calls.
vec3 recessed(vec2 cell,vec3 view,float lit,float seed,vec3 tint,float day,bool lobby){
    vec3 point=vec3(cell,0.);
    vec3 drive=view/vec3(lobby?4.2:4.8,lobby?3.37:3.62,4.85+seed*2.);
    vec3 target=step(vec3(0.),drive);
    vec3 path=abs((target-point)/max(abs(drive),vec3(.00001)));
    float travel=min(min(path.x,path.y),path.z);
    vec3 hit=point+drive*travel;
    float litCeiling=step(path.y,path.x)*step(path.y,path.z)*step(.5,hit.y);
    float flooring=step(path.y,path.x)*step(path.y,path.z)*step(hit.y,.5);
    vec3 wall=mix(vec3(.089,.141,.17),vec3(.282,.276,.237),seed);
    vec3 color=wall*(.44+.26*day+.74*lit);
    float shade=.93-.37*hit.z+.166*hit.y-.197*(1.-smoothstep(.01,.29,min(hit.y,1.-hit.y)));
    float vertical=1.-flooring-litCeiling;
    float side=step(path.x,path.z);
    vec2 uv=vec2(mix(hit.x,hit.z,side),hit.y);
    float rib=1.-smoothstep(.006,.017,abs(fract(uv.x*3.13)-.5));
    float baseboard=1.-smoothstep(.025,.042,uv.y);
    float closet=(1.-smoothstep(.29,.302,uv.y))*smoothstep(.061,.075,uv.x)*(1.-smoothstep(.93,.946,uv.x));
    float screen=(1.-smoothstep(.184,.19,abs(uv.x-.48)))*(1.-smoothstep(.135,.145,abs(uv.y-.491)));
    color*=shade*(1.-vertical*(.17*rib+.53*baseboard+.31*closet));
    color=mix(color,vec3(.014,.053,.084)+vec3(.032,.249,.314)*lit,screen*vertical*step(.29,seed));
    vec3 floorC=vec3(.158,.195,.203)*(.91-.175*edge(hit.xz*vec2(4.,7.),.92));
    color=mix(color,floorC*(.45+.34*day+.31*lit),flooring);
    vec2 lamps=abs(fract(hit.xz*vec2(2.,3.))-.5);
    float strip=(1.-smoothstep(.025,.078,lamps.x))*(1.-smoothstep(.32,.376,lamps.y));
    color=mix(color,vec3(.184,.213,.219)*(.52+.48*lit),litCeiling);
    color+=tint*lit*(litCeiling*(strip*1.414+.113)+.241*(1.-hit.z*.41));
    return color;
}
void curtainWall(inout vec3 base,inout vec3 light,inout float spec,inout float shine,
                 vec3 n,vec3 ray,vec3 ref,float dist,float fres,float day,float warm,bool lobby){
    vec2 direction=abs(n.x)>abs(n.z)?vec2(0.,sign(n.x)):vec2(-sign(n.z),0.);
    // Derive one architectural style per building. Round interpolated
    // origins to keep the identifier fixed on either side of a triangle.
    vec2 id=floor(modelPos.xy+.373);
    float style=hash(id+vec2(1.73,2.73));
    float face=dot(P.xz,vec2(direction.y,-direction.x));
    vec2 q=vec2(dot(P.xz-modelPos.xy,direction),P.y);
    vec2 size=lobby?vec2(4.2,3.37):vec2(4.8,3.62);
    vec2 a=q/size+vec2(.5,0.);
    vec2 grid=floor(a),cell=fract(a);
    vec2 s=vec2(.5)-abs(cell-.5);
    vec2 fw=max(fwidth(a)*.57,vec2(.00018));
    float seed=hash(grid+id*.31+floor(face+.097)*.061);
    float lamp=hash(grid+id*.97+31.);
    float band=hash(vec2(7.+grid.y,id.x+id.y*.531));
    vec3 tint=mix(vec3(.493,.813,.992),vec3(1.,.75,.443),smoothstep(.34,.64,lamp));
    float on=smoothstep(lobby?.18:mix(.716,.904,day),lobby?.20:mix(.725,.92,day),seed);
    float lit=on*(.58+.42*lamp);
    float beam=lobby?.029:(style<.441?.102:.044);
    float glaze=smoothstep(.013-fw.x,.013+fw.x,s.x)*smoothstep(beam-fw.y,beam+fw.y,s.y);
    float mullion=lineAA(cell.x-.5,.0075,fw.x);
    if(style>.731&&!lobby)mullion=max(mullion,lineAA(abs(cell.x-.5)-.252,.008,fw.x));
    glaze*=1.-.844*mullion;
    float far=smoothstep(149.,487.,dist);
    glaze=mix(glaze,.748,far);
    float nearLimit=streetDetail==2?103.:streetDetail==1?59.:27.;
    float fine=pass==0?1.-smoothstep(.53*nearLimit,nearLimit,dist):0.;
    vec3 color=base;
    vec3 glassSky=surroundings(P,ref,day,warm,fine,style);
    vec3 room=vec3(.087,.147,.183)*(.42+.541*day)+tint*lit*(.271+.248*(1.-day));
    if(fine>.001 && pass==0){
        vec3 view=vec3(dot(ray.xz,direction),ray.y,max(.0001,-dot(ray,n)));
        vec3 inside=recessed(cell,view,lit,seed,tint,day,lobby);
        float blind=(1.-smoothstep(.39,.52,seed))*smoothstep(.91-.68*band,.947-.68*band,cell.y);
        float weave=1.-smoothstep(.12,.43,fw.y*26.);
        vec3 shades=mix(vec3(.185,.233,.259),tint*.393,lit)*(.83+.15*cos(cell.y*164.)*weave);
        room=mix(room,mix(inside,shades,blind),fine);
    }
    float vent=step(.91,style)*(1.-smoothstep(.167,.263,cell.y));
    float coating=clamp((lobby?.241:.405)+.611*fres+.178*style,.08,.924);
    vec3 pane=mix(room,glassSky,coating);
    pane=mix(pane,pane*vec3(.77,.942,1.12),.49*(1.-band));
    pane*=mix(vec3(.914,1.,1.04),.503+1.19*color,.56)*(.857+.233*seed);
    pane+=tint*lit*(.067+.26*(1.-day));
    float cap=1.-smoothstep(.0,.046+fw.y,abs(s.y-beam));
    float lip=(1.-smoothstep(.004,.014+fw.x,abs(s.x-.020)))*.087;
    vec3 trim=mix(vec3(.167,.229,.291),vec3(.579,.598,.566),step(.443,style))*(.644+.253*band+.47*cap);
    base=mix(trim,vec3(.031,.06,.072),glaze);
    light+=glaze*pane*(1.-.82*vent)+vec3(lip*day);
    light+=tint*.098*step(.951,band)*cap*(1.-day);
    spec=mix(.107,.76,glaze);shine=183.;
}

// Rounded rectangle in the x,z plane, tangent to the four straight lanes.
void street(inout vec3 base,inout vec3 light,inout vec3 n,inout float spec,inout float shine,
            float dist,float day,vec3 ref){
    vec2 pt=P.xz;
    vec2 b=abs(pt-vec2(64.,-10.))-vec2(42.,82.);
    float d=length(max(b,vec2(0.)))+min(0.,max(b.x,b.y))-8.;
    float exitLane=abs(pt.x-14.);
    bool over=pt.x<19.56&&b.y>0.;
    float limit=over?min(abs(d),exitLane):abs(d);
    float derivative=max(.001,.49*length(fwidth(pt)));
    vec2 uv=pt*.216;
    vec3 tex=texture(soilColor,vec3(uv,3.)).rgb;
    vec2 bump=texture(soilSlope,vec3(uv,3.)).rg-.5;
    vec3 rough=texture(noiseMap,pt*.033).rgb;
    float fade=1.-smoothstep(23.,88.,dist);
    float path=(b.x>b.y?pt.y:pt.x)+.031*rough.g;
    float corner=smoothstep(.06,2.7,min(b.x,b.y));
    float join=over?smoothstep(.1,4.1,b.y):0.;
    float straight=(1.-corner)*(1.-join);
    float pigment=(.871+.307*rough.g)*(.928+.178*rough.r);
    float rubber=exp(-abs(abs(limit-1.95)-.8)*4.2);
    vec3 pavement=vec3(.197,.21,.228)*(.41+1.28*tex)*pigment;
    pavement*=.945-.177*rubber-.31*exp(-abs(limit-5.41)*3.);
    float seal=lineAA(abs(fract(path/13.7)-.493)*13.7,.028,derivative);
    pavement*=1.-.412*seal*fade;
    float rain=smoothstep(.426,.901,rough.g+.14*rough.b);
    float grid=lineAA(limit-5.08,.069,derivative);
    float dl=lineAA(limit-.124,.041,derivative);
    float dash=1.-smoothstep(1.445-derivative,1.445+derivative,abs(mod(path,6.)-3.));
    float stripe=lineAA(limit-3.43,.058,derivative)*dash*straight;
    float along=abs(abs(pt.y+10.)-71.);
    float cross=(1.-smoothstep(1.65-derivative,1.65+derivative,along))*straight;
    float walk=lineAA((fract((pt.x-.136)/.72)-.5)*.72,.201,derivative)*cross;
    float stop=lineAA(along-3.,.173,derivative)*straight*step(0.,d);
    float white=max(grid,max(stripe,max(stop,walk)));
    vec3 color=mix(pavement,vec3(.959,.577,.123),dl*(1.-join)*(1.-cross));
    color=mix(color,vec3(.836,.861,.862),white*clamp(pigment*.84,.58,.94));
    float dirt=(1.-smoothstep(.025,.187,abs(limit-5.44)))*.61;
    float asphalt=1.-smoothstep(5.39,5.61,limit);
    base=mix(vec3(.396,.451,.459)*pigment,color,asphalt)*(1.-dirt);
    n=normalize(n+vec3(bump.x,0.,bump.y)*(.47-.34*rain)*fade);
    float horizon=smoothstep(.06,.66,ref.y);
    light+=vec3(.149,.236,.293)*(.139+.21*rain)*(.12+.88*day)*(1.-horizon);
    light+=vec3(.917,.816,.545)*lineAA(limit-.12,.087,derivative)*lineAA(mod(path+1.,8.)-4.,.17,derivative)*straight;
    spec=.036+.124*rain+.136*white;shine=21.+57.*rain;
}
