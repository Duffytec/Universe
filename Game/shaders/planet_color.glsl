uniform sampler2DArray planetLuma,planetChroma;
// 4x4 luminance tiles and quarter-size chroma, packed offline. Explicit LOD
// keeps the small discs stable even in divergent ray/planet intersections.
vec3 mapColor(int layer,vec2 st,float lod) {
    vec3 q=vec3(st,float(layer));
    float y=textureLod(planetLuma,q,lod).r;
    vec2 c=textureLod(planetChroma,q,max(lod-2.,0.)).rg-vec2(128./255.);
    return y+vec3(1.402*c.y,-.34414*c.x-.71414*c.y,1.772*c.x);
}
