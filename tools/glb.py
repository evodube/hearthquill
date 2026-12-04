import json, struct, numpy as np
CT={5126:np.float32,5123:np.uint16,5125:np.uint32,5121:np.uint8}
NC={'SCALAR':1,'VEC2':2,'VEC3':3,'VEC4':4}
def load(path):
    b=open(path,'rb').read()
    jl=struct.unpack_from('<I',b,12)[0];js=json.loads(b[20:20+jl]);bin0=20+jl+8
    def acc(i):
        a=js['accessors'][i];bv=js['bufferViews'][a['bufferView']]
        off=bin0+bv.get('byteOffset',0)+a.get('byteOffset',0);n=a['count']*NC[a['type']]
        arr=np.frombuffer(b,dtype=CT[a['componentType']],count=n,offset=off)
        return arr.reshape(a['count'],NC[a['type']]) if NC[a['type']]>1 else arr
    out={}
    for node in js['nodes']:
        if 'mesh' not in node: continue
        m=js['meshes'][node['mesh']];prims=[]
        for p in m['primitives']:
            at=p['attributes'];mat=js['materials'][p['material']]['name'] if 'material' in p else ''
            prims.append(dict(mat=mat,p=acc(at['POSITION']),n=acc(at['NORMAL']),uv=acc(at['TEXCOORD_0']),uv2=acc(at['TEXCOORD_1']) if 'TEXCOORD_1' in at else None,i=acc(p['indices'])))
        out[node['name']]=dict(t=node.get('translation',[0,0,0]),prims=prims)
    return out
