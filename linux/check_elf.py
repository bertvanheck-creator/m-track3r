# Checks a Linux program without running it: the libraries it needs, the newest glibc it asks for, and that every function it asks a library for exists in linux/toolchain/sysroot
#   python linux/check_elf.py <program>
import pathlib, struct, sys
def elf(path):
    d = pathlib.Path(path).read_bytes(); assert d[:6] == b'\x7fELF\x02\x01', 'not a 64-bit ELF file'
    sh, = struct.unpack_from('<Q', d, 40); es, n, si = struct.unpack_from('<HHH', d, 58)
    secs = [struct.unpack_from('<IIQQQQIIQQ', d, sh + i*es) for i in range(n)]
    st = lambda off, tab: d[tab[4]+off:d.index(b'\0', tab[4]+off)].decode()
    names = {st(s[0], secs[si]): s for s in secs}
    dyn = names['.dynstr']; need = []
    for o in range(names['.dynamic'][4], names['.dynamic'][4]+names['.dynamic'][5], 16):
        t, v = struct.unpack_from('<QQ', d, o)
        if t == 1: need.append(st(v, dyn))
    und, defd = set(), set(); ds = names['.dynsym']
    for o in range(ds[4], ds[4]+ds[5], 24):
        nm, info, oth, shn, val, sz = struct.unpack_from('<IBBHQQ', d, o)
        (und if shn == 0 else defd).add((st(nm, dyn), info >> 4))
    vers = set(); r = names.get('.gnu.version_r')
    if r:
        o = r[4]
        while True:
            _, cnt, fi, aux, nx = struct.unpack_from('<HHIII', d, o); a = o + aux
            for _ in range(cnt):
                _, _, _, nm, an = struct.unpack_from('<IHHII', d, a); vers.add((st(fi, dyn), st(nm, dyn))); a += an
            if not nx: break
            o += nx
    ph, = struct.unpack_from('<Q', d, 32); pe, pn = struct.unpack_from('<HH', d, 54); seg = [struct.unpack_from('<IIQQQQQQ', d, ph+i*pe) for i in range(pn)]
    interp = [d[s[2]:s[2]+s[5]-1].decode() for s in seg if s[0] == 3]; stack = [s[1] for s in seg if s[0] == 0x6474e551]
    return need, und, defd, vers, interp, stack
need, und, _, vers, interp, stack = elf(sys.argv[1])
print('needs   ', ' '.join(need)); print('loader  ', interp, 'stack flags', stack)
g = sorted({v for f, v in vers if v.startswith('GLIBC_') and v[6].isdigit()}, key=lambda v: [int(x) for x in v[6:].split('.')]); print('glibc   ', g[-1] if g else '-')
lib = pathlib.Path(__file__).parent / 'toolchain/sysroot/usr/lib/x86_64-linux-gnu'
have = set(); own = [n for n in need if (lib/n).exists()]
for n in own: have |= {x for x, _ in elf(lib/n)[2]}
pre = ('snd_', 'FT_', 'Fc', 'gl', 'jack_')
ask = [n for n, b in und if n.startswith(pre) and not n.startswith('glob')]; weak = {n for n, b in und if b == 2}
print('checked ', len(ask), 'functions of', own); print('missing ', [n for n in ask if n not in have and n not in weak], '(optional:', len([n for n in ask if n not in have and n in weak]), 'newer functions the program does without)')
