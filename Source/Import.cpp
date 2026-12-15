#include "Import.h"
#include "Effects.h"
#include "FxCmd.h"
#include <cmath>
#include <array>
#include <map>
#include <algorithm>

namespace tk
{
namespace
{
void setFx (Cell& c, char fx, int val)
{
    if (c.fx != 0) return;
    c.fx = fx;
    c.fxVal = juce::jlimit (0, 255, val);
}

void commit (Song& song, const juce::String& title, float bpm, int lpb, int ticks, int numTracks,
             std::vector<Pattern>&& patterns, std::vector<int>&& order, std::vector<Instrument>&& instruments,
             const std::vector<juce::String>& names, const std::vector<float>& vols)
{
    song.title = title.isEmpty() ? "Untitled" : title;
    song.notes = {};   // (the notes of the song that was open before do not belong to the imported one)
    song.bpm = juce::jlimit (20.0f, 400.0f, bpm);
    song.lpb = juce::jlimit (1, 32, lpb);
    song.ticks = juce::jlimit (1, 32, ticks);
    song.numTracks = juce::jlimit (1, kMaxTracks, numTracks);
    song.masterVol = 0.8f;
    song.resetTrackNames();
    for (auto& s : song.masterFx) s = EffectSlot {};
    for (int t = 0; t < kMaxTracks; ++t)
    {
        if (t < (int) names.size() && names[(size_t) t].isNotEmpty()) song.tracks[t].name = names[(size_t) t];
        if (t < (int) vols.size()) song.tracks[t].vol = vols[(size_t) t];
    }
    if (patterns.empty()) patterns.emplace_back (64);
    if (order.empty()) order.push_back (0);
    for (auto& o : order) o = juce::jlimit (0, (int) patterns.size() - 1, o);
    if (instruments.empty()) instruments.push_back (Instrument {});
    song.patterns = std::move (patterns);
    song.order = std::move (order);
    song.orderB.clear();
    song.instruments = std::move (instruments);
}

void makeSampler (Instrument& in, juce::AudioBuffer<float>&& buf, double rate, int root, float gain)
{
    in.type = Instrument::Sampler;
    in.sample = std::move (buf);
    in.sampleRate = rate > 0.0 ? rate : 44100.0;
    in.rootNote = juce::jlimit (0, 127, root);
    in.gain = juce::jlimit (0.0f, 2.0f, gain);
    in.attack = 0.0f;
    in.sustain = 1.0f;
    in.release = 0.03f;
    in.source = {};
}

} // namespace
} // namespace tk

#include "RenoiseImport.h"
#include "ModuleLoad.h"
#include "ModuleConvert.h"

namespace tk
{
bool importRenoise (const juce::File& file, Song& song, juce::String& err) { return importRenoiseSong (file, song, err); }

bool isModuleFile (const juce::File& file) { return file.hasFileExtension ("mod;xm;it") || file.getFileName().startsWithIgnoreCase ("mod."); }

bool importModule (const juce::File& file, Song& song, juce::String& err, ImportReport* report)
{
    juce::MemoryBlock mb;
    if (file.getSize() > 512 * 1024 * 1024 || ! file.loadFileAsData (mb)) { err = "Could not read " + file.getFileName(); return false; }
    return importModule (mb.getData(), mb.getSize(), file.getFileNameWithoutExtension(), song, err, report);
}

bool importModule (const void* data, size_t size, const juce::String& name, Song& song, juce::String& err, ImportReport* report)
{
    modimp::Module m;
    ImportReport own;
    m.rep = report != nullptr ? report : &own;
    const modimp::Bytes b (data, size);
    const bool ok = b.is (0, "IMPM") ? modimp::loadIt (b, m, err) : b.is (0, "Extended Module: ") ? modimp::loadXm (b, m, err) : modimp::loadMod (b, m, err);
    if (! ok) { err = "Could not open " + name + ": " + err; return false; }
    m.rep->kind = m.kind;
    if (! modimp::Converter (m).run (song, name)) return false;
    if (const auto l = m.rep->lines(); ! l.isEmpty()) song.notes << "\n\nNot, or not quite, as it was in the module:\n- " << l.joinIntoString ("\n- ");   // (so that it is still known after saving)
    return true;
}

//==============================================================================
// MadTracker 2 (format as documented by OpenMPT's MT2 loader)
namespace
{
struct Reader
{
    const juce::uint8* d = nullptr;
    size_t n = 0, pos = 0;
    bool bad = false;

    size_t left() const { return pos < n ? n - pos : 0; }
    juce::uint32 u8() { if (pos + 1 > n) { bad = true; pos = n; return 0; } return d[pos++]; }
    juce::uint32 u16() { const auto a = u8(); const auto b = u8(); return a | (b << 8); }
    juce::uint32 u32() { const auto a = u16(); const auto b = u16(); return a | (b << 16); }
    void skip (size_t k) { if (k > left()) { bad = true; pos = n; } else pos += k; }
    Reader chunk (size_t k)
    {
        if (k > left()) { bad = true; k = left(); }
        Reader r;
        r.d = d + pos; r.n = k;
        pos += k;
        return r;
    }
    juce::String str (size_t k)
    {
        if (k > left()) { bad = true; k = left(); }
        juce::String s;
        for (size_t i = 0; i < k; ++i)
        {
            const auto c = d[pos + i];
            if (c == 0) break;
            s += juce::String::charToString ((juce::juce_wchar) c);
        }
        pos += k;
        return s;
    }
    double f64()
    {
        juce::uint64 v = u32();
        v |= (juce::uint64) u32() << 32;
        double r;
        std::memcpy (&r, &v, 8);
        return r;
    }
    juce::String cstr()
    {
        juce::String s;
        while (left() > 0) { const auto c = u8(); if (c == 0) break; s += juce::String::charToString ((juce::juce_wchar) c); }
        return s;
    }
};

struct Mt2Sample
{
    juce::String name, external;
    juce::uint32 length = 0, freq = 44100, loopStart = 0, loopEnd = 0, volume = 32768;
    int depth = 1, channels = 1, flags = 0, loopType = 0, note = 49;
    bool present = false;
    juce::AudioBuffer<float> buf;
};

// MT2 sample data is delta coded; stereo is stored as two planes with the right one relative to the left.
void decodeMt2Sample (Reader& r, Mt2Sample& s)
{
    const bool wide = s.depth > 1, stereo = s.channels > 1;
    const int frames = (int) (s.length / (wide ? 2u : 1u) / (stereo ? 2u : 1u));
    const int nc = stereo ? 2 : 1;
    std::vector<int> plane[2];
    for (int c = 0; c < nc; ++c)
    {
        plane[c].resize ((size_t) frames);
        int acc = 0;
        for (int i = 0; i < frames; ++i)
        {
            if (wide) acc = (juce::int16) (acc + (juce::int16) r.u16());
            else acc = (juce::int8) (acc + (juce::int8) r.u8());
            plane[c][(size_t) i] = acc;
        }
    }
    if (stereo)
        for (int i = 0; i < frames; ++i)
        {
            const int sum = plane[0][(size_t) i] + plane[1][(size_t) i];
            plane[1][(size_t) i] = wide ? (int) (juce::int16) sum : (int) (juce::int8) sum;
        }
    s.buf.setSize (nc, frames);
    const float scale = wide ? 1.0f / 32768.0f : 1.0f / 128.0f;
    for (int c = 0; c < nc; ++c)
        for (int i = 0; i < frames; ++i)
            s.buf.setSample (c, i, (float) plane[c][(size_t) i] * scale);
}

void convertMt2Cell (Cell& c, int note, int instr, int vol, int pan, int fxcmd, int p1, int p2, int ticks)
{
    if (note) c.note = note > 96 ? kNoteOff : note + 11;
    if (instr) c.inst = instr - 1;
    if (vol >= 0x10 && vol <= 0x90) c.vol = vol - 0x10;

    (void) ticks;
    // Set volume: on a note it is the volume column (the effect column stays free), without one it is the C command (the sounding note changes)
    auto setVolume = [&] (int v64)
    {
        if (c.note >= 0) { if (c.vol == kNone) c.vol = juce::jlimit (0, 128, v64 * 2); }
        else setFx (c, 'C', juce::jmin (64, v64));
    };

    // The FastTracker commands (fxcmd 00: the command number in the second byte, its parameter in the first) are the commands of the effect column as they are:
    // 0..9 and 10 = A ... 35 = Z in the numbering of FastTracker 2 (G = 16, H = 17, K = 20, L = 21, P = 25, R = 27, T = 29, X = 33).
    auto modFx = [&] (int cmd, int param)
    {
        if (cmd < 0 || cmd > 35) return;
        const char letter = cmd < 10 ? (char) ('0' + cmd) : (char) ('A' + cmd - 10);
        if (letter == 'C') setVolume (param);
        else if (letter == '0') { if (param != 0) setFx (c, '0', param); }
        else setFx (c, letter, param);
    };

    // The slide speeds of MadTracker's own commands: X halftones per tick + Y/256 of one, in 1/16 semitone
    const int slide = juce::jmin (255, (p2 << 4) | (p1 >> 4));
    if (fxcmd || p1 || p2)
        switch (fxcmd)
        {
            case 0x00: modFx (p2, p1); break;
            case 0x01: setFx (c, '1', slide); break;
            case 0x02: setFx (c, '2', slide); break;
            case 0x03: setFx (c, '3', slide); break;                                                          // glissando: slides to the note of the cell
            case 0x04: setFx (c, '4', (juce::jmin (15, (p2 + 8) / 16) << 4) | juce::jmin (15, (p1 + 8) / 16)); break;   // vibrato: speed, depth (rescaled to 0..F)
            case 0x07: setFx (c, '7', (juce::jmin (15, (p2 + 8) / 16) << 4) | juce::jmin (15, (p1 + 8) / 16)); break;   // tremolo
            case 0x08: if (p1) setFx (c, '8', p1); break;
            case 0x09: setFx (c, '9', p1); break;
            case 0x0C: setVolume (p2 / 2); break;
            case 0x1D: setFx (c, 'T', (juce::jmax (0, (p1 & 15) - 1) << 4) | juce::jmax (0, (p1 >> 4) - 1)); break;   // gapper (off X ticks, on Y ticks) = tremor
            case 0x9D: if (p1 && c.fx == 0) { fxc::setDelay (c, juce::jmin (p1, 15)); } break;
            default: break;
        }
    if (pan) setFx (c, '8', pan);
}
} // namespace

bool importMadTracker (const juce::File& file, Song& song, juce::String& err)
{
    juce::MemoryBlock mb;
    if (! file.loadFileAsData (mb) || mb.getSize() < 400) { err = "Could not read " + file.getFileName(); return false; }
    Reader f;
    f.d = static_cast<const juce::uint8*> (mb.getData());
    f.n = mb.getSize();

    if (f.str (4) != "MT20") { err = "Not a MadTracker 2 module: " + file.getFileName(); return false; }
    f.skip (4); // user id
    const int version = (int) f.u16();
    f.skip (32);
    const auto songName = f.str (64);
    const int numOrders = (int) f.u16();
    f.u16(); // restart position
    const int numPatterns = (int) f.u16();
    const int numChannels = (int) f.u16();
    const int samplesPerTick = (int) f.u16();
    const int tpl = (int) f.u8();
    const int lpb = (int) f.u8();
    const auto flags = f.u32();
    const int numInstruments = (int) f.u16();
    const int numSamples = (int) f.u16();
    if (version < 0x200 || version >= 0x300 || numChannels < 1 || numChannels > 64 || numOrders > 256
        || numInstruments > 255 || numSamples > 255 || f.bad)
    {
        err = "Unsupported MadTracker file version";
        return false;
    }
    const int ticks = juce::jlimit (1, 31, tpl);

    int orders[256];
    for (auto& o : orders) o = (int) f.u8();

    const bool hasDrums = f.u16() != 0;
    Reader drumData = f.chunk (hasDrums ? 274 : 0);
    Reader extra = f.chunk (f.u32());
    const int channelsNoDrums = numChannels;
    const int totalChannels = numChannels + (hasDrums ? 8 : 0);

    // ---- patterns
    std::vector<Pattern> patterns;
    for (int pat = 0; pat < numPatterns && ! f.bad; ++pat)
    {
        const int numRows = (int) f.u16();
        Reader ch = f.chunk ((f.u32() + 1) & ~1u);
        Pattern p (numRows > 0 ? juce::jmin (numRows, 512) : 64);
        if (numRows > 0)
        {
            auto put = [&] (int row, int chn, int note, int instr, int vol, int pan, int fxc, int p1, int p2)
            {
                if (row < p.numRows && chn < kMaxTracks) convertMt2Cell (p.at (row, chn), note, instr, vol, pan, fxc, p1, p2, ticks);
            };
            if (flags & 1)
            {
                int row = 0, chn = 0;
                while (ch.left() > 0 && ! ch.bad)
                {
                    int info = (int) ch.u8(), repeat = 0;
                    if (info == 0xFF) { repeat = (int) ch.u8(); info = (int) ch.u8(); }
                    if (info & 0x7F)
                    {
                        int v[7] = { 0, 0, 0, 0, 0, 0, 0 };
                        for (int b = 0; b < 7; ++b)
                            if (info & (1 << b)) v[b] = (int) ch.u8();
                        for (int k = 0; k <= repeat && row + k < numRows; ++k)
                            put (row + k, chn, v[0], v[1], v[2], v[3], v[4], v[5], v[6]);
                    }
                    row += repeat + 1;
                    while (row >= numRows) { row -= numRows; ++chn; }
                    if (chn >= channelsNoDrums) break;
                }
            }
            else
            {
                for (int row = 0; row < numRows; ++row)
                    for (int chn = 0; chn < channelsNoDrums; ++chn)
                    {
                        const int v0 = (int) ch.u8(), v1 = (int) ch.u8(), v2 = (int) ch.u8(), v3 = (int) ch.u8(),
                                  v4 = (int) ch.u8(), v5 = (int) ch.u8(), v6 = (int) ch.u8();
                        put (row, chn, v0, v1, v2, v3, v4, v5, v6);
                    }
            }
        }
        patterns.push_back (std::move (p));
    }
    if (f.bad || patterns.empty()) { err = "The MadTracker file is truncated or damaged"; return false; }

    std::vector<int> order;
    for (int i = 0; i < numOrders; ++i) order.push_back (juce::jmin (orders[i], (int) patterns.size() - 1));

    // ---- extra chunks: tempo, track names and volumes, pattern names
    double tempoSamples = samplesPerTick;
    std::vector<juce::String> names ((size_t) totalChannels);
    std::vector<float> vols;
    int numVST = 0;
    struct Mt2Vst { juce::String dll; juce::uint32 fxID = 0; int track = 0; juce::MemoryBlock state; };
    std::vector<Mt2Vst> vsts;
    juce::String artist, message;   // the text MadTracker keeps in the file besides the title: the artist ("SUM") and the song message ("MSG")
    auto cleanText = [] (const juce::String& s)   // line ends of MadTracker (CR LF) -> one line end, no other control characters
    {
        juce::String out;
        for (auto ch : s.replace ("\r\n", "\n").replace ("\r", "\n"))
            if (ch == '\n' || ch == '\t' || ch >= 32) out += juce::String::charToString (ch);
        return out.trimEnd();
    };
    while (extra.left() >= 8)
    {
        const auto id = extra.str (4);
        const auto len = extra.u32();
        Reader c = extra.chunk (len);
        if (id == "BPM+") { const double d = c.f64(); if (d > 1.0e-8) tempoSamples = d; }
        else if (id == "SUM")
        {
            c.skip (6);                                           // which fields the summary holds
            artist = cleanText (c.cstr()).trim();
            if (artist == "Unregistered") artist = {};            // (what an unregistered MadTracker writes)
        }
        else if (id == "MSG")
        {
            c.skip (1);                                           // show the message on startup
            message = cleanText (c.str (c.left()));
        }
        else if (id == "TRKS")
        {
            c.skip (2);
            for (int t = 0; t < channelsNoDrums && c.left() >= 1030; ++t)
            {
                vols.push_back (juce::jlimit (0.0f, 1.0f, (float) c.u16() / 32768.0f * 0.8f));
                c.skip (1028);
            }
        }
        else if (id == "TRKL")
            for (int t = 0; t < channelsNoDrums && c.left() > 0; ++t) names[(size_t) t] = c.cstr();
        else if (id == "PATN")
            for (size_t i = 0; i < patterns.size() && c.left() > 0; ++i) patterns[i].name = c.cstr();
        else if (id == "VST2")
        {
            // the plug-ins of the song: 128 bytes of description (+ 64 bytes of automation map from version 2.50), then the state of the plug-in
            numVST = (int) c.u32();
            for (int k = 0; k < numVST && k < 64 && c.left() >= 128 && ! c.bad; ++k)
            {
                Mt2Vst v;
                v.dll = c.str (64);
                c.skip (28);                         // program name
                v.fxID = c.u32();
                c.skip (8);                          // version, program number
                const bool useChunks = c.u8() != 0;
                v.track = (int) c.u8();              // the track an effect sits on (a number past the last track: the master)
                c.skip (1 + 17);                     // pan, reserved
                const juce::uint32 count = c.u32();
                if (version >= 0x250) c.skip (64);
                const size_t bytes = useChunks ? (size_t) count : (size_t) count * 4;
                Reader data = c.chunk (bytes);
                if (c.bad) break;
                // the state in the form the plug-in host of this program reads it: 3 = a program chunk (what MadTracker saves), 2 = the parameter values
                {
                    juce::MemoryOutputStream o (v.state, false);
                    o.writeByte (useChunks ? 3 : 2);
                    if (! useChunks) o.writeInt ((int) count);
                    o.write (data.d, data.n);
                }
                vsts.push_back (std::move (v));
            }
        }
    }
    float bpm = 125.0f;
    if (tempoSamples > 1.0) bpm = (float) (44100.0 * 60.0 / (ticks * juce::jlimit (1, 32, lpb) * tempoSamples));

    // ---- drum tracks
    int drumSample[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
    if (hasDrums)
    {
        const int numDrumPatterns = (int) drumData.u16();
        for (auto& s : drumSample) s = (int) drumData.u16();
        int drumOrder[256];
        for (auto& o : drumOrder) o = (int) drumData.u8();

        std::vector<std::vector<int>> drumPats;
        for (int dp = 0; dp < numDrumPatterns && ! f.bad; ++dp)
        {
            const int rows = (int) f.u16();
            Reader c = f.chunk ((size_t) rows * 32);
            std::vector<int> bytes;
            while (c.left() > 0) bytes.push_back ((int) c.u8());
            drumPats.push_back (std::move (bytes));
        }
        std::vector<int> patMap (patterns.size(), -1);
        for (int ord = 0; ord < numOrders; ++ord)
        {
            const int dp = drumOrder[ord];
            if (dp >= (int) drumPats.size() || orders[ord] >= (int) patterns.size()) continue;
            int writePat = orders[ord];
            if (patMap[(size_t) writePat] < 0) patMap[(size_t) writePat] = dp;
            else if (patMap[(size_t) writePat] != dp)
            {
                patterns.push_back (patterns[(size_t) writePat]); // this pattern was used with another drum pattern
                patMap.push_back (dp);
                writePat = (int) patterns.size() - 1;
                order[(size_t) ord] = writePat;
            }
            auto& pat = patterns[(size_t) writePat];
            const auto& bytes = drumPats[(size_t) dp];
            for (int row = 0; row < pat.numRows; ++row)
                for (int d = 0; d < 8; ++d)
                {
                    const size_t at = ((size_t) row * 8 + (size_t) d) * 4;
                    if (at + 1 >= bytes.size() || channelsNoDrums + d >= kMaxTracks) continue;
                    Cell& c = pat.at (row, channelsNoDrums + d);
                    c = Cell {};
                    if (bytes[at] & 0x80)
                    {
                        c.note = 60;
                        c.inst = numInstruments + d;
                        c.vol = juce::jmin (128, bytes[at + 1]);
                        if (const int delay = bytes[at] & 0x1F) fxc::setDelay (c, juce::jmin (delay, 15));
                    }
                }
        }
        for (int d = 0; d < 8; ++d) names[(size_t) (channelsNoDrums + d)] = "Drum " + juce::String (d + 1);
    }

    // ---- automation envelopes (skipped)
    if (flags & 2)
    {
        const int numEnv = (hasDrums && (flags & 8) ? totalChannels : channelsNoDrums) + (version >= 0x250 ? numVST : 0) + ((flags & 0x10) ? 1 : 0);
        for (int pat = 0; pat < numPatterns; ++pat)
            for (int env = 0; env < numEnv && f.left() >= 4; ++env)
            {
                juce::uint32 fl;
                if (version >= 0x203) { fl = f.u32(); f.skip (4); } else { fl = f.u16(); f.skip (2); }
                while (fl != 0) { if (fl & 1) f.skip (4 + 4 * 64); fl >>= 1; }
            }
    }

    // ---- instruments (headers only; sample groups follow the sample headers)
    struct Mt2Instr { juce::String name; bool hasData = false; int numSamples = 0; int groupMap[96] = {}; int flags = 0; int vst = -1; };
    std::vector<Mt2Instr> instrs;
    for (int i = 0; i < 255 && ! f.bad; ++i)
    {
        Mt2Instr mi;
        mi.name = f.str (32);
        juce::uint32 len = f.u32();
        if (len == 32) len += 108 + 72 * 4;
        if (version > 0x201 && len) len += 4;
        Reader c = f.chunk (len);
        if (len)
        {
            mi.hasData = true;
            mi.numSamples = (int) c.u16();
            for (auto& g : mi.groupMap) g = (int) c.u8();
            c.skip (4 + 2 + 2);
            if (version >= 0x201) mi.flags = (int) c.u16();
            // the envelopes (volume, panning, pitch, filter: 72 bytes each, the ones that are switched on), then the synth part with the plug-in
            juce::uint32 envMask = 3;
            if (version >= 0x202) envMask = c.u32();
            for (int e = 0; e < 4; ++e)
                if (envMask & (1u << e)) c.skip (72);
            if (mi.flags != 0 && c.left() >= 32 && ! c.bad)
            {
                c.skip (8);
                mi.vst = (int) (juce::int8) c.u8();   // the VST slot of a VSTi (a negative number is a MIDI device)
            }
        }
        if (i < numInstruments) instrs.push_back (std::move (mi));
    }

    // ---- sample headers
    std::vector<Mt2Sample> samples ((size_t) numSamples);
    for (int i = 0; i < 256 && ! f.bad; ++i)
    {
        const auto name = f.str (32);
        const auto len = f.u32();
        Reader c = f.chunk (len);
        if (i >= numSamples) continue;
        auto& s = samples[(size_t) i];
        s.name = name;
        if (len < 26) continue;
        s.present = true;
        s.length = c.u32();
        s.freq = c.u32();
        s.depth = (int) c.u8();
        s.channels = (int) c.u8();
        s.flags = (int) c.u8();
        s.loopType = (int) c.u8();
        s.loopStart = c.u32();
        s.loopEnd = c.u32();
        s.volume = c.u16();
        c.skip (1);
        s.note = (juce::int8) c.u8();
    }

    // ---- sample groups
    struct Group { int sample = 0, vol = 128; };
    std::vector<std::vector<Group>> groups (instrs.size());
    for (size_t i = 0; i < instrs.size(); ++i)
        if (instrs[i].hasData)
            for (int g = 0; g < instrs[i].numSamples && ! f.bad; ++g)
            {
                Group gr;
                gr.sample = (int) f.u8();
                gr.vol = (int) f.u8();
                f.skip (6);
                groups[i].push_back (gr);
            }

    // ---- sample data
    for (auto& s : samples)
    {
        if (! s.present) continue;
        if (s.flags & 5)
        {
            const auto fnSize = f.u32();
            f.skip (12);
            s.external = f.str (fnSize);
        }
        else if (s.length > 0 && s.length <= f.left())
            decodeMt2Sample (f, s);
        else if (s.length > 0)
        {
            err = "The MadTracker file is truncated (sample data)";
            return false;
        }
    }

    auto fillFrom = [&] (Instrument& in, Mt2Sample& s, float groupVol, bool drum)
    {
        if (s.buf.getNumSamples() == 0 && s.external.isNotEmpty())
        {
            Instrument tmp;
            // External samples are stored as paths, usually relative to the song ("..\Samples\Drums\Kick.wav").
            const auto ext = s.external.replaceCharacter ('\\', '/');
            juce::Array<juce::File> candidates;
            if (juce::File::isAbsolutePath (ext)) candidates.add (juce::File (ext));
            else candidates.add (file.getParentDirectory().getChildFile (ext));
            candidates.add (file.getSiblingFile (ext.fromLastOccurrenceOf ("/", false, false)));
            for (auto path : candidates)
                if (pathMayBeOpened (path.getFullPathName()) && path.existsAsFile() && tmp.loadSource (path.getFullPathName()))   // (0.3.262: no other computer of the network)
                {
                    s.buf = std::move (tmp.sample);
                    s.freq = (juce::uint32) tmp.sampleRate;
                    break;
                }
            if (s.buf.getNumSamples() == 0) // last resort: look for the file name under the Samples folder next to Songs
            {
                const auto root = file.getParentDirectory().getParentDirectory().getChildFile ("Samples");
                const auto hits = root.findChildFiles (juce::File::findFiles, true, ext.fromLastOccurrenceOf ("/", false, false));
                if (! hits.isEmpty() && tmp.loadSource (hits.getFirst().getFullPathName()))
                {
                    s.buf = std::move (tmp.sample);
                    s.freq = (juce::uint32) tmp.sampleRate;
                }
            }
        }
        if (s.buf.getNumSamples() == 0) return;
        juce::AudioBuffer<float> copy;
        copy.makeCopyOf (s.buf); // drum instruments may share a sample
        makeSampler (in, std::move (copy), (double) s.freq, drum ? 60 : s.note + 11,
                     0.5f * juce::jlimit (0.0f, 2.0f, (float) s.volume / 32768.0f) * groupVol);
        if (s.loopType != 0 && s.loopEnd > s.loopStart)
        {
            in.loopStart = (int) juce::jmin (s.loopStart, (juce::uint32) in.sample.getNumSamples());
            in.loopEnd = (int) juce::jmin (s.loopEnd, (juce::uint32) in.sample.getNumSamples());
        }
    };

    // A plug-in of the song as a reference that remembers which plug-in it was (file name and id) and the sound that was set in it. The program
    // finds the plug-in on this computer when the song is opened (a 32-bit VST2 such as Serum.dll works through the 32-bit bridge).
    auto vstRef = [&] (const Mt2Vst& v, bool instrument)
    {
        const auto file = v.dll.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false);
        const auto plugName = file.endsWithIgnoreCase (".dll") ? file.dropLastCharacters (4) : file;
        juce::XmlElement e ("PLUGIN");
        e.setAttribute ("name", plugName);
        e.setAttribute ("format", "VST");
        e.setAttribute ("uid", juce::String::toHexString ((int) v.fxID));
        e.setAttribute ("manufacturer", juce::String());
        e.setAttribute ("dll", file);
        if (instrument) e.setAttribute ("instrument", "1");
        PluginRef r;
        r.desc = e.toString (juce::XmlElement::TextFormat().singleLine().withoutHeader());
        r.name = plugName;
        r.state = v.state;
        r.remote = true;   // not looked up yet: see MainComponent::resolveLocalPlugin
        return r;
    };
    std::vector<char> vstIsInstrument (vsts.size(), 0);

    std::vector<Instrument> instruments, extraInstruments;
    std::vector<std::array<int, 96>> keyInst (instrs.size()); // per instrument and key: the instrument slot that plays it (-1 = this one)
    for (auto& a : keyInst) a.fill (-1);
    for (size_t i = 0; i < instrs.size(); ++i)
    {
        Instrument in;
        in.name = instrs[i].name.isEmpty() ? "Instrument " + juce::String ((int) i + 1) : instrs[i].name;
        // Flag 4 marks plug-in / built-in-synth instruments: they carry no sample groups, or (VSTi) a junk count. A few sample-based ones have
        // the flag too, with a small group count. An instrument without any data is simply empty (it must not borrow sample number i).
        const bool vstSlot = instrs[i].hasData && (instrs[i].flags & 4) && ! (instrs[i].numSamples >= 1 && instrs[i].numSamples <= 16)
                             && instrs[i].vst >= 0 && instrs[i].vst < (int) vsts.size() && vsts[(size_t) instrs[i].vst].dll.isNotEmpty();
        if (vstSlot)
        {
            // A VSTi becomes a plug-in instrument
            in.type = Instrument::Plugin;
            in.plugin = vstRef (vsts[(size_t) instrs[i].vst], true);
            vstIsInstrument[(size_t) instrs[i].vst] = 1;
        }
        else if (instrs[i].hasData && (! (instrs[i].flags & 4) || (instrs[i].numSamples >= 1 && instrs[i].numSamples <= 16)))
        {
            int sampleIdx = -1;
            float gv = 1.0f;
            {
                // The keyboard is split over several sample groups (a drum kit, a multi-sampled instrument): the group on C-4 stays in
                // this slot, every other group becomes an extra instrument and the notes in the patterns are redirected to it.
                int g = instrs[i].groupMap[48] < instrs[i].numSamples ? instrs[i].groupMap[48] : -1;
                for (int k = 0; k < 96 && g < 0; ++k)
                    if (instrs[i].groupMap[k] < instrs[i].numSamples) g = instrs[i].groupMap[k];
                if (g >= 0 && g < (int) groups[i].size()) { sampleIdx = groups[i][(size_t) g].sample; gv = (float) groups[i][(size_t) g].vol / 128.0f; }
                else sampleIdx = -1;

                std::map<int, int> extraSlot; // group -> instrument slot
                for (int k = 0; k < 96; ++k)
                {
                    const int gk = instrs[i].groupMap[k];
                    if (gk == g || gk >= instrs[i].numSamples || gk >= (int) groups[i].size()) continue;
                    auto it = extraSlot.find (gk);
                    if (it == extraSlot.end())
                    {
                        int slot = -1;
                        const int si = groups[i][(size_t) gk].sample;
                        if (si >= 0 && si < numSamples && numInstruments + (hasDrums ? 8 : 0) + (int) extraInstruments.size() < kMaxInstruments)
                        {
                            Instrument ex;
                            ex.name = in.name + " (" + samples[(size_t) si].name.trim() + ")";
                            fillFrom (ex, samples[(size_t) si], (float) groups[i][(size_t) gk].vol / 128.0f, false);
                            if (ex.sample.getNumSamples() > 0)
                            {
                                slot = numInstruments + (hasDrums ? 8 : 0) + (int) extraInstruments.size();
                                extraInstruments.push_back (std::move (ex));
                            }
                        }
                        it = extraSlot.emplace (gk, slot).first;
                    }
                    keyInst[i][(size_t) k] = it->second;
                }
            }
            if (sampleIdx >= 0 && sampleIdx < numSamples) fillFrom (in, samples[(size_t) sampleIdx], gv, false);
        }
        instruments.push_back (std::move (in));
    }
    if (hasDrums)
        for (int d = 0; d < 8; ++d)
        {
            Instrument in;
            in.name = "Drum " + juce::String (d + 1);
            if (drumSample[d] < numSamples) fillFrom (in, samples[(size_t) drumSample[d]], 1.0f, true);
            instruments.push_back (std::move (in));
        }
    for (auto& ex : extraInstruments) instruments.push_back (std::move (ex));
    if ((int) instruments.size() > kMaxInstruments) instruments.resize ((size_t) kMaxInstruments);
    for (auto& pat : patterns) // redirect notes to the sample group that sits on their key
        for (int r = 0; r < pat.numRows; ++r)
            for (int t = 0; t < channelsNoDrums && t < kMaxTracks; ++t)
            {
                Cell& c = pat.at (r, t);
                if (c.note < 0 || c.inst < 0 || c.inst >= (int) keyInst.size()) continue;
                const int k = c.note - 12;
                if (k >= 0 && k < 96 && keyInst[(size_t) c.inst][(size_t) k] >= 0) c.inst = keyInst[(size_t) c.inst][(size_t) k];
            }

    // MadTracker keeps the name of an instrument whose sample was deleted, but it does not list such a slot (only instruments that hold a
    // sample or a plug-in). Leave them out here as well, so the list is the one MadTracker shows; the notes in the patterns are renumbered.
    {
        const size_t n = instruments.size();
        std::vector<char> keep (n, 0);
        for (size_t i = 0; i < n; ++i)
            keep[i] = instruments[i].sample.getNumSamples() > 0 || (i < instrs.size() && instrs[i].hasData);
        for (auto& pat : patterns)
            for (int r = 0; r < pat.numRows; ++r)
                for (int t = 0; t < kMaxTracks; ++t)
                {
                    const int ci = pat.at (r, t).inst;
                    if (ci >= 0 && ci < (int) n) keep[(size_t) ci] = 1;
                }
        std::vector<int> remap (n, -1);
        std::vector<Instrument> kept;
        for (size_t i = 0; i < n; ++i)
            if (keep[i]) { remap[i] = (int) kept.size(); kept.push_back (std::move (instruments[i])); }
        if (! kept.empty())
        {
            for (auto& pat : patterns)
                for (int r = 0; r < pat.numRows; ++r)
                    for (int t = 0; t < kMaxTracks; ++t)
                    {
                        Cell& c = pat.at (r, t);
                        if (c.inst >= 0 && c.inst < (int) n) c.inst = remap[(size_t) c.inst];
                        else if (c.inst >= (int) n) c.inst = c.inst - (int) n + (int) kept.size(); // (an instrument that does not exist stays one that does not exist)
                    }
            instruments = std::move (kept);
        }
    }

    // The title of the song is the name of the file. The text field of MadTracker (what the file calls the song name) is a note, not a title.
    song.initEmpty();   // (0.3.267: as with Renoise songs: the racks, modulation and scenes of the song that was open do not belong to the imported one)
    commit (song, file.getFileNameWithoutExtension(), bpm, lpb, ticks, juce::jmin (totalChannels, kMaxTracks),
            std::move (patterns), std::move (order), std::move (instruments), names, vols);

    // The text of the file goes in the song notes (Module > Song notes): the text field of MadTracker as it is, then the artist and the message of the song
    {
        juce::StringArray lines;
        if (songName.trim().isNotEmpty()) lines.add (cleanText (songName).trim());
        if (artist.isNotEmpty()) lines.add ("Artist: " + artist);
        if (message.isNotEmpty()) { if (! lines.isEmpty()) lines.add (juce::String()); lines.add (message); }
        song.notes = lines.joinIntoString ("\n");
    }

    // The effect plug-ins (the VSTs that no instrument plays): one effect slot on the track they sat on, in the order of the song; a plug-in that
    // sat on a track that does not exist sits on the master. Like a VSTi, each remembers its plug-in and its sound and is looked up when the song opens.
    for (size_t k = 0; k < vsts.size(); ++k)
    {
        if (vstIsInstrument[k] || vsts[k].dll.isEmpty()) continue;
        const int tr = vsts[k].track;
        auto* slots = (tr >= 0 && tr < totalChannels && tr < kMaxTracks) ? song.tracks[tr].fx : song.masterFx;
        for (int s = 0; s < kNumFxSlots; ++s)
            if (slots[s].type == 0)
            {
                resetSlot (slots[s], kPluginFx);
                slots[s].plugin = vstRef (vsts[k], false);
                break;
            }
    }
    return true;
}
} // namespace tk
