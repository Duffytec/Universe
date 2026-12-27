float firstLeg(float longitude,float phase,float offset,float w) {
    float delta=fract(offset-phase*.1-longitude);
    float k=(delta<=w||delta>=1.-w)?0.:ceil((delta-w)*10.);
    return k<10.&&k<=10.*(delta+w)?.1*(k+phase):2.;
}
float passTime(vec2 st) {
    float c=sin(PI*st.y);
    float halfAngle=.195090322; // sin(11.25 degrees)
    float w=c<=halfAngle?.5:asin(halfAngle/c)*(.5/PI);
    return min(firstLeg(st.x-.5,.5*st.y,.25,w),firstLeg(st.x-.5,1.-.5*st.y,.75,w));
}
