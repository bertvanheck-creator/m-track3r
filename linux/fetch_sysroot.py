# Fetches the Linux headers and libraries the cross-build links against (Ubuntu 20.04 packages, amd64) into linux/toolchain/sysroot.
#   python -I linux/fetch_sysroot.py
# Every package is checked against the SHA-256 of Ubuntu's own package list (fetched over https). Only /usr/include and /usr/lib are kept.
import gzip, hashlib, io, lzma, pathlib, sys, tarfile, urllib.request
HERE = pathlib.Path(__file__).resolve().parent
DEST = HERE / 'toolchain' / 'sysroot'; DEBS = HERE / 'toolchain' / 'debs'
MIRROR = 'https://archive.ubuntu.com/ubuntu'
WANT = '''libx11-dev x11proto-dev libxrandr-dev libxrender-dev libxinerama-dev libxcursor-dev libxext-dev libxfixes-dev libxcomposite-dev libxau-dev libxdmcp-dev libxcb1-dev
libfreetype-dev libfreetype6-dev libfreetype6 libfontconfig1-dev libfontconfig1 libjack-jackd2-dev libasound2-dev libasound2 libgl-dev libglx-dev libgl1 libglx0 libglvnd0'''.split()
def get(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers={'User-Agent': 'sysroot-fetch/1'}), timeout=120) as r: return r.read()
pk = {}
for dist in ('focal', 'focal-updates'):
    cur = {}
    for line in gzip.decompress(get(f'{MIRROR}/dists/{dist}/main/binary-amd64/Packages.gz')).decode('utf-8', 'replace').splitlines() + ['']:
        if not line:
            if cur.get('Package') in WANT: pk[cur['Package']] = cur
            cur = {}
        elif line[0] != ' ' and ': ' in line: k, v = line.split(': ', 1); cur[k] = v
DEBS.mkdir(parents=True, exist_ok=True)
def members(deb):   # the parts of an ar archive
    p = 8
    while p + 60 <= len(deb):
        name, size = deb[p:p+16].decode().strip().rstrip('/'), int(deb[p+48:p+58]); yield name, deb[p+60:p+60+size]
        p += 60 + size + (size & 1)
links = []
for name in WANT:
    if name not in pk: sys.exit('no package ' + name)
    info = pk[name]; f = DEBS / info['Filename'].split('/')[-1]
    data = f.read_bytes() if f.exists() else get(f"{MIRROR}/{info['Filename']}")
    if hashlib.sha256(data).hexdigest() != info['SHA256']: sys.exit('checksum of ' + name + ' does not match')
    f.write_bytes(data)
    for part, raw in members(data):
        if not part.startswith('data.tar'): continue
        raw = lzma.decompress(raw) if part.endswith('.xz') else gzip.decompress(raw) if part.endswith('.gz') else raw
        with tarfile.open(fileobj=io.BytesIO(raw)) as t:
            for m in t.getmembers():
                rel = pathlib.PurePosixPath(m.name)
                if '..' in rel.parts or not str(rel).lstrip('./').startswith(('usr/include', 'usr/lib', 'lib/')): continue
                out = DEST.joinpath(*[p for p in rel.parts if p not in ('.', '/')])
                if m.isdir(): out.mkdir(parents=True, exist_ok=True)
                elif m.issym(): links.append((out, m.linkname))
                elif m.isfile() and not out.name.endswith('.a'): out.parent.mkdir(parents=True, exist_ok=True); out.write_bytes(t.extractfile(m).read())
    print(f"{name} {info['Version']} {len(data)//1024} KB")
for _ in range(3):   # Windows has no symbolic links for everyone: copy what they point at
    for out, to in links:
        src = DEST.joinpath(*pathlib.PurePosixPath(to).parts[1:]) if to.startswith('/') else out.parent / to
        if src.is_file() and not out.exists(): out.parent.mkdir(parents=True, exist_ok=True); out.write_bytes(src.read_bytes())
print('done:', DEST)
