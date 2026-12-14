# Packs what a Mac needs to build M-Track3r itself: M-Track3r-<version>-macos-source.tar.gz (in the project folder).
# On the Mac: tar xzf M-Track3r-<version>-macos-source.tar.gz && cd M-Track3r-<version>-macos-source && bash mac/build_mac.sh
# (A macOS program cannot be made on Windows: it needs Apple's SDK, which comes with Xcode on a Mac.)
import io, pathlib, tarfile, time

ROOT = pathlib.Path(__file__).resolve().parent.parent
ver = (ROOT / 'version.txt').read_text().strip()
top = f'M-Track3r-{ver}-macos-source'
out = ROOT / f'{top}.tar.gz'

def wanted():
    yield from ['CMakeLists.txt', 'version.txt']
    for folder in ['cmake', 'Source', 'mac']:
        for p in sorted((ROOT / folder).rglob('*')):
            if p.is_file() and p.suffix not in ('.pyc',) and p.name != 'package_mac_source.py':
                yield p.relative_to(ROOT).as_posix()
    for name in ['icon256.png', 'icon512.png', 'logo.png', 'THIRD_PARTY_NOTICES.txt', 'version.rc.in']:
        yield f'assets/{name}'
    for p in sorted((ROOT / 'assets' / 'neuro').rglob('*')):   # (the sounds of the Ferrofluid demo)
        if p.is_file():
            yield p.relative_to(ROOT).as_posix()
    for p in sorted((ROOT / 'third_party' / 'clap').rglob('*')):
        if p.is_file():
            yield p.relative_to(ROOT).as_posix()
    for p in sorted((ROOT / 'third_party' / 'steam').glob('*.h')):   # (headers only: Steam co-op is off on the Mac)
        yield p.relative_to(ROOT).as_posix()

count = 0
with tarfile.open(out, 'w:gz', compresslevel=9) as tar:
    for rel in wanted():
        src = ROOT / rel
        data = src.read_bytes()
        if rel.endswith('.sh') or rel.endswith('.txt') and rel.startswith('mac/'):
            data = data.replace(b'\r\n', b'\n')   # (bash and the Mac want Unix line ends)
        info = tarfile.TarInfo(f'{top}/{rel}')
        info.size = len(data)
        info.mtime = int(time.time())
        info.mode = 0o755 if rel.endswith('.sh') else 0o644
        tar.addfile(info, io.BytesIO(data))
        count += 1
print(f'{out.name}: {count} files, {out.stat().st_size / 1e6:.1f} MB')
