#pragma once
// The drum synth (engine 8, 0.3.271): a report that renders every sound and kit to WAV files and measures them (dev: --drum-report DIR),
// and the self-test (dev: --test-drums FILE): every sound and kit sounds, stays in range and ends; the choke groups, the ring-out, the note off
// of gated pads, the melodic mode, velocity, saving, the model switch, the dice and the mutation, block sizes, repeatability.
#include "AnalogTest.h"

namespace tk
{
struct DrHit { int row = 0, note = 48, vol = kNone, track = 1; bool off = false; };

// a song of one drum instrument (index 1) on up to 8 tracks; rows of a 16th at `bpm`
static std::unique_ptr<Song> drSong (const Instrument& in, const std::vector<DrHit>& hits, double secs, float bpm = 240.0f)
{
    auto sp = std::make_unique<Song>(); Song& s = *sp;
    const double rowSecs = 60.0 / bpm / 4.0;
    ftBase (s, juce::jmax (64, (int) std::ceil (secs / rowSecs) + 8), 1);
    s.bpm = bpm;
    s.instruments.push_back (in);
    for (int t = 1; t <= 8 && t < kMaxTracks; ++t) s.tracks[(size_t) t].inst = 1;
    for (const auto& h : hits)
    {
        auto& c = s.patterns[0].at (h.row, h.track);
        if (h.off) c = { kNoteOff, kNone, kNone, 0, 0 };
        else c = { h.note, 1, h.vol, 0, 0 };
    }
    return sp;
}
static std::vector<float> drRender (const Instrument& in, const std::vector<DrHit>& hits, double secs, std::vector<float>* right = nullptr, float bpm = 240.0f)
{
    auto sp = drSong (in, hits, secs, bpm);
    return ftRender (*sp, secs, {}, -1, right);
}
// hits played as previews at exact samples (sample, pad), in blocks of `block`; the stereo output interleaved
static std::vector<float> drPreviewRender (const Instrument& in, const std::vector<std::pair<int, int>>& hits, int block, double secs)
{
    auto sp = std::make_unique<Song>(); Song& s = *sp;
    ftBase (s, 64, 1);
    s.instruments.push_back (in);
    auto eh = std::make_unique<Engine> (s);
    Engine& e = *eh;
    e.prepareToPlay (block, 44100.0);
    std::vector<float> out;
    juce::AudioBuffer<float> buf (2, block);
    const int total = (int) (secs * 44100.0);
    for (int done = 0; done < total; done += block)
    {
        for (const auto& h : hits) if (h.first >= done && h.first < done + block) { jassert (h.first == done); e.previewPad (s.numTracks - 1, 1, h.second, 1.0f); }
        buf.clear();
        juce::AudioSourceChannelInfo info (&buf, 0, block);
        e.getNextAudioBlock (info);
        for (int i = 0; i < block; ++i) { out.push_back (buf.getSample (0, i)); out.push_back (buf.getSample (1, i)); }
    }
    return out;
}
static Instrument drKit (int kit) { Instrument in = defaultSynth (8); in.gain = 0.5f; drum::applyKit (in.dPads, kit); return in; }
static Instrument drOne (const DrumPad& p) { Instrument in = defaultSynth (8); in.gain = 0.5f; in.dPads[0] = p; return in; }

static bool drFinite (const std::vector<float>& x) { for (float v : x) if (! std::isfinite (v)) return false; return true; }
static float drPeak (const std::vector<float>& x) { float m = 0.0f; for (float v : x) m = juce::jmax (m, std::abs (v)); return m; }
static float drLoudest (const std::vector<float>& x, double w = 0.05) { float m = 0.0f; for (double t = 0.0; t + w < (double) x.size() / 44100.0; t += 0.01) m = juce::jmax (m, ftRms (x, t, t + w)); return m; }
// how long until the sound stays 60 dB under its peak
static double drLength (const std::vector<float>& x)
{
    const float pk = drPeak (x), th = pk * 0.001f;
    for (size_t i = x.size(); i-- > 0;) if (std::abs (x[i]) > th) return (double) i / 44100.0;
    return 0.0;
}
// the level at frequencies from 30 Hz to 16 kHz (third octaves) of the part from a to b, in dB under the loudest band
static std::vector<double> drBands (const std::vector<float>& x, double a, double b, std::vector<double>* freqs = nullptr)
{
    const int i0 = (int) (a * 44100.0), i1 = juce::jmin ((int) x.size(), (int) (b * 44100.0));
    std::vector<double> out;
    for (double f = 31.5; f < 16500.0; f *= 1.259921)
    {
        // a Goertzel at three frequencies in the band (a rough band level, with a Hann window)
        double e = 0.0;
        for (double ff : { f * 0.89, f, f * 1.12 })
        {
            const double w = 6.283185307179586 * ff / 44100.0, c = 2.0 * std::cos (w);
            double s1 = 0.0, s2 = 0.0;
            const int n = i1 - i0;
            for (int i = 0; i < n; ++i)
            {
                const double win = 0.5 - 0.5 * std::cos (6.283185307179586 * i / juce::jmax (1, n - 1));
                const double s0 = x[(size_t) (i0 + i)] * win + c * s1 - s2; s2 = s1; s1 = s0;
            }
            e += s1 * s1 + s2 * s2 - c * s1 * s2;
        }
        out.push_back (10.0 * std::log10 (e + 1.0e-20));
        if (freqs != nullptr) freqs->push_back (f);
    }
    const double top = *std::max_element (out.begin(), out.end());
    for (auto& v : out) v -= top;
    return out;
}
// the frequency with the most energy between lo and hi Hz (a fine scan) in the part a .. b: the pitch of a tonal drum
static double drPitch (const std::vector<float>& x, double a, double b, double lo = 30.0, double hi = 2000.0)
{
    const int i0 = (int) (a * 44100.0), i1 = juce::jmin ((int) x.size(), (int) (b * 44100.0));
    double best = 0.0, bf = 0.0;
    for (double f = lo; f < hi; f *= 1.004)
    {
        const double w = 6.283185307179586 * f / 44100.0, c = 2.0 * std::cos (w);
        double s1 = 0.0, s2 = 0.0;
        for (int i = i0; i < i1; ++i) { const double s0 = x[(size_t) i] + c * s1 - s2; s2 = s1; s1 = s0; }
        const double e = s1 * s1 + s2 * s2 - c * s1 * s2;
        if (e > best) { best = e; bf = f; }
    }
    return bf;
}
static bool drWriteWav (const juce::File& f, const std::vector<float>& l, const std::vector<float>& r)
{
    juce::AudioBuffer<float> b (2, (int) l.size());
    b.copyFrom (0, 0, l.data(), (int) l.size());
    b.copyFrom (1, 0, r.data(), (int) juce::jmin (l.size(), r.size()));
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), 44100.0, 2, 24, {}, 0));
    return w != nullptr && w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}
// (ftRender gives the mono mix and the right side: the left side back from them)
static std::vector<float> drLeft (const std::vector<float>& mono, const std::vector<float>& right)
{
    std::vector<float> l (mono.size());
    for (size_t i = 0; i < mono.size(); ++i) l[i] = 2.0f * mono[i] - (i < right.size() ? right[i] : 0.0f);
    return l;
}

// a groove of four bars at 120 BPM that plays every pad of a kit
static std::vector<DrHit> drGroove()
{
    std::vector<DrHit> h;
    for (int bar = 0; bar < 4; ++bar)
    {
        const int b = bar * 16;
        for (int r : { 0, 4, 8, 12 }) h.push_back ({ b + r, 48, kNone, 1 });                            // C kick
        if (bar == 1) h.push_back ({ b + 10, 52, 90, 1 });                                              // E second kick
        for (int r : { 4, 12 }) h.push_back ({ b + r, 50, kNone, 2 });                                  // D snare
        if (bar % 2 == 1) h.push_back ({ b + 12, 51, 110, 3 });                                         // D# clap
        for (int r = 0; r < 16; r += 2) if (r != 14) h.push_back ({ b + r, 54, r % 4 == 0 ? 110 : 76, 4 });   // F# closed hat
        h.push_back ({ b + 14, 58, 100, 4 });                                                           // A# open hat (the closed hat chokes it)
        for (int r : { 3, 11 }) h.push_back ({ b + r, 49, 84, 5 });                                     // C# rim
        if (bar == 2) h.push_back ({ b + 7, 56, 90, 5 });                                               // G# pedal hat / percussion
        if (bar == 3) { h.push_back ({ b + 8, 57, 110, 6 }); h.push_back ({ b + 10, 55, 110, 6 }); h.push_back ({ b + 12, 53, 120, 6 }); h.push_back ({ b + 14, 53, 96, 6 }); }   // A G F toms
    }
    h.push_back ({ 0, 59, kNone, 7 });   // B cymbal on the one
    return h;
}

inline juce::String runDrumReport (const juce::File& dir)
{
    dir.createDirectory();
    juce::String log;
    log << "M-Track3r drum synth report: every sound on C (pad 1) at full velocity, gain 0.5, 44.1 kHz\n";
    log << "columns: peak | loudest 50 ms rms | length to -60 dB | pitch of 20-120 ms | band levels (dB) 63 125 250 500 1k 2k 4k 8k 16k | render time\n\n";
    const auto& s = drum::sounds();
    for (int i = 0; i < (int) s.size(); ++i)
    {
        const auto p = drum::sound (i);
        const auto in = drOne (p);
        std::vector<float> r;
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        const auto m = drRender (in, { { 0, 48 } }, 3.0, &r);
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        const auto l = drLeft (m, r);
        std::vector<double> fq;
        const double len = drLength (m);
        const auto bands = drBands (m, 0.0, juce::jmin (0.4, juce::jmax (0.05, len)), &fq);
        juce::String bl;
        for (size_t k = 0; k < bands.size(); ++k) if (k % 3 == 1) bl << juce::String (juce::roundToInt (bands[k])).paddedLeft (' ', 4);
        log << juce::String (s[(size_t) i].cat).paddedRight (' ', 7) << juce::String (s[(size_t) i].name).paddedRight (' ', 16)
            << " peak " << juce::String (juce::jmax (drPeak (l), drPeak (r)), 3) << "  rms " << juce::String (drLoudest (m), 3)
            << "  len " << juce::String (len, 2) << " s  pitch " << juce::String (juce::roundToInt (drPitch (m, 0.02, juce::jmax (0.04, juce::jmin (0.12, len))))).paddedLeft (' ', 5) << " Hz  "
            << bl << "   " << juce::String (ms, 1) << " ms" << (drFinite (m) ? "" : "  NOT FINITE") << "\n";
        drWriteWav (dir.getChildFile (juce::String (i + 1).paddedLeft ('0', 2) + " " + s[(size_t) i].cat + " - " + s[(size_t) i].name + ".wav"), l, r);
    }
    log << "\nkits: the groove of four bars at 120 BPM\n";
    for (int k = 0; k < (int) drum::kits().size(); ++k)
    {
        std::vector<float> r;
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        const auto m = drRender (drKit (k), drGroove(), 8.6, &r, 120.0f);
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        const auto l = drLeft (m, r);
        log << juce::String (drum::kits()[(size_t) k].name).paddedRight (' ', 16) << " peak " << juce::String (juce::jmax (drPeak (l), drPeak (r)), 3) << "  rms " << juce::String (ftRms (m, 0.0, 8.0), 3)
            << "  " << juce::String (8.6 * 1000.0 / ms, 1) << "x real time" << (drFinite (m) ? "" : "  NOT FINITE") << "\n";
        drWriteWav (dir.getChildFile ("kit " + juce::String (k + 1).paddedLeft ('0', 2) + " " + drum::kits()[(size_t) k].name + ".wav"), l, r);
    }
    {   // the melodic mode: the 808 bass of the Trap kit plays a line
        auto in = drKit (6); in.dkMode = 1; in.dkPad = 0;
        std::vector<DrHit> h;
        const int line[] = { 36, 36, 39, 36, 43, 41, 39, 34 };
        for (int i = 0; i < 8; ++i) h.push_back ({ i * 6, line[i] + 12, kNone, 1 });
        std::vector<float> r;
        const auto m = drRender (in, h, 6.5, &r, 120.0f);
        drWriteWav (dir.getChildFile ("melodic 808 bass line.wav"), drLeft (m, r), r);
        log << "\nmelodic 808 line: peak " << juce::String (drPeak (m), 3) << "\n";
    }
    return log;
}

// The level of every sound (dev: --drum-gain-gen FILE): the pad level that brings its loudest 50 ms to the target of its kind (drum::targetLoudness),
// its peak never above drum::kPeakCap. Written as "name|level" lines for the factory list of DrumKits.h.
inline juce::String runDrumGainGen()
{
    juce::String out;
    for (int i = 0; i < (int) drum::sounds().size(); ++i)
    {
        const auto& snd = drum::sounds()[(size_t) i];
        auto p = drum::sound (i);
        drum::setLoudness (p, drum::targetLoudness (snd.cat, snd.name));
        float pk = 0.0f;
        const float r = drum::loudness (p, &pk);
        out << snd.name << "|" << juce::String (p.level, 3) << "|" << juce::String (r, 4) << "|" << juce::String (pk, 3) << (p.level >= 1.999f ? "|TOO QUIET" : "") << "\n";
    }
    return out;
}

inline juce::String runDrumTests()
{
    juce::StringArray bad;
    juce::String log;
    auto check = [&] (bool ok, const juce::String& what) { if (! ok) bad.add (what); };

    // 1. every sound: finite, never clips at the default gain, loud enough, ends
    {
        int n = 0; float loPk = 9.0f, hiPk = 0.0f; double longest = 0.0;
        juce::String loName, hiName;
        for (int i = 0; i < (int) drum::sounds().size(); ++i)
        {
            const auto& snd = drum::sounds()[(size_t) i];
            std::vector<float> r;
            const auto m = drRender (drOne (drum::sound (i)), { { 0, 48 } }, 6.0, &r);
            const auto l = drLeft (m, r);
            const float pk = juce::jmax (drPeak (l), drPeak (r));
            const double len = drLength (m);
            check (drFinite (m) && drFinite (r), juce::String (snd.name) + ": not finite");
            check (pk < 0.98f, juce::String (snd.name) + ": peak " + juce::String (pk, 3));
            check (pk > 0.05f, juce::String (snd.name) + ": too quiet, peak " + juce::String (pk, 3));
            check (len < 5.5 && ftRms (m, 5.6, 6.0) < 1.0e-4f, juce::String (snd.name) + ": does not end (" + juce::String (len, 2) + " s)");
            if (pk < loPk) { loPk = pk; loName = snd.name; }
            if (pk > hiPk) { hiPk = pk; hiName = snd.name; }
            longest = juce::jmax (longest, len);
            ++n;
        }
        log << "sounds: " << n << " rendered, peaks " << juce::String (loPk, 2) << " (" << loName << ") .. " << juce::String (hiPk, 2) << " (" << hiName << "), longest " << juce::String (longest, 2) << " s\n";
        check (n >= 60, "only " + juce::String (n) + " sounds");
    }
    // 2. every kit: each of the twelve pads sounds on its own note, the groove stays under full scale
    {
        juce::String grooveLog;
        for (int k = 0; k < (int) drum::kits().size(); ++k)
        {
            const auto in = drKit (k);
            for (int p = 0; p < drum::kPads; ++p)
            {
                const auto m = drRender (in, { { 0, 48 + p } }, 1.0);
                check (drPeak (m) > 0.03f, juce::String (drum::kits()[(size_t) k].name) + " pad " + juce::String (p + 1) + " silent");
                check (drum::findSound (in.dPads[(size_t) p].name) >= 0, juce::String (drum::kits()[(size_t) k].name) + " pad " + juce::String (p + 1) + " names no sound");
            }
            // (rendered at a quarter of the gain, far from the clipper of the master, and measured as it would be at the default gain)
            auto quiet = in; quiet.gain *= 0.25f;
            std::vector<float> r;
            const auto m = drRender (quiet, drGroove(), 8.6, &r, 120.0f);
            const float pk = 4.0f * juce::jmax (drPeak (drLeft (m, r)), drPeak (r)), rms = 4.0f * ftRms (m, 0.0, 8.0);
            check (drFinite (m) && pk < 1.0f && rms > 0.02f, juce::String (drum::kits()[(size_t) k].name) + " groove: peak " + juce::String (pk, 3) + ", rms " + juce::String (rms, 3));
            grooveLog << (grooveLog.isEmpty() ? "" : ", ") << drum::kits()[(size_t) k].name << " " << juce::String (pk, 2);
        }
        log << "kits: " << (int) drum::kits().size() << " kits, every pad sounds; the peak of the groove (four bars, up to five hits at once): " << grooveLog << "\n";
    }
    // 3. the choke group: the closed hat stops the open hat; without the group it rings on
    {
        auto in = drKit (0);
        in.dPads[10].xDec = in.dPads[10].nDec = 1.2f;   // (a long open hat: the choke is easy to hear and to measure)
        const auto alone = drRender (in, { { 0, 58 } }, 1.0);
        const auto choked = drRender (in, { { 0, 58 }, { 4, 54 } }, 1.0);   // (the closed hat 0.25 s later)
        in.dPads[10].choke = 0;
        const auto free = drRender (in, { { 0, 58 }, { 4, 54 } }, 1.0);
        const float a = ftRms (alone, 0.40, 0.55), c = ftRms (choked, 0.40, 0.55), f = ftRms (free, 0.40, 0.55);
        check (c < 0.1f * a && f > 0.5f * a, "choke: open hat " + juce::String (a, 4) + ", choked " + juce::String (c, 5) + ", without group " + juce::String (f, 4));
        log << "choke: the open hat at 0.4 s rms " << juce::String (a, 4) << " alone, " << juce::String (c, 5) << " after the closed hat, " << juce::String (f, 4) << " without the group\n";
    }
    // 4. a hit rings out through a note off and a new note on its track; a gated pad stops at the note off; the same pad retriggers itself (not polyphonic)
    {
        auto in = drKit (0);   // pad 12: the 808 cymbal, long
        const auto ring = drRender (in, { { 0, 59 } }, 1.5);
        const auto off = drRender (in, { { 0, 59 }, { 1, 0, kNone, 1, true } }, 1.5);
        const auto other = drRender (in, { { 0, 59 }, { 2, 48 } }, 1.5);
        const float r0 = ftRms (ring, 0.5, 0.8), r1 = ftRms (off, 0.5, 0.8);
        check (std::abs (r1 - r0) < 0.02f * r0 + 1.0e-6f, "ring-out: the cymbal changes at a note off (" + juce::String (r0, 5) + " / " + juce::String (r1, 5) + ")");
        check (ftRms (other, 0.5, 0.8) > 0.9f * r0, "ring-out: the cymbal stops at the next note of its track");
        in.dPads[11].gate = 1; in.dPads[11].gateRel = 0.05f;
        const auto gated = drRender (in, { { 0, 59 }, { 2, 0, kNone, 1, true } }, 1.5);
        check (ftRms (gated, 0.5, 0.8) < 0.02f * r0, "gate: the gated cymbal does not stop at the note off (" + juce::String (ftRms (gated, 0.5, 0.8), 5) + ")");
        log << "ring-out: cymbal " << juce::String (r0, 4) << " with and " << juce::String (r1, 4) << " without the note off, gated " << juce::String (ftRms (gated, 0.5, 0.8), 6) << "\n";
    }
    // 5. pitch: Tune, Key track in the kit, the melodic mode plays the pad at the pitch of the note
    {
        auto in = drOne (drum::sound ("808 Low Tom"));
        auto pitchOf = [&] (const Instrument& i, int note) { const auto m = drRender (i, { { 0, note } }, 0.6); return drPitch (m, 0.08, 0.3); };
        const double base = pitchOf (in, 48);
        auto up = in; up.dPads[0].tune = 12.0f;
        const double oct = pitchOf (up, 48);
        auto kt = in; kt.dPads[0].keyTrack = 1.0f;
        const double next = pitchOf (kt, 60), same = pitchOf (in, 60);   // (note 60 is pad 1 too: C an octave higher)
        auto mel = in; mel.dkMode = 1; mel.dkPad = 0;
        const double m48 = pitchOf (mel, 48), m55 = pitchOf (mel, 55), m60 = pitchOf (mel, 60);
        auto sameOct = [] (double a, double b) { return std::abs (std::log2 (a / juce::jmax (1.0, b))) < 0.04; };
        check (sameOct (oct, base * 2.0), "tune +12: " + juce::String (base, 1) + " -> " + juce::String (oct, 1) + " Hz");
        check (sameOct (next, base * 2.0) && sameOct (same, base), "key track: " + juce::String (next, 1) + " / without " + juce::String (same, 1) + " Hz (base " + juce::String (base, 1) + ")");
        check (sameOct (m60, m48 * 2.0) && sameOct (m55, m48 * 1.4983), "melodic: C " + juce::String (m48, 1) + ", G " + juce::String (m55, 1) + ", C' " + juce::String (m60, 1) + " Hz");
        log << "pitch: tom " << juce::String (base, 1) << " Hz, tune +12 " << juce::String (oct, 1) << ", key track an octave up " << juce::String (next, 1) << ", melodic C/G/C' "
            << juce::String (m48, 1) << " / " << juce::String (m55, 1) << " / " << juce::String (m60, 1) << " Hz\n";
    }
    // 6. velocity: a softer hit is quieter (and the Velocity > Level dial sets how much)
    {
        auto in = drOne (drum::sound ("909 Snare"));
        in.dPads[0].rndLevel = in.dPads[0].rndTone = in.dPads[0].rndPitch = in.dPads[0].rndDecay = 0.0f;
        const float full = drLoudest (drRender (in, { { 0, 48, 128 } }, 0.6)), soft = drLoudest (drRender (in, { { 0, 48, 48 } }, 0.6));
        in.dPads[0].velLevel = 0.0f;
        const float flat = drLoudest (drRender (in, { { 0, 48, 48 } }, 0.6));
        check (soft < 0.75f * full && flat > 0.9f * full, "velocity: full " + juce::String (full, 4) + ", soft " + juce::String (soft, 4) + ", soft without velocity level " + juce::String (flat, 4));
        log << "velocity: full " << juce::String (full, 4) << ", soft " << juce::String (soft, 4) << ", soft with Velocity > Level 0 " << juce::String (flat, 4) << "\n";
    }
    // 7. repeatable, and the same in blocks of 512 and 77 samples (the hits start where both have a block boundary: a row of the song may start
    //    up to 16 samples late depending on the blocks, for every instrument, so the hits are played as previews at exact samples)
    {
        int diffSame = 0, diffBlk = 0; float most = 0.0f;
        for (int k : { 0, 1, 3, 7, 10 })
        {
            const auto in = drKit (k);
            const std::vector<std::pair<int, int>> hits { { 0, 0 }, { 0, 6 }, { 39424, 2 }, { 39424, 10 }, { 78848, 3 }, { 78848, 5 }, { 118272, 11 }, { 118272, 6 } };
            const auto a1 = drPreviewRender (in, hits, 512, 3.5), a2 = drPreviewRender (in, hits, 512, 3.5), c = drPreviewRender (in, hits, 77, 3.5);
            for (size_t i = 0; i < juce::jmin (a1.size(), a2.size()); ++i) if (a1[i] != a2[i]) ++diffSame;
            for (size_t i = 0; i < juce::jmin (a1.size(), c.size()); ++i) { const float d = std::abs (a1[i] - c[i]); if (d > 1.0e-6f) ++diffBlk; most = juce::jmax (most, d); }
            check (drPeak (a1) > 0.05f, juce::String (drum::kits()[(size_t) k].name) + ": the previews are silent");
        }
        check (diffSame == 0, "not repeatable: " + juce::String (diffSame) + " samples differ");
        check (most < 1.0e-4f, "block size: " + juce::String (diffBlk) + " samples differ between blocks of 512 and 77, by up to " + juce::String (most, 6));
        log << "repeatable: " << diffSame << " samples differ; blocks of 512 / 77: " << diffBlk << " samples differ (at most " << juce::String (most, 7) << ")\n";
    }
    // 8. saving: every kit through the file and back; other instruments carry nothing of it
    {
        int same = 0, all = 0;
        for (int k = 0; k < (int) drum::kits().size(); ++k)
        {
            auto in = drKit (k); in.dkMode = k % 2; in.dkPad = k % 12;
            in.dPads[3].tune = -3.5f; in.dPads[3].name = "Edited";
            const auto back = Song::instrumentFromVar (juce::JSON::parse (juce::JSON::toString (Song::instrumentToVar (in, false))));
            bool ok = back.engine == 8 && back.dkMode == in.dkMode && back.dkPad == in.dkPad;
            for (int p = 0; p < drum::kPads; ++p) ok = ok && drum::same (back.dPads[(size_t) p], in.dPads[(size_t) p]);
            same += ok ? 1 : 0; ++all;
        }
        check (same == all, "save / load: " + juce::String (same) + " of " + juce::String (all) + " kits come back the same");
        const auto plain = Song::instrumentToVar (vaInit(), false);
        check (! plain.hasProperty ("dk") && ! plain.hasProperty ("dkm"), "an analog synth saves drum settings");
        const auto defPad = drum::toVar (DrumPad());
        check (defPad.getDynamicObject() != nullptr && defPad.getDynamicObject()->getProperties().size() <= 1, "a plain pad saves more than its name");
        log << "save / load: " << same << " of " << all << " kits the same after the file; an analog synth saves no drum settings\n";
    }
    // 9. switching the model away and back keeps the pads (the stash), and a stack never takes the drum synth as a layer
    {
        auto in = drKit (3); in.dPads[5].tune = 4.0f;
        const auto before = in.dPads;
        layers::switchModel (in, 4);
        const bool away = in.engine == 4;
        layers::switchModel (in, 8);
        bool ok = away && in.engine == 8;
        for (int p = 0; p < drum::kPads; ++p) ok = ok && drum::same (in.dPads[(size_t) p], before[(size_t) p]);
        check (ok, "model switch: the pads do not come back");
        Instrument stack = defaultSynth (5);
        check (layers::add (stack, drKit (0)) < 0, "a stack takes the drum synth as a layer");
        log << "model switch: analog and back keeps the pads; a stack refuses the drum synth as a layer\n";
    }
    // 10. the dice and the mutation stay in range and sound
    {
        int n = 0;
        for (const auto& cat : drum::categories())
            for (unsigned seed = 1; seed <= 8; ++seed)
            {
                auto p = drum::generate (cat, seed * 7919u);
                auto q = drum::mutate (p, 0.35f, seed);
                for (auto* x : { &p, &q })
                {
                    auto c = *x; drum::clamp (c);
                    check (drum::same (c, *x), cat + " dice " + juce::String (seed) + ": a value out of range");
                    std::vector<float> r;
                    const auto m = drRender (drOne (*x), { { 0, 48 } }, 2.5, &r);
                    const float pk = juce::jmax (drPeak (drLeft (m, r)), drPeak (r));
                    check (drFinite (m) && pk < 1.0f && pk > 0.01f, cat + " dice " + juce::String (seed) + ": peak " + juce::String (pk, 3));
                    ++n;
                }
            }
        log << "dice and mutation: " << n << " new sounds, all in range, finite, under full scale and audible\n";
    }
    // 11. how fast: the 808 groove
    {
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        drRender (drKit (0), drGroove(), 8.6, nullptr, 120.0f);
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        log << "speed: the 808 groove renders at " << juce::String (8.6 * 1000.0 / ms, 1) << "x real time\n";
        check (8.6 * 1000.0 / ms > 8.0, "slow: " + juce::String (8.6 * 1000.0 / ms, 1) + "x real time");
    }
    return "drum synth (0.3.271)\n" + log + (bad.isEmpty() ? juce::String ("drums - ok\n") : "drums - " + bad.joinIntoString ("; ") + "  FAIL\n");
}
} // namespace tk
