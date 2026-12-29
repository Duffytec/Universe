// Average coverage of a glass strip over a pixel. In the distance a
// storey is often still visible when its vertical fins are subpixel.
float ribbon(float v,float halfSpan,float band,float fw){
    float w=min(.5,fw);
    float lengthM=clamp(v+w-band,0.,2.*halfSpan)-clamp(v-w-band,0.,2.*halfSpan);
    float wrapped=max(0.,min(.5,w-v)-band)+max(0.,min(.5,v+w-1.)-(1.-band-2.*halfSpan));
    return mix((lengthM+wrapped)/max(.0001,2.*w),2.*halfSpan,smoothstep(.282,.51,fw));
}
void curtainWall(inout vec3 base,inout vec3 light,inout float spec,inout float shine,
                 vec3 n,vec3 ray,vec3 ref,float dist,float fres,float day,float warm,bool lobby){
    // Local face metres come from the vertices, including on rotated
    // lots. Fit whole floors, then fit one to four panes to each suite.
    vec2 direction=vec2(-n.z,n.x);
    float id=floor(faceData.z*617.+.5);
    float style=hash(vec2(id,17.3));
    float face=floor(1.7*n.x+4.1*n.z+.5);
    vec2 dims=faceData.xy;
    vec2 rooms=max(vec2(1.),floor(dims/(lobby?vec2(4.2,3.37):vec2(4.8,3.62))+.5));
    vec2 a=modelPos.xy*rooms/max(vec2(.01),dims);
    vec2 grid=floor(a),cell=fract(a);
    vec2 fw=max(fwidth(a)*.55,vec2(.0002));
    float panels=clamp(floor((dims.x/rooms.x)/(1.318+.306*style)+.5),1.,4.);
    float paneX=cell.x*panels;
    float bay=floor(paneX);
    float width=fw.x*panels;
    float column=fract(paneX);
    // Room occupancy clusters by floor and by office suite, with a
    // shared colour temperature and independent roller shades.
    float band=hash(vec2(grid.y,id));
    vec2 row=vec2(id+.927*face,grid.y+style);
    float unit=hash(row+vec2(floor((grid.x+band*2.)*.52),4.));
    float suite=hash(row+vec2(grid.x,15.07));
    float sheet=hash(row+vec2(floor(a.x*panels),2.713));
    vec3 tint=mix(vec3(1.,.73,.464),vec3(.855,.913,.954),smoothstep(.37,.949,.328*style+.52*band+.152*suite));
    float work=.488*band+.293*unit+.219*suite;
    float on=smoothstep(lobby?.232:.55,lobby?.272:.616,work-.116*day);
    float lit=on*(.364+.434*unit+.202*sheet);
    float sill=lobby?.026:mix(.103,.212,style);
    float head=lobby?.954:.897;
    float vision=ribbon(cell.y,(head-sill)*.5,sill,fw.y);
    float frame=.018+.014*step(.718,style);
    float span=ribbon(column,.5-frame,frame,width);
    float gasket=ribbon(cell.x,.488,.012,fw.x);
    float glaze=vision*span*gasket;
    float nearLimit=streetDetail==2?112.:streetDetail==1?66.:31.;
    float fine=pass==0?1.-smoothstep(.57*nearLimit,nearLimit,dist):0.;
    float middle=streetDetail>0&&pass==0?1.-smoothstep(nearLimit,nearLimit*4.44,dist):0.;
    vec3 glassSky=surroundings(P,ref,day,warm,insideSkyline(P.xz)?middle:0.,style);
    float hem=mix(.35,.99,.159*sheet+.841*unit);
    float blind=(1.-smoothstep(.36,.684,suite))*smoothstep(hem-fw.y,hem+fw.y,cell.y);
    float ceiling=ribbon(cell.y,.026,head-.122,fw.y);
    float weave=1.-smoothstep(.12,.43,fw.y*26.);
    vec3 shades=mix(vec3(.255,.262,.257)*(.14+.88*day),tint*.527,lit)*(.849+.13*cos(cell.y*164.)*weave);
    vec3 room=vec3(.129,.157,.168)*(.11+.73*day)+tint*lit*(.139+.256*cell.y+.378*ceiling);
    if(fine>.001){
        vec3 view=vec3(dot(ray.xz,direction),ray.y,max(.0001,-dot(ray,n)));
        room=mix(room,recessed(cell,view,lit,suite,tint,day,lobby),fine);
    }
    room=mix(room,shades,blind);
    // Metal-coated glazing is reflective even when the office is dark.
    float coating=clamp((lobby?.231:.498)+.526*fres+.135*style-.213*lit,.118,.936);
    vec3 pane=mix(room,glassSky,coating);
    pane*=mix(vec3(.928,.969,1.),.527+1.27*base,.53)*(.884+.157*sheet+.065*band);
    pane+=tint*lit*(.072+.211*(1.-day))*(.86+.35*ceiling-.24*blind);
    float cap=lineAA(cell.y-head,.014,fw.y);
    float lip=lineAA(column-frame,.011,width);
    float trim=1.-span*gasket;
    vec3 beam=mix(vec3(.156,.179,.184),vec3(.426,.417,.39),smoothstep(.41,.819,style));
    vec3 casing=mix(beam,vec3(.338,.355,.354),trim)*(.838+.133*band+.31*cap+.374*lip);
    base=mix(casing,vec3(.027,.035,.042),glaze);
    light+=pane*glaze+.112*glassSky*(1.-vision)*span;
    spec=mix(.105,.69,glaze);shine=194.;
}

// Offset to the Esplanade carriageway. Match the swept 9.5 m turns in
// the wheel/surface solver. All start-basin geometry is local to the port.
void quayStreet(inout vec3 base,inout vec3 light,inout vec3 n,
                inout float spec,inout float shine,float dist,float day) {
    float fw=clamp(length(fwidth(P.xz))*.412,.001,3.);
    vec2 uv=P.xz;
    vec2 st=abs(n.y)>.5?uv:vec2(uv.x+uv.y,P.y);
    vec2 m=mat2(.14,.108,-.108,.14)*st;
    vec3 micro=texture(noiseMap,st*.135).rgb-.5;
    vec3 stain=texture(noiseMap,st*.023).rgb-.5;
    vec3 rock=texture(soilColor,vec3(m,2.)).rgb;
    float sand=.174*micro.r+.18*stain.b+.12*micro.b;
    if(n.y<.81){
        float wet=1.-smoothstep(-2.08,-.874,P.y+.168*micro.g+.219*stain.r);
        float lip=lineAA(fract(st.x/3.16)-.5,.013,fw*.317);
        base=(.161+.513*rock+sand)*(1.-.427*wet-.197*lip);
        spec=.187*wet+.062;shine=48.;
        return;
    }
    vec2 q=vec2(abs(P.x)-152.,-117.1-P.z);
    float offset=length(max(q,vec2(0.)))+min(0.,max(q.x,q.y))-9.5;
    float side=abs(offset);
    float trunk=abs(P.x-14.);
    float line=min(side-3.16,trunk-5.43);
    float road=1.-smoothstep(-fw,fw,line);
    vec3 paving=texture(soilColor,vec3(P.xz*.214,3.)).rgb;
    float block=hash(floor(P.xz*.876));
    vec2 joint=abs(fract(P.xz*.876)-.5);
    float cut=lineAA(.5-max(joint.x,joint.y),.009,fw);
    vec3 concrete=(vec3(.246,.241,.226)+.39*rock+sand)*(.898+.134*block-.268*cut);
    float wear=lineAA(line-.134,.036,fw);
    float gutter=lineAA(line+.045,.099,fw);
    float track=abs(abs(side-1.521)-.841);
    float crossing=1.-smoothstep(5.769,7.71,trunk);
    float clear=1.-smoothstep(3.26,4.63,side);
    float direction=step(trunk-5.43,side-3.16);
    float curb=lineAA(line-.094,.091,fw);
    concrete=mix(concrete,vec3(.499,.479,.441)+sand,curb);
    concrete*=1.-.351*wear;
    vec3 surface=vec3(.149,.156,.161)+.234*paving+sand*.643;
    surface*=.937-.22*gutter-.148*(1.-smoothstep(.067,.512,track))*(1.-crossing);
    float u=q.x>q.y?P.z:P.x;
    float dash=1.-smoothstep(1.21-fw,1.22+fw,abs(mod(u+.5,5.)-2.5));
    float paint=.844+.16*stain.g+.139*micro.g;
    float edge=lineAA(line+.29,.072,fw);
    float orange=lineAA(mix(side,trunk,direction),.077,fw)*dash*(1.-crossing*clear);
    float zebra=1.-smoothstep(.152-fw,.153+fw,abs(fract(u/.83)-.5));
    zebra*=max((1.-smoothstep(1.015,1.10,abs(side-4.436)))*step(trunk,5.02),
               (1.-smoothstep(1.44,1.53,abs(trunk-8.46)))*step(side,2.71));
    surface=mix(surface,vec3(.812,.813,.773),max(edge,zebra*(1.-smoothstep(.141,.407,fw)))*paint);
    surface=mix(surface,vec3(.929,.714,.342),paint*orange);
    base=mix(concrete,surface,road);
    if(dist<87.){
        vec2 detail=texture(soilSlope,vec3(P.xz*.214,3.)).rg-.5;
        n=normalize(n+vec3(detail.x,.0,detail.y)*.216*(1.-smoothstep(31.,87.,dist)));
    }
    spec=mix(.047,.094,road);shine=52.;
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

// Trace one room in pane coordinates. The street side is open, the
// return walls meet the back wall at the exact corners. The free-standing
// display uses a second intersection. None of the furniture is a draw call.
vec3 shopInterior(vec2 q,vec2 size,vec3 view,int trade,float id,vec2 fw,float day){
    float layer=float(textureSize(wallColor,0).z-9+trade);
    // A 60 cm washer stays 60 cm wide in the wider bays. Repeat a run
    // of fixtures or crop it at the return instead of stretching the glass.
    float width=size.x;
    float height=size.y+.168;
    float ratio=(2.67/6.48)*width/height;
    float depth=3.25+.483*id;
    vec3 start=vec3(1.-q.x/size.x,(q.y+.168)/height,0.);
    vec3 d=vec3(-view.x/width,view.y/height,view.z/depth);
    if(fract(id*17.78)>.5){
        start.x=1.-start.x;
        d.x=-d.x;
    }
    vec3 side=step(vec3(0.),d);
    vec3 t=abs(side-start)/max(abs(d),vec3(.00001));
    float span=min(t.x,min(t.y,t.z));
    vec3 hit=clamp(start+span*d,0.,1.);
    float repeatX=fract((hit.x-.5)*ratio+.5);
    float lod=clamp(log2(max(1.,max(fw.x*113.,fw.y*101.)*(1.+.229*span))),.0,3.5);
    // Shelf colours were baked with ceiling lights and ambient occlusion.
    // Use a mix of warm and cool lamps, some stores have closed at night.
    vec3 tint=(trade==4||trade==3||trade==7)?vec3(.894,.958,1.):vec3(1.,.829,.628);
    float lamp=mix(.22,1.,smoothstep(.138,.376,fract(7.67*id+layer*.47)));
    float level=(.319+.438*lamp)*(1.-.428*day)+.276*day;
    vec3 c;
    if(t.y<min(t.x,t.z)){
        vec2 tile=hit.xz*vec2(9.,5.);
        vec2 border=abs(fract(tile)-.5);
        float grout=1.-smoothstep(.013,.044,min(border.x,border.y));
        if(d.y>0.){
            vec2 f=abs(fract(hit.xz*vec2(3.,2.))-.5);
            float strip=(1.-smoothstep(.208,.232,f.x))*(1.-smoothstep(.032,.063,f.y));
            c=vec3(.518-.144*grout)+2.08*strip*lamp;
        }else{
            float shadow=textureLod(wallGlass,vec3((vec2(8.)+vec2(repeatX,hit.z)*vec2(496.,176.))/512.,layer),
                                    max(.0,lod-.86)).r;
            c=vec3(.524,.531,.514)*(.92+.182*hash(floor(tile))-.263*grout)*(1.-.88*shadow);
        }
    }else{
        vec2 uv;
        if(t.x<t.z){
            uv=vec2(d.x<0.?8.:264.,200.)+vec2(hit.z,hit.y)*vec2(240.,120.);
        }else
            uv=vec2(8.)+vec2(repeatX,hit.y)*vec2(496.,176.);
        c=textureLod(wallColor,vec3(uv/512.,layer),lod).rgb;
        c*=.759+.234*hit.y+.127*(1.-hit.z);
    }
    float counter=.317/d.z;
    if(counter<span){
        vec2 pos=start.xy+counter*d.xy;
        pos.x=fract((pos.x-.5)*ratio+.5);
        vec3 uv=vec3((vec2(8.,336.)+pos*vec2(496.,168.))/512.,layer);
        float a=textureLod(wallGlass,uv,max(0.,lod-1.27)).r;
        vec3 display=textureLod(wallColor,uv,max(0.,lod-.28)).rgb;
        c=mix(c,display*(1.16+.156*day),a);
    }
    // A pendant is in front of both layers. Only trade bays with a
    // counter get this fitting. The fascia and mullions occlude it normally.
    if((trade==1||trade==2||trade==8)&&.247<span*d.z) {
        vec2 p=(start.xy+d.xy*(.247/d.z))*vec2(width,2.67);
        float pitch=width/max(2.,floor(width/1.63+.5));
        float x=abs(fract(p.x/pitch)-.5)*pitch;
        float y=p.y-2.057;
        float head=(1.-smoothstep(.083,.116,abs(y)))*(1.-smoothstep(.137,.154,x+y*.481));
        float bulb=(1.-smoothstep(.046,.067,length(vec2(x,y+.106))));
        float wire=step(.048,y)*(1.-smoothstep(.004,.02,x));
        c=mix(c,vec3(.145,.127,.09),max(wire,head));
        c+=vec3(1.,.857,.474)*lamp*(2.18*bulb+.295*exp(-6.63*length(vec2(x,y+.1))));
    }
    return c*mix(tint,vec3(1.),.405*day)*level;
}

// A BC4 layer contains the subpixel flashes and the joints at every mip.
// Surface streaks cross the tile boundary and vary by parcel.
void serviceRoof(inout vec3 base, inout float spec, inout float shine, vec2 q, vec2 width,
                 float dust,float grain,float rain,int code){
    int type = code & 3;
    const float period[4]=float[4](8.48,10.8,8.54,6.24);
    vec2 r=min(q,faceData.xy-q);
    float edge=min(r.x,r.y);
    float fw=max(width.x,width.y);
    vec2 uv=((code&4)!=0?q.yx:q)/period[type]+vec2(float(code)*.143,faceData.z);
    float layer=float(textureSize(wallGlass,0).z-4+type);
    float wear=texture(wallGlass,vec3(uv,layer)).r;
    vec2 pos=q+vec2(1.37*float(code),7.1*faceData.z);
    float stain=texture(noiseMap,pos*vec2(.063,.031)).g;
    float lip=1.-smoothstep(.28,1.22,edge);
    float wet=smoothstep(.46,.893,.49*stain+.272*dust+.364*grain+.139*lip);
    float fade=1.-smoothstep(.176,1.41,fw);
    float speckle=fade*(.247*dust+.174*grain-.21);
    base*=.316+1.292*wear+.161*(stain-.5)+speckle-.266*wet;
    base*=1.-lip*(.471+.213*stain);
    base=mix(base,vec3(.446,.441,.422)*(.812+.261*dust),lineAA(edge,.217,fw));
    spec=.031+.139*wet+.031*rain+(type==3?.077:0.);
    shine=32.+51.*wet;
}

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
            vec2 size=max(faceData.xy,vec2(.02));
            vec2 pane=q/size;
            vec3 tint=vec3(.978,.779,.554);
            vec3 room=tint*(.107+.084*day);
            float nearRoom=pass==0?1.-smoothstep(21.,streetDetail==2?84.:streetDetail==1?58.:33.,dist):0.;
            if(nearRoom>.001&&size.x>1.){
                vec2 axis=vec2(-n.z,n.x);
                vec3 view=vec3(dot(ray.xz,axis),ray.y,max(.001,-dot(ray,n)));
                int trade=int(clamp((paintedSurface.w-47.)*32.+.5,0.,8.));
                if(trade>0&&view.z>.022&&abs(n.y)<.2){
                    vec3 display=shopInterior(q,size,view,trade,faceData.z,filterM,day);
                    room=mix(room,display,nearRoom);
                }else{
                    view.xy*=vec2(4.2,3.37)/size;
                    vec3 lobby=recessed(pane,view,.87-.45*day,.34+faceData.z*.633,tint,day,true);
                    room=mix(room,lobby,nearRoom);
                }
            }
            vec3 env=surroundings(P,ref,day,warm,insideSkyline(P.xz)?nearRoom:0.,faceData.z);
            float rail=lineAA(q.y-1.18,.021,filterM.y);
            float frosting=1.-smoothstep(.33,.98,pane.y*3.4);
            float paneCoat=.186+.58*fres;
            vec3 col=mix(room*.987,env,paneCoat)*vec3(.942,.969,.988);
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
            float edge=min(q.x,faceData.x-q.x);
            float reveal=smoothstep(.014,.273,edge);
            vec2 cell=abs(vec2((fract(q.x/faceData.x*4.)-.5)*faceData.x*.25,q.y-2.099));
            vec2 rect=max(cell-vec2(.238,.08),vec2(0.));
            float radius=length(rect);
            float fw=max(filterM.x,filterM.y);
            float seal=1.-smoothstep(.083-fw,.086+fw,radius);
            float glass=1.-smoothstep(.047-fw,.052+fw,radius);
            float port=step(3.29,faceData.y)*step(.271,faceData.z);
            glass*=port;seal*=port;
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
        }else if(kind==51){
            vec2 rib=abs(fract(q/vec2(1.22,.84)+.5)-.5)*vec2(1.22,.84);
            float joint=max(lineAA(rib.x,.036,filterM.x),lineAA(rib.y,.016,filterM.y));
            base*=.668+.247*grain+.241*dust-.398*joint;
            light+=vec3(.166,.215,.249)*day*(.618+.732*fres)*(1.-joint);
            spec=.33;shine=68.;
            return;
        }else if(kind==49||kind==50){
            float runoff=.761+.23*dust+.215*grain+.124*salt-.197*rain;
            if(n.y<.13){
                float joint=lineAA((fract(q.x/.193)-.5)*.193,.011,filterM.x);
                base=mix(base,vec3(.332,.319,.286),.471)*(runoff-.132*joint-.28);
                spec=.014;shine=16.;
                return;
            }
            // Broad bands survive at altitude. Only resolve lapped tiles and
            // narrow folded ribs if a pixel is smaller than the spacing.
            float fade=1.-smoothstep(.056,.182,max(filterM.x,filterM.y));
            float streak=texture(noiseMap,q*vec2(.063,.0089)).r;
            float soot=texture(noiseMap,q*vec2(.159,.021)+faceData.z*13.).b;
            base*=runoff*(.679+.421*streak+.221*soot);
            float drain=(1.-smoothstep(.0,.41,q.y))*smoothstep(.24,.813,soot);
            base*=1.-.34*drain;
            spec=.057;shine=35.;
            if(kind==49){
                if(fade>.0){
                    float t=q.y/.314;
                    float u=q.x/.268+.5*mod(floor(t),2.);
                    float bed=lineAA((fract(t+.5)-.5)*.314,.019,filterM.y);
                    float edge=lineAA((fract(u+.5)-.5)*.268,.014,filterM.x);
                    float shade=hash(floor(vec2(u,t)));
                    float curl=.095*cos(6.28318*u)-.072*fract(t);
                    base*=1.+fade*(.046+curl+.171*shade-.428*bed-.268*edge);
                }
                base*=.75+.25*smoothstep(.01,.173,q.y);
            }else{
                float spacing=.642;
                float s=(fract(q.x/spacing+.5)-.5)*spacing;
                float seam=lineAA(s,.021,filterM.x);
                float rim=lineAA(s-.028,.012,filterM.x);
                float strip=hash(vec2(floor(q.x/spacing),faceData.z));
                base*=1.+fade*(.013+.133*strip-.418*seam+.231*rim);
                spec=.16+.12*rain;shine=55.;
            }
            return;
        }else if(kind==34 && n.y>.983){
            int code=int(fract(paintedSurface.w)*512.+.5);
            if(code>=4){
                serviceRoof(base,spec,shine,q,filterM,dust,grain,rain,code);
                return;
            }
            vec2 s=min(q,faceData.xy-q);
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
            if(dist<97.&&n.y>.73) {
                vec2 scan=mat2(1772.,1024.,-1024.,1772.)*P.xz/4096.;
                vec3 wear=texture(soilColor,vec3(scan,6.)).rgb;
                base*=mix(clamp(.263+wear*1.71,.51,1.47),vec3(1.),smoothstep(36.,97.,dist));
            }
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
    float id=faceData.z;
    // Integral numbers of window bays per face avoid half rooms at corners.
    bool industrial=slot==2||slot==3;
    float floorM=industrial?4.59:slot>=6?3.79:3.16;
    // Round before masking so 31.999998 stays an ordinary wall.
    int dressed=int(floor(paintedSurface.w*1024.+.5))&511;
    int profile=dressed&31;
    bool precast=profile>0&&profile<=16;
    bool cutStone=profile==17, boards=profile==18;
    bool rowHouse=profile>=19&&profile<=26;
    // An office podium remains stone even when the upper floors are glass.
    bool tower=profile>=27&&(slot>=6||profile>=30);
    bool office=tower&&slot>=6;
    bool gallery=profile==31;
    if(rowHouse) {
        // Several adjoining houses share a construction system. A repair
        // or a repaint can vary by address, not randomly by window.
        cutStone=id<.369;
        boards=id>.812;
    }
    float stepX=precast?6.:boards?2.64:industrial?4.18:slot>=6?3.46:3.09;
    if(office)stepX=profile==27?6.1:profile==28?3.64:4.64;
    float rooms=max(1.,floor(faceData.x/stepX+.5));
    float levels=max(1.,floor(faceData.y/floorM+.405));
    // A low-rise row keeps its doors and party walls on the same
    // integral pitch as the gables. Divide only the two gable ends.
    bool terrace=rowHouse&&((profile>=23)==(abs(n.z)>.5));
    float entries=3.+2.*float((profile-19)&3);
    if(terrace)rooms=3.*entries;
    vec2 bay=q*vec2(rooms/faceData.x,levels/faceData.y);
    if(rowHouse)bay.y=max(.002,(q.y-.594)*levels/(faceData.y-.594));
    vec2 pos=fract(bay),cell=floor(bay);
    float repeat=slot<4?3.:slot<6?6.:12.;
    if(cutStone||boards)repeat=boards?2.:3.;
    vec2 imageUV=(bay+floor(vec2(id,.37+id*.82)*repeat))/repeat;
    vec3 uv=vec3(imageUV,cutStone?10.:boards?11.:float(slot));
    vec2 dx=dFdx(bay),dy=dFdy(bay);
    vec2 du=dx/repeat,dv=dy/repeat;
    if(tower){
        // Window coverage, reveals and frames are filtered together. The
        // horizontal pitch is four suites or six residential bays.
        vec2 period=vec2(office?4.:6.,4.);
        uv=vec3((bay+vec2(floor(id*period.x),0.))/period,float(profile-14));
        du=dx/period;
        dv=dy/period;
    }
    float horizontal=pos.x;
    int part=0;
    if(precast) {
        // These integer operations are the same as Streetfront::unit.
        // Different layers may meet at a bay boundary. Take derivatives
        // before wrapping so the hardware never falls into a blurred seam.
        int level=int(cell.y),column=int(cell.x);
        int stack=(column*5+profile*3)%11;
        part=level==0?0:stack==5&&level>1?3:
            (stack==2||stack==6||stack==8)&&level>1?2:(stack+level*3+profile)%7<2?1:0;
        vec2 stretch=vec2(1.,492./1024.);
        uv=vec3(pos*stretch+vec2(0.,float(part&1)*.5+10./1024.),8.+float(part/2));
        int side=abs(n.x)>.5?(n.x>0.?1:0):(n.z>0.?3:2);
        if(level>0&&(dressed&(32<<side))==0){
            stretch=vec2(492./1024.);
            uv=vec3(pos*stretch+vec2(part/2,part&1)*.5+10./1024.,12.);
        }
        du=dx*stretch;dv=dy*stretch;
        cell.x=2.*cell.x+((part&1)==0?step(.5,pos.x):0.);
        if((part&1)==0)pos.x=fract(pos.x*2.);
    }
    vec3 pigment=textureGrad(wallColor,uv,du,dv).rgb;
    float glaze=textureGrad(wallGlass,uv,du,dv).r;
    bool entry=false;
    if(terrace){
        int side=abs(n.x)>.5?(n.x>0.?1:0):(n.z>0.?3:2);
        entry=(dressed&(32<<side))!=0&&cell.y==0.&&int(cell.x)%3==1;
        if(entry){
            // Read plain plaster from the edge of the bay behind a door.
            vec3 reveal=textureGrad(wallColor,uv+vec3((.032-pos.x)/repeat,0.,0.),du,dv).rgb;
            float cover=(1.-smoothstep(2.62,2.86,q.y))
                         *(1.-smoothstep(.32,.467,abs(pos.x-.5)));
            pigment=mix(pigment,reveal,cover);
            glaze*=1.-cover;
        }
    }
    float band=hash(vec2(cell.x,id));
    float weather=.835+.114*grain+.132*dust+.109*salt+.063*band;
    float top=faceData.y-q.y;
    float soak=.46*exp(-q.y*1.6)+.31*exp(-top*2.4);
    weather*=1.-soak-.156*exp(-q.y*.124)-.19*step(.815,salt)*exp(-top*.551);
    float albedoY=dot(pigment,vec3(.27,.61,.12));
    vec3 wall=mix(pigment,vec3(albedoY),tower?.182:slot<2?.72:slot<4?.22:.46);
    // Keep pale metal on baked service units from inheriting the full
    // plaster gain. A painted facade can exceed unit gain, an AC box cannot.
    vec3 facePaint=boards?mix(base,vec3(.721),smoothstep(.456,.803,albedoY)):
              precast?mix(base,vec3(.746),smoothstep(.561,.836,albedoY)):base;
    if(terrace) {
        float owner=hash(vec2(floor(bay.x/3.),id+12.73));
        vec3 lime=mix(vec3(.944,.809,.646),vec3(.768,.886,.944),owner);
        vec3 pot=owner<.19?vec3(.811,.599,.476):owner<.42?vec3(.696,.747,.649):lime;
        facePaint*=pot*(.913+.36*fract(7.13*owner));
    }
    wall*=facePaint*weather;
    if(rowHouse) {
        float plinth=1.-smoothstep(.76-filterM.y,.823+filterM.y,q.y);
        wall=mix(wall,vec3(.284,.274,.26)*(.696+.266*grain+.145*dust),plinth);
        wall*=1.-.176*lineAA(q.y-.786,.031,filterM.y);
        glaze*=1.-plinth;
        if(entry){
            float opening=abs((pos.x-.5)*faceData.x/rooms);
            float cut=1.-smoothstep(.66-filterM.x,.73+filterM.x,opening);
            wall*=1.-.71*cut*(1.-smoothstep(2.684-filterM.y,2.722+filterM.y,q.y));
        }
    }
    vec2 m=min(q,faceData.xy-q);
    float corner=1.-smoothstep(.086-filterM.x,.19+filterM.x,m.x);
    float fascia=1.-smoothstep(.09-filterM.y,.157+filterM.y,m.y);
    if(terrace){
        float seam=abs(fract(bay.x/3.+.5)-.5)*faceData.x/entries;
        corner=max(corner,lineAA(seam,.087,filterM.x));
        wall*=1.-.167*(1.-smoothstep(.081,.33+filterM.x,seam));
    }
    float trim=max(corner,fascia);
    glaze*=1.-trim;
    vec3 block=mix(wall,base*.437*(.78+.42*dust),trim);
    // Painted sills, stained concrete and glass respond separately to low sun.
    float close=pass==0?1.-smoothstep(23.,streetDetail==2?93.:streetDetail==1?64.:29.,dist):0.;
    if(close>.002&&slot<6&&streetDetail>0) {
        // A hard wearing plinth follows the ground, with a coping and
        // a small bevel below each recessed window. Avoid shading the glass.
        float reach=close*(1.-glaze);
        float ledge=industrial?.81:(.57+.235*step(.42,id));
        float skirting=1.-smoothstep(ledge-filterM.y,ledge+filterM.y,q.y);
        float joint=(fract(q.x/1.183)-.5)*1.183;
        float panel=lineAA(joint,.012,filterM.x);
        vec3 stone=mix(vec3(.244,.25,.261),vec3(.406,.353,.291),band*.267+.561*id);
        block=mix(block,stone*(.611+.361*dust+.219*grain-.181*panel),skirting*reach*.889);
        block*=1.+reach*(.189*lineAA(q.y-ledge,.026,filterM.y)-.286*lineAA(q.y-ledge+.071,.049,filterM.y));
        if(!industrial&&slot<2&&!precast&&!boards){
            float quoins=1.-smoothstep(.257-filterM.x,.381+filterM.x,m.x);
            float course=lineAA(fract(q.y/.423)*.423-.2115,.014,filterM.y);
            float paint=step(.53,id)*quoins*(1.-skirting);
            block=mix(block,vec3(.538,.487,.419)*(.818+.131*dust+.281*grain-.337*course),paint*reach*.616);
            float arch=(1.-smoothstep(.259,.42,abs(pos.x-.5)));
            float row=fract(bay.y)*faceData.y/levels;
            float pad=lineAA(row-.376,.052,filterM.y)-lineAA(row-.291,.067,filterM.y);
            block*=1.+reach*.247*pad*arch;
        }
    }
    // Pure masonry contributes no reflected ray, interior or lighting.
    if(glaze<=0.){
        base=block;spec=.026;shine=29.;
        return;
    }
    float room=hash(cell+id*117.);
    float shade=step(.69,room)*smoothstep(.94-room*.613,.984-room*.613,pos.y);
    float occupancy=office?.59*room+.41*hash(vec2(cell.y,id+8.25))+.074:room;
    float on=smoothstep(.746,.762,occupancy)*(1.-smoothstep(-.12,.273,sun.y));
    vec3 field=vec3(.071,.082,.085)+albedoY*.16;
    vec2 roomPos=pos;
    vec3 tint=mix(vec3(1.,.758,.487),vec3(.906,.952,1.),step(.88,band));
    if(close*glaze>.01){
        vec2 lateral=vec2(-n.z,n.x);
        vec3 sight=vec3(dot(ray.xz,lateral),ray.y,max(.001,-dot(ray,n)));
        if(gallery)roomPos=clamp(pos+.294*sight.xy/max(.14,sight.z),.002,.998);
        vec3 roomRay=recessed(roomPos,sight,on,room,tint,day,false);
        field=mix(field,roomRay,close*.666);
    }
    field=mix(field,vec3(.318,.313,.294)*(.84+.34*dust),shade*.718);
    // Window treatments sit behind the glazing. Moving closer to the
    // wall reveals the small separation between a curtain and the frame.
    if(close*glaze>.006&&slot<6&&!industrial) {
        vec2 panePos=(pos-.5)/vec2(slot<2?.49:.714,slot<2?.51:.697)+.5;
        if(gallery)panePos=(roomPos-.5)/vec2(.87,.732)+.5;
        if(boards)panePos=(pos-vec2(.5,.535))/vec2(.391,.389)+.5;
        if(cutStone)panePos=(pos-vec2(.5,.54))/vec2(.398,.539)+.5;
        if(precast){
            // Keep a wide cage in one room, fit a full-height sliding door
            // alongside the smaller window in the balcony module.
            vec4 opening=vec4(horizontal>.5?.734:.266,.553,.281,.434);
            if(part==1)opening=vec4(.5,.553,.382,.434);
            if(part==2)opening=horizontal>.5?vec4(.70,.448,.384,.716):vec4(.25,.553,.21,.434);
            if(part==3)opening=vec4(.818,.531,.144,.362);
            panePos=(vec2(horizontal,pos.y)-opening.xy)/opening.zw+.5;
        }
        vec2 drift=vec2(dot(ray.xz,vec2(-n.z,n.x)),ray.y)/max(.13,-dot(ray,n));
        vec2 inset=panePos+vec2(.047,.074)*drift;
        vec2 size=max(vec2(.0004),filterM*vec2(.61,.79));
        float fan=hash(cell.yx+vec2(71.32,1.034)*id+23.71);
        float draw=mix(.039,.697,fan*fan);
        float hem=.978-.88*smoothstep(.633,1.,room);
        float roller=smoothstep(hem-size.y,hem+size.y,inset.y);
        float gap=abs(inset.x-.5-.072*(band-.5));
        float fold=smoothstep(.5-draw-size.x,.5-draw+size.x,gap);
        float ruffle=cos(inset.x*57.+room*19.+.63*inset.y);
        float slats=cos(inset.y*152.);
        float foldLight=1.+.158*ruffle*(1.-smoothstep(.017,.055,size.x));
        float slatLight=.937+.183*slats*(1.-smoothstep(.003,.024,size.y));
        float screen=step(.617,room);
        float mask=mix(fold,roller,screen);
        shade=mix(shade,mask,close);
        vec3 linen=mix(vec3(.347,.411,.421),vec3(.745,.637,.509),band);
        linen*=mix(foldLight,slatLight,screen)*(.65+.38*fan);
        float shadow=1.-.39*smoothstep(.84,1.09,inset.y);
        field=mix(field,linen*shadow,mask*close);
        field*=1.-.17*smoothstep(.399,.504,max(abs(panePos.x-.5),abs(panePos.y-.5)))*close;
    }
    float reflectance=(office?.518:slot>=6?.355:.258)+.575*fres;
    vec3 sky=surroundings(P,ref,day,warm,insideSkyline(P.xz)?close:0.,id);
    sky=mix(sky,vec3(dot(sky,vec3(.282,.51,.208))),.34);
    vec3 pane=mix(field*(.083+.89*day),sky,reflectance)*(.715+.314*room);
    pane+=tint*on*(.16+.48*albedoY+.239*shade);
    if(office)
        pane*=mix(vec3(.633,.867,.987),vec3(.991,.841,.704),smoothstep(-.263,.117,base.r-base.b));
    if(gallery)pane*=.797;
    base=mix(block,pigment*.201,glaze);
    light+=pane*glaze;
    spec=mix(.026,.66,glaze);
    shine=mix(29.,171.,glaze);
}
