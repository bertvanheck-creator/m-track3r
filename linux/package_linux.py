# Packs the Linux version: M-Track3r-<version>-linux-x64.tar.xz   (after linux\build_linux.bat and manual\build_manual.ps1)
import io, lzma, pathlib, tarfile
ROOT = pathlib.Path(__file__).resolve().parent.parent
ver = (ROOT / 'version.txt').read_text().strip(); top = f'M-Track3r-{ver}-linux-x64'
README = f'''M-Track3r {ver} for Linux (64-bit, x86-64)

START
  ./M-Track3r            from this folder, or
  ./install.sh           for a menu entry and to open .tkr songs with a double-click (your own account only, no root needed)
  ./uninstall.sh         takes that away again (your songs and settings stay)

NEEDS
  glibc 2.31 or newer (Ubuntu 20.04, Debian 11, Fedora 32, Mint 20 or later), X11 or Wayland with XWayland, OpenGL, ALSA.
  Most desktops have everything. If it does not start:
    Ubuntu / Debian / Mint:  sudo apt install libfreetype6 libfontconfig1 libgl1 libx11-6 libxext6 libxrandr2 libxinerama1 libxcursor1 fonts-open-sans
    (and libasound2, called libasound2t64 on Ubuntu 24.04 and Debian 13)
    Fedora:  sudo dnf install alsa-lib freetype fontconfig mesa-libGL libX11 libXext libXrandr libXinerama libXcursor open-sans-fonts
  Sound: choose ALSA or JACK (also PipeWire) in the audio settings.

PLUG-INS
  VST3 plug-ins made for Linux: ~/.vst3, /usr/lib/vst3 and /usr/local/lib/vst3 are searched (change it in Config).

NOT IN THE LINUX VERSION
  The webcam scene, VST2 plug-ins, co-op through Steam (co-op over an address works), key pressure of a Hall-effect keyboard.

MP3 AND VIDEO EXPORT
  Video export uses the program ffmpeg, MP3 export the LAME library (or ffmpeg). Many systems have them; if M-Track3r says one is missing:
    Ubuntu / Debian / Mint:  sudo apt install ffmpeg libmp3lame0
    Fedora:  sudo dnf install ffmpeg-free lame-libs
    Arch:  sudo pacman -S ffmpeg lame

SETTINGS
  ~/.config/TrackerDAW

This Linux version was built on another system and has not been tried on a Linux PC yet: save often and report problems.
'''
INSTALL = r'''#!/bin/sh
# Installs M-Track3r for the current user (no root needed)
set -e
here=$(cd "$(dirname "$0")" && pwd)
data="${XDG_DATA_HOME:-$HOME/.local/share}"
dest="$data/M-Track3r"
mkdir -p "$dest" "$data/applications" "$data/icons/hicolor/512x512/apps" "$data/mime/packages"
if [ "$here" != "$dest" ]; then
    # (a new file in its place: the program may be running)
    for f in M-Track3r manual.html THIRD_PARTY_NOTICES.txt README.txt M-Track3r.png uninstall.sh; do cp "$here/$f" "$dest/$f.new"; mv -f "$dest/$f.new" "$dest/$f"; done
fi
chmod 755 "$dest/M-Track3r" "$dest/uninstall.sh"
cp "$dest/M-Track3r.png" "$data/icons/hicolor/512x512/apps/m-track3r.png"
cat > "$data/applications/m-track3r.desktop" <<END
[Desktop Entry]
Type=Application
Name=M-Track3r
Comment=Tracker-style music studio
Exec="$dest/M-Track3r" %f
Icon=m-track3r
Terminal=false
Categories=AudioVideo;Audio;Sequencer;Midi;
MimeType=application/x-m-track3r;
END
cat > "$data/mime/packages/m-track3r.xml" <<END
<?xml version="1.0" encoding="UTF-8"?>
<mime-info xmlns="http://www.freedesktop.org/standards/shared-mime-info">
  <mime-type type="application/x-m-track3r"><comment>M-Track3r song</comment><glob pattern="*.tkr"/></mime-type>
</mime-info>
END
command -v update-mime-database >/dev/null 2>&1 && update-mime-database "$data/mime" || true
command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$data/applications" || true
command -v xdg-mime >/dev/null 2>&1 && xdg-mime default m-track3r.desktop application/x-m-track3r || true
missing=$(ldd "$dest/M-Track3r" 2>/dev/null | grep "not found" || true)
[ -n "$missing" ] && { echo "These libraries are missing (see README.txt):"; echo "$missing"; }
command -v ffmpeg >/dev/null 2>&1 || echo "For video export, also install ffmpeg (see README.txt)."
echo "M-Track3r is installed in $dest and in your menu."
'''
UNINSTALL = r'''#!/bin/sh
# Takes M-Track3r away again for the current user; songs and settings (~/.config/TrackerDAW) stay
data="${XDG_DATA_HOME:-$HOME/.local/share}"
dest="$data/M-Track3r"
rm -f "$data/applications/m-track3r.desktop" "$data/icons/hicolor/512x512/apps/m-track3r.png" "$data/mime/packages/m-track3r.xml"
for f in M-Track3r manual.html THIRD_PARTY_NOTICES.txt README.txt M-Track3r.png uninstall.sh; do rm -f "$dest/$f"; done
rmdir "$dest" 2>/dev/null || true
command -v update-mime-database >/dev/null 2>&1 && update-mime-database "$data/mime" || true
command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$data/applications" || true
echo "M-Track3r was removed."
'''
files = [('M-Track3r', (ROOT / 'build-linux/TrackerDAW_artefacts/Release/M-Track3r').read_bytes(), 0o755), ('install.sh', INSTALL.encode(), 0o755), ('uninstall.sh', UNINSTALL.encode(), 0o755),
         ('README.txt', README.encode(), 0o644), ('manual.html', (ROOT / 'manual/manual.html').read_bytes(), 0o644), ('THIRD_PARTY_NOTICES.txt', (ROOT / 'assets/THIRD_PARTY_NOTICES.txt').read_bytes(), 0o644),
         ('M-Track3r.png', (ROOT / 'assets/icon512.png').read_bytes(), 0o644)]
out = ROOT / (top + '.tar.xz')   # (0.3.256: xz, a good deal smaller than gz)
mtime = int((ROOT / 'build-linux/TrackerDAW_artefacts/Release/M-Track3r').stat().st_mtime)
with tarfile.open(out, 'w:xz', preset=9 | lzma.PRESET_EXTREME) as t:
    d = tarfile.TarInfo(top); d.type = tarfile.DIRTYPE; d.mode = 0o755; d.mtime = mtime; t.addfile(d)
    for name, data, mode in files:
        i = tarfile.TarInfo(f'{top}/{name}'); i.size = len(data); i.mode = mode; i.mtime = mtime; t.addfile(i, io.BytesIO(data))
print(out, out.stat().st_size)
