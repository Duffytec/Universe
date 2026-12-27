"""Integrate molecular, aerosol and ozone columns once in a spherical shell.
The fourth component stores the molecular centroid distance for shading.
All distances in km. The view shader has separate branches at the horizon.
"""
from pathlib import Path
import numpy as np

EARTH, TOP = 6371., 100.
N, H, STEPS = 160, 160, 320

def columns(h, mu, ground, steps):
    r=EARTH+h
    impact2=r*r*(1.-mu*mu)
    length=np.where(ground,
                    -r*mu-np.sqrt(np.maximum(0.,EARTH**2-impact2)),
                    -r*mu+np.sqrt(np.maximum(0.,(EARTH+TOP)**2-impact2)))
    length=np.maximum(0.,length)
    # Warped midpoint integration, dense at both ends for long limb paths.
    t=(1.-np.cos(np.linspace(0.,np.pi,steps+1)))*.5
    ds=length[...,None]*np.diff(t)
    d=length[...,None]*((t[1:]+t[:-1])*.5)
    z=np.maximum(0.,np.sqrt(impact2[...,None]+(r[...,None]*mu[...,None]+d)**2)-EARTH)
    rweight=np.exp(-z/8.)*ds
    ray=rweight.sum(-1)
    mie=(np.exp(-z/1.2)*ds).sum(-1)
    ozone=(np.maximum(0.,1.-np.abs(z-25.)/15.)*ds).sum(-1)
    avg=(rweight*d).sum(-1)/np.maximum(1.e-8,ray)
    return np.stack([ray,mie,ozone,avg],axis=-1)

def main():
    x=np.linspace(0.,1.,N)
    z=TOP*np.linspace(0.,1.,H)**2
    table=np.empty((H,N*2,4))
    for i,h in enumerate(z):
        c=-np.sqrt(1.-(EARTH/(EARTH+h))**2)
        mu=np.r_[c-(1.+c)*(1.-x)**2,c+(1.-c)*x*x]
        table[i,:]=columns(h,mu,np.arange(N*2)<N,STEPS)
    assert np.isfinite(table).all() and np.max(table)<4000.
    assert abs(table[0,-1,0]-8.)<.001 and abs(table[0,-1,1]-1.2)<.001
    assert (table[:,N-1,0]<=table[:,N,0]+1.e-4).all()
    print('zenith, tangent, limb',table[0,-1],table[0,N],table[-1,N])
    table.astype('<f2').tofile(Path(__file__).resolve().parents[1]/'data'/'air.bin')

if __name__=="__main__":
    main()
