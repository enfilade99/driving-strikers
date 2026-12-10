#!/usr/bin/env python3
"""DC99 Driving Strikers CDI patcher.

Makes a patched COPY of your own Driving Strikers CDI:
  python3 ds_cdi_patch.py "DrivingStrikersDigital.cdi" 1ST_READ.BIN "Driving Strikers DC99.cdi"

How: the disc has a big padding file ("0.0") placed right before 1ST_READ.BIN.
If the new 1ST_READ.BIN is bigger, it is moved back into the end of that padding
and the padding file is shortened. Directory entries are updated in both the
ISO9660 and Joliet tables, and every written sector gets correct EDC/ECC.
The original CDI is never modified.
"""
import os, shutil, struct, sys

# ---------- EDC / ECC (ECMA-130) ----------
EDC_TAB = []
for i in range(256):
    e = i
    for _ in range(8):
        e = (e >> 1) ^ (0xD8018001 if e & 1 else 0)
    EDC_TAB.append(e)
GF_EXP = [0] * 512; GF_LOG = [0] * 256
x = 1
for i in range(255):
    GF_EXP[i] = x; GF_LOG[x] = i
    x <<= 1
    if x & 0x100: x ^= 0x11D
for i in range(255, 512): GF_EXP[i] = GF_EXP[i - 255]
ECC_F = [0] * 256; ECC_B = [0] * 256
for i in range(256):
    j = (i << 1) ^ (0x11D if i & 0x80 else 0)
    ECC_F[i] = j & 0xFF
    ECC_B[i ^ (j & 0xFF)] = i

def edc(buf):
    e = 0
    for b in buf: e = (e >> 8) ^ EDC_TAB[(e ^ b) & 0xFF]
    return e

def ecc_pq(sec, major_count, minor_count, major_mult, minor_inc, out_off):
    size = major_count * minor_count
    for major in range(major_count):
        index = (major >> 1) * major_mult + (major & 1)
        a = b = 0
        for _ in range(minor_count):
            t = sec[12 + index]
            index += minor_inc
            if index >= size: index -= size
            a ^= t; b ^= t; a = ECC_F[a]
        a = ECC_B[ECC_F[a] ^ b]
        sec[12 + out_off + major] = a
        sec[12 + out_off + major + major_count] = a ^ b

def make_sector_2336(subheader, data2048):
    """Mode 2 Form 1 sector as stored in a 2336-byte CDI track."""
    sec = bytearray(2352)
    sec[16:24] = subheader
    sec[24:2072] = data2048
    sec[2072:2076] = struct.pack('<I', edc(sec[16:2072]))
    # header (12..15) must be zero for Mode 2 ECC
    ecc_pq(sec, 86, 24, 2, 86, 2064)   # P
    ecc_pq(sec, 52, 43, 86, 88, 2236)  # Q
    return bytes(sec[16:2352])

# ---------- disc layout ----------
def main():
    if len(sys.argv) != 4:
        print(__doc__); sys.exit(1)
    src, newboot, dst = sys.argv[1:]
    if os.path.abspath(src) == os.path.abspath(dst):
        sys.exit("Output must be a different file than the original.")
    boot = open(newboot, 'rb').read()

    f = open(src, 'rb'); d = f.read(); f.close()
    pvd_off = d.find(b'\x01CD001\x01')
    if pvd_off < 0: sys.exit("No ISO9660 volume found in this CDI.")
    SS = 2336
    if d[pvd_off + SS:pvd_off + SS + 6] not in (b'\x02CD001', b'\xffCD001'):
        sys.exit("Unsupported CDI sector format (expected 2336-byte data track).")
    base = pvd_off - 16 * SS          # file offset of user data, track sector 0
    pvd = d[pvd_off:pvd_off + 2048]
    root_lba = struct.unpack('<I', pvd[158:162])[0]
    L = None
    for k in range(0, (len(d) - base) // SS):
        s = d[base + k * SS: base + k * SS + 34]
        if len(s) == 34 and struct.unpack('<I', s[2:6])[0] == root_lba and s[32] == 1 and s[33] == 0:
            L = root_lba - k; break
    if L is None: sys.exit("Could not locate the root directory.")
    off = lambda lba: base + (lba - L) * SS   # file offset of user data
    sub = lambda lba: d[off(lba) - 8: off(lba)]

    # self-check: our ECC must reproduce an original sector exactly
    t = root_lba
    if make_sector_2336(sub(t), d[off(t):off(t) + 2048]) != d[off(t) - 8: off(t) - 8 + 2336]:
        sys.exit("EDC/ECC self-check failed - not patching.")

    # find root-level dir records for 0.0 and 1ST_READ.BIN in both tables
    tables = [('iso', pvd, lambda n: n.decode('latin1')),
              ('joliet', d[pvd_off + SS:pvd_off + SS + 2048], lambda n: n.decode('utf-16-be'))]
    recs = {}
    for tag, vd, dec in tables:
        if vd[0] not in (1, 2): continue
        rl = struct.unpack('<I', vd[158:162])[0]; rs = struct.unpack('<I', vd[166:170])[0]
        for sn in range((rs + 2047) // 2048):
            lba = rl + sn; data = d[off(lba):off(lba) + 2048]; i = 0
            while i < 2048 and data[i]:
                ln = data[i]; nl = data[i + 32]
                name = dec(data[i + 33:i + 33 + nl]).split(';')[0].upper() if nl > 1 else ''
                if name in ('0.0', '1ST_READ.BIN'):
                    recs.setdefault(name, []).append((lba, i))
                i += ln
    if '0.0' not in recs or '1ST_READ.BIN' not in recs:
        sys.exit("This doesn't look like the Driving Strikers CDI (padding/boot file not found).")
    rd = lambda lba, i: (struct.unpack('<I', d[off(lba) + i + 2:off(lba) + i + 6])[0],
                         struct.unpack('<I', d[off(lba) + i + 10:off(lba) + i + 14])[0])
    pad_ext, pad_size = rd(*recs['0.0'][0])
    boot_ext, boot_size = rd(*recs['1ST_READ.BIN'][0])
    pad_secs = (pad_size + 2047) // 2048
    if pad_ext + pad_secs != boot_ext:
        sys.exit("Unexpected layout: padding file is not directly before 1ST_READ.BIN.")
    end = boot_ext + (boot_size + 2047) // 2048     # first sector after the old boot file
    need = (len(boot) + 2047) // 2048
    new_ext = end - need
    if new_ext < pad_ext + 16:
        sys.exit("New 1ST_READ.BIN is too large.")
    new_pad_size = (new_ext - pad_ext) * 2048

    print(f"Copying {os.path.basename(src)} ...")
    shutil.copyfile(src, dst)
    out = open(dst, 'r+b')

    def write_sector(lba, data2048):
        data2048 = data2048.ljust(2048, b'\0')
        out.seek(off(lba) - 8)
        out.write(make_sector_2336(sub(lba), data2048))

    # boot file data
    for k in range(need):
        write_sector(new_ext + k, boot[k * 2048:(k + 1) * 2048])
    # directory records (both-endian extent and size)
    patched = {}
    for name, ext, size in (('0.0', pad_ext, new_pad_size), ('1ST_READ.BIN', new_ext, len(boot))):
        for lba, i in recs[name]:
            sec = patched.get(lba) or bytearray(d[off(lba):off(lba) + 2048])
            sec[i + 2:i + 10] = struct.pack('<I', ext) + struct.pack('>I', ext)
            sec[i + 10:i + 18] = struct.pack('<I', size) + struct.pack('>I', size)
            patched[lba] = sec
    for lba, sec in patched.items():
        write_sector(lba, bytes(sec))
    out.close()
    print(f"Done: {dst}")
    print(f"1ST_READ.BIN {boot_size} -> {len(boot)} bytes, sector {boot_ext} -> {new_ext}")

if __name__ == '__main__':
    main()
