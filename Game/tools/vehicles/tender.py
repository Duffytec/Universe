"""Audited VRX floats and CC0 outboard hardware for the passenger launch."""
from xml.etree import ElementTree
from scipy.sparse import csr_matrix, csgraph
from PIL import Image
import numpy as np

from bank import Finish
from readers import Part
from tevy import Tevy


def launch(bank, root):
    src = root/'vrx/vrx_urdf/wamv_description/models/WAM-V-Base'
    tree = ElementTree.parse(src/'mesh/WAM-V-Base.dae')
    assert tree.find('.//{*}up_axis').text == 'Z_UP'
    # The Collada node scales metres by 100, cancelled by its cm scene.
    pos, nrm, tex = [
        np.fromstring(a.text, sep=' ').reshape(-1, 2 if 'UV' in a.attrib['id'] else 3)
        for a in tree.findall('.//{*}float_array')]
    faces = tree.find('.//{*}triangles')
    assert [a.attrib['semantic'] for a in faces.findall('{*}input')] == ['VERTEX','NORMAL','TEXCOORD']
    indices = np.fromstring(faces.find('{*}p').text, sep=' ', dtype='i4').reshape(-1,3,3)
    tri = indices[:,:,0]
    # Retain the two complete pontoons. The unmanned platform struts
    # are replaced by the already walkable cab, mounts, rails and ladder.
    edges = csr_matrix((np.ones(tri.size), (tri.ravel(), np.roll(tri,1,axis=1).ravel())),
                       shape=(len(pos),len(pos)))
    _, label = csgraph.connected_components(edges, directed=False)
    face_id = label[tri[:,0]]
    use = np.bincount(face_id)[face_id] == 314
    vertices, remap = np.unique(indices[use].reshape(-1,3), axis=0, return_inverse=True)
    v,n,t = vertices.T
    assert use.sum() == 628 and len(indices) == 4564
    points = pos[v].copy()
    points[:,1] -= np.sign(points[:,1]) * (1.0271-1.57/2.55)
    uv = tex[t].copy()
    uv[:,1] = 1.-uv[:,1]
    hull = Part('Float','rubber',0,points,nrm[n],uv,remap.reshape(-1,3))
    hull = hull.transform(np.array([[0.,-2.55,0.],[0.,0.,2.37],[-2.018,0.,0.]]),(0.,-.029,2.691))
    skin = bank.texture('WAMV',Image.open(next(src.rglob('WAM-V_Albedo.png'))))
    bank.add('WamFloats',[hull],lambda _: Finish(rough=.61,metal=.07,layer=skin),(630,318,116),12)
    boat = Tevy(root,'rigid-inflatable-boat',bank.work)
    parts = boat.parts()
    paint = boat.palette(bank)
    for name, label, pivot, counts in [
            ('MotorClamp','outboard_L_tilt_mesh',(-.48,0.,4.2993),(144,84,24)),
            ('Outboard','outboard_L_mesh',(-.48,0.,4.2993),(652,242,64)),
            ('Screw','propeller_L_mesh',(-.48,-.5725,5.18807),(72,39,12))]:
        group = [p.transform(np.eye(3)*.816,-np.array(pivot)*.816) for p in parts if p.node==label]
        bank.add(name,group,paint,counts,10)
