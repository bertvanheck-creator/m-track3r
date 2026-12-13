#pragma once
#include "Song.h"
#include <map>

// Multisampled instruments (0.3.148): SFZ files and SoundFont 2 (.sf2) banks become a list of zones (a sample for a range of keys and velocities).
// SFZ: <control> default_path, <group> and <region> with sample, key / lokey / hikey, pitch_keycenter, lovel / hivel, tune, transpose, volume, loop_mode,
// loop_start / loop_end, offset / end. SF2: the presets of the file, their instrument zones with key and velocity range, root key, tuning,
// attenuation and loop. Envelopes, filters and modulators of those formats are not used: the instrument's own envelope and filter are.
namespace tk
{
namespace ms
{
// "c4" / "C#3" / "eb2" / "60" -> MIDI note (c4 = 60, the SFZ convention); -1 when it is not a note
inline int noteFromText (juce::String t)
{
    t = t.trim().toLowerCase();
    if (t.isEmpty()) return -1;
    if (t.containsOnly ("0123456789")) return juce::jlimit (0, 127, t.getIntValue());
    static const int base[7] = { 9, 11, 0, 2, 4, 5, 7 };   // a b c d e f g
    const int l = t[0] - 'a';
    if (l < 0 || l > 6) return -1;
    int n = base[l], i = 1;
    if (i < t.length() && (t[i] == '#' || t[i] == 'b')) { n += t[i] == '#' ? 1 : -1; ++i; }
    const auto oc = t.substring (i);
    if (oc.isEmpty() || ! oc.containsOnly ("-0123456789")) return -1;
    return juce::jlimit (0, 127, n + (oc.getIntValue() + 1) * 12);
}

inline bool readAudio (const juce::File& f, juce::AudioBuffer<float>& out, double& rate, int maxFrames = 0)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr || r->lengthInSamples < 2) return false;
    const int n = (int) juce::jmin ((juce::int64) 60 * 44100 * 4, r->lengthInSamples);
    const int nc = (int) juce::jmin (2u, r->numChannels);
    out.setSize (nc, maxFrames > 0 ? juce::jmin (n, maxFrames) : n);
    r->read (&out, 0, out.getNumSamples(), 0, true, nc > 1);
    rate = r->sampleRate;
    return true;
}

struct Result { std::shared_ptr<std::vector<SampleZone>> zones; juce::String error, name; };

// ---- SFZ
inline Result loadSfz (const juce::File& file)
{
    Result res;
    const auto text = file.loadFileAsString();
    if (text.isEmpty()) { res.error = "Could not read " + file.getFileName(); return res; }
    const TrustedShare share (file);   // (0.3.262: its samples may be on the server the .sfz is on, not on any other computer of the network)
    auto zones = std::make_shared<std::vector<SampleZone>>();
    juce::StringPairArray ctl, grp, reg;
    juce::String defPath;
    int mode = 0;                                   // 0 none, 1 control, 2 group, 3 region
    std::map<juce::String, std::shared_ptr<std::pair<juce::AudioBuffer<float>, double>>> cache;
    int failed = 0;

    auto flush = [&]
    {
        if (mode != 3) return;
        juce::StringPairArray o = grp;
        for (auto& k : reg.getAllKeys()) o.set (k, reg[k]);
        const auto smp = o["sample"];
        if (smp.isEmpty()) return;
        const auto path = (defPath + smp).replaceCharacter ('\\', '/');
        juce::File f = file.getParentDirectory().getChildFile (path);
        if (! pathMayBeOpened (f.getFullPathName()) || ! f.existsAsFile()) { ++failed; return; }
        auto key = f.getFullPathName();
        auto it = cache.find (key);
        if (it == cache.end())
        {
            auto p = std::make_shared<std::pair<juce::AudioBuffer<float>, double>>();
            if (! readAudio (f, p->first, p->second)) { ++failed; return; }
            it = cache.emplace (key, p).first;
        }
        SampleZone z;
        z.name = f.getFileNameWithoutExtension();
        z.sample = it->second->first; z.sampleRate = it->second->second;   // (a copy per zone: an SFZ that reuses a file for many zones costs memory)
        int lo = 0, hi = 127, root = 60;
        if (o.containsKey ("key")) { lo = hi = root = juce::jmax (0, noteFromText (o["key"])); }
        if (o.containsKey ("lokey")) lo = juce::jmax (0, noteFromText (o["lokey"]));
        if (o.containsKey ("hikey")) hi = juce::jmax (0, noteFromText (o["hikey"]));
        if (o.containsKey ("pitch_keycenter")) root = juce::jmax (0, noteFromText (o["pitch_keycenter"]));
        else if (! o.containsKey ("key") && o.containsKey ("lokey")) root = lo;
        z.keyLo = lo; z.keyHi = juce::jmax (lo, hi); z.root = root;
        z.velLo = juce::jlimit (0, 127, o.containsKey ("lovel") ? o["lovel"].getIntValue() : 0); z.velHi = juce::jlimit (0, 127, o.containsKey ("hivel") ? o["hivel"].getIntValue() : 127);
        z.tuneCents = o["tune"].getFloatValue() + 100.0f * o["transpose"].getFloatValue();
        z.gain = std::pow (10.0f, juce::jlimit (-60.0f, 24.0f, o["volume"].getFloatValue()) / 20.0f);
        const int n = z.sample.getNumSamples();
        const int off = juce::jlimit (0, n - 2, o["offset"].getIntValue());
        if (off > 0) { juce::AudioBuffer<float> b (z.sample.getNumChannels(), n - off); for (int c = 0; c < b.getNumChannels(); ++c) b.copyFrom (c, 0, z.sample, c, off, n - off); z.sample = std::move (b); }
        if (o.containsKey ("end")) { const int e = juce::jlimit (2, z.sample.getNumSamples(), o["end"].getIntValue() + 1 - off); z.sample.setSize (z.sample.getNumChannels(), e, true); }
        const auto lm = o["loop_mode"];
        if (lm == "loop_continuous" || lm == "loop_sustain")
        {
            const int m = z.sample.getNumSamples();
            z.loopStart = juce::jlimit (0, m - 2, o.containsKey ("loop_start") ? o["loop_start"].getIntValue() - off : 0);
            z.loopEnd = juce::jlimit (z.loopStart + 1, m, o.containsKey ("loop_end") ? o["loop_end"].getIntValue() + 1 - off : m);
        }
        zones->push_back (std::move (z));
    };

    // tokens: <header> or opcode=value (the value runs up to the next " word=" or header; a sample name may hold spaces)
    juce::String clean;
    for (auto line : juce::StringArray::fromLines (text))
    {
        const int c = line.indexOf ("//");
        if (c >= 0) line = line.substring (0, c);
        clean << line << " ";
    }
    int i = 0; const int L = clean.length();
    while (i < L)
    {
        while (i < L && juce::CharacterFunctions::isWhitespace (clean[i])) ++i;
        if (i >= L) break;
        if (clean[i] == '<')
        {
            const int e = clean.indexOfChar (i, '>'); if (e < 0) break;
            const auto h = clean.substring (i + 1, e).trim().toLowerCase();
            i = e + 1;
            flush();
            if (h == "region") { reg.clear(); mode = 3; }
            else if (h == "group") { grp.clear(); reg.clear(); mode = 2; }
            else if (h == "control") mode = 1;
            else if (h == "global" || h == "master") { grp.clear(); mode = 2; }
            else mode = 0;
            continue;
        }
        const int eq = clean.indexOfChar (i, '=');
        if (eq < 0) break;
        const auto key = clean.substring (i, eq).trim().toLowerCase();
        int j = eq + 1;
        // find the end of the value: the start of the next opcode ("  word=") or header
        int endv = L;
        for (int k = j; k < L; ++k)
        {
            if (clean[k] == '<') { endv = k; break; }
            if (juce::CharacterFunctions::isWhitespace (clean[k]))
            {
                int m = k; while (m < L && juce::CharacterFunctions::isWhitespace (clean[m])) ++m;
                int q = m; while (q < L && (juce::CharacterFunctions::isLetterOrDigit (clean[q]) || clean[q] == '_')) ++q;
                if (q > m && q < L && clean[q] == '=') { endv = k; break; }
            }
        }
        const auto val = clean.substring (j, endv).trim();
        i = endv;
        if (mode == 1) { if (key == "default_path") defPath = val.replaceCharacter ('\\', '/'); }
        else if (mode == 2) grp.set (key, val);
        else if (mode == 3) reg.set (key, val);
    }
    flush();
    if (zones->empty()) { res.error = failed > 0 ? "None of the samples of this SFZ file could be read." : "No regions found in this SFZ file."; return res; }
    if (failed > 0) res.error = juce::String (failed) + " region(s) skipped: their sample file was not found.";
    res.zones = zones; res.name = file.getFileNameWithoutExtension();
    return res;
}

// ---- SoundFont 2
struct Sf2
{
    struct Hdr { juce::String name; int bag = 0; };
    struct Gen { int op = 0; int amt = 0; };      // amt: the signed 16 bit value (a range holds lo in the low byte, hi in the high byte)
    struct Zone { std::vector<Gen> gens; };
    struct Smp { juce::String name; juce::uint32 start = 0, end = 0, ls = 0, le = 0, rate = 44100; int pitch = 60, corr = 0; };
    std::vector<Hdr> presets, insts;
    std::vector<int> pbag, ibag;                  // index of the first generator of every bag
    std::vector<Gen> pgen, igen;
    std::vector<Smp> smps;
    juce::MemoryBlock pcm;                        // the 16 bit sample data
    bool ok = false;
};

inline juce::uint32 rd32 (const unsigned char* p) { return (juce::uint32) p[0] | ((juce::uint32) p[1] << 8) | ((juce::uint32) p[2] << 16) | ((juce::uint32) p[3] << 24); }
inline int rd16 (const unsigned char* p) { return (int) (juce::uint16) (p[0] | (p[1] << 8)); }

inline bool parseSf2 (const juce::File& file, Sf2& sf)
{
    juce::MemoryBlock all;
    if (! file.loadFileAsData (all) || all.getSize() < 64) return false;
    const auto* d = (const unsigned char*) all.getData();
    const size_t N = all.getSize();
    if (std::memcmp (d, "RIFF", 4) != 0 || std::memcmp (d + 8, "sfbk", 4) != 0) return false;
    auto name20 = [] (const unsigned char* p) { char b[21]; std::memcpy (b, p, 20); b[20] = 0; return juce::String::fromUTF8 (b); };
    size_t pos = 12;
    while (pos + 12 <= N)
    {
        const auto sz = (size_t) rd32 (d + pos + 4);
        if (std::memcmp (d + pos, "LIST", 4) == 0)
        {
            const char* kind = (const char*) d + pos + 8;
            size_t q = pos + 12, end = juce::jmin (N, pos + 8 + sz);
            while (q + 8 <= end)
            {
                const auto csz = (size_t) rd32 (d + q + 4);
                const auto* c = d + q + 8;
                if (q + 8 + csz > N) break;
                const auto id = juce::String::fromUTF8 ((const char*) d + q, 4);
                if (std::memcmp (kind, "sdta", 4) == 0 && id == "smpl") { sf.pcm.setSize (csz); std::memcpy (sf.pcm.getData(), c, csz); }
                else if (std::memcmp (kind, "pdta", 4) == 0)
                {
                    if (id == "phdr") for (size_t k = 0; k + 38 <= csz; k += 38) { Sf2::Hdr h; h.name = name20 (c + k); h.bag = rd16 (c + k + 24); sf.presets.push_back (h); }
                    else if (id == "pbag") for (size_t k = 0; k + 4 <= csz; k += 4) sf.pbag.push_back (rd16 (c + k));
                    else if (id == "pgen") for (size_t k = 0; k + 4 <= csz; k += 4) sf.pgen.push_back ({ rd16 (c + k), (int) (short) rd16 (c + k + 2) });
                    else if (id == "inst") for (size_t k = 0; k + 22 <= csz; k += 22) { Sf2::Hdr h; h.name = name20 (c + k); h.bag = rd16 (c + k + 20); sf.insts.push_back (h); }
                    else if (id == "ibag") for (size_t k = 0; k + 4 <= csz; k += 4) sf.ibag.push_back (rd16 (c + k));
                    else if (id == "igen") for (size_t k = 0; k + 4 <= csz; k += 4) sf.igen.push_back ({ rd16 (c + k), (int) (short) rd16 (c + k + 2) });
                    else if (id == "shdr")
                        for (size_t k = 0; k + 46 <= csz; k += 46)
                        {
                            Sf2::Smp s; s.name = name20 (c + k); s.start = rd32 (c + k + 20); s.end = rd32 (c + k + 24); s.ls = rd32 (c + k + 28); s.le = rd32 (c + k + 32);
                            s.rate = rd32 (c + k + 36); s.pitch = c[k + 40]; s.corr = (signed char) c[k + 41];
                            sf.smps.push_back (s);
                        }
                }
                q += 8 + csz + (csz & 1);
            }
        }
        pos += 8 + sz + (sz & 1);
    }
    sf.ok = sf.pcm.getSize() > 0 && sf.presets.size() > 1 && sf.insts.size() > 1 && ! sf.smps.empty();
    return sf.ok;
}

inline juce::StringArray sf2PresetNames (const juce::File& f)
{
    Sf2 sf; juce::StringArray n;
    if (! parseSf2 (f, sf)) return n;
    for (size_t i = 0; i + 1 < sf.presets.size(); ++i) n.add (sf.presets[i].name);
    return n;
}

inline Result loadSf2 (const juce::File& file, int presetIndex)
{
    Result res;
    Sf2 sf;
    if (! parseSf2 (file, sf)) { res.error = "This is not a readable SoundFont 2 file."; return res; }
    presetIndex = juce::jlimit (0, (int) sf.presets.size() - 2, presetIndex);
    auto zones = std::make_shared<std::vector<SampleZone>>();
    const auto* pcm = (const juce::int16*) sf.pcm.getData();
    const int totalFrames = (int) (sf.pcm.getSize() / 2);
    std::map<int, std::shared_ptr<juce::AudioBuffer<float>>> decoded;
    auto sampleBuf = [&] (int id) -> std::shared_ptr<juce::AudioBuffer<float>>
    {
        auto it = decoded.find (id); if (it != decoded.end()) return it->second;
        const auto& s = sf.smps[(size_t) id];
        const int a = (int) juce::jmin ((juce::uint32) totalFrames, s.start), b = (int) juce::jmin ((juce::uint32) totalFrames, s.end);
        if (b - a < 2) { decoded[id] = nullptr; return nullptr; }
        auto buf = std::make_shared<juce::AudioBuffer<float>> (1, b - a);
        auto* w = buf->getWritePointer (0);
        for (int k = 0; k < b - a; ++k) w[k] = (float) pcm[a + k] / 32768.0f;
        decoded[id] = buf; return buf;
    };
    auto range = [] (const std::vector<Sf2::Gen>& g, int op, int& lo, int& hi) { for (auto& x : g) if (x.op == op) { lo = juce::jmax (lo, x.amt & 0xff); hi = juce::jmin (hi, (x.amt >> 8) & 0xff); } };

    const int pb0 = sf.presets[(size_t) presetIndex].bag, pb1 = sf.presets[(size_t) presetIndex + 1].bag;
    std::vector<Sf2::Gen> pGlobal;
    // (0.3.262: the bag and generator numbers come from the file: a range that runs backwards or past the list is skipped - before, a damaged
    // SoundFont ended the program)
    auto gens = [] (const std::vector<Sf2::Gen>& all, const std::vector<int>& bags, int b)
    {
        const int a = bags[(size_t) b], e = juce::jmin ((int) all.size(), bags[(size_t) b + 1]);
        return a >= 0 && a < e ? std::vector<Sf2::Gen> (all.begin() + a, all.begin() + e) : std::vector<Sf2::Gen>();
    };
    for (int pb = juce::jmax (0, pb0); pb < pb1 && pb + 1 < (int) sf.pbag.size(); ++pb)
    {
        std::vector<Sf2::Gen> pg = gens (sf.pgen, sf.pbag, pb);
        int instId = -1; for (auto& g : pg) if (g.op == 41) instId = g.amt;
        if (instId < 0 || instId + 1 >= (int) sf.insts.size()) { if (pb == pb0) pGlobal = pg; continue; }
        int pkl = 0, pkh = 127, pvl = 0, pvh = 127;
        range (pGlobal, 43, pkl, pkh); range (pg, 43, pkl, pkh); range (pGlobal, 44, pvl, pvh); range (pg, 44, pvl, pvh);
        int pTune = 0; for (auto& g : pg) if (g.op == 51) pTune += g.amt * 100; else if (g.op == 52) pTune += g.amt;
        const int ib0 = sf.insts[(size_t) instId].bag, ib1 = sf.insts[(size_t) instId + 1].bag;
        std::vector<Sf2::Gen> iGlobal;
        for (int ib = juce::jmax (0, ib0); ib < ib1 && ib + 1 < (int) sf.ibag.size(); ++ib)
        {
            std::vector<Sf2::Gen> ig = gens (sf.igen, sf.ibag, ib);
            int sid = -1; for (auto& g : ig) if (g.op == 53) sid = g.amt;
            if (sid < 0 || sid >= (int) sf.smps.size()) { if (ib == ib0) iGlobal = ig; continue; }
            auto get = [&] (int op, int def) { int v = def; for (auto& g : iGlobal) if (g.op == op) v = g.amt; for (auto& g : ig) if (g.op == op) v = g.amt; return v; };
            int kl = pkl, kh = pkh, vl = pvl, vh = pvh;
            range (iGlobal, 43, kl, kh); range (ig, 43, kl, kh); range (iGlobal, 44, vl, vh); range (ig, 44, vl, vh);
            if (kl > kh || vl > vh) continue;
            auto buf = sampleBuf (sid); if (buf == nullptr) continue;
            const auto& s = sf.smps[(size_t) sid];
            SampleZone z;
            z.name = s.name; z.sample = *buf; z.sampleRate = (double) juce::jmax (8000u, s.rate);
            z.keyLo = kl; z.keyHi = kh; z.velLo = juce::jmax (1, vl); z.velHi = vh;
            const int rk = get (58, -1); z.root = rk >= 0 && rk <= 127 ? rk : (s.pitch >= 0 && s.pitch <= 127 ? s.pitch : 60);
            z.tuneCents = (float) (get (51, 0) * 100 + get (52, 0) + s.corr + pTune);
            const int att = get (48, 0);   // initialAttenuation, centibels
            z.gain = std::pow (10.0f, -(float) juce::jlimit (0, 1440, att) / 200.0f);
            const int mode = get (54, 0);
            if (mode == 1 || mode == 3)
            {
                z.loopStart = (int) s.ls - (int) s.start + get (45, 0) + 32768 * get (2, 0);
                z.loopEnd = (int) s.le - (int) s.start + get (50, 0) + 32768 * get (3, 0);
                const int m = z.sample.getNumSamples();
                z.loopStart = juce::jlimit (0, m - 2, z.loopStart); z.loopEnd = juce::jlimit (z.loopStart + 1, m, z.loopEnd);
            }
            zones->push_back (std::move (z));
        }
    }
    if (zones->empty()) { res.error = "This preset has no playable samples (stereo-linked or empty)."; return res; }
    res.zones = zones; res.name = sf.presets[(size_t) presetIndex].name.trim();
    return res;
}

// Loads a multisample file into an instrument (the zones replace the sample). preset only matters for .sf2.
inline bool loadInto (Instrument& in, const juce::File& file, int preset, juce::String& message)
{
    const auto ext = file.getFileExtension().toLowerCase();
    Result r = ext == ".sfz" ? loadSfz (file) : loadSf2 (file, preset);
    message = r.error;
    if (r.zones == nullptr) return false;
    in.type = Instrument::Sampler;
    in.zones = r.zones; in.zonesSource = file.getFullPathName(); in.zonesPreset = preset;
    in.sample.setSize (1, 0); in.slices.clear(); in.loopStart = in.loopEnd = 0; in.source = {};
    in.name = r.name.isNotEmpty() ? r.name : file.getFileNameWithoutExtension();
    in.rootNote = 60; in.gain = 0.8f;
    in.attack = 0.002f; in.decay = 0.2f; in.sustain = 1.0f; in.release = 0.25f;
    return true;
}
} // namespace ms
} // namespace tk
