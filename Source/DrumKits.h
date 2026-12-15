#pragma once
#include "DrumSynth.h"

// The sounds and kits of the drum synth (0.3.271). A sound is written as "key=value" pairs of DrumPad.h (what is not named stays on its default), a kit
// is twelve sounds: C kick, C# rim, D snare, D# clap, E second snare / kick, F low tom, F# closed hat, G mid tom, G# pedal hat / percussion,
// A high tom, A# open hat, B cymbal (the order of the General MIDI drum map, every octave the same).
namespace tk
{
namespace drum
{
struct Sound { const char* name; const char* cat; const char* spec; };

inline const std::vector<Sound>& sounds()
{
    static const std::vector<Sound> s {
        // KICK
        { "808 Kick",       "Kick",  "tf=47 pa=14 pd=0.009 pc=-0.3 td=0.95 tc=-0.15 ts=0.1 cl=0.12 ct=2 cto=1400 cle=0.0012 vl=0.6 rp=3 lv=0.294" },
        { "909 Kick",       "Kick",  "tf=52 pa=30 pd=0.028 td=0.48 tc=0.15 ts=0.32 pu=12 put=0.0018 cl=0.32 ct=1 cto=4800 cle=0.0035 sn=0.2 vl=0.55 lv=0.207" },
        { "Techno Kick",    "Kick",  "tf=50 pa=38 pd=0.016 pc=-0.4 td=0.52 tc=0.35 ts=0.45 dr=0.22 cl=0.28 ct=0 cto=2800 cle=0.0007 sn=0.3 el=3 elf=58 vl=0.5 lv=0.274" },
        { "Punch Kick",     "Kick",  "tf=58 pa=40 pd=0.011 td=0.32 tc=0.2 ts=0.2 pu=24 put=0.0014 cl=0.42 ct=3 cto=4600 cle=0.0014 sn=0.45 vl=0.55 lv=0.179" },
        { "Rumble Kick",    "Kick",  "tf=43 pa=26 pd=0.03 td=1.7 tc=-0.35 ts=0.3 dr=0.55 dt=3 lp=900 el=4 elf=55 cl=0.2 ct=2 cto=900 cle=0.002 bo=0.3 lv=0.215" },
        { "Hard Kick",      "Kick",  "tf=56 pa=50 pd=0.021 td=0.55 tc=0.45 ts=0.6 dr=0.78 dt=1 lp=7500 em=4 emf=180 emq=1.4 cl=0.3 ct=4 cto=900 cle=0.004 lv=0.283" },
        { "Soft Kick",      "Kick",  "tm=1 tf=60 pa=7 pd=0.02 td=0.38 mp=0.08 md=0.85 ms=0.85 cl=0.5 ct=2 cto=2200 cle=0.0016 nl=0.08 nf=0 nfc=900 nd=0.05 vl=0.75 vt=0.5 rl=0.15 lv=0.31" },
        { "Lo-Fi Kick",     "Kick",  "tf=52 pa=26 pd=0.024 td=0.42 ts=0.25 cr=0.45 lp=4800 cl=0.2 ct=1 cto=2500 cle=0.002 lv=0.282" },
        { "Deep Kick",      "Kick",  "tf=41 pa=20 pd=0.04 pc=-0.2 td=0.9 tc=0.25 ts=0.15 cl=0.18 ct=0 cto=1500 cle=0.001 el=2 elf=45 lv=0.204" },
        { "Electro Kick",   "Kick",  "tw=1 tf=55 pa=36 pd=0.03 td=0.4 tc=0.2 ts=0.5 fa=0.25 fr=1.5 fd=0.02 cl=0.3 ct=4 cto=1500 cle=0.003 lv=0.22" },
        // SNARE
        { "808 Snare",      "Snare", "tm=1 tf=185 pa=5 pd=0.01 td=0.17 mp=0.45 md=0.35 ms=0.75 nl=0.55 nf=2 nfc=1800 nr=0.1 nd=0.19 lp=12500 vt=0.4 lv=0.402" },
        { "909 Snare",      "Snare", "tw=1 tf=192 pa=12 pd=0.014 td=0.12 ts=0.25 nl=0.78 nf=1 nfc=5600 nr=0.12 nd=0.24 ncu=-0.1 cl=0.3 ct=1 cto=3600 cle=0.003 vt=0.4 lv=0.275" },
        { "Tight Snare",    "Snare", "tm=1 tf=215 pa=6 pd=0.008 td=0.12 mp=0.55 md=0.4 nl=0.5 nf=1 nfc=3800 nr=0.05 nd=0.13 ncu=0.3 sn=0.5 dr=0.2 cl=0.3 ct=3 cto=5000 cle=0.0008 lp=13000 lv=0.542" },
        { "Fat Snare",      "Snare", "tf=168 pa=8 pd=0.02 td=0.26 ts=0.4 tl=0.8 nl=1 nf=2 nfc=900 nd=0.36 ncu=-0.3 nw=0.2 el=3 elf=180 dr=0.3 dt=3 cl=0.25 ct=1 cto=3000 cle=0.003 lp=11000 lv=0.254" },
        { "Rim Shot",       "Snare", "tm=2 tf=860 td=0.06 mp=0.8 cl=0.8 ct=3 cto=3300 cle=0.0008 nl=0.22 nf=2 nfc=5000 nd=0.025 hp=300 tl=0.8 lv=0.388" },
        { "Brush Snare",    "Snare", "tm=1 tf=205 tl=0.28 td=0.1 nl=0.72 nc=1 nf=1 nfc=4200 na=0.018 nd=0.32 ncu=-0.4 lp=9500 vl=0.85 rl=0.25 rt=0.3 lv=0.795" },
        { "Electro Snare",  "Snare", "tf=225 pa=24 pd=0.025 td=0.15 fa=0.4 fr=1.41 fd=0.05 nl=0.62 nc=3 nf=2 nfc=2600 nd=0.2 dr=0.3 lv=0.316" },
        { "Acoustic Snare", "Snare", "tm=1 tf=195 pa=3 pd=0.015 td=0.2 mp=0.62 md=0.45 ms=1.05 nl=0.75 nc=1 nf=1 nfc=4600 nr=0.08 nd=0.3 ncu=-0.2 nw=0.3 cl=0.35 ct=2 cto=4200 cle=0.0011 vl=0.75 vt=0.6 rl=0.15 rt=0.2 lv=0.275" },
        { "Noise Snare",    "Snare", "tl=0 nl=1 nc=0 nf=1 nfc=2400 nr=0.2 ne=1.5 ned=0.05 nd=0.24 ncu=-0.2 sn=0.15 nw=0.25 lv=0.306" },
        // CLAP
        { "808 Clap",       "Clap",  "tl=0 nl=1 nf=1 nfc=1100 nr=0.35 ncl=4 ncg=0.011 ncr=0.3 nd=0.22 ncu=-0.2 nw=0.3 lv=0.646" },
        { "909 Clap",       "Clap",  "tl=0 nl=1 nf=1 nfc=1450 nr=0.25 ncl=3 ncg=0.009 ncr=0.25 nd=0.3 ncu=-0.3 nw=0.25 hp=400 eh=2 lv=0.597" },
        { "Big Clap",       "Clap",  "tl=0 nl=1 nf=1 nfc=1250 nr=0.3 ncl=5 ncg=0.013 ncr=0.6 nd=0.48 ncu=-0.35 nw=0.65 dr=0.2 lv=0.425" },
        { "Snap",           "Clap",  "tl=0 nl=0.7 nf=1 nfc=2300 nr=0.4 ncl=2 ncg=0.004 nd=0.06 cl=0.5 ct=3 cto=2600 cle=0.001 lv=0.716" },
        { "Tight Clap",     "Clap",  "tl=0 nl=1 nf=1 nfc=1700 nr=0.3 ncl=3 ncg=0.007 ncr=0.2 nd=0.12 ncu=0.2 sn=0.3 lv=0.432" },
        // HAT
        { "808 Closed Hat", "Hat",   "tl=0 xl=1 xs=0 xf=205 xft=1 xc=7400 xre=0.5 xd=0.05 xcu=-0.2 nl=0.15 nf=2 nfc=9000 nd=0.03 hp=5200 ch=1 rl=0.15 vt=0.3 lv=0.363" },
        { "808 Open Hat",   "Hat",   "tl=0 xl=1 xs=0 xf=205 xft=1 xc=7400 xre=0.5 xd=0.55 xcu=-0.25 nl=0.15 nf=2 nfc=9000 nd=0.38 hp=5200 ch=1 lv=0.265" },
        { "909 Closed Hat", "Hat",   "tl=0 xl=0.7 xs=1 xf=315 xft=1 xc=9500 xre=0.2 xd=0.05 nl=1 nf=2 nfc=8000 nd=0.045 ncu=0.1 hp=5500 ch=1 rl=0.15 vt=0.3 lv=0.355" },
        { "909 Open Hat",   "Hat",   "tl=0 xl=0.7 xs=1 xf=315 xft=1 xc=9500 xre=0.2 xd=0.38 xcu=-0.2 nl=1 nf=2 nfc=8000 nd=0.32 ncu=-0.2 hp=5500 ch=1 lv=0.212" },
        { "Pedal Hat",      "Hat",   "tl=0 xl=1 xs=0 xf=205 xft=1 xc=6600 xre=0.45 xa=0.004 xd=0.035 nl=0.2 nf=2 nfc=7000 na=0.004 nd=0.03 hp=4500 ch=1 lv=0.439" },
        { "Tight Hat",      "Hat",   "tl=0 nl=1 nf=2 nfc=10000 nr=0.3 nd=0.026 ncu=0.2 ch=1 rl=0.2 rt=0.2 lv=0.49" },
        { "Shaker",         "Hat",   "tl=0 nl=0.8 nf=1 nfc=6500 nr=0.2 na=0.02 nd=0.09 ncu=0.1 rl=0.3 rt=0.3 rd=0.3 vl=0.8 lv=0.228" },
        { "Dusty Hat",      "Hat",   "tl=0 xl=0.8 xs=4 xf=1800 xsp=1.3 xft=1 xc=6000 xre=0.2 xd=0.06 nl=0.4 nc=3 nf=2 nfc=7000 nd=0.05 cr=0.35 hp=3500 lp=11000 ch=1 lv=1.043" },
        // TOM
        { "808 Low Tom",    "Tom",   "tf=88 pa=6 pd=0.05 td=0.5 nl=0.06 nc=1 nf=0 nfc=2000 nd=0.1 cl=0.1 ct=2 cto=1500 cle=0.0015 lv=0.221" },
        { "808 Mid Tom",    "Tom",   "tf=128 pa=6 pd=0.045 td=0.42 nl=0.06 nc=1 nf=0 nfc=2400 nd=0.09 cl=0.1 ct=2 cto=1800 cle=0.0015 lv=0.229" },
        { "808 High Tom",   "Tom",   "tf=185 pa=6 pd=0.04 td=0.35 nl=0.06 nc=1 nf=0 nfc=3000 nd=0.08 cl=0.1 ct=2 cto=2200 cle=0.0015 lv=0.247" },
        { "Floor Tom",      "Tom",   "tm=1 tf=82 pa=4 pd=0.06 td=0.75 mp=0.3 md=0.6 cl=0.4 ct=2 cto=1800 cle=0.0015 vl=0.7 vp=1 rl=0.1 lv=0.328" },
        { "Rack Tom",       "Tom",   "tm=1 tf=138 pa=4 pd=0.05 td=0.6 mp=0.3 md=0.6 cl=0.4 ct=2 cto=2200 cle=0.0013 vl=0.7 vp=1 rl=0.1 lv=0.364" },
        { "High Tom",       "Tom",   "tm=1 tf=205 pa=4 pd=0.045 td=0.5 mp=0.3 md=0.6 cl=0.4 ct=2 cto=2600 cle=0.0012 vl=0.7 vp=1 rl=0.1 lv=0.389" },
        { "Syn Tom",        "Tom",   "tf=110 pa=14 pd=0.12 pc=0.3 td=0.6 nl=0.25 nf=0 nfc=3000 nd=0.15 ts=0.15 lv=0.189" },
        { "Electro Tom",    "Tom",   "tw=1 tf=120 pa=20 pd=0.08 td=0.45 fa=0.2 fr=2.0 fd=0.05 ts=0.3 dr=0.2 lv=0.245" },
        // CYMBAL
        { "808 Cymbal",     "Cymbal", "tl=0 xl=1 xs=0 xf=205 xft=1 xc=4600 xre=0.15 xd=1.8 xcu=-0.3 nl=0.35 nf=2 nfc=7000 nd=1.2 ncu=-0.4 eh=3 ch=2 lv=0.097" },
        { "Crash",          "Cymbal", "tl=0 xl=0.9 xs=1 xf=330 xsp=1.2 xr=0.5 xft=2 xc=4300 xre=0.1 xd=2.6 xcu=-0.4 nl=0.55 nf=2 nfc=5000 nd=2.0 ncu=-0.4 nw=0.7 sn=-0.15 ch=2 lv=0.223" },
        { "Ride",           "Cymbal", "tl=0 xl=1 xs=3 xf=420 xr=0.3 xft=1 xc=5200 xre=0.3 xd=2.2 xcu=-0.2 nl=0.25 nf=2 nfc=8000 nd=1.2 cl=0.3 ct=3 cto=6000 cle=0.001 ch=2 lv=0.109" },
        { "China",          "Cymbal", "tl=0 xl=1 xs=4 xf=460 xsp=1.6 xr=0.8 xft=2 xc=2600 xre=0.35 xd=1.6 xcu=-0.3 nl=0.45 nf=1 nfc=3500 nr=0.2 nd=1.1 nw=0.6 dr=0.3 ch=2 lv=0.149" },
        { "Splash",         "Cymbal", "tl=0 xl=0.9 xs=1 xf=520 xr=0.4 xft=2 xc=6500 xre=0.1 xd=0.7 xcu=-0.4 nl=0.5 nf=2 nfc=7000 nd=0.55 nw=0.5 ch=2 lv=0.282" },
        // PERC
        { "808 Cowbell",    "Perc",  "tl=0 xl=1 xs=2 xf=540 xft=1 xc=1650 xre=0.35 xd=0.6 xcu=-0.6 hp=300 lv=0.326" },
        { "Clave",          "Perc",  "tm=2 tf=2500 td=0.08 mp=0.15 md=0.8 cl=0.12 ct=3 cto=4000 cle=0.0005 lv=0.426" },
        { "Side Stick",     "Perc",  "tm=2 tf=1650 td=0.045 mp=0.7 cl=0.6 ct=3 cto=4200 cle=0.0007 nl=0.15 nf=1 nfc=3500 nd=0.02 lv=0.571" },
        { "Conga High",     "Perc",  "tm=1 tf=330 pa=3 pd=0.01 td=0.35 mp=0.62 md=0.7 mh=0.3 cl=0.42 ct=2 cto=3000 cle=0.001 vl=0.7 rl=0.12 lv=0.367" },
        { "Conga Low",      "Perc",  "tm=1 tf=215 pa=3 pd=0.012 td=0.45 mp=0.6 md=0.7 mh=0.3 cl=0.42 ct=2 cto=2600 cle=0.0011 vl=0.7 rl=0.12 lv=0.323" },
        { "Bongo",          "Perc",  "tm=1 tf=420 pa=4 pd=0.008 td=0.18 mp=0.65 md=0.6 mh=0.25 cl=0.45 ct=2 cto=3800 cle=0.0008 rl=0.15 lv=0.426" },
        { "Wood Block",     "Perc",  "tm=2 tf=900 td=0.11 mp=0.55 cl=0.35 ct=2 cto=4000 cle=0.0008 lv=0.371" },
        { "Marimba",        "Perc",  "tm=2 tf=440 td=0.8 mp=0.3 md=0.6 cl=0.25 ct=2 cto=2000 cle=0.0012 kt=1 lv=0.186" },
        { "Bell",           "Perc",  "tm=3 tf=600 td=2.4 mp=0.5 md=0.4 cl=0.2 ct=3 cto=5000 cle=0.0008 kt=1 lv=0.24" },
        { "Tabla",          "Perc",  "tm=1 tf=300 mh=1 pa=2 pd=0.05 td=0.5 mp=0.7 md=0.5 cl=0.3 ct=2 cto=3000 cle=0.0009 lv=0.35" },
        { "Triangle",       "Perc",  "tm=3 tf=1750 td=1.6 mp=0.85 md=0.3 ms=1.15 cl=0.15 ct=3 cto=7000 cle=0.0005 gt=1 gr=0.06 lv=0.302" },
        { "Tambourine",     "Perc",  "tl=0 nl=0.55 nf=1 nfc=7000 nr=0.3 ncl=2 ncg=0.012 nd=0.2 xl=0.5 xs=1 xf=1500 xft=2 xc=6000 xd=0.25 rl=0.2 rt=0.2 lv=0.435" },
        { "Cabasa",         "Perc",  "tl=0 nl=1 nf=2 nfc=6000 nr=0.1 na=0.012 nd=0.07 ncu=0.3 rl=0.2 lv=0.343" },
        { "Timbale",        "Perc",  "tm=1 tf=400 td=0.5 mp=0.8 md=0.2 cl=0.5 ct=0 cto=3000 cle=0.0006 lv=0.329" },
        { "Agogo",          "Perc",  "tm=3 tf=900 td=0.5 ms=0.8 md=0.5 mp=0.4 cl=0.2 ct=3 cto=4000 cle=0.0006 lv=0.341" },
        // FX
        { "Zap",            "FX",    "tf=80 pa=60 pd=0.04 td=0.3 ts=0.2 lv=0.202" },
        { "Laser",          "FX",    "tw=3 tf=200 pa=48 pd=0.15 pc=0.5 td=0.4 fa=0.3 fr=1.5 fd=0.2 lp=6000 lv=0.211" },
        { "Sweep Down",     "FX",    "tl=0 nl=1 nf=1 nfc=600 nr=0.6 ne=4 ned=0.5 nd=0.8 ncu=0.2 nw=0.5 lv=0.213" },
        { "Blip",           "FX",    "tf=1200 pa=12 pd=0.004 td=0.05 lv=0.541" },
        { "Metal Hit",      "FX",    "tm=3 tf=220 tl=0.5 td=1.2 xl=0.7 xs=3 xf=180 xr=0.8 xft=0 xc=5000 xd=0.8 dr=0.3 lv=0.25" },
        { "Glitch",         "FX",    "tw=3 tf=1600 pa=-12 pd=0.01 td=0.03 cr=0.7 nl=0.5 nc=3 nf=0 nfc=4000 nd=0.04 lv=0.354" },
        { "808 Bass",       "FX",    "tf=55 pa=12 pd=0.02 td=2.6 tc=0.2 ts=0.35 dr=0.3 kt=1 gt=1 gr=0.08 pl=0 cl=0.1 ct=2 cto=1200 cle=0.0015 lv=0.335" },
        { "Sub Drop",       "FX",    "tf=40 pa=24 pd=0.6 pc=0.3 td=2.0 tc=0.1 lv=0.243" },
        { "Noise Burst",    "FX",    "tl=0 nl=1 nc=1 nf=0 nfc=12000 nd=0.12 ncu=0.4 dr=0.4 dt=2 lv=0.158" },
    };
    return s;
}

// A sound by its spec (unknown keys and values out of range are left / clamped)
inline DrumPad parse (const char* name, const char* spec)
{
    DrumPad p;
    p.name = name;
    for (const auto& tok : juce::StringArray::fromTokens (spec, " ", ""))
    {
        const int eq = tok.indexOfChar ('=');
        if (eq <= 0) continue;
        if (const auto* k = findKey (tok.substring (0, eq).toRawUTF8())) set (p, *k, tok.substring (eq + 1).getFloatValue());
    }
    return p;
}
inline int findSound (const juce::String& name) { const auto& s = sounds(); for (int i = 0; i < (int) s.size(); ++i) if (name == s[(size_t) i].name) return i; return -1; }
inline DrumPad sound (int i) { const auto& s = sounds(); i = juce::jlimit (0, (int) s.size() - 1, i); return parse (s[(size_t) i].name, s[(size_t) i].spec); }
inline DrumPad sound (const char* name) { return sound (juce::jmax (0, findSound (name))); }
inline juce::StringArray categories() { return { "Kick", "Snare", "Clap", "Hat", "Tom", "Cymbal", "Perc", "FX" }; }

struct Kit { const char* name; const char* pads[kPads]; };
inline const std::vector<Kit>& kits()
{
    static const std::vector<Kit> k {
        { "808",            { "808 Kick", "Side Stick", "808 Snare", "808 Clap", "808 Cowbell", "808 Low Tom", "808 Closed Hat", "808 Mid Tom", "Clave", "808 High Tom", "808 Open Hat", "808 Cymbal" } },
        { "909",            { "909 Kick", "Rim Shot", "909 Snare", "909 Clap", "Punch Kick", "808 Low Tom", "909 Closed Hat", "808 Mid Tom", "Pedal Hat", "808 High Tom", "909 Open Hat", "Crash" } },
        { "Minimal Techno", { "Techno Kick", "Side Stick", "Tight Snare", "Tight Clap", "Deep Kick", "Conga Low", "Tight Hat", "Conga High", "Shaker", "Wood Block", "909 Open Hat", "Ride" } },
        { "Industrial",     { "Hard Kick", "Glitch", "Electro Snare", "Big Clap", "Rumble Kick", "Electro Tom", "Dusty Hat", "Metal Hit", "Noise Burst", "Syn Tom", "808 Open Hat", "China" } },
        { "Electro",        { "Electro Kick", "Blip", "Electro Snare", "808 Clap", "808 Kick", "Electro Tom", "808 Closed Hat", "Syn Tom", "Zap", "808 High Tom", "808 Open Hat", "808 Cymbal" } },
        { "Lo-Fi",          { "Lo-Fi Kick", "Side Stick", "Brush Snare", "Snap", "Soft Kick", "808 Low Tom", "Dusty Hat", "808 Mid Tom", "Shaker", "808 High Tom", "808 Open Hat", "Ride" } },
        { "Trap",           { "808 Bass", "Rim Shot", "Tight Snare", "909 Clap", "Punch Kick", "808 Low Tom", "Tight Hat", "808 Mid Tom", "Snap", "808 High Tom", "808 Open Hat", "Crash" } },
        { "Acoustic",       { "Soft Kick", "Side Stick", "Acoustic Snare", "Tambourine", "Brush Snare", "Floor Tom", "Pedal Hat", "Rack Tom", "Cabasa", "High Tom", "909 Open Hat", "Crash" } },
        { "Percussion",     { "Conga Low", "Clave", "Bongo", "Snap", "Tabla", "Timbale", "Shaker", "Agogo", "Cabasa", "Wood Block", "Tambourine", "Triangle" } },
        { "Hard",           { "Hard Kick", "Rim Shot", "Fat Snare", "Big Clap", "Rumble Kick", "Floor Tom", "909 Closed Hat", "Rack Tom", "Pedal Hat", "High Tom", "909 Open Hat", "Splash" } },
        { "FX",             { "Zap", "Blip", "Noise Snare", "Snap", "Sub Drop", "Laser", "Dusty Hat", "Metal Hit", "Glitch", "Sweep Down", "Noise Burst", "Bell" } },
    };
    return k;
}
inline int findKit (const juce::String& name) { const auto& k = kits(); for (int i = 0; i < (int) k.size(); ++i) if (name == k[(size_t) i].name) return i; return -1; }

// how loud a sound of a kind should be (the loudest 50 ms), and the highest its peak may go: what the factory sounds and the dice are set to
constexpr float kPeakCap = 0.34f;   // (a kick, a snare, a clap and a hat at once stay under full scale)
inline float targetLoudness (const juce::String& cat, const juce::String& name = {})
{
    float t = 0.066f;   // FX
    if (name.contains ("808 Bass") || name.contains ("Sub Drop") || cat == "Kick") t = 0.106f;   // (about -19.5 dBFS: where the synth presets are)
    else if (cat == "Snare" || cat == "Tom") t = 0.074f;
    else if (cat == "Clap") t = 0.058f;
    else if (cat == "Hat" || cat == "Cymbal") t = 0.034f;
    else if (cat == "Perc") t = 0.053f;
    return t;
}
// the level of the pad for that loudness (and never above the peak cap)
inline void setLoudness (DrumPad& p, float target)
{
    float pk = 0.0f;
    const float r = loudness (p, &pk);
    if (r < 1.0e-6f) return;
    const float g = juce::jmin (target / r, kPeakCap / juce::jmax (1.0e-6f, pk));
    p.level = juce::jlimit (0.05f, 2.0f, p.level * g);
}

// A new sound of a kind, made up within what makes that kind sound right (the dice of the pad)
inline DrumPad generate (const juce::String& cat, unsigned seed)
{
    unsigned r = seed * 2654435761u + 12345u; if (r == 0u) r = 1u;
    auto u = [&r] { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return (float) ((double) (r & 0xffffff) / 16777216.0); };   // 0 .. 1
    auto range = [&u] (float lo, float hi) { return lo + (hi - lo) * u(); };
    auto logr = [&u] (float lo, float hi) { return lo * std::pow (hi / lo, u()); };
    auto pick = [&u] (int n) { return juce::jlimit (0, n - 1, (int) (u() * (float) n)); };
    DrumPad p;
    p.name = cat;
    if (cat == "Kick")
    {
        p.tMode = u() < 0.15f ? 1 : 0; p.tWave = u() < 0.7f ? 0 : 1;
        p.tFreq = range (40.0f, 62.0f); p.pAmt = range (8.0f, 48.0f); p.pDec = logr (0.006f, 0.05f); p.pCurve = range (-0.5f, 0.3f);
        p.tDec = logr (0.25f, 1.6f); p.tCurve = range (-0.3f, 0.45f); p.tShape = range (0.0f, 0.5f);
        p.punch = u() < 0.4f ? range (6.0f, 30.0f) : 0.0f; p.punchT = logr (0.001f, 0.004f);
        p.cLvl = range (0.1f, 0.5f); p.cType = pick (5); p.cTone = logr (900.0f, 6000.0f); p.cLen = logr (0.0006f, 0.004f);
        if (u() < 0.35f) { p.drive = range (0.1f, 0.6f); p.dType = pick (4); }
        p.snap = range (0.0f, 0.5f); p.mPos = range (0.0f, 0.2f); p.mDamp = 0.8f;
        p.velLevel = 0.55f;
    }
    else if (cat == "Snare")
    {
        p.tMode = u() < 0.5f ? 1 : 0; p.tWave = pick (2);
        p.tFreq = range (150.0f, 260.0f); p.pAmt = range (2.0f, 18.0f); p.pDec = logr (0.006f, 0.03f);
        p.tDec = logr (0.06f, 0.3f); p.tLvl = range (0.5f, 1.0f); p.mPos = range (0.3f, 0.7f); p.mDamp = range (0.2f, 0.6f);
        p.nLvl = range (0.5f, 0.95f); p.nColor = pick (4); p.nFilt = 1 + pick (2); p.nCut = logr (1500.0f, 8000.0f); p.nRes = range (0.0f, 0.3f);
        p.nDec = logr (0.1f, 0.4f); p.nCurve = range (-0.4f, 0.3f); p.nWidth = range (0.0f, 0.4f);
        p.cLvl = range (0.0f, 0.5f); p.cType = pick (4); p.cTone = logr (2000.0f, 6000.0f); p.cLen = logr (0.0006f, 0.003f);
        p.snap = range (0.0f, 0.5f); if (u() < 0.3f) p.drive = range (0.1f, 0.4f);
    }
    else if (cat == "Clap")
    {
        p.tLvl = 0.0f; p.nLvl = 1.0f; p.nFilt = 1; p.nCut = logr (900.0f, 2400.0f); p.nRes = range (0.1f, 0.45f);
        p.nClap = 2 + pick (4); p.nClapGap = logr (0.006f, 0.015f); p.nClapRnd = range (0.1f, 0.6f);
        p.nDec = logr (0.1f, 0.5f); p.nCurve = range (-0.4f, 0.2f); p.nWidth = range (0.1f, 0.7f);
    }
    else if (cat == "Hat")
    {
        const bool open = u() < 0.35f;
        p.tLvl = 0.0f; p.xLvl = range (0.6f, 1.0f); p.xSet = pick (2); p.xFreq = logr (180.0f, 420.0f); p.xSpread = range (0.85f, 1.2f);
        p.xFilt = 1 + pick (2); p.xCut = logr (5500.0f, 11000.0f); p.xRes = range (0.1f, 0.35f);
        p.xDec = open ? logr (0.25f, 0.6f) : logr (0.025f, 0.08f); p.xCurve = range (-0.3f, 0.1f);
        p.nLvl = range (0.1f, 0.5f); p.nFilt = 2; p.nCut = logr (6000.0f, 11000.0f); p.nDec = p.xDec * range (0.5f, 0.9f);
        p.choke = 1; p.rndLevel = 0.15f; p.velTone = 0.3f;
        p.name = open ? "Open Hat" : "Closed Hat";
    }
    else if (cat == "Tom")
    {
        p.tMode = u() < 0.6f ? 1 : 0; p.tFreq = logr (75.0f, 240.0f); p.pAmt = range (2.0f, 14.0f); p.pDec = logr (0.02f, 0.12f);
        p.tDec = logr (0.3f, 0.8f); p.mPos = range (0.15f, 0.45f); p.mDamp = range (0.4f, 0.7f);
        p.cLvl = range (0.1f, 0.45f); p.cType = 2; p.cTone = logr (1500.0f, 3000.0f); p.cLen = 0.0014f;
        p.nLvl = range (0.0f, 0.2f); p.nFilt = 0; p.nCut = 2500.0f; p.nDec = 0.1f; p.velPitch = 1.0f;
    }
    else if (cat == "Cymbal")
    {
        p.tLvl = 0.0f; p.xLvl = range (0.7f, 1.0f); p.xSet = pick (5) == 2 ? 0 : pick (5); p.xFreq = logr (200.0f, 600.0f); p.xSpread = range (0.9f, 1.5f); p.xRing = range (0.0f, 0.8f);
        p.xFilt = 1 + pick (2); p.xCut = logr (3500.0f, 7000.0f); p.xRes = range (0.05f, 0.3f); p.xDec = logr (0.8f, 3.0f); p.xCurve = range (-0.5f, -0.1f);
        p.nLvl = range (0.2f, 0.6f); p.nFilt = 2; p.nCut = logr (4000.0f, 9000.0f); p.nDec = p.xDec * range (0.5f, 0.9f); p.nCurve = -0.4f; p.nWidth = range (0.3f, 0.8f);
        p.choke = 2;
    }
    else if (cat == "Perc")
    {
        const int kind = pick (4);
        if (kind == 0) { p.tMode = 1; p.tFreq = logr (200.0f, 450.0f); p.tDec = logr (0.15f, 0.5f); p.mPos = range (0.5f, 0.8f); p.mHarm = range (0.0f, 0.6f); }
        else if (kind == 1) { p.tMode = 2; p.tFreq = logr (600.0f, 2600.0f); p.tDec = logr (0.04f, 0.2f); p.mPos = u(); }
        else if (kind == 2) { p.tMode = 3; p.tFreq = logr (500.0f, 1800.0f); p.tDec = logr (0.3f, 1.5f); p.mPos = u(); }
        else { p.tLvl = 0.0f; p.xLvl = 1.0f; p.xSet = 2; p.xFreq = logr (400.0f, 800.0f); p.xFilt = 1; p.xCut = p.xFreq * 3.0f; p.xRes = 0.35f; p.xDec = logr (0.15f, 0.6f); p.xCurve = -0.5f; }
        p.pAmt = range (0.0f, 4.0f); p.pDec = 0.01f; p.cLvl = range (0.15f, 0.5f); p.cType = pick (4); p.cTone = logr (2500.0f, 6000.0f); p.cLen = logr (0.0005f, 0.0015f);
        p.rndLevel = 0.15f;
    }
    else   // FX
    {
        p.tWave = pick (4); p.tFreq = logr (60.0f, 1500.0f); p.pAmt = range (-24.0f, juce::jmin (72.0f, 12.0f * std::log2 (12000.0f / p.tFreq)));   // (never starts above 12 kHz) p.pDec = logr (0.005f, 0.4f); p.pCurve = range (-0.5f, 0.5f);
        p.tDec = logr (0.05f, 1.5f); p.fmAmt = u() < 0.5f ? range (0.1f, 0.7f) : 0.0f; p.fmRatio = logr (0.5f, 8.0f); p.fmDec = logr (0.02f, 0.5f);
        if (u() < 0.5f) { p.nLvl = range (0.2f, 0.8f); p.nColor = pick (4); p.nFilt = pick (3); p.nCut = logr (300.0f, 9000.0f); p.nRes = range (0.0f, 0.7f); p.nFEnv = range (-4.0f, 4.0f); p.nFDec = logr (0.02f, 0.6f); p.nDec = logr (0.05f, 1.0f); }
        if (u() < 0.4f) p.crush = range (0.2f, 0.8f);
        if (u() < 0.4f) { p.drive = range (0.2f, 0.8f); p.dType = pick (4); }
    }
    clamp (p);
    setLoudness (p, targetLoudness (cat));
    return p;
}

// The same sound, a little different: every dial that is used moves by up to `amount` of its range (choices stay)
inline DrumPad mutate (const DrumPad& src, float amount, unsigned seed)
{
    DrumPad p = src;
    unsigned r = seed * 2246822519u + 777u; if (r == 0u) r = 1u;
    auto u11 = [&r] { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return (float) ((double) (r & 0xffffff) / 8388608.0 - 1.0); };
    for (const auto& k : keys())
    {
        if (k.f == nullptr || std::strcmp (k.section, "PLAY") == 0) continue;
        if (std::strcmp (k.key, "tl") == 0 || std::strcmp (k.key, "nl") == 0 || std::strcmp (k.key, "xl") == 0 || std::strcmp (k.key, "cl") == 0)
            if (get (p, k) == 0.0f) continue;   // (a part that is off stays off)
        const float n = toNorm (k, get (p, k)) + amount * 0.5f * u11();
        set (p, k, fromNorm (k, n));
    }
    clamp (p);
    float pk0 = 0.0f;   // (as loud as the sound it came from)
    const float was = loudness (src, &pk0);
    setLoudness (p, was);
    return p;
}

// The kit a new drum synth starts with, and the kit of a name
inline void applyKit (std::array<DrumPad, kPads>& pads, int kit)
{
    const auto& k = kits()[(size_t) juce::jlimit (0, (int) kits().size() - 1, kit)];
    for (int i = 0; i < kPads; ++i) pads[(size_t) i] = sound (k.pads[i]);
}
} // namespace drum
} // namespace tk
