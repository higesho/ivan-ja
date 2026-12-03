# IVAN.exe の COFF シンボル表を読む（関数名 → RVA）
import struct, sys
def load(path):
    d = open(path, 'rb').read()
    pe = struct.unpack_from('<I', d, 0x3c)[0]
    nsec = struct.unpack_from('<H', d, pe + 6)[0]
    symptr, nsym = struct.unpack_from('<II', d, pe + 12)
    opt = struct.unpack_from('<H', d, pe + 20)[0]
    secs = []
    so = pe + 24 + opt
    for i in range(nsec):
        va = struct.unpack_from('<I', d, so + i * 40 + 12)[0]
        secs.append(va)
    strtab = symptr + nsym * 18
    out = {}
    i = 0
    while i < nsym:
        o = symptr + i * 18
        name8 = d[o:o + 8]
        val, sec, typ, cls, naux = struct.unpack_from('<IhHBB', d, o + 8)
        if name8[:4] == b'\0\0\0\0':
            off = struct.unpack_from('<I', name8, 4)[0]
            e = d.index(b'\0', strtab + off)
            name = d[strtab + off:e].decode('latin1')
        else:
            name = name8.rstrip(b'\0').decode('latin1')
        if sec > 0 and cls in (2, 3):
            out.setdefault(name, secs[sec - 1] + val)
        i += 1 + naux
    return out
if __name__ == '__main__':
    s = load(sys.argv[1])
    for n, v in s.items():
        if all(p in n for p in sys.argv[2:]): print(hex(v), n)
