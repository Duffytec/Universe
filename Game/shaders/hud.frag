#version 330 core
in vec2 uv;
in vec4 col;
uniform sampler2D atlas;
out vec4 pixel;
void main(){
    float coverage=1.;
    if(uv.x>=0.)coverage=texture(atlas,uv).r;
    else if(uv.x>-.995&&uv.x<=-.965)coverage=clamp((1.-abs(uv.y))*(uv.x+.99)*1000.,0.,1.);
    else if(uv.x>-.964){
        vec2 q=vec2((uv.x+.5)*2.5,uv.y*2.-1.);
        float d=dot(q,q);
        if(uv.y<-.02){
            // Street trees. Device-space signed coordinates are
            // reserved outside the glow quads' vertical range.
            q.y=(uv.y+.51)/.475;
            d=dot(q,q);
            float width=max(.001,fwidth(d));
            coverage=1.-smoothstep(.77-.61*width,.77+.61*width,d);
        }else coverage=exp(-d*6.7)+.16*(1.-smoothstep(.0,1.,d));
    }
    pixel=vec4(col.rgb,col.a*coverage);
}
