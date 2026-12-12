import sys
# Dreamcast boot ROM 1ST_READ descramble (inverse of KOS 'scramble')
def descramble(src):
    seed = len(src) & 0xffff
    def rnd():
        nonlocal seed
        seed = (seed * 2109 + 9273) & 0x7fff
        return (seed + 0xc000) & 0xffff
    out = bytearray(); pos = 0; left = len(src); sz = 0x200000
    while sz >= 32:
        while left >= sz:
            n = sz // 32; idx = list(range(n)); chunk = bytearray(sz)
            for i in range(n - 1, -1, -1):
                x = (rnd() * i) >> 16
                idx[i], idx[x] = idx[x], idx[i]
                chunk[32 * idx[i]: 32 * idx[i] + 32] = src[pos + 32 * (n - 1 - i): pos + 32 * (n - i)]
            out += chunk; pos += sz; left -= sz
        sz >>= 1
    out += src[pos:]
    return bytes(out)
if __name__ == "__main__":
  d = descramble(open(sys.argv[1], 'rb').read())
  if len(sys.argv) > 2: open(sys.argv[2], 'wb').write(d)
  print(d[:16].hex())

def scramble(src):
    seed = len(src) & 0xffff
    def rnd():
        nonlocal seed
        seed = (seed * 2109 + 9273) & 0x7fff
        return (seed + 0xc000) & 0xffff
    out = bytearray(); pos = 0; left = len(src); sz = 0x200000
    while sz >= 32:
        while left >= sz:
            n = sz // 32; idx = list(range(n))
            for i in range(n - 1, -1, -1):
                x = (rnd() * i) >> 16
                idx[i], idx[x] = idx[x], idx[i]
                out += src[pos + 32 * idx[i]: pos + 32 * idx[i] + 32]
            pos += sz; left -= sz
        sz >>= 1
    out += src[pos:]
    return bytes(out)
