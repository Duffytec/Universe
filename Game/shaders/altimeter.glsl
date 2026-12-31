uint word(int address){
    ivec2 p=redPlanet!=0?ivec2(address&2047,address>>11):ivec2(address%3060,address/3060);
    return texelFetch(terrain,p,0).x;
}
float sampleHeight(ivec2 c){
    if(c.y<0)return poles.x;
    if(c.y>=2880)return poles.y;
    c.x=(c.x+5760)%5760;
    int index=(c.y>>3)*720+(c.x>>3);
    int k=(c.y&7)*8+(c.x&7);
    if(redPlanet!=0){
        uint meta=word(index);
        if((meta&0x80000000u)==0u){
            ivec2 m=ivec2((meta>>15u)&255u,(meta>>23u)&255u)-128;
            ivec2 t=(c&7)*2-7;
            return float(int(meta&32767u)-8192)+(2./7.)*float(m.x*t.x+m.y*t.y);
        }
        int pos=int(meta&0x7fffffffu);
        uint range=word(pos),span=range>>16u;
        uint mask=span>3840u?255u:15u;
        int stepBits=span>3840u?8:4;
        uint data=word(pos+1+((k*stepBits)>>5));
        uint code=(data>>uint(k*stepBits&31))&mask;
        return float(int(range<<16u)>>16)+float(code*span)/float(mask);
    }
    int base=index*17;
    uint head=word(base);
    uint v=(word(base+1+(k>>2))>>uint((k&3)*8))&255u;
    return .5*float(int(head<<16u)>>16)+float(v*(head>>16u))*(.5/255.);
}

// Decode a bilinear height and the local metric gradient in one pass.
vec3 planetGrade(vec2 st) {
    vec2 p=st*vec2(5760.,-2880.)+vec2(-.5,2879.5);
    ivec2 c=ivec2(floor(p));
    vec2 t=fract(p);
    float a=sampleHeight(c),b=sampleHeight(c+ivec2(1,0)),f=sampleHeight(c+ivec2(0,1)),d=sampleHeight(c+1);
    vec2 row=mix(vec2(a,f),vec2(b,d),t.x);
    float east=mix(b-a,d-f,t.y)/(3697.46*max(.06,sin(st.y*PI)));
    return vec3(east,(row.x-row.y)/3697.46,mix(row.x,row.y,t.y));
}
