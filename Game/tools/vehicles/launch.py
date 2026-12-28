"""Adapt NASA's Saturn V first/second stages to independent stack sockets."""
from dataclasses import replace
import numpy as np
from bank import Finish
from readers import extent
from exploration import nasa


def cylinder_uv(p):
    # Unwrap the seam to prevent interpolation across the full circumference.
    v=p.pos
    u=np.arctan2(v[:,1],v[:,0])/(2.*np.pi)+.5
    seam=np.ptp(u[p.tri],axis=1)>.5
    uv=np.stack([u, v[:,2]],axis=1)
    if not seam.any():
        return replace(p,uv=uv)
    i=p.tri[seam]
    uv2=uv[i].reshape((-1,2))
    uv2[:,0]+=(uv2[:,0]<.5)
    tri=p.tri.copy()
    tri[seam]=np.arange(len(v),len(v)+len(uv2)).reshape(-1,3)
    return replace(p,pos=np.vstack([v,v[i.ravel()]]),nrm=np.vstack([p.nrm,p.nrm[i.ravel()]]),
                   uv=np.vstack([uv,uv2]),tri=tri)


def stack(bank,root):
    f=nasa(root,'Saturn V')
    src=list(f.iterate())
    # Geometry in the museum model is authored as one continuous skin.
    # Split exactly on the existing S-IC/S-II boundary rings. Decouple
    # the centre F-1 and instance it at the selected engine sockets.
    def shade(p):
        if p.mat in ('blinn2SG','fin_blinn2SG'):
            return Finish((.099,.112,.137),.47,.10,effect=8)
        if p.mat in ('blinn4SG','blinn3SG','blinn6SG'):
            return Finish((.67,.622,.525),.365,.64,effect=8)
        if p.mat=='blinn5SG':
            return Finish((.747,.763,.78),.389,.42,effect=8)
        if p.mat=='blinn8SG':
            return Finish((.876,.892,.918),.36,.17,effect=8)
        # Unmarked enamel replaces national identification decals.
        return Finish((.948,.945,.931),.427,.16,effect=8)

    for k,(label,y0,y1) in enumerate((('FirstTank',.2798,5.524665),('SecondTank',5.524665,8.426692))):
        body=[]
        for p in src:
            if p.node.startswith('polySurfa'):
                continue
            if p.node=='pCylinder1':
                y=p.pos[p.tri,1]
                take=(y.min(1)>=y0-.001)&(y.max(1)<=y1+.001)
                if not take.any():continue
                p=p.subset(take)
            elif not (y0<p.pos[:,1].mean()<y1):
                continue
            # Width is measured per unit radius, length from forward ring.
            matrix=np.array([[1./.62,0,0],[0,0,1./.62],[0,-1./(y1-y0),0]])
            p=p.transform(matrix,[.01049/.62,-.74301/.62,y1/(y1-y0)])
            body.append(cylinder_uv(p))
        bank.add(label,body,shade,(6800,1690,327) if not k else (2750,840,214),12)
    engine=[p for p in src if p.node=='polySurfa4']
    lo,hi=extent(engine)
    origin=.5*(lo+hi)
    # One unit diameter, mount at z=0, rim at z=1.388. Engine clusters
    # retain the loadout's centre spacing, not the historical F-1 layout.
    r=.966/(hi[0]-lo[0])
    l=1.388/(hi[1]-lo[1])
    rig=np.array([[r,0,0],[0,0,r],[0,-l,0]])
    bell=[cylinder_uv(p.transform(rig,(-r*origin[0],-r*origin[2],l*hi[1]))) for p in engine]
    def metal(p):
        colour={'blinn4SG':(.46,.345,.262),'blinn6SG':(.563,.575,.581)}
        return Finish(colour.get(p.mat,(.257,.27,.287)),.365,.47,effect=9)
    bank.add('Chamber',bell,metal,(4000,839,128),18)
