import sys, struct, os
# Extract ISO9660 files from a Dreamcast CDI data track (2336-byte sectors, 8-byte subheader)
src, pvd_off, out = sys.argv[1], int(sys.argv[2]), sys.argv[3]
d = open(src, 'rb').read()
SS, HDR = 2336, 8
base = pvd_off - 16*SS          # file offset of track sector 0 user data
pvd = d[pvd_off+SS:pvd_off+SS+2048] if d[pvd_off+SS]==2 else d[pvd_off:pvd_off+2048]
J = d[pvd_off+SS]==2
root_lba = struct.unpack('<I', pvd[158:162])[0]
# find track start LBA: scan for sector whose dir record '.' points to root_lba
L = None
for k in range(0, (len(d)-base)//SS):
    s = d[base+k*SS: base+k*SS+34]
    if len(s) == 34 and struct.unpack('<I', s[2:6])[0] == root_lba and s[32] == 1 and s[33] == 0:
        L = root_lba - k; break
print('track start LBA', L)
def sec(lba, n):
    o = base + (lba-L)*SS
    return b''.join(d[o+i*SS: o+i*SS+2048] for i in range(n))
count = 0
def walk(lba, size, path):
    global count
    data = sec(lba, (size+2047)//2048); i = 0
    while i < size:
        ln = data[i]
        if ln == 0: i = (i//2048+1)*2048; continue
        ext = struct.unpack('<I', data[i+2:i+6])[0]; sz = struct.unpack('<I', data[i+10:i+14])[0]
        fl = data[i+25]; nl = data[i+32]; name = data[i+33:i+33+nl]
        if nl > 1 or name not in (b'\x00', b'\x01'):
            nm = (name.decode('utf-16-be') if J else name.decode('latin1')).split(';')[0]
            p = os.path.join(path, nm)
            if fl & 2: os.makedirs(p, exist_ok=True); walk(ext, sz, p)
            else:
                open(p, 'wb').write(sec(ext, (sz+2047)//2048)[:sz]); count += 1
        i += ln
os.makedirs(out, exist_ok=True)
walk(root_lba, struct.unpack('<I', pvd[166:170])[0], out)
print('files', count)
