from motions import keys, rules, np, port

def socket(motion):
    header = motion.header
    frames = np.arange(int(header["end_frame"]) + 1)
    channel = next(c for c in motion._channels(header["animation"], header["animation_count"]) if c.joint_id == 12)
    def sample(prop):
        track = getattr(channel, prop)
        return keys.Curve(track, rules.encoding(motion.profile.keys, track.kind, track.encoding)).sample_many(frames)
    return sample("rotation"), sample("translation") * 100.

def build(motions, headers):
    base_q, base_p = socket(motions[156])
    ref = port.quat_matrix(base_q[0][[3,0,1,2]])
    lines = ["/* Sunbreak sword socket delta in wrist space, XYZW and centimetres. */"]
    for mid in (117, 118, 119):
        quats, positions = socket(motions[mid])
        lines.append(f"static const float grip_{mid}[][7] = {{")
        last = None
        for q,p in zip(quats,positions):
            rot = port.quat_matrix(q[[3,0,1,2]]) @ ref.T
            qq = np.asarray(port.matrix_quat(rot))[[1,2,3,0]]
            if last is not None and qq @ last < 0: qq = -qq
            last = qq
            row = [*qq, *(p-rot@base_p[0])]
            lines.append("    {" + ", ".join(f"{v:.7f}f" for v in row) + "},")
        lines.append("};")
    (headers/"plunge_grip.h").write_text("\n".join(lines)+"\n",encoding="ascii")
