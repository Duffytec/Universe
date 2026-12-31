// Same azimuth arrangement and deterministic sub-ring shift in the
// prepass and at sampling. Both coordinates refer to pixel centres.
vec2 castBeam(vec2 uv,vec2 cell) {
    vec2 angle=(2.*uv-1.)*atan(slope);
    if (panorama!=0) angle.y=(uv.y-.5)*1.0471975512;
    if(trail>0){
        float phase=fract(cell.x*.61803399+cell.y*.38196601+float(trail)*.41421356);
        angle.y+=(phase-.5)*rowPitch;
    }
    float ca=cos(angle.x);
    vec2 p=vec2(sin(angle.x),tan(angle.y))/(ca*slope);
    if(panorama==3) {
        // Aerial head. One ring per depression angle.
        float a=6.283185307*(uv.x+cell.y*.001937+float(trail)*.01533);
        float radius=tan(max(.0,angle.y+.5235987756));
        p=vec2(cos(a),sin(a))*radius/slope;
    }
    return p;
}
vec2 alternateBeam(vec2 p,vec2 cell) {
    float phase=fract(cell.x*.47213595+cell.y*.75487767+float(trail)*.61803399);
    return vec2(clamp(p.x+.007*fract(phase*12.143),-.999,.999),-.20+.876*phase);
}
