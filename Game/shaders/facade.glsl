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

// Eight layers shared by every block. 512² BC1 reflectance and a half-resolution
// BC4 glass mask, including all mip levels. No per-building texture or room mesh.
uniform sampler2DArray wallColor,wallGlass;

void architecture(inout vec3 base,inout vec3 light,inout float spec,inout float shine,
                  vec3 n,vec3 ray,vec3 ref,float dist,float fres,float day,float warm,int kind){
    vec2 q=modelPos.xy;
    float grain=texture(noiseMap,q*vec2(.78,.64)).r;
    float dust=texture(noiseMap,q*vec2(.167,.093)).g;
    float salt=texture(noiseMap,q*vec2(1.37,.089)).b;
    vec2 filterM=max(fwidth(q)*.5,vec2(.0001));
    if(abs(n.y)>.7||kind>=34){
        float rain=smoothstep(.48,.85,dust*.71+.44*grain);
        if(kind==47){
            // Use the pane's local origin. World altitude is unrelated to
            // the floor of a lobby, especially on a hillside.
            vec2 size=max(vec2(modelPos.z,texCoord.x),vec2(.02));
            vec2 pane=q/size;
            vec3 tint=vec3(.978,.779,.554);
            vec3 room=tint*(.107+.084*day);
            float nearRoom=pass==0?1.-smoothstep(21.,streetDetail==2?84.:streetDetail==1?58.:33.,dist):0.;
            if(nearRoom>.001&&size.x>1.){
                vec2 axis=vec2(-n.z,n.x);
                vec3 view=vec3(dot(ray.xz,axis)*4.2/size.x,ray.y*3.37/size.y,max(.001,-dot(ray,n)));
                vec3 inside=recessed(pane,view,.87-.45*day,.34+texCoord.y*.633,tint,day,true);
                room=mix(room,inside,nearRoom);
            }
            vec3 env=surroundings(P,ref,day,warm,insideSkyline(P.xz)?nearRoom:0.,texCoord.y);
            float rail=lineAA(q.y-1.18,.021,filterM.y);
            float frosting=1.-smoothstep(.33,.98,pane.y*3.4);
            float paneCoat=.175+.54*fres;
            vec3 col=mix(room*.89,env,paneCoat)*vec3(.813,.932,.985);
            col=mix(col,vec3(.206,.254,.276),.45*frosting+.61*rail);
            light+=col*(.94+.084*dust);
            base=vec3(.035,.061,.073);
            spec=.34;shine=175.;
            return;
        }else if(kind==46){
            // Painted roll-up shutter with pressed ribs, boot scuffs, four
            // inspection windows and a black compression seal. The ribs
            // disappear as soon as they become smaller than a screen pixel.
            float bar=(fract(q.y/.147)-.5)*.147;
            float close=1.-smoothstep(.012,.071,filterM.y);
            float seam=lineAA(bar,.009,filterM.y);
            float crown=lineAA(bar+.017,.007,filterM.y);
            float edge=min(q.x,modelPos.z-q.x);
            float reveal=smoothstep(.014,.273,edge);
            vec2 cell=abs(vec2((fract(q.x/modelPos.z*4.)-.5)*modelPos.z*.25,q.y-2.099));
            vec2 rect=max(cell-vec2(.238,.08),vec2(0.));
            float radius=length(rect);
            float fw=max(filterM.x,filterM.y);
            float seal=1.-smoothstep(.083-fw,.086+fw,radius);
            float glass=1.-smoothstep(.047-fw,.052+fw,radius);
            float rub=(1.-smoothstep(.03,.915,q.y))*(.42+.41*salt);
            base*=.754+.224*dust+.209*grain-rub*.36+close*(crown*.19-seam*.497);
            base*=.631+.369*reveal;
            float cill=1.-smoothstep(.063-filterM.y,.091+filterM.y,q.y);
            base=mix(base,vec3(.081,.089,.102),max(seal,cill));
            light+=glass*vec3(.263,.348,.389)*(.67+.52*day);
            spec=.082+glass*.38;shine=54.;
            return;
        }else if(kind==40){
            vec2 cell=vec2(1.01,.97);
            vec2 seam=abs(fract(q/cell+.5)-.5)*cell;
            float panel=max(lineAA(seam.x,.017,filterM.x),lineAA(seam.y,.016,filterM.y));
            vec2 tab=abs(fract(q/(cell/6.)+.5)-.5)*cell/6.;
            float bus=max(lineAA(tab.x,.0023,filterM.x),lineAA(tab.y,.0023,filterM.y));
            base=mix(base*(.814+.133*grain+.41*bus),vec3(.491,.502,.517),panel);
            light+=vec3(.142,.268,.352)*(.107+fres)*day;
            spec=.617;shine=95.;
            return;
        }else if(kind==34 && n.y>.983){
            vec2 s=min(q,vec2(modelPos.z,texCoord.x)-q);
            float rim=min(s.x,s.y), fw=max(filterM.x,filterM.y);
            float edge=lineAA(rim,.237,fw);
            float lip=1.-smoothstep(.11,.91,rim);
            vec2 joint=abs(fract(q/vec2(1.28,4.73)+.5)-.5)*vec2(1.28,4.73);
            float seam=max(lineAA(joint.x,.017,filterM.x),lineAA(joint.y,.023,filterM.y));
            float variation=hash(floor(q/vec2(1.28,4.73)));
            base*=.76+.31*dust+.214*grain-.194*rain-.256*seam-.104*variation;
            base=mix(base*(1.-lip*.51),base*1.46,edge);
        }else if(kind==37){
            float band=1.-smoothstep(.255-filterM.x,.255+filterM.x,abs(mod(q.x,1.01)-.505));
            base=mix(vec3(.207,.218,.226)*(.76+.395*grain),vec3(.811,.819,.798),band*(.627+.431*grain));
        }else if(kind==35){
            vec2 seam=abs(fract(q/vec2(1.73,1.15)+.5)-.5)*vec2(1.73,1.15);
            float line=max(lineAA(seam.x,.009,filterM.x),lineAA(seam.y,.009,filterM.y));
            float tile=hash(floor(q/vec2(1.73,1.15)));
            base*=.54+.19*dust+.28*grain+.094*tile-.37*line-.091*rain;
        }else if(kind==36){
            float joint=lineAA((fract(q.y/.21)-.5)*.21,.009,filterM.y);
            base*=.721+.224*salt+.176*grain-.324*joint;
        }else{
            vec2 st=fract(q*vec2(.86,.26));
            float lip=lineAA((st.x-.5),.009,filterM.x);
            float flash=lineAA((st.y-.5)*4.,.022,filterM.y);
            if(kind<34)base=base*vec3(.314,.308,.291);
            base*=.71+.32*grain+.197*dust-.155*lip-.136*flash-.124*rain;
        }
        spec=.033+.077*rain; shine=28.;
        return;
    }
    int slot=kind-26;
    float id=texCoord.y;
    // Integral numbers of window bays per face avoid half rooms at corners.
    bool industrial=slot==2||slot==3;
    float floorM=industrial?4.59:slot>=6?3.79:3.16;
    float rooms=max(1.,floor(modelPos.z/(industrial?4.18:slot>=6?3.46:3.09)+.5));
    float levels=max(1.,floor(texCoord.x/floorM+.405));
    vec2 bay=q*vec2(rooms/modelPos.z,levels/texCoord.x);
    vec2 pos=fract(bay),cell=floor(bay);
    float repeat=slot<4?3.:slot<6?6.:12.;
    vec2 imageUV=(bay+floor(vec2(id,.37+id*.82)*repeat))/repeat;
    vec3 uv=vec3(imageUV,float(slot));
    vec3 pigment=texture(wallColor,uv).rgb;
    float glaze=texture(wallGlass,uv).r;
    float room=hash(cell+id*117.);
    float band=hash(vec2(cell.x,id));
    float weather=.835+.114*grain+.132*dust+.109*salt+.063*band;
    float top=texCoord.x-q.y;
    float soak=.46*exp(-q.y*1.6)+.31*exp(-top*2.4);
    weather*=1.-soak-.156*exp(-q.y*.124)-.19*step(.815,salt)*exp(-top*.551);
    float cast=dot(pigment,vec3(.27,.61,.12));
    vec3 wall=mix(pigment,vec3(cast),slot<2?.72:slot<4?.22:.46);
    wall*=base*weather;
    vec2 m=min(q,vec2(modelPos.z,texCoord.x)-q);
    float corner=1.-smoothstep(.086-filterM.x,.19+filterM.x,m.x);
    float fascia=1.-smoothstep(.09-filterM.y,.157+filterM.y,m.y);
    float trim=max(corner,fascia);
    glaze*=1.-trim;
    vec3 block=mix(wall,base*.437*(.78+.42*dust),trim);
    // Painted sills, stained concrete and glass respond separately to low sun.
    float close=pass==0?1.-smoothstep(23.,streetDetail==2?93.:streetDetail==1?64.:29.,dist):0.;
    float shade=step(.69,room)*smoothstep(.94-room*.613,.984-room*.613,pos.y);
    float on=smoothstep(.746,.762,room)*(1.-smoothstep(-.12,.273,sun.y));
    vec3 field=vec3(.071,.082,.085)+cast*.16;
    vec3 tint=mix(vec3(1.,.758,.487),vec3(.906,.952,1.),step(.88,band));
    if(close*glaze>.01){
        vec2 lateral=vec2(-n.z,n.x);
        vec3 sight=vec3(dot(ray.xz,lateral),ray.y,max(.001,-dot(ray,n)));
        vec3 roomRay=recessed(pos,sight,on,room,tint,day,false);
        field=mix(field,roomRay,close*.666);
    }
    field=mix(field,vec3(.318,.313,.294)*(.84+.34*dust),shade*.718);
    float reflectance=(slot>=6?.355:.258)+.575*fres;
    vec3 sky=surroundings(P,ref,day,warm,insideSkyline(P.xz)?close:0.,id);
    sky=mix(sky,vec3(dot(sky,vec3(.282,.51,.208))),.34);
    vec3 pane=mix(field*(.083+.89*day),sky,reflectance)*(.695+.28*room);
    pane+=tint*on*(.16+.48*cast+.239*shade);
    base=mix(block,pigment*.201,glaze);
    light+=pane*glaze;
    spec=mix(.026,.66,glaze);
    shine=mix(29.,171.,glaze);
}
