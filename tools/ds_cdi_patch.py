#!/usr/bin/env python3
"""DC99 Driving Strikers CDI patcher.

Makes a patched COPY of your own Driving Strikers CDI:
  python3 ds_cdi_patch.py "DrivingStrikersDigital.cdi" 1ST_READ.BIN "Driving Strikers DC99.cdi" disc

Any further arguments are folders laid out like the disc. Their files are added, or replace
the ones already there (e.g. disc/assets/dc99/server.txt, extras/assets/audio/chime.wav).

How: the disc has a big padding file ("0.0") placed right before 1ST_READ.BIN.
If the new 1ST_READ.BIN is bigger, it is moved back into the end of that padding
and the padding file is shortened. Directory entries are updated in both the
ISO9660 and Joliet tables, and every written sector gets correct EDC/ECC.
The original CDI is never modified.
"""
import os, shutil, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dcm_convert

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
    if len(sys.argv) < 4:
        print(__doc__); sys.exit(1)
    patch(*sys.argv[1:4], sys.argv[4:])

def patch(src, newboot, dst, addroots=()):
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

    vds = [(pvd, lambda n: n.decode('latin1'), lambda n: n.upper().encode('latin1')),
           (d[pvd_off + SS:pvd_off + SS + 2048], lambda n: n.decode('utf-16-be'), lambda n: n.encode('utf-16-be'))]
    vds = [v for v in vds if v[0][0] in (1, 2)]

    def read_dir(lba, size, dec):
        """-> list of (name, extent, size, isdir, sector_lba, offset)"""
        out = []
        for sn in range((size + 2047) // 2048):
            data = d[off(lba + sn):off(lba + sn) + 2048]; i = 0
            while i < 2048 and data[i]:
                ln = data[i]; nl = data[i + 32]
                if nl > 1 or data[i + 33] > 1:
                    out.append((dec(data[i + 33:i + 33 + nl]).split(';')[0],
                                struct.unpack('<I', data[i + 2:i + 6])[0],
                                struct.unpack('<I', data[i + 10:i + 14])[0],
                                bool(data[i + 25] & 2), lba + sn, i))
                i += ln
        return out

    def lookup(vd, dec, path):
        """path like 'assets/ui' -> (extent, size) of that directory, or None"""
        ext, size = struct.unpack('<I', vd[158:162])[0], struct.unpack('<I', vd[166:170])[0]
        for part in [p for p in path.split('/') if p]:
            hit = [e for e in read_dir(ext, size, dec) if e[0].upper() == part.upper()]
            if not hit: return None
            ext, size = hit[0][1], hit[0][2]
        return ext, size

    # padding file and boot file (root level)
    root_entries = read_dir(struct.unpack('<I', pvd[158:162])[0], struct.unpack('<I', pvd[166:170])[0], vds[0][1])
    byname = {e[0].upper(): e for e in root_entries}
    if '0.0' not in byname or '1ST_READ.BIN' not in byname:
        sys.exit("This doesn't look like the Driving Strikers CDI (padding/boot file not found).")
    pad_ext, pad_size = byname['0.0'][1:3]
    boot_ext, boot_size = byname['1ST_READ.BIN'][1:3]
    if pad_ext + (pad_size + 2047) // 2048 != boot_ext:
        sys.exit("Unexpected layout - please use your ORIGINAL, unpatched CDI.")

    # files to add or replace, collected from all the folders; later folders win
    wanted = {}     # disc dir -> {name: bytes}
    for addroot in addroots:
        for top, dirs, files in os.walk(addroot):
            rel = os.path.relpath(top, addroot).replace(os.sep, '/')
            for name in sorted(files):
                if name.startswith('.') or name.lower() in ('thumbs.db', 'desktop.ini') or name.lower().startswith('readme'): continue
                if rel == '.': sys.exit(f"'{name}' has to be inside a folder like assets/..., as on the disc.")
                have = wanted.setdefault(next((r for r in wanted if r.lower() == rel.lower()), rel), {})
                have[next((n for n in have if n.lower() == name.lower()), name)] = open(os.path.join(top, name), 'rb').read()
    adds = []       # new folders: (disc_dir_path, [(name, bytes)])
    into = []       # new files in folders that exist: [dir, name, bytes, extent]
    replaced = {}   # extent of the old file -> bytes
    for rel, files in sorted(wanted.items()):
        there = lookup(vds[0][0], vds[0][1], rel)
        if not there:
            parent = rel.rsplit('/', 1)[0] if '/' in rel else ''
            if lookup(vds[0][0], vds[0][1], parent) is None:
                sys.exit(f"Parent folder '{parent}' not found on disc.")
            adds.append((rel, sorted(files.items())))
            continue
        old = {e[0].upper(): e for e in read_dir(*there, vds[0][1])}
        for name, data in sorted(files.items()):
            if name.upper() in old: replaced[old[name.upper()][1]] = data
            else: into.append([rel, name, data, None])

    # every file record in every table: (table, name, extent, size, sector_lba, offset)
    all_recs = []
    def walk(t, dec, lba, size, path):
        for name, ext, sz, isdir, slba, i in read_dir(lba, size, dec):
            if name in ('\x00', '\x01') or not name:
                continue
            if isdir:
                walk(t, dec, ext, sz, path + name + '/')
            else:
                all_recs.append((t, path + name, ext, sz, slba, i))
    for t, (vd, dec, enc) in enumerate(vds):
        walk(t, dec, struct.unpack('<I', vd[158:162])[0], struct.unpack('<I', vd[166:170])[0], '')

    # old-format (v0) models -> convert to v1 (matched across tables by extent)
    models = {}
    for t, name, ext, sz, slba, i in all_recs:
        if name.lower().endswith('.dcm') and ext not in models:
            raw = b''.join(
                d[off(ext + k):off(ext + k) + 2048] for k in range((sz + 2047) // 2048))[:sz]
            if dcm_convert.is_v0(raw):
                conv = dcm_convert.convert(raw)
                if conv is None:
                    sys.exit(f"Could not convert model {name}")
                models[ext] = conv

    for ext, data in replaced.items():
        models[ext] = (dcm_convert.convert(data) if dcm_convert.is_v0(data) else data)

    # allocate sectors at the end of the padding: [pad][new dirs][new files][models][1ST_READ]
    end = boot_ext + (boot_size + 2047) // 2048
    need_boot = (len(boot) + 2047) // 2048
    cur = end - need_boot
    new_boot_ext = cur
    model_ext = {}
    for ext, conv in models.items():
        cur -= max(1, (len(conv) + 2047) // 2048)
        model_ext[ext] = cur
    for item in into:
        cur -= max(1, (len(item[2]) + 2047) // 2048)
        item[3] = cur
    plan = []   # (rel, [(name, data, ext)], {table_index: dir_lba})
    for rel, files in adds:
        flist = []
        for name, data in files:
            cur -= max(1, (len(data) + 2047) // 2048)
            flist.append((name, data, cur))
        dirl = {}
        for t in range(len(vds)):
            cur -= 1; dirl[t] = cur
        plan.append((rel, flist, dirl))
    if cur < pad_ext + 16:
        sys.exit("Not enough room in the padding file.")
    new_pad_size = (cur - pad_ext) * 2048

    print(f"Copying {os.path.basename(src)} ...")
    shutil.copyfile(src, dst)
    out = open(dst, 'r+b')
    cache = {}
    def get_sec(lba):
        if lba not in cache: cache[lba] = bytearray(d[off(lba):off(lba) + 2048])
        return cache[lba]
    def write_sector(lba, data2048):
        data2048 = bytes(data2048).ljust(2048, b'\0')
        out.seek(off(lba) - 8)
        out.write(make_sector_2336(sub(lba), data2048))

    def rec(name_b, ext, size, isdir, date7):
        nl = len(name_b); ln = 33 + nl + (nl + 1) % 2
        r = bytearray(ln); r[0] = ln
        r[2:10] = struct.pack('<I', ext) + struct.pack('>I', ext)
        r[10:18] = struct.pack('<I', size) + struct.pack('>I', size)
        r[18:25] = date7; r[25] = 2 if isdir else 0
        r[28:32] = struct.pack('<H', 1) + struct.pack('>H', 1)
        r[32] = nl; r[33:33 + nl] = name_b
        return bytes(r)

    # boot file data + file data
    for k in range(need_boot):
        write_sector(new_boot_ext + k, boot[k * 2048:(k + 1) * 2048])
    for old_ext, conv in models.items():
        for k in range((len(conv) + 2047) // 2048):
            write_sector(model_ext[old_ext] + k, conv[k * 2048:(k + 1) * 2048])
    for t, name, ext, sz, slba, i in all_recs:
        if ext in models:
            ne, ns = model_ext[ext], len(models[ext])
            s_ = get_sec(slba)
            s_[i + 2:i + 10] = struct.pack('<I', ne) + struct.pack('>I', ne)
            s_[i + 10:i + 18] = struct.pack('<I', ns) + struct.pack('>I', ns)
    for rel, flist, dirl in plan:
        for name, data, ext in flist:
            for k in range(max(1, (len(data) + 2047) // 2048)):
                write_sector(ext + k, data[k * 2048:(k + 1) * 2048])

    # update root records for padding + boot in every table
    for t, (vd, dec, enc) in enumerate(vds):
        rl, rs = struct.unpack('<I', vd[158:162])[0], struct.unpack('<I', vd[166:170])[0]
        for name, ext, size, isdir, slba, i in read_dir(rl, rs, dec):
            u = name.upper()
            if u in ('0.0', '1ST_READ.BIN'):
                ne, ns = (pad_ext, new_pad_size) if u == '0.0' else (new_boot_ext, len(boot))
                s_ = get_sec(slba)
                s_[i + 2:i + 10] = struct.pack('<I', ne) + struct.pack('>I', ne)
                s_[i + 10:i + 18] = struct.pack('<I', ns) + struct.pack('>I', ns)

    # new files in existing folders: a record in the last sector of the folder's table
    for rel, name, data, ext in into:
        for k in range(max(1, (len(data) + 2047) // 2048)):
            write_sector(ext + k, data[k * 2048:(k + 1) * 2048])
        for vd, dec, enc in vds:
            p_ext, p_size = lookup(vd, dec, rel)
            s_ = get_sec(p_ext + (p_size + 2047) // 2048 - 1); j = 0
            while j < 2048 and s_[j]: j += s_[j]
            r = rec(enc(name + ';1'), ext, len(data), False, bytes(d[off(p_ext) + 18:off(p_ext) + 25]))
            if j + len(r) > 2048: sys.exit(f"No room for another file in '{rel}'. Replace an existing one instead.")
            s_[j:j + len(r)] = r

    # new directories
    for rel, flist, dirl in plan:
        leaf = rel.rsplit('/', 1)[-1]
        parent = rel.rsplit('/', 1)[0] if '/' in rel else ''
        for t, (vd, dec, enc) in enumerate(vds):
            p_ext, p_size = lookup(vd, dec, parent)
            date7 = bytes(d[off(p_ext) + 18:off(p_ext) + 25])
            body = rec(b'\x00', dirl[t], 2048, True, date7) + rec(b'\x01', p_ext, p_size, True, date7)
            for name, data, ext in flist:
                body += rec(enc(name + ';1'), ext, len(data), False, date7)
            if len(body) > 2048: sys.exit(f"Too many files in '{rel}'.")
            write_sector(dirl[t], body)
            # append record into parent's last sector
            last = p_ext + (p_size + 2047) // 2048 - 1
            s_ = get_sec(last); j = 0
            while j < 2048 and s_[j]: j += s_[j]
            r = rec(enc(leaf), dirl[t], 2048, True, date7)
            if j + len(r) > 2048: sys.exit(f"No room for '{leaf}' in '{parent}'.")
            s_[j:j + len(r)] = r

    for lba, sec in cache.items():
        write_sector(lba, sec)
    out.close()
    print(f"Done: {dst}")
    print(f"1ST_READ.BIN {boot_size} -> {len(boot)} bytes")
    for rel, flist, _ in plan:
        print(f"Added {rel}/: " + ', '.join(n for n, _, _ in flist))
    for rel, name, data, ext in into:
        print(f"Added {rel}/{name}")
    if replaced:
        print(f"Replaced {len(replaced)} files")
    if len(models) > len(replaced):
        print(f"Converted {len(models) - len(replaced)} 3D models to the current format")

if __name__ == '__main__':
    main()
