"""Bake the local Sunbreak/Iceborne player tracks into unused slots in MHGU's w01 bank."""
from types import SimpleNamespace
import hashlib
import zlib
from read_sources import Path, struct, rise_bank, keys, rules
import numpy as np
import animation_port as port
from arc import resources, ARC_HEADER, ARC_ENTRY

# Logical GU joint -> corresponding RE joint. The shallow GU pelvis also carries RE's Cog.
JOINTS = dict(zip([0,1,2,3,4,5,6,7,8,9,10,11,12,14,15,16,17,18,19],
                  [2,3,4,5,6,8,9,10,11,33,34,35,36,60,61,62,67,68,69]))
RISE = {220:156,222:157,223:158,224:133,225:112,226:113,227:126,228:127,229:114,
        230:115,232:116,234:117,235:118,236:119,237:120}
WORLD = {238:342,239:343,241:320,242:321}


def rise_clip(r, sk, target, vertical_physics):
    h = r.header
    count = int(h["end_frame"]) + 1
    frames = np.arange(count)
    channels = {c.joint_id:c for c in r._channels(h["animation"], h["animation_count"])}
    def sample(idx, prop):
        track = getattr(channels[idx], prop, None) if idx in channels else None
        if track is None:
            return np.tile(getattr(sk.joints[idx], prop), (count,1))
        return keys.Curve(track, rules.encoding(r.profile.keys,track.kind,track.encoding)).sample_many(frames)
    tracks = {}
    for gu, re in JOINTS.items():
        rot = sample(re,"rotation")[:,[3,0,1,2]]
        pos = sample(re,"translation")*100
        if gu == 0:
            cog = sample(1,"rotation")[:,[3,0,1,2]]
            cog_rot = np.array([port.quat_matrix(q) for q in cog])
            rot = np.array([port.matrix_quat(m @ port.quat_matrix(q)) for m,q in zip(cog_rot,rot)])
            pos = sample(1,"translation")*100 + np.einsum("nij,nj->ni",cog_rot,pos)
        tracks[gu,0] = rot
        if gu==0 or np.max(abs(pos-target.local[target.mapping[gu]][:3,3]))>0.015:
            tracks[gu,1] = pos
    travel = sample(0,"translation")*100
    travel -= travel[0].copy()
    if vertical_physics:
        travel[:,1] = 0
    tracks[-1,4] = travel
    root_rot = sample(0,"rotation")[:,[3,0,1,2]]
    if np.max(abs(root_rot[:,1:]))>0.0001:
        tracks[-1,3] = root_rot
    header = SimpleNamespace(frame_count=count, loop_frame=-1, translation=(*travel[-1],0),rotation_lerp=(0,0,0,1))
    return SimpleNamespace(header=header), dict(sorted(tracks.items()))


def build(motions, sk, stock, target_model, world_model, lmt, output, headers):
    target = port.read_skeleton(target_model,False)
    source = port.read_skeleton(world_model,True)
    port.check_mapping(source,target)
    actions = {a.id:a for a in port.read_lmt_file(lmt).actions}
    original_bank = next(zlib.decompress(e[3]) for e in resources(stock.read_bytes()) if e[1] == 0x76820d81)
    # GU begins action 59 at frame 40 of slot 122. Drive the imported body
    # along that exact forward track, including the small settling step.
    native_root = next(port.compile_pose_curve(t) for t in port.read_gu(original_bank, 122).tracks if t.header.usage == 4)
    entries = []
    lift = []
    for slot, i in RISE.items():
        if i in (112,113):
            r = motions[i]
            ch = r._channels(r.header["animation"],r.header["animation_count"])
            root = next(c for c in ch if c.joint_id==0).translation
            curve = keys.Curve(root,rules.encoding(r.profile.keys,root.kind,root.encoding))
            lift.extend(float(curve.sample(k)[1])*100 for k in range(40 if i==112 else 25))
        a, tracks = rise_clip(motions[i],sk,target,slot>=225)
        if slot == 237:
            full_landing = port.write_bank([(237, a, tracks)])
            # Atk_fly/onGround and Atk_XA share motion 120. Keep its planted
            # recovery from frame 58 through standing, without the attack root.
            tracks = {joint: curve[58:].copy() for joint, curve in tracks.items()}
            tracks[-1,4][:] = 0
            a.header.frame_count = len(tracks[-1,4])
            a.header.translation = (0,0,0,0)
        if slot == 220:
            travel = tracks[-1,4]
            for frame in range(len(travel)):
                travel[frame] = np.asarray(native_root.sample(min(40 + frame, 150))) - native_root.sample(40)
            a.header.translation = (*travel[-1], 0)
        entries.append((slot,a,tracks))
    assert len(lift)==65
    (headers/"rise_lift.h").write_text("/* Sunbreak bank 100 motions 112 and 113; actor height in cm. */\n"+
        "static const float scaling_height[65] = {\n" +
        "\n".join("    "+", ".join(f"{v:.4f}f" for v in lift[i:i+8])+"," for i in range(0,len(lift),8))+
        "\n};\n",encoding="ascii")
    for slot,i in WORLD.items():
        a = actions[i]
        tracks = port.bake(a,source,target)
        # The carrier controls attachment to the hit monster and then physics. Avoid duplicate travel.
        for k in ((-1,3),(-1,4)):
            tracks.pop(k,None)
        if slot in (239, 242):
            curve = next(port.compile_pose_curve(t) for t in a.tracks if t.header.usage == 4)
            travel = np.array([curve.sample(f) for f in range(a.header.frame_count)])
            travel -= travel[0].copy()
            travel[:,1] = 0
            tracks[-1,4] = travel
        else:
            tracks[-1,4] = [(0,0,0)] * a.header.frame_count
        head = SimpleNamespace(frame_count=a.header.frame_count,loop_frame=-1,translation=(*tracks[-1,4][-1],0),
                               rotation_lerp=(0,0,0,1))
        entries.append((slot,SimpleNamespace(header=head),dict(sorted(tracks.items()))))
    bank = port.write_bank(entries)
    port.verify_readback(bank,entries)
    n,ty,flags,c = next(e for e in resources(stock.read_bytes()) if e[0]==b"player\\mot\\w01\\w01" and e[1]==0x76820d81)
    stock = zlib.decompress(c)
    baked = port.append_preview_bank(stock,bank)
    for slot,a,tracks in entries:
        assert port.read_gu(baked,slot).header.frame_count==a.header.frame_count
    # Restore frames 40–88 from the encoded full landing, matching the verified v0.9 recovery.
    old = port.read_gu(full_landing, 237)
    tracks = {}
    for t in old.tracks:
        curve = port.compile_pose_curve(t)
        tracks[t.header.bone_id, t.header.usage] = [curve.sample(f) for f in range(40,89)]
    tracks[-1,4] = [(0,0,0)] * 49
    head = SimpleNamespace(frame_count=49,loop_frame=-1,translation=(0,0,0,0),rotation_lerp=(0,0,0,1))
    clips = [(237, SimpleNamespace(header=head), tracks)]
    restored = bytearray(baked)
    struct.pack_into("<I", restored, 8 + 4*237, 0)
    baked = bytearray(port.append_preview_bank(restored, port.write_bank(clips)))
    port.verify_readback(baked, clips)
    # Different LAPACK builds can produce signed zero or a last-bit residual
    # for four resting quaternion components. Keep v1.0's verified encoding.
    for offset, reference in ((974748, 2.0**-54), (974892, -2.0**-52),
                              (1015628, 2.0**-54), (1015772, -2.0**-52)):
        if abs(struct.unpack_from("<f", baked, offset)[0] - reference) > 1e-12:
            raise ValueError("Unexpected Iceborne resting pose in the GU motion bank")
        struct.pack_into("<f", baked, offset, reference)
    payload = zlib.compress(baked,9)
    arc = (ARC_HEADER.pack(b"ARC\0",17,1,0)+ARC_ENTRY.pack(n,ty,len(payload),(flags&0xc0000000)|len(baked),256)).ljust(256,b"\0")+payload
    assert zlib.decompress(next(resources(arc))[3])==baked
    output.parent.mkdir(exist_ok=True,parents=True)
    output.write_bytes(arc)
