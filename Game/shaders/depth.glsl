// All ground geometry, including transparent effects and the moving
// water mesh, uses the same positive forward view depth. Preserve the
// 8 cm near plane. The far shell covers the corners of the 21 km square.
const float farMetres = 32768.;
const float nearMetres = .08;
const float depthK = farMetres/(farMetres-nearMetres);
float linearClip(float z){return z*(2.*depthK-1.)-2.*nearMetres*depthK;}
float metricZ(float d){return (nearMetres*depthK)/(depthK-d);}
