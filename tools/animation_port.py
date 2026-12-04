"""Retarget local Iceborne skeletal tracks into a GU LMT v67 motion bank."""
from dataclasses import dataclass
from pathlib import Path
import hashlib
import json
import math
import struct
import numpy as np

from core.formats.lmt.reader import read_lmt_file
from core.formats.lmt.pose_evaluation import compile_pose_evaluation, compile_pose_curve
from core.formats.lmt.model import LmtAction, LmtActionHeader, LmtTrack, LmtTrackHeader, LmtInterpolationBasis

BODY_MAP = {0:13, **{i:i for i in range(1,13)}, 14:14, 15:15, 16:16, 17:18, 18:19, 19:20}
def read_gu(data,clip):
    magic,version,count=struct.unpack_from('<4sHH',data)
    assert magic==b'LMT\0' and version==67 and clip<count
    def values(fmt,offset):
        assert offset>0 and offset+struct.calcsize(fmt)<=len(data),(fmt,offset)
        return struct.unpack_from(fmt,data,offset)
    offset=values('<I',8+clip*4)[0]
    track_offset,n,frames,loop=values('<IIIi',offset)
    assert n<2048 and frames<100000
    translation=values('<4f',offset+16)
    rotation=values('<4f',offset+32)
    tracks=[]
    for i in range(n):
        p=track_offset+36*i
        codec,usage,joint,bone,weight,size,buffer,*tail=values('<BBBBfII4fI',p)
        basis=tuple(tail[:4]);lerp=tail[4]
        assert usage<=4 and codec<=15
        assert not size or (buffer>0 and buffer+size<=len(data))
        assert all(math.isfinite(x) for x in basis+(weight,))
        ranges=values('<8f',lerp) if lerp else None
        tracks.append(LmtTrack(LmtTrackHeader(codec,usage,joint,0,-1 if bone==255 else bone,
            weight,size,buffer,basis,lerp),data[buffer:buffer+size],
            LmtInterpolationBasis(tuple(ranges[:4]),tuple(ranges[4:])) if ranges else None))
    header=LmtActionHeader(clip,track_offset,n,frames,loop,(0,0,0),translation,
        rotation,data[offset+48],b'\0\0',0,(0,0,0,0,0),0)
    return LmtAction(header,tuple(tracks))

def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def quat_matrix(q):
    q = np.asarray(q, dtype=float)
    if not np.isfinite(q).all() or np.linalg.norm(q) < 1e-10:
        raise ValueError('Invalid quaternion')
    w,x,y,z = q / np.linalg.norm(q)
    return np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)],
                     [2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)],
                     [2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)]])


def matrix_quat(m):
    # Symmetric eigenproblem avoids a fragile branch near 180 degrees.
    r = np.asarray(m, dtype=float)
    if not np.allclose(r.T@r, np.eye(3), atol=2e-5) or np.linalg.det(r)<0:
        raise ValueError('Scale/shear/reflection needs a separate retarget rule')
    k = np.array([[r[0,0]-r[1,1]-r[2,2],r[0,1]+r[1,0],r[0,2]+r[2,0],r[2,1]-r[1,2]],
                  [r[0,1]+r[1,0],r[1,1]-r[0,0]-r[2,2],r[1,2]+r[2,1],r[0,2]-r[2,0]],
                  [r[0,2]+r[2,0],r[1,2]+r[2,1],r[2,2]-r[0,0]-r[1,1],r[1,0]-r[0,1]],
                  [r[2,1]-r[1,2],r[0,2]-r[2,0],r[1,0]-r[0,1],np.trace(r)]])
    _, vectors = np.linalg.eigh(k)
    q = vectors[:, -1][[3,0,1,2]]
    return q if q[0]>=0 else -q


@dataclass
class Skeleton:
    path: Path
    parents: list
    functions: list
    local: list
    world: list
    mapping: dict


def read_skeleton(path, world):
    b=path.read_bytes()
    expected=237 if world else 212
    if b[:4]!=b'MOD\0' or b[4]!=expected:
        raise ValueError(f'Unsupported model {path}')
    n=struct.unpack_from('<H',b,6)[0]
    offset=struct.unpack_from('<Q' if world else '<I',b,48 if world else 36)[0]
    map_size=512 if world else 256
    if not 0<n<255 or offset+n*152+map_size>len(b):
        raise ValueError('Invalid skeleton extent')
    parents=[];functions=[];local=[];global_matrices=[]
    for i in range(n):
        values=struct.unpack_from('<hBB' if world else '<BBBB',b,offset+24*i)
        function,parent=values[:2]
        if parent!=255 and not 0<=parent<i:
            raise ValueError('Skeleton is not an ordered acyclic hierarchy')
        m=np.array(struct.unpack_from('<16f',b,offset+24*n+64*i)).reshape(4,4).T
        if not np.isfinite(m).all() or not np.allclose(m[3],(0,0,0,1),atol=1e-6):
            raise ValueError('Invalid bind matrix')
        parents.append(parent);functions.append(function);local.append(m)
        global_matrices.append(m if parent==255 else global_matrices[parent]@m)
    table=b[offset+n*152:offset+n*152+map_size]
    mapping={i:v for i,v in enumerate(table) if v!=255}
    if any(v>=n for v in mapping.values()):
        raise ValueError('Function table points outside skeleton')
    for function in BODY_MAP.values() if world else BODY_MAP:
        if function not in mapping or functions[mapping[function]]!=function:
            raise ValueError(f'Missing or aliased core function {function}')
    return Skeleton(path,parents,functions,local,global_matrices,mapping)


def check_mapping(source,target):
    rows=[]
    for gu,world in BODY_MAP.items():
        gi,wi=target.mapping[gu],source.mapping[world]
        gp=target.parents[gi]
        sf_parent=BODY_MAP[target.functions[gp]] if gp!=255 else None
        wp=source.mapping[sf_parent] if sf_parent is not None else None
        p=wi;chain=[]
        while p!=wp and p!=255:
            chain.append(source.functions[p]);p=source.parents[p]
        if (wp is not None and p!=wp):
            raise ValueError(f'Inconsistent semantic chain {gu}')
        src_local=source.world[wi] if wp is None else np.linalg.inv(source.world[wp])@source.world[wi]
        error=float(np.max(np.abs(src_local-target.local[gi])))
        if error>0.001:
            raise ValueError(f'Rest transform correction required for function {gu}: {error}')
        rows.append({'gu_function':gu,'world_function':world,'source_chain':list(reversed(chain)),
                     'max_rest_matrix_error':error})
    return rows


def source_pose(action,skeleton):
    p=compile_pose_evaluation(action,{k:str(v) for k,v in skeleton.mapping.items()})
    if not p.supported:
        raise ValueError([(d.level,d.message) for d in p.diagnostics if d.level=='ERROR'])
    base={}
    for i,m in enumerate(skeleton.local):
        base[str(i),0]=tuple(matrix_quat(m[:3,:3]))
        base[str(i),1]=tuple(m[:3,3]);base[str(i),2]=(1,1,1)
    return p,base


def sample_body(pose,base,source,target,frame):
    values=pose.sample(frame,base=base);world=[]
    for i,parent in enumerate(source.parents):
        scale=values[str(i),2]
        # Finger/equipment-only branches can carry authored scale. Preserve it
        # in source FK; matrix_quat rejects any scale reaching a mapped body bone.
        m=np.eye(4);m[:3,:3]=quat_matrix(values[str(i),0])@np.diag(scale);m[:3,3]=values[str(i),1]
        world.append(m if parent==255 else world[parent]@m)
    output={}
    for gu,src in BODY_MAP.items():
        gi=target.mapping[gu];gp=target.parents[gi]
        m=world[source.mapping[src]]
        if gp!=255:
            parent_world=world[source.mapping[BODY_MAP[target.functions[gp]]]]
            m=np.linalg.inv(parent_world)@m
        output[gu,0]=tuple(matrix_quat(m[:3,:3]));output[gu,1]=tuple(m[:3,3])
    for usage in (3,4):
        if (None,usage) in values:output[-1,usage]=values[None,usage]
    return output


def bake(action,source,target):
    pose,base=source_pose(action,source)
    samples=[sample_body(pose,base,source,target,f) for f in range(action.header.frame_count)]
    keys=set(samples[0])
    if any(set(s)!=keys for s in samples):raise ValueError('Changing pose component set')
    components={key:[s[key] for s in samples] for key in sorted(keys)}
    # Native GU body LMT leaves ordinary bone lengths to the equipped model.
    # Emitting male bind translations would stretch female shoulders slightly.
    for key in list(components):
        bone,usage=key
        if bone>0 and usage==1:
            rest=target.local[target.mapping[bone]][:3,3]
            if np.max(np.abs(np.asarray(components[key])-rest))<0.0001:
                del components[key]
    return components


def encode_component(values,usage):
    quaternion=usage in (0,3)
    a=np.asarray(values,dtype=float)
    if not np.isfinite(a).all():raise ValueError('Non-finite output samples')
    if quaternion:
        a/=np.linalg.norm(a,axis=1)[:,None]
        for i in range(1,len(a)):
            if np.dot(a[i-1],a[i])<0:a[i]*=-1
    constant=np.max(np.abs(a-a[0]))<1e-7
    basis=tuple(a[0][[1,2,3,0]]) if quaternion else (*a[0],0)
    if constant:return (2 if quaternion else 1),basis,b''
    raw=bytearray()
    for i,v in enumerate(a):
        delta=0 if i==len(a)-1 else 1
        if quaternion:
            q=[int(round(x*4096)) for x in v]
            if any(not -8192<=x<=8191 for x in q):raise ValueError('Quaternion overflow')
            w,x,y,z=(x&0x3fff for x in q)
            raw+=struct.pack('<Q',w|(z<<14)|(y<<28)|(x<<42)|(delta<<56))
        else:raw+=struct.pack('<3fI',*v,delta)
    return (6 if quaternion else 3),basis,bytes(raw)


def write_bank(entries):
    count=max(slot for slot,_,_ in entries)+1
    b=bytearray(struct.pack('<4sHH',b'LMT\0',67,count)+b'\0'*(4*count))
    def alloc(size,align=16):
        b.extend(b'\0'*((-len(b))%align));at=len(b);b.extend(b'\0'*size);return at
    for slot,action,components in entries:
        header=alloc(64);struct.pack_into('<I',b,8+4*slot,header)
        tracks=alloc(36*len(components))
        struct.pack_into('<IIIi',b,header,tracks,len(components),action.header.frame_count,action.header.loop_frame)
        struct.pack_into('<4f',b,header+16,*action.header.translation)
        struct.pack_into('<4f',b,header+32,*action.header.rotation_lerp)
        # Match stock GU's base flags. Events/floats remain null by design.
        struct.pack_into('<I',b,header+48,0x800000)
        for i,((bone,usage),values) in enumerate(components.items()):
            codec,basis,raw=encode_component(values,usage)
            offset=alloc(len(raw)) if raw else 0
            if raw:b[offset:offset+len(raw)]=raw
            struct.pack_into('<BBBBfII4fI',b,tracks+i*36,codec,usage,0,bone&255,1,len(raw),offset,*basis,0)
    return bytes(b)


def verify_readback(blob,entries):
    max_angle=max_translation=0.0;sample_count=0
    for slot,original,components in entries:
        read=read_gu(blob,slot)
        if read.header.frame_count!=original.header.frame_count:raise ValueError('Frame count changed')
        actual={(t.header.bone_id,t.header.usage):compile_pose_curve(t) for t in read.tracks}
        if set(actual)!=set(components):raise ValueError('Component loss')
        for key,values in components.items():
            for f,v in enumerate(values):
                got=np.array(actual[key].sample(f));v=np.array(v);sample_count+=1
                if key[1] in (0,3):
                    dot=abs(float(np.dot(got/np.linalg.norm(got),v/np.linalg.norm(v))))
                    angle=math.degrees(2*math.acos(min(1,dot)));max_angle=max(max_angle,angle)
                else:max_translation=max(max_translation,float(np.max(np.abs(got-v))))
    if max_angle>0.06 or max_translation>0.001:
        raise ValueError(f'Encoding error {max_angle}deg, {max_translation} units')
    return {'component_samples':sample_count,'max_rotation_error_degrees':max_angle,
            'max_translation_error_units':max_translation,'native_gu_playback_verified':False}


def append_preview_bank(stock, bank):
    """Append only to unused slots; keep every original payload byte in place."""
    count=struct.unpack_from('<H',stock,6)[0]
    other=struct.unpack_from('<H',bank,6)[0]
    if stock[:6]!=b'LMT\0\x43\0' or bank[:6]!=stock[:6] or other>count:
        raise ValueError('Stock table cannot accommodate preview slots')
    out=bytearray(stock);out.extend(b'\0'*((-len(out))%16));base=len(out);out.extend(bank)
    used=[]
    for slot in range(other):
        head=struct.unpack_from('<I',bank,8+4*slot)[0]
        if not head:continue
        if struct.unpack_from('<I',stock,8+4*slot)[0]:
            raise ValueError(f'Refusing to overwrite stock motion {slot}')
        used.append(slot);struct.pack_into('<I',out,8+4*slot,base+head)
        tracks,n=struct.unpack_from('<II',bank,head)
        if any(struct.unpack_from('<II',bank,head+52)):
            raise ValueError('Preview bank must contain no events or float tracks')
        struct.pack_into('<I',out,base+head,base+tracks)
        for i in range(n):
            track=tracks+36*i
            for field in (12,32):
                offset=struct.unpack_from('<I',bank,track+field)[0]
                if offset:struct.pack_into('<I',out,base+track+field,base+offset)
    for i,(old,new) in enumerate(zip(stock,out)):
        if old!=new and not any(8+slot*4<=i<12+slot*4 for slot in used):
            raise ValueError('Stock payload was changed')
    return bytes(out)
