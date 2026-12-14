#pragma once
#include "FeatureTest.h"
#include "MixUndo.h"
#include "LaneView.h"
#include "AnalogPresets.h"

// Self-test of what came with 0.3.264: the new sound (and that a song without it sounds as it did), audio clips, the meter, side chains, impulse responses,
// 24-bit samples, undo in the order of the work. Run it alone with --test-hq FILE (it is also part of --test-features).
namespace tk
{
static std::vector<float> hqStereo (Song& s, double secs, std::vector<float>& right, int block = 512, int fromOrder = 0, int fromRow = 0, double rate = 44100.0, int* lat = nullptr)
{
    auto eh = std::make_unique<Engine> (s); Engine& e = *eh;
    e.prepareToPlay (512, rate); e.play (fromOrder, fromRow);
    std::vector<float> out; right.clear();
    juce::AudioBuffer<float> buf (2, block);
    while ((double) out.size() < secs * rate)
    {
        buf.clear(); juce::AudioSourceChannelInfo info (&buf, 0, block); e.getNextAudioBlock (info);
        for (int i = 0; i < block; ++i) { out.push_back (buf.getSample (0, i)); right.push_back (buf.getSample (1, i)); }
    }
    if (lat != nullptr) *lat = e.pdcLatency();
    return out;
}
static void hqDefaults (EffectSlot& f) { for (int i = 0; i < effectDef (f.type).numParams; ++i) f.p[i] = effectDef (f.type).params[i].def; }
static double hqRms (const std::vector<float>& v, size_t a, size_t b) { double s = 0; b = juce::jmin (b, v.size()); for (size_t i = a; i < b; ++i) s += (double) v[i] * v[i]; return b > a ? std::sqrt (s / (double) (b - a)) : 0.0; }
static double hqPeak (const std::vector<float>& v) { double p = 0; for (float x : v) p = juce::jmax (p, (double) std::abs (x)); return p; }
static double hqDiff (const std::vector<float>& a, const std::vector<float>& b, size_t from, size_t n) { double d = 0; for (size_t i = from; i < from + n && i < a.size() && i < b.size(); ++i) d = juce::jmax (d, (double) std::abs (a[i] - b[i])); return d; }
static std::shared_ptr<const ClipAudio> hqRamp (double secs, double rate, int ch = 2)   // a 300 Hz tone that swells from 0 to 0.5 (right: upside down): its level and its phase tell the place
{
    juce::AudioBuffer<float> b (ch, (int) (secs * rate));
    for (int i = 0; i < b.getNumSamples(); ++i) for (int c = 0; c < ch; ++c) b.setSample (c, i, (float) ((c == 0 ? 0.5 : -0.5) * (double) i / b.getNumSamples() * std::sin (juce::MathConstants<double>::twoPi * 300.0 * i / rate)));
    return ClipAudio::make ("ramp", std::move (b), rate);
}

// a made-up plug-in. synth: three stereo outputs, a steady level on each (0.1, 0.2, 0.3) while a note is held; effect: hands on what comes in at its side-chain input
struct HqFakePlugin : public juce::AudioPluginInstance
{
    explicit HqFakePlugin (bool s) : juce::AudioPluginInstance (s ? BusesProperties().withOutput ("Main", juce::AudioChannelSet::stereo(), true).withOutput ("Two", juce::AudioChannelSet::stereo(), false).withOutput ("Three", juce::AudioChannelSet::stereo(), false)
                                                                  : BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true).withInput ("Side", juce::AudioChannelSet::stereo(), false).withOutput ("Out", juce::AudioChannelSet::stereo(), true)), synth (s) {}
    std::vector<juce::MidiMessage> got;   // (what it heard)
    const juce::String getName() const override { return "Fake"; }
    void fillInPluginDescription (juce::PluginDescription& d) const override { d.name = "Fake"; }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override
    {
        for (const auto e : m) { if (got.size() < 4000) got.push_back (e.getMessage()); if (e.getMessage().isNoteOn()) held = true; if (e.getMessage().isNoteOff() || e.getMessage().isAllNotesOff()) held = false; }
        if (synth)
        {
            for (int bus = 0; bus < getBusCount (false); ++bus)
                if (auto* o = getBus (false, bus); o != nullptr && o->isEnabled())
                    for (int c = 0; c < 2; ++c) { const int ch = getChannelIndexInProcessBlockBuffer (false, bus, c); for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (ch, i, held ? 0.1f * (float) (bus + 1) * ((n + i) / 50 % 2 ? 1.0f : -1.0f) : 0.0f); }
            n += b.getNumSamples();
            return;
        }
        auto* sd = getBus (true, 1);
        for (int c = 0; c < 2; ++c)
            if (sd != nullptr && sd->isEnabled()) b.copyFrom (c, 0, b, getChannelIndexInProcessBlockBuffer (true, 1, c), 0, b.getNumSamples()); else b.clear (c, 0, b.getNumSamples());
    }
    bool isBusesLayoutSupported (const BusesLayout&) const override { return true; }
    double getTailLengthSeconds() const override { return 0.0; }
    bool acceptsMidi() const override { return synth; }
    bool producesMidi() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
    bool synth, held = false; int n = 0;
};

static juce::String ftHq()
{
    juce::String log;
    auto line = [&log] (const juce::String& what, bool ok, const juce::String& nums) { log << "hq: " << what << ": " << (ok ? "OK" : "FAIL") << " (" << nums << ")" << juce::newLine; };
    auto num = [] (double v, int d = 3) { return juce::String (v, d); };

    // ---- a song that says nothing has the old sound; a new one the new sound; both survive the file
    {
        auto a = std::make_unique<Song>(), b = std::make_unique<Song>();
        a->initEmpty(); a->hqSound = true; a->sigNum = 7; a->sigDen = 8;
        const bool r1 = b->fromVar (a->toVar());
        auto v = a->toVar(); v.getDynamicObject()->removeProperty ("hq");
        auto c = std::make_unique<Song>(); c->hqSound = true; c->fromVar (v);
        line ("the switch and the meter in the song file", r1 && b->hqSound && b->sigNum == 7 && b->sigDen == 8 && ! c->hqSound, juce::String ((int) b->hqSound) + " " + juce::String (b->sigNum) + "/" + juce::String (b->sigDen) + ", absent " + juce::String ((int) c->hqSound));
    }
    // ---- stereo samples: the right channel stays right
    for (const bool hq : { false, true })
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 64, 1); s.hqSound = hq;
        Instrument in; in.type = Instrument::Sampler; in.sampleRate = 44100.0; in.attack = 0; in.sustain = 1; in.sample.setSize (2, 44100);
        for (int i = 0; i < 44100; ++i) { in.sample.setSample (0, i, 0.5f * std::sin (0.05f * (float) i)); in.sample.setSample (1, i, 0.5f * std::sin (0.11f * (float) i)); }
        s.instruments[0] = in; s.patterns[0].at (0, 0) = { 60, 0, kNone, 0, 0 };
        std::vector<float> r; const auto l = hqStereo (s, 0.8, r);
        std::vector<float> d (l.size()); for (size_t i = 0; i < l.size(); ++i) d[i] = l[i] - r[i];
        const double side = hqRms (d, 4000, 30000), lev = hqRms (l, 4000, 30000);
        line (hq ? "a stereo sample keeps its two channels" : "an old song plays it as it did (both sides the same)", hq ? side > 0.5 * lev && lev > 0.02 : side < 1.0e-5 && lev > 0.02, "difference " + num (side, 5) + ", level " + num (lev));
    }
    // ---- the limiter: however loud, never over the ceiling, also between the samples
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 64, 1); s.hqSound = true; s.masterVol = 1.5f;
        Instrument in = defaultSynth (0); in.wave = Instrument::Saw; in.gain = 1.0f; in.attack = 0; in.sustain = 1; in.release = 1; s.instruments[0] = in;
        for (int t = 0; t < 12; ++t) { s.tracks[t].inst = 0; s.tracks[t].vol = 1.0f; s.patterns[0].at (t * 2, t) = { 36 + t * 5, 0, kNone, 0, 0 }; }
        std::vector<float> r; const auto l = hqStereo (s, 3.0, r);
        double tp = 0;   // 8 x oversampled with a long windowed sinc
        const std::vector<float>* both[2] = { &l, &r };
        for (const auto* x : both)
            for (size_t i = 32; i + 33 < x->size(); ++i)
                if (std::abs ((*x)[i]) > 0.5f)
                    for (int ph = 0; ph < 8; ++ph)
                    {
                        const double f = ph / 8.0; double y = 0;
                        for (int k = -31; k <= 32; ++k) { const double u = k - f, q = juce::MathConstants<double>::pi * u; y += (*x)[i + (size_t) (k + 32) - 32] * (std::abs (u) < 1.0e-9 ? 1.0 : std::sin (q) / q) * (0.5 + 0.5 * std::cos (q / 33.0)); }
                        tp = juce::jmax (tp, std::abs (y));
                    }
        const double lv = hqRms (l, 44100, 120000);
        line ("twelve saws at full level stay under the ceiling (true peak)", tp < 1.0 && lv > 0.2, "true peak " + num (juce::Decibels::gainToDecibels (tp), 2) + " dBFS, level " + num (lv));
    }
    // ---- audio clips
    for (const bool hq : { false, true })
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 64, 2); s.hqSound = hq; s.bpm = 120.0f; s.masterVol = 0.5f;   // a row = 1/8 s; the pattern 8 s
        AudioClip k; k.track = 2; k.row = 8; k.src = hqRamp (10.0, 48000.0); k.from = 1.0; k.length = 8.5; k.fadeIn = k.fadeOut = 0.0f;
        s.patterns[0].clips.push_back (k); s.order = { 0 }; s.patterns.emplace_back (64); s.order.push_back (1);
        std::vector<float> r, r2, r3; int lat = 0; const auto l = hqStereo (s, 10.5, r, 512, 0, 0, 44100.0, &lat);
        // the place in the sound that plays at song time t (seconds), by its level; and how well the wave itself fits there (1: exactly)
        double gain = 0.0;
        auto place = [&] (const std::vector<float>& v, double t, double src, double& fit)
        {
            double xy = 0, xx = 0, yy = 0; const size_t i0 = (size_t) (t * 44100.0) + (size_t) lat;
            for (size_t i = 0; i < 4410 && i0 + i < v.size(); ++i)
            {
                const double q = src + (double) i / 44100.0, y = 0.05 * q * std::sin (juce::MathConstants<double>::twoPi * 300.0 * q);
                xy += v[i0 + i] * y; xx += (double) v[i0 + i] * v[i0 + i]; yy += y * y;
            }
            fit = xx > 0 && yy > 0 ? xy / std::sqrt (xx * yy) : 0.0;
            return yy > 0 ? xy / yy : 0.0;   // the gain, when the place is right
        };
        double fit = 0, worst = 0, lowFit = 1; gain = place (l, 5.0, 5.0, fit);
        for (double t : { 1.1, 2.0, 5.0, 7.9, 8.2, 9.3 }) { const double g = place (l, t, t, fit); worst = juce::jmax (worst, std::abs (g / gain - 1.0)); lowFit = juce::jmin (lowFit, fit); }
        const double pre = hqPeak (std::vector<float> (l.begin(), l.begin() + 43000)), post = hqRms (l, (size_t) (9.6 * 44100), (size_t) (10.4 * 44100));
        double inv = 0; for (size_t i = 100000; i < 200000; ++i) inv = juce::jmax (inv, (double) std::abs (l[i] + r[i]));
        line (juce::String ("a clip plays from its row, at its own speed, on into the next pattern") + (hq ? "" : " (old sound)"), gain > 0.1 && worst < 0.01 && lowFit > 0.9995 && pre < 1.0e-6 && post < 1.0e-4 && inv < 1.0e-4,
              "gain " + num (gain) + ", level off by at most " + num (worst * 100, 2) + " %, fit " + num (lowFit, 5) + ", before it " + num (pre, 6) + ", after it " + num (post, 6));
        // playing from the middle picks the clip up where it is by then; the block size changes nothing
        const auto m = hqStereo (s, 2.0, r2, 512, 0, 32), m2 = hqStereo (s, 10.5, r3, 64);
        double f2 = 0; const double g2 = place (m, 1.0, 5.0, f2);
        line ("starting halfway finds the clip at the right place", std::abs (g2 / gain - 1.0) < 0.01 && f2 > 0.9995, "level " + num (g2 / gain, 4) + ", fit " + num (f2, 5));
        size_t wi = 0; { double w = 0; for (size_t i = 44600; i < 400000; ++i) if (std::abs (l[i] - m2[i]) > w) { w = std::abs (l[i] - m2[i]); wi = i; } }
        line ("the same with another block size", hqDiff (l, m2, 44600, 355000) < 1.0e-4, "largest difference after its first 10 ms " + num (hqDiff (l, m2, 44600, 355000), 6) + " at " + num ((double) wi / 44100.0, 4) + " s");
        // the song file
        auto q = std::make_unique<Song>(); const bool rd = q->fromVar (juce::JSON::parse (juce::JSON::toString (s.toVar())));
        const bool has = rd && q->patterns[0].clips.size() == 1 && q->patterns[0].clips[0].src != nullptr;
        std::vector<float> r4; const auto l2 = has ? hqStereo (*q, 10.5, r4) : std::vector<float>();
        line ("a clip survives the song file", has && q->patterns[0].clips[0].same (k) && hqDiff (l, l2, 0, 400000) < 2.0e-4, has ? "difference " + num (hqDiff (l, l2, 0, 400000), 6) : juce::String ("no clip"));
        { s.tracks[2].mute = true; std::vector<float> x; const auto mu = hqStereo (s, 3.0, x); s.tracks[2].mute = false; line ("a muted track mutes its clips", hqPeak (mu) < 1.0e-6, num (hqPeak (mu), 6)); }
        if (hq)   // effects of the track work on it, and the track list keeps it with its track
        {
            auto& f = s.tracks[2].fx[0]; f.type = 1; hqDefaults (f); f.p[0] = 1; f.p[1] = 12000; f.p[2] = 0;   // a high-pass
            std::vector<float> x; const auto hp = hqStereo (s, 4.0, x); line ("the effects of the track work on its clips", hqRms (hp, 100000, 150000) < 0.05 * hqRms (l, 100000, 150000), num (hqRms (hp, 100000, 150000), 5) + " of " + num (hqRms (l, 100000, 150000), 5));
        }
    }
    // ---- the lane view: split, move, copy, undo
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 64, 2); s.hqSound = true; s.bpm = 120.0f; s.masterVol = 0.5f;
        s.patterns.emplace_back (64); s.order = { 0, 1 };
        auto e = std::make_unique<Engine> (s); TrackerGrid grid (s, *e); LaneView v (s, *e, grid); v.setSize (1200, 500); v.refresh();
        AudioClip k; k.track = 0; k.row = 0; k.src = hqRamp (6.0, 44100.0); k.length = 6.0; k.fadeIn = k.fadeOut = 0.0f;
        s.patterns[0].clips.push_back (k);
        std::vector<float> r; const auto before = hqStereo (s, 7.0, r);
        v.testPickAudio (0, 0);
        const bool cut = v.testSplitAudio (24.0);   // at row 24 = 3 s
        const auto& cl = s.patterns[0].clips;
        const bool two = cl.size() == 2 && cl[1].row == 24 && std::abs (cl[0].length - 3.0) < 1.0e-6 && std::abs (cl[1].from - 3.0) < 1.0e-6 && std::abs (cl[1].length - 3.0) < 1.0e-6;
        const auto after = hqStereo (s, 7.0, r); const double wd = hqDiff (before, after, 0, 300000);
        line ("splitting a clip leaves the sound as it was", cut && two && hqDiff (before, after, 0, 300000) < 1.0e-4, juce::String ((int) cl.size()) + " clips, largest difference, the cut too, " + num (wd, 5));
        v.undo(); const bool u = s.patterns[0].clips.size() == 1 && s.patterns[0].clips[0].same (k);
        v.redo(); const bool rd = s.patterns[0].clips.size() == 2;
        v.undo();
        line ("split: undo and redo", u && rd, juce::String ((int) u) + " " + juce::String ((int) rd));
        v.testPickAudio (0, 0); v.testMoveAudio (64 + 8, 1, true);
        const bool mv = s.patterns[0].clips.size() == 1 && s.patterns[1].clips.size() == 1 && s.patterns[1].clips[0].row == 8 && s.patterns[1].clips[0].track == 1;
        line ("copying a clip to another track and pattern", mv, juce::String ((int) s.patterns[0].clips.size()) + " + " + juce::String ((int) s.patterns[1].clips.size()));
    }
    // ---- delay compensation: a track with a look-ahead effect stays in step with one without
    {
        auto run = [&] (bool fx, int& lat)
        {
            auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 64, 1); s.hqSound = true; s.masterVol = 0.3f;
            s.patterns[0].at (8, 0) = { 60, 0, kNone, 0, 0 }; s.patterns[0].at (8, 1) = { 60, 0, kNone, 0, 0 }; s.tracks[1].inst = 0; s.tracks[0].pan = -1.0f; s.tracks[1].pan = 1.0f;
            if (fx) { auto& f = s.tracks[0].fx[0]; f.type = 8; hqDefaults (f); f.p[0] = 0; }
            std::vector<float> r; const auto l = hqStereo (s, 2.0, r, 512, 0, 0, 44100.0, &lat);
            auto first = [] (const std::vector<float>& v) { const double p = hqPeak (v); for (size_t i = 0; i < v.size(); ++i) if (std::abs (v[i]) > 0.3 * p) return (int) i; return -1; };
            return std::make_pair (first (l), first (r));
        };
        int l0 = 0, l1 = 0; const auto a = run (false, l0), b = run (true, l1);
        line ("delay compensation for the built-in effects", a.first == a.second && std::abs (b.first - b.second) <= 1 && l1 > l0, "off " + juce::String (a.first) + "/" + juce::String (a.second) + ", with a limiter " + juce::String (b.first) + "/" + juce::String (b.second) + ", latency " + juce::String (l0) + " -> " + juce::String (l1));
    }
    // ---- the side chain: a bass that ducks when the kick plays
    {
        auto run = [&] (int side)
        {
            auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 64, 1); s.hqSound = true; s.bpm = 120.0f; s.masterVol = 0.3f;
            Instrument b = defaultSynth (0); b.wave = Instrument::Sine; b.attack = 0; b.sustain = 1; b.release = 2; b.gain = 0.5f; s.instruments.push_back (b);
            Instrument kick = b; kick.gain = 1.0f; s.instruments.push_back (kick);
            s.tracks[0].inst = 1; s.tracks[1].inst = 2; s.tracks[0].pan = -1.0f; s.tracks[1].pan = 1.0f;
            s.patterns[0].at (0, 0) = { 48, 1, kNone, 0, 0 }; s.patterns[0].at (16, 1) = { 36, 2, kNone, 0, 0 };   // from 2 s
            auto& f = s.tracks[0].fx[0]; f.type = 6; hqDefaults (f); f.p[0] = -40; f.p[1] = 10; f.side = side;
            std::vector<float> r; const auto l = hqStereo (s, 3.5, r);
            return juce::Decibels::gainToDecibels (hqRms (l, 120000, 150000) / juce::jmax (1.0e-9, hqRms (l, 50000, 80000)));
        };
        const double own = run (-1), other = run (1);
        line ("a Compress with a side chain ducks when the other track plays", std::abs (own) < 0.5 && other < -6.0, "without " + num (own, 1) + " dB, with " + num (other, 1) + " dB");
    }
    // ---- plug-ins (a made-up one): its extra outputs play into the next tracks; its side chain hears the other track; both can be switched while it is loaded
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 64, 1); s.hqSound = true; s.masterVol = 0.5f; s.bpm = 60.0f;
        Instrument pi; pi.type = Instrument::Plugin; pi.gain = 1.0f; pi.name = "Fake"; s.instruments.push_back (pi); const int ii = (int) s.instruments.size() - 1;
        s.tracks[3].inst = ii; s.patterns[0].at (0, 3) = { 60, ii, kNone, 0, 0 };
        for (int t = 0; t < 8; ++t) { s.tracks[t].vol = 1.0f; s.tracks[t].pan = 0.0f; }
        Engine* eng = nullptr; auto eh = std::make_unique<Engine> (s); eng = eh.get(); eng->prepareToPlay (512, 44100.0);
        eng->setInstrumentPlugin (ii, std::make_unique<HqFakePlugin> (true));
        auto level = [&] { eng->play (0, 0); juce::AudioBuffer<float> b (2, 512); double p = 0; for (int k = 0; k < 60; ++k) { b.clear(); juce::AudioSourceChannelInfo in (&b, 0, 512); eng->getNextAudioBlock (in); if (k > 40) p = juce::jmax (p, (double) b.getRMSLevel (0, 0, 512)); } eng->stop(); return p; };
        const double one = level();
        s.instruments[(size_t) ii].multiOut = true; eng->rebusInstrument (ii);
        const double three = level();
        s.tracks[4].mute = true; const double no2 = level(); s.tracks[4].mute = false; s.tracks[5].mute = true; const double no3 = level(); s.tracks[5].mute = false;
        s.instruments[(size_t) ii].multiOut = false; eng->rebusInstrument (ii); const double back = level();
        line ("extra outputs of a plug-in play into the next tracks", one > 0.01 && std::abs (three / one - 6.0) < 0.3 && std::abs (no2 / one - 4.0) < 0.3 && std::abs (no3 / one - 3.0) < 0.3 && std::abs (back / one - 1.0) < 0.05,
              "main alone 1, all three " + num (three / one, 2) + ", second track muted " + num (no2 / one, 2) + ", third muted " + num (no3 / one, 2) + ", switched off again " + num (back / one, 2));
    }
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 64, 1); s.hqSound = true; s.masterVol = 0.5f; s.bpm = 60.0f;
        Instrument a = defaultSynth (0); a.attack = 0; a.sustain = 1; a.gain = 0.5f; s.instruments.push_back (a); s.tracks[1].inst = 1; s.patterns[0].at (0, 1) = { 60, 1, kNone, 0, 0 };
        s.tracks[1].vol = 1.0f; s.tracks[0].pan = -1.0f; s.tracks[1].pan = 1.0f;   // what track 0 gives (left) can only come through the side chain
        s.tracks[0].fx[0].type = kPluginFx;
        auto eh = std::make_unique<Engine> (s); Engine& e = *eh; e.prepareToPlay (512, 44100.0); e.setFxPlugin (0, 0, std::make_unique<HqFakePlugin> (false));
        auto level = [&] { e.play (0, 0); juce::AudioBuffer<float> b (2, 512); double p = 0; for (int k = 0; k < 60; ++k) { b.clear(); juce::AudioSourceChannelInfo in (&b, 0, 512); e.getNextAudioBlock (in); if (k > 30) p = juce::jmax (p, (double) b.getRMSLevel (0, 0, 512)); } e.stop(); return p; };
        const double off = level(); s.tracks[0].fx[0].side = 1; e.rebusFx (0, 0); const double on = level();
        line ("a plug-in effect hears its side chain", off < 1.0e-6 && on > 0.01, "without " + num (off, 6) + ", with " + num (on));
    }
    // ---- the Convolver with an impulse response of your own, through the song file
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 64, 1); s.hqSound = true; s.masterVol = 0.3f;
        s.patterns[0].at (0, 0) = { 60, 0, kNone, 0, 0 };
        juce::AudioBuffer<float> ir (2, 44100); ir.clear(); for (int c = 0; c < 2; ++c) { ir.setSample (c, 0, 1.0f); ir.setSample (c, 22050, 1.0f); }   // the sound and one echo, half a second later
        auto& f = s.tracks[0].fx[0]; f.type = 13; hqDefaults (f); f.impulse = ImpulseFile::make ("echo", std::move (ir), 44100.0);
        for (int i = 0; i < effectDef (13).numParams; ++i) if (juce::String (effectDef (13).params[i].name) == "Mix" || juce::String (effectDef (13).params[i].name) == "Own file") f.p[i] = 1.0f;
        std::vector<float> r; const auto l = hqStereo (s, 1.0, r);
        const double own = hqRms (l, 0, 5000), early = hqRms (l, 8000, 20000), late = hqRms (l, 22000, 27000);
        auto q = std::make_unique<Song>(); q->fromVar (juce::JSON::parse (juce::JSON::toString (s.toVar())));
        const auto l2 = hqStereo (*q, 1.0, r);
        line ("an impulse response of your own", f.impulse != nullptr && own > 1.0e-3 && late > 20.0 * early && std::abs (late / own - 1.0) < 0.2, "the hit " + num (own, 6) + ", between " + num (early, 6) + ", its echo " + num (late, 6));
        line ("the impulse response in the song file", q->tracks[0].fx[0].impulse != nullptr && hqDiff (l, l2, 0, 40000) < 1.0e-4, "difference " + num (hqDiff (l, l2, 0, 40000), 6));
    }
    // ---- recorded samples are kept in 24 bits
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp; s.initEmpty(); Instrument in; in.type = Instrument::Sampler; in.sampleRate = 48000; in.sample.setSize (2, 20000);
        juce::Random rnd (5); for (int c = 0; c < 2; ++c) for (int i = 0; i < 20000; ++i) in.sample.setSample (c, i, 0.0004f * (rnd.nextFloat() - 0.5f) + (i == 100 ? 1.4f : 0.0f));   // very soft, with one loud peak
        s.instruments.push_back (in); auto q = std::make_unique<Song>(); q->fromVar (juce::JSON::parse (juce::JSON::toString (s.toVar())));
        double w = 1; if (q->instruments.size() == s.instruments.size() && q->instruments.back().sample.getNumSamples() == 20000) { w = 0; for (int c = 0; c < 2; ++c) for (int i = 0; i < 20000; ++i) w = juce::jmax (w, (double) std::abs (q->instruments.back().sample.getSample (c, i) - in.sample.getSample (c, i))); }
        line ("a soft recording is saved in 24 bits, over full scale too", w < 4.0e-7, "largest error " + juce::String (w * 1.0e9, 1) + "e-9 (16 bits: 15000e-9)");
    }
    // ---- the meter
    {
        Song s; s.lpb = 4; auto is = [&] (int n, int d, int bar) { s.sigNum = n; s.sigDen = d; return s.rowsPerBar() == bar; };
        line ("rows in a bar", is (4, 4, 16) && is (3, 4, 12) && is (7, 8, 14) && is (6, 8, 12) && is (5, 4, 20), "4/4 16, 3/4 12, 7/8 14, 6/8 12, 5/4 20");
    }
    // ---- undo in the order things were done; a side chain, an impulse response and the meter come back
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 64, 1); undoorder::clear();
        MixUndo mu; mu.reset (s); auto e = std::make_unique<Engine> (s); TrackerGrid grid (s, *e); LaneView v (s, *e, grid); v.setSize (1200, 500); v.refresh();
        s.tracks[0].fx[0].type = 6; hqDefaults (s.tracks[0].fx[0]); s.tracks[0].fx[0].side = 1; mu.poll (s);
        AudioClip k; k.src = hqRamp (1.0, 44100.0); k.length = 1.0; s.patterns[0].clips.push_back (k); v.testPickAudio (0, 0); v.testSplitAudio (2.0);
        s.sigNum = 3; mu.poll (s);
        auto who = [&] (bool redo) -> juce::String { const void* w = undoorder::next (redo, [] (const void*) { return true; }); return w == &mu ? "mixer" : w == &v ? "lanes" : w == nullptr ? "none" : "other"; };
        juce::StringArray seq;
        seq.add (who (false)); mu.undo (s); const bool m1 = s.sigNum == 4;
        seq.add (who (false)); v.undo(); const bool m2 = s.patterns[0].clips.size() == 1;
        seq.add (who (false)); mu.undo (s); const bool m3 = s.tracks[0].fx[0].type == 0;
        seq.add (who (false)); seq.add (who (true)); mu.redo (s); const bool m4 = s.tracks[0].fx[0].type == 6 && s.tracks[0].fx[0].side == 1;
        line ("undo in the order of the work", seq.joinIntoString (" ") == "mixer lanes mixer none mixer" && m1 && m2 && m3 && m4, seq.joinIntoString (" ") + ", " + juce::String ((int) m1) + juce::String ((int) m2) + juce::String ((int) m3) + juce::String ((int) m4));
        undoorder::clear();
    }
    // ---- every effect and every engine with the new sound: finite, not silent, no clicks of NaN
    {
        juce::StringArray bad;
        for (int t = 1; t < kNumEffects; ++t)
        {
            if (t == kPluginFx) continue;
            auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 64, 1); s.hqSound = true;
            for (int i = 0; i < 8; ++i) s.patterns[0].at (i * 4, 0) = { 48 + i, 0, kNone, 0, 0 };
            s.tracks[0].fx[0].type = t; hqDefaults (s.tracks[0].fx[0]);
            std::vector<float> r; const auto l = hqStereo (s, 1.5, r); bool fin = true; for (float x : l) fin = fin && std::isfinite (x);
            if (! fin || hqPeak (l) > 1.0 || hqPeak (l) < 1.0e-4) bad.add (effectDef (t).name + juce::String (" ") + num (hqPeak (l)));
        }
        for (int en = 0; en < 8; ++en)
        {
            if (en == 6) continue;
            auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 64, 1); s.hqSound = true; s.instruments[0] = defaultSynth (en); s.patterns[0].at (0, 0) = { 60, 0, kNone, 0, 0 };
            std::vector<float> r; const auto l = hqStereo (s, 1.0, r); bool fin = true; for (float x : l) fin = fin && std::isfinite (x);
            if (! fin || hqPeak (l) > 1.0 || hqPeak (l) < 1.0e-4) bad.add ("engine " + juce::String (en) + " " + num (hqPeak (l)));
        }
        line ("every effect and engine with the new sound", bad.isEmpty(), bad.isEmpty() ? juce::String ("all finite, under full scale, sounding") : bad.joinIntoString (", "));
    }
    return log;
}
}
