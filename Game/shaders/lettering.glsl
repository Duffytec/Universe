// Shops share the existing single-channel window mask array. Each fragment
// samples one run (a name or a business) rather than a desktop font atlas.
// The centre divider lies inside both masks' gutters even at oblique angles.
void shopPanel(inout vec3 base,inout vec3 light,float day,float dist,vec3 normal) {
    vec2 dim=max(faceData.xy,vec2(.001));
    vec2 p=modelPos.xy;
    vec2 edge=min(p,dim-p);
    vec2 fw=max(fwidth(p),vec2(.001));
    float border=min(edge.x,edge.y);
    float rim=1.-smoothstep(.014,.033+fw.y,border);
    float runoff=texture(noiseMap,p*vec2(.337,.19)).r;
    base*=.91+.19*runoff-.284*rim;
    if(dim.x<.36||dim.y<.23||abs(normal.y)>.35||dist>=101.) return;
    int code=int(faceData.z);
    int region=(code>>3)&15, trade=code&7, name=(code>>7)&7, finish=(code>>10)&7;
    bool blade=(code&8192)!=0, upright=blade&&region==1;
    bool neon=finish>=3&&finish<=6;
    vec2 q=(p-dim*.5)*vec2(-1.,1.);
    // A single baseline. Adjust for the actual width of the Chinese titles.
    // For Arabic, move whole words. The baked connected script stays intact.
    float word=region==1?((trade==5||trade==7)?1.62:(trade==2||trade==6)?3.12:2.36):4.08;
    float span=region==1?1.56:1.99;
    float pitch=min(dim.y,dim.x/(blade?2.07:(word+span+.57)));
    float rtl=region==8?-1.:1.;
    bool mark=blade || rtl*q.x < (span-word)*.5*pitch;
    float mid=blade?0.:rtl*(mark?-(word+.226):(span+.226))*.5*pitch;
    float cells=mark?2.:4.;
    vec2 uv=(q-vec2(mid,0.))/pitch/vec2(cells,1.)+.5;
    if(upright){
        // Cut the two Han characters apart, with the first on top.
        pitch=min(dim.x,dim.y*.5);
        float s=q.y>0.?1.:-1.;
        uv=vec2(.5-.18*s+.5*q.x/pitch,.5+q.y/pitch-.391*s);
    }
    int layer=mark?8+region/4:region/2;
    float column=float(mark?region%4:region%2);
    vec2 tile=vec2(cells*.125,.125);
    vec2 offset=tile*vec2(column,float(7-(mark?name:trade)));
    vec2 inner=clamp(uv,vec2(.078/cells,.086),vec2(1.-.078/cells,.914));
    vec3 address=vec3(offset+inner*tile,float(textureSize(wallColor,0).z+layer));
    // Derivatives of the continuous baseline avoid a mip spike across runs.
    vec2 dx=dFdx(q)*(.125/pitch),dy=dFdy(q)*(.125/pitch);
    float visible=(1.-smoothstep(.071,.234,fw.y/pitch))*(1.-smoothstep(52.,101.,dist));
    float fringe=visible*(1.-smoothstep(.478,.5,max(abs(uv.x-.5),abs(uv.y-.5))));
    float mask=textureGrad(wallGlass,address,dx,dy).r*fringe;
    float trim=lineAA(border-.057,.009,.5*max(fw.x,fw.y))*visible;
    vec3 warm=vec3(1.,.715,.282);
    vec3 type=finish==7?vec3(.084,.109,.128):finish==2?warm:vec3(.989,.952,.823);
    if(finish==2){
        // Narrow brass fillet and double corner keys on red lacquer.
        vec2 turn=abs(edge-vec2(.117));
        float corner=1.-smoothstep(.012,.019+fw.y,min(turn.x,turn.y));
        trim=max(trim,corner*visible*(1.-smoothstep(.163,.179+fw.y,max(edge.x,edge.y))));
        type*=.924+.076*runoff;
    }else if(finish==1)trim=0.;
    base=mix(base,type,mask);
    base=mix(base,type,trim*(finish==2?.857:.417));
    float lit=1.-day;
    if(neon) {
        vec3 tube=finish==4?vec3(1.,.443,.091):finish==5?vec3(.023,.816,.639):
                  finish==6?vec3(1.,.079,.112):vec3(.572,.786,1.);
        // Sample a coarser version of this same glyph to light the backing.
        // No scene colour copy, extra draw, light buffer or per-shop texture.
        float halo=lit>.01?textureLod(wallGlass,address,2.14).r*fringe:0.;
        light+=tube*(.271*mask+lit*(1.89*mask+.538*trim+.548*halo));
        light+=vec3(1.,.829,.678)*(.18*lit*mask);
    }else if(finish==7){
        light+=vec3(.641,.579,.443)*lit*(1.-mask)*(.87-.51*rim)*visible;
    }else{
        float fixture=finish==2?.593:finish==1?.048:.108;
        light+=type*(.123*mask+lit*fixture*(mask+trim*.28));
    }
}
