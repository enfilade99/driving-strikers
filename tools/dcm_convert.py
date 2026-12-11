#!/usr/bin/env python3
"""Convert old (version 0) Simulant .dcm models to version 1.

Driving Strikers' retail disc ships v0 models; the engine reads only v1 since
Jan 2024. ds_cdi_patch.py uses this to convert the models on the player's own
disc while patching, so the game loads them directly with no conversion in RAM.
Same logic as tools/engine/dcm_v0.h (kept for reference/testing).
"""
import struct

HDR, MAT, MESH, SUB = 26, 228, 48, 9


def _slen(b, maxlen):
    n = b.find(b'\0', 0, maxlen)
    return maxlen if n < 0 else n


def _data_header(local_id, name):
    path = name[:127].ljust(128, b'\0')
    return bytes([0, local_id & 0xFF]) + path


def is_v0(data):
    return len(data) >= HDR and data[:3] == b'DCM' and data[3] == 0


def convert(data):
    """Return v1 bytes for a v0 .dcm, or None if it isn't a valid v0 file."""
    d = data
    if not is_v0(d):
        return None
    mat_count, mesh_count = d[4], d[5]
    pos, tex0, color, ocolor, tex1, normal = d[6], d[7], d[8], d[9], d[10], d[11]
    index_size = d[13]
    mesh_offset = struct.unpack_from('<I', d, 14)[0]
    if mesh_count < 1:
        return None

    out = bytearray(b'DCM')
    out += bytes([1, mat_count, 1, 0, 0, pos + 1, tex0, tex1, color, ocolor, normal, index_size, 0])

    p = HDR
    for i in range(mat_count):
        if p + MAT > len(d):
            return None
        name = d[p:p + 32]
        out += _data_header(i, name[:_slen(name, 32)])
        out += d[p + 32:p + MAT]
        p += MAT

    p = mesh_offset
    if p + MESH > len(d):
        return None
    mname = d[p:p + 32]
    sub_count = d[p + 32]
    vcount = struct.unpack_from('<I', d, p + 36)[0]
    first_sub = struct.unpack_from('<I', d, p + 40)[0]

    pos_sz = {0: 8, 1: 12}.get(pos, 16)
    tex_sz = 8 if tex0 == 1 else 0
    col_sz = {1: 4, 2: 12, 3: 16}.get(color, 0)
    nrm_sz = 12 if normal == 1 else 0
    vsz = pos_sz + tex_sz + col_sz + nrm_sz

    sub_count_at = len(out) + 130
    out += _data_header(0, mname[:_slen(mname, 32)])
    out += bytes([sub_count]) + struct.pack('<I', vcount)

    vstart = p + MESH
    if vstart + vcount * vsz > len(d):
        return None
    c = pos_sz + tex_sz
    for v in range(vcount):
        vert = bytearray(d[vstart + v * vsz: vstart + (v + 1) * vsz])
        if color == 1:   # v0 stores B,G,R,A; v1 reads R,G,B,A
            vert[c], vert[c + 2] = vert[c + 2], vert[c]
        out += vert

    p = first_sub
    written = 0
    for i in range(sub_count):
        if p + SUB > len(d):
            return None
        mat, arr, typ = d[p], d[p + 1], d[p + 2]
        n = struct.unpack_from('<H', d, p + 3)[0]
        nxt = struct.unpack_from('<I', d, p + 5)[0]
        out += _data_header(i, b'')
        out += bytes([mat, arr + 1, typ + 1]) + struct.pack('<H', n)
        body = n * 8 if typ == 0 else n * index_size
        if p + SUB + body > len(d):
            return None
        out += d[p + SUB:p + SUB + body]
        written += 1
        if typ == 0:
            if not nxt:
                break
            p = nxt
        else:
            p = p + SUB + body
    out[sub_count_at] = written
    return bytes(out)
