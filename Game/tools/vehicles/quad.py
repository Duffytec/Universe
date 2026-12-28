"""Meter-accurate quadrotors. Preserve motor coordinates at all LODs."""
from xml.etree import ElementTree
import numpy as np
from bank import Finish
from readers import Part
from tevy import Tevy


def blade(p, hub):
    # Point the long axis along X, without moving the shaft. This lets
    # the rotational shutter replace a moving part without a phase jump.
    v = p.pos - hub
    axis = np.linalg.eigh(np.cov(v[:,[0,2]].T))[1][:,-1]
    x,z = axis
    r = np.array([[x,0.,z],[0.,1.,0.],[-z,0.,x]])
    return p.transform(r, -r @ hub)


def micro(bank,root):
    folder = root/'menagerie/bitcraze_crazyflie_2'
    doc = ElementTree.parse(folder/'cf2.xml')
    colors = {m.attrib['name']:np.fromstring(m.attrib['rgba'],sep=' ')[:3]
              for m in doc.findall('./asset/material')}
    coat = {}
    parts = []
    for geom in doc.findall(".//geom[@class='visual']"):
        name,material = geom.attrib['mesh'],geom.attrib['material']
        rows = (folder/'assets'/(name+'.obj')).read_text().splitlines()
        v = np.array([s.split()[1:] for s in rows if s.startswith('v ')],float)
        n = np.array([s.split()[1:] for s in rows if s.startswith('vn ')],float)
        faces = np.array([[a.split('//') for a in s.split()[1:]] for s in rows if s.startswith('f ')],int)-1
        indices, remap = np.unique(faces.reshape(-1,2),axis=0,return_inverse=True)
        p = Part(name,material,0,v[indices[:,0]],n[indices[:,1]],
                 np.zeros((len(indices),2)),remap.reshape(-1,3))
        # Align the average motor axis of the engineering mesh with the body.
        # CF axes +X nose, +Z up. All OBJ dimensions are in metres.
        p = p.transform(np.array([[0.,-1.,0.],[0.,0.,1.],[-1.,0.,0.]]),
                        (-.000704,0.,-.00064))
        metal = material in ('polished_gold','burnished_chrome')
        coat[material] = Finish(colors[material],.251 if metal else .55,.74 if metal else .116)
        if material == 'propeller_plastic':
            centre = p.pos[p.tri].mean(axis=1)
            spin = p.subset((centre[:,0]>0.) & (centre[:,2]<0.))
            assert len(spin.tri)==792
            spin = blade(spin, np.array([.032658,.012941,-.032658]))
        else:
            parts.append(p)
    assert len(parts)==6
    bank.add('Crazyflie',parts,lambda p:coat[p.mat],(6280,1584,375),12)
    bank.add('MicroBlade',[spin],lambda p:coat[p.mat],(476,115,29),6)


def cargo(bank,root):
    f = Tevy(root,'quad-rotor-recon-drone',bank.work)
    parts,coat = f.parts(),f.palette(bank)
    airframe = [p.transform(np.eye(3),(0.,-.236,0.)) for p in parts
                if p.node.startswith(('quad_drone','gimbal'))]
    camera = [p.transform(np.eye(3),(0.,-.14,.15)) for p in parts if p.node.startswith('camera')]
    prop = next(p for p in parts if p.node=='rotor_FR_mesh')
    spin = blade(prop,np.array([.3,.339,-.3]))
    bank.add('SurveyorFrame',airframe,coat,(8260,1970,436),12)
    bank.add('SurveyorCamera',camera,coat,(1120,308,63),10)
    bank.add('SurveyorBlade',[spin],coat,(360,123,33),8)
