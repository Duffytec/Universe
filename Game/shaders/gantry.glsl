// Two banks of lamps fixed to the launch deck and two rows on the
// service tower. Only fragments in a night pad shot enter this path.
uniform vec4 padLight;
vec3 serviceBank(vec3 gap,vec3 n,vec3 v,vec3 tint,float width){
    float d2=dot(gap,gap);
    vec3 l=gap*inversesqrt(max(d2,.01));
    float diffuse=.42+.58*dot(n,l);
    float shine=pow(max(0.,dot(reflect(-l,n),v)),22.);
    return max(0.,diffuse+.37*shine)*tint*(width/(width+d2));
}
vec3 serviceLight(vec3 position,vec3 n,vec3 v){
    vec3 p=position-padLight.xyz;
    if(dot(p,p)>12321.)return vec3(0.);
    vec3 a=serviceBank(vec3(11.4,8.,12.5)-p,n,v,vec3(.89,.94,1.),553.);
    vec3 b=serviceBank(vec3(-11.4,8.,12.5)-p,n,v,vec3(1.,.79,.56),451.);
    vec3 c=serviceBank(vec3(0.,clamp(p.y,10.,57.),-6.)-p,n,v,vec3(.65,.79,1.),57.);
    if(p.x>15.)c+=serviceBank(vec3(55.,5.,7.)-p,n,v,vec3(.85,.9,1.),310.)*smoothstep(15.,36.,p.x);
    return (a+b+c)*padLight.w;
}
