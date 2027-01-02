"""Fit a local Organization coat to the standard Final Mix field model."""
import collections
from pathlib import Path
import struct
import sys

import numpy as np

from model import Model, texels, world
from roxas import palette

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/vu'))
sys.path.insert(0, str(ROOT / 'decomp/tools/shift'))
import rb_stream
import extract_kingdom as kingdom

def field(iso):
    image = kingdom.Image(iso)
    try:
        files = image.root_files()
        index = kingdom.parse_idx(image.read_bytes(*files['KINGDOM.IDX']))
        (_, flags, sector, size), = [row for row in index if row[0] == 0x3188778A]
        data = image.read_bytes(files['SYSTEM.CNF'][0] + sector, size)
        if flags & 1:
            data = kingdom.decompress(data)
        sora = data[0x80:0x83F80]
        assert len(sora)==0x83F00 and struct.unpack_from('<8I',sora) == (
            0x4A424F4D,0x83EF8,0x66280,112,0x66300,0x1C000,0x82300,0x1C00)
        assert struct.unpack_from('<4I',sora,0x40)==(293,432,192,9)
        return sora
    finally:
        image.f.close()

def skeleton(sora):
    rows = list(struct.iter_unpack('<3fI7fI',sora[0x1F0:0x1F0+293*48]))
    parents = [r[-1]&1023 for r in rows]
    assert all(r[3]==i and (parents[i]<i or parents[i]==1023) for i,r in enumerate(rows))
    srt = np.array([[r[:3],r[4:7],r[8:11]] for r in rows])
    return world(srt,[-1 if p==1023 else p for p in parents])

def head(sora, start, end):
    # Boots and clothes share the first two materials with the neck and fringe.
    slots = [None]*3
    p = start
    while p<end:
        limit = p + 16*(1+struct.unpack_from('<H',sora,p)[0])
        assert p<limit<=end
        p += 16
        while p<limit-16:
            op,size,n,parity = struct.unpack_from('<4I',sora,p)
            if op==0x8000:
                break
            if op==0:
                slots[n]=size
                p+=128
                continue
            assert op==1 and size==32+48*n and p+size<=limit
            vertices = list(struct.iter_unpack('<3fI8f',sora[p+32:p+size]))
            ids = [slots[v[3]] for v in vertices]
            if any(145<=i<194 for i in ids):
                yield ids, vertices, parity
            p+=size
        p=limit

def strips(faces, bones):
    # Join adjacent triangles with matching UVs and at most three matrix slots.
    edges=collections.defaultdict(set)
    for i,(a,b,c) in enumerate(faces):
        for edge in ((a,b),(b,c),(c,a)):
            edges[edge].add(i)
    left=set(range(len(faces)))
    def extend(a,b,c):
        row=[a,b,c]
        used=set()
        joints={bones[t] for t in row}
        while len(row)<48:
            x,y=row[-2:]
            edge=(y,x) if len(row)%2 else (x,y)
            choices=(edges[edge]&left)-used
            if not choices:
                break
            i=min(choices)
            z=sum(faces[i])-x-y
            if len(joints)==3 and bones[z] not in joints:
                break
            joints.add(bones[z])
            row.append(z)
            used.add(i)
        return row,used
    while left:
        i=min(left)
        left.remove(i)
        a,b,c=faces[i]
        row,taken=max((extend(a,b,c),extend(b,c,a),extend(c,a,b)),key=lambda pair:len(pair[0]))
        left.difference_update(taken)
        yield row

def joint(i):
    if i in (12,41,15,44,18,47,24,53):
        return {12:44,41:18,15:47,44:21,18:50,47:24,24:43,53:17}[i]
    if 75<=i<=110 or 167<=i<=202:
        left=i>=167
        arm=i-92*left
        # Keep cuffs on the forearm. Map the thumb and each finger separately
        # so Sora can close his hand on the weapon and relax it while idle.
        if arm>=94 and arm<110:
            finger,segment=divmod(arm-94,4)
            return 213+5*finger+segment-105*left
        right={75:195,78:198,79:199,82:202,85:205,88:208,91:209,92:210,110:198}
        return right[arm]-105*left
    assert i in (2,65,66,67,70,129,131,133,135,221,223,225,227)
    return 77 if i in (66,67,70) else 2

def coat(model,rig):
    points,uv,tri,_=model.mesh(model.rest)
    assert tri.shape==(2226,3) and np.array_equal(tri.ravel(),np.arange(len(points)))
    ids=[]
    for _,packets in model.groups:
        for packet in packets:
            for v in packet.nodes[:,2]:
                indices=packet.mix[v] if packet.mix else [v]
                dominant=indices[np.argmax(packet.local[indices,3])]
                ids.append(joint(packet.joints[dominant]))
    # Weld repeated positions across UV seams so they follow the same joint.
    _,first,inverse=np.unique(points.round(3),axis=0,return_index=True,return_inverse=True)
    bones=np.array(ids)[first[inverse]]
    points=points*np.array([.86,.87,.88])+[0,0,1.2]
    # Anchor both palms at the field rig's wrists, with shorter fingertips.
    hand=np.clip((np.abs(points[:,0])-49)/20,0,1)
    points[:,0]-=np.sign(points[:,0])*hand*2.3
    points[:,2]+=hand*.6
    # Separate the two sides of the zipper below the waist. A single welded
    # seam here would stretch from one knee to the other during a long stride.
    tails=tri[1892:].ravel()
    side=np.repeat(points[tri[1892:],0].mean(1)>0,3)
    x,y,z=points[tails].T
    hem=(y<68)&(z>0)
    bones[tails[hem]]=np.where(side[hem],np.where(y[hem]<46,44,43),np.where(y[hem]<46,18,17))
    # Keep the collar under the neck and let the shoulder seams meet it.
    points[:,1]+=np.clip((points[:,1]-104)*.22,0,2.4)*np.clip((16-abs(points[:,0]))/6,0,1)
    a,b,c=points[tri].transpose(1,0,2)
    face=np.cross(b-a,c-a)
    sums=np.zeros((len(first),3))
    for column in tri.T:
        np.add.at(sums,inverse[column],face)
    normals=sums[inverse]
    weak=np.linalg.norm(normals,axis=1)<1e-6
    normals[weak]=np.repeat(face,3,axis=0)[weak]
    normals/=np.maximum(np.linalg.norm(normals,axis=1,keepdims=True),1e-8)
    local=np.linalg.inv(rig)[bones]
    pos=np.einsum('nij,nj->ni',local[:,:3,:3],points)+local[:,:3,3]
    normal=np.einsum('nij,nj->ni',local[:,:3,:3],normals)
    assert np.isfinite(pos).all() and np.max(abs(pos))<100 and np.isfinite(normal).all()
    _,index,remap=np.unique(np.c_[points,uv,bones].round(4),axis=0,return_index=True,return_inverse=True)
    rows=[]
    for strip in strips(remap[tri],bones[index]):
        ii=index[strip]
        rows.append((list(bones[ii]),[(*normal[i],0,*pos[i],1,*uv[i],1,0) for i in ii],0))
    assert sum(len(r[0])-2 for r in rows)==len(tri)
    return sorted(rows,key=lambda row:sorted(set(row[0])))

def encode(rows):
    packets=[]
    slots=[]
    buf=bytearray()
    for ids,vertices,parity in rows:
        joints=sorted(set(ids))
        n=len(ids)
        assert 3<=n<=64 and len(joints)<=3
        size=2+3*n
        if len(buf)//16+size+8*len(set(joints)-set(slots))>238:
            packets.append(buf)
            slots=[]
            buf=bytearray()
        for bone in joints:
            if bone in slots:
                continue
            if len(slots)<3:
                slots.append(bone)
            else:
                slots[next(i for i,b in enumerate(slots) if b not in joints)]=bone
            buf+=struct.pack('<4I112x',0,bone,slots.index(bone),0)
        buf+=struct.pack('<8I',1,16*size,n,parity,n,0x303E4000,0x412,0)
        for bone,v in zip(ids,vertices):
            buf+=struct.pack('<3fI8f',*v[:3],slots.index(bone),*v[4:])
    packets.append(buf)
    result=bytearray()
    for i,payload in enumerate(packets):
        last=i==len(packets)-1
        q=len(payload)//16+1
        assert 1<q<=239
        result+=struct.pack('<4I',(0x70000000 if last else 0x10000000)|(q+1),0,0x01000101,0x6c008000|(q<<16))
        result+=payload+struct.pack('<8I',0x8000,0 if last else 48,0,0,0x17000000,0,0,0)
    return result

def convert(sora,raw):
    if not __debug__ or len(raw)!=529142 or raw[:8]!=b'BAR\1\4\0\0\0':
        raise ValueError('Expected the supported FAE_ROXAS.mdlx')
    if struct.unpack_from('<I4sIII4sII',raw,16)!=(4,b'srko',80,226544,7,b'tim_',226624,276156):
        raise ValueError("Unsupported costume directory")
    model=Model(raw[80:226624],coat=True)
    rows=coat(model,skeleton(sora))
    streams=[encode(head(sora,0x38E0,0x16C50)),encode(head(sora,0x16C50,0x1F130)),sora[0x1F130:0x25D80]]
    streams.extend(encode(rows[i*len(rows)//5:(i+1)*len(rows)//5]) for i in range(5))
    out=bytearray(sora)
    pos=0x38E0
    for i,stream in enumerate(streams):
        assert pos+len(stream)<=0x50BD0, (i,pos,len(stream))
        offset=0x50+16*i
        if i>=3:
            struct.pack_into('<III',out,offset,0,3,3)
        struct.pack_into('<I',out,offset+12,pos-64)
        out[pos:pos+len(stream)]=stream
        _,errors=rb_stream.walk_mesh(rb_stream.Mem(out),pos,0,False)
        assert not errors,errors[:1]
        pos+=len(stream)
    tex=raw[226624:502780]
    assert struct.unpack_from('<I',tex,308)[0]==1152
    out[0x72300:0x76300]=texels(tex[1152:66688]).tobytes()
    out[0x82F00:0x83300]=palette(tex,140416,0)
    assert len(out)==len(sora)
    return out

if __name__ == '__main__':
    if len(sys.argv)!=4:
        raise SystemExit("Usage: coat.py kh1.iso FAE_ROXAS.mdlx Coat.bin")
    source=field(Path(sys.argv[1]))
    body=convert(source,Path(sys.argv[2]).read_bytes())
    with Path(sys.argv[3]).open('xb') as out:
        out.write(body)
