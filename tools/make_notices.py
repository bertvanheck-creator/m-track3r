# Builds assets/THIRD_PARTY_NOTICES.txt: the licences and trademark lines of the third-party software inside M-Track3r (0.3.252).
# The text is built into the program (Help > About M-Track3r and licences) and shipped next to it by the installer.
# The licence texts are copied from the JUCE source that CMake fetched (build/_deps/juce-src), so they match the JUCE version in use.
# Run it again after a JUCE update:   python tools/make_notices.py
import pathlib, re, sys

root = pathlib.Path(__file__).resolve().parent.parent
juce = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else root / "build" / "_deps" / "juce-src"
mods = juce / "modules"
out = root / "assets" / "THIRD_PARTY_NOTICES.txt"

def read(p):
    return (mods / p).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")

def between(text, start, end):
    a = text.index(start)
    b = text.index(end, a)
    return text[a:b]

def strip_comment(text):
    # "// " in front of every line of the GLEW block
    return "\n".join(re.sub(r"^\s*//\s?", "", l) for l in text.split("\n"))

juce_version = "unknown"
cml = (juce / "CMakeLists.txt").read_text(encoding="utf-8", errors="replace")
m = re.search(r"project\(JUCE VERSION ([0-9.]+)", cml)
if m: juce_version = m.group(1)

app_version = (root / "version.txt").read_text().strip()
rule = "=" * 78

parts = []
def section(title, body):
    parts.append(f"{rule}\n{title}\n{rule}\n\n{body.strip()}\n")

head = f"""M-Track3r {app_version} - third-party software and trademarks

M-Track3r is built with the software listed below. Each part keeps its own
copyright and licence; the licence texts that ask to be reproduced with the
program are included in full.
"""

section(f"JUCE {juce_version}", """
Copyright (c) Raw Material Software Limited.
JUCE is used under the JUCE 8 End User Licence Agreement:
https://juce.com/legal/juce-8-licence/
https://juce.com
""")

# the VST3 SDK: in juce_audio_processors_headless since JUCE 8.0.9 (MIT licence since VST3 SDK 3.8, JUCE 8.0.15)
vst3_dir = next(p for p in ("juce_audio_processors_headless/format_types/VST3_SDK", "juce_audio_processors/format_types/VST3_SDK") if (mods / p).exists())
vst3_licence = "\n".join(l for l in read(vst3_dir + "/LICENSE.txt").split("\n") if not l.startswith("//"))
section("Steinberg VST3 SDK and ASIO", """
VST3 plug-in hosting uses the Steinberg VST3 SDK, (c) Steinberg Media
Technologies GmbH. VST is a registered trademark of Steinberg Media
Technologies GmbH.

ASIO Interface Technology by Steinberg Media Technologies GmbH.
ASIO is a trademark and software of Steinberg Media Technologies GmbH.

VST2 plug-ins are hosted through their published binary interface; no part of
the VST2 SDK is included.

The licence of the VST3 SDK:
""" + vst3_licence)

section("CLAP (CLever Audio Plug-in API)", "CLAP plug-ins are hosted with the official CLAP headers.\n\n"
        + (root / "third_party" / "clap" / "LICENSE").read_text(encoding="utf-8"))

section("Steamworks", """
Online co-op uses the Steamworks API (steam_api64.dll), (c) Valve Corporation.
Steam and the Steam logo are trademarks and/or registered trademarks of Valve
Corporation in the U.S. and/or other countries.
""")

section("Microsoft Windows Media Foundation", """
MP3, MP4 (H.264 / AAC) and other media encoding and decoding use the codecs of
Microsoft Windows (Media Foundation); M-Track3r ships no codecs of its own.
Microsoft and Windows are trademarks of the Microsoft group of companies.
""")

def after_rule(text):
    # JUCE's own note sits between the "=====" lines at the top; the licence follows the last of them
    return re.split(r"={20,}", text)[-1]

section("FLAC (via JUCE)", after_rule(read("juce_audio_formats/codecs/flac/Flac Licence.txt")))
section("Ogg Vorbis (via JUCE)", after_rule(read("juce_audio_formats/codecs/oggvorbis/Ogg Vorbis Licence.txt")))

zlib = read("juce_core/zip/zlib/README")
section("zlib (via JUCE)", between(zlib, "Copyright notice:", "If you use the zlib library"))

section("libpng (via JUCE)", read("juce_graphics/image_formats/pnglib/LICENSE"))

ijg = read("juce_graphics/image_formats/jpglib/README")
section("Independent JPEG Group's software (via JUCE)",
        "This software is based in part on the work of the Independent JPEG Group.\n\n"
        + between(ijg, "In legalese:", "\nREFERENCES"))   # (to the next chapter: the end of the section differs between jpeglib 6 and 9)

section("HarfBuzz (via JUCE)", read("juce_graphics/fonts/harfbuzz/COPYING"))

gl = read("juce_opengl/opengl/juce_gl.h")
section("GLEW, Mesa 3-D and Khronos (OpenGL definitions, via JUCE)",
        # (the licence comment only: the block also holds the guard #defines, which end the comment with "*/")
        "\n".join(l for l in between(between(gl, "// BEGIN_GLEW_LICENSE", "// END_GLEW_LICENSE"), "/*", "*/")[2:].split("\n")))

# (the newest copyright line in any SheenBidi header: the file layout changes between versions)
sheen_lines = set()
for h in (mods / "juce_graphics/unicode/sheenbidi").rglob("*.h"):
    sheen_lines.update(re.findall(r"Copyright \(C\) [0-9-]+ Muhammad Tayyab Akram", h.read_text(encoding="utf-8", errors="replace")))
sheen = max(sheen_lines, key=lambda s: re.findall(r"[0-9]{4}", s)[-1])
section("SheenBidi (via JUCE)",
        sheen + ".\n"
        "Licensed under the Apache License, Version 2.0; the full licence text follows.\n\n"
        + read("juce_graphics/unicode/sheenbidi/LICENSE"))

section("Other trademarks", """
Renoise is a trademark of its owners; Yamaha and AN1x are trademarks of Yamaha
Corporation. M-Track3r reads files in these formats and is not affiliated with,
endorsed by or sponsored by these companies.
""")

text = head + "\n" + "\n".join(parts)
text = re.sub(r"[ \t]+\n", "\n", text)
text = re.sub(r"\n{4,}", "\n\n\n", text)
out.write_text(text, encoding="utf-8", newline="\r\n")
print(f"{out}: {len(text.splitlines())} lines, {len(text)} characters, JUCE {juce_version}")
