"""Restricted offline reader for the audited glTF 2.0 and OBJ sources.

No parsing, Draco, image decoder or material import runs in the game.
All imported positions have right-handed X right, Y up, -Z forward.
"""
from dataclasses import dataclass, replace
from pathlib import Path
import io
import json
import struct

import DracoPy
import numpy as np
from PIL import Image
from scipy.spatial.transform import Rotation


def norm(a):
    return a / np.maximum(1.e-12, np.linalg.norm(a, axis=-1, keepdims=True))


@dataclass
class Part:
    node: str
    mat: str
    material: int
    pos: np.ndarray
    nrm: np.ndarray
    uv: np.ndarray
    tri: np.ndarray

    def subset(self, mask):
        indices, remap = np.unique(self.tri[mask].ravel(), return_inverse=True)
        return replace(self, pos=self.pos[indices], nrm=self.nrm[indices],
                       uv=self.uv[indices], tri=remap.reshape((-1, 3)))

    def transform(self, matrix, offset=(0., 0., 0.)):
        return replace(self, pos=self.pos @ matrix.T + offset, nrm=norm(self.nrm @ np.linalg.inv(matrix)),
                       tri=self.tri[:, ::-1] if np.linalg.det(matrix) < 0 else self.tri)


def extent(parts):
    v = np.concatenate([p.pos for p in parts])
    return v.min(0), v.max(0)


def summaries(parts):
    for name in dict.fromkeys(p.node for p in parts):
        subset = [p for p in parts if p.node == name]
        lo, hi = extent(subset)
        print(f"{name:35s} {sum(len(p.tri) for p in subset):6d}", ((hi+lo)/2).round(5), (hi-lo).round(5))


class File:
    def __init__(self, path):
        raw = Path(path).read_bytes()
        magic, version, size, offset, kind = struct.unpack_from('<4sIII4s', raw)
        if (magic,version,size,kind) != (b'glTF',2,len(raw),b'JSON'):
            raise ValueError(path)
        self.doc = json.loads(raw[20:20+offset])
        self.data = memoryview(raw)[28+offset:]
        self.materials = self.doc.get('materials',[])
        self.nodes = self.doc['nodes']
        self.source = path

    def buffer(self, i):
        v = self.doc['bufferViews'][i]
        s = v.get('byteOffset', 0)
        return self.data[s:s+v['byteLength']]

    def image(self, i):
        tex = self.doc['textures'][i]
        ext = tex.get('extensions',{}).get('EXT_texture_webp',{})
        im = self.doc['images'][ext.get('source',tex.get('source'))]
        return Image.open(io.BytesIO(self.buffer(im['bufferView']))).convert('RGBA')

    def vector(self, i):
        a = self.doc['accessors'][i]
        t = np.dtype({5120:'i1',5121:'u1',5122:'<i2',5123:'<u2',5125:'<u4',5126:'<f4'}[a['componentType']])
        v = self.doc['bufferViews'][a['bufferView']]
        channels = {'SCALAR':1,'VEC2':2,'VEC3':3,'VEC4':4}[a['type']]
        data = self.buffer(a['bufferView'])
        out = np.ndarray((a['count'],channels),t,data,a.get('byteOffset',0),
                         (v.get('byteStride', t.itemsize * channels),t.itemsize))
        if a.get('normalized'):
            return np.maximum(-1, out.astype(np.float32)/np.iinfo(t).max)
        return out

    def primitive(self, p, node, matrix):
        if p.get('mode',4)!=4:
            return
        compressed = p.get("extensions", {}).get("KHR_draco_mesh_compression")
        if compressed:
            mesh = DracoPy.decode(self.buffer(compressed['bufferView']).tobytes())
            attributes = {a['unique_id']:a['data'] for a in mesh.attributes}
            attr = {k:attributes[v] for k,v in compressed['attributes'].items()}
            tri = mesh.faces.astype(np.int32)
        else:
            attr = {k:self.vector(v) for k,v in p['attributes'].items()}
            tri = (self.vector(p['indices']).astype(np.int32) if 'indices' in p
                   else np.arange(len(attr['POSITION']))).reshape(-1,3)
        pos = attr['POSITION'].astype(np.float64)
        n = attr.get('NORMAL')
        if n is None:
            e = pos[tri]
            a = norm(np.cross(e[:,1]-e[:,0], e[:,2]-e[:,0]))
            n = np.zeros_like(pos)
            for i in range(3):
                np.add.at(n, tri[:,i], a)
            n = norm(n)
        uv = attr.get('TEXCOORD_0',np.zeros((len(pos),2)))
        mat = p.get('material', -1)
        name = self.materials[mat].get('name','') if mat>=0 else ''
        return Part(node, name, mat, pos, n, uv, tri).transform(matrix[:3,:3],matrix[:3,3])

    def iterate(self, lod=0):
        def visit(i, parent):
            node = self.nodes[i]
            name = node.get("name",str(i))
            if lod:
                ids = node.get("extensions",{}).get('MSFT_lod',{}).get('ids',[])
                if ids:
                    node = self.nodes[ids[min(lod,len(ids))-1]]
            matrix = np.eye(4)
            if 'matrix' in node:
                matrix = np.array(node['matrix']).reshape(4,4).T
            else:
                if 'rotation' in node:
                    matrix[:3,:3] = Rotation.from_quat(node['rotation']).as_matrix()
                matrix[:3,:3] *= node.get('scale',[1.,1.,1.])
                matrix[:3,3] = node.get('translation',[0.,0.,0.])
            matrix = parent @ matrix
            if 'mesh' in node:
                for p in self.doc['meshes'][node['mesh']]['primitives']:
                    part = self.primitive(p,name,matrix)
                    if part is not None and len(part.tri):
                        yield part
            for child in node.get('children',[]):
                yield from visit(child,matrix)
        for root in self.doc['scenes'][self.doc.get('scene',0)]['nodes']:
            yield from visit(root,np.eye(4))


def obj(filename):
    values = {k:[] for k in ('v','vt','vn','f')}
    with open(filename,encoding='utf-8') as ff:
        for row in ff:
            data = row.split()
            if data and data[0] in values:
                values[data[0]].append(data[1:])
    tri = np.array([[s.split('/') for s in r] for r in values['f']],dtype=int)-1
    tri = tri.reshape((-1,3))
    ids, ix = np.unique(tri,axis=0,return_inverse=True)
    uv = np.array(values['vt'],dtype=float)[ids[:,1],:2]
    uv[:,1] = 1.-uv[:,1]
    return Part("Skydio", "phong3SG",0,np.array(values['v'],dtype=float)[ids[:,0]],
                np.array(values['vn'],dtype=float)[ids[:,2]],uv,ix.reshape((-1,3)))
