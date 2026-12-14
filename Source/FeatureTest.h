#pragma once
// Developer self-test (--test-features FILE): exercises the conditional triggers, pattern morphing, history, slicer, modulation matrix
// and live mode on private songs / engines, without any UI.
#include "Engine.h"
#include "Mpe.h"
#include "SampleIndex.h"
#include "MidiImport.h"
#include "Import.h"
#include "PluginOverview.h"
#include "Morph.h"
#include "History.h"
#include "Slicer.h"
#include "Tempo.h"
#include "Metronome.h"
#include "Analyzer.h"
#include "Harmony.h"
#include "SampleFx.h"
#include "PitchEdit.h"
#include "Vst2Format.h"
#include "Coop.h"
#include "PluginHost.h"
#include "SampleView.h"
#include "MixUndo.h"
#include "TrackColour.h"
#include "Multisample.h"
#include "MixerPanel.h"
#include "AnalogPresets.h"
#include "GrooveCore.h"
#include "BeatGen.h"
#include "CpuView.h"
#include "SynthPresets.h"
#include "MidiImport.h"

namespace tk
{
inline std::vector<float> ftRender (Song& s, double secs, std::function<void (Engine&, double)> hook = {}, int liveStart = -1, std::vector<float>* rightOut = nullptr)
{
    auto eh = std::make_unique<Engine> (s);
    Engine& e = *eh;
    e.prepareToPlay (512, 44100.0);
    if (liveStart >= 0) e.playLive (liveStart); else e.play (0, 0);
    std::vector<float> out;
    juce::AudioBuffer<float> buf (2, 512);
    for (double t = 0; t < secs; t += 512.0 / 44100.0)
    {
        if (hook) hook (e, t);
        buf.clear();
        juce::AudioSourceChannelInfo info (&buf, 0, 512);
        e.getNextAudioBlock (info);
        for (int i = 0; i < 512; ++i) { out.push_back (0.5f * (buf.getSample (0, i) + buf.getSample (1, i))); if (rightOut) rightOut->push_back (buf.getSample (1, i)); }
    }
    return out;
}

// 0.3.185: the demo songs of the File menu build, and a full section of each sounds (loud enough, no clipping, no broken samples)
inline juce::String ftDemoSongs()
{
    juce::StringArray bad;
    juce::String info;
    for (int which = 0; which < 4; ++which)
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        if (which == 0) s.initTrapDemo(); else if (which == 1) s.initDeepHouseDemo(); else if (which == 2) s.initNeuroDemo(); else s.initVictoryDemo();
        const juce::String nm = s.title;
        const int wantPats = which == 0 ? 11 : which == 1 ? 10 : which == 2 ? 17 : 11;
        const int wantBars = which == 2 ? 66 : which == 3 ? 80 : wantPats * 8;   // (Ferrofluid: 132 bars with a chord mark every two bars; Bitcrushed Victory: 80 bars in its patterns (96 played), a mark at every change)
        int notes = 0, chords = 0;
        for (auto& p : s.patterns) { chords += (int) p.chords.size(); for (auto& c : p.cells) if (c.note >= 0) ++notes; }
        int bars = 0; for (auto& p : s.patterns) bars += p.numRows / 16;
        const bool chordsOk = which == 3 ? (bars == wantBars && chords >= 60) : chords == wantBars;
        if (which == 3 && (s.visualRig.mode != 1 || s.visualRig.sections.size() < 10 || s.visualRig.lanes.size() < 3 || ! s.visualRig.text.on))
            bad.add (nm + ": the Visual synth show is missing");
        if ((int) s.patterns.size() != wantPats || (int) s.order.size() != (which == 3 ? 13 : wantPats) || ! chordsOk || notes < 2000)
            bad.add (nm + ": " + juce::String ((int) s.patterns.size()) + " patterns, " + juce::String (notes) + " notes, " + juce::String (chords) + " chord marks");
        if (which == 2)   // 0.3.255: every sound of Ferrofluid is in the program and can be read (OGG and WAV)
        {
            int zones = 0;
            for (auto& in : s.instruments) if (in.zones != nullptr) for (auto& z : *in.zones) { ++zones; if (z.sample.getNumSamples() == 0 || z.sample.getMagnitude (0, z.sample.getNumSamples()) < 0.01f) bad.add (nm + ": no sound in " + z.name); }
            if (zones < 92) bad.add (nm + ": " + juce::String (zones) + " sounds");
        }
        auto eh = std::make_unique<Engine> (s);
        Engine& e = *eh;
        e.prepareToPlay (512, 44100.0);
        e.play (which == 0 ? 1 : which == 1 ? 5 : which == 2 ? 4 : 4, 0);   // the first hook / the main part / the anthem
        juce::AudioBuffer<float> buf (2, 512);
        double sum = 0.0; float peak = 0.0f; bool finite = true; long n = 0;
        for (int i = 0; i < (int) (6.0 * 44100.0 / 512.0); ++i)
        {
            buf.clear();
            juce::AudioSourceChannelInfo ci (&buf, 0, 512);
            e.getNextAudioBlock (ci);
            for (int c = 0; c < 2; ++c)
                for (int k = 0; k < 512; ++k) { const float v = buf.getSample (c, k); finite = finite && std::isfinite (v); peak = juce::jmax (peak, std::abs (v)); sum += (double) v * v; ++n; }
        }
        const double rms = std::sqrt (sum / (double) juce::jmax (1L, n));
        if (! finite || rms < 0.05 || peak >= 1.0f) bad.add (nm + ": rms " + juce::String (rms, 3) + ", peak " + juce::String (peak, 3) + (finite ? "" : ", broken samples"));
        info << (info.isEmpty() ? "" : "; ") << nm << " rms " << juce::String (rms, 3) << " peak " << juce::String (peak, 3) << ", " << notes << " notes";
    }
    return "demo songs (" + info + ")" + juce::String (bad.isEmpty() ? " - ok" : " - " + bad.joinIntoString ("; ") + "  FAIL") + "\n";
}

inline float ftRms (const std::vector<float>& v, double a, double b)
{
    const size_t i0 = (size_t) (a * 44100.0), i1 = juce::jmin (v.size(), (size_t) (b * 44100.0));
    double s = 0.0; size_t n = 0;
    for (size_t i = i0; i < i1; ++i) { s += (double) v[i] * v[i]; ++n; }
    return n ? (float) std::sqrt (s / (double) n) : 0.0f;
}

inline Instrument ftClick()
{
    Instrument in;
    in.type = Instrument::Sampler;
    in.sample.setSize (1, 200);
    for (int i = 0; i < 200; ++i) in.sample.setSample (0, i, 0.9f * (1.0f - i / 200.0f));
    in.sampleRate = 44100.0; in.attack = 0.0f; in.release = 0.002f; in.gain = 1.0f; in.rootNote = 60;
    return in;
}

inline void ftBase (Song& s, int rows, int passes)
{
    s.initEmpty();
    s.bpm = 240.0f; s.lpb = 4; s.ticks = 6;
    s.instruments.clear(); s.instruments.push_back (ftClick());
    s.patterns.clear(); s.patterns.emplace_back (rows);
    s.order.assign ((size_t) passes, 0);
    s.tracks[0].inst = 0;
}

// (a function of its own: runFeatureTests has so many locals that one more Song on its stack frame overflowed the stack)
static juce::String ftHardware()
{
    juce::String log;
    {
        // ext.Hardware: a song with a hardware instrument is played into a test port; the notes, bank / program, controller routes, clock and the stop
        // messages that arrive must be right, and the instrument must survive saving and loading
        juce::StringArray bad;
        auto songHeap = std::make_unique<Song>(); Song& s = *songHeap;   // (a Song is big: not on the stack)
        s.instruments.clear();
        Instrument hi; hi.type = Instrument::Hardware; hi.name = "ext.Hardware"; hi.hwPort = "(test)"; hi.hwChan = 3; hi.hwBank = 130; hi.hwProgram = 5; hi.hwClock = true;
        hi.hwTranspose = 2; hi.hwTime = 0.0f;
        { HwRoute r; r.cc = 7; r.src = HwSrcFixed; r.centre = 100; hi.hwRoutes.push_back (r); }
        { HwRoute r; r.cc = 74; r.src = HwSrcLfo; r.rate = 4.0f; r.depth = 1.0f; r.centre = 64; hi.hwRoutes.push_back (r); }
        { HwRoute r; r.cc = 1; r.src = HwSrcVelocity; r.depth = 1.0f; r.centre = 64; hi.hwRoutes.push_back (r); }
        { HwRoute r; r.target = HwTargetBend; r.src = HwSrcLfo; r.beats = 1.0f; r.depth = 0.5f; hi.hwRoutes.push_back (r); }
        s.instruments.push_back (hi);
        const auto back = Song::instrumentFromVar (Song::instrumentToVar (hi, false));
        if (back.type != Instrument::Hardware || back.hwPort != hi.hwPort || back.hwChan != 3 || back.hwBank != 130 || back.hwProgram != 5 || ! back.hwClock || back.hwTranspose != 2
            || back.hwRoutes.size() != 4 || back.hwRoutes[1].cc != 74 || back.hwRoutes[1].rate != 4.0f || back.hwRoutes[3].target != HwTargetBend || back.hwRoutes[3].beats != 1.0f)
            bad.add ("save / load loses settings");
        s.bpm = 120.0f; s.lpb = 4; s.ticks = 6;
        if (s.patterns.empty()) s.patterns.emplace_back (8);
        s.patterns[0] = Pattern (8);
        auto put = [&s] (int row, int note, int vol, char fx = 0, int fv = 0) { auto& c = s.patterns[0].at (row, 0); c.note = note; c.inst = 0; c.vol = vol; c.fx = fx; c.fxVal = fv; };
        put (0, 60, 96); put (2, 64, 64); s.patterns[0].at (4, 0).note = kNoteOff; put (6, 67, 127, 'Q', 128);
        s.order = { 0 };
        HardwareMidi hub;
        auto eh = std::make_unique<Engine> (s);
        Engine& e = *eh;
        e.setHardware (&hub);
        e.prepareToPlay (512, 44100.0);
        e.endOnWrap = true; e.loopPattern = false;
        e.play (0, 0);
        juce::AudioBuffer<float> buf (2, 512);
        for (int i = 0; i < 130; ++i) { buf.clear(); juce::AudioSourceChannelInfo info (&buf, 0, 512); e.getNextAudioBlock (info); }   // ~1.5 s: the 1 s song, then stopped
        juce::Thread::sleep (3000);   // (the MIDI thread sends each message at its time)
        const auto ev = hub.takeCaptured();
        int on = 0, off = 0, pc = 0, bank = 0, clk = 0, start = 0, stop = 0, c74 = 0, c7 = 0, c1 = 0, bend = 0, panic = 0, badVal = 0, wrongChan = 0;
        int firstOn60 = -1, firstOff60 = -1, onNote67 = 0;
        for (size_t i = 0; i < ev.size(); ++i)
        {
            const auto& m = ev[i];
            const int st = m.b[0] & 0xf0, ch = (m.b[0] & 15) + 1;
            if (m.b[0] == 0xF8) { ++clk; continue; }
            if (m.b[0] == 0xFA) { ++start; continue; }
            if (m.b[0] == 0xFC) { ++stop; continue; }
            if (ch != 3) ++wrongChan;
            if (st == 0x90) { ++on; if (m.b[1] == 62 && firstOn60 < 0) firstOn60 = (int) i; if (m.b[1] == 69) ++onNote67; if (m.b[2] < 1) ++badVal; }
            else if (st == 0x80) { ++off; if (m.b[1] == 62 && firstOff60 < 0) firstOff60 = (int) i; }
            else if (st == 0xC0) { ++pc; if (m.b[1] != 5) ++badVal; }
            else if (st == 0xE0) ++bend;
            else if (st == 0xB0)
            {
                if (m.b[1] == 0 || m.b[1] == 32) ++bank;
                else if (m.b[1] == 7) { ++c7; if (m.b[2] != 100) ++badVal; }
                else if (m.b[1] == 74) ++c74;
                else if (m.b[1] == 1) ++c1;
                else if (m.b[1] == 123 || m.b[1] == 64) ++panic;
            }
        }
        if (on != 3 || off != 3) bad.add ("notes: " + juce::String (on) + " on / " + juce::String (off) + " off, expected 3 / 3");
        if (onNote67 != 1) bad.add ("transpose");
        if (firstOn60 < 0 || firstOff60 < firstOn60) bad.add ("a note-off came before its note-on");
        if (pc != 1 || bank != 2) bad.add ("bank / program sent " + juce::String (bank) + " / " + juce::String (pc) + " times, expected 2 / 1");
        if (c7 != 1) bad.add ("fixed controller sent " + juce::String (c7) + " times, expected 1");
        if (c74 < 8) bad.add ("LFO controller sent only " + juce::String (c74) + " messages");
        if (c1 < 1) bad.add ("velocity route");
        if (bend < 2) bad.add ("pitch bend route");
        if (clk < 44 || clk > 52) bad.add ("clock ticks: " + juce::String (clk) + ", expected about 48");
        if (start != 1 || stop < 1) bad.add ("start / stop " + juce::String (start) + " / " + juce::String (stop));
        if (panic < 2) bad.add ("no panic at the end");
        if (badVal > 0 || wrongChan > 0) bad.add ("wrong values or channel");
        {   // a real port, when the computer has one: it must open and take a (nearly silent) note
            const auto ports = HardwareMidi::availablePorts();
            if (ports.size() > 0)
            {
                const double now = juce::Time::getMillisecondCounterHiRes();
                hub.noteOn (ports[0], 16, 60, 1, now); hub.noteOff (ports[0], 16, 60, now + 120.0);
                juce::Thread::sleep (500);
                if (! hub.isOpen (ports[0])) bad.add ("could not open the MIDI port " + ports[0]);
            }
        }
        log << "ext.Hardware: notes, bank / program, controller matrix (fixed, LFO, velocity, pitch bend), clock and stop messages reach the port, and the instrument saves and loads"
            << (bad.isEmpty() ? juce::String (" - ok") : " - " + bad.joinIntoString ("; ") + "  FAIL") << "\n";
    }

    return log;
}

// ext.Hardware audio return: the audio input of the device must reach the lane of the track of the instrument, with its gain, mono switch and on/off
static juce::String ftHardwareIn()
{
    juce::String log;
    juce::StringArray bad;
    auto run = [] (bool on, bool mono, float gainDb, int numIn, bool rightSilent, float& rmsL, float& rmsR)
    {
        auto sh = std::make_unique<Song>(); Song& s = *sh;
        s.instruments.clear();
        Instrument hi; hi.type = Instrument::Hardware; hi.name = "ext.Hardware"; hi.hwIn = on; hi.hwInMono = mono; hi.hwInGain = gainDb;
        s.instruments.push_back (hi);
        s.tracks[0].inst = 0;
        auto eh = std::make_unique<Engine> (s);
        Engine& e = *eh;
        e.prepareToPlay (512, 44100.0);
        e.numInputChannels = numIn;
        juce::AudioBuffer<float> buf (2, 512);
        double sl = 0.0, sr2 = 0.0; int cnt = 0;
        for (int b = 0; b < 40; ++b)
        {
            for (int i = 0; i < 512; ++i)
            {
                const float v = 0.5f * std::sin (6.2831853f * 440.0f * (float) (b * 512 + i) / 44100.0f);
                buf.setSample (0, i, v); buf.setSample (1, i, rightSilent ? 0.0f : v);
            }
            juce::AudioSourceChannelInfo info (&buf, 0, 512);
            e.getNextAudioBlock (info);
            if (b >= 20) for (int i = 0; i < 512; ++i) { sl += buf.getSample (0, i) * buf.getSample (0, i); sr2 += buf.getSample (1, i) * buf.getSample (1, i); ++cnt; }
        }
        rmsL = (float) std::sqrt (sl / cnt); rmsR = (float) std::sqrt (sr2 / cnt);
    };
    float l0, r0, l6, r6, lOff, rOff, lNo, rNo, lSt, rSt, lMo, rMo;
    run (true, false, 0.0f, 2, false, l0, r0);
    run (true, false, 6.0f, 2, false, l6, r6);
    run (false, false, 0.0f, 2, false, lOff, rOff);
    run (true, false, 0.0f, 0, false, lNo, rNo);
    run (true, false, 0.0f, 2, true, lSt, rSt);
    run (true, true, 0.0f, 2, true, lMo, rMo);
    if (l0 < 0.05f || std::abs (l0 - r0) > 0.001f) bad.add ("input does not reach the track (" + juce::String (l0, 3) + ")");
    if (std::abs (l6 / juce::jmax (1.0e-6f, l0) - 1.995f) > 0.03f) bad.add ("gain: ratio " + juce::String (l6 / juce::jmax (1.0e-6f, l0), 3));
    if (lOff > 1.0e-4f || rOff > 1.0e-4f) bad.add ("audio return off still sounds");
    if (lNo > 1.0e-4f) bad.add ("no input channels still sounds");
    if (lSt < 0.05f || rSt > 1.0e-3f) bad.add ("stereo input keeps its sides apart");
    if (std::abs (lMo - l0) > 0.003f || std::abs (rMo - l0) > 0.003f) bad.add ("mono puts input 1 on both sides");
    log << "ext.Hardware audio return: the input reaches the track of the instrument, with gain, mono switch and on / off"
        << (bad.isEmpty() ? juce::String (" - ok") : " - " + bad.joinIntoString ("; ") + "  FAIL") << "\n";
    return log;
}

static juce::String ftSampleIndex()
{
    juce::String log; juce::StringArray bad;
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tk_sample_index_test");
    dir.deleteRecursively();
    auto writeWav = [&] (const juce::String& rel, const std::vector<float>& d)
    {
        auto f = dir.getChildFile (rel); f.getParentDirectory().createDirectory();
        juce::WavAudioFormat wf;
        if (auto os = f.createOutputStream())
            if (std::unique_ptr<juce::AudioFormatWriter> w (wf.createWriterFor (os.get(), 44100.0, 1, 16, {}, 0)); w != nullptr)
            {
                os.release();
                juce::AudioBuffer<float> b (1, (int) d.size());
                for (size_t i = 0; i < d.size(); ++i) b.setSample (0, (int) i, d[i]);
                w->writeFromAudioSampleBuffer (b, 0, (int) d.size());
            }
    };
    const double sr = 44100.0, tp = juce::MathConstants<double>::twoPi;
    {   // a kick: a sine that drops in pitch
        std::vector<float> d ((size_t) (0.4 * sr));
        double ph = 0; for (size_t i = 0; i < d.size(); ++i) { const double t = (double) i / sr; ph += tp * (50.0 + 90.0 * std::exp (-t * 30.0)) / sr; d[i] = (float) (std::sin (ph) * std::exp (-t * 7.0)); }
        writeWav ("Drums/House/kick_01.wav", d);
    }
    {   // a loop: two bars at 120 BPM, a noise click on every eighth, louder on the beats
        std::vector<float> d ((size_t) (4.0 * sr)); juce::Random rnd (7);
        for (int k = 0; k < 16; ++k)
            for (int i = 0; i < (int) (0.05 * sr); ++i) { const size_t p = (size_t) (k * 0.25 * sr) + (size_t) i; if (p < d.size()) d[p] = (rnd.nextFloat() * 2.0f - 1.0f) * (k % 2 == 0 ? 0.8f : 0.4f) * (float) std::exp (-i / (0.01 * sr)); }
        writeWav ("Loops/loop_120.wav", d);
    }
    {   // a pad: A minor chord, held
        std::vector<float> d ((size_t) (6.0 * sr));
        for (size_t i = 0; i < d.size(); ++i) { const double t = (double) i / sr; d[i] = (float) (0.2 * (std::sin (tp * 220.0 * t) + std::sin (tp * 261.63 * t) + std::sin (tp * 329.63 * t)) * (0.5 + 0.5 * std::sin (tp * 0.2 * t))); }
        writeWav ("Pads/pad_chord.wav", d);
    }
    {   // a pitched one-shot: A3
        std::vector<float> d ((size_t) (0.8 * sr));
        for (size_t i = 0; i < d.size(); ++i) { const double t = (double) i / sr; d[i] = (float) ((std::sin (tp * 220.0 * t) + 0.3 * std::sin (tp * 440.0 * t)) * 0.5 * std::exp (-t * 3.0)); }
        writeWav ("tone_A3.wav", d);
    }
    const auto cache = dir.getChildFile ("cache.json");
    int firstCount = 0, secondAnalysed = -1, secondCount = 0;
    {
        SampleIndex idx (cache);
        idx.setRoot (dir);
        idx.scanBlocking (30000);
        auto v = idx.snapshot(); firstCount = (int) v.size();
        auto find = [&] (const char* name) -> const SampleInfo* { for (auto& s : v) if (s.path.containsIgnoreCase (name)) return &s; return nullptr; };
        auto* k = find ("kick_01"); auto* l = find ("loop_120"); auto* p = find ("pad_chord"); auto* t = find ("tone_A3");
        if (k == nullptr || l == nullptr || p == nullptr || t == nullptr) bad.add ("a file is missing from the index");
        else
        {
            if (k->kind != 0 || k->type != "kick" || ! k->style.contains ("house") || k->pack != "Drums") bad.add ("kick: one-shot, type kick, style house, pack Drums (got kind " + juce::String (k->kind) + " " + k->type + " / " + k->style + " / " + k->pack + ")");
            if (l->kind != 1 || std::abs (l->bpm - 120.0f) > 2.0f) bad.add ("loop: kind loop at 120 BPM (got kind " + juce::String (l->kind) + ", " + juce::String (l->bpm) + ")");
            if (p->kind != 2 || p->root != 9 || p->scale != 1) bad.add ("pad: long, A minor (got kind " + juce::String (p->kind) + ", root " + juce::String (p->root) + ", scale " + juce::String (p->scale) + ")");
            if (t->kind != 0 || t->note != 57) bad.add ("tone: one-shot, note 57 (got kind " + juce::String (t->kind) + ", note " + juce::String (t->note) + ")");
        }
    }
    {
        SampleIndex idx (cache);   // loads the cache: nothing changed, so nothing is analysed again
        secondCount = (int) idx.snapshot().size();
        idx.scanBlocking (30000);
        secondAnalysed = idx.getAnalysedCount();
    }
    {   // hand-made corrections: applied, remembered by a new index, undone again
        SampleIndex idx (cache);
        const auto kickPath = dir.getChildFile ("Drums/House/kick_01.wav").getFullPathName();
        const juce::String newType = "snare", newStyle = "dnb, jungle";
        idx.setEdits (juce::StringArray (kickPath), 1, &newType, &newStyle);
        auto find = [&] (SampleIndex& ix) { for (auto& s : ix.snapshot()) if (s.path == kickPath) return s; return SampleInfo(); };
        auto a = find (idx);
        if (a.kind != 1 || a.type != "snare" || a.style != "dnb, jungle" || ! a.edited) bad.add ("an edit changes kind, type and style");
        SampleIndex again (cache);
        auto b2 = find (again);
        if (b2.kind != 1 || b2.type != "snare" || ! b2.edited) bad.add ("edits are remembered by a new index");
        again.scanBlocking (30000);
        if (find (again).type != "snare") bad.add ("a rescan keeps the edit");
        again.clearEdits (juce::StringArray (kickPath));
        auto c = find (again);
        if (c.kind != 0 || c.type != "kick" || c.edited) bad.add ("clearing an edit restores the analysed values");
    }
    {   // stopping and restarting a scan in the middle of a bigger folder must be safe (the workers are joined, nothing is left running)
        const auto big = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tk_sample_index_big");
        big.deleteRecursively(); big.createDirectory();
        juce::WavAudioFormat wf; juce::Random rnd (3);
        for (int i = 0; i < 240; ++i)
        {
            auto f = big.getChildFile ("Pack" + juce::String (i % 6) + "/s" + juce::String (i) + ".wav"); f.getParentDirectory().createDirectory();
            if (auto os = f.createOutputStream())
                if (std::unique_ptr<juce::AudioFormatWriter> w (wf.createWriterFor (os.get(), 44100.0, 1, 16, {}, 0)); w != nullptr)
                {
                    os.release(); juce::AudioBuffer<float> b2 (1, 9000);
                    for (int k = 0; k < 9000; ++k) b2.setSample (0, k, (rnd.nextFloat() - 0.5f) * (k < 3000 ? 1.0f : 0.1f));
                    w->writeFromAudioSampleBuffer (b2, 0, 9000);
                }
        }
        {
            SampleIndex big1 (dir.getChildFile ("big_cache.json"));
            big1.setRoot (big);
            for (int round = 0; round < 3; ++round) { big1.startScan(); juce::Thread::sleep (15 + 10 * round); big1.cancel(); }
            big1.scanBlocking (60000);
            if ((int) big1.snapshot().size() != 240) bad.add ("a scan that was stopped and restarted three times still finds all 240 files (got " + juce::String ((int) big1.snapshot().size()) + ")");
            big1.startScan();   // and the destructor stops a running scan
        }
        big.deleteRecursively();
    }
    if (firstCount != 4) bad.add ("4 files indexed (got " + juce::String (firstCount) + ")");
    if (secondCount != 4 || secondAnalysed != 0) bad.add ("the cache is reused: 4 entries, 0 analysed (got " + juce::String (secondCount) + ", " + juce::String (secondAnalysed) + ")");
    dir.deleteRecursively();
    log << "Sample library: scans a folder with subfolders, tells one-shots, loops (BPM) and long samples (key) apart, reuses its cache"
        << (bad.isEmpty() ? juce::String (" - ok") : " - " + bad.joinIntoString ("; ") + "  FAIL") << "\n";
    return log;
}

// A MIDI file dropped on a track: chords get note columns, beats become rows, long files run on into the next slot.
static juce::String ftMidiImport()
{
    juce::StringArray bad;
    juce::MidiFile mf; mf.setTicksPerQuarterNote (480);
    juce::MidiMessageSequence a, b;
    auto note = [] (juce::MidiMessageSequence& sq, int n, int vel, double on, double len)
    {
        sq.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) vel), on);
        sq.addEvent (juce::MidiMessage::noteOff (1, n), on + len);
    };
    a.addEvent (juce::MidiMessage::tempoMetaEvent (500000), 0.0);   // 120 BPM
    note (a, 60, 127, 0.0, 480.0); note (a, 64, 100, 0.0, 480.0);   // a two-note chord on beat 1
    note (a, 67, 64, 480.0, 240.0);                                 // an eighth on beat 2
    note (a, 72, 127, 480.0 * 17.0, 480.0);                         // beat 18: row 68, past a 64-row pattern
    note (b, 36, 127, 960.0, 120.0);                                // a second MIDI track: beat 3
    mf.addTrack (a); mf.addTrack (b);

    auto sp = std::make_unique<Song>(); auto& s = *sp; s.initEmpty();   // (a Song is too big for the stack)
    while (s.patterns.size() < 2) s.patterns.emplace_back (64);
    s.order = { 0, 1 };
    const int tracksBefore = s.numTracks;
    const auto pre = importMidi (s, mf, 2, 0, 0, 5, true);
    const auto res = importMidi (s, mf, 2, 0, 0, 5);
    if (! pre.ok || ! res.ok) bad.add ("import failed: " + res.error);
    if (pre.columnsAdded != 1 || s.columnsOf (2) != 2 || s.numTracks != tracksBefore + 1) bad.add ("a chord adds one note column (added " + juce::String (pre.columnsAdded) + ")");
    const auto& p0 = s.patterns[0]; const auto& p1 = s.patterns[1];
    if (p0.at (0, 2).note != 60 || p0.at (0, 3).note != 64) bad.add ("the chord is on row 0 in two columns");
    if (p0.at (0, 2).vol != kNone || p0.at (0, 3).vol != 101 || p0.at (0, 2).inst != 5) bad.add ("velocity becomes the volume, the instrument is set");
    if (p0.at (4, 2).note != 67 || p0.at (6, 2).note != kNoteOff || p0.at (4, 3).note != kNoteOff) bad.add ("beat 2 is row 4, notes end with a note-off");
    if (p1.at (4, 2).note != 72) bad.add ("row 68 runs on into the next slot (row 4 of the second pattern)");
    if (p0.at (8, 4).note != 36) bad.add ("the second MIDI track lands on the next song track");
    if (res.notes != 5 || res.tracks != 2 || res.dropped != 0 || std::abs (res.fileBpm - 120.0) > 0.01) bad.add ("5 notes on 2 tracks, 120 BPM (got " + juce::String (res.notes) + ", " + juce::String (res.tracks) + ", " + juce::String (res.fileBpm) + ")");
    // one slot only: the note past the end is counted as not fitting
    auto sp2 = std::make_unique<Song>(); auto& s2 = *sp2; s2.initEmpty(); while (s2.patterns.size() < 1) s2.patterns.emplace_back (64); s2.order = { 0 };
    importMidi (s2, mf, 0, 0, 0, 0, true);
    const auto r2 = importMidi (s2, mf, 0, 0, 0, 0);
    if (r2.notes != 4 || r2.dropped != 1) bad.add ("a note past the end of the song is reported (wrote " + juce::String (r2.notes) + ", dropped " + juce::String (r2.dropped) + ")");
    return juce::String ("MIDI drop: notes land on the track from the drop row, chords get columns, long files run into the next slot")
         + (bad.isEmpty() ? juce::String (" - ok") : " - " + bad.joinIntoString ("; ") + "  FAIL") + juce::String::charToString (10);
}

// MPE self-test (a function of its own: runFeatureTests has too many locals for one more Song on its stack frame)
inline juce::AudioBuffer<float> ftDrumLoop (double bpm, int beats, double sr, double tail = 0.0)
{
    const int n = (int) std::lround ((beats * 60.0 / bpm + tail) * sr);
    juce::AudioBuffer<float> b (1, n);
    juce::Random rnd (3);
    for (int i = 0; i < n; ++i) b.setSample (0, i, (rnd.nextFloat() - 0.5f) * 0.0005f);
    auto hit = [&] (double t, int kind)
    {
        const int p0 = (int) std::lround (t * sr);
        for (int i = 0; i < (int) (0.18 * sr) && p0 + i < n; ++i)
        {
            const double tt = i / sr;
            float x = 0.0f;
            if (kind == 0) x = 0.9f * std::sin (juce::MathConstants<double>::twoPi * (50.0 + 90.0 * std::exp (-tt * 40.0)) * tt) * (float) std::exp (-tt * 18.0);
            else if (kind == 1) x = 0.5f * (rnd.nextFloat() - 0.5f) * 2.0f * (float) std::exp (-tt * 25.0);
            else x = 0.25f * (rnd.nextFloat() - 0.5f) * 2.0f * (float) std::exp (-tt * 90.0);
            b.setSample (0, p0 + i, b.getSample (0, p0 + i) + x);
        }
    };
    for (int k = 0; k < beats; ++k)
    {
        const double t = k * 60.0 / bpm;
        hit (t, (k % 2 == 0) ? 0 : 1);
        hit (t + 30.0 / bpm, 2);
    }
    return b;
}

inline int ftZeroCross (const std::vector<float>& a, double t0, double t1)
{
    int c = 0;
    for (size_t i = (size_t) (t0 * 44100.0) + 1; i < juce::jmin (a.size(), (size_t) (t1 * 44100.0)); ++i) if (a[i - 1] < 0.0f && a[i] >= 0.0f) ++c;
    return c;
}

inline double gKeepResidual = 0.0;

inline void ftTempoTest (juce::String& log)
{
    const double sr = 44100.0;
    {   // keep length on a sample with hits: attacks must stay sharp and nothing may play before a hit (pre-echo)
        double peakR[2] = { 0, 0 }, pre[2] = { 0, 0 };
        for (int off = 0; off < 2; ++off)
        {
            gKeepNoTransient = off == 1;
            auto sp = std::make_unique<Song>(); Song& s = *sp;
            ftBase (s, 64, 1); s.bpm = 60.0f;
            Instrument in; in.type = Instrument::Sampler; in.sampleRate = sr; in.rootNote = 60; in.attack = 0.0f; in.gain = 1.0f; in.release = 0.01f;
            in.keepLength = true; in.grainMs = 40.0f;
            in.sample.setSize (1, (int) (2.5 * sr));
            juce::Random rnd (11);
            for (int i = 0; i < in.sample.getNumSamples(); ++i) in.sample.setSample (0, i, 0.08f * std::sin (juce::MathConstants<float>::twoPi * 110.0f * (float) i / (float) sr));
            double inPeak = 0.0;
            for (double t : { 0.5, 1.3 })
                for (int i = 0; i < (int) (0.06 * sr); ++i)
                {
                    const int p = (int) (t * sr) + i;
                    const float x = 0.8f * (rnd.nextFloat() - 0.5f) * 2.0f * (float) std::exp (-i / (0.012 * sr));
                    in.sample.setSample (0, p, in.sample.getSample (0, p) + x);
                    inPeak = juce::jmax (inPeak, (double) std::abs (in.sample.getSample (0, p)));
                }
            s.instruments[0] = in;
            s.patterns[0].at (0, 0) = { 63, 0, kNone, 0, 0 };
            TempoSync ts; ts.tick (s, true);
            const auto a2 = ftRender (s, 2.2);
            double pk = 0.0, pe = 0.0;
            for (double t : { 0.5, 1.3 })
            {
                for (size_t i = (size_t) ((t - 0.004) * sr); i < (size_t) ((t + 0.03) * sr); ++i) pk = juce::jmax (pk, (double) std::abs (a2[i]));
                for (size_t i = (size_t) ((t - 0.03) * sr); i < (size_t) ((t - 0.004) * sr); ++i) pe = juce::jmax (pe, (double) std::abs (a2[i]));
            }
            peakR[off] = pk / (inPeak * 0.8 * 0.64 + 1.0e-9);   // (gain of the sampler path measured on the steady bed below)
            pre[off] = pe;
        }
        gKeepNoTransient = false;
        log << "keep length hits: attack peak " << juce::String (peakR[0], 2) << " (without hit handling " << juce::String (peakR[1], 2) << "), loudest thing 4-30 ms before a hit "
            << juce::String (pre[0], 3) << " (without " << juce::String (pre[1], 3) << ", the 110 Hz bed is 0.05) " << (pre[0] < 0.12 && pre[0] < pre[1] * 0.6 ? "ok" : "FAIL") << "\n";
    }
    {   // stretch keeps hits sharp
        const auto loop = ftDrumLoop (128.0, 8, sr);
        double pk[2] = { 0, 0 }, pe[2] = { 0, 0 };
        for (int kh = 0; kh < 2; ++kh)
        {
            const auto st = stretchWsola (loop, sr, 120.0 / 128.0, 2, kh == 1);
            for (int k = 1; k < 8; k += 2)   // the snares (every second beat)
            {
                const double t = k * 60.0 / 120.0;
                double m = 0.0, e = 0.0;
                for (size_t i = (size_t) ((t - 0.002) * sr); i < (size_t) ((t + 0.03) * sr); ++i) m = juce::jmax (m, (double) std::abs (st.getSample (0, (int) i)));
                for (size_t i = (size_t) ((t - 0.02) * sr); i < (size_t) ((t - 0.004) * sr); ++i) e = juce::jmax (e, (double) std::abs (st.getSample (0, (int) i)));
                pk[kh] += m / 4.0; pe[kh] += e / 4.0;
            }
        }
        log << "stretch hits: snare peak " << juce::String (pk[1], 3) << " (whole-sample stretch " << juce::String (pk[0], 3) << "), 4-20 ms before it " << juce::String (pe[1], 3) << " (" << juce::String (pe[0], 3) << ") "
            << (pk[1] >= pk[0] * 0.98 && pe[1] <= pe[0] + 0.01 ? "ok" : "FAIL") << "\n";
    }
    {   // keep length: a pitched sustained tone should keep a steady level (grains out of phase comb it: the metallic wobble)
        double fl = 0.0;
        {
            auto sp = std::make_unique<Song>(); Song& s = *sp;
            ftBase (s, 64, 1); s.bpm = 60.0f;
            Instrument in; in.type = Instrument::Sampler; in.sampleRate = sr; in.rootNote = 60; in.attack = 0.0f; in.gain = 1.0f; in.release = 0.01f;
            in.keepLength = true; in.grainMs = 40.0f;
            in.sample.setSize (1, (int) (3.0 * sr));
            for (int i = 0; i < in.sample.getNumSamples(); ++i)
            {
                float x = 0.0f;
                for (int h = 1; h <= 6; ++h) x += std::sin (juce::MathConstants<float>::twoPi * 233.0f * (float) h * (float) i / (float) sr) / (float) h;
                in.sample.setSample (0, i, 0.3f * x);
            }
            s.instruments[0] = in;
            s.patterns[0].at (0, 0) = { 63, 0, kNone, 0, 0 };   // a minor third up, same length
            const auto a = ftRender (s, 2.0);
            double mn = 1e9, mx = 0.0, sum = 0.0; int n = 0;
            for (double t = 0.3; t < 1.7; t += 0.01) { const double r = ftRms (a, t, t + 0.02); mn = juce::jmin (mn, r); mx = juce::jmax (mx, r); sum += r; ++n; }
            fl = (mx - mn) / (sum / n);
            {   // how much of the output is NOT the six harmonics at the shifted pitch (grain artefacts: comb, wobble, noise)
                const double f1 = 233.0 * std::pow (2.0, 3.0 / 12.0);
                const size_t i0 = (size_t) (0.3 * sr), i1 = (size_t) (1.7 * sr);
                double tot = 0.0, fit = 0.0;
                for (size_t i = i0; i < i1; ++i) tot += (double) a[i] * a[i];
                for (int h = 1; h <= 6; ++h)
                {
                    double cs = 0.0, sn = 0.0;
                    for (size_t i = i0; i < i1; ++i) { const double ph = juce::MathConstants<double>::twoPi * f1 * h * (double) i / sr; cs += a[i] * std::cos (ph); sn += a[i] * std::sin (ph); }
                    const double n2 = (double) (i1 - i0) / 2.0;
                    fit += (cs * cs + sn * sn) / n2;
                }
                gKeepResidual = 1.0 - fit / tot;
            }
        }
        log << "keep length level wobble " << juce::String (fl, 3) << " (was 0.55 with two unaligned grains; want < 0.1), non-harmonic residue " << juce::String (10.0 * std::log10 (gKeepResidual + 1.0e-12), 1) << " dB " << (fl < 0.1 ? "ok" : "FAIL") << "\n";
    }
    {   // detection
        const auto a = detectBpm (ftDrumLoop (128.0, 8, sr), sr);
        log << "bpm 128 loop of 8 beats: " << juce::String (a.bpm, 2) << " conf " << juce::String (a.confidence, 2) << (std::abs (a.bpm - 128.0f) < 0.4f && a.confidence >= 0.5f ? " ok" : " FAIL") << "\n";
        const auto b = detectBpm (ftDrumLoop (90.0, 16, sr), sr);
        log << "bpm 90 loop of 16 beats: " << juce::String (b.bpm, 2) << " conf " << juce::String (b.confidence, 2) << (std::abs (b.bpm - 90.0f) < 0.4f && b.confidence >= 0.5f ? " ok" : " FAIL") << "\n";
        const auto c = detectBpm (ftDrumLoop (140.0, 8, sr, 0.17), sr);   // not cut on the beat (a tail)
        log << "bpm 140 loop with a tail: " << juce::String (c.bpm, 2) << (std::abs (c.bpm - 140.0f) < 2.5f ? " ok" : " FAIL") << "\n";
        juce::AudioBuffer<float> one (1, (int) (0.4 * sr));
        for (int i = 0; i < one.getNumSamples(); ++i) one.setSample (0, i, 0.5f * std::sin (0.05f * (float) i) * (float) std::exp (-i / 4000.0));
        const auto d = detectBpm (one, sr);
        log << "bpm of a one-shot: " << juce::String (d.bpm, 2) << " (want 0) " << (d.bpm == 0.0f ? "ok" : "FAIL") << "\n";
        juce::AudioBuffer<float> noise (1, (int) (3.0 * sr));
        juce::Random rnd (4);
        for (int i = 0; i < noise.getNumSamples(); ++i) noise.setSample (0, i, (rnd.nextFloat() - 0.5f) * 0.3f);
        const auto e = detectBpm (noise, sr);
        log << "bpm of steady noise: conf " << juce::String (e.confidence, 2) << " (want < 0.5) " << (e.confidence < 0.5f ? "ok" : "FAIL") << "\n";
    }
    {   // time stretch keeps the pitch
        juce::AudioBuffer<float> sine (2, (int) (2.0 * sr));
        for (int i = 0; i < sine.getNumSamples(); ++i) { const float x = 0.5f * std::sin (juce::MathConstants<float>::twoPi * 220.0f * (float) i / (float) sr); sine.setSample (0, i, x); sine.setSample (1, i, -x); }
        for (double sp : { 1.25, 0.8 })
        {
            const auto o = stretchWsola (sine, sr, sp);
            std::vector<float> v; for (int i = 0; i < o.getNumSamples(); ++i) v.push_back (o.getSample (0, i));
            const double secs = o.getNumSamples() / sr;
            const int zc = ftZeroCross (v, 0.2, 1.0);
            const double f = zc / 0.8;
            const double r1 = ftRms (v, 0.1, 0.3), r2 = ftRms (v, secs - 0.4, secs - 0.2);
            log << "stretch x" << sp << ": length " << juce::String (secs, 3) << " s (want " << juce::String (2.0 / sp, 3) << "), pitch " << juce::String (f, 1) << " Hz (want 220), rms " << juce::String (r1, 3) << " / " << juce::String (r2, 3)
                << ((std::abs (secs - 2.0 / sp) < 0.01 && std::abs (f - 220.0) < 3.0 && std::abs (r1 - 0.354) < 0.03 && std::abs (r2 - 0.354) < 0.03 && o.getSample (1, 20000) == -o.getSample (0, 20000)) ? " ok" : " FAIL") << "\n";
        }
        const auto loop = ftDrumLoop (128.0, 8, sr);
        const auto st = stretchWsola (loop, sr, 120.0 / 128.0);
        const auto back = detectBpm (st, sr);
        log << "drum loop 128 -> 120 BPM: detected " << juce::String (back.bpm, 2) << " (want 120) " << (std::abs (back.bpm - 120.0f) < 0.8f ? "ok" : "FAIL")
            << ", length " << juce::String (st.getNumSamples() / sr, 3) << " s (want " << juce::String (8 * 60.0 / 120.0, 3) << ")\n";
    }
    {   // an instrument that syncs to the song tempo
        for (int mode = 0; mode < 2; ++mode)
        {
            auto sp = std::make_unique<Song>(); Song& s = *sp;
            ftBase (s, 16, 1);
            s.bpm = 125.0f;
            Instrument in; in.type = Instrument::Sampler; in.sampleRate = sr; in.rootNote = 60; in.attack = 0.0f; in.gain = 1.0f; in.release = 0.01f;
            in.sample.setSize (1, (int) (2.0 * sr));
            for (int i = 0; i < in.sample.getNumSamples(); ++i) in.sample.setSample (0, i, 0.5f * std::sin (juce::MathConstants<float>::twoPi * 440.0f * (float) i / (float) sr));
            in.sampleBpm = 100.0f; in.bpmSync = true; in.syncMode = mode;   // ratio 1.25: 2 s play in 1.6 s
            s.instruments[0] = in;
            s.patterns[0].at (0, 0) = { 60, 0, kNone, 0, 0 };
            TempoSync ts; ts.tick (s, true);
            auto a = ftRender (s, 2.0);
            const double f = ftZeroCross (a, 0.2, 1.2) / 1.0;
            const double loud = ftRms (a, 1.0, 1.4), quiet = ftRms (a, 1.75, 1.95);
            const double wantF = mode == 0 ? 440.0 : 550.0;
            log << (mode == 0 ? "sync stretch" : "sync speed") << ": pitch " << juce::String (f, 1) << " Hz (want " << wantF << "), plays 1.0-1.4 s rms " << juce::String (loud, 3) << ", after 1.75 s " << juce::String (quiet, 4) << " (want ~0)"
                << (std::abs (f - wantF) < 4.0 && loud > 0.1 && quiet < 0.01 ? " ok" : " FAIL") << "\n";
            if (mode == 1)   // no folding: a higher sample BPM plays slower, a lower one faster, all the way
            {
                for (float sb : { 250.0f, 60.0f })
                {
                    s.instruments[0].sampleBpm = sb;
                    const auto q = ftRender (s, 1.2);
                    const double want = 440.0 * 125.0 / sb, got = ftZeroCross (q, 0.1, 0.8) / 0.7;
                    log << "sync speed, sample " << sb << " BPM: pitch " << juce::String (got, 1) << " Hz (want " << juce::String (want, 1) << ")" << (std::abs (got - want) < 0.03 * want ? " ok" : " FAIL") << "\n";
                }
                s.instruments[0].sampleBpm = 100.0f;
            }
            s.instruments[0].bpmSync = false;
            a = ftRender (s, 2.0);
            log << (mode == 0 ? "sync off: " : "") << (mode == 0 ? "pitch " + juce::String (ftZeroCross (a, 0.2, 1.2) / 1.0, 1) + " Hz, still sounding at 1.75 s: " + juce::String (ftRms (a, 1.75, 1.95), 3) + (ftRms (a, 1.75, 1.95) > 0.1 ? " ok" : " FAIL") + "\n" : juce::String());
        }
    }
}

// MadTracker keeps the name of an instrument whose sample was deleted, but it does not list such a slot. The import leaves out the slots that
// hold nothing and that no pattern uses, and renumbers the notes (a real file had 29 slots, 13 of them in use, and showed 29 instruments).
inline void ftMt2ImportTest (juce::String& log)
{
    juce::MemoryOutputStream o;
    auto u8 = [&] (int v) { o.writeByte ((char) v); };
    auto u16 = [&] (int v) { o.writeShort ((short) v); };
    auto u32 = [&] (int v) { o.writeInt (v); };
    auto fixedStr = [&] (const juce::String& s, int n) { for (int i = 0; i < n; ++i) u8 (i < s.length() ? (int) s[i] : 0); };
    // header: 6 instrument slots (kick, old kick, old snare, snare, old hat, a plug-in), 2 samples, 1 pattern of 8 rows on 2 channels
    fixedStr ("MT20", 4); u32 (0); u16 (0x250); fixedStr ({}, 32); fixedStr ("test", 64);
    u16 (1); u16 (0); u16 (1); u16 (2); u16 (882); u8 (6); u8 (4); u32 (0); u16 (6); u16 (2);
    for (int i = 0; i < 256; ++i) u8 (0);                       // the order: pattern 0
    u16 (0);                                                    // no drum tracks
    // one extra chunk: the plug-ins of the song: "Serum.dll" (the VSTi, a program chunk of 6 bytes), an effect with 2 parameter values on track 1 and one on the master
    const juce::String sumText = "Test Artist", msgText = "Line one\r\nLine two";   // + the artist ("SUM") and the song message ("MSG") of the file
    const int sumLen = 6 + sumText.length() + 1, msgLen = 1 + msgText.length() + 1;
    u32 ((8 + sumLen) + (8 + msgLen) + 8 + 4 + (128 + 64 + 6) + (128 + 64 + 8) + (128 + 64 + 4));
    fixedStr ("SUM", 4); u32 (sumLen); for (int k = 0; k < 6; ++k) u8 (0); fixedStr (sumText, sumText.length()); u8 (0);
    fixedStr ("MSG", 4); u32 (msgLen); u8 (1); fixedStr (msgText, msgText.length()); u8 (0);
    fixedStr ("VST2", 4); u32 (4 + (128 + 64 + 6) + (128 + 64 + 8) + (128 + 64 + 4));
    u32 (3);
    auto vstHead = [&] (const char* dll, int id, int useChunks, int track, int n)
    {
        fixedStr (dll, 64); fixedStr ("test", 28); u32 (id); u32 (1); u32 (0);
        u8 (useChunks); u8 (track); u8 (0); for (int k = 0; k < 17; ++k) u8 (0); u32 (n);
        for (int k = 0; k < 64; ++k) u8 (0);                    // (the parameter automation map, version 2.50 and up)
    };
    vstHead ("Serum.dll", 0x58667358, 1, 0, 6);
    for (int k = 1; k <= 6; ++k) u8 (k);
    vstHead ("Eq.dll", 0x45514551, 0, 1, 2);
    o.writeFloat (0.25f); o.writeFloat (0.5f);
    vstHead ("Master Limit.dll", 0x4c494d49, 0, 200, 1);
    o.writeFloat (0.75f);
    u16 (8); u32 (8 * 2 * 7);                                   // the pattern: notes C-4 with instrument 1, 4, 6 and 2 (a slot with a name and nothing in it)
    const int use[8] = { 1, 4, 6, 2, 0, 0, 0, 0 };
    // (the second channel carries FastTracker commands: fxcmd 0, the parameter in the first byte, the command number in the second: G30, EE2, 435, 880, F7D)
    const int fxP1[8] = { 0, 0, 0, 0x30, 0xE2, 0x35, 0x80, 0x7D }, fxP2[8] = { 0, 0, 0, 16, 14, 4, 8, 15 };
    for (int r = 0; r < 8; ++r)
        for (int ch = 0; ch < 2; ++ch)
        {
            const bool on = ch == 0 && use[r] > 0;
            u8 (on ? 49 : 0); u8 (on ? use[r] : 0); u8 (0); u8 (0); u8 (0); u8 (ch == 1 ? fxP1[r] : 0); u8 (ch == 1 ? fxP2[r] : 0);
        }
    const char* names[6] = { "Kick", "Old kick", "Old snare", "Snare", "Old hat", "Synth" };
    const int kind[6] = { 1, 0, 0, 1, 0, 2 };                   // 1 sample, 0 nothing, 2 plug-in
    for (int i = 0; i < 255; ++i)
    {
        fixedStr (i < 6 ? names[i] : "", 32);
        if (i < 6 && kind[i] != 0)
        {
            u32 (396);                                          // (+ 4 more for a version above 2.01)
            u16 (kind[i] == 1 ? 1 : 0); for (int k = 0; k < 96; ++k) u8 (0);
            for (int k = 0; k < 8; ++k) u8 (0);
            u16 (kind[i] == 2 ? 4 : 0);
            for (int k = 0; k < 400 - 108; ++k) u8 (0);
        }
        else u32 (0);
    }
    for (int i = 0; i < 256; ++i)
    {
        fixedStr (i == 0 ? "kick" : i == 1 ? "snare" : "", 32);
        if (i < 2)
        {
            u32 (26); u32 (i == 0 ? 100 : 200); u32 (44100); u8 (1); u8 (1); u8 (0); u8 (0); u32 (0); u32 (0); u16 (32768); u8 (0); u8 (49); u16 (0);
        }
        else u32 (0);
    }
    for (int g = 0; g < 2; ++g) { u8 (g); u8 (128); for (int k = 0; k < 6; ++k) u8 (0); }   // the groups of the kick and of the snare
    for (int s = 0; s < 2; ++s) { const int frames = s == 0 ? 100 : 200; u8 (0x40); for (int i = 1; i < frames; ++i) u8 (0); }

    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tk_import_test.mt2");
    file.replaceWithData (o.getData(), o.getDataSize());
    auto song = std::make_unique<Song>();
    juce::String err;
    const bool ok = importMadTracker (file, *song, err);
    file.deleteFile();
    bool good = ok && song->instruments.size() == 4;
    juce::String list;
    for (auto& in : song->instruments) list << in.name << " (" << in.sample.getNumSamples() << ")  ";
    if (good)
    {
        const char* want[4] = { "Kick", "Old kick", "Snare", "Synth" };
        const int frames[4] = { 100, 0, 200, 0 };
        for (int i = 0; i < 4; ++i) good = good && song->instruments[(size_t) i].name == want[i] && song->instruments[(size_t) i].sample.getNumSamples() == frames[i];
        const int wantInst[4] = { 0, 2, 3, 1 };                  // the notes follow their instruments to the new numbers
        for (int r = 0; r < 4; ++r) good = good && ! song->patterns.empty() && song->patterns[0].at (r, 0).inst == wantInst[r] && song->patterns[0].at (r, 0).note == 60;
    }
    bool vstOk = false;                                          // the VSTi becomes a plug-in instrument that knows its plug-in and keeps its sound
    if (ok && song->instruments.size() == 4)
    {
        const auto& v = song->instruments[3];
        const auto* st = (const juce::uint8*) v.plugin.state.getData();
        vstOk = v.type == Instrument::Plugin && v.plugin.name == "Serum" && v.plugin.remote && v.plugin.desc.contains ("uid=\"58667358\"") && v.plugin.desc.contains ("dll=\"Serum.dll\"")
                && pluginFormatName (v.plugin) == "VST2" && v.plugin.state.getSize() == 7 && st[0] == 3 && st[1] == 1 && st[6] == 6;
    }
    log << "MadTracker import: 6 slots, the 2 empty ones nobody uses are left out, the notes follow their instruments to the new numbers: " << (ok ? list : err) << (good ? "ok" : "FAIL") << "\n";
    bool fxOk = false;                                           // the other plug-ins become effects on their tracks (a track that does not exist: the master)
    if (ok)
    {
        const auto& e1 = song->tracks[1].fx[0];
        const auto& m0 = song->masterFx[0];
        const auto* s1 = (const juce::uint8*) e1.plugin.state.getData();
        fxOk = e1.type == kPluginFx && e1.plugin.name == "Eq" && e1.plugin.state.getSize() == 1 + 4 + 8 && s1[0] == 2 && s1[1] == 2
               && ! e1.plugin.desc.contains ("instrument=") && e1.plugin.remote
               && m0.type == kPluginFx && m0.plugin.name == "Master Limit" && m0.plugin.state.getSize() == 1 + 4 + 4
               && song->tracks[0].fx[0].type == 0 && song->tracks[1].fx[1].type == 0 && song->masterFx[1].type == 0;
    }
    log << "MadTracker import: a VSTi becomes a plug-in instrument (Serum.dll, id 58667358, its program chunk of 6 bytes): " << (vstOk ? "ok" : "FAIL") << "\n";
    log << "MadTracker import: the other plug-ins become effects (one on track 1 with 2 parameter values, one on the master): " << (fxOk ? "ok" : "FAIL") << "\n";
    bool mfxOk = false;                                          // FastTracker commands come in as they are (EE2 = pattern delay, which used to be dropped)
    if (ok && ! song->patterns.empty())
    {
        const auto& p = song->patterns[0];
        auto is = [&p] (int r, char f, int v) { return p.at (r, 1).fx == f && p.at (r, 1).fxVal == v; };
        mfxOk = is (3, 'G', 0x30) && is (4, 'E', 0xE2) && is (5, '4', 0x35) && is (6, '8', 0x80) && is (7, 'F', 0x7D) && p.at (2, 1).fx == 0;
    }
    log << "MadTracker import: the FastTracker commands (G30, EE2 pattern delay, 435, 880, F7D) come in as they are: " << (mfxOk ? "ok" : "FAIL") << "\n";
    const bool notesOk = ok && song->title == "tk_import_test" && song->notes == "test\nArtist: Test Artist\n\nLine one\nLine two";
    log << "MadTracker import: the title is the file name, the text of the file (its text field, the artist, the song message) goes in the song notes: " << (notesOk ? "ok" : "FAIL: '" + (ok ? song->title + "' / '" + song->notes : err) + "'") << "\n";
}

// The plug-in list (the "VST" button of the instrument card): every VSTi / VST of the song with the track it is on.
inline void ftPluginListTest (juce::String& log)
{
    auto sp = std::make_unique<Song>(); Song& s = *sp;
    ftBase (s, 16, 1);
    s.numTracks = 12;
    auto ref = [] (const char* name, const char* fmt, bool instrument)
    {
        PluginRef r;
        r.name = name;
        r.desc = juce::String ("<PLUGIN name=\"") + name + "\" format=\"" + fmt + "\" uid=\"1\" file=\"C:\\x\\" + name + ".dll\"" + (instrument ? " instrument=\"1\"" : "") + "/>";
        return r;
    };
    Instrument syn; syn.type = Instrument::Plugin; syn.name = "Bass"; syn.plugin = ref ("Serum", "VST", true);
    Instrument syn2; syn2.type = Instrument::Plugin; syn2.name = "Pad"; syn2.plugin = ref ("Pad Synth", "VST3", true);
    s.instruments.push_back (syn); s.instruments.push_back (syn2);              // instruments 1 and 2 (0 is the click)
    s.tracks[3].name = "bass";
    s.patterns[0].at (0, 3) = { 48, 1, kNone, 0, 0 };                           // instrument 1 is played on track 3, instrument 2 nowhere
    auto fx = [&] (EffectSlot& slot, const char* name, const char* fmt)
    {
        resetSlot (slot, kPluginFx);
        slot.plugin = ref (name, fmt, false);
    };
    fx (s.tracks[1].fx[0], "Eq", "VST");
    fx (s.tracks[1].fx[2], "Comp", "VST3");
    fx (s.masterFx[0], "Limit", "VST");
    s.masterFx[0].bypass = true;
    fx (s.racks[1].fx[0], "Reverb", "VST");
    resetSlot (s.tracks[5].fx[0], 1);                                           // a normal (built-in) effect: not in the list

    const auto rows = collectPluginRows (s, nullptr, false);
    const bool count = rows.size() == 6;
    bool order = count && rows[0].instrument && rows[0].inst == 1 && rows[1].instrument && rows[1].inst == 2
                 && rows[2].track == -1 && rows[3].track == 1 && rows[3].slot == 0 && rows[4].track == 1 && rows[4].slot == 2 && rows[5].track == rackAddr (1);
    bool text = count && rows[0].name == "Serum" && rows[0].type == "Instrument (VST2)" && rows[1].type == "Instrument (VST3)"
                && rows[0].tracks == "04 bass" && rows[0].firstTrack == 3 && rows[1].tracks == "not used" && rows[1].firstTrack == -1
                && rows[2].tracks == "Master" && rows[2].where == "Fx 1 (bypassed)" && rows[2].type == "Effect (VST2)"
                && rows[3].tracks == "Track 02" && rows[3].where == "Fx 1" && rows[3].firstTrack == 1 && rows[4].type == "Effect (VST3)"
                && rows[5].tracks.startsWith ("FX rack") && rows[5].firstTrack == -1;
    bool state = count && ! rows[0].loaded && rows[0].preset == "not installed here" && rows[0].io == "-"      // (no engine here: nothing is loaded)
                 && collectPluginRows (s, nullptr, true)[0].preset == "loading...";
    log << "plug-in list: " << (int) rows.size() << " rows (2 VSTi, 3 effects on tracks / master, 1 in an FX rack; the built-in effect is not listed): " << (order ? "ok" : "FAIL") << "\n";
    juce::String got;
    if (! text) for (auto& r : rows) got << " [" << r.name << " | " << r.type << " | " << r.where << " | " << r.tracks << " | " << r.firstTrack << "]";
    log << "plug-in list: names, type + format, track of every plug-in (an instrument: the tracks that play it): " << (text ? "ok" : "FAIL" + got) << "\n";
    log << "plug-in list: a plug-in that is not loaded says so (not installed here / loading...): " << (state ? "ok" : "FAIL") << "\n";
}

// The effect slots of the mixer: a double-click on a plug-in slot opens the plug-in window (a single click still opens the menu, a moment later)
inline void ftMixerSlotTest (juce::String& log)
{
    auto sp = std::make_unique<Song>(); Song& s = *sp;
    ftBase (s, 16, 1);
    resetSlot (s.tracks[0].fx[1], kPluginFx);
    s.tracks[0].fx[1].plugin.name = "Test plug-in";
    int edits = 0, other = 0, lastTrack = -9, lastSlot = -9;
    FxRack rack (s, 0, [] (int, int) {}, [&] (int t, int sl, PluginAction a)
    {
        if (a == PluginAction::Edit) { ++edits; lastTrack = t; lastSlot = sl; } else ++other;
    });
    rack.setSize (200, 8 * 18);
    rack.refresh();
    rack.testClick (1);                                                         // first click: the menu waits to see whether a double-click follows
    const bool waits = rack.testMenuPending (1) && edits == 0;
    rack.testDoubleClick (1);                                                   // the double-click: the plug-in window, and no menu any more
    const bool opened = ! rack.testMenuPending (1) && edits == 1 && lastTrack == 0 && lastSlot == 1 && other == 0;
    rack.testClick (1);                                                         // (the click that ends the double-click must not bring the menu back)
    const bool noMenu = ! rack.testMenuPending (1);
    juce::Thread::sleep (120);
    rack.testClick (1);                                                         // a later single click waits again
    const bool again = rack.testMenuPending (1);
    rack.testDoubleClick (1);
    log << "mixer slot: a click on a plug-in slot waits for a double-click, the double-click opens the plug-in window, the end of the double-click does not open the menu: "
        << (waits && opened && noMenu && again && edits == 2 ? "ok" : "FAIL") << "\n";
}

// ---- The effect commands (0.3.116): FastTracker 2 / MadTracker letters, rendered and measured ----
// A sine of `period` samples per cycle (441 Hz at 100), 3 s long, the first `skip` frames silent: a sound that lasts, so slides, vibrato and volume can be measured.
inline Instrument ftTone (int period = 100, int skip = 0)
{
    Instrument in;
    in.type = Instrument::Sampler;
    const int n = 44100 * 3;
    in.sample.setSize (1, n);
    for (int i = 0; i < n; ++i) in.sample.setSample (0, i, i < skip ? 0.0f : 0.8f * (float) std::sin (juce::MathConstants<double>::twoPi * (double) i / (double) period));
    in.sampleRate = 44100.0; in.attack = 0.0f; in.decay = 0.001f; in.sustain = 1.0f; in.release = 0.002f; in.gain = 1.0f; in.rootNote = 60;   // (a level that stays)
    return in;
}

struct FtFxOut { std::vector<float> m, l, r; double secs = 0.0; bool ended = false; juce::int64 voices = 0; };

// Plays the song once (from the start, ending after the last row) and keeps what comes out; stops when the song has ended
inline FtFxOut ftFxRun (Song& s, double maxSecs)
{
    FtFxOut o;
    auto eh = std::make_unique<Engine> (s);
    Engine& e = *eh;
    e.prepareToPlay (512, 44100.0);
    e.endOnWrap = true; e.loopPattern = false;
    e.play (0, 0);
    juce::AudioBuffer<float> buf (2, 512);
    int extra = 0;
    for (double t = 0; t < maxSecs; t += 512.0 / 44100.0)
    {
        buf.clear();
        juce::AudioSourceChannelInfo info (&buf, 0, 512);
        e.getNextAudioBlock (info);
        for (int i = 0; i < 512; ++i)
        {
            o.l.push_back (buf.getSample (0, i)); o.r.push_back (buf.getSample (1, i));
            o.m.push_back (0.5f * (buf.getSample (0, i) + buf.getSample (1, i)));
        }
        if (! e.isPlaying() && o.m.size() > 4096 && ++extra > 3) break;
    }
    o.secs = (double) e.getPlayedSamples() / 44100.0;
    o.ended = ! e.isPlaying();
    o.voices = e.getVoicesStarted();
    return o;
}

// The attacks in a recording of clicks (a note every time the level jumps over a third of the peak, 34 ms apart at the least): when each starts, in seconds
inline std::vector<double> ftOnsets (const std::vector<float>& v)
{
    float pk = 0.0f;
    for (auto x : v) pk = juce::jmax (pk, std::abs (x));
    std::vector<double> t;
    size_t skip = 0;
    for (size_t i = 0; i < v.size(); ++i)
        if (i >= skip && std::abs (v[i]) > 0.3f * pk) { t.push_back ((double) i / 44100.0); skip = i + 1500; }
    return t;
}

// The frequency of a sine between a and b seconds (rising zero crossings, interpolated); the value of every cycle goes in `cyc`
inline double ftFreq (const std::vector<float>& v, double a, double b, std::vector<double>* cyc = nullptr)
{
    std::vector<double> t;
    if (v.size() < 4) return 0.0;
    const size_t i0 = (size_t) (a * 44100.0), i1 = juce::jmin (v.size() - 1, (size_t) (b * 44100.0));
    for (size_t i = i0 + 1; i <= i1; ++i)
        if (v[i - 1] < 0.0f && v[i] >= 0.0f) t.push_back ((double) (i - 1) + (double) (-v[i - 1]) / (double) (v[i] - v[i - 1]));
    if (cyc) { cyc->clear(); for (size_t k = 1; k < t.size(); ++k) cyc->push_back (44100.0 / (t[k] - t[k - 1])); }
    return t.size() < 3 ? 0.0 : 44100.0 * (double) (t.size() - 1) / (t.back() - t.front());
}

inline double ftSpread (const std::vector<double>& c)
{
    if (c.empty()) return 0.0;
    double lo = c[0], hi = c[0];
    for (auto x : c) { lo = juce::jmin (lo, x); hi = juce::jmax (hi, x); }
    return hi / juce::jmax (1.0, lo);
}

// The level of a steady sine in short windows (300 samples = 3 cycles of the 441 Hz tone) between a and b seconds: the highest over the lowest, and the lowest
inline double ftLevelSwing (const std::vector<float>& v, double a, double b, double* lowest = nullptr)
{
    double lo = 1.0e9, hi = 0.0;
    for (size_t i = (size_t) (a * 44100.0); i + 300 <= v.size() && (double) i < b * 44100.0; i += 100)
    {
        double s = 0.0;
        for (size_t k = 0; k < 300; ++k) s += (double) v[i + k] * v[i + k];
        const double r = std::sqrt (s / 300.0);
        lo = juce::jmin (lo, r); hi = juce::jmax (hi, r);
    }
    if (lowest) *lowest = lo;
    return hi / juce::jmax (1.0e-4, lo);
}

// Fatten (0.3.118): one note of a synth instrument of the given engine through the real engine; returns the left and the right channel
inline void ftSynthNote (int engine, int note, double secs, const std::function<void (Instrument&)>& setup, std::vector<float>& L, std::vector<float>& R)
{
    auto sp = std::make_unique<Song>(); Song& s = *sp;
    ftBase (s, 64, 4);
    Instrument in; in.type = Instrument::Synth; in.engine = engine; in.attack = 0.001f; in.sustain = 1.0f; in.decay = 0.2f; in.release = 0.05f; in.gain = 0.6f;
    setup (in);
    s.instruments.push_back (in);
    s.tracks[1].inst = 1;
    s.patterns[0].at (0, 1) = { note, 1, kNone, 0, 0 };
    std::vector<float> M, Rr;
    M = ftRender (s, secs, {}, -1, &Rr);
    L.resize (M.size());
    for (size_t i = 0; i < M.size(); ++i) L[i] = 2.0f * M[i] - Rr[i];
    R = Rr;
}

inline double ftCorr (const std::vector<float>& a, const std::vector<float>& b, double t0, double t1)
{
    double sab = 0, saa = 0, sbb = 0;
    for (size_t i = (size_t) (t0 * 44100.0); i < (size_t) (t1 * 44100.0) && i < a.size(); ++i) { sab += (double) a[i] * b[i]; saa += (double) a[i] * a[i]; sbb += (double) b[i] * b[i]; }
    return saa > 0 && sbb > 0 ? sab / std::sqrt (saa * sbb) : 1.0;
}

// level of one frequency (Goertzel) in the window t0..t1
inline double ftGoertzel (const std::vector<float>& x, double f, double t0, double t1)
{
    const size_t i0 = (size_t) (t0 * 44100.0), i1 = juce::jmin (x.size(), (size_t) (t1 * 44100.0));
    double re = 0, im = 0;
    for (size_t i = i0; i < i1; ++i) { const double w = 6.283185307179586 * f * (double) i / 44100.0; re += x[i] * std::cos (w); im -= x[i] * std::sin (w); }
    return 2.0 * std::sqrt (re * re + im * im) / (double) juce::jmax ((size_t) 1, i1 - i0);
}

inline void ftFattenTest (juce::String& log)
{
    const char* names[] = { "classic", "wavetable", "granular", "additive", "analog" };
    // the fatten stage on a plain voice: body lifts the lows and only the lows, warmth adds harmonics and keeps the level, chorus widens
    {
        std::vector<float> aL, aR, bL, bR;
        ftSynthNote (0, 45, 1.0, [] (Instrument& i) { i.wave = Instrument::Sine; }, aL, aR);              // 110 Hz
        ftSynthNote (0, 45, 1.0, [] (Instrument& i) { i.wave = Instrument::Sine; i.fatBody = 1.0f; }, bL, bR);
        const double lo = ftRms (bL, 0.2, 0.9) / juce::jmax (1.0e-9f, ftRms (aL, 0.2, 0.9));
        ftSynthNote (0, 81, 1.0, [] (Instrument& i) { i.wave = Instrument::Sine; }, aL, aR);              // 880 Hz
        ftSynthNote (0, 81, 1.0, [] (Instrument& i) { i.wave = Instrument::Sine; i.fatBody = 1.0f; }, bL, bR);
        const double hi = ftRms (bL, 0.2, 0.9) / juce::jmax (1.0e-9f, ftRms (aL, 0.2, 0.9));
        log << "Fatten body: 110 Hz x" << juce::String (lo, 2) << ", 880 Hz x" << juce::String (hi, 2) << ((lo > 1.3 && lo < 1.7 && hi > 0.7 && hi < 0.9) ? "" : "  FAIL") << "\n";
    }
    {
        std::vector<float> aL, aR, bL, bR;
        ftSynthNote (0, 57, 1.0, [] (Instrument& i) { i.wave = Instrument::Sine; }, aL, aR);              // 220 Hz
        ftSynthNote (0, 57, 1.0, [] (Instrument& i) { i.wave = Instrument::Sine; i.fatWarm = 1.0f; }, bL, bR);
        const double f0a = ftGoertzel (aL, 220.0, 0.2, 0.9), f0b = ftGoertzel (bL, 220.0, 0.2, 0.9);
        const double h3a = ftGoertzel (aL, 660.0, 0.2, 0.9), h3b = ftGoertzel (bL, 660.0, 0.2, 0.9);
        const double dB = 20.0 * std::log10 (f0b / juce::jmax (1.0e-9, f0a));
        const bool ok = std::abs (dB) < 3.5 && h3b > 20.0 * juce::jmax (1.0e-5, h3a) && h3b > 0.02 * f0b;
        log << "Fatten warmth: a sine keeps its level (" << juce::String (dB, 1) << " dB) and gets harmonics (3rd " << juce::String (20.0 * std::log10 (h3b / juce::jmax (1.0e-9, f0b)), 1) << " dB re fundamental, was "
            << juce::String (20.0 * std::log10 (juce::jmax (1.0e-9, h3a) / f0a), 1) << ")" << (ok ? "" : "  FAIL") << "\n";
    }
    {
        std::vector<float> aL, aR, bL, bR;
        ftSynthNote (0, 57, 1.5, [] (Instrument& i) { i.wave = Instrument::Saw; }, aL, aR);
        ftSynthNote (0, 57, 1.5, [] (Instrument& i) { i.wave = Instrument::Saw; i.vaChorus = 0.5f; }, bL, bR);
        const double ca = ftCorr (aL, aR, 0.2, 1.4), cb = ftCorr (bL, bR, 0.2, 1.4);
        const double dB = 20.0 * std::log10 (ftRms (bL, 0.2, 1.4) / juce::jmax (1.0e-9f, ftRms (aL, 0.2, 1.4)));
        bool fin = true; for (float x : bL) if (! std::isfinite (x) || std::abs (x) > 4.0f) fin = false;
        log << "Fatten chorus on the classic engine: left/right correlation " << juce::String (ca, 3) << " -> " << juce::String (cb, 3) << ", level " << juce::String (dB, 1) << " dB"
            << ((ca > 0.999 && cb < 0.97 && std::abs (dB) < 2.5 && fin) ? "" : "  FAIL") << "\n";
    }
    // the whole recipe on every engine: wider, about as loud, same pitch, no NaN; pressing it twice changes nothing more
    for (int e = 0; e < 5; ++e)
    {
        auto base = [e] (Instrument& i) { i.wave = Instrument::Saw; if (e == 4) i.vaFilt = 6; };
        std::vector<float> aL, aR, bL, bR;
        ftSynthNote (e, 57, 1.5, base, aL, aR);
        ftSynthNote (e, 57, 1.5, [&] (Instrument& i) { base (i); fattenInstrument (i, 1.0f); }, bL, bR);
        const double ca = ftCorr (aL, aR, 0.2, 1.4), cb = ftCorr (bL, bR, 0.2, 1.4);
        const double ra = ftRms (aL, 0.2, 1.4), rb = ftRms (bL, 0.2, 1.4);
        const double dB = 20.0 * std::log10 (rb / juce::jmax (1.0e-9, ra));
        bool fin = true; for (float x : bL) if (! std::isfinite (x) || std::abs (x) > 4.0f) fin = false;
        Instrument once; once.type = Instrument::Synth; once.engine = e; fattenInstrument (once, 1.0f);
        Instrument twice = once; const bool again = fattenInstrument (twice, 1.0f);
        Instrument none; none.type = Instrument::Synth; none.engine = e; const bool zero = fattenInstrument (none, 0.0f);
        Instrument smp; smp.type = Instrument::Sampler; const bool sampler = fattenInstrument (smp, 1.0f);
        const bool ok = fin && rb > 0.0 && std::abs (dB) < 1.5 && cb < ca + 0.001 && (e >= 2 || cb < 0.95) && ! again && ! zero && ! sampler && twice.gain == once.gain;
        log << "Fatten " << names[e] << ": left/right correlation " << juce::String (ca, 3) << " -> " << juce::String (cb, 3) << ", level " << juce::String (dB, 1) << " dB"
            << (ok ? "" : "  FAIL") << "\n";
    }
    // saved with the song, and a song without the new keys loads with the defaults
    {
        Song a; a.initEmpty();
        Instrument in; in.type = Instrument::Synth; in.engine = 1; in.fatBody = 0.4f; in.fatWarm = 0.7f; in.vaChorus = 0.3f;
        a.instruments.push_back (in);
        Song b; b.initEmpty(); b.fromVar (a.toVar());
        const auto& o = b.instruments.back();
        Instrument plain; plain.type = Instrument::Synth;
        Song c; c.initEmpty(); c.instruments.push_back (plain);
        const juce::String json = juce::JSON::toString (c.toVar());
        const bool keysAbsent = ! json.contains ("\"fbd\"") && ! json.contains ("\"fwm\"");
        log << "Fatten keys: saved and loaded (" << juce::String (o.fatBody, 2) << ", " << juce::String (o.fatWarm, 2) << ", chorus " << juce::String (o.vaChorus, 2) << "), absent when off"
            << ((std::abs (o.fatBody - 0.4f) < 1.0e-4f && std::abs (o.fatWarm - 0.7f) < 1.0e-4f && std::abs (o.vaChorus - 0.3f) < 1.0e-4f && keysAbsent) ? "" : "  FAIL") << "\n";
    }
}

// Floating windows (0.3.120): full screen for every window (button, F11, Esc) and the floating sample / synth editor window (a size for each kind, remembered)
inline void ftFloatWinTest (juce::String& log)
{
    // a window of a fixed size becomes resizable (not smaller than it was, as big as the screen), and F11 / Esc switch full screen on and off
    {
        juce::Component content; content.setSize (400, 300);
        juce::DocumentWindow w ("test", juce::Colours::black, juce::DocumentWindow::closeButton);
        w.setUsingNativeTitleBar (true);
        w.setContentNonOwned (&content, true);
        w.centreWithSize (w.getWidth(), w.getHeight());
        w.setVisible (true);
        const bool fixedBefore = ! w.isResizable();
        floatwin::makeFullScreenAble (w);
        const auto* c = w.getConstrainer();
        const bool limits = c != nullptr && c->getMinimumWidth() >= 400 && c->getMinimumHeight() >= 300 && c->getMaximumWidth() >= 8000 && c->getMaximumHeight() >= 8000;
        auto key = [&] (int code) { return floatwin::keys().keyPressed (juce::KeyPress (code), &w); };
        const bool escIdle = ! key (juce::KeyPress::escapeKey);                 // (not full screen: Esc is left to the window, e.g. a dialog that closes on Esc)
        const bool on = key (juce::KeyPress::F11Key) && w.isFullScreen();
        const bool offByEsc = key (juce::KeyPress::escapeKey) && ! w.isFullScreen();
        const bool again = key (juce::KeyPress::F11Key) && w.isFullScreen() && key (juce::KeyPress::F11Key) && ! w.isFullScreen();
        const bool ok = fixedBefore && w.isResizable() && limits && escIdle && on && offByEsc && again;
        log << "Floating window: fixed size -> resizable " << (w.isResizable() ? "yes" : "no") << ", limits " << (limits ? "ok" : "bad") << ", F11 on " << (on ? "ok" : "bad")
            << ", Esc off " << (offByEsc ? "ok" : "bad") << ", F11 twice " << (again ? "ok" : "bad") << ", Esc idle " << (escIdle ? "ok" : "bad") << (ok ? "" : "  FAIL") << "\n";
    }
    // the instrument window: a size for the sampler and one for the synth, the position stays; closing it leaves full screen and writes the size down
    {
        const auto keepA = Config::get().instWinSamp, keepB = Config::get().instWinSynth;
        Config::get().instWinSamp = {}; Config::get().instWinSynth = {};
        juce::Component content, around; content.setSize (300, 200); around.setBounds (100, 100, 1000, 700);
        InstrumentWindow iw (content, nullptr, nullptr);
        iw.setKind (0);
        iw.showAt (around);
        iw.setBounds (iw.getBounds().withSize (900, 500));
        const auto pos = iw.getPosition();
        iw.setKind (1);                                                            // no size for the synth yet: the default one
        const bool def = iw.getWidth() >= 620 && iw.getHeight() >= 380;
        iw.setBounds (iw.getBounds().withSize (800, 450));
        iw.setKind (0);
        const bool backSamp = iw.getWidth() == 900 && iw.getHeight() == 500;
        iw.setKind (1);
        const bool backSynth = iw.getWidth() == 800 && iw.getHeight() == 450;
        const bool keepsPos = iw.getPosition() == pos;
        iw.setFullScreen (true);
        const bool fs = iw.isFullScreen();
        iw.closeButtonPressed();
        const bool closed = ! iw.isVisible() && ! iw.isFullScreen();
        const bool saved = juce::Rectangle<int>::fromString (Config::get().instWinSynth).getWidth() == 800 && juce::Rectangle<int>::fromString (Config::get().instWinSamp).getWidth() == 900;
        const bool keyed = iw.keyPressed (juce::KeyPress ('x')) == false;           // (no handler: nothing is consumed)
        const bool ok = def && backSamp && backSynth && keepsPos && fs && closed && saved && keyed;
        log << "Instrument window: default size " << (def ? "ok" : "bad") << ", sampler 900x500 / synth 800x450 remembered " << (backSamp && backSynth ? "ok" : "bad")
            << ", position kept " << (keepsPos ? "ok" : "bad") << ", closing leaves full screen " << (fs && closed ? "ok" : "bad") << ", saved in the configuration " << (saved ? "ok" : "bad") << (ok ? "" : "  FAIL") << "\n";
        Config::get().instWinSamp = keepA; Config::get().instWinSynth = keepB;
    }
    // windows stay reachable (0.3.175): never a title bar above the screen, never bigger than the usable part of it
    {
        const juce::Rectangle<int> laptop (0, 0, 1536, 816);                                      // 1920 x 1080 at 125 %
        const bool maths = screenfit::fitted ({ 88, -42, 1360, 900 }, 31, laptop) == juce::Rectangle<int> (88, 31, 1360, 785)                  // the main window as it opened there
                           && screenfit::fitted ({ 0, 0, 1180, 672 }, 31, { 0, 0, 1280, 672 }) == juce::Rectangle<int> (0, 31, 1180, 641)    // the synth editor at 150 %
                           && screenfit::fitted ({ 100, 100, 800, 500 }, 31, laptop) == juce::Rectangle<int> (100, 100, 800, 500)           // a window that is fine stays
                           && screenfit::fitted ({ -1900, -300, 800, 500 }, 31, { -1920, 0, 1920, 1032 }) == juce::Rectangle<int> (-1900, 31, 800, 500);   // a second screen
        bool moved = false, settled = false, fullLeft = false, again = false, parked = false, fixed = false;
        juce::String where;
        if (const auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        {
            const auto area = d->userArea;
            juce::DocumentWindow w ("fit", juce::Colours::black, juce::DocumentWindow::closeButton);
            w.setUsingNativeTitleBar (true);
            w.setResizable (true, false);
            w.setBounds (area.getX() + 60, area.getY() + 60, 600, 400);
            w.setVisible (true);
            w.setBounds (area.getX() + 60, area.getY() - 200, 600, area.getHeight() + 300);
            moved = screenfit::keepOnScreen (w) && w.getY() - screenfit::titleBarHeight (w) >= area.getY() && w.getBottom() <= area.getBottom() && screenfit::titleBarHeight (w) > 0;
            again = ! screenfit::keepOnScreen (w);
            w.setBounds (area.getRight() - 200, area.getY() + 100, 600, 400);                       // parked half off the side by the user: it stays
            const auto parkedAt = w.getBounds();
            parked = ! screenfit::keepOnScreen (w) && w.getBounds() == parkedAt;
            if (! parked) where << " (parked: got " << parkedAt.toString() << ", then " << w.getBounds().toString() << ")";
            {   // a window of a fixed size (a plug-in's own editor) is moved, never made smaller
                juce::DocumentWindow f ("fixed", juce::Colours::black, juce::DocumentWindow::closeButton);
                f.setUsingNativeTitleBar (true);
                f.setResizable (false, false);
                f.setBounds (area.getX() + 60, area.getY() + 60, 500, 300);
                f.setVisible (true);
                f.setBounds (area.getX() + 60, area.getY() - 150, 500, 400);
                const int h = f.getHeight();
                fixed = screenfit::keepOnScreen (f) && f.getHeight() == h && f.getWidth() == 500 && f.getY() - screenfit::titleBarHeight (f) >= area.getY();
                if (! fixed) where << " (fixed size: " << f.getBounds().toString() << ", height was " << h << ")";
            }
            settled = again && parked && fixed;
            w.setFullScreen (true);
            fullLeft = ! screenfit::keepOnScreen (w) && w.isFullScreen();
        }
        const bool ok = maths && moved && settled && fullLeft;
        log << "Windows stay on the screen: sizes " << (maths ? "ok" : "bad") << ", a window above the top comes back " << (moved ? "ok" : "bad") << ", then stays " << (settled ? "ok" : "bad")
            << ", full screen left alone " << (fullLeft ? "ok" : "bad") << (again ? "" : " (moved a second time)") << where << (ok ? "" : "  FAIL") << "\n";
    }
}

// Copies of the program side by side (0.3.175): the named lock that gives each copy its slot is taken once and is free again when its owner lets go;
// a dev run (this test) has the dev slot, so it never uses the files of a real session.
inline void ftInstanceTest (juce::String& log)
{
    const juce::String name = "M-Track3r-test-lock-" + juce::String (juce::Random::getSystemRandom().nextInt (1 << 30));
    auto a = std::make_unique<juce::InterProcessLock> (name), b = std::make_unique<juce::InterProcessLock> (name);
    const bool first = a->enter (0), secondRefused = ! b->enter (0);
    a.reset();
    const bool freeAgain = b->enter (0);
    const bool dev = instance::slot() == -1 && instance::suffix() == "-dev" && instance::logName() == "tracker-dev.log";
    const bool ok = first && secondRefused && freeAgain && dev;
    log << "Copies side by side: first copy gets the slot " << (first ? "ok" : "bad") << ", a second copy does not " << (secondRefused ? "ok" : "bad")
        << ", free after the first ends " << (freeAgain ? "ok" : "bad") << ", a dev run keeps to its own files " << (dev ? "ok" : "bad") << (ok ? "" : "  FAIL") << "\n";
}

// Unsaved changes and the file of a song with a long recorded sample (0.3.175): the song lock is held only for the small part (the audio thread waits at
// most 2 ms for it), the fingerprint still sees one changed sample value, and the file holds the same as before.
inline void ftFingerprintTest (juce::String& log)
{
    auto s = std::make_unique<Song>();
    s->initEmpty();
    Instrument rec; rec.name = "Recording"; rec.type = Instrument::Sampler; rec.sampleRate = 44100.0;
    rec.sample.setSize (2, 44100 * 60);   // one minute of stereo audio that exists only in the song (no file)
    juce::Random rnd (7);
    for (int c = 0; c < 2; ++c) { auto* d = rec.sample.getWritePointer (c); for (int k = 0; k < rec.sample.getNumSamples(); ++k) d[k] = rnd.nextFloat() * 1.6f - 0.8f; }
    s->instruments.push_back (rec);
    const bool embeds = Song::embedsPcm (s->instruments.back());

    auto ms = [] (std::function<void()> f) { const auto t0 = juce::Time::getMillisecondCounterHiRes(); f(); return juce::Time::getMillisecondCounterHiRes() - t0; };
    juce::int64 a = 0, b = 0, c = 0;
    const double tFull = ms ([&] { a = s->fingerprint(); });
    const double tLocked = ms ([&] { const juce::ScopedLock sl (s->lock); juce::var v = s->toVar (false); juce::ignoreUnused (v); });
    const double tOld = ms ([&] { const juce::ScopedLock sl (s->lock); juce::ignoreUnused (juce::JSON::toString (s->toVar(), true).hashCode64()); });
    b = s->fingerprint();
    s->instruments.back().sample.setSample (1, 1234567, s->instruments.back().sample.getSample (1, 1234567) + 0.01f);   // one value, in the middle
    c = s->fingerprint();
    const bool sees = a == b && b != c;

    // the file: the same instruments, property by property, as the old way of writing it
    const auto oldV = s->toVar(), newV = s->toVarForFile();
    bool same = oldV["instruments"].size() == newV["instruments"].size();
    for (int k = 0; same && k < oldV["instruments"].size(); ++k)
    {
        auto* x = oldV["instruments"][k].getDynamicObject(); auto* y = newV["instruments"][k].getDynamicObject();
        same = x != nullptr && y != nullptr && x->getProperties().size() == y->getProperties().size();
        for (int p = 0; same && p < x->getProperties().size(); ++p)
            same = juce::JSON::toString (x->getProperties().getValueAt (p)) == juce::JSON::toString (y->getProperty (x->getProperties().getName (p)));
    }
    same = same && newV["instruments"][(int) s->instruments.size() - 1].hasProperty ("pcmf");
    const bool quick = tLocked < 20.0;
    const bool ok = embeds && sees && same && quick;
    log << "Unsaved changes with a 1-minute recorded sample: a changed sample value is seen " << (sees ? "ok" : "bad") << ", the file is the same " << (same ? "ok" : "bad")
        << ", song lock held " << juce::String (tLocked, 1) << " ms (was " << juce::String (tOld, 0) << " ms; whole check " << juce::String (tFull, 0) << " ms) " << (quick ? "ok" : "bad")
        << (ok ? "" : "  FAIL") << "\n";
}

inline void ftFxCommandsTest (juce::String& log)
{
    auto sp = std::make_unique<Song>(); Song& s = *sp;
    auto chk = [&log] (const juce::String& what, bool ok, const juce::String& info) { log << "FX commands: " << what << ": " << info << (ok ? "  ok" : "  FAIL") << "\n"; };
    auto num = [] (double v) { return juce::String (v, 3); };
    auto setup = [&s] (int rows, int passes, const Instrument& in) { ftBase (s, rows, passes); s.bpm = 120.0f; s.instruments[0] = in; };   // (a row is 0.125 s, a tick 20.8 ms)
    auto put = [&s] (int row, int note, char fx = 0, int v = 0, int pat = 0, int col = 0)
    {
        auto& c = s.patterns[(size_t) pat].at (row, col);
        if (note != kNone) { c.note = note; c.inst = 0; }
        c.fx = fx; c.fxVal = v;
    };
    const auto click = ftClick(), tone = ftTone();

    // ---- the song's own commands: they change the order of the rows and the speed
    {   // EEx: pattern delay: the row plays x more times, its notes once
        setup (4, 1, click); put (0, 60); put (1, 60, 'E', 0xE2);
        const auto r = ftFxRun (s, 3.0);
        chk ("EE2 pattern delay: the row plays 3 times (0.75 s instead of 0.5 s) and its note once", std::abs (r.secs - 0.75) < 0.02 && ftOnsets (r.m).size() == 2,
             num (r.secs) + " s, " + juce::String (ftOnsets (r.m).size()) + " notes");
    }
    {   // E6x: pattern loop: E60 marks the start, E62 on the end repeats twice: rows 0-2 play 3 times, then row 3
        setup (4, 1, click); put (0, 60, 'E', 0x60); put (1, 60); put (2, 60, 'E', 0x62); put (3, 72);
        const auto r = ftFxRun (s, 4.0);
        chk ("E60 / E62 pattern loop: rows 0-2 three times, then row 3 (10 notes, 1.25 s)", std::abs (r.secs - 1.25) < 0.03 && ftOnsets (r.m).size() == 10,
             num (r.secs) + " s, " + juce::String (ftOnsets (r.m).size()) + " notes");
    }
    {   // Bxx: jump to an order position
        setup (4, 3, click); s.patterns.emplace_back (4); s.patterns.emplace_back (4); s.order = { 0, 1, 2 };
        put (0, 60); put (1, kNone, 'B', 2); put (0, 72, 0, 0, 1); put (0, 48, 0, 0, 2);
        const auto r = ftFxRun (s, 4.0);
        chk ("B02 jump to order position 2 (order 1 is skipped: 0.75 s, 2 notes)", std::abs (r.secs - 0.75) < 0.03 && ftOnsets (r.m).size() == 2, num (r.secs) + " s, " + juce::String (ftOnsets (r.m).size()) + " notes");
    }
    {   // Dxx: pattern break: the row of the next pattern is in decimal (D12 = row 12)
        setup (8, 2, click); s.patterns.emplace_back (16); s.order = { 0, 1 };
        put (0, 60); put (1, kNone, 'D', 0x12); put (2, 72, 0, 0, 1); put (12, 60, 0, 0, 1);
        const auto r = ftFxRun (s, 4.0);
        chk ("D12 pattern break: on to row 12 of the next pattern (0.75 s, 2 notes)", std::abs (r.secs - 0.75) < 0.03 && ftOnsets (r.m).size() == 2, num (r.secs) + " s, " + juce::String (ftOnsets (r.m).size()) + " notes");
    }
    {   // Fxx: below 20 hex the number of ticks per row, from 20 hex the tempo
        setup (8, 1, click); put (0, 60, 'F', 0x03);
        const auto a = ftFxRun (s, 3.0);
        setup (8, 1, click); put (0, 60); put (4, 60, 'F', 0x3C);
        const auto b = ftFxRun (s, 4.0);
        chk ("F03 speed 3 (rows half as long: 0.5 s) and F3C tempo 60 on row 4 (1.5 s)", std::abs (a.secs - 0.5) < 0.03 && std::abs (b.secs - 1.5) < 0.04, num (a.secs) + " s / " + num (b.secs) + " s");
    }
    {   // a jump back to a row that has played ends the song (an export must not go on for ever)
        setup (4, 1, click); put (0, 60); put (3, kNone, 'B', 0);
        const auto r = ftFxRun (s, 4.0);
        chk ("B00 on the last row (a loop) ends the song when it is told to stop at the end", r.ended && r.secs < 1.0, num (r.secs) + " s, ended " + juce::String ((int) r.ended));
    }

    // ---- volume
    {
        setup (8, 1, tone); put (0, 60);
        const auto base = ftFxRun (s, 2.0);
        setup (8, 1, tone); put (0, 60, 'C', 0x20);
        const auto c20 = ftFxRun (s, 2.0);
        const double ratio = ftRms (c20.m, 0.03, 0.11) / juce::jmax (1.0e-6f, ftRms (base.m, 0.03, 0.11));
        chk ("C20 set volume: half the level", ratio > 0.4 && ratio < 0.6, num (ratio));
        setup (8, 1, tone); put (0, 60, 'G', 0x20);
        const auto g20 = ftFxRun (s, 2.0);
        const double gr = ftRms (g20.m, 0.05, 0.11) / juce::jmax (1.0e-6f, ftRms (base.m, 0.05, 0.11));
        chk ("G20 global volume: half the level", gr > 0.4 && gr < 0.6, num (gr));
    }
    {   // Axy: volume slide (per tick, not on the first tick of the row), EAx / EBx: fine volume (once)
        setup (8, 1, tone); put (0, 60); for (int r = 1; r <= 3; ++r) put (r, kNone, 'A', 0x04);
        const auto d = ftFxRun (s, 2.0);
        const double dr = ftRms (d.m, 0.385, 0.49) / juce::jmax (1.0e-6f, ftRms (d.m, 0.02, 0.12));
        setup (8, 1, tone); put (0, 60, 'C', 0x10); for (int r = 1; r <= 3; ++r) put (r, kNone, 'A', 0x40);
        const auto u = ftFxRun (s, 2.0);
        const double ur = ftRms (u.m, 0.385, 0.49) / juce::jmax (1.0e-6f, ftRms (u.m, 0.02, 0.12));
        chk ("A04 volume slide down (the level falls to a quarter in 3 rows) and A40 up (from C10 to nearly full)", dr < 0.35 && dr > 0.05 && ur > 2.5, num (dr) + " / " + num (ur));
        setup (8, 1, tone); put (0, 60, 'C', 0x20); put (1, kNone, 'E', 0xA8);
        const auto fu = ftFxRun (s, 2.0);
        setup (8, 1, tone); put (0, 60, 'C', 0x20); put (1, kNone, 'E', 0xB8);
        const auto fd = ftFxRun (s, 2.0);
        const double r1 = ftRms (fu.m, 0.16, 0.24) / ftRms (fu.m, 0.03, 0.11), r2 = ftRms (fd.m, 0.16, 0.24) / ftRms (fd.m, 0.03, 0.11);
        chk ("EA8 fine volume up (32 -> 40: x1.25) and EB8 down (32 -> 24: x0.75)", r1 > 1.15 && r1 < 1.35 && r2 > 0.65 && r2 < 0.85, num (r1) + " / " + num (r2));
    }
    {   // Txy: tremor (on and off by the tick), 7xy: tremolo (the level swings), 4xy: vibrato (the pitch swings)
        setup (8, 1, tone); put (0, 60); for (int r = 1; r <= 4; ++r) put (r, kNone, 'T', 0x11);
        const auto t = ftFxRun (s, 2.0);
        double lowest = 0.0;
        const double sw = ftLevelSwing (t.m, 0.15, 0.6, &lowest);
        chk ("T11 tremor: the sound is on 2 ticks and off 2 ticks", sw > 5.0, num (sw));
        setup (8, 1, tone); put (0, 60); for (int r = 1; r <= 5; ++r) put (r, kNone, '7', 0x8F);
        const auto tr = ftFxRun (s, 2.0);
        setup (8, 1, tone); put (0, 60);
        const auto flat = ftFxRun (s, 2.0);
        const double a = ftLevelSwing (tr.m, 0.15, 0.7), b = ftLevelSwing (flat.m, 0.15, 0.7);
        chk ("78F tremolo: the level swings (no tremolo: it does not)", a > 1.3 && b < 1.03, num (a) + " / " + num (b));
        setup (8, 1, tone); put (0, 60); for (int r = 1; r <= 5; ++r) put (r, kNone, '4', 0x8F);
        const auto v = ftFxRun (s, 2.0);
        std::vector<double> cv, cf, cafter;
        ftFreq (v.m, 0.15, 0.7, &cv); ftFreq (flat.m, 0.15, 0.7, &cf);
        const double f0 = ftFreq (flat.m, 0.76, 0.99), f1 = ftFreq (v.m, 0.76, 0.99);   // (the vibrato ends with its rows: the pitch is back)
        chk ("48F vibrato: the pitch swings (no vibrato: it does not), and it is over after its rows", ftSpread (cv) > 1.03 && ftSpread (cf) < 1.004 && std::abs (f1 / f0 - 1.0) < 0.01,
             num (ftSpread (cv)) + " / " + num (ftSpread (cf)) + " / back " + num (f1 / f0));
    }

    // ---- pitch
    {
        setup (8, 1, tone); put (0, 60);
        const auto base = ftFxRun (s, 2.0);
        const double f0 = ftFreq (base.m, 0.01, 0.12), f4 = ftFreq (base.m, 0.39, 0.49);
        setup (8, 1, tone); put (0, 60); for (int r = 1; r <= 3; ++r) put (r, kNone, '1', 0x04);
        const auto up = ftFxRun (s, 2.0);
        setup (8, 1, tone); put (0, 60); for (int r = 1; r <= 3; ++r) put (r, kNone, '2', 0x04);
        const auto dn = ftFxRun (s, 2.0);
        const double ru = ftFreq (up.m, 0.39, 0.49) / f4, rd = ftFreq (dn.m, 0.39, 0.49) / f4;
        chk ("104 slide up (+1.25 semitones a row) and 204 slide down", f0 > 430.0 && f0 < 452.0 && ru > 1.15 && rd < 0.88, num (f0) + " Hz, " + num (ru) + " / " + num (rd));
        setup (4, 1, tone); put (0, 60, 'E', 0x1F);
        const auto fu = ftFxRun (s, 1.0);
        setup (4, 1, tone); put (0, 60, 'E', 0x2F);
        const auto fd = ftFxRun (s, 1.0);
        setup (4, 1, tone); put (0, 60, 'E', 0x5F);
        const auto ft = ftFxRun (s, 1.0);
        const double a = ftFreq (fu.m, 0.01, 0.12) / f0, b = ftFreq (fd.m, 0.01, 0.12) / f0, c = ftFreq (ft.m, 0.01, 0.12) / f0;
        chk ("E1F fine slide up (15/16 semitone: x1.056), E2F down (x0.947), E5F fine-tune (+7/8 semitone: x1.052)", std::abs (a - 1.056) < 0.01 && std::abs (b - 0.947) < 0.01 && std::abs (c - 1.052) < 0.01,
             num (a) + " / " + num (b) + " / " + num (c));
        setup (8, 1, tone); put (0, 60); put (1, 72, '3', 0xFF);
        const auto tp = ftFxRun (s, 2.0);
        const double r2 = ftFreq (tp.m, 0.39, 0.49) / f4;
        chk ("3FF tone portamento: the note slides to the octave and does not start again (1 voice)", r2 > 1.95 && r2 < 2.05 && tp.voices == 1, num (r2) + ", " + juce::String ((int) tp.voices) + " voice(s)");
        setup (8, 1, tone); put (0, 60); put (1, kNone, 'E', 0x31); put (2, 64, '3', 0x08);
        const auto gl = ftFxRun (s, 2.0);
        setup (8, 1, tone); put (0, 60); put (2, 64, '3', 0x08);
        const auto sm = ftFxRun (s, 2.0);
        auto nearSemitone = [] (const std::vector<double>& c)
        {
            int close = 0, n = 0;
            for (auto f : c) { const double st = 12.0 * std::log2 (f / 441.0); ++n; if (std::abs (st - std::round (st)) < 0.17) ++close; }
            return n > 0 ? (double) close / n : 0.0;
        };
        std::vector<double> cg, cs;
        ftFreq (gl.m, 0.255, 0.37, &cg); ftFreq (sm.m, 0.255, 0.37, &cs);
        const double ng = nearSemitone (cg), ns = nearSemitone (cs);
        chk ("E31 glissando: the slide of 308 goes in semitone steps (the pitch of every cycle is a whole semitone), without it it is smooth", ng > 0.85 && ns < 0.75, num (ng) + " / " + num (ns));
        setup (8, 1, tone); put (0, 60, '0', 0x37);
        const auto ar = ftFxRun (s, 2.0);
        std::vector<double> ca;
        ftFreq (ar.m, 0.005, 0.12, &ca);
        const double asp = ftSpread (ca);
        chk ("037 arpeggio: the row plays the note, +3 and +7 semitones (highest over lowest 1.5)", asp > 1.35 && asp < 1.65, num (asp));
        const auto fxs = [] (char f, int v) { fxc::ChanMem m; return fxc::decode (f, v, m, 6); };
        chk ("X1F / X2F extra fine slide (15/64 semitone) in the command", std::abs (fxs ('X', 0x1F).shift - 15.0 / 64.0) < 1.0e-9 && std::abs (fxs ('X', 0x2F).shift + 15.0 / 64.0) < 1.0e-9, "decode");
    }

    // ---- stereo
    {
        setup (4, 1, tone); put (0, 60, '8', 0x00);
        const auto lf = ftFxRun (s, 1.0);
        setup (4, 1, tone); put (0, 60, '8', 0xFF);
        const auto rt = ftFxRun (s, 1.0);
        const double l1 = ftRms (lf.l, 0.01, 0.12), r1 = ftRms (lf.r, 0.01, 0.12), l2 = ftRms (rt.l, 0.01, 0.12), r2 = ftRms (rt.r, 0.01, 0.12);
        chk ("800 set panning: all left, FF all right", r1 < 0.15 * l1 && l2 < 0.15 * r2 && l1 > 0.05 && r2 > 0.05, num (r1 / l1) + " / " + num (l2 / r2));
        setup (8, 1, tone); put (0, 60); for (int r = 1; r <= 6; ++r) put (r, kNone, 'P', 0xF0);
        const auto ps = ftFxRun (s, 2.0);
        const double right = ftRms (ps.r, 0.76, 0.99) / juce::jmax (1.0e-6f, ftRms (ps.l, 0.76, 0.99)), centre = ftRms (ps.r, 0.01, 0.12) / juce::jmax (1.0e-6f, ftRms (ps.l, 0.01, 0.12));
        chk ("PF0 panning slide right: from the middle to the right", std::abs (centre - 1.0) < 0.1 && right > 3.0, num (centre) + " -> " + num (right));
    }
    {   // Hxy: global volume slide
        setup (8, 1, tone); put (0, 60); for (int r = 1; r <= 3; ++r) put (r, kNone, 'H', 0x06);
        const auto h = ftFxRun (s, 2.0);
        const double hr = ftRms (h.m, 0.4, 0.49) / ftRms (h.m, 0.03, 0.12);
        chk ("H06 global volume slide down: the level falls", hr < 0.3, num (hr));
    }

    // ---- the note itself: cut, key off, delay, retrigger, offset, filter
    {
        setup (4, 1, tone); put (0, 60, 'E', 0xC3);
        const auto ec = ftFxRun (s, 1.0);
        setup (4, 1, tone); put (0, 60, 'K', 0x03);
        const auto ko = ftFxRun (s, 1.0);
        setup (4, 1, tone); put (0, 60, 'Q', 0x80);
        const auto qc = ftFxRun (s, 1.0);
        auto cutAt = [] (const FtFxOut& o) { return ftRms (o.m, 0.02, 0.055) > 0.1f && ftRms (o.m, 0.08, 0.12) < 0.01f; };
        chk ("EC3 note cut at tick 3, K03 key off at tick 3, Q80 cut after half a row: all end at 62 ms", cutAt (ec) && cutAt (ko) && cutAt (qc), num (ftRms (ec.m, 0.08, 0.12)) + " / " + num (ftRms (ko.m, 0.08, 0.12)) + " / " + num (ftRms (qc.m, 0.08, 0.12)));
        setup (4, 1, click); put (0, 60, 'E', 0xD3);
        const auto ed = ftFxRun (s, 1.0);
        const auto on = ftOnsets (ed.m);
        chk ("ED3 note delay: the note starts 3 ticks (62 ms) late", on.size() == 1 && std::abs (on[0] - 0.0625) < 0.008, on.empty() ? juce::String ("no note") : num (on[0]) + " s");
        setup (4, 1, click); put (0, 60, 'E', 0x92);
        const auto e9 = ftFxRun (s, 1.0);
        setup (4, 1, click); put (0, 60, 'R', 0x02);
        const auto rr = ftFxRun (s, 1.0);
        auto inRow = [] (const FtFxOut& o) { int n = 0; for (auto t : ftOnsets (o.m)) if (t < 0.123) ++n; return n; };
        chk ("E92 and R02 retrigger every 2 ticks: 3 hits in the first row", inRow (e9) == 3 && inRow (rr) == 3, juce::String (inRow (e9)) + " / " + juce::String (inRow (rr)));
        const auto holes = ftTone (100, 1000);
        setup (4, 1, holes); put (0, 60);
        const auto o0 = ftFxRun (s, 1.0);
        setup (4, 1, holes); put (0, 60, '9', 0x04);
        const auto o4 = ftFxRun (s, 1.0);
        chk ("904 sample offset (1024 frames): a sound that starts with 1000 silent frames is heard at once", ftRms (o0.m, 0.0, 0.012) < 0.05f && ftRms (o4.m, 0.0, 0.012) > 0.3f, num (ftRms (o0.m, 0.0, 0.012)) + " / " + num (ftRms (o4.m, 0.0, 0.012)));
        const auto bright = ftTone (8);   // 5.5 kHz
        setup (8, 1, bright); put (0, 60, 'E', 0x00); put (4, kNone, 'E', 0x01);
        const auto led = ftFxRun (s, 2.0);
        const double on1 = ftRms (led.m, 0.03, 0.24), off1 = ftRms (led.m, 0.53, 0.74);
        chk ("E00 filter on (low-pass: 5.5 kHz is quieter) and E01 filter off", on1 < 0.8 * off1 && off1 > 0.1, num (on1) + " -> " + num (off1));
    }

    // ---- the commands as data: memory of the parameter, descriptions, hardware letters, songs saved with the old letters
    {
        fxc::ChanMem m;
        fxc::decode ('1', 0x08, m, 6);
        const auto again = fxc::decode ('1', 0x00, m, 6);
        const auto pd = fxc::decode ('E', 0xE2, m, 6), tp = fxc::decode ('3', 0x00, m, 6);
        chk ("a command with parameter 00 uses the one before (100 after 108); E and 3: no note command / the last speed",
             again.tick == '1' && again.speed == 8 && pd.tick == 0 && tp.tick == '3' && tp.speed == 0, "decode");
        const bool desc = fxc::describe ('E', 0xE2).contains ("Pattern delay") && fxc::describe ('F', 0x03).contains ("speed") && fxc::describe ('F', 0x7D).contains ("tempo")
                          && fxc::describe ('Q', 0x80).contains ("Cut") && fxc::describe ('X', 0x1F).contains ("fine") && fxc::describe (0, 0).isEmpty();
        chk ("describe() names the commands", desc, "text");
        auto hw = [] (char f, int v) { fxc::toHardware (f, v, 6); return juce::String::charToString ((juce::juce_wchar) (f ? f : '-')) + juce::String (v); };
        const bool hwOk = hw ('8', 0x40) == "P64" && hw ('Q', 0x80) == "C128" && hw ('E', 0xD3) == "D3" && hw ('E', 0xC3) == "C128" && hw ('E', 0x93) == "R3"
                          && hw ('4', 0x8F) == "-0" && hw ('C', 0x20) == "-0" && hw ('D', 0x12) == "-0" && hw ('P', 0xF0) == "-0" && hw ('R', 0x02) == "R2";
        chk ("hardware (MIDI) notes: pan, cut, delay, retrigger are converted, the other commands are dropped (a P, C, D or R of the new set must not be read as the old one)", hwOk,
             hw ('8', 0x40) + " " + hw ('Q', 0x80) + " " + hw ('E', 0xD3) + " " + hw ('E', 0xC3) + " " + hw ('E', 0x93) + " " + hw ('4', 0x8F) + " " + hw ('C', 0x20) + " " + hw ('D', 0x12) + " " + hw ('P', 0xF0) + " " + hw ('R', 0x02));
    }
    {   // a pattern saved before 0.3.116 (no "fxset") has the old letters: they move to the new ones; saved again it is read as it is
        Pattern p (8);
        const struct { char fx; int v; } old[8] = { { 'A', 0x37 }, { 'C', 0x80 }, { 'D', 0x03 }, { 'R', 0x02 }, { 'P', 0x40 }, { 'O', 0x10 }, { 'U', 0x08 }, { 'J', 0x09 } };
        for (int i = 0; i < 8; ++i) { p.at (i, 0).fx = old[i].fx; p.at (i, 0).fxVal = old[i].v; p.at (i, 0).note = 60; p.at (i, 0).inst = 0; }
        auto var = Song::patternToVar (p);
        const bool saved = var.getDynamicObject() != nullptr && (int) var["fxset"] == 2;
        if (auto* o = var.getDynamicObject()) o->removeProperty ("fxset");
        const auto q = Song::patternFromVar (var);
        const struct { char fx; int v; } want[8] = { { '0', 0x37 }, { 'Q', 0x80 }, { 'E', 0xD3 }, { 'E', 0x92 }, { '8', 0x40 }, { '9', 0x10 }, { '1', 0x08 }, { '2', 0x09 } };
        bool good = true;
        for (int i = 0; i < 8; ++i) good = good && q.at (i, 0).fx == want[i].fx && q.at (i, 0).fxVal == want[i].v;
        const auto q2 = Song::patternFromVar (Song::patternToVar (q));
        bool same = true;
        for (int i = 0; i < 8; ++i) same = same && q2.at (i, 0).fx == want[i].fx && q2.at (i, 0).fxVal == want[i].v;
        chk ("an old song: A -> 0, C -> Q, D -> ED, R -> E9, P -> 8, O -> 9, U -> 1, J -> 2; saved again it is not changed twice", saved && good && same,
             juce::String (saved ? "marked" : "not marked") + ", " + (good ? "converted" : "wrong") + ", " + (same ? "stable" : "changed again"));
    }
}

inline void ftVocalSliceTest (juce::String& log)
{
    const double sr = 44100.0;
    const int n = (int) (1.4 * sr);
    juce::AudioBuffer<float> b (1, n);
    juce::Random rnd (9);
    for (int i = 0; i < n; ++i) b.setSample (0, i, (rnd.nextFloat() - 0.5f) * 0.001f);
    auto vowel = [&] (double t0, double t1, double bright)
    {
        for (int i = (int) (t0 * sr); i < (int) (t1 * sr); ++i)
        {
            float s = 0.0f;
            for (int h = 1; h <= 12; ++h) s += std::sin (juce::MathConstants<float>::twoPi * 150.0f * (float) h * (float) i / (float) sr) / (float) h * (h > 5 ? (float) bright : 1.0f);
            b.setSample (0, i, b.getSample (0, i) + 0.25f * s);
        }
    };
    float prev = 0.0f;
    auto hiss = [&] (double t0, double t1, float amp)
    {
        for (int i = (int) (t0 * sr); i < (int) (t1 * sr); ++i)
        {
            const float w = rnd.nextFloat() - 0.5f;
            b.setSample (0, i, b.getSample (0, i) + amp * (w - prev)); prev = w;
        }
    };
    vowel (0.20, 0.45, 1.0);     // vowel after silence
    hiss (0.45, 0.67, 0.5f);     // long fricative
    vowel (0.67, 0.88, 1.0);     // vowel
    hiss (0.95, 0.965, 0.9f);    // plosive burst after a closure
    vowel (0.965, 1.25, 1.0);    // vowel
    const auto v = detectVocalSlices (b, sr, 0.55f, 64);
    log << "vocal slicer (want ~0.20, 0.45, 0.67, 0.95-0.965):";
    for (int x : v) log << " " << juce::String (x / sr, 3);
    auto hasCut = [&] (double t) { for (int x : v) if (std::abs (x / sr - t) < 0.025) return true; return false; };
    {   // the sample view's highlight: the engine reports which slice sounds
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        ftBase (s, 16, 1);
        Instrument in; in.type = Instrument::Sampler; in.sample = b; in.sampleRate = sr; in.rootNote = 60; in.attack = 0.0f; in.gain = 1.0f; in.release = 0.01f;
        in.slices = { 0, 22050, 44100 };
        s.instruments[0] = in;
        s.patterns[0].at (0, 0) = { 62, 0, kNone, 0, 0 };   // slice 3 (index 2)
        juce::uint64 seen = 0;
        ftRender (s, 0.3, [&] (Engine& e, double) { e.sliceWatch.store (0); seen |= e.sliceLit[0].load(); });
        log << "slice highlight bits (want 4): " << (juce::int64) seen << " " << (seen == 4 ? "ok" : "FAIL") << "\n";
    }
    {   // the slicer window in vocal mode (the analysis is kept between slider moves) gives the cuts of the function at every sensitivity
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        ftBase (s, 16, 1);
        Instrument in; in.type = Instrument::Sampler; in.sample = b; in.sampleRate = sr; in.rootNote = 60;
        s.instruments[0] = in;
        SliceDialog dlg (s, 0);
        bool same = true; int counts[4] = { 0, 0, 0, 0 }, k = 0;
        for (double sv : { 55.0, 20.0, 90.0, 55.0 })
        {
            dlg.testVocal (sv);
            std::vector<int> got;
            { const juce::ScopedLock sl (s.lock); got = s.instruments[0].slices; }
            same = same && got == detectVocalSlices (b, sr, (float) sv / 100.0f, 64);
            counts[k++] = (int) got.size();
        }
        log << "slicer window, vocal mode at sensitivity 55 / 20 / 90 / 55: " << counts[0] << " / " << counts[1] << " / " << counts[2] << " / " << counts[3] << " slices " << (same && counts[0] == counts[3] && counts[0] >= 5 ? "ok" : "FAIL") << "\n";
    }
    log << "\nvocal slicer: vowel onset " << (hasCut (0.20) ? "ok" : "FAIL") << ", vowel->fricative " << (hasCut (0.45) ? "ok" : "FAIL")
        << ", fricative->vowel " << (hasCut (0.67) ? "ok" : "FAIL") << ", burst " << (hasCut (0.95) || hasCut (0.965) ? "ok" : "FAIL")
        << ", count " << (int) v.size() << " (want 5-7) " << (v.size() >= 5 && v.size() <= 7 ? "ok" : "FAIL") << "\n";
}

// Sample editor (0.3.130): the play head (engine -> screen), the click marker and the zoom that stays on it, the strip repaint of the play head.
inline void ftWaveHeadTest (juce::String& log)
{
    auto sp = std::make_unique<Song>(); Song& so = *sp; so.initEmpty();
    Instrument in; in.type = Instrument::Sampler; in.sampleRate = 44100.0; in.rootNote = 60; in.gain = 1.0f; in.attack = 0.0f; in.release = 0.01f;
    const int len = 44100 * 3;
    in.sample.setSize (1, len);
    for (int i = 0; i < len; ++i) in.sample.setSample (0, i, 0.6f * std::sin (juce::MathConstants<float>::twoPi * 220.0f * (float) i / 44100.0f));
    so.instruments.push_back (std::move (in));
    const int ii = (int) so.instruments.size() - 1;
    auto eh = std::make_unique<Engine> (so); Engine& e = *eh;
    e.prepareToPlay (512, 44100.0);
    e.play (0, 0);
    juce::AudioBuffer<float> buf (2, 512);
    auto blocks = [&] (int n) { for (int k = 0; k < n; ++k) { buf.clear(); juce::AudioSourceChannelInfo info (&buf, 0, 512); e.getNextAudioBlock (info); } };
    auto shot = [] (WaveDisplay& w, int clipX = -1, int clipW = 0)
    {
        juce::Image img (juce::Image::ARGB, w.getWidth(), w.getHeight(), true, juce::SoftwareImageType());
        juce::Graphics g (img);
        if (clipX >= 0) g.reduceClipRegion (clipX, 0, clipW, w.getHeight());
        w.paintEntireComponent (g, true);
        return img;
    };
    auto bright = [] (const juce::Image& img, int x, int y) { return img.getPixelAt (juce::jlimit (0, img.getWidth() - 1, x), y).getBrightness(); };

    WaveDisplay wd (so); wd.engine = &e; wd.instrument = ii; wd.setSize (800, 200);
    wd.pollNow();
    const bool watching = e.headWatch.load() == ii && wd.headCount() == 0;   // nothing plays: no head
    e.previewNote (0, ii, 60);
    blocks (20); wd.pollNow();
    const int n1 = wd.headCount(); const double p1 = wd.headAt (0);
    const auto withHead = shot (wd);
    const int hx = (int) wd.xOfSample (p1 + 0.5);
    const bool headDrawn = bright (withHead, hx, 175) > 0.9f || bright (withHead, hx - 1, 175) > 0.9f;   // (a bright line below the waveform)
    blocks (20); wd.pollNow();
    const double p2 = wd.headAt (0);
    const bool moveOk = n1 == 1 && p1 > 9000.0 && p1 < 11500.0 && std::abs ((p2 - p1) - 20.0 * 512.0) < 40.0;   // one frame per frame at the root note
    e.previewOff (0, 60);
    blocks (40); wd.pollNow();
    const bool gone = wd.headCount() == 0 && bright (shot (wd), hx, 175) < 0.9f && bright (shot (wd), hx - 1, 175) < 0.9f;   // the voice ended: no head, no line

    // click marker: set by the click (and follows a selection drag), a right-click leaves it, the zoom stays on it
    auto mk = [&] (juce::Point<float> pt, juce::ModifierKeys mods = {})
    {
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), pt, mods, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &wd, &wd, juce::Time::getCurrentTime(), pt, juce::Time::getCurrentTime(), 1, false);
    };
    const bool noMarker = wd.marker() < 0;
    wd.mouseDown (mk ({ 400.0f, 100.0f }));
    const int m1 = wd.marker();
    wd.mouseDrag (mk ({ 600.0f, 100.0f }));
    const int m2 = wd.marker();
    wd.mouseUp (mk ({ 600.0f, 100.0f }));
    wd.mouseDown (mk ({ 100.0f, 100.0f }, juce::ModifierKeys (juce::ModifierKeys::rightButtonModifier)));
    const int m3 = wd.marker();
    wd.mouseUp (mk ({ 100.0f, 100.0f }));
    const bool markOk = noMarker && m1 == len / 2 && m2 == (int) std::lround (0.75 * len) && m3 == m2;
    const auto withMark = shot (wd);
    const int mx = (int) std::lround (wd.xOfSample (m2));
    bool dashed = false;   // the dashed line has pixels of the marker colour on its column and gaps between them
    {
        const auto want = synfx::lcdInk();   // (0.3.214: the marker is in the ink of the screen)
        auto isMarkerCol = [&] (juce::Colour c) { return std::abs ((int) c.getRed() - (int) want.getRed()) + std::abs ((int) c.getGreen() - (int) want.getGreen()) + std::abs ((int) c.getBlue() - (int) want.getBlue()) < 130; };
        int lit = 0, gap = 0;
        for (int y = 4; y < 150; ++y) (isMarkerCol (withMark.getPixelAt (mx, y)) || isMarkerCol (withMark.getPixelAt (mx - 1, y)) ? lit : gap)++;
        dashed = lit > 40 && gap > 20;   // 4 px on, 3 px off
    }
    juce::MouseWheelDetails det; det.deltaX = 0.0f; det.deltaY = 0.2f; det.isReversed = false; det.isSmooth = false; det.isInertial = false;
    const float x0 = wd.xOfSample (m2);
    wd.mouseWheelMove (mk ({ 100.0f, 100.0f }), det);   // the mouse is far from the marker: the zoom is on the marker
    const float x1 = wd.xOfSample (m2);
    const double span1 = wd.viewSpan();
    const bool zoomOk = std::abs (x0 - x1) < 1.0f && span1 < 0.7 * len && span1 > 0.4 * len;

    WaveDisplay w2 (so); w2.instrument = ii; w2.setSize (800, 200);   // no marker: the zoom stays on the point under the mouse
    const double under = 100.0 / 800.0 * len;
    juce::MouseEvent e2 (juce::Desktop::getInstance().getMainMouseSource(), { 100.0f, 100.0f }, juce::ModifierKeys(), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &w2, &w2, juce::Time::getCurrentTime(), { 100.0f, 100.0f }, juce::Time::getCurrentTime(), 1, false);
    w2.mouseWheelMove (e2, det);
    const bool mouseZoomOk = w2.marker() < 0 && std::abs (w2.xOfSample (under) - 100.0f) < 1.0f && w2.viewSpan() < 0.7 * len;

    // the play head repaints a thin strip: that strip must come out the same as in a full repaint (the waveform columns are only drawn inside the clip)
    const auto full = shot (w2), part = shot (w2, 300, 40);
    int diff = 0, dx0 = 9999, dx1 = -1, dy0 = 9999, dy1 = -1;
    auto farApart = [] (juce::Colour a, juce::Colour b)   // (anti-aliased path edges (the envelope) differ by a level or two between a clipped and a full repaint; a missing or wrong column differs by far more)
    { return juce::jmax (std::abs ((int) a.getRed() - (int) b.getRed()), std::abs ((int) a.getGreen() - (int) b.getGreen()), std::abs ((int) a.getBlue() - (int) b.getBlue()), std::abs ((int) a.getAlpha() - (int) b.getAlpha())) > 12; };
    for (int y = 0; y < 200; ++y) for (int x = 300; x < 340; ++x) if (farApart (full.getPixelAt (x, y), part.getPixelAt (x, y))) { ++diff; dx0 = juce::jmin (dx0, x); dx1 = juce::jmax (dx1, x); dy0 = juce::jmin (dy0, y); dy1 = juce::jmax (dy1, y); }
    const bool clipOk = diff == 0;
    const juce::String diffWhere = diff > 0 ? " x " + juce::String (dx0) + "-" + juce::String (dx1) + " y " + juce::String (dy0) + "-" + juce::String (dy1) : juce::String();

    { const juce::ScopedLock sl (so.lock); so.instruments[(size_t) ii].sample.setSize (1, 5000); }   // another length: the marker belongs to the old sample
    const bool forgot = wd.marker() < 0;

    const bool ok = watching && headDrawn && moveOk && gone && markOk && dashed && zoomOk && mouseZoomOk && clipOk && forgot;
    log << "sample editor lines: play head " << (watching ? "ok" : "FAIL") << " (" << n1 << " voice, at " << juce::String (p1, 0) << " then " << juce::String (p2, 0) << " frames " << (moveOk ? "ok" : "FAIL") << ", drawn "
        << (headDrawn ? "ok" : "FAIL") << ", gone after the note " << (gone ? "ok" : "FAIL") << "), click marker at " << m1 << " / " << m2 << " / " << m3 << " " << (markOk ? "ok" : "FAIL") << ", dashed " << (dashed ? "ok" : "FAIL")
        << ", zoom stays on it (" << juce::String (x0, 1) << " -> " << juce::String (x1, 1) << " px) " << (zoomOk ? "ok" : "FAIL") << ", without a marker on the mouse " << (mouseZoomOk ? "ok" : "FAIL")
        << ", strip repaint " << (clipOk ? "ok" : "FAIL " + juce::String (diff) + " px differ" + diffWhere) << ", marker forgotten on a new sample " << (forgot ? "ok" : "FAIL") << (ok ? "" : "  FAIL") << "\n";
}

// Sample editor, Edit screen (0.3.214): nothing of the synth page stays on the sample page after a switch, copy / paste of a range, the snap to a zero
// crossing, the selection bar, normalize of a selection, undo of a paste.
inline void ftSampleEditTest (juce::String& log)
{
    auto sp = std::make_unique<Song>(); Song& so = *sp; so.initEmpty();
    Instrument syn; syn.type = Instrument::Synth;
    so.instruments.push_back (syn);
    const int si = (int) so.instruments.size() - 1;
    Instrument in; in.type = Instrument::Sampler; in.sampleRate = 44100.0; in.rootNote = 60;
    const int len = 44100;
    in.sample.setSize (2, len);
    for (int i = 0; i < len; ++i) { const float v = 0.5f * std::sin (juce::MathConstants<float>::twoPi * 110.0f * (float) i / 44100.0f); in.sample.setSample (0, i, v); in.sample.setSample (1, i, 0.5f * v); }
    so.instruments.push_back (std::move (in));
    const int ii = (int) so.instruments.size() - 1;
    auto eh = std::make_unique<Engine> (so);
    auto svp = std::make_unique<SampleView> (so, *eh); SampleView& sv = *svp;
    sv.setSize (1400, 860);
    sv.setInstrument (si);
    sv.setInstrument (ii);
    const bool clean = ! sv.testSynthLeftovers();
    auto& wd = sv.testWave();

    // the snap: the nearest zero crossing of a 110 Hz sine (one every 200.45 samples) near sample 1000
    wd.snapZero = true;
    const int z = wd.snapPos (1000);
    auto at = [&] (int c, int i) { const juce::ScopedLock sl (so.lock); return so.instruments[(size_t) ii].sample.getSample (c, i); };
    const bool snapOk = z != 1000 && std::abs (z - 1000) <= 110 && ((at (0, z - 1) < 0.0f) != (at (0, z) < 0.0f) || at (0, z) == 0.0f);

    // copy a range, paste it at the end (nothing selected, no marker)
    wd.selectRange (2000, 6000);
    const bool barOk = sv.testSelBarShown();
    sv.copySel();
    const bool copied = sv.testClipLength() == 4000;
    const float want = at (1, 2500);
    wd.clearSelection();
    const bool barGone = ! sv.testSelBarShown();
    sv.pasteClip();
    int newLen = 0; float got = 0.0f;
    { const juce::ScopedLock sl (so.lock); newLen = so.instruments[(size_t) ii].sample.getNumSamples(); got = so.instruments[(size_t) ii].sample.getSample (1, len + 500); }
    const bool pasteOk = newLen == len + 4000 && std::abs (got - want) < 1.0e-6f && wd.selStart() == len && wd.selEnd() == len + 4000;

    // normalize the pasted range only: its peak goes to 1, the rest stays at 0.5
    sv.normalize();
    float peakSel = 0.0f, before = 0.0f;
    { const juce::ScopedLock sl (so.lock); const auto& b = so.instruments[(size_t) ii].sample; peakSel = b.getMagnitude (0, len, 4000); before = b.getMagnitude (0, 0, len); }
    const bool normOk = std::abs (peakSel - 1.0f) < 0.01f && std::abs (before - 0.5f) < 0.01f;

    // undo twice: back to the length before the paste
    sv.undo(); sv.undo();
    int undoLen = 0;
    { const juce::ScopedLock sl (so.lock); undoLen = so.instruments[(size_t) ii].sample.getNumSamples(); }
    const bool undoOk = undoLen == len;
    const bool ok = clean && snapOk && barOk && copied && barGone && pasteOk && normOk && undoOk;
    log << "sample editor (edit screen): synth page gone " << (clean ? "ok" : "FAIL") << ", snap to zero (1000 -> " << z << ") " << (snapOk ? "ok" : "FAIL")
        << ", selection bar " << (barOk && barGone ? "ok" : "FAIL") << ", copy " << (copied ? "ok" : "FAIL") << ", paste at the end " << (pasteOk ? "ok" : "FAIL (" + juce::String (newLen) + ")")
        << ", normalize the selection " << (normOk ? "ok" : "FAIL (" + juce::String (peakSel, 3) + " / " + juce::String (before, 3) + ")") << ", undo " << (undoOk ? "ok" : "FAIL") << (ok ? "" : "  FAIL") << "\n";
}

// Loops of the sampler (0.3.215): forward, ping-pong and backward (read positions from the engine), the loop after the note (keep looping / play on), the
// crossfade over the seam (the output jumps less), and the Loop screen: switching to it, Find best loop on a sine whose loop does not fit.
// The three Lumen themes (0.3.218): they are in the list, carry the colours of the look of the same name (the synth and sample pages, SynthSkin.h),
// the pages follow the theme when the look is Auto, the text and the text on the accent are readable, and the look-and-feel draws them flat.
inline void ftLumenThemesTest (juce::String& log)
{
    auto lum = [] (juce::Colour c)
    {
        auto ch = [] (float v) { return v <= 0.03928f ? v / 12.92f : std::pow ((v + 0.055f) / 1.055f, 2.4f); };
        return 0.2126f * ch (c.getFloatRed()) + 0.7152f * ch (c.getFloatGreen()) + 0.0722f * ch (c.getFloatBlue());
    };
    auto contrast = [&] (juce::Colour a, juce::Colour b) { const float x = lum (a), y = lum (b); return (juce::jmax (x, y) + 0.05f) / (juce::jmin (x, y) + 0.05f); };
    auto& cfg = Config::get();
    const auto keepScheme = cfg.scheme; const int keepSkin = cfg.synthSkin;
    juce::StringArray bad;
    float worstText = 99.0f, worstLit = 99.0f, worstDim = 99.0f;
    static const char* names[3] = { "Lumen Blue", "Lumen Dark", "Lumen Light" };
    for (int k = 1; k <= 3; ++k)
    {
        const juce::String n (names[k - 1]);
        if (! themeNames().contains (n)) { bad.add (n + " missing"); continue; }
        const auto th = themeByName (n);
        if (th.lumen != k || th.studio || th.retro) bad.add (n + " flags");
        if (th.dark != (k != 3)) bad.add (n + " dark/light");
        const auto p = synfx::makePal (k, th);
        if (th.window != p.page || th.card != p.body || th.accent != p.accent || th.text != p.ink || th.textDim != p.muted || th.accent2 != p.mod)
            bad.add (n + " colours differ from the look");
        worstText = juce::jmin (worstText, contrast (th.text, th.card), contrast (th.patText, th.patBg));
        worstLit = juce::jmin (worstLit, contrast (th.accentText, th.accent), contrast (th.cursorText, th.cursor));
        worstDim = juce::jmin (worstDim, contrast (th.textDim, th.card));
        cfg.scheme = n; cfg.synthSkin = 0; synfx::refreshSkin();
        if (synfx::skinKind() != 5 || synfx::pal().accent != th.accent || synfx::pal().page != th.window) bad.add (n + ": the pages do not follow the theme (0.3.247: one look, Orbit Desk)");
        // the look-and-feel: a card is one flat colour (top and bottom the same)
        ModernLookAndFeel lf; lf.apply (th);
        juce::Image img (juce::Image::ARGB, 60, 60, true);
        { juce::Graphics g (img); drawCard (g, { 0.0f, 0.0f, 60.0f, 60.0f }, th, 6.0f); }
        if (img.getPixelAt (30, 8) != img.getPixelAt (30, 52) || img.getPixelAt (30, 30) != th.card) bad.add (n + ": the card is not flat");
    }
    const bool othersOk = themeByName ("Aurora").lumen == 0 && themeByName ("Prism").lumen == 0;
    if (! othersOk) bad.add ("another theme is Lumen");
    // back as it was
    cfg.scheme = keepScheme; cfg.synthSkin = keepSkin; synfx::refreshSkin();
    { ModernLookAndFeel lf; lf.apply (cfg.theme()); }
    if (worstText < 7.0f) bad.add ("text contrast " + juce::String (worstText, 1));
    if (worstLit < 4.5f) bad.add ("text on the accent " + juce::String (worstLit, 1));
    if (worstDim < 4.0f) bad.add ("dim text " + juce::String (worstDim, 1));
    log << "lumen themes: " << (bad.isEmpty() ? "ok" : "FAIL " + bad.joinIntoString ("; ")) << " (contrast text " << juce::String (worstText, 1) << ", on accent " << juce::String (worstLit, 1)
        << ", dim " << juce::String (worstDim, 1) << ")\n";
}

// The Slices screen of the sampler (0.3.217): the grid and the shortest slice, transients on a made-up break, a slice that stops at the next one against
// one that runs on, the slice fade, "Make pattern from the break" (rows and note delays), the screen with its methods and pads, and a save and a load.
inline void ftSliceScreenTest (juce::String& log)
{
    // the grid: a sixteenth at 120 BPM is 5512.5 frames; two seconds hold 16 of them. The shortest slice drops cuts that come too soon.
    const auto gv = gridSlices (88200, 44100.0, 120.0, 16, 64);
    const bool gridOk = gv.size() == 16 && gv[1] == 5513 && gv[15] == 82688;
    std::vector<int> dv { 0, 100, 5000, 5100, 9000 };
    dropShortSlices (dv, 1000);
    const bool dropOk = dv == std::vector<int> { 0, 5000, 9000 };
    // a made-up break: a noise hit every 0.3 s for 2.4 s
    juce::AudioBuffer<float> brk (1, 105840);
    {
        juce::Random rnd (11);
        for (int i = 0; i < brk.getNumSamples(); ++i)
        {
            const double t = std::fmod (i / 44100.0, 0.3);
            brk.setSample (0, i, (float) (std::exp (-t * 30.0) * (rnd.nextFloat() * 2.0 - 1.0) * 0.7));
        }
    }
    const auto tv = detectSlices (brk, 44100.0, 0.5f, 64, 0.06);
    bool hitsOk = tv.size() == 8;
    for (size_t k = 1; hitsOk && k < tv.size(); ++k) hitsOk = std::abs (tv[k] - (int) k * 13230) < 700;
    const auto tvLong = detectSlices (brk, 44100.0, 0.5f, 64, 0.4);
    const bool minOk = tvLong.size() >= 3 && tvLong.size() <= 5;

    // the engine: a slice stops where the next begins, or runs on; the fade
    auto sp = std::make_unique<Song>(); Song& so = *sp; so.initEmpty();
    {
        Instrument a; a.type = Instrument::Sampler; a.sampleRate = 44100.0; a.rootNote = 60; a.gain = 1.0f; a.attack = 0.0f; a.sustain = 1.0f; a.release = 0.05f;
        a.sample.setSize (1, 44100);
        for (int i = 0; i < 44100; ++i) a.sample.setSample (0, i, 0.1f + 0.8f * (float) i / 44100.0f);   // a ramp: the value tells where it was read
        a.slices = { 0, 10000, 20000 };
        so.instruments.push_back (std::move (a));
    }
    const int ii = (int) so.instruments.size() - 1;
    auto eh = std::make_unique<Engine> (so); Engine& e = *eh;
    e.prepareToPlay (512, 44100.0);
    e.play (0, 0);
    juce::AudioBuffer<float> buf (2, 512);
    WaveDisplay wd (so); wd.engine = &e; wd.instrument = ii; wd.setSize (400, 100);
    wd.pollNow();
    auto render = [&] (int frames) { for (int k = 0; k < frames / 32; ++k) { buf.clear(); juce::AudioSourceChannelInfo info (&buf, 0, 32); e.getNextAudioBlock (info); } wd.pollNow(); };
    auto set = [&] (std::function<void (Instrument&)> f) { const juce::ScopedLock sl (so.lock); f (so.instruments[(size_t) ii]); };
    e.previewNote (0, ii, 61);
    render (15000);
    const int stopN = wd.headCount();
    e.previewOff (0, 61); render (8000);
    set ([] (Instrument& in) { in.sliceRunOn = 1; });
    e.previewNote (0, ii, 61);
    render (15000);
    const int runN = wd.headCount();
    const double runHead = runN > 0 ? wd.headAt (0) : -1.0;
    e.previewOff (0, 61); render (8000);
    const bool runOk = stopN == 0 && runN == 1 && std::abs (runHead - 25000.0) < 300.0;
    set ([] (Instrument& in) { in.sliceRunOn = 0; });
    auto firstPeak = [&]
    {
        e.previewNote (0, ii, 61);
        buf.clear(); juce::AudioSourceChannelInfo info (&buf, 0, 64); e.getNextAudioBlock (info);
        const float pk = buf.getMagnitude (0, 0, 64);
        e.previewOff (0, 61); render (8000);
        return pk;
    };
    const float plainPk = firstPeak();
    set ([] (Instrument& in) { in.sliceFade = 10.0f; });
    const float fadePk = firstPeak();
    const bool fadeOk = plainPk > 0.05f && fadePk < plainPk * 0.3f;

    // Make pattern from the break: at 100 BPM and 4 rows a beat a hit every 0.3 s is every 2 rows; a slice at 0.1 s is row 0 + 4 of 6 ticks (on the next track)
    bool patOk = false; int patRows = 0, patNotes = 0;
    {
        Instrument b; b.type = Instrument::Sampler; b.sampleRate = 44100.0; b.rootNote = 48; b.sample = brk;
        b.slices = { 0, 4410 };
        for (int k = 1; k < 8; ++k) b.slices.push_back (k * 13230);
        const Pattern p = slicePattern (b, 3, 100.0, 4, 6, 8, &patNotes);
        patRows = p.numRows;
        const auto& c01 = p.at (0, 1);
        patOk = patRows == 16 && patNotes == 9 && p.at (0, 0).note == 48 && p.at (0, 0).inst == 3 && p.at (0, 0).fx == 0
                && c01.note == 49 && fxc::isExt (c01, 0xD) && (c01.fxVal & 15) == 4 && p.at (2, 0).note == 50 && p.at (14, 0).note == 56 && p.at (1, 0).note == kNone;
    }

    // the screen: the methods slice at once, the pads follow, Each slice sets the fields
    bool screenOk = false, methodsOk = false, eachOk = false, saveOk = false;
    int gridN = 0, eqN = 0, trN = 0, pads = 0;
    {
        auto sp2 = std::make_unique<Song>(); Song& s2 = *sp2; s2.initEmpty();
        Instrument q; q.type = Instrument::Sampler; q.sampleRate = 44100.0; q.rootNote = 48; q.sampleBpm = 100.0f; q.sample = brk;
        s2.instruments.push_back (std::move (q));
        const int qi = (int) s2.instruments.size() - 1;
        auto e2 = std::make_unique<Engine> (s2);
        auto svp = std::make_unique<SampleView> (s2, *e2); SampleView& sv = *svp;
        sv.setSize (1400, 860);
        sv.setInstrument (qi);
        sv.showScreen (3);
        screenOk = sv.screenShown() == 3 && sv.testSliceShown();
        auto count = [&] { const juce::ScopedLock sl (s2.lock); return (int) s2.instruments[(size_t) qi].slices.size(); };
        sv.testSlice (2, 2, -1.0f, 0.0); gridN = count();          // a sixteenth at 100 BPM = 0.15 s: 16 in 2.4 s
        pads = sv.testPadCount();
        sv.testSlice (3, 1, -1.0f, 0.0); eqN = count();            // 8 equal
        sv.testSlice (0, 1, 50.0f, 60.0); trN = count();          // the hits
        methodsOk = gridN == 16 && pads == 16 && eqN == 8 && trN == 8;
        sv.testSliceEach (1);
        bool e1 = false, e2b = false;
        { const juce::ScopedLock sl (s2.lock); const auto& in = s2.instruments[(size_t) qi]; e1 = in.sliceRunOn == 1 && in.smpMono == 0; }
        sv.testSliceEach (2);
        { const juce::ScopedLock sl (s2.lock); const auto& in = s2.instruments[(size_t) qi]; e2b = in.sliceRunOn == 0 && in.smpMono == 1; }
        sv.testSliceEach (1);
        sv.testSliceFade (3.0);
        { const juce::ScopedLock sl (s2.lock); eachOk = e1 && e2b && std::abs (s2.instruments[(size_t) qi].sliceFade - 3.0f) < 0.01f; }
        sv.showScreen (0);
        screenOk = screenOk && ! sv.testSliceShown();
        const juce::var v = s2.toVar (true);
        auto sp3 = std::make_unique<Song>();
        if (sp3->fromVar (v) && qi < (int) sp3->instruments.size())
        {
            const auto& r = sp3->instruments[(size_t) qi];
            saveOk = r.sliceRunOn == 1 && std::abs (r.sliceFade - 3.0f) < 0.01f && (int) r.slices.size() == trN;
        }
    }
    const bool ok = gridOk && dropOk && hitsOk && minOk && runOk && fadeOk && patOk && screenOk && methodsOk && eachOk && saveOk;
    log << "sampler slices screen: grid " << (gridOk ? "ok" : "FAIL") << ", shortest slice " << (dropOk && minOk ? "ok" : "FAIL") << " (" << (int) tvLong.size()
        << "), transients " << (hitsOk ? "ok" : "FAIL") << " (" << (int) tv.size() << "), stop / run on " << (runOk ? "ok" : "FAIL") << " (" << stopN << " / " << runN << " at " << juce::String (runHead, 0)
        << "), fade " << (fadeOk ? "ok" : "FAIL") << " (" << juce::String (plainPk, 3) << " -> " << juce::String (fadePk, 3) << "), pattern " << (patOk ? "ok" : "FAIL") << " (" << patRows << " rows, " << patNotes
        << " notes), methods " << (methodsOk ? "ok" : "FAIL") << " (grid " << gridN << ", pads " << pads << ", equal " << eqN << ", hits " << trN << "), each slice " << (eachOk ? "ok" : "FAIL")
        << ", screen " << (screenOk ? "ok" : "FAIL") << ", save " << (saveOk ? "ok" : "FAIL") << (ok ? "" : "  FAIL") << "\n";
}

// The Envelope screen of the sampler (0.3.216): the start point and the later start of soft notes (read positions from the engine), the fine tuning (the speed
// the sample is read at), velocity -> volume, mono and the choke group (how many notes of an instrument still sound), Find pitch on a detuned sine and on noise,
// the note picture (where a short sample runs out), the screen itself, and the new fields through a save and a load.
inline void ftEnvScreenTest (juce::String& log)
{
    auto sp = std::make_unique<Song>(); Song& so = *sp; so.initEmpty();
    auto ramp = [] (Instrument& in, int len)
    {
        in.type = Instrument::Sampler; in.sampleRate = 44100.0; in.rootNote = 60; in.gain = 1.0f; in.attack = 0.0f; in.sustain = 1.0f; in.release = 0.05f;
        in.sample.setSize (1, len);
        for (int i = 0; i < len; ++i) in.sample.setSample (0, i, 0.1f + 0.8f * (float) i / (float) len);   // a ramp: the value tells where it was read
    };
    { Instrument a; ramp (a, 44100); so.instruments.push_back (std::move (a)); }
    const int ii = (int) so.instruments.size() - 1;
    { Instrument b; ramp (b, 44100); so.instruments.push_back (std::move (b)); }
    const int jj = (int) so.instruments.size() - 1;
    auto eh = std::make_unique<Engine> (so); Engine& e = *eh;
    e.prepareToPlay (512, 44100.0);
    e.play (0, 0);
    juce::AudioBuffer<float> buf (2, 512);
    WaveDisplay wd (so); wd.engine = &e; wd.instrument = ii; wd.setSize (400, 100);
    wd.pollNow();   // (the engine starts to report the read positions of this instrument)
    auto render = [&] (int frames) { for (int k = 0; k < frames / 32; ++k) { buf.clear(); juce::AudioSourceChannelInfo info (&buf, 0, 32); e.getNextAudioBlock (info); } wd.pollNow(); };
    auto quiet = [&] { e.previewOff (0, 60); e.previewOff (1, 60); e.previewOff (1, 64); render (20000); };
    auto set = [&] (int inst, std::function<void (Instrument&)> f) { const juce::ScopedLock sl (so.lock); f (so.instruments[(size_t) inst]); };
    auto headAfter = [&] (float vol, int frames) { e.previewNote (0, ii, 60, vol); render (frames); const double h = wd.headCount() > 0 ? wd.headAt (0) : -1.0; quiet(); return h; };

    // the start point, and soft notes later (100 ms at the softest: half velocity = 50 ms = 2205 frames)
    set (ii, [] (Instrument& in) { in.smpStart = 10000; in.smpVelStart = 100.0f; });
    const double hFull = headAfter (1.0f, 64), hHalf = headAfter (0.5f, 64);
    const bool startOk = hFull >= 10000.0 && hFull <= 10100.0, velStartOk = std::abs (hHalf - (10000.0 + 2205.0 + 64.0)) < 40.0;
    // the fine tuning: +100 cents reads 2^(1/12) times as fast
    set (ii, [] (Instrument& in) { in.smpStart = 0; in.smpVelStart = 0.0f; in.smpFine = 100.0f; });
    const double hFine = headAfter (1.0f, 4096);
    set (ii, [] (Instrument& in) { in.smpFine = 0.0f; });
    const double hPlain = headAfter (1.0f, 4096);
    const double fineRatio = hPlain > 0.0 ? hFine / hPlain : 0.0;
    const bool fineOk = std::abs (fineRatio - std::exp2 (1.0 / 12.0)) < 0.01;
    // velocity -> volume: the first block of a note at a quarter of the velocity against a full one
    auto peakAt = [&] (float vol)
    {
        e.previewNote (0, ii, 60, vol);
        buf.clear(); juce::AudioSourceChannelInfo info (&buf, 0, 512); e.getNextAudioBlock (info);
        const float pk = buf.getMagnitude (0, 0, 512);
        quiet();
        return pk;
    };
    const float fullPk = peakAt (1.0f), quarterPk = peakAt (0.25f);
    set (ii, [] (Instrument& in) { in.smpVelVol = 0.0f; });
    const float flatPk = peakAt (0.25f);
    set (ii, [] (Instrument& in) { in.smpVelVol = 1.0f; });
    const float r1 = fullPk > 0.0f ? quarterPk / fullPk : 0.0f, r0 = fullPk > 0.0f ? flatPk / fullPk : 0.0f;
    const bool velVolOk = std::abs (r1 - 0.25f) < 0.05f && std::abs (r0 - 1.0f) < 0.05f;
    // mono and the choke group: notes of the instrument that still sound after a second note (on another track)
    auto twoNotes = [&] (int second)
    {
        e.previewNote (0, ii, 60);
        render (2048);
        e.previewNote (1, second, 64);
        render (4096);
        wd.instrument = ii; wd.pollNow();
        const int n = wd.headCount();
        quiet();
        return n;
    };
    const int polyN = twoNotes (ii);
    set (ii, [] (Instrument& in) { in.smpMono = 1; });
    const int monoN = twoNotes (ii);
    set (ii, [] (Instrument& in) { in.smpMono = 0; });
    const int noChokeN = twoNotes (jj);
    set (ii, [] (Instrument& in) { in.chokeGroup = 2; });
    set (jj, [] (Instrument& in) { in.chokeGroup = 2; });
    const int chokeN = twoNotes (jj);
    set (jj, [] (Instrument& in) { in.chokeGroup = 3; });
    const int otherGroupN = twoNotes (jj);
    const bool voicesOk = polyN == 2 && monoN == 1 && noChokeN == 1 && chokeN == 0 && otherGroupN == 1;
    // a loop to the very last frame of the sample keeps sounding (before 0.3.216 the note stopped when it read that frame)
    set (ii, [] (Instrument& in) { in.chokeGroup = 0; in.loopStart = 30000; in.loopEnd = 44100; });
    e.previewNote (0, ii, 60);
    render (90000);
    const int endLoopN = wd.headCount();
    quiet();
    set (ii, [] (Instrument& in) { in.loopStart = in.loopEnd = 0; });
    const bool endLoopOk = endLoopN == 1;

    // Find pitch: a sine at A-3 + 12 cents becomes root A-3 with -12 cents; noise has no pitch
    bool pitchOk = false, noiseOk = false, screenOk = false, picOk = false, saveOk = false;
    juce::String found;
    {
        auto sp2 = std::make_unique<Song>(); Song& s2 = *sp2; s2.initEmpty();
        Instrument q; q.type = Instrument::Sampler; q.sampleRate = 44100.0; q.rootNote = 60;
        const double hz = 220.0 * std::exp2 (12.0 / 1200.0);
        q.sample.setSize (1, 44100);
        for (int i = 0; i < 44100; ++i) q.sample.setSample (0, i, 0.6f * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / 44100.0) * juce::jmin (1.0f, (float) i / 200.0f));
        s2.instruments.push_back (std::move (q));
        const int qi = (int) s2.instruments.size() - 1;
        Instrument nz; nz.type = Instrument::Sampler; nz.sampleRate = 44100.0; nz.rootNote = 60;
        nz.sample.setSize (1, 44100);
        juce::Random rnd (7);
        for (int i = 0; i < 44100; ++i) nz.sample.setSample (0, i, rnd.nextFloat() * 1.2f - 0.6f);
        s2.instruments.push_back (std::move (nz));
        const int ni = (int) s2.instruments.size() - 1;
        auto e2 = std::make_unique<Engine> (s2);
        auto svp = std::make_unique<SampleView> (s2, *e2); SampleView& sv = *svp;
        sv.setSize (1400, 860);
        sv.setInstrument (qi);
        sv.showScreen (2);
        screenOk = sv.screenShown() == 2 && sv.testEnvShown();
        sv.findPitch();
        found = sv.testPitchFound();
        { const juce::ScopedLock sl (s2.lock); const auto& in = s2.instruments[(size_t) qi]; pitchOk = in.rootNote == 57 && std::abs (in.smpFine + 12.0f) <= 1.0f; }
        sv.setInstrument (ni);
        sv.findPitch();
        noiseOk = sv.testPitchFound() == "no clear pitch";
        // the note picture: a 0.5 s sample held for 1 s runs out at 0.5 s; looped and kept looping it sounds to the end of the release
        {
            Instrument sh; sh.type = Instrument::Sampler; sh.sampleRate = 44100.0; sh.attack = 0.0f; sh.sustain = 1.0f; sh.release = 0.2f;
            sh.sample.setSize (1, 22050); for (int i = 0; i < 22050; ++i) sh.sample.setSample (0, i, 0.5f);
            EnvNoteSim sim;
            sim.run (sh, 1.0, 1.4, 400);
            const bool runsOut = std::abs (sim.ranOut - 0.5) < 0.01;
            sh.loopStart = 11025; sh.loopEnd = 22050; sh.loopInRel = true;
            sim.run (sh, 1.0, 1.4, 400);
            const bool loops = sim.ranOut < 0.0 && std::abs (sim.soundEnd - 1.2) < 0.01;
            picOk = runsOut && loops && std::abs (EnvNoteSim::envAt (sh, 1.1, 1.0) - 0.5f) < 0.01f;   // (halfway through the release)
        }
        sv.showScreen (0);
        screenOk = screenOk && ! sv.testEnvShown();
        // the new fields through a save and a load
        {
            const juce::ScopedLock sl (s2.lock);
            auto& in = s2.instruments[(size_t) qi];
            in.smpStart = 1234; in.smpVelStart = 25.0f; in.smpVelVol = 0.4f; in.smpMono = 1; in.chokeGroup = 3;
        }
        const juce::var v = s2.toVar (true);
        auto sp3 = std::make_unique<Song>();
        if (sp3->fromVar (v) && qi < (int) sp3->instruments.size())
        {
            const auto& r = sp3->instruments[(size_t) qi];
            saveOk = r.smpStart == 1234 && std::abs (r.smpVelStart - 25.0f) < 0.01f && std::abs (r.smpVelVol - 0.4f) < 0.01f && r.smpMono == 1 && r.chokeGroup == 3
                     && std::abs (r.smpFine + 12.0f) <= 1.0f && r.rootNote == 57;
        }
    }
    const bool ok = startOk && velStartOk && fineOk && velVolOk && voicesOk && endLoopOk && pitchOk && noiseOk && screenOk && picOk && saveOk;
    log << "sampler envelope screen: start point " << (startOk ? "ok" : "FAIL") << " (" << juce::String (hFull, 0) << "), soft notes later " << (velStartOk ? "ok" : "FAIL") << " (" << juce::String (hHalf, 0)
        << "), fine +100 ct " << (fineOk ? "ok" : "FAIL") << " (x" << juce::String (fineRatio, 4) << "), velocity to volume " << (velVolOk ? "ok" : "FAIL") << " (" << juce::String (r1, 2) << " / " << juce::String (r0, 2)
        << "), voices poly " << polyN << " mono " << monoN << " other inst " << noChokeN << " choke " << chokeN << " other group " << otherGroupN << " " << (voicesOk ? "ok" : "FAIL") << ", loop to the end " << (endLoopOk ? "ok" : "FAIL")
        << ", find pitch " << (pitchOk ? "ok" : "FAIL") << " (" << found << "), noise " << (noiseOk ? "ok" : "FAIL") << ", note picture " << (picOk ? "ok" : "FAIL")
        << ", screen " << (screenOk ? "ok" : "FAIL") << ", save " << (saveOk ? "ok" : "FAIL") << (ok ? "" : "  FAIL") << "\n";
}

inline void ftLoopModeTest (juce::String& log)
{
    auto sp = std::make_unique<Song>(); Song& so = *sp; so.initEmpty();
    Instrument in; in.type = Instrument::Sampler; in.sampleRate = 44100.0; in.rootNote = 60; in.gain = 1.0f; in.attack = 0.0f; in.sustain = 1.0f; in.release = 0.5f;
    const int len = 4000;
    in.sample.setSize (1, len);
    for (int i = 0; i < len; ++i) in.sample.setSample (0, i, -0.8f + 1.6f * (float) i / (float) len);   // a ramp: the value tells where it was read
    in.loopStart = 1000; in.loopEnd = 3000;
    so.instruments.push_back (std::move (in));
    const int ii = (int) so.instruments.size() - 1;
    auto eh = std::make_unique<Engine> (so); Engine& e = *eh;
    e.prepareToPlay (512, 44100.0);
    e.play (0, 0);
    juce::AudioBuffer<float> buf (2, 512);
    WaveDisplay wd (so); wd.engine = &e; wd.instrument = ii; wd.setSize (400, 100);
    wd.pollNow();
    // runs `frames` frames in blocks of 32 and gives the read position after every block
    auto trace = [&] (int frames) { std::vector<double> p; for (int k = 0; k < frames / 32; ++k) { buf.clear(); juce::AudioSourceChannelInfo info (&buf, 0, 32); e.getNextAudioBlock (info); wd.pollNow(); p.push_back (wd.headCount() > 0 ? wd.headAt (0) : -1.0); } return p; };
    auto setLoop = [&] (int mode, float xf, bool rel) { const juce::ScopedLock sl (so.lock); auto& x = so.instruments[(size_t) ii]; x.loopMode = mode; x.loopXfade = xf; x.loopInRel = rel; };
    auto runMode = [&] (int mode, int& ups, int& downs, bool& inside)
    {
        setLoop (mode, 0.0f, false);
        e.previewNote (0, ii, 60);
        const auto p = trace (16000);
        e.previewOff (0, 60); trace (30000);
        ups = downs = 0; inside = true;
        for (size_t k = 100; k < p.size(); ++k)   // (after 3200 frames the loop has been reached)
        {
            if (p[k] < 990.0 || p[k] > 3001.0) inside = false;
            const double d = p[k] - p[k - 1];
            if (d > 10.0 && d < 40.0) ++ups; else if (d < -10.0 && d > -40.0) ++downs;
        }
    };
    int fu, fd, pu, pd, bu, bd; bool fi, pi, bi;
    runMode (0, fu, fd, fi); runMode (1, pu, pd, pi); runMode (2, bu, bd, bi);
    const bool fwdOk = fi && fu > 300 && fd == 0, pingOk = pi && pu > 100 && pd > 100, backOk = bi && bd > 300 && bu == 0;

    // after the note: keep looping stays inside the loop, play on goes past its end
    auto afterNote = [&] (bool rel)
    {
        setLoop (0, 0.0f, rel);
        e.previewNote (0, ii, 60);
        trace (6000);
        e.previewOff (0, 60);
        const auto p = trace (3000);
        double hi = 0.0; for (double x : p) hi = juce::jmax (hi, x);
        trace (40000);
        return hi;
    };
    const double keepHi = afterNote (true), onHi = afterNote (false);
    const bool relOk = keepHi <= 3001.0 && onHi > 3001.0;

    // the crossfade: the biggest step between two output frames, plain against faded (the ramp jumps 0.8 at the seam)
    auto maxStep = [&] (float xf)
    {
        setLoop (0, xf, false);
        e.previewNote (0, ii, 60);
        float last = 0.0f, big = 0.0f; bool first = true;
        for (int k = 0; k < 30; ++k)
        {
            buf.clear(); juce::AudioSourceChannelInfo info (&buf, 0, 512); e.getNextAudioBlock (info);
            for (int i = 0; i < 512; ++i) { const float v = buf.getSample (0, i); if (! first && k > 8) big = juce::jmax (big, std::abs (v - last)); last = v; first = false; }
        }
        e.previewOff (0, 60); trace (40000);
        return big;
    };
    const float plainStep = maxStep (0.0f), fadedStep = maxStep (10.0f);
    const bool xfOk = plainStep > 0.05f && fadedStep < plainStep * 0.25f;

    // the Loop screen and Find best loop: a 100 Hz sine, its loop 30 samples short of whole periods
    bool screenOk = false, findOk = false;
    {
        auto sp2 = std::make_unique<Song>(); Song& s2 = *sp2; s2.initEmpty();
        Instrument q; q.type = Instrument::Sampler; q.sampleRate = 44100.0; q.rootNote = 60;
        q.sample.setSize (1, 44100);
        for (int i = 0; i < 44100; ++i) q.sample.setSample (0, i, 0.7f * std::sin (juce::MathConstants<float>::twoPi * 100.0f * (float) i / 44100.0f));
        q.loopStart = 4410; q.loopEnd = 4410 + 441 * 40 - 30;
        s2.instruments.push_back (std::move (q));
        const int qi = (int) s2.instruments.size() - 1;
        auto e2 = std::make_unique<Engine> (s2);
        auto svp = std::make_unique<SampleView> (s2, *e2); SampleView& sv = *svp;
        sv.setSize (1400, 860);
        sv.setInstrument (qi);
        sv.showScreen (1);
        screenOk = sv.screenShown() == 1 && sv.testLoopShown();
        auto jumpOf = [&] { float now, plain, rough; const juce::ScopedLock sl (s2.lock); SeamView::jumps (s2.instruments[(size_t) qi], now, plain, rough); return plain; };
        const float before = jumpOf();
        sv.findBestLoop();
        const float after = jumpOf();
        int L = 0; { const juce::ScopedLock sl (s2.lock); L = s2.instruments[(size_t) qi].loopEnd - s2.instruments[(size_t) qi].loopStart; }
        findOk = after < before * 0.2f && L % 441 <= 2;   // (whole periods of 441 samples)
        sv.showScreen (0);
        screenOk = screenOk && ! sv.testLoopShown();
        log << "loop screen: find best loop jump " << juce::String (before, 4) << " -> " << juce::String (after, 4) << ", length " << L << "\n";
    }
    const bool ok = fwdOk && pingOk && backOk && relOk && xfOk && screenOk && findOk;
    log << "sampler loops: forward " << (fwdOk ? "ok" : "FAIL") << " (" << fu << " up, " << fd << " down), ping-pong " << (pingOk ? "ok" : "FAIL") << " (" << pu << " up, " << pd << " down), backward "
        << (backOk ? "ok" : "FAIL") << " (" << bu << " up, " << bd << " down), after the note: keep looping " << juce::String (keepHi, 0) << " / play on " << juce::String (onHi, 0) << " " << (relOk ? "ok" : "FAIL")
        << ", crossfade step " << juce::String (plainStep, 4) << " -> " << juce::String (fadedStep, 4) << " " << (xfOk ? "ok" : "FAIL") << ", loop screen " << (screenOk ? "ok" : "FAIL")
        << ", find best loop " << (findOk ? "ok" : "FAIL") << (ok ? "" : "  FAIL") << "\n";
}

// Automation of the dials of the built-in synth (0.3.205): the keys decode, a lane of the cutoff of the analog engine opens the filter while the note plays, and the instrument keeps working without it
inline void ftSynthAutoTest (juce::String& log)
{
    int bad = 0;
    juce::String what;
    {   // every key of both tables decodes (and a key is found back from the control that reads it)
        for (int va = 0; va < 2; ++va)
        {
            const int n = va ? (int) vaKeys().size() : (int) synKeys().size();
            for (int k = 0; k < n; ++k)
            {
                const auto d = synAutoDecode (synAutoParamId (3, va != 0, k));
                if (! d.ok || d.inst != 3 || d.key != k || d.va != (va != 0) || ! isSynAutoParam (kInstrumentTrack, synAutoParamId (3, va != 0, k))) { ++bad; what << " decode " << va << "/" << k; }
            }
        }
        if (isSynAutoParam (kInstrumentTrack, pluginParamId (3, 120)) || isSynAutoParam (1, synAutoParamId (3, true, 0))) { ++bad; what << " plug-in numbers"; }
        bool va = false;
        const int k = synAutoFindKey ([] (const Instrument& i) { return i.cutoff; }, true, va);
        if (k < 0 || ! va || juce::String (vaKeys()[(size_t) k].key) != "cut") { ++bad; what << " find key"; }
    }
    int cutKey = -1;
    for (size_t i = 0; i < vaKeys().size(); ++i) if (juce::String (vaKeys()[i].key) == "cut") cutKey = (int) i;
    auto hf = [] (const std::vector<float>& x, double t0, double t1)   // the roughness of the signal: its slope against its size (a bright sound has more)
    {
        double sd = 0, sa = 0;
        for (size_t i = (size_t) (t0 * 44100.0) + 1; i < (size_t) (t1 * 44100.0) && i < x.size(); ++i) { const double d2 = (double) x[i] - 2.0 * x[i - 1] + (i > 1 ? x[i - 2] : 0.0f); sd += d2 * d2; sa += (double) x[i] * x[i]; }
        return sa > 0 ? sd / sa : 0.0;
    };
    float baseCut = 300.0f;
    auto run = [&] (bool automate)
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        ftBase (s, 64, 4);
        Instrument in; in.type = Instrument::Synth; in.engine = 4; in.attack = 0.001f; in.sustain = 1.0f; in.decay = 0.2f; in.release = 0.05f; in.gain = 0.6f;
        in.wave = Instrument::Saw; in.cutoff = baseCut; in.reso = 0.1f; in.fltEnv = 0.0f; in.fltKey = 0.0f;
        s.instruments.push_back (in);
        s.tracks[1].inst = 1;
        s.patterns[0].at (0, 1) = { 45, 1, kNone, 0, 0 };
        if (automate && cutKey >= 0)
        {
            const auto d = synAutoDecode (synAutoParamId (1, true, cutKey));
            s.patterns[0].lanes.push_back ({ kInstrumentTrack, synAutoParamId (1, true, cutKey), { { 0.0f, valueToNorm (d.def, 300.0f) }, { 24.0f, valueToNorm (d.def, 300.0f) }, { 26.0f, 1.0f }, { 64.0f, 1.0f } } });
        }
        auto y = ftRender (s, 6.0);
        return std::make_pair (hf (y, 0.3, 0.8), hf (y, 2.2, 2.7));
    };
    const auto flat = run (false), auto_ = run (true);
    baseCut = 20000.0f; const auto opened = run (false);
    log << "synth automation reference: cutoff 20000 flat " << juce::String (opened.first, 3) << "/" << juce::String (opened.second, 3) << "\n";
    if (! (std::abs (flat.first - flat.second) < 0.2 * opened.second)) { ++bad; what << " flat changed " << juce::String (flat.first, 3) << "/" << juce::String (flat.second, 3); }
    if (! (auto_.second > 0.5 * opened.second && auto_.first < 0.3 * auto_.second)) { ++bad; what << " lane did not open the filter " << juce::String (auto_.first, 3) << "/" << juce::String (auto_.second, 3); }
    log << "synth automation: dial rough early/late flat " << juce::String (flat.first, 3) << "/" << juce::String (flat.second, 3) << ", automated " << juce::String (auto_.first, 3) << "/" << juce::String (auto_.second, 3) << (bad == 0 ? "" : "  FAIL" + what) << "\n";
}

// 0.3.248: automation of a layer of a stack. The slot rides in the key; the lane moves the dial of that layer only, in a copy of its own (an undo step that shares the
// old sound keeps it); a lane of the instrument itself (no slot) or of an empty slot does nothing to a stack; the Vowel engine's dials are in the table.
inline void ftSynthLayerAutoTest (juce::String& log)
{
    int bad = 0;
    juce::String what;
    if ((int) synKeys().size() >= kSynLayerStep || (int) vaKeys().size() >= kSynLayerStep) { ++bad; what << " key tables outgrew kSynLayerStep"; }
    for (int va = 0; va < 2; ++va)
        for (int l = -1; l < layers::kMax; ++l)
        {
            const int n = va ? (int) vaKeys().size() : (int) synKeys().size();
            for (int k = 0; k < n; ++k)
            {
                const int id = synAutoParamId (7, va != 0, k, l);
                const auto d = synAutoDecode (id);
                if (! d.ok || d.inst != 7 || d.key != k || d.layer != l || d.va != (va != 0) || ! isSynAutoParam (kInstrumentTrack, id)) { ++bad; what << " decode " << va << "/" << l << "/" << k; break; }
            }
        }
    for (const char* key : { "vwMorph", "vwX", "vwYB", "vwBreath", "vwVibRate", "vwLip", "vwJaw", "vwTip", "vwTeeth", "vwPalate", "vwNasal", "vwThroat" }) if (synFindKey (key) == nullptr) { ++bad; what << " no key " << key; }
    int cutKey = -1;
    for (size_t i = 0; i < vaKeys().size(); ++i) if (juce::String (vaKeys()[i].key) == "cut") cutKey = (int) i;
    auto hf = [] (const std::vector<float>& x, double t0, double t1)
    {
        double sd = 0, sa = 0;
        for (size_t i = (size_t) (t0 * 44100.0) + 1; i < (size_t) (t1 * 44100.0) && i < x.size(); ++i) { const double d2 = (double) x[i] - 2.0 * x[i - 1] + (i > 1 ? x[i - 2] : 0.0f); sd += d2 * d2; sa += (double) x[i] * x[i]; }
        return sa > 0 ? sd / sa : 0.0;
    };
    float keptCut = -1.0f, endCut = -1.0f;
    auto run = [&] (int layer, float baseCut)   // layer -2: no lane
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        ftBase (s, 64, 4);
        Instrument in; in.type = Instrument::Synth; in.engine = 4; in.attack = 0.001f; in.sustain = 1.0f; in.decay = 0.2f; in.release = 0.05f; in.gain = 0.6f;
        in.wave = Instrument::Saw; in.cutoff = baseCut; in.reso = 0.1f; in.fltEnv = 0.0f; in.fltKey = 0.0f;
        layers::toStack (in);   // slot 0: the analog sound
        s.instruments.push_back (in);
        s.tracks[1].inst = 1;
        s.patterns[0].at (0, 1) = { 45, 1, kNone, 0, 0 };
        if (layer > -2 && cutKey >= 0)
        {
            const int id = synAutoParamId (1, true, cutKey, layer);
            const auto d = synAutoDecode (id);
            s.patterns[0].lanes.push_back ({ kInstrumentTrack, id, { { 0.0f, valueToNorm (d.def, 300.0f) }, { 24.0f, valueToNorm (d.def, 300.0f) }, { 26.0f, 1.0f }, { 64.0f, 1.0f } } });
        }
        const Instrument undoStep = s.instruments[1];   // (shares the slot sound, as an undo step does)
        auto y = ftRender (s, 6.0);
        keptCut = undoStep.lySnd[0] != nullptr ? undoStep.lySnd[0]->cutoff : -1.0f;
        endCut = s.instruments[1].lySnd[0] != nullptr ? s.instruments[1].lySnd[0]->cutoff : -1.0f;
        return std::make_pair (hf (y, 0.3, 0.8), hf (y, 2.2, 2.7));
    };
    const auto flat = run (-2, 300.0f);
    const auto opened = run (-2, 20000.0f);
    const auto lay = run (0, 300.0f);
    const float layKept = keptCut, layEnd = endCut;
    const auto host = run (-1, 300.0f);     // a lane of the instrument itself: a stack ignores it
    const auto empty = run (2, 300.0f);     // an empty slot
    const float emptyEnd = endCut;
    if (! (lay.second > 0.5 * opened.second && lay.first < 0.3 * lay.second)) { ++bad; what << " layer lane did not open the filter " << juce::String (lay.first, 3) << "/" << juce::String (lay.second, 3); }
    if (! (std::abs (layKept - 300.0f) < 0.01f && layEnd > 15000.0f)) { ++bad; what << " copy: undo step " << layKept << ", layer " << layEnd; }
    if (! (std::abs (host.first - host.second) < 0.2 * opened.second && std::abs (empty.first - empty.second) < 0.2 * opened.second && std::abs (emptyEnd - 300.0f) < 0.01f))
        { ++bad; what << " a lane without a layer moved the stack " << juce::String (host.second, 3) << "/" << juce::String (empty.second, 3); }
    log << "synth layer automation: rough early/late flat " << juce::String (flat.first, 3) << "/" << juce::String (flat.second, 3) << ", layer lane " << juce::String (lay.first, 3) << "/"
        << juce::String (lay.second, 3) << ", undo step kept " << layKept << " Hz, layer at " << layEnd << " Hz" << (bad == 0 ? "" : "  FAIL" + what) << "\n";
}

inline void ftMpeTest (juce::String& log)
{
    {
        MpeTracker t; MpeSettings s;     // auto mode, 48 / 2 semitones
        auto cc = [&] (int ch, int n, int v) { return t.feed (juce::MidiMessage::controllerEvent (ch, n, v), s); };
        const bool offBefore = ! t.active (s);
        cc (1, 101, 0); cc (1, 100, 6); cc (1, 6, 15);                                      // MPE Configuration Message: lower zone, 15 member channels
        const bool zone = t.active (s) && t.memberChannel (2, s) && t.memberChannel (16, s) && t.masterChannel (1, s) && ! t.memberChannel (1, s);
        t.feed (juce::MidiMessage::pitchWheel (3, 16383), s);                                   // bend before the note (as controllers do)
        cc (3, 74, 40);
        const auto on = t.feed (juce::MidiMessage::noteOn (3, 64, (juce::uint8) 90), s);
        cc (3, 74, 100);                                                                        // slide moves from 40 to 100
        t.feed (juce::MidiMessage::channelPressureChange (3, 127), s);
        const auto master = t.feed (juce::MidiMessage::pitchWheel (1, 16383), s);               // master bend: +2 semitones on top
        const float bend = t.bendSemis (3, s), slide = t.slideMove (3), press = t.channel (3).pressure;
        const bool noteOk = on.kind == MpeTracker::Event::NoteOn && on.note == 64 && t.channel (3).note == 64 && master.kind == MpeTracker::Event::Expression && master.master;
        const bool valOk = std::abs (bend - 50.0f) < 0.1f && std::abs (slide - 60.0f / 127.0f) < 0.01f && std::abs (press - 1.0f) < 0.01f;
        t.feed (juce::MidiMessage::noteOff (3, 64), s);
        const bool offOk = t.channel (3).note == -1;
        MpeSettings off; off.mode = 0; MpeTracker t2;                                           // MPE off: the wheel is a master bend of any keyboard, pressure is ignored
        const auto w = t2.feed (juce::MidiMessage::pitchWheel (1, 16383), off);
        const bool wheelOk = w.kind == MpeTracker::Event::Expression && std::abs (t2.bendSemis (1, off) - 2.0f) < 0.01f
                          && t2.feed (juce::MidiMessage::channelPressureChange (2, 100), off).kind == MpeTracker::Event::None;
        // engine: +12 semitones doubles the pitch, an amp factor of 0.5 halves the level
        double hz[2] = { 0.0, 0.0 }, rmsRatio = 0.0;
        for (int k = 0; k < 2; ++k)
        {
            auto sp = std::make_unique<Song>(); Song& so = *sp; so.initEmpty();
            Instrument in; in.type = Instrument::Sampler; in.sampleRate = 44100.0; in.rootNote = 60;
            in.sample.setSize (1, 44100 * 3);
            for (int i = 0; i < 44100 * 3; ++i) in.sample.setSample (0, i, 0.6f * std::sin (juce::MathConstants<float>::twoPi * 220.0f * (float) i / 44100.0f));
            so.instruments.push_back (std::move (in));
            const int ii = (int) so.instruments.size() - 1;
            bool started = false, bent = false;
            auto out = ftRender (so, 1.2, [&] (Engine& e, double tm)
            {
                if (! started) { started = true; e.previewNote (0, ii, 60); }
                if (k == 1 && ! bent && tm > 0.05) { bent = true; e.previewExpression (0, 60, 12.0, 0.0f, 0.5f); }
            });
            int zc = 0; for (int i = (int) (0.3 * 44100) + 1; i < (int) (0.7 * 44100); ++i) if ((out[(size_t) i - 1] < 0) != (out[(size_t) i] < 0)) ++zc;
            hz[k] = zc / 2.0 / 0.4;
            auto rms = [&] { double sum = 0; int n = 0; for (int i = (int) (0.3 * 44100); i < (int) (0.7 * 44100); ++i, ++n) sum += out[(size_t) i] * out[(size_t) i]; return std::sqrt (sum / n); };
            if (k == 0) rmsRatio = rms(); else rmsRatio = rms() / juce::jmax (1.0e-9, rmsRatio);
        }
        const bool engOk = std::abs (hz[0] - 220.0) < 15.0 && std::abs (hz[1] - 440.0) < 25.0 && std::abs (rmsRatio - 0.5) < 0.08;
        log << "mpe: off before MCM " << (offBefore ? "ok" : "FAIL") << ", zone " << (zone ? "ok" : "FAIL") << ", note " << (noteOk ? "ok" : "FAIL") << ", values (bend " << juce::String (bend, 2) << " semitones, slide " << juce::String (slide, 3)
            << ", pressure " << juce::String (press, 2) << ") " << (valOk ? "ok" : "FAIL") << ", note off " << (offOk ? "ok" : "FAIL") << ", wheel without MPE " << (wheelOk ? "ok" : "FAIL")
            << ", engine " << juce::String (hz[0], 0) << " -> " << juce::String (hz[1], 0) << " Hz, level x" << juce::String (rmsRatio, 2) << (engOk ? "" : "  FAIL")
            << ((offBefore && zone && noteOk && valOk && offOk && wheelOk && engOk) ? "" : "  FAIL") << "\n";
    }
    {
        // pressure / slide on the other synth engines: volume doubles, and "filter" makes the additive spectrum brighter, with no filter switched on
        double rms[3] {}, bright[3] {};
        for (int k = 0; k < 3; ++k)
        {
            auto sp = std::make_unique<Song>(); Song& so = *sp; ftBase (so, 16, 1);
            Instrument in; in.type = Instrument::Synth; in.engine = 3; in.adBright = 0.3f; in.sustain = 1.0f; in.attack = 0.0f;
            so.instruments[0] = std::move (in);
            bool started = false, set = false;
            auto out = ftRender (so, 0.8, [&] (Engine& e, double tm)
            {
                if (! started) { started = true; e.previewNote (0, 0, 57); }
                if (k > 0 && ! set && tm > 0.05) { set = true; e.previewExpression (0, 57, 0.0, k == 2 ? 3.0f : 0.0f, k == 1 ? 2.0f : 1.0f); }
            });
            double e0 = 0, e1 = 0; int n = 0;
            for (int i = (int) (0.3 * 44100); i < (int) (0.7 * 44100); ++i, ++n) { e0 += out[(size_t) i] * out[(size_t) i]; const double d = out[(size_t) i] - out[(size_t) i - 1]; e1 += d * d; }
            rms[k] = std::sqrt (e0 / n); bright[k] = std::sqrt (e1 / juce::jmax (1.0e-12, e0));
        }
        const bool ampOk = rms[0] > 1.0e-4 && std::abs (rms[1] / rms[0] - 2.0) < 0.2;
        const bool brightOk = bright[2] > bright[0] * 1.3;
        log << "mpe synth engines: additive volume x" << juce::String (rms[1] / juce::jmax (1.0e-9, rms[0]), 2) << " " << (ampOk ? "ok" : "FAIL") << ", brightness " << juce::String (bright[0], 3) << " -> "
            << juce::String (bright[2], 3) << " " << (brightOk ? "ok" : "FAIL") << ((ampOk && brightOk) ? "" : "  FAIL") << "\n";
    }
    {
        // recorded expression: the recorder's points (a glide of +12 semitones, then neutral) play back as pitch on the pattern's own notes
        auto sp = std::make_unique<Song>(); Song& so = *sp;
        ftBase (so, 16, 2);
        Instrument in; in.type = Instrument::Sampler; in.sampleRate = 44100.0; in.rootNote = 60; in.sample.setSize (1, 44100 * 3);
        for (int i = 0; i < 44100 * 3; ++i) in.sample.setSample (0, i, 0.6f * std::sin (juce::MathConstants<float>::twoPi * 220.0f * (float) i / 44100.0f));
        so.instruments[0] = std::move (in);
        so.patterns[0].at (0, 0) = { 60, 0, kNone, 0, 0 };
        auto& p = so.patterns[0];
        putLanePoint (p, 0, kMpeLaneBend, 1.0f, 0.5f, 0.5f);                  // neutral on an empty lane: no lane yet
        const bool noLane = p.lanes.empty();
        for (int i = 0; i <= 40; ++i) putLanePoint (p, 0, kMpeLaneBend, 2.0f + 0.05f * (float) i, 0.5f + 12.0f / 96.0f, 0.5f);   // held steady: thinned to one point
        putLanePoint (p, 0, kMpeLaneBend, 8.0f, 0.5f, 0.5f);                  // release: back to neutral
        const auto& pts = p.lanes.empty() ? std::vector<AutoPoint>() : p.lanes[0].points;
        bool sorted = true; for (size_t i = 1; i < pts.size(); ++i) sorted &= pts[i - 1].row <= pts[i].row;
        const bool thin = ! p.lanes.empty() && pts.size() <= 6 && sorted;
        // 240 bpm, 4 rows per beat: one row = 62.5 ms. Rows 3..7 sit at +12 semitones, row 9 on is neutral again
        auto out = ftRender (so, 1.2);
        auto hzAt = [&] (double a, double b) { int zc = 0; for (int i = (int) (a * 44100) + 1; i < (int) (b * 44100); ++i) if ((out[(size_t) i - 1] < 0) != (out[(size_t) i] < 0)) ++zc; return zc / 2.0 / (b - a); };
        const double hzBent = hzAt (0.25, 0.45), hzAfter = hzAt (0.75, 0.95);
        const bool playOk = std::abs (hzBent - 440.0) < 30.0 && std::abs (hzAfter - 220.0) < 20.0;
        // deleting a note removes its MPE envelopes (and nothing else)
        bool delOk = false;
        {
            auto sp2 = std::make_unique<Song>(); Song& s2 = *sp2; ftBase (s2, 16, 1);
            auto& q = s2.patterns[0];
            q.at (0, 0) = { 60, 0, kNone, 0, 0 }; q.at (8, 0) = { 62, 0, kNone, 0, 0 };
            for (int i = 0; i < 3; ++i) { putLanePoint (q, 0, mpeLaneParam (0, 0), 1.0f + (float) i, 0.7f, 0.5f); putLanePoint (q, 0, mpeLaneParam (0, 0), 9.0f + (float) i, 0.3f, 0.5f); }
            q.lanes.push_back ({ 0, 0, { { 0.0f, 0.5f }, { 4.0f, 0.9f } } });   // a volume envelope
            q.at (0, 0) = Cell {};
            pruneMpeLanes (s2, q);
            bool early = false, late = false, vol = false;
            for (auto& l : q.lanes)
            {
                if (l.param == mpeLaneParam (0, 0)) for (auto& pt : l.points) { early |= pt.row >= 1.0f && pt.row < 8.0f && pt.value > 0.6f; late |= pt.row >= 9.0f && pt.value < 0.4f; }
                if (l.param == 0) vol = l.points.size() == 2;
            }
            q.at (8, 0) = Cell {};
            pruneMpeLanes (s2, q);
            bool gone = true; for (auto& l : q.lanes) gone &= ! isMpeLane (l.param);
            delOk = ! early && late && vol && gone;
        }
        log << "mpe delete: envelope of a deleted note removed, the next note's and the volume envelope kept " << (delOk ? "ok" : "FAIL") << (delOk ? "" : "  FAIL") << "\n";
        log << "mpe recording: neutral writes no lane " << (noLane ? "ok" : "FAIL") << ", steady value thinned to " << (int) pts.size() << " points " << (thin ? "ok" : "FAIL")
            << ", playback " << juce::String (hzBent, 0) << " Hz while bent, " << juce::String (hzAfter, 0) << " Hz after " << (playOk ? "ok" : "FAIL")
            << ((noLane && thin && playOk) ? "" : "  FAIL") << "\n";
    }
}

// A stand-in plug-in instrument for the tests: a steady sine from the first note-on on (no editor).
struct FtFakeSynth : public juce::AudioPluginInstance
{
    FtFakeSynth() : juce::AudioPluginInstance (BusesProperties().withOutput ("Out", juce::AudioChannelSet::stereo(), true)) {}
    const juce::String getName() const override { return "FakeSynth"; }
    void fillInPluginDescription (juce::PluginDescription& d) const override { d.name = "FakeSynth"; d.pluginFormatName = "Test"; d.fileOrIdentifier = "fake"; }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override
    {
        for (const auto meta : m) if (meta.getMessage().isNoteOn()) on = true;
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float v = on ? 0.4f * std::sin (ph) : 0.0f;
            ph += 0.06f;
            for (int c = 0; c < b.getNumChannels(); ++c) b.setSample (c, i, v);
        }
    }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
    bool on = false; float ph = 0.0f;
};

// The Track bar above a plug-in instrument's window (0.3.131): where the audio of the plug-in goes. The engine puts it in the chosen lane (so that lane's mute
// silences it), straight on the master bus, or (Auto, as before) in the lane of the track that played it; the choice is saved with the song and moves along
// with its track when a note column is added or removed; the bar lists the tracks, shows the choice and reports a pick.
static void ftPluginTrackBarTest (juce::String& log)
{
    juce::StringArray bad;
    // -- the sound: track 0 plays the plug-in (instrument 1); the lane that gets it decides whether the mute of a track silences it
    auto rmsFor = [] (int outTrack, bool mute0, bool mute1)
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        ftBase (s, 16, 1);
        Instrument pi; pi.type = Instrument::Plugin; pi.name = "Fake"; pi.outTrack = outTrack;
        s.instruments.push_back (pi);
        auto& c = s.patterns[0].at (0, 0); c.note = 60; c.inst = 1;
        s.tracks[0].mute = mute0; s.tracks[1].mute = mute1;
        bool put = false;
        const auto x = ftRender (s, 0.9, [&put] (Engine& e, double) { if (! put) { put = true; e.setInstrumentPlugin (1, std::make_unique<FtFakeSynth>()); } });
        return ftRms (x, 0.3, 0.8);
    };
    const float autoOn = rmsFor (kOutAuto, false, false), autoMuted = rmsFor (kOutAuto, true, false), own0Muted = rmsFor (0, true, false);
    const float to1 = rmsFor (1, true, false), to1Muted = rmsFor (1, false, true), toMaster = rmsFor (kOutMaster, true, true);
    if (autoOn < 0.01f) bad.add ("Auto: nothing to hear (" + juce::String (autoOn, 4) + ")");
    if (autoMuted > 0.0005f) bad.add ("Auto: the track that plays it is muted but it sounds");
    if (own0Muted > 0.0005f) bad.add ("track 0 chosen and muted: it sounds");
    if (to1 < 0.01f) bad.add ("track 1 chosen: the mute of track 0 silences it (" + juce::String (to1, 4) + ")");
    if (to1Muted > 0.0005f) bad.add ("track 1 chosen and muted: it sounds");
    if (toMaster < 0.01f) bad.add ("Master: a muted track silences it (" + juce::String (toMaster, 4) + ")");
    if (std::abs (autoOn - to1) > 0.002f) bad.add ("the lane of track 1 and of track 0 sound different (" + juce::String (autoOn, 4) + " / " + juce::String (to1, 4) + ")");
    // -- saved with the song: only when it is not Auto; a wild value is clamped
    {
        Instrument a; a.type = Instrument::Plugin; a.outTrack = 5;
        Instrument m = a; m.outTrack = kOutMaster;
        Instrument d = a; d.outTrack = kOutAuto;
        const auto va = Song::instrumentToVar (a, false), vd = Song::instrumentToVar (d, false);
        if (Song::instrumentFromVar (va).outTrack != 5 || Song::instrumentFromVar (Song::instrumentToVar (m, false)).outTrack != kOutMaster || Song::instrumentFromVar (vd).outTrack != kOutAuto)
            bad.add ("save / load of the track choice");
        if (vd.hasProperty ("outTrack")) bad.add ("Auto is written to the song");
        juce::var wild = va; wild.getDynamicObject()->setProperty ("outTrack", 99999);
        if (Song::instrumentFromVar (wild).outTrack != kMaxTracks - 1) bad.add ("a wild value is not clamped");
    }
    // -- it moves along with its track
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        ftBase (s, 16, 1);
        Instrument a; a.type = Instrument::Plugin; a.outTrack = 2;
        Instrument b = a; b.outTrack = 0;
        Instrument c = a; c.outTrack = kOutMaster;
        s.instruments.push_back (a); s.instruments.push_back (b); s.instruments.push_back (c);
        const bool added = s.insertColumn (0);   // a note column after track 0: the later tracks move up by one
        const int afterAdd[3] { s.instruments[1].outTrack, s.instruments[2].outTrack, s.instruments[3].outTrack };
        const bool removed = s.removeColumn (0);
        const int afterRemove[3] { s.instruments[1].outTrack, s.instruments[2].outTrack, s.instruments[3].outTrack };
        if (! added || ! removed || afterAdd[0] != 3 || afterAdd[1] != 0 || afterAdd[2] != kOutMaster || afterRemove[0] != 2 || afterRemove[1] != 0 || afterRemove[2] != kOutMaster)
            bad.add ("the lane does not move with its track (" + juce::String (afterAdd[0]) + " " + juce::String (afterAdd[1]) + " " + juce::String (afterAdd[2]) + " / "
                     + juce::String (afterRemove[0]) + " " + juce::String (afterRemove[1]) + " " + juce::String (afterRemove[2]) + ")");
    }
    // -- the bar: the items, the shown choice, a pick, a track that is gone, a rebuild when the song has more tracks
    {
        int stored = kOutAuto, sets = 0, lastSet = 99;
        std::vector<std::pair<int, juce::String>> tr { { 0, "Track 00" }, { 1, "Track 01  -  Bass" }, { 3, "Track 03" } };
        PluginTrackBarSpec spec;
        spec.tracks = [&tr] { return tr; };
        spec.get = [&stored] { return stored; };
        spec.set = [&] (int v) { stored = v; ++sets; lastSet = v; };
        PluginTrackBar bar (spec);
        if (bar.getNumChoices() != 5 || bar.getSelectedChoice() != kOutAuto) bad.add ("bar: items / Auto shown (" + juce::String (bar.getNumChoices()) + ")");
        if (! bar.choose (3) || stored != 3 || lastSet != 3 || bar.getSelectedChoice() != 3) bad.add ("bar: pick track 3");
        if (! bar.choose (kOutMaster) || stored != kOutMaster) bad.add ("bar: pick Master");
        if (! bar.choose (kOutAuto) || stored != kOutAuto) bad.add ("bar: pick Auto");
        if (bar.choose (2)) bad.add ("bar: a track that is not in the list can be picked");
        const int before = sets;
        stored = 7; bar.rebuild();   // a track that is not in the song (any more): shown, kept
        if (bar.getNumChoices() != 6 || bar.getSelectedChoice() != 7 || sets != before) bad.add ("bar: a track that is gone");
        stored = 1; tr.push_back ({ 4, "Track 04" }); bar.rebuild();
        if (bar.getNumChoices() != 6 || bar.getSelectedChoice() != 1) bad.add ("bar: rebuild with another track");
        // the frame: the bar on top, the editor below it, both follow the size of the window and the window follows the editor
        FtFakeSynth fake;
        auto* gen = new juce::GenericAudioProcessorEditor (fake);
        PluginFrame frame (gen, spec);
        const int h0 = gen->getHeight();
        if (frame.getHeight() != h0 + PluginTrackBar::kHeight) bad.add ("frame: height " + juce::String (frame.getHeight()) + " for an editor of " + juce::String (h0));
        frame.setSize (520, 420);
        if (gen->getBounds() != juce::Rectangle<int> (0, PluginTrackBar::kHeight, 520, 420 - PluginTrackBar::kHeight) || frame.getBar().getBounds() != juce::Rectangle<int> (0, 0, 520, PluginTrackBar::kHeight))
            bad.add ("frame: layout after a resize");
        gen->setSize (400, 200);   // (the plug-in asks for another size)
        if (frame.getWidth() != 400 || frame.getHeight() != 200 + PluginTrackBar::kHeight || gen->getY() != PluginTrackBar::kHeight)
            bad.add ("frame: does not follow the editor (" + juce::String (frame.getWidth()) + "x" + juce::String (frame.getHeight()) + ")");
    }
    log << "plug-in track bar: Auto " << juce::String (autoOn, 3) << " (muted " << juce::String (autoMuted, 3) << "), track 1 " << juce::String (to1, 3) << " while track 0 is muted, Master " << juce::String (toMaster, 3)
        << " while both are muted, saved with the song, moves with its track, bar items / pick / frame layout" << (bad.isEmpty() ? "" : "  FAIL: " + bad.joinIntoString (" | ")) << "\n";
}

// The Track bar for samples, built-in synths and effects (0.3.132). Samples and synths play into the lane the bar says (Auto: the track that plays the note; a track; Master:
// straight to the master bus, also through the effects of the synth), saved with the song for every kind of instrument; the sample / synth window has the bar above the editor;
// an effect moves to the first free slot of another chain with its settings, automation and modulation (and the instance of a plug-in effect), the effect editor follows it.
static void ftTrackBarMoreTest (juce::String& log)
{
    juce::StringArray bad;
    // -- the sound: track 0 plays instrument 0; the lane that gets it decides whether the mute of a track silences it
    auto rmsFor = [] (const Instrument& base, int outTrack, bool mute0, bool mute1)
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        ftBase (s, 16, 1);
        s.instruments[0] = base; s.instruments[0].outTrack = outTrack;
        auto& c = s.patterns[0].at (0, 0); c.note = 60; c.inst = 0;
        s.tracks[0].mute = mute0; s.tracks[1].mute = mute1;
        return ftRms (ftRender (s, 0.9), 0.3, 0.8);
    };
    Instrument synth; synth.type = Instrument::Synth; synth.engine = 0; synth.attack = 0.001f; synth.sustain = 1.0f; synth.decay = 0.2f; synth.release = 0.05f; synth.gain = 0.6f;
    Instrument synthFx = synth;   // (a synth with a reverb inside: its voices go through the chain of the lane, or of the master bus)
    synthFx.fxType[0] = 3; synthFx.fxBypass[0] = 0;
    for (int k = 0; k < kMaxFxParams; ++k) synthFx.fxP[0][k] = k < effectDef (3).numParams ? effectDef (3).params[k].def : 0.0f;
    const struct { const char* name; Instrument in; } kinds[] = { { "sampler", ftTone() }, { "synth", synth }, { "synth with effects", synthFx } };
    juce::String heard;
    for (const auto& k : kinds)
    {
        const float on = rmsFor (k.in, kOutAuto, false, false), muted = rmsFor (k.in, kOutAuto, true, false), own0 = rmsFor (k.in, 0, true, false);
        const float to1 = rmsFor (k.in, 1, true, false), to1Muted = rmsFor (k.in, 1, false, true), master = rmsFor (k.in, kOutMaster, true, true);
        const juce::String n = juce::String (k.name) + ": ";
        if (on < 0.01f) bad.add (n + "Auto: nothing to hear (" + juce::String (on, 4) + ")");
        if (muted > 0.0005f) bad.add (n + "Auto: the track that plays it is muted but it sounds");
        if (own0 > 0.0005f) bad.add (n + "track 0 chosen and muted: it sounds");
        if (to1 < 0.01f) bad.add (n + "track 1 chosen: the mute of track 0 silences it (" + juce::String (to1, 4) + ")");
        if (to1Muted > 0.0005f) bad.add (n + "track 1 chosen and muted: it sounds");
        if (master < 0.01f) bad.add (n + "Master: a muted track silences it (" + juce::String (master, 4) + ")");
        if (std::abs (on - to1) > 0.05f * on + 0.002f) bad.add (n + "the lane of track 1 and of track 0 sound different (" + juce::String (on, 4) + " / " + juce::String (to1, 4) + ")");
        heard << k.name << " " << juce::String (on, 3) << "/" << juce::String (to1, 3) << "/" << juce::String (master, 3) << " ";
    }
    // -- saved with the song for every kind of instrument (only when it is not Auto)
    for (auto type : { Instrument::Sampler, Instrument::Synth })
    {
        Instrument a; a.type = type; a.outTrack = 4;
        Instrument m = a; m.outTrack = kOutMaster;
        Instrument d = a; d.outTrack = kOutAuto;
        if (Song::instrumentFromVar (Song::instrumentToVar (a, false)).outTrack != 4 || Song::instrumentFromVar (Song::instrumentToVar (m, false)).outTrack != kOutMaster
            || Song::instrumentFromVar (Song::instrumentToVar (d, false)).outTrack != kOutAuto || Song::instrumentToVar (d, false).hasProperty ("outTrack"))
            bad.add ("save / load of the track choice (" + juce::String (type == Instrument::Sampler ? "sampler" : "synth") + ")");
    }
    // -- the sample / synth window: the bar above the editor, the editor below it, and the editor goes back to its owner with the window
    {
        int shown = 0, stored[2] { kOutAuto, 3 };
        PluginTrackBarSpec spec;
        spec.tracks = [] { return std::vector<std::pair<int, juce::String>> { { 0, "Track 00" }, { 1, "Track 01" }, { 3, "Track 03" } }; };
        spec.get = [&] { return stored[shown]; };
        spec.set = [&] (int v) { stored[shown] = v; };
        juce::Component content, around; content.setSize (300, 200); around.setBounds (100, 100, 1000, 700);
        {
            InstrumentWindow iw (content, nullptr, nullptr, spec);
            iw.setKind (0);
            iw.showAt (around);
            iw.setBounds (iw.getBounds().withSize (900, 520));
            auto* bar = iw.getTrackBar();
            const int ch = iw.getContentComponent() != nullptr ? iw.getContentComponent()->getHeight() : 0;
            if (bar == nullptr) bad.add ("window: no bar");
            else
            {
                if (bar->getHeight() != PluginTrackBar::kHeight || content.getY() != PluginTrackBar::kHeight || content.getHeight() != ch - PluginTrackBar::kHeight || content.getWidth() != iw.getContentComponent()->getWidth())
                    bad.add ("window: bar and editor layout (" + juce::String (content.getY()) + ", " + juce::String (content.getHeight()) + " of " + juce::String (ch) + ")");
                if (bar->getSelectedChoice() != kOutAuto) bad.add ("window: Auto shown");
                bar->choose (3);
                if (stored[0] != 3) bad.add ("window: pick track 3");
                shown = 1; bar->rebuild();   // (another instrument is selected: the box shows its choice)
                if (bar->getSelectedChoice() != 3) bad.add ("window: the choice of the instrument that is shown");
                bar->choose (kOutMaster);
                if (stored[1] != kOutMaster || stored[0] != 3) bad.add ("window: a pick changed the wrong instrument");
            }
            iw.setFullScreen (true);
            if (bar != nullptr && content.getHeight() < 300) bad.add ("window: full screen layout");
            iw.closeButtonPressed();
        }
        if (content.getParentComponent() != nullptr) bad.add ("window: the editor is still in the window that is gone");
        InstrumentWindow plain (content, nullptr, nullptr);   // (without a bar: as before, the editor is the content)
        if (plain.getTrackBar() != nullptr || plain.getContentComponent() != &content) bad.add ("window: without a bar the editor is not the content");
    }
    // -- an effect moves to the first free slot of the chain of another track, with its settings, automation and modulation
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        ftBase (s, 16, 1);
        resetSlot (s.tracks[0].fx[2], 1); s.tracks[0].fx[2].p[1] = 1234.0f; s.tracks[0].fx[2].bypass = true;
        resetSlot (s.tracks[0].fx[3], kPluginFx); s.tracks[0].fx[3].plugin.name = "Fake"; s.tracks[0].fx[3].plugin.desc = "<x/>";
        auto lane = [] (int track, int param) { AutoLane l; l.track = track; l.param = param; l.points.push_back ({ 0.0f, 0.5f, 0.0f }); return l; };
        s.patterns[0].lanes = { lane (0, fxParamId (2, 1)), lane (0, pluginParamId (3, 7)), lane (0, 0), lane (1, fxParamId (2, 1)), lane (1, fxParamId (0, 2)) };   // (the last one is left behind on the free slot it lands on)
        ModRoute m; m.dstTrack = 0; m.param = fxParamId (2, 0); s.mods.push_back (m);
        const int ns = s.moveEffect (0, 2, 1);
        const auto& L = s.patterns[0].lanes;
        if (ns != 0 || s.tracks[1].fx[0].type != 1 || s.tracks[1].fx[0].p[1] != 1234.0f || ! s.tracks[1].fx[0].bypass || s.tracks[0].fx[2].type != 0) bad.add ("effect: settings do not move (slot " + juce::String (ns) + ")");
        if (L.size() != 4 || L[0].track != 1 || L[0].param != fxParamId (0, 1) || L[1].track != 0 || L[1].param != pluginParamId (3, 7) || L[2].param != 0 || L[3].track != 1 || L[3].param != fxParamId (2, 1))
            bad.add ("effect: automation lanes (" + juce::String ((int) L.size()) + ")");
        if (s.mods[0].dstTrack != 1 || s.mods[0].param != fxParamId (0, 0)) bad.add ("effect: modulation route");
        const int nm = s.moveEffect (0, 3, -1);   // a plug-in effect to the master bus
        if (nm != 0 || s.masterFx[0].type != kPluginFx || s.masterFx[0].plugin.name != "Fake" || s.tracks[0].fx[3].type != 0 || L[1].track != -1 || L[1].param != pluginParamId (0, 7))
            bad.add ("effect: plug-in effect to the master bus");
        // not possible: a full chain, the chain it is in, an empty slot, a track that is not there, a slot that is not there
        for (int k = 0; k < kNumFxSlots; ++k) resetSlot (s.tracks[2].fx[k], 1);
        const int full = s.moveEffect (1, 0, 2), same = s.moveEffect (1, 0, 1), empty = s.moveEffect (0, 5, 1), gone = s.moveEffect (1, 0, 99), noSlot = s.moveEffect (1, 9, 0);
        if (full != -1 || same != -1 || empty != -1 || gone != -1 || noSlot != -1 || s.tracks[1].fx[0].type != 1) bad.add ("effect: a move that cannot be done changed something");
        // a rack effect to a track; an extra note column has no chain: the chain of its track
        resetSlot (s.racks[0].fx[1], 3);
        const int fromRack = s.moveEffect (rackAddr (0), 1, 4);
        if (fromRack != 0 || s.tracks[4].fx[0].type != 3 || s.racks[0].fx[1].type != 0) bad.add ("effect: from a rack to a track");
        auto sp2 = std::make_unique<Song>(); Song& j = *sp2;
        ftBase (j, 16, 1);
        j.insertColumn (0);   // track 1 is now an extra column of track 0
        resetSlot (j.tracks[2].fx[0], 1);
        const int toJoined = j.moveEffect (2, 0, 1);
        if (toJoined != 0 || j.tracks[0].fx[0].type != 1 || j.tracks[1].fx[0].type != 0) bad.add ("effect: to an extra note column");
    }
    // -- the instance of a plug-in effect goes along, and the engine runs it in the new chain (the stand-in plug-in is silent as an effect: the lane it sits in is silent)
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        ftBase (s, 16, 1);
        s.instruments[0] = ftTone();
        auto& c = s.patterns[0].at (0, 0); c.note = 60; c.inst = 0;
        resetSlot (s.masterFx[0], kPluginFx); s.masterFx[0].plugin.name = "Fake";
        bool moved = false; int ns = -2;
        const auto x = ftRender (s, 0.9, [&] (Engine& e, double t)
        {
            if (t < 0.01) e.setFxPlugin (-1, 0, std::make_unique<FtFakeSynth>());
            if (! moved && t > 0.4) { moved = true; const juce::ScopedLock sl (s.lock); ns = s.moveEffect (-1, 0, 1); if (ns >= 0) e.moveFxPlugin (-1, 0, 1, ns); }
        });
        const float before = ftRms (x, 0.1, 0.35), after = ftRms (x, 0.55, 0.85);   // track 1 has nothing to play: the master chain was the silent one, and the sound comes back
        if (ns != 0 || before > 0.0005f || after < 0.01f) bad.add ("effect: the plug-in effect does not move in the engine (slot " + juce::String (ns) + ", " + juce::String (before, 4) + " -> " + juce::String (after, 4) + ")");
        auto eh = std::make_unique<Engine> (s);   // (on the heap: an engine is big)
        eh->prepareToPlay (512, 44100.0);
        auto fake = std::make_unique<FtFakeSynth>(); auto* raw = fake.get();
        eh->setFxPlugin (3, 2, std::move (fake));
        eh->moveFxPlugin (3, 2, -1, 5);
        if (eh->getFxPlugin (-1, 5) != raw || eh->getFxPlugin (3, 2) != nullptr) bad.add ("effect: the instance did not move");
    }
    // -- the bar of an effect (no Auto), and the editor of a built-in effect: it shows the chain, a pick moves the effect and the editor follows it
    {
        int where = 0; std::vector<std::pair<int, juce::String>> tr { { 0, "Track 00" }, { 1, "Track 01" }, { 3, "Track 03" } };
        PluginTrackBarSpec spec; spec.effect = true; spec.tracks = [&tr] { return tr; }; spec.get = [&where] { return where; }; spec.set = [&where] (int v) { where = v; };
        PluginTrackBar bar (spec);
        if (bar.getNumChoices() != 4 || bar.getSelectedChoice() != 0) bad.add ("effect bar: items (" + juce::String (bar.getNumChoices()) + ")");
        bar.choose (kOutMaster);
        if (where != kOutMaster || bar.getSelectedChoice() != kOutMaster) bad.add ("effect bar: pick Master");

        auto sp = std::make_unique<Song>(); Song& s = *sp;
        ftBase (s, 16, 1);
        resetSlot (s.tracks[0].fx[2], 3);
        resetSlot (s.tracks[5].fx[0], 1); resetSlot (s.tracks[6].fx[0], 1);
        const auto keep = fxMoveHook();
        fxMoveHook() = [&s] (int t, int sl, int to) { const juce::ScopedLock lk (s.lock); return s.moveEffect (t, sl, to); };
        {
            EffectEditor ed (s, 0, 2, [] (int, int) {});
            auto* b = ed.getTrackBar();
            if (b == nullptr) bad.add ("effect editor: no bar");
            else
            {
                if (b->getNumChoices() != 1 + s.numLeaders() || b->getSelectedChoice() != 0) bad.add ("effect editor: items / the chain it is in");
                b->choose (3);
                if (ed.getTrack() != 3 || ed.getSlot() != 0 || s.tracks[3].fx[0].type != 3 || s.tracks[0].fx[2].type != 0 || b->getSelectedChoice() != 3) bad.add ("effect editor: does not follow the effect to track 3");
                b->choose (kOutMaster);
                if (ed.getTrack() != -1 || ed.getSlot() != 0 || s.masterFx[0].type != 3 || b->getSelectedChoice() != kOutMaster) bad.add ("effect editor: does not follow the effect to the master bus");
                for (int k = 0; k < kNumFxSlots; ++k) resetSlot (s.tracks[7].fx[k], 1);
                b->choose (7);   // (that chain is full: the effect stays, the box shows where it is)
                if (ed.getTrack() != -1 || s.masterFx[0].type != 3 || b->getSelectedChoice() != kOutMaster) bad.add ("effect editor: a full chain moved the effect");
            }
            EffectEditor rackEd (s, rackAddr (0), 0, [] (int, int) {});
            if (rackEd.getTrackBar() != nullptr) bad.add ("effect editor: the effect of a rack has a bar");
        }
        fxMoveHook() = nullptr;
        { EffectEditor noHook (s, 5, 0, [] (int, int) {}); if (noHook.getTrackBar() != nullptr) bad.add ("effect editor: a bar without a way to move"); }
        fxMoveHook() = keep;
    }
    log << "track bar for samples / synths / effects (rms Auto/track 1/Master): " << heard << "; saved for every kind, sample / synth window with the bar, effect moves (settings, automation, modulation, plug-in instance), effect editor follows it"
        << (bad.isEmpty() ? "" : "  FAIL: " + bad.joinIntoString (" | ")) << "\n";
}

// Fix rhythm (0.3.147): finds the grid of a melody, a steady error, snaps starts and lengths, one undo step
static void ftRhythmTest (juce::String& log)
{
    juce::StringArray bad;
    auto note = [] (int n) { Cell c; c.note = n; c.inst = 0; return c; };
    auto off = [] { Cell c; c.note = kNoteOff; return c; };
    auto fresh = [&] (const std::vector<std::pair<int,int>>& notes /* row, pitch */, const std::vector<int>& offs) {
        auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 64, 1);
        for (auto& n : notes) s.patterns[0].at (n.first, 0) = note (n.second);
        for (int r : offs) s.patterns[0].at (r, 0) = off();
        return sp;
    };
    auto rowsOf = [] (const Pattern& p) { std::vector<int> v; for (int r = 0; r < p.numRows; ++r) if (p.at (r, 0).note >= 0) v.push_back (r); return v; };
    auto same = [] (const std::vector<int>& a, std::vector<int> b) { return a == b; };
    // 1: a quarter-note melody with one note a row late
    {
        auto sp = fresh ({ { 0, 60 }, { 4, 62 }, { 9, 64 }, { 12, 65 }, { 16, 67 }, { 20, 69 } }, {});
        const auto r = rf::fix (sp->patterns[0], sp->lpb, sp->ticks, 0, 63, 0, 0, 0);
        if (r.grid != 4 || ! same (rowsOf (sp->patterns[0]), { 0, 4, 8, 12, 16, 20 }) || r.moved != 1) bad.add ("quarter notes: grid " + juce::String (r.grid) + " moved " + juce::String (r.moved));
    }
    // 2: eighths with one note between two steps; the one in front of the step that is taken goes to the step before it
    {
        auto sp = fresh ({ { 0, 60 }, { 2, 62 }, { 4, 64 }, { 7, 65 }, { 8, 67 }, { 10, 69 }, { 12, 71 }, { 14, 72 }, { 16, 74 }, { 18, 76 } }, {});
        const auto r = rf::fix (sp->patterns[0], sp->lpb, sp->ticks, 0, 63, 0, 0, 0);
        if (r.grid != 2 || ! same (rowsOf (sp->patterns[0]), { 0, 2, 4, 6, 8, 10, 12, 14, 16, 18 })) bad.add ("eighth notes");
    }
    // 3: a sixteenth-note run is left alone
    {
        auto sp = fresh ({ { 0, 60 }, { 1, 62 }, { 2, 64 }, { 3, 65 }, { 4, 67 }, { 5, 69 }, { 6, 71 }, { 7, 72 }, { 8, 60 }, { 9, 62 }, { 10, 64 }, { 11, 65 } }, {});
        const auto r = rf::fix (sp->patterns[0], sp->lpb, sp->ticks, 0, 63, 0, 0, 0);
        if (r.changed() || r.grid != 1) bad.add ("a sixteenth run must stay as it is (grid " + juce::String (r.grid) + ")");
    }
    // 4: a take that is a row late all through comes back to the beat
    {
        auto sp = fresh ({ { 1, 60 }, { 5, 62 }, { 9, 64 }, { 13, 65 }, { 17, 67 } }, {});
        const auto r = rf::fix (sp->patterns[0], sp->lpb, sp->ticks, 0, 63, 0, 0, 0);
        if (r.grid != 4 || r.shift != 1 || ! same (rowsOf (sp->patterns[0]), { 0, 4, 8, 12, 16 })) bad.add ("a steady late take: shift " + juce::String (r.shift));
    }
    // 5: lengths: stops go to the (half) grid, a staccato note stays short, a legato note stays joined; volume and instrument travel with the note
    {
        auto sp = fresh ({ { 0, 60 }, { 4, 62 }, { 8, 64 }, { 12, 65 } }, { 2, 7, 11 });   // 1st: stop at 2 (staccato), 2nd: stop at 7 (almost 8), 3rd: stop at 11, 4th: no stop
        sp->patterns[0].at (4, 0).vol = 40; sp->patterns[0].at (4, 0).inst = 3;
        const auto r = rf::fix (sp->patterns[0], sp->lpb, sp->ticks, 0, 63, 0, 0, 0);
        auto& p = sp->patterns[0];
        if (p.at (2, 0).note != kNoteOff) bad.add ("the staccato stop must stay at row 2");
        if (p.at (7, 0).note != kNone || p.at (11, 0).note != kNone) bad.add ("odd stops did not move to the grid (" + juce::String (r.resized) + " lengths)");
        if (p.at (4, 0).vol != 40 || p.at (4, 0).inst != 3) bad.add ("volume / instrument must travel with the note");
    }
    // 6: a delay (EDx) goes away; only notes in the selection change; too few notes: nothing
    {
        auto sp = fresh ({ { 0, 60 }, { 4, 62 }, { 9, 64 }, { 12, 65 } }, {});
        const auto r = rf::fix (sp->patterns[0], sp->lpb, sp->ticks, 0, 5, 0, 0, 0);   // rows 0..5: two notes
        if (! same (rowsOf (sp->patterns[0]), { 0, 4, 9, 12 }) || r.notes != 2) bad.add ("only the selection may change");
        auto sp2 = fresh ({ { 3, 60 } }, {});
        if (rf::fix (sp2->patterns[0], sp2->lpb, sp2->ticks, 0, 63, 0, 0, 0).changed()) bad.add ("one note is nothing to fix");
    }
    // 7: the command on the grid: one undo step, the forced grid, and a message
    {
        auto sp = fresh ({ { 0, 60 }, { 4, 62 }, { 9, 64 }, { 12, 65 }, { 16, 67 } }, {});
        auto eh = std::make_unique<Engine> (*sp);
        auto gp = std::make_unique<TrackerGrid> (*sp, *eh);
        juce::String notice; gp->onNotice = [&notice] (const juce::String& t) { notice = t; };
        const auto r = gp->fixRhythm (0);
        auto& p = sp->patterns[0];
        if (! r.changed() || ! same (rowsOf (p), { 0, 4, 8, 12, 16 }) || ! notice.contains ("quarter")) bad.add ("the Fix rhythm command: " + notice);
        gp->undo();
        if (! same (rowsOf (p), { 0, 4, 9, 12, 16 })) bad.add ("undo of Fix rhythm");
        gp->fixRhythm (2);    // forced eighths: 9 -> 8 or 10
        if (rowsOf (p)[2] % 2 != 0) bad.add ("forced eighth grid");
        gp->fixRhythm (0);
        const bool second = gp->canUndoEdit();
        (void) second;
    }
    log << "fix rhythm: grid by itself (quarters, eighths, a sixteenth run left alone), steady late take, lengths and half steps, selection only, command + undo " << (bad.isEmpty() ? "ok" : "FAIL: " + bad.joinIntoString ("; ")) << "\n";
}

// The cached pattern rows at a display scale that is not whole (0.3.219): at 125 % a 14-pixel row is 17.5 pixels; the last pixel row must be
// the pattern background and not left-over memory (it showed as a thin line under every row of the first pattern).
static void ftRowScaleTest (juce::String& log)
{
    juce::StringArray bad;
    auto sp = std::make_unique<Song>(); sp->initEmpty();
    auto eh = std::make_unique<Engine> (*sp);
    auto gp = std::make_unique<TrackerGrid> (*sp, *eh);
    gp->setSize (900, 400);
    const auto th = themeByName ("Lumen Blue");
    for (float sc : { 1.0f, 1.25f, 1.5f, 1.75f })
    {
        // twice: the second image reuses memory the first one left
        for (int pass = 0; pass < 2; ++pass)
        {
            const auto img = gp->testRowImage (th, 0, 1, 14, sc);
            if (! img.isValid() || img.getHeight() != (int) std::lround (14 * sc)) { bad.add ("size at " + juce::String (sc)); break; }
            const int y = img.getHeight() - 1;
            int off = 0;
            for (int x = 0; x < img.getWidth(); x += 7)
                if (img.getPixelAt (x, y).getAlpha() != 255) ++off;
            if (off > 0) { bad.add (juce::String (off) + " see-through pixels in the last row at " + juce::String (sc)); break; }
        }
    }
    log << "row images at 100/125/150/175 %: " << (bad.isEmpty() ? "ok" : "FAIL " + bad.joinIntoString ("; ")) << "\n";
}

// The beat generator keeps its feel from bar to bar and two fills in a row differ (until 0.3.221 part of the melody builder suite, --test-melody; the melody builder was removed in 0.3.222)
static void ftBeatFeelTest (juce::String& log)
{
    juce::StringArray bad;
    // beat generator: the feel repeats from bar to bar, and two fills in a row are not the same
    {
        const std::array<int, kBeatVoices> lanes { 0, 1, 2, 3, 4, 5 }, ins { 0, 1, 2, 3, 4, 5 };
        Pattern bpat; bpat.resize (128);
        BeatParams bp; bp.style = 4; bp.voices = 6; bp.seed = 5; bp.swing = 0.0f; bp.humanize = 0.8f; bp.variety = 0.0f; bp.fills = 1.0f; bp.breaks = 0.0f; bp.rolls = 0.0f;
        generateBeat (bpat, lanes, ins, 4, 6, bp);
        bool same = true; int late = 0;
        for (int r = 0; r < 12; ++r)
            for (int t = 0; t < 4; ++t)
            {
                const auto& a = bpat.at (r, t); const auto& b = bpat.at (r + 16, t);
                same &= (a.note >= 0) == (b.note >= 0) && a.fxVal == b.fxVal;
                if (a.note >= 0 && fxc::hasDelay (a)) ++late;
            }
        if (! (same && late > 0)) bad.add ("bars 1 and 2 differ (" + juce::String (late) + " late hits)");
        juce::String f1, f2;
        for (int r = 56; r < 64; ++r) for (int t = 0; t < 2; ++t) f1 << (bpat.at (r, t).note >= 0 ? "x" : ".");
        for (int r = 120; r < 128; ++r) for (int t = 0; t < 2; ++t) f2 << (bpat.at (r, t).note >= 0 ? "x" : ".");
        if (! (f1 != f2 && f1.containsChar ('x') && f2.containsChar ('x'))) bad.add ("the fills of bar 4 and 8: " + f1 + " / " + f2);
    }
    log << "beat generator feel: bars 1 and 2 the same hits and timing, the fills of bar 4 and 8 differ " << (bad.isEmpty() ? "ok" : "FAIL: " + bad.joinIntoString ("; ")) << "\n";
}

// 0.3.221: the groove pool and the CPU meter. The live groove moves a note later and makes it softer, a groove taken from a pattern reads the delays,
// Bake writes the groove into the pattern, the engine measures what a track costs and the performance window offers a freeze and lists dropouts.
static void ftGrooveCpuTest (juce::String& log)
{
    juce::StringArray bad;
    auto songHeap = std::make_unique<Song>(); Song& s = *songHeap;
    ftBase (s, 16, 1);
    s.bpm = 125.0f;                                 // 120 ms a row: 5292 samples
    for (int r : { 0, 1, 4, 5 }) { auto& c = s.patterns[0].at (r, 0); c.note = 60; c.inst = 0; }
    const auto all = groove::builtIns();
    if (all.size() < 8) bad.add ("built-in grooves");
    s.grooves = { all[4] };                         // swing 66 %
    s.grooveSel = 0; s.grooveAmount = 1.0f; s.grooveTiming = 1.0f; s.grooveAccent = 1.0f; s.grooveLive = true;
    {
        double l = 0; float m = 1;
        if (groove::liveAt (s, 0, 1, l, m)) bad.add ("live groove on a track that has it off");
        s.tracks[0].grooveOn = true;
        if (! groove::liveAt (s, 0, 1, l, m) || std::abs (l - 1.0 / 3.0) > 0.01 || std::abs (m - 0.5f) > 0.01f) bad.add ("liveAt row 1: " + juce::String (l, 3) + " / " + juce::String (m, 2));
        if (! groove::liveAt (s, 0, 0, l, m) || l != 0.0 || m != 1.0f) bad.add ("liveAt row 0");
    }
    // the engine: where the clicks of rows 0 and 1 start, and how loud they are
    auto onsets = [&] (bool on, std::vector<int>& at, std::vector<float>& peak)
    {
        s.tracks[0].grooveOn = on;
        const auto out = ftRender (s, 0.4);
        at.clear(); peak.clear();
        for (int row = 0; row < 2; ++row)
        {
            const int from = row * 5292, to = juce::jmin ((int) out.size(), from + 5000);
            int first = -1; float pk = 0.0f;
            for (int i = from; i < to; ++i) { const float a = std::abs (out[(size_t) i]); if (a > 0.02f && first < 0) first = i; pk = juce::jmax (pk, a); }
            at.push_back (first); peak.push_back (pk);
        }
    };
    std::vector<int> a0, a1; std::vector<float> p0, p1;
    onsets (false, a0, p0);
    onsets (true, a1, p1);
    const int moved = a1[1] - a0[1];
    if (a0[1] < 0 || a1[1] < 0 || std::abs (moved - 1764) > 40) bad.add ("row 1 moved " + juce::String (moved) + " samples (1764 expected)");
    if (std::abs (a1[0] - a0[0]) > 4) bad.add ("row 0 moved");
    const float ratio = p0[1] > 0 ? p1[1] / p0[1] : 0.0f;
    if (std::abs (ratio - 0.5f) > 0.08f) bad.add ("accent: row 1 at " + juce::String (ratio, 2) + " of its volume");
    // a groove from a pattern: ED2 (2 of 6 ticks = a third of a row) on the odd rows, lpb 4
    {
        Pattern p (16);
        for (int r = 0; r < 16; ++r) { auto& c = p.at (r, 0); c.note = 60; c.inst = 0; if (r % 2 == 1) fxc::setDelay (c, 2); }
        GrooveDef gd; juce::String why;
        if (! groove::fromPattern (p, 4, 6, 0, 15, 0, 0, gd, why) || gd.steps() != 16 || std::abs (gd.shift[1] - 1.0f / 3.0f) > 0.01f || std::abs (gd.shift[2]) > 0.01f)
            bad.add ("from a pattern: " + why + " " + (gd.steps() > 1 ? juce::String (gd.shift[1], 3) : juce::String()));
    }
    // Bake: the swing written as delays, the accents as volumes
    {
        s.tracks[0].grooveOn = true;
        Pattern p = s.patterns[0];
        const auto res = groove::bake (p, s, s.grooves[0]);
        int d = 0;
        const bool ok1 = fxc::delayOf (p.at (1, 0), d) && d == 2 && p.at (1, 0).vol >= 0 && p.at (1, 0).vol < 128;
        int d0 = 0;
        const bool ok0 = ! fxc::delayOf (p.at (0, 0), d0) || d0 == 0;
        if (! ok1 || ! ok0 || res.moved != 2) bad.add ("bake: row 1 ED" + juce::String (d) + " vol " + juce::String (p.at (1, 0).vol) + ", " + juce::String (res.moved) + " moved");
    }
    // the CPU of a track: measured while the song plays
    {
        s.tracks[0].grooveOn = false;
        float seen = 0.0f;
        ftRender (s, 0.5, [&] (Engine& e, double t) { if (t > 0.2) seen = juce::jmax (seen, e.trackCpu (0)); });
        if (seen <= 0.0f) bad.add ("no CPU measured for the playing track");
    }
    // the performance window: a heavy track that stayed the same is offered; a dropout is listed
    {
        auto eh = std::make_unique<Engine> (s);
        eh->testCpu (0, 0.2f);
        CpuPanel cp (s, *eh);
        cp.stableSeconds = [] (int) { return 100.0; };
        cp.refresh();
        if (! cp.offered().empty()) bad.add ("a freeze offered for a track that just changed");
        cp.stableSeconds = [] (int) { return 900.0; };
        cp.refresh();
        if (cp.offered().size() != 1 || cp.offered()[0] != 0) bad.add ("no freeze offered for the heavy track");
        if (cp.testDrops() != 0) bad.add ("dropouts before any");
        eh->testDropout (1005);
        cp.refresh();
        if (cp.testDrops() != 1) bad.add ("the dropout is not listed");
    }
    log << "groove pool + CPU: live swing (row 1 " << moved << " samples later, " << juce::String (ratio, 2) << " volume), from a pattern, bake, track CPU, freeze offer, dropouts "
        << (bad.isEmpty() ? "ok" : "FAIL: " + bad.joinIntoString ("; ")) << "\n";
}

// The metronome: the live output (MetronomeSource) adds a click on every beat, an Engine rendering on its own (export / bounce) never has one.
static void ftMetronomeTest (juce::String& log)
{
    auto songHeap = std::make_unique<Song>(); Song& s = *songHeap;
    ftBase (s, 16, 1);
    s.bpm = 120.0f;                       // 125 ms per row, a beat every 0.5 s: 2 s of song, beats at 0, 0.5, 1.0 and 1.5 s (the first one is the accent)
    auto renderLive = [&] (bool metroOn, bool throughLive, int notes)
    {
        s.patterns[0] = Pattern (16);
        if (notes) for (int r : { 1, 6, 9, 13 }) { auto& c = s.patterns[0].at (r, 0); c.note = 60; c.inst = 0; }
        auto eh = std::make_unique<Engine> (s);
        MetronomeSource live (*eh);
        live.on = metroOn; live.volume = 0.3f;
        eh->prepareToPlay (512, 44100.0);
        eh->endOnWrap = true; eh->loopPattern = false;
        eh->play (0, 0);
        std::vector<float> out;
        juce::AudioBuffer<float> buf (2, 512);
        for (int b = 0; b < 180; ++b)       // 2.09 s
        {
            buf.clear();
            juce::AudioSourceChannelInfo info (&buf, 0, 512);
            if (throughLive) live.getNextAudioBlock (info); else eh->getNextAudioBlock (info);
            for (int i = 0; i < 512; ++i) out.push_back (0.5f * (buf.getSample (0, i) + buf.getSample (1, i)));
        }
        return out;
    };
    auto peakIn = [] (const std::vector<float>& v, double a, double b) { float p = 0.0f; for (size_t i = (size_t) (a * 44100.0); i < juce::jmin (v.size(), (size_t) (b * 44100.0)); ++i) p = juce::jmax (p, std::abs (v[i])); return p; };

    const auto raw = renderLive (true, false, 0);      // what an export renders (the metronome switch is on, but this Engine is not played through the live source)
    const auto live = renderLive (true, true, 0);
    const auto liveOff = renderLive (false, true, 0);
    const bool rawSilent = peakIn (raw, 0.0, 2.0) == 0.0f;
    const bool offSilent = peakIn (liveOff, 0.0, 2.0) == 0.0f;
    bool beatsOk = true; juce::String peaks;
    for (double t : { 0.0, 0.5, 1.0, 1.5 })
    {
        const float p = peakIn (live, t, t + 0.04), gap = peakIn (live, t + 0.1, t + 0.45);
        peaks << juce::String (p, 2) << " ";
        if (p < 0.08f || gap > 1.0e-6f) beatsOk = false;
    }
    const bool accent = peakIn (live, 0.0, 0.04) > 1.3f * peakIn (live, 0.5, 0.54);
    size_t first = 0; while (first < live.size() && std::abs (live[first + (size_t) 22050]) < 1.0e-3f && first < 200) ++first;   // the second beat starts with its row (within the 16 sample row granularity)
    const bool onTime = first < 48;
    log << "metronome: engine alone (export) silent " << (rawSilent ? "ok" : "FAIL") << ", switch off silent " << (offSilent ? "ok" : "FAIL")
        << ", clicks at the beats (peaks " << peaks.trim() << ") " << (beatsOk ? "ok" : "FAIL") << ", accent louder " << (accent ? "ok" : "FAIL")
        << ", starts " << (int) first << " samples after the row " << (onTime ? "ok" : "FAIL") << "\n";

    // with notes in the song: the live output is the render plus the clicks, nothing else; switched off it is the render itself
    const auto rawN = renderLive (true, false, 1), liveN = renderLive (true, true, 1), offN = renderLive (false, true, 1);
    bool offSame = rawN.size() == offN.size(), sumOk = rawN.size() == liveN.size();
    double maxDiffOff = 0.0, maxDiffLive = 0.0;
    for (size_t i = 0; offSame && i < rawN.size(); ++i) maxDiffOff = juce::jmax (maxDiffOff, (double) std::abs (rawN[i] - offN[i]));
    for (size_t i = 0; sumOk && i < rawN.size(); ++i) maxDiffLive = juce::jmax (maxDiffLive, (double) std::abs (liveN[i] - rawN[i] - live[i]));
    offSame = offSame && maxDiffOff == 0.0; sumOk = sumOk && maxDiffLive < 1.0e-5;
    log << "metronome with notes: switched off the output is the render itself " << (offSame ? "ok" : "FAIL") << ", on = render + clicks only (max error " << juce::String (maxDiffLive, 7) << ") " << (sumOk ? "ok" : "FAIL") << "\n";
}

// 0.3.148: multisample (SFZ and SoundFont), mixer undo, MIDI import with exact timing, plug-in delay compensation at rest
static void ftWave (const juce::File& f, int period, int frames)
{
    juce::AudioBuffer<float> b (1, frames);
    for (int i = 0; i < frames; ++i) b.setSample (0, i, (i % period) < period / 2 ? 0.6f : -0.6f);
    juce::WavAudioFormat wf;
    f.deleteFile();
    std::unique_ptr<juce::FileOutputStream> os (f.createOutputStream());
    if (os == nullptr) return;
    std::unique_ptr<juce::AudioFormatWriter> w (wf.createWriterFor (os.get(), 44100.0, 1, 16, {}, 0));
    if (w != nullptr) { os.release(); w->writeFromAudioSampleBuffer (b, 0, frames); }
}

static void ftNewTests148 (juce::String& log)
{
    juce::StringArray bad;
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tk_ms_test");
    dir.createDirectory();
    ftWave (dir.getChildFile ("lo.wav"), 100, 20000);    // 441 Hz at its root
    ftWave (dir.getChildFile ("hi.wav"), 50, 20000);     // 882 Hz at its root
    auto playFreq = [&] (const Instrument& inst, int note, float vol)
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 16, 1);
        s.instruments[0] = inst;
        Cell c; c.note = note; c.inst = 0; if (vol < 1.0f) c.vol = (int) (vol * 64.0f);
        s.patterns[0].at (0, 0) = c;
        const auto out = ftRender (s, 0.5);
        return ftFreq (out, 0.05, 0.4);
    };
    // ---- SFZ
    {
        dir.getChildFile ("t.sfz").replaceWithText ("<control> default_path=\n<group> loop_mode=loop_continuous\n<region> sample=lo.wav lokey=0 hikey=59 pitch_keycenter=48 loop_start=0 loop_end=19999\n<region> sample=hi.wav lokey=60 hikey=127 pitch_keycenter=72 loop_start=0 loop_end=19999\n");
        Instrument in; juce::String msg;
        if (! ms::loadInto (in, dir.getChildFile ("t.sfz"), 0, msg)) bad.add ("sfz did not load: " + msg);
        else
        {
            if (in.zones->size() != 2) bad.add ("sfz: 2 zones expected, got " + juce::String ((int) in.zones->size()));
            const double f1 = playFreq (in, 48, 1.0f), f2 = playFreq (in, 72, 1.0f), f4 = playFreq (in, 54, 1.0f);
            if (std::abs (f1 - 441.0) > 8.0) bad.add ("sfz low zone at its root: " + juce::String (f1) + " Hz, want 441");
            if (std::abs (f2 - 882.0) > 16.0) bad.add ("sfz high zone at its root: " + juce::String (f2) + " Hz, want 882");
            if (std::abs (f4 - 441.0 * std::pow (2.0, 6.0 / 12.0)) > 12.0) bad.add ("sfz: a key of the low zone is transposed from its root: " + juce::String (f4) + " Hz");
        }
        // the song keeps the multisample (saved as a reference to the file)
        Song s1; s1.initEmpty(); s1.instruments.clear(); s1.instruments.push_back (in);
        const auto v = s1.instrumentToVar (s1.instruments[0], true);
        const auto back = Song::instrumentFromVar (v, false);
        if (! back.zones || back.zones->size() != 2) bad.add ("sfz: zones come back after saving and loading the song");
    }
    // ---- SoundFont 2 (a tiny bank built here: two samples, two key ranges)
    {
        auto w32 = [&] (juce::MemoryOutputStream& m, juce::uint32 x) { m.writeInt ((int) x); };
        auto w16 = [&] (juce::MemoryOutputStream& m, int x) { m.writeShort ((short) x); };
        auto name = [&] (juce::MemoryOutputStream& m, const char* n) { char b[20] = {}; std::strncpy (b, n, 19); m.write (b, 20); };
        auto chunk = [&] (juce::MemoryOutputStream& dst, const char* id, const juce::MemoryOutputStream& body) { dst.write (id, 4); w32 (dst, (juce::uint32) body.getDataSize()); dst.write (body.getData(), body.getDataSize()); };
        juce::MemoryOutputStream smpl;
        for (int i = 0; i < 400; ++i) w16 (smpl, (i % 100) < 50 ? 20000 : -20000);   // sample 0: period 100
        for (int i = 0; i < 46; ++i) w16 (smpl, 0);
        const int s1start = 446;
        for (int i = 0; i < 400; ++i) w16 (smpl, (i % 50) < 25 ? 20000 : -20000);    // sample 1: period 50
        for (int i = 0; i < 46; ++i) w16 (smpl, 0);
        juce::MemoryOutputStream phdr, pbag, pmod, pgen, inst, ibag, imod, igen, shdr;
        name (phdr, "Test"); w16 (phdr, 0); w16 (phdr, 0); w16 (phdr, 0); w32 (phdr, 0); w32 (phdr, 0); w32 (phdr, 0);
        name (phdr, "EOP"); w16 (phdr, 0); w16 (phdr, 0); w16 (phdr, 1); w32 (phdr, 0); w32 (phdr, 0); w32 (phdr, 0);
        w16 (pbag, 0); w16 (pbag, 0); w16 (pbag, 1); w16 (pbag, 0);
        for (int i = 0; i < 5; ++i) w16 (pmod, 0);
        w16 (pgen, 41); w16 (pgen, 0); w16 (pgen, 0); w16 (pgen, 0);
        name (inst, "TestInst"); w16 (inst, 0); name (inst, "EOI"); w16 (inst, 2);
        w16 (ibag, 0); w16 (ibag, 0); w16 (ibag, 2); w16 (ibag, 0); w16 (ibag, 4); w16 (ibag, 0);
        for (int i = 0; i < 5; ++i) w16 (imod, 0);
        w16 (igen, 43); w16 (igen, 0 | (59 << 8)); w16 (igen, 53); w16 (igen, 0);
        w16 (igen, 43); w16 (igen, 60 | (127 << 8)); w16 (igen, 53); w16 (igen, 1);
        w16 (igen, 0); w16 (igen, 0);
        auto hdr = [&] (const char* n, int st, int en, int pitch) { name (shdr, n); w32 (shdr, (juce::uint32) st); w32 (shdr, (juce::uint32) en); w32 (shdr, (juce::uint32) st); w32 (shdr, (juce::uint32) en); w32 (shdr, 44100); shdr.writeByte ((char) pitch); shdr.writeByte (0); w16 (shdr, 0); w16 (shdr, 1); };
        hdr ("lowsq", 0, 400, 48); hdr ("hisq", s1start, s1start + 400, 72); hdr ("EOS", 0, 0, 0);
        juce::MemoryOutputStream sdta, pdta, info, riff;
        sdta.write ("sdta", 4); chunk (sdta, "smpl", smpl);
        pdta.write ("pdta", 4);
        chunk (pdta, "phdr", phdr); chunk (pdta, "pbag", pbag); chunk (pdta, "pmod", pmod); chunk (pdta, "pgen", pgen);
        chunk (pdta, "inst", inst); chunk (pdta, "ibag", ibag); chunk (pdta, "imod", imod); chunk (pdta, "igen", igen); chunk (pdta, "shdr", shdr);
        info.write ("INFO", 4);
        riff.write ("sfbk", 4); chunk (riff, "LIST", info); chunk (riff, "LIST", sdta); chunk (riff, "LIST", pdta);
        juce::MemoryOutputStream file; file.write ("RIFF", 4); w32 (file, (juce::uint32) riff.getDataSize()); file.write (riff.getData(), riff.getDataSize());
        const auto f = dir.getChildFile ("t.sf2"); f.replaceWithData (file.getData(), file.getDataSize());
        const auto names = ms::sf2PresetNames (f);
        if (names.size() != 1 || names[0] != "Test") bad.add ("sf2: preset list is " + names.joinIntoString (","));
        Instrument in; juce::String msg;
        if (! ms::loadInto (in, f, 0, msg)) bad.add ("sf2 did not load: " + msg);
        else if (in.zones->size() != 2 || (*in.zones)[1].keyLo != 60 || (*in.zones)[0].root != 48 || (*in.zones)[1].root != 72) bad.add ("sf2: zones / ranges / root are wrong");
    }
    dir.deleteRecursively();
    log << "multisample: SFZ zones (key ranges, root, loop) and a SoundFont 2 bank load, each key plays its own zone at the right pitch, and the song keeps them" << (bad.isEmpty() ? " - ok" : " - " + bad.joinIntoString ("; ") + "  FAIL") << "\n";

    // ---- mixer undo
    bad.clear();
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp; s.initEmpty();
        MixUndo mu; mu.reset (s);
        const float v0 = s.tracks[0].vol, m0 = s.masterVol;
        s.tracks[0].vol = 0.3f; mu.poll (s);
        s.tracks[1].mute = true; mu.poll (s);
        resetSlot (s.tracks[0].fx[2], 1); s.tracks[0].fx[2].p[0] = 0.77f; mu.poll (s);
        s.masterVol = 0.5f; mu.poll (s);
        if (mu.undoDepth() != 4) bad.add ("four changes make four steps (got " + juce::String (mu.undoDepth()) + ")");
        mu.undo (s);
        if (std::abs (s.masterVol - m0) > 1e-4f) bad.add ("undo the master fader");
        mu.undo (s);
        if (s.tracks[0].fx[2].type != 0) bad.add ("undo an effect slot removes the effect");
        mu.redo (s);
        if (s.tracks[0].fx[2].type != 1 || std::abs (s.tracks[0].fx[2].p[0] - 0.77f) > 1e-5f) bad.add ("redo brings the effect and its dial back");
        mu.undo (s); mu.undo (s);
        if (s.tracks[1].mute) bad.add ("undo mute");
        mu.undo (s);
        if (std::abs (s.tracks[0].vol - v0) > 1e-5f) bad.add ("undo the fader of track 1");
        if (mu.canUndo()) bad.add ("nothing left to undo");
        s.tracks[0].vol = 0.1f; mu.poll (s); mu.undo (s); s.tracks[0].vol = 0.2f; mu.poll (s);
        s.tracks[2].mixOut = 0; mu.poll (s); mu.undo (s);
        if (s.tracks[2].mixOut != -1) bad.add ("undo the mixer channel of a track");
        mu.redo (s);
        if (s.tracks[2].mixOut != 0) bad.add ("redo the mixer channel of a track");
        s.tracks[0].vol = 0.25f; mu.poll (s); mu.undo (s); s.tracks[0].vol = 0.35f; mu.poll (s);
        if (mu.canRedo()) bad.add ("a new change clears redo");
    }
    log << "mixer undo: faders, mute, effect slots and the master fader step back and forward" << (bad.isEmpty() ? " - ok" : " - " + bad.joinIntoString ("; ") + "  FAIL") << "\n";

    // ---- MIDI import with exact timing: a note a quarter row late gets an EDx delay
    bad.clear();
    {
        juce::MidiFile mf; mf.setTicksPerQuarterNote (480);
        juce::MidiMessageSequence a;
        a.addEvent (juce::MidiMessage::tempoMetaEvent (500000), 0.0);
        a.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 480.0 + 30.0);   // beat 2 + 30/120 of a row (4 rows per beat: a row = 120 ticks)
        a.addEvent (juce::MidiMessage::noteOff (1, 60), 960.0);
        mf.addTrack (a);
        auto sp = std::make_unique<Song>(); Song& s = *sp; s.initEmpty(); s.lpb = 4; s.ticks = 6;
        importMidi (s, mf, 0, 0, 0, 0, true, {}, true);
        const auto r = importMidi (s, mf, 0, 0, 0, 0, false, {}, true);
        const auto& c = s.patterns[0].at (4, 0);
        int d = 0;
        if (! r.ok || c.note != 60 || ! fxc::delayOf (c, d) || d < 1 || d > 2) bad.add ("exact import: row 4 with a delay of 1-2 ticks (note " + juce::String (c.note) + ", delay " + juce::String (d) + ")");
    }
    log << "MIDI import (exact): a note between two rows keeps its timing with a delay" << (bad.isEmpty() ? " - ok" : " - " + bad.joinIntoString ("; ") + "  FAIL") << "\n";

    // ---- plug-in delay compensation: no plug-ins, no latency, nothing delayed
    bad.clear();
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 16, 1);
        Cell c; c.note = 60; c.inst = 0; s.patterns[0].at (0, 0) = c;
        Engine e (s); e.prepareToPlay (512, 44100.0); e.play (0, 0);
        juce::AudioBuffer<float> buf (2, 512); buf.clear();
        juce::AudioSourceChannelInfo info (&buf, 0, 512); e.getNextAudioBlock (info);
        if (e.pdcLatency() != 0) bad.add ("latency without plug-ins: " + juce::String (e.pdcLatency()));
        float first = 0.0f; for (int i = 0; i < 64; ++i) first = juce::jmax (first, std::abs (buf.getSample (0, i)));
        if (first < 0.01f) bad.add ("the first note is not delayed");
    }
    log << "plug-in delay compensation: without plug-ins there is no latency and nothing is delayed" << (bad.isEmpty() ? " - ok" : " - " + bad.joinIntoString ("; ") + "  FAIL") << "\n";

    // ---- a track plays through another mixer channel (0.3.149)
    bad.clear();
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 16, 1);
        s.tracks[1].inst = 0;
        Cell c; c.note = 60; c.inst = 0; s.patterns[0].at (0, 1) = c;   // the note is on track 2 only
        auto level = [&] (Song& q) { const auto out = ftRender (q, 0.3); return ftRms (out, 0.0, 0.1); };
        const float own = level (s);
        s.tracks[1].mixOut = 0; s.tracks[0].vol = 0.0f;                  // through the channel of track 1, whose fader is down
        const float viaSilent = level (s);
        s.tracks[0].vol = 0.8f;
        const float viaOpen = level (s);
        s.tracks[1].mute = true;                                         // its own mute still silences it
        const float muted = level (s);
        s.tracks[1].mute = false;
        if (own < 0.001f) bad.add ("the note makes no sound on its own channel");
        if (viaSilent > own * 0.01f) bad.add ("through a channel with its fader down the track is silent (" + juce::String (viaSilent) + ")");
        if (viaOpen < own * 0.5f) bad.add ("through an open channel the track is heard");
        if (muted > own * 0.01f) bad.add ("the muted track stays silent when routed");
        const auto v = s.metaToVar(); juce::ignoreUnused (v);
        auto s2p = std::make_unique<Song>(); Song& s2 = *s2p; s2.initEmpty(); s2.tracks[3].mixOut = 2;
        s2.insertColumn (0); const int afterIns = s2.tracks[4].mixOut; s2.removeColumn (0);
        if (afterIns != 3 || s2.tracks[3].mixOut != 2) bad.add ("adding and removing a note column keeps the route (" + juce::String (afterIns) + ", " + juce::String (s2.tracks[3].mixOut) + ")");
        s.tracks[1].mixOut = 0;
        const auto tv = s.metaToVar(); juce::ignoreUnused (tv);
        if (mixerNumberOfRoute (s, 1) != 1 || mixerNumberOf (s, 1) != 2) bad.add ("mixer numbers of a routed track");
    }
    log << "mixer routing: a track can play through another mixer channel (fader, mute, numbers, insert / remove)" << (bad.isEmpty() ? " - ok" : " - " + bad.joinIntoString ("; ") + "  FAIL") << "\n";
}

// 0.3.166: routed tracks stand together in the mixer, and their strip shows what they send into the channel
static void ftMixGroupsTest (juce::String& log)
{
    juce::StringArray bad;
    // the sound is the same as when the note is on the channel itself, and the meter of the routed track shows it (every way a voice is rendered)
    juce::String seen;
    for (int kind = 0; kind < 4; ++kind)
    {
        const char* what = kind == 0 ? "sampler" : kind == 1 ? "synth" : kind == 2 ? "synth with effects" : "layers with a send";
        auto build = [kind] (Song& s, int col)
        {
            ftBase (s, 16, 1);
            if (kind > 0)
            {
                Instrument in = defaultSynth (kind == 3 ? 5 : 0);
                if (kind == 3)
                {
                    for (int k = 0; k < Instrument::kLayers; ++k) in.lyMode[k] = 0;
                    synLayer (in, 0, 1.0f, 0.0f, [] (Instrument& v) { v.wave = Instrument::Saw; v.sustain = 1.0f; });
                    in.lySend[0] = 0.5f;
                }
                if (kind >= 2) synFx (in, 0, FxReverb, { 0.7f, 0.4f, 0.3f, 1.0f });
                s.instruments[0] = in;
            }
            s.tracks[1].inst = 0;
            Cell c; c.note = 60; c.inst = 0; s.patterns[0].at (0, col) = c;
        };
        auto ap = std::make_unique<Song>(); build (*ap, 0);
        auto bp = std::make_unique<Song>(); build (*bp, 1); bp->tracks[1].mixOut = 0;
        const float direct = ftRms (ftRender (*ap, 0.4), 0.0, 0.4), via = ftRms (ftRender (*bp, 0.4), 0.0, 0.4);
        if (direct < 0.001f || std::abs (via - direct) > 0.03f * direct) bad.add (juce::String (what) + ": routed sounds " + juce::String (via, 4) + ", on the channel itself " + juce::String (direct, 4));

        auto run = [] (Song& q, float& sent, float& own, float& target)
        {
            auto eh = std::make_unique<Engine> (q); eh->prepareToPlay (512, 44100.0); eh->play (0, 0);
            juce::AudioBuffer<float> buf (2, 512); juce::AudioSourceChannelInfo info (&buf, 0, 512);
            sent = own = target = 0.0f;
            for (int i = 0; i < 8; ++i) { buf.clear(); eh->getNextAudioBlock (info); sent = juce::jmax (sent, eh->getRoutedLevel (1)); own = juce::jmax (own, eh->getTrackLevel (1)); target = juce::jmax (target, eh->getRoutedLevel (0)); }
        };
        float sent = 0, own = 0, target = 0;
        bp->tracks[0].vol = 0.0f; run (*bp, sent, own, target);   // measured before the fader of the channel it joins
        seen << (seen.isEmpty() ? "" : ", ") << what << " " << juce::String (sent, 3);
        if (sent < 0.005f || own > 0.001f || target > 0.0f) bad.add (juce::String (what) + ": meters of a routed track: sends " + juce::String (sent, 4) + ", own " + juce::String (own, 4) + ", the channel " + juce::String (target, 4));
        bp->tracks[1].mute = true; run (*bp, sent, own, target);
        if (sent > 0.0001f) bad.add (juce::String (what) + ": a muted routed track still shows a level");
        bp->tracks[1].mute = false; bp->tracks[1].mixOut = -1; run (*bp, sent, own, target);
        if (sent > 0.0f || own < 0.001f) bad.add (juce::String (what) + ": a track on its own channel (sends " + juce::String (sent, 4) + ", own " + juce::String (own, 4) + ")");
    }
    log << "mixer groups: a routed track sounds as on the channel itself and its meter shows what it sends (" << seen << ")" << (bad.isEmpty() ? " - ok" : " - " + bad.joinIntoString ("; ") + "  FAIL") << "\n";

    // the order of the strips: groups stand together, chains and circles too, and every track appears once
    bad.clear();
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp; s.initEmpty(); s.numTracks = 8;
        auto text = [&s]
        {
            juce::StringArray g;
            for (const auto& group : MixerPanel::groupsOf (s)) { juce::StringArray t; for (int v : group) t.add (juce::String (v)); g.add (t.joinIntoString (",")); }
            return g.joinIntoString ("|");
        };
        auto want = [&] (const char* expected, const char* what) { const auto got = text(); if (got != expected) bad.add (juce::String (what) + ": " + got + " (expected " + expected + ")"); };
        want ("0|1|2|3|4|5|6|7", "without routes");
        s.tracks[3].mixOut = 1; s.tracks[5].mixOut = 1; want ("0|1,3,5|2|4|6|7", "two tracks into track 2");
        s.tracks[6].mixOut = 5; want ("0|1,3,5,6|2|4|7", "a chain");
        s.tracks[4].mixOut = 7; s.tracks[7].mixOut = 4; want ("0|1,3,5,6|2|4,7", "a circle");
        s.tracks[2].mixOut = 4; want ("0|1,3,5,6|4,2,7", "into a circle");
        s.tracks[2].mixOut = -1; s.tracks[0].mixOut = 6; want ("1,3,5,6,0|2|4,7", "the first track joins a later group");
        s.tracks[0].mixOut = -1; s.tracks[4].mixOut = -1; s.tracks[7].mixOut = -1; s.tracks[6].mixOut = -1;

        auto ep = std::make_unique<Engine> (s); ep->prepareToPlay (512, 44100.0);
        auto panel = std::make_unique<MixerPanel> (s, *ep); panel->setSize (1500, 700);
        auto* a = panel->stripOf (1); auto* b = panel->stripOf (3); auto* c = panel->stripOf (5); auto* d = panel->stripOf (2);
        if (a == nullptr || b == nullptr || c == nullptr || d == nullptr) bad.add ("strips are missing");
        else
        {
            if (b->getX() != a->getRight() || c->getX() != b->getRight() || d->getX() != c->getRight()) bad.add ("the strips of a group are not next to each other");
            if (a->placing().sends != 2 || a->placing().joinLeft || ! a->placing().joinRight || ! b->placing().joinLeft || ! c->placing().joinLeft || c->placing().joinRight || d->placing().joinLeft || d->placing().joinRight)
                bad.add ("the places in the group");
            s.tracks[3].mixOut = -1; s.tracks[5].mixOut = -1; panel->refresh();
            if (d->getX() != a->getRight() || b->getX() != d->getRight() || a->placing().sends != 0 || a->placing().joinRight) bad.add ("the strips do not go back when the routes are removed");
        }

        // the see-through meter: with a level sent in, a routed strip's meter looks different from a silent one
        auto qp = std::make_unique<Song>(); Song& q = *qp; ftBase (q, 16, 1); q.tracks[1].inst = 0; q.tracks[1].mixOut = 0;
        Instrument pad = defaultSynth (0); pad.sustain = 1.0f; q.instruments[0] = pad;
        Cell n; n.note = 60; n.inst = 0; q.patterns[0].at (0, 1) = n;
        auto eh = std::make_unique<Engine> (q); eh->prepareToPlay (512, 44100.0);
        auto shot = [&]
        {
            MixerStrip strip (q, *eh, 1, {}, {}); strip.setSize (120, 600);
            return strip.createComponentSnapshot (strip.meterArea(), true, 1.0f);
        };
        const auto quiet = shot();
        eh->play (0, 0);
        juce::AudioBuffer<float> buf (2, 512); juce::AudioSourceChannelInfo info (&buf, 0, 512);
        for (int i = 0; i < 8; ++i) { buf.clear(); eh->getNextAudioBlock (info); }
        const auto loud = shot();
        const int x = quiet.getWidth() / 4, y = quiet.getHeight() - 3;   // (the left bar)
        if (quiet.getPixelAt (x, y) == loud.getPixelAt (x, y)) bad.add ("the meter of a routed strip does not change with its signal");
    }
    log << "mixer groups: tracks that play through one channel stand together (chains, circles, back again) and a routed strip draws its level" << (bad.isEmpty() ? " - ok" : " - " + bad.joinIntoString ("; ") + "  FAIL") << "\n";
}

// 0.3.193: the mixer shows stereo: a left and a right level for every track, every routed track and the master
static void ftStereoMeterTest (juce::String& log)
{
    juce::StringArray bad, seen;
    for (const float pan : { -1.0f, 0.0f, 1.0f })
        for (const bool routed : { false, true })
        {
            auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 16, 1);
            Instrument in = defaultSynth (0); in.wave = Instrument::Saw; in.sustain = 1.0f;
            // (a routed track ignores its own pan: there the sound itself is put to one side, with the balance of a layer)
            if (routed) { layers::toStack (in); in.lyPan[0] = pan; }
            s.instruments[0] = in;
            s.tracks[1].inst = 0; s.tracks[1].pan = routed ? 0.0f : pan; s.tracks[1].mixOut = routed ? 0 : -1;
            Cell c; c.note = 60; c.inst = 0; s.patterns[0].at (0, 1) = c;
            auto eh = std::make_unique<Engine> (s); eh->prepareToPlay (512, 44100.0); eh->play (0, 0);
            juce::AudioBuffer<float> buf (2, 512); juce::AudioSourceChannelInfo info (&buf, 0, 512);
            float own[2] { 0.0f, 0.0f }, sent[2] { 0.0f, 0.0f }, master[2] { 0.0f, 0.0f };
            for (int i = 0; i < 12; ++i)
            {
                buf.clear(); eh->getNextAudioBlock (info);
                for (int ch = 0; ch < 2; ++ch) { own[ch] = juce::jmax (own[ch], eh->getTrackLevel (1, ch)); sent[ch] = juce::jmax (sent[ch], eh->getRoutedLevel (1, ch)); master[ch] = juce::jmax (master[ch], eh->getMasterLevel (ch)); }
            }
            const float* shown = routed ? sent : own;
            const juce::String who = juce::String (routed ? "routed, " : "") + "pan " + juce::String (pan, 0);
            auto sides = [&] (const float* v, const char* what)
            {
                const bool left = pan <= 0.0f, right = pan >= 0.0f;
                if ((v[0] > 0.005f) != left || (v[1] > 0.005f) != right || (! left && v[0] > 0.0005f) || (! right && v[1] > 0.0005f) || (pan == 0.0f && std::abs (v[0] - v[1]) > 0.05f * v[0]))
                    bad.add (who + ", " + what + ": left " + juce::String (v[0], 4) + ", right " + juce::String (v[1], 4));
            };
            sides (shown, "the track"); sides (master, "the master");
            if (! routed) seen.add ("pan " + juce::String (pan, 0) + " " + juce::String (own[0], 2) + " / " + juce::String (own[1], 2));
            if (eh->getMasterLevel() != juce::jmax (eh->getMasterLevel (0), eh->getMasterLevel (1))) bad.add (who + ": the single master level is not the louder side");
            // the pictures: the bar of the side that plays changes, the other one does not
            auto quietEngine = std::make_unique<Engine> (s); quietEngine->prepareToPlay (512, 44100.0);
            auto strip = [&] (Engine& e) { MixerStrip st (s, e, 1, {}, {}); st.setSize (100, 600); return st.createComponentSnapshot (st.meterArea(), true, 1.0f); };
            auto masterShot = [&] (Engine& e) { MixerPanel p (s, e); p.setSize (900, 700); return p.createComponentSnapshot (p.testMasterMeter(), true, 1.0f); };
            for (int which = 0; which < 2; ++which)
            {
                const auto a = which == 0 ? strip (*quietEngine) : masterShot (*quietEngine), b = which == 0 ? strip (*eh) : masterShot (*eh);
                for (int ch = 0; ch < 2; ++ch)
                {
                    const int x = MixerStrip::meterBar ({ 0, 0, a.getWidth(), a.getHeight() }, ch).getCentreX(), y = a.getHeight() - 3;
                    const bool changed = a.getPixelAt (x, y) != b.getPixelAt (x, y), want = ch == 0 ? pan <= 0.0f : pan >= 0.0f;
                    if (changed != want) bad.add (who + (which == 0 ? ", strip" : ", master") + " picture, " + (ch == 0 ? "left" : "right") + " bar " + (want ? "stays dark" : "lights up"));
                }
            }
        }
    log << "mixer stereo: every strip and the master have a left and a right meter that follow the pan; a routed track shows the sides of what it sends (" << seen.joinIntoString (", ") << ")" << (bad.isEmpty() ? " - ok" : " - " + bad.joinIntoString ("; ") + "  FAIL") << "\n";
}

// 0.3.167: the fader of a routed strip sets how loud the track is in the channel it plays through
static void ftRouteFaderTest (juce::String& log)
{
    juce::StringArray bad, seen;
    for (int kind = 0; kind < 4; ++kind)
    {
        const char* what = kind == 0 ? "sampler" : kind == 1 ? "synth" : kind == 2 ? "synth with effects" : "layers with a send";
        auto build = [kind] (Song& s)
        {
            ftBase (s, 16, 1);
            if (kind > 0)
            {
                Instrument in = defaultSynth (kind == 3 ? 5 : 0);
                if (kind == 3)
                {
                    for (int k = 0; k < Instrument::kLayers; ++k) in.lyMode[k] = 0;
                    synLayer (in, 0, 1.0f, 0.0f, [] (Instrument& v) { v.wave = Instrument::Saw; v.sustain = 1.0f; });
                    in.lySend[0] = 0.5f;
                }
                if (kind >= 2) { synFx (in, 0, FxDistort, { 0.8f, 5000.0f }); synFx (in, 1, FxReverb, { 0.7f, 0.4f, 0.3f, 1.0f }); }
                s.instruments[0] = in;
            }
            s.tracks[1].inst = 0; s.tracks[1].mixOut = 0;
            Cell c; c.note = 60; c.inst = 0; s.patterns[0].at (0, 1) = c;
        };
        auto level = [&] (float vol, float* meter)
        {
            auto sp = std::make_unique<Song>(); build (*sp); sp->tracks[1].vol = vol;
            float most = 0.0f;
            const auto out = ftRender (*sp, 0.5, [&] (Engine& e, double) { most = juce::jmax (most, e.getRoutedLevel (1)); });
            if (meter != nullptr) *meter = most;
            return ftRms (out, 0.0, 0.5);
        };
        float m1 = 0.0f, m2 = 0.0f;
        const float full = level (0.8f, &m1), half = level (0.4f, &m2), off = level (0.0f, nullptr), up = level (1.2f, nullptr);
        seen.add (juce::String (what) + " " + juce::String (half / juce::jmax (1.0e-9f, full), 3));
        // (the fader sits behind the effects of the instrument: half the fader is half the level, also through a distortion)
        if (full < 0.001f || std::abs (half - 0.5f * full) > 0.02f * full) bad.add (juce::String (what) + ": half the fader gives " + juce::String (half, 4) + " of " + juce::String (full, 4));
        if (off > 0.001f * full) bad.add (juce::String (what) + ": a fader that is down is not silent (" + juce::String (off, 5) + ")");
        if (up < 1.2f * full) bad.add (juce::String (what) + ": a fader above 0 dB is not louder (" + juce::String (up, 4) + " against " + juce::String (full, 4) + ")");
        if (m1 < 0.005f || std::abs (m2 - 0.5f * m1) > 0.05f * m1) bad.add (juce::String (what) + ": the meter does not follow the fader (" + juce::String (m2, 4) + " / " + juce::String (m1, 4) + ")");
    }
    // moved while a note sounds: it takes effect at once, without a step in the signal
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 16, 1);
        Instrument in = defaultSynth (0); in.wave = Instrument::Sine; in.filtType = Instrument::FilterOff; in.attack = 0.0f; in.sustain = 1.0f; s.instruments[0] = in;
        s.tracks[1].inst = 0; s.tracks[1].mixOut = 0;
        Cell c; c.note = 60; c.inst = 0; s.patterns[0].at (0, 1) = c;
        const auto out = ftRender (s, 0.4, [&] (Engine&, double t) { if (t >= 0.2) s.tracks[1].vol = 0.0f; });
        const float before = ftRms (out, 0.1, 0.19), after = ftRms (out, 0.25, 0.4);
        float step = 0.0f, usual = 0.0f;
        for (size_t i = 4411; i < out.size(); ++i) { const float d = std::abs (out[i] - out[i - 1]); if (i < 8000) usual = juce::jmax (usual, d); step = juce::jmax (step, d); }
        if (before < 0.001f || after > 0.001f * before) bad.add ("pulled down while playing: " + juce::String (before, 4) + " then " + juce::String (after, 5));
        if (step > 1.5f * usual) bad.add ("pulled down while playing: a click (" + juce::String (step, 4) + " against " + juce::String (usual, 4) + ")");
    }
    log << "mixer routing fader: the fader of a routed strip sets its level in the channel (half the fader: " << seen.joinIntoString (", ") << ")" << (bad.isEmpty() ? " - ok" : " - " + bad.joinIntoString ("; ") + "  FAIL") << "\n";
}

// 0.3.155: the new effects (phaser, flanger, gate, multiband compressor, convolution reverb)
static void ftNewEffectsTest (juce::String& log)
{
    juce::StringArray bad;
    static constexpr int len = 44100;
    auto run = [] (int type, const std::function<void (EffectSlot&)>& set, const std::function<float (int)>& src, std::vector<float>& L)
    {
        EffectSlot s; resetSlot (s, type); if (set) set (s);
        EffectProcessor p; p.prepare (44100.0); p.setType (type);
        L.resize (len); std::vector<float> R ((size_t) len);
        for (int i = 0; i < len; ++i) L[(size_t) i] = R[(size_t) i] = src (i);
        for (int i = 0; i < len; i += 256) p.process (s.p, L.data() + i, R.data() + i, juce::jmin (256, len - i), 120.0);
    };
    auto noise = [] (int i) { juce::Random r (i * 7919 + 13); return 0.4f * (r.nextFloat() * 2.0f - 1.0f); };
    auto rms = [] (const std::vector<float>& v, int a, int b) { double e = 0.0; for (int i = a; i < b; ++i) e += (double) v[(size_t) i] * v[(size_t) i]; return (float) std::sqrt (e / juce::jmax (1, b - a)); };
    for (int type = 9; type < kNumEffects; ++type)
    {
        std::vector<float> a, b;
        run (type, {}, noise, a); run (type, {}, noise, b);
        bool finite = true, changed = false, same = true;
        for (int i = 0; i < len; ++i) { finite = finite && std::isfinite (a[(size_t) i]) && std::abs (a[(size_t) i]) < 8.0f; changed = changed || std::abs (a[(size_t) i] - noise (i)) > 0.01f; same = same && a[(size_t) i] == b[(size_t) i]; }
        const juce::String nm (effectDef (type).name);
        if (! finite) bad.add (nm + " is not finite / bounded");
        if (! changed && type != 11) bad.add (nm + " changes nothing");   // (the gate lets this loud sound through)
        if (! same) bad.add (nm + " does not repeat exactly");
    }
    for (int type : { 9, 10, 13 })   // mix 0: the sound passes unchanged
    {
        std::vector<float> a;
        run (type, [] (EffectSlot& s) { s.p[5] = 0.0f; }, noise, a);
        float d = 0.0f; for (int i = 0; i < len; ++i) d = juce::jmax (d, std::abs (a[(size_t) i] - noise (i)));
        if (d > 1.0e-5f) bad.add (juce::String (effectDef (type).name) + " with mix 0 is not the dry sound");
    }
    {   // gate: quiet is silenced, loud passes
        std::vector<float> q, l;
        run (11, {}, [] (int i) { return 0.002f * (float) std::sin (i * 0.1); }, q);
        run (11, {}, [] (int i) { return 0.5f * (float) std::sin (i * 0.1); }, l);
        if (rms (q, 35000, len) > 0.000005f) bad.add ("gate: a quiet signal is not silenced (" + juce::String (rms (q, 35000, len), 7) + ")");
        if (std::abs (rms (l, 20000, len) - 0.3536f) > 0.01f) bad.add ("gate: a loud signal is not passed");
    }
    for (double f : { 50.0, 160.0, 700.0, 2800.0, 9000.0 })   // multiband with ratio 1: flat
    {
        std::vector<float> a;
        run (12, [] (EffectSlot& s) { s.p[1] = 1.0f; }, [f] (int i) { return 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * f * i / 44100.0); }, a);
        const double db = 20.0 * std::log10 (rms (a, 22050, len) / 0.21213f);
        if (std::abs (db) > 0.5) bad.add ("multiband at ratio 1 is not flat at " + juce::String (f) + " Hz (" + juce::String (db, 2) + " dB)");
    }
    {   // multiband compresses a loud band
        std::vector<float> a;
        run (12, [] (EffectSlot& s) { s.p[0] = -30.0f; s.p[1] = 10.0f; }, [] (int i) { return 0.6f * (float) std::sin (i * 0.1); }, a);
        if (rms (a, 22050, len) > 0.2f) bad.add ("multiband does not turn a loud tone down");
    }
    {   // convolver: an impulse gives a tail after the pre-delay that dies away; longer length = longer tail; the spaces differ
        auto imp = [] (int i) { return i == 100 ? 1.0f : 0.0f; };
        auto wet = [] (EffectSlot& s) { s.p[5] = 1.0f; s.p[1] = 0.5f; s.p[2] = 30.0f; };
        std::vector<float> a, b, c;
        run (13, wet, imp, a);
        run (13, [&] (EffectSlot& s) { wet (s); s.p[1] = 3.0f; }, imp, b);
        run (13, [&] (EffectSlot& s) { wet (s); s.p[0] = 4.0f; }, imp, c);
        int first = -1; for (int i = 101; i < len && first < 0; ++i) if (std::abs (a[(size_t) i]) > 1.0e-4f) first = i;
        if (first < 100 + 1200 || first > 100 + 1900) bad.add ("convolver: the tail starts after the pre-delay of 30 ms (first at " + juce::String (first - 100) + " samples)");
        if (rms (a, 2000, 8000) < 1.0e-4f) bad.add ("convolver: no tail");
        if (rms (a, 35000, len) > 1.0e-5f) bad.add ("convolver: a short space does not die away");
        if (rms (b, 35000, len) < 1.0e-4f) bad.add ("convolver: a long space has no long tail");
        float d = 0.0f; for (int i = 0; i < len; ++i) d += std::abs (a[(size_t) i] - c[(size_t) i]);
        if (d < 0.01f) bad.add ("convolver: two spaces sound the same");
    }
    {   // the block convolution is right: it equals a direct convolution with its own impulse response
        auto wet = [] (EffectSlot& s) { s.p[5] = 1.0f; s.p[1] = 0.2f; s.p[2] = 12.0f; s.p[3] = 20000.0f; };
        std::vector<float> h, y;
        auto two = [] (int i) { return (i == 0 ? 0.5f : 0.0f) + (i == 777 ? -0.25f : 0.0f); };
        run (13, wet, [] (int i) { return i == 0 ? 1.0f : 0.0f; }, h);
        run (13, wet, two, y);
        float err = 0.0f;
        for (int i = 2000; i < 9000; ++i) err = juce::jmax (err, std::abs (y[(size_t) i] - (0.5f * h[(size_t) i] - 0.25f * h[(size_t) (i - 777)])));
        if (err > 1.0e-5f) bad.add ("convolver: not linear / time invariant (" + juce::String (err, 7) + ")");
    }
    log << "new effects: phaser, flanger, gate, multiband compressor and convolution reverb work, repeat exactly and do what their dials say" << (bad.isEmpty() ? " - ok" : " - " + bad.joinIntoString ("; ") + "  FAIL") << "\n";
}

// 0.3.157: the Halftime effect with loop / mode / fades / smooth / band / solo / power, its panel, and the Stretch effect
static void ftHalftimeStretchTest (juce::String& log)
{
    juce::StringArray bad;
    using Buf = std::vector<float>;
    const double twoPi = juce::MathConstants<double>::twoPi;
    auto sine = [twoPi] (double f, float a = 0.5f) { return std::function<float (int)> ([twoPi, f, a] (int i) { return a * (float) std::sin (twoPi * f * i / 44100.0); }); };
    auto run = [] (int type, const std::function<void (EffectSlot&)>& set, const std::function<float (int)>& src, int len, const std::function<void (int, EffectSlot&)>& during = {})
    {
        EffectSlot s; resetSlot (s, type); if (set) set (s);
        EffectProcessor p; p.prepare (44100.0); p.setType (type);
        Buf L ((size_t) len), R ((size_t) len);
        for (int i = 0; i < len; ++i) L[(size_t) i] = R[(size_t) i] = src (i);
        for (int i = 0; i < len; i += 256) { if (during) during (i, s); p.process (s.p, L.data() + i, R.data() + i, juce::jmin (256, len - i), 120.0); }
        return L;
    };
    auto diff = [] (const Buf& a, const std::function<float (int)>& src) { float d = 0.0f; for (int i = 0; i < (int) a.size(); ++i) d = juce::jmax (d, std::abs (a[(size_t) i] - src (i))); return d; };
    const bool wasPlaying = hostTransport.playing.load(); hostTransport.playing = false;
    {
        EffectSlot d; resetSlot (d, kFxHalftime);
        if (d.p[0] != 4.0f || d.p[1] != 0.5f || d.p[4] != 1.0f || d.p[11] != 1.0f || d.p[8] != 20.0f || d.p[9] != 20000.0f) bad.add ("halftime: defaults");
        // the three modes play the loop that much slower
        const float speed[3] = { 2.0f / 3.0f, 0.5f, 0.25f };
        for (int m = 0; m < 3; ++m)
        {
            const auto y = run (kFxHalftime, [&] (EffectSlot& s) { s.p[1] = speed[m]; }, sine (880.0), 44100);
            const double want = ftGoertzel (y, 880.0 * speed[m], 0.2, 0.9), orig = ftGoertzel (y, 880.0, 0.2, 0.9);
            if (! (want > 20.0 * orig && ftRms (y, 0.2, 0.9) > 0.3f)) bad.add ("halftime: mode " + juce::String (m) + " does not play at its speed");
        }
        if (diff (run (kFxHalftime, [] (EffectSlot& s) { s.p[11] = 0.0f; }, sine (880.0), 44100), sine (880.0)) > 1.0e-6f) bad.add ("halftime: power off is not the dry sound");
        if (diff (run (kFxHalftime, [] (EffectSlot& s) { s.p[11] = 0.0f; s.p[8] = 500.0f; s.p[10] = 1.0f; }, sine (880.0), 44100), sine (880.0)) > 1.0e-6f) bad.add ("halftime: power off with band and solo is not the dry sound");
        if (diff (run (kFxHalftime, [] (EffectSlot& s) { s.p[4] = 0.0f; }, sine (880.0), 44100), sine (880.0)) > 1.0e-6f) bad.add ("halftime: mix 0 is not the dry sound");
        // the loop: every loop starts again at "now", so with a 1/8 loop (a quarter second at 120) the sound at the start of a loop is the input of that moment
        auto ramp = [] (int i) { return (float) (i % 100000) / 100000.0f; };
        const auto lp = run (kFxHalftime, [] (EffectSlot& s) { s.p[0] = 0.5f; s.p[7] = 0.0f; }, ramp, 44100);
        const int L8 = 11025;
        for (int k = 1; k <= 3; ++k)
        {
            const int i = k * L8 + 4000; const float expect = ramp (k * L8 + 2000);
            if (std::abs (lp[(size_t) i] - expect) > 0.002f) bad.add ("halftime: loop " + juce::String (k) + " (" + juce::String (lp[(size_t) i], 4) + " / " + juce::String (expect, 4) + ")");
        }
        // fades: at the start of a loop the original is heard, in the middle the slowed sound, at its end the original again
        const auto fd = run (kFxHalftime, [] (EffectSlot& s) { s.p[0] = 0.5f; s.p[5] = 0.2f; s.p[6] = 0.2f; s.p[7] = 0.0f; }, ramp, 44100);
        if (std::abs (fd[(size_t) (L8 + 1102)] - ramp (L8 + 827)) > 0.001f) bad.add ("halftime: fade in");   // (half way: half of each)
        if (std::abs (fd[(size_t) (L8 + 5500)] - ramp (L8 + 2750)) > 0.002f) bad.add ("halftime: between the fades");
        if (std::abs (fd[(size_t) (2 * L8 - 40)] - ramp (2 * L8 - 40)) > 0.003f) bad.add ("halftime: fade out");
        // smooth: a long crossfade has smaller jumps at the loop points than a very short one
        auto jump = [&] (float sm) { const auto y = run (kFxHalftime, [sm] (EffectSlot& s) { s.p[0] = 0.5f; s.p[7] = sm; }, sine (131.0), 44100); float d = 0.0f; for (int i = 2 * 11025 - 20; i < 2 * 11025 + 20; ++i) d = juce::jmax (d, std::abs (y[(size_t) i + 1] - y[(size_t) i])); return d; };
        const float j0 = jump (0.0f), j1 = jump (1.0f);
        if (! (j1 < 0.012f && j1 <= j0)) bad.add ("halftime: smooth (" + juce::String (j0, 4) + " / " + juce::String (j1, 4) + ")");
        // band: only what is inside the band is slowed; solo leaves the rest out
        auto two = [twoPi] (int i) { return 0.35f * (float) std::sin (twoPi * 100.0 * i / 44100.0) + 0.35f * (float) std::sin (twoPi * 5000.0 * i / 44100.0); };
        const auto bd = run (kFxHalftime, [] (EffectSlot& s) { s.p[8] = 1000.0f; }, two, 44100);
        const double lowKept = ftGoertzel (bd, 100.0, 0.2, 0.9), lowHalf = ftGoertzel (bd, 50.0, 0.2, 0.9), hiKept = ftGoertzel (bd, 5000.0, 0.2, 0.9), hiHalf = ftGoertzel (bd, 2500.0, 0.2, 0.9);
        if (! (lowKept > 10.0 * lowHalf && hiHalf > 10.0 * hiKept)) bad.add ("halftime: band");
        const auto so = run (kFxHalftime, [] (EffectSlot& s) { s.p[8] = 1000.0f; s.p[10] = 1.0f; }, two, 44100);
        if (! (ftGoertzel (so, 2500.0, 0.2, 0.9) > 30.0 * ftGoertzel (so, 100.0, 0.2, 0.9))) bad.add ("halftime: solo");
        const auto hb = run (kFxHalftime, [] (EffectSlot& s) { s.p[9] = 1000.0f; }, two, 44100);
        if (! (ftGoertzel (hb, 50.0, 0.2, 0.9) > 10.0 * ftGoertzel (hb, 100.0, 0.2, 0.9) && ftGoertzel (hb, 5000.0, 0.2, 0.9) > 10.0 * ftGoertzel (hb, 2500.0, 0.2, 0.9))) bad.add ("halftime: upper band edge");
        const auto longLoop = run (kFxHalftime, [] (EffectSlot& s) { s.p[0] = 32.0f; s.p[1] = 0.25f; }, sine (880.0), 44100 * 10);
        if (! (ftGoertzel (longLoop, 220.0, 8.0, 9.8) > 20.0 * ftGoertzel (longLoop, 880.0, 8.0, 9.8))) bad.add ("halftime: a loop of 8 bars");
    }
    {   // the panel: its buttons set the values
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        resetSlot (s.tracks[0].fx[0], kFxHalftime);
        EffectEditor ed (s, 0, 0, [] (int, int) {});
        auto* p = ed.getHalftimePanel();
        if (p == nullptr) bad.add ("halftime: no panel");
        else
        {
            auto drag = [p] (juce::Point<int> from, juce::Point<int> to)
            {
                const auto now = juce::Time::getCurrentTime();
                auto ev = [&] (juce::Point<int> at) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at.toFloat(), juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, p, p, now, from.toFloat(), now, 1, from != to); };
                p->mouseDown (ev (from)); if (from != to) p->mouseDrag (ev (to)); p->mouseUp (ev (to));
            };
            auto click = [&drag] (juce::Point<int> at) { drag (at, at); };
            auto& fx = s.tracks[0].fx[0];
            auto isAbout = [] (float v, float want, float tol) { return std::abs (v - want) <= tol; };
            click (HalftimePanel::loopRect (0).getCentre()); if (fx.p[0] != 0.125f) bad.add ("panel: shortest loop");
            click (HalftimePanel::loopRect (8).getCentre()); if (fx.p[0] != 32.0f) bad.add ("panel: longest loop");
            drag (HalftimePanel::loopRect (8).getCentre(), HalftimePanel::loopRect (3).getCentre()); if (fx.p[0] != 1.0f) bad.add ("panel: dragging the loop");
            click (HalftimePanel::modeRect (2).getCentre()); if (fx.p[1] != 0.25f) bad.add ("panel: 4x");
            click (HalftimePanel::powerRect().getCentre()); if (fx.p[11] != 0.0f) bad.add ("panel: power off");
            click (HalftimePanel::powerRect().getCentre()); if (fx.p[11] != 1.0f) bad.add ("panel: power on");
            click (HalftimePanel::soloRect().getCentre()); if (fx.p[10] != 1.0f) bad.add ("panel: solo");
            drag (HalftimePanel::fadePoint (0, 0.0f), HalftimePanel::fadePoint (0, 0.5f)); if (! isAbout (fx.p[5], 0.5f, 0.01f) || fx.p[6] != 0.0f) bad.add ("panel: fade in");
            drag (HalftimePanel::fadePoint (1, 0.0f), HalftimePanel::fadePoint (1, 0.25f)); if (! isAbout (fx.p[6], 0.25f, 0.01f) || ! isAbout (fx.p[5], 0.5f, 0.01f)) bad.add ("panel: fade out");
            drag (HalftimePanel::bandPoint (20.0f), HalftimePanel::bandPoint (200.0f)); if (! isAbout (fx.p[8], 200.0f, 8.0f) || fx.p[9] != 20000.0f) bad.add ("panel: band low " + juce::String (fx.p[8]));
            drag (HalftimePanel::bandPoint (20000.0f), HalftimePanel::bandPoint (2000.0f)); if (! isAbout (fx.p[9], 2000.0f, 80.0f)) bad.add ("panel: band high " + juce::String (fx.p[9]));
            drag (HalftimePanel::bandPoint (632.0f), HalftimePanel::bandPoint (1264.0f)); if (! isAbout (fx.p[8], 400.0f, 25.0f) || ! isAbout (fx.p[9], 4000.0f, 250.0f)) bad.add ("panel: moving the band " + juce::String (fx.p[8]) + " " + juce::String (fx.p[9]));
            const auto mixAt = HalftimePanel::knobRect (1).getCentre();
            drag (mixAt, mixAt.translated (0, 80)); if (! isAbout (fx.p[4], 0.5f, 0.01f)) bad.add ("panel: mix knob " + juce::String (fx.p[4]));
            if (p->showsSound()) bad.add ("panel: shows sound without any");
            EffectProcessor proc; proc.prepare (44100.0); proc.setType (kFxHalftime);
            std::vector<float> L (22050), R (22050);
            for (int i = 0; i < 22050; ++i) L[(size_t) i] = R[(size_t) i] = 0.5f * (float) std::sin (i * 0.05);
            float prm[kMaxFxParams]; for (int k = 0; k < kMaxFxParams; ++k) prm[k] = effectDef (kFxHalftime).params[k].def;
            prm[0] = 0.5f;
            proc.process (prm, L.data(), R.data(), 22050 - 2756, 120.0);
            p->scope = [&proc] { return proc.halfScope(); };
            p->refresh();
            const auto& sc = *proc.halfScope();
            if (! p->showsSound() || sc.tick.load() != 1u || sc.in[100].load() < 0.4f || sc.out[100].load() < 0.2f) bad.add ("panel: the picture of the sound");
            if (std::abs (sc.phase.load() - 0.75f) > 0.01f || std::abs (sc.source.load() - 0.375f) > 0.01f) bad.add ("panel: where it plays " + juce::String (sc.phase.load()) + " " + juce::String (sc.source.load()));
            const auto img = p->createComponentSnapshot (p->getLocalBounds());
            if (img.getWidth() != HalftimePanel::kW || img.getHeight() != HalftimePanel::kH) bad.add ("panel: size");
        }
    }
    {   // automation numbers: the first six parameters of a slot keep theirs, all are unique and come back to their slot and parameter
        std::set<int> seen;
        for (int sl = 0; sl < kNumFxSlots; ++sl)
            for (int k = 0; k < kMaxFxParams; ++k)
            {
                const int id = fxParamId (sl, k);
                if (! isFxParamId (id) || fxIdSlot (id) != sl || fxIdIndex (id) != k || ! seen.insert (id).second) bad.add ("automation number " + juce::String (sl) + "/" + juce::String (k));
                if (k < 6 && id != 2 + sl * 6 + k) bad.add ("old automation number changed");
            }
        auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 64, 4);
        resetSlot (s.tracks[1].fx[2], kFxHalftime); s.tracks[1].fx[2].p[11] = 0.0f; s.tracks[1].fx[2].p[8] = 300.0f;
        s.patterns[0].lanes.push_back ({ 1, fxParamId (2, 9), { { 0.0f, 0.5f } } });
        ParamDef d {}; juce::String lbl;
        if (! describeParam (s, 1, fxParamId (2, 9), d, lbl) || juce::String (d.name) != "Band high") bad.add ("automation of a later parameter");
        auto b = std::make_unique<Song>();
        if (! b->fromVar (s.toVar()) || b->tracks[1].fx[2].p[11] != 0.0f || b->tracks[1].fx[2].p[8] != 300.0f || b->patterns[0].lanes.size() != 1 || b->patterns[0].lanes[0].param != fxParamId (2, 9)) bad.add ("saving the new settings");
        const ParamDef was { "Loop", 0.25f, 8.0f, 2.0f, 2.0f, "beat" };
        s.patterns[0].lanes.push_back ({ 1, fxParamId (2, 0), { { 0.0f, valueToNorm (was, 4.0f) }, { 8.0f, valueToNorm (was, 0.5f) } } });
        s.patterns[0].lanes.push_back ({ 1, fxParamId (2, 4), { { 0.0f, 0.25f } } });
        {
            auto n = std::make_unique<Song>(); n->fromVar (s.toVar());
            if (n->patterns[0].lanes[1].points[0].value != s.patterns[0].lanes[1].points[0].value) bad.add ("a new song: its automation was changed");
        }
        auto v = s.toVar();   // a song from before: five values for the halftime
        if (auto* tr = v["tracks"].getArray())
            if (auto* fx = (*tr)[1]["fx"].getArray())
                if (auto* o = (*fx)[2].getDynamicObject())
                {
                    juce::Array<juce::var> five { 1.0, 0.5, 0.2, 20000.0, 0.7 };
                    o->setProperty ("p", five);
                }
        auto c = std::make_unique<Song>(); c->fromVar (v);
        const auto& f = c->tracks[1].fx[2];
        if (f.p[0] != 1.0f || f.p[2] != 0.2f || f.p[4] != 0.7f || f.p[11] != 1.0f || f.p[9] != 20000.0f || f.p[7] != 0.41f) bad.add ("an older song: the new settings do not get their defaults");
        const auto& d0 = effectDef (kFxHalftime).params[0];
        const auto& lanes = c->patterns[0].lanes;
        if (lanes.size() != 3 || std::abs (normToValue (d0, lanes[1].points[0].value) - 4.0f) > 0.01f || std::abs (normToValue (d0, lanes[1].points[1].value) - 0.5f) > 0.01f || lanes[2].points[0].value != 0.25f)
            bad.add ("an older song: the automation of the loop does not mean the same");
    }
    {   // stretch
        const int sec = 44100;
        auto burst = [&] (int i) { return i < sec ? sine (440.0) (i) : 0.0f; };
        const auto y = run (kFxStretch, {}, burst, sec * 4);
        if (! (ftRms (y, 2.0, 3.8) > 0.1f && ftGoertzel (y, 440.0, 2.0, 3.8) > 10.0 * ftGoertzel (y, 620.0, 2.0, 3.8))) bad.add ("stretch: the tone does not go on after it ended (" + juce::String (ftRms (y, 2.0, 3.8), 3) + ")");
        auto noise = [] (int i) { juce::Random r (i * 7919 + 13); return 0.3f * (r.nextFloat() * 2.0f - 1.0f); };
        const auto ny = run (kFxStretch, {}, noise, sec * 3);
        const double db = 20.0 * std::log10 (ftRms (ny, 1.0, 2.9) / 0.1732f);
        if (std::abs (db) > 1.5) bad.add ("stretch: loudness " + juce::String (db, 2) + " dB");
        const auto up = run (kFxStretch, [] (EffectSlot& s) { s.p[2] = 12.0f; }, sine (440.0), sec * 2);
        if (! (ftGoertzel (up, 880.0, 1.0, 1.9) > 5.0 * ftGoertzel (up, 440.0, 1.0, 1.9))) bad.add ("stretch: pitch");
        const auto fz = run (kFxStretch, [] (EffectSlot& s) { s.p[6] = 1.0f; s.p[0] = 2.0f; }, burst, sec * 8, [sec] (int i, EffectSlot& s) { s.p[5] = i >= sec - 512 ? 1.0f : 0.0f; });
        if (ftRms (fz, 6.5, 7.9) < 0.1f) bad.add ("stretch: freeze does not hold the sound");
        const auto nofz = run (kFxStretch, [] (EffectSlot& s) { s.p[6] = 1.0f; s.p[0] = 2.0f; }, burst, sec * 8);
        if (ftRms (nofz, 6.5, 7.9) > 0.01f) bad.add ("stretch: without freeze the old sound should be gone");
        for (float window : { 50.0f, 1000.0f })
        {
            const auto w = run (kFxStretch, [window] (EffectSlot& s) { s.p[1] = window; }, noise, sec * 3);
            bool finite = true; for (float x : w) finite = finite && std::isfinite (x) && std::abs (x) < 4.0f;
            if (! finite || ftRms (w, 2.0, 2.9) < 0.1f) bad.add ("stretch: window " + juce::String (window));
        }
        // in one go
        juce::AudioBuffer<float> src (2, sec);
        for (int i = 0; i < sec; ++i) { src.setSample (0, i, noise (i)); src.setSample (1, i, noise (i + 5)); }
        stretch::Params p; p.stretch = 4.0f;
        const auto a = stretch::render (src, 44100.0, p, sec * 100), a2 = stretch::render (src, 44100.0, p, sec * 100);
        const int N = stretch::frameSize (44100.0, p.windowMs);
        if (a.getNumSamples() != sec * 4 + N / 2) bad.add ("stretch render: length " + juce::String (a.getNumSamples()));
        else
        {
            const double r = 20.0 * std::log10 (a.getRMSLevel (0, sec, sec * 2) / 0.1732f);
            if (std::abs (r) > 1.0) bad.add ("stretch render: loudness " + juce::String (r, 2) + " dB");
            float d = 0.0f; for (int i = 0; i < a.getNumSamples(); ++i) d = juce::jmax (d, std::abs (a.getSample (0, i) - a2.getSample (0, i)));
            if (d > 0.0f) bad.add ("stretch render: not the same twice");
        }
        if (stretch::render (src, 44100.0, p, 5000).getNumSamples() != 5000) bad.add ("stretch render: the limit");
    }
    hostTransport.playing = wasPlaying;
    log << "halftime (loop, modes, fades, smooth, band, solo, power, panel, old songs and automation) and stretch (live and rendered)" << (bad.isEmpty() ? " - ok" : " - " + bad.joinIntoString ("; ") + "  FAIL") << "\n";
}

// 0.3.161: the panels of the effects: what they record while they play, whether the curves are the curves of the sound, their controls and their pictures
static void ftFxPanelsTest (juce::String& log)
{
    juce::StringArray bad;
    using Buf = std::vector<float>;
    const double twoPi = juce::MathConstants<double>::twoPi;
    const bool wasPlaying = hostTransport.playing.load(); hostTransport.playing = false;
    auto sine = [twoPi] (double f, float a) { return std::function<float (int)> ([twoPi, f, a] (int i) { return a * (float) std::sin (twoPi * f * i / 44100.0); }); };
    auto num = [] (double v) { return juce::String (v, 3); };
    struct Run { std::unique_ptr<EffectProcessor> p; Buf out; };
    auto run = [] (int type, const std::function<void (EffectSlot&)>& set, const std::function<float (int)>& src, int len)
    {
        EffectSlot s; resetSlot (s, type); if (set) set (s);
        Run r; r.p = std::make_unique<EffectProcessor>(); r.p->prepare (44100.0); r.p->setType (type);
        r.out.resize ((size_t) len); Buf R ((size_t) len);
        for (int i = 0; i < len; ++i) r.out[(size_t) i] = R[(size_t) i] = src (i);
        for (int i = 0; i < len; i += 256) r.p->process (s.p, r.out.data() + i, R.data() + i, juce::jmin (256, len - i), 120.0);
        return r;
    };
    auto data = [] (const EffectProcessor& p) { FxData d; d.s = p.fxScope(); d.live = true; return d; };
    auto rms = [] (const Buf& v, int a, int b) { double e = 0.0; for (int i = a; i < b; ++i) e += (double) v[(size_t) i] * v[(size_t) i]; return std::sqrt (e / juce::jmax (1, b - a)); };
    // every effect records what it hears and does (DividedTime has a picture of its own)
    for (int t = 1; t < kNumEffects; ++t)
    {
        if (t == kFxHalftime) continue;
        const auto r = run (t, {}, sine (220.0, 0.5f), 44100);
        const auto* s = r.p->fxScope();
        if (s == nullptr) { bad.add ("no scope: " + juce::String (effectDef (t).name)); continue; }
        const auto d = data (*r.p);
        float in = 0.0f, wave = 0.0f; for (int a = 0; a < d.count(); ++a) in = juce::jmax (in, d.in (a));
        for (int i = 0; i < FxScope::kWave; ++i) wave = juce::jmax (wave, std::abs (s->waveOut[i].load()));
        const int want = t == kFxStretch ? 8 : 80;
        if (s->tick.load() != 173u || std::abs (in - 0.5f) > 0.01f || d.count() < want - 1 || wave <= 0.0f) bad.add (juce::String (effectDef (t).name) + " records " + juce::String ((int) s->tick.load()) + " " + num (in) + " " + juce::String (d.count()) + " " + num (wave));
    }
    {
        const auto r = run (6, [] (EffectSlot& s) { s.p[0] = -30.0f; s.p[1] = 4.0f; }, sine (500.0, 0.5f), 44100);
        const auto d = data (*r.p);
        const double meant = -fxmath::compReductionDb (d.meter (0), -30.0f, 4.0f), heard = -20.0 * std::log10 (rms (r.out, 33000, 44100) / (0.5 / std::sqrt (2.0)));
        if (! (d.meter (1) > 10.0f && std::abs (d.meter (1) - meant) < 0.01 && std::abs (heard - d.meter (1)) < 1.0 && std::abs (fxview::newest (d, 0) - d.meter (1)) < 1.0f)) bad.add ("compressor meter " + num (d.meter (1)) + " heard " + num (heard));
    }
    {
        const auto l = run (11, {}, sine (500.0, 0.5f), 44100), q = run (11, {}, sine (500.0, 0.002f), 44100);
        if (! (data (*l.p).meter (1) > 0.99f && data (*l.p).aux (0, 0) > 0.99f && data (*q.p).meter (1) < 0.01f && data (*q.p).aux (0, 0) < 0.01f && std::abs (data (*q.p).meter (0) + 54.0f) < 1.0f)) bad.add ("gate meters");
    }
    {
        const auto r = run (8, [] (EffectSlot& s) { s.p[0] = 12.0f; s.p[1] = -6.0f; }, sine (500.0, 0.5f), 44100);
        const double want = 20.0 * std::log10 (0.5) + 12.0 + 6.0;
        if (std::abs (data (*r.p).meter (1) - want) > 0.3 || std::abs (fxview::newest (data (*r.p), 0) - want) > 0.3) bad.add ("limiter meter " + num (data (*r.p).meter (1)) + " want " + num (want));
    }
    {
        const auto r = run (12, {}, sine (60.0, 0.6f), 44100);
        const auto d = data (*r.p);
        if (! (fxview::newest (d, 0) > 8.0f && fxview::newest (d, 2) < 0.1f && d.meter (0) > d.meter (2) + 30.0f)) bad.add ("multiband meters " + num (fxview::newest (d, 0)) + " " + num (fxview::newest (d, 2)));
    }
    for (int t : { 4, 9, 10 })   // the oscillator the panel follows
    {
        const auto r = run (t, [] (EffectSlot& s) { s.p[0] = 0.7f; }, sine (500.0, 0.5f), 44100);
        const double want = 0.7 * 44100 / 44100.0;
        if (std::abs (data (*r.p).meter (0) - want) > 0.001) bad.add (juce::String (effectDef (t).name) + " phase " + num (data (*r.p).meter (0)));
    }
    // the curves are what is heard: filter, phaser and flanger (standing still) against a sine through the effect
    for (int type = 0; type < 3; ++type)
        for (float f : { 150.0f, 600.0f, 900.0f, 2500.0f, 6000.0f })
        {
            const auto r = run (1, [type] (EffectSlot& s) { s.p[0] = (float) type; s.p[1] = 900.0f; s.p[2] = 3.0f; }, sine (f, 0.1f), 44100);
            const double heard = rms (r.out, 22050, 44100) / (0.1 / std::sqrt (2.0)), drawn = fxmath::filterGain (fxmath::filterCoefs ((float) type, 900.0f, 3.0f, 44100.0), f, 44100.0);
            if (std::abs (heard - drawn) > 0.01 + 0.01 * drawn) bad.add ("filter curve " + juce::String (type) + " at " + num (f) + ": " + num (heard) + " / " + num (drawn));
        }
    for (float f : { 120.0f, 330.0f, 800.0f, 1900.0f, 5200.0f })
    {
        const auto r = run (9, [] (EffectSlot& s) { s.p[1] = 0.0f; s.p[2] = 800.0f; s.p[3] = 0.6f; s.p[4] = 6.0f; s.p[5] = 0.5f; }, sine (f, 0.1f), 44100);
        const double heard = rms (r.out, 22050, 44100) / (0.1 / std::sqrt (2.0)), drawn = fxmath::phaserGain (fxmath::phaserCoef (800.0, 44100.0), 6, 0.6f, 0.5f, f, 44100.0);
        if (std::abs (heard - drawn) > 0.02 + 0.02 * drawn) bad.add ("phaser curve at " + num (f) + ": " + num (heard) + " / " + num (drawn));
        const auto g = run (10, [] (EffectSlot& s) { s.p[1] = 0.0f; s.p[2] = 1.0f; s.p[3] = 0.5f; s.p[5] = 0.5f; }, sine (f, 0.1f), 44100);
        const double heard2 = rms (g.out, 22050, 44100) / (0.1 / std::sqrt (2.0)), drawn2 = fxmath::combGain (44.1, 0.5f, 0.5f, f, 44100.0);
        if (std::abs (heard2 - drawn2) > 0.03 + 0.03 * drawn2) bad.add ("flanger curve at " + num (f) + ": " + num (heard2) + " / " + num (drawn2));
    }
    for (float size : { 0.3f, 0.8f })   // the reverb tail: how long it really takes to fall 60 dB (from the fall between -5 and -35 dB)
    {
        const int len = 44100 * 6;
        const auto r = run (3, [size] (EffectSlot& s) { s.p[0] = size; s.p[1] = 0.0f; s.p[2] = 1.0f; }, [] (int i) { return i == 0 ? 1.0f : 0.0f; }, len);
        std::vector<double> left ((size_t) len + 1, 0.0);
        for (int i = len; --i >= 0;) left[(size_t) i] = left[(size_t) i + 1] + (i == 0 ? 0.0 : (double) r.out[(size_t) i] * r.out[(size_t) i]);
        int a = -1, b = -1; for (int i = 1; i < len; ++i) { const double db = 10.0 * std::log10 (left[(size_t) i] / left[1] + 1.0e-30); if (a < 0 && db < -5.0) a = i; if (b < 0 && db < -35.0) { b = i; break; } }
        const double heard = (b - a) / 44100.0 * 2.0, drawn = fxmath::reverbSeconds (size, 0.0f, false);
        if (a < 0 || b < 0 || heard < drawn * 0.75 || heard > drawn * 1.3) bad.add ("reverb tail " + num (size) + ": heard " + num (heard) + " drawn " + num (drawn));
    }
    // the panels
    auto sp = std::make_unique<Song>(); Song& song = *sp;
    for (int t = 1; t < kNumEffects; ++t)
    {
        if (t == kFxHalftime) continue;
        const juce::String nm (effectDef (t).name);
        resetSlot (song.tracks[0].fx[0], t);
        auto& fx = song.tracks[0].fx[0];
        int automated = -1;
        EffectEditor ed (song, 0, 0, [&automated] (int, int id) { automated = id; });
        auto* p = ed.getPanel();
        if (p == nullptr) { bad.add (nm + ": no panel"); continue; }
        p->scope = [] () -> const FxScope* { return nullptr; };
        p->refresh();
        if (! ed.getLocalBounds().contains (p->getBounds())) bad.add (nm + ": panel outside the editor");
        for (auto* c : ed.getChildren()) if (c != p && c->isVisible() && (c->getBounds().intersects (p->getBounds()) || ! ed.getLocalBounds().contains (c->getBounds()))) bad.add (nm + ": a control of the editor overlaps the panel or falls outside");
        std::set<int> have;
        for (size_t i = 0; i < p->controls().size(); ++i)
        {
            const auto& c = p->controls()[i]; if (c.prm >= 0) have.insert (c.prm);
            if (! p->getLocalBounds().contains (c.cell) || c.cell.intersects (FxPanel::displayRect())) bad.add (nm + ": control outside");
            for (size_t j = 0; j < i; ++j) if (c.cell.intersects (p->controls()[j].cell)) bad.add (nm + ": controls overlap");
        }
        if ((int) have.size() != effectDef (t).numParams) bad.add (nm + ": not every setting has a control");
        auto drag = [p] (juce::Point<int> from, juce::Point<int> to)
        {
            const auto now = juce::Time::getCurrentTime();
            auto ev = [&] (juce::Point<int> at) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at.toFloat(), juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, p, p, now, from.toFloat(), now, 1, from != to); };
            p->mouseDown (ev (from)); if (from != to) p->mouseDrag (ev (to)); p->mouseUp (ev (to));
        };
        auto twice = [p] (juce::Point<int> at)
        {
            const auto now = juce::Time::getCurrentTime();
            p->mouseDoubleClick (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at.toFloat(), juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, p, p, now, at.toFloat(), now, 2, false));
        };
        for (const auto& c : p->controls())
        {
            const int k = c.prm;
            if (c.kind == FxPanel::Kind::Extra)   // (the side chain, the impulse response: a click asks for the menu)
            {
                int asked = 0; const auto was = p->extraClick; p->extraClick = [&asked] { ++asked; };
                drag (c.cell.getCentre(), c.cell.getCentre()); p->extraClick = was;
                if (asked != 1 || ! p->extraText || p->extraText().isEmpty()) bad.add (nm + ": the button with a menu");
                continue;
            }
            if (c.kind == FxPanel::Kind::Knob)
            {
                const auto at = p->controlRect (k).getCentre();
                fx.p[k] = normToValue (effectDef (t).params[k], 0.4f);
                const float before = fx.p[k];
                drag (at, at.translated (0, -60));
                if (! (fx.p[k] > before)) bad.add (nm + ": knob " + effectDef (t).params[k].name + " does not turn up");
                drag (at, at.translated (0, 600));
                if (std::abs (fx.p[k] - effectDef (t).params[k].min) > 0.001f) bad.add (nm + ": knob " + effectDef (t).params[k].name + " does not reach its minimum");
                twice (at);
                if (std::abs (fx.p[k] - effectDef (t).params[k].def) > 0.001f) bad.add (nm + ": double-click " + effectDef (t).params[k].name);
            }
            else if (c.kind == FxPanel::Kind::Chips)
                for (int o = 0; o < (int) c.options.size(); ++o) { drag (p->controlRect (k, o).getCentre(), p->controlRect (k, o).getCentre()); if (std::abs (fx.p[k] - c.options[(size_t) o].second) > 0.001f) bad.add (nm + ": choice " + c.options[(size_t) o].first); }
            else
            {
                const auto at = p->controlRect (k).getCentre();
                drag (at, at); const float a = fx.p[k]; drag (at, at); if (! (a == 1.0f && fx.p[k] == 0.0f)) bad.add (nm + ": switch");
            }
        }
        drag (FxPanel::powerRect().getCentre(), FxPanel::powerRect().getCentre()); if (! fx.bypass || ! ed.testBypassed()) bad.add (nm + ": bypass");
        drag (FxPanel::powerRect().getCentre(), FxPanel::powerRect().getCentre()); if (fx.bypass) bad.add (nm + ": active again");
        if (p->automate) p->automate (1); if (automated != fxParamId (0, 1)) bad.add (nm + ": automate");
        resetSlot (fx, t);
        auto about = [&] (int k, float want, float tol, const char* what) { if (std::abs (fx.p[k] - want) > tol) bad.add (nm + ": picture " + what + " (" + num (fx.p[k]) + " want " + num (want) + ")"); };
        auto pt = [] (float x, float y) { return juce::Point<float> (x, y).roundToInt(); };
        using namespace fxview;
        const auto r = p->plot();
        if (t == 1) { drag (pt (r.getCentreX(), r.getCentreY()), pt (logX (1000.0f, r), yDb (12.0f, r, -36.0f, 24.0f))); about (1, 1000.0f, 25.0f, "cutoff"); about (2, 3.98f, 0.2f, "resonance"); }
        if (t == 2) { const auto a = static_cast<DelayView&> (p->display()).taps (); const float x1 = a.getX() + 24.0f + (a.getWidth() - 36.0f) / 5.0f; drag (pt (a.getCentreX(), a.getCentreY()), pt (x1 + 2.0f, a.getCentreY() - 28.0f)); about (0, 1.0f, 0.001f, "time snaps to a beat"); about (1, 0.6f, 0.02f, "feedback"); }
        if (t == 3) { const auto a = static_cast<ReverbView&> (p->display()).tail (); drag (pt (a.getX() + 150.0f, a.getCentreY()), pt (a.getX() + a.getWidth() * 0.95f, a.getCentreY() + 26.0f)); if (! (fx.p[0] > 0.65f && fx.p[1] > 0.55f)) bad.add (nm + ": picture size / damping " + num (fx.p[0]) + " " + num (fx.p[1])); }
        if (t == 4) { const auto a = static_cast<ChorusView&> (p->display()).area (); drag (pt (a.getCentreX(), a.getCentreY()), pt (a.getCentreX(), a.getCentreY() - 40.0f)); if (! (fx.p[2] > 15.0f)) bad.add (nm + ": picture delay"); drag (pt (r.getRight() - 8.0f, r.getCentreY()), pt (r.getRight() - 8.0f, r.getCentreY() - 40.0f)); if (! (fx.p[1] > 5.0f)) bad.add (nm + ": picture depth"); }
        if (t == 5) { const auto c = static_cast<DistortView&> (p->display()).shapeArea ().getCentre(); drag (c.roundToInt(), c.translated (0.0f, -45.0f).roundToInt()); about (0, 0.8f, 0.02f, "drive"); }
        if (t == 6) { const auto h = static_cast<CompressView&> (p->display()).levelArea (); drag (pt (h.getCentreX(), h.getCentreY()), pt (h.getCentreX(), yDb (-30.0f, h, -60.0f, 0.0f))); about (0, -30.0f, 0.5f, "threshold"); fx.p[0] = -18.0f;
                      const auto c = static_cast<CompressView&> (p->display()).curveArea (); auto at = [&c] (float out) { return juce::Point<float> (c.getRight(), yDb (out, c, -60.0f, 12.0f)).roundToInt(); };
                      drag (at (-13.5f), at (-9.0f)); about (1, 2.0f, 0.1f, "ratio"); about (0, -18.0f, 0.001f, "ratio leaves the threshold"); }
        if (t == 8) { const auto h = static_cast<LimiterView&> (p->display()).levelArea (); drag (pt (h.getCentreX(), h.getCentreY()), pt (h.getCentreX(), yDb (-6.0f, h, -36.0f, 12.0f))); about (1, -6.0f, 0.3f, "ceiling"); }
        if (t == 9) { drag (pt (r.getCentreX(), r.getCentreY()), pt (logX (2000.0f, r), r.getCentreY())); about (2, 2000.0f, 40.0f, "centre"); }
        if (t == 10) { drag (pt (r.getCentreX(), r.getCentreY()), pt (r.getCentreX() + 150.0f, r.getCentreY())); about (2, 0.5f, 0.02f, "delay"); }
        if (t == 11) { const auto h = static_cast<GateView&> (p->display()).histArea (); drag (pt (h.getCentreX(), h.getCentreY()), pt (h.getCentreX(), yDb (-50.0f, h, -80.0f, 0.0f))); about (0, -50.0f, 0.7f, "threshold"); }
        if (t == 12) { const auto gn = static_cast<MultiView&> (p->display()).gainArea (1).reduced (0.0f, 9.0f); drag (pt (gn.getCentreX(), gn.getCentreY()), pt (gn.getCentreX(), yDb (6.0f, gn, -12.0f, 12.0f))); about (3, 6.0f, 0.3f, "mid gain");
                       const auto l = static_cast<MultiView&> (p->display()).levelArea (2); drag (pt (l.getCentreX(), l.getCentreY()), pt (l.getCentreX(), yDb (-40.0f, l, -60.0f, 0.0f))); about (0, -40.0f, 0.7f, "threshold"); }
        if (t == 13) { const float axis = 2.0f; auto at = [&] (float s) { return juce::Point<float> (r.getX() + r.getWidth() * s / axis, r.getCentreY()).roundToInt(); };
                       drag (at (1.62f), at (1.02f)); about (1, 1.0f, 0.02f, "length"); resetSlot (fx, t); drag (at (0.02f), at (0.1f)); about (2, 100.0f, 4.0f, "pre-delay"); }
        if (t == kFxStretch) { const auto a = static_cast<StretchView&> (p->display()).timeArea (); const float span = 10.8f; drag (pt (a.getCentreX(), a.getCentreY()), pt (a.getRight() - a.getWidth() * 5.0f / span, a.getCentreY())); about (6, 5.0f, 0.1f, "catch up"); }
        // the picture of an example, then of the sound, then of the example again once nothing comes in
        resetSlot (fx, t);
        p->refresh();
        const bool wants = p->display().wantsExample();
        auto loud = [] (const FxData& d) { float m = 0.0f; for (int a = 0; a < d.count(); ++a) m = juce::jmax (m, d.out (a)); return m; };
        if (p->showsSound() || (wants != (p->data().s != nullptr)) || (wants && loud (p->data()) < 0.02f)) bad.add (nm + ": example");
        (void) p->createComponentSnapshot (p->getLocalBounds());
        const auto played = run (t, {}, sine (220.0, 0.5f), 44100);
        p->scope = [&played] { return played.p->fxScope(); };
        p->refresh();
        if (! p->showsSound() || p->data().s != played.p->fxScope()) bad.add (nm + ": does not show the sound");
        (void) p->createComponentSnapshot (p->getLocalBounds());
        for (int i = 0; i < 20; ++i) p->testTick();
        if (p->showsSound()) bad.add (nm + ": keeps showing sound that stopped");
        p->scope = [] () -> const FxScope* { return nullptr; };
        if (t == 6 && (std::abs (p->parseValue (1, "6:1") - 61.0f) > 100.0f || std::abs (p->parseValue (0, "-24 dB") + 24.0f) > 0.001f)) bad.add ("typed value");
        if (t == 1 && (std::abs (p->parseValue (1, "2.5 k") - 2500.0f) > 0.01f)) bad.add ("typed frequency");
        if (t == 2 && (std::abs (p->parseValue (1, "55 %") - 0.55f) > 0.001f)) bad.add ("typed percentage");
    }
    {   // the way from the engine to a panel: an effect on a track and one on the master record the song that plays
        auto es = std::make_unique<Song>(); Song& q = *es; ftBase (q, 16, 1);
        resetSlot (q.tracks[0].fx[0], 6); resetSlot (q.masterFx[2], 8);
        Cell c; c.note = 60; c.inst = 0; q.patterns[0].at (0, 0) = c;
        auto eh = std::make_unique<Engine> (q); eh->prepareToPlay (512, 44100.0); eh->play (0, 0);
        juce::AudioBuffer<float> buf (2, 512);
        for (int i = 0; i < 20; ++i) { buf.clear(); eh->getNextAudioBlock ({ &buf, 0, 512 }); }
        auto heard = [] (const FxScope* s) { if (s == nullptr || s->tick.load() == 0u) return false; FxData d; d.s = s; for (int a = 0; a < d.count(); ++a) if (d.in (a) > 0.01f) return true; return false; };
        if (! heard (eh->fxScope (0, 0))) bad.add ("engine: nothing from the track effect");
        if (! heard (eh->fxScope (-1, 2))) bad.add ("engine: nothing from the master effect");
        if (heard (eh->fxScope (1, 0))) bad.add ("engine: an empty slot records");
    }
    {   // ... and the effects inside a synth, for the panels of its FX page
        auto es = std::make_unique<Song>(); Song& q = *es; ftBase (q, 16, 1);
        auto& in = q.instruments[0];
        in.type = Instrument::Synth;
        const int types[2] = { 3, kFxHalftime };
        for (int s = 0; s < 2; ++s) { in.fxType[s + 1] = types[s]; for (int k = 0; k < effectDef (types[s]).numParams; ++k) in.fxP[s + 1][k] = effectDef (types[s]).params[k].def; }
        Cell c; c.note = 60; c.inst = 0; q.patterns[0].at (0, 0) = c;
        auto eh = std::make_unique<Engine> (q); eh->prepareToPlay (512, 44100.0);
        if (eh->synthFxScope (0, 1) != nullptr) bad.add ("engine: a synth effect before anything played");
        eh->play (0, 0);
        juce::AudioBuffer<float> buf (2, 512);
        for (int i = 0; i < 20; ++i) { buf.clear(); eh->getNextAudioBlock ({ &buf, 0, 512 }); }
        const FxScope* rv = eh->synthFxScope (0, 1);
        bool any = false; if (rv != nullptr) { FxData d; d.s = rv; for (int a = 0; a < d.count(); ++a) any = any || d.in (a) > 0.005f; }
        if (! any) bad.add ("engine: nothing from the reverb of the synth");
        const HalfScope* hs = eh->synthHalfScope (0, 2);
        if (hs == nullptr || hs->tick.load() == 0u) bad.add ("engine: nothing from DividedTime in the synth");
        if (const auto* none = eh->synthFxScope (0, 0); none != nullptr && none->tick.load() != 0u) bad.add ("engine: an empty synth slot records");
        if (eh->synthFxScope (1, 1) != nullptr || eh->synthFxScope (0, 7) != nullptr) bad.add ("engine: a scope for another instrument or slot");
        FxPanel panel (3, true);
        panel.get = [&in] (int k) { return in.fxP[1][k]; };
        panel.scope = [&eh] { return eh->synthFxScope (0, 1); };
        panel.setVisible (true);
        panel.refresh();
        if (! panel.showsSound()) bad.add ("the compact panel does not show the sound of the synth effect");
        eh->prepareToPlay (256, 48000.0);
        if (eh->synthFxScope (0, 1) != nullptr) bad.add ("engine: a synth effect after the audio was set up again");
    }
    hostTransport.playing = wasPlaying;
    log << "effect panels: every effect records its sound, the curves match what is heard, knobs, choices and pictures set the values" << (bad.isEmpty() ? " - ok" : " - " + bad.joinIntoString ("; ") + "  FAIL") << "\n";
}

// 0.3.158: Stretch in the sample editor (the effect window: to a new instrument, or in place of the sample)
static void ftSampleStretchTest (juce::String& log)
{
    juce::StringArray bad;
    auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 64, 1);
    auto eh = std::make_unique<Engine> (s);
    const int len = 22050;
    {
        auto& in = s.instruments[0];
        in.type = Instrument::Sampler; in.name = "Vox"; in.sampleRate = 44100.0; in.rootNote = 50; in.gain = 0.7f;
        in.sample.setSize (1, len);
        for (int i = 0; i < len; ++i) in.sample.setSample (0, i, 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * 330.0 * i / 44100.0));
        in.loopStart = 12000; in.loopEnd = 14000; in.slices = { 0, 5000, 13000, 20000 };
    }
    if (samplefx::kStretch >= (int) samplefx::defs().size() || juce::String (samplefx::defs()[(size_t) samplefx::kStretch].name) != "Stretch") bad.add ("not in the list");
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("m-track3r-stretch-test");
    dir.deleteRecursively();
    {
        SampleFxPanel p (s, *eh, 0, 0, 0, [dir] { return dir; }, "whole");
        const int plain = p.getHeight();
        p.select (samplefx::kStretch);
        if (! (p.getHeight() > plain && p.testSlider (7).isVisible())) bad.add ("the window does not show all settings");
        p.testSlider (0).setValue (4.0);
        Instrument got; juce::String name; int times = 0;
        p.onNewInstrument = [&] (Instrument in, juce::String n) { got = std::move (in); name = n; ++times; return juce::String ("ok"); };
        p.testNew();
        const int N = stretch::frameSize (44100.0, 250.0f), want = len * 4 + N / 2;
        if (times != 1 || name != "Stretch 4.0x Vox" || got.type != Instrument::Sampler || got.sample.getNumSamples() != want || got.sample.getNumChannels() != 1) bad.add ("new instrument: " + name + " " + juce::String (got.sample.getNumSamples()));
        else
        {
            if (std::abs (got.sample.getMagnitude (0, want) - 0.5f) > 0.005f || got.rootNote != 50 || got.gain != 0.7f || ! got.slices.empty() || got.loopEnd != 0) bad.add ("new instrument: level or settings");
        }
        if (s.instruments[0].sample.getNumSamples() != len || s.instruments[0].loopEnd != 14000 || s.instruments[0].slices.size() != 4) bad.add ("new instrument: the original changed");
    }
    {   // in place of a selection: what lay inside it goes, what lay behind it moves along
        SampleFxPanel p (s, *eh, 0, 10000, 15000, [dir] { return dir; }, "part");
        p.select (samplefx::kStretch);
        p.testSlider (0).setValue (3.0);
        p.testApply();
        const int N = stretch::frameSize (44100.0, 250.0f), grown = 5000 * 3 + N / 2 - 5000;
        const auto& in = s.instruments[0];
        if (in.sample.getNumSamples() != len + grown) bad.add ("apply: length " + juce::String (in.sample.getNumSamples()));
        if (in.loopStart != 0 || in.loopEnd != 0) bad.add ("apply: the loop inside the part stayed");
        if (in.slices != std::vector<int> { 0, 5000, 20000 + grown }) bad.add ("apply: slices");
        if (std::abs (in.sample.getSample (0, 100) - 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * 330.0 * 100 / 44100.0)) > 1.0e-6f) bad.add ("apply: the sound before the part changed");
        if (! juce::File (in.source).existsAsFile()) bad.add ("apply: no file");
    }
    dir.deleteRecursively();
    log << "stretch in the sample editor (new instrument, in place of a part)" << (bad.isEmpty() ? " - ok" : " - " + bad.joinIntoString ("; ") + "  FAIL") << "\n";
}

inline juce::String runFeatureTests()
{
    juce::String log;
    // ---- conditional triggers
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        ftBase (s, 16, 4);
        s.patterns[0].at (0, 0) = { 60, 0, kNone, 0, 0 };
        s.patterns[0].at (0, 0).cond = 1; // 1:2 -> passes 0 and 2
        auto a = ftRender (s, 4.2);
        log << "cond 1:2  hit on passes (want 1 0 1 0): ";
        for (int p = 0; p < 4; ++p) log << (ftRms (a, p + 0.0, p + 0.1) > 0.001f ? 1 : 0) << " ";
        s.patterns[0].at (0, 0).cond = 11; // not the first pass
        a = ftRender (s, 4.2);
        log << "\ncond not-first (want 0 1 1 1): ";
        for (int p = 0; p < 4; ++p) log << (ftRms (a, p + 0.0, p + 0.1) > 0.001f ? 1 : 0) << " ";
        for (int r = 0; r < 16; ++r) { s.patterns[0].at (r, 0) = { 60, 0, kNone, 0, 0 }; s.patterns[0].at (r, 0).prob = 50; }
        a = ftRender (s, 4.2);
        int hits = 0;
        for (int r = 0; r < 64; ++r) { const double t0 = r * 0.0625; hits += ftRms (a, t0, t0 + 0.01) > 0.001f ? 1 : 0; }
        log << "\nprob 50% over 64 rows: " << hits << " hits (want ~32, 18..46)\n";
        for (int r = 0; r < 16; ++r) s.patterns[0].at (r, 0).prob = 0;
        a = ftRender (s, 2.2);
        log << "prob 0%: rms " << ftRms (a, 0, 2) << " (want 0)\n";
    }
    // ---- morph
    {
        Pattern A (16), B (16);
        for (int r = 0; r < 16; ++r) { A.at (r, 0).note = 60 + r; B.at (r, 1).note = 40 + r; }
        log << "morph cells from A / from B at 25/50/75/100 %:";
        std::vector<Pattern> m;
        for (float x : { 0.25f, 0.5f, 0.75f, 1.0f })
        {
            m.push_back (morphPatterns (A, B, x, 7));
            int fa = 0, fb = 0;
            for (int r = 0; r < 16; ++r) { fa += m.back().at (r, 0).note >= 0; fb += m.back().at (r, 1).note >= 0; }
            log << "  " << fa << "/" << fb;
        }
        bool mono = true; // a cell that turned into B never goes back
        for (size_t i = 0; i + 1 < m.size(); ++i)
            for (int r = 0; r < 16; ++r) if (m[i].at (r, 1).note >= 0 && m[i + 1].at (r, 1).note < 0) mono = false;
        log << "\nmorph monotonic: " << (mono ? "yes" : "NO") << "\n";
    }
    // ---- history
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        ftBase (s, 16, 1);
        SongHistory h; h.reset (s);
        auto settle = [&] { for (int i = 0; i < 6; ++i) h.poll (s); };
        s.patterns[0].at (0, 0).note = 60; settle();
        s.patterns[0].at (1, 0).note = 61; s.patterns[0].at (2, 0).note = 62; settle();
        log << "history nodes after 2 edits (want 3): " << (int) h.getNodes().size() << ", labels: " << h.getNodes()[1].label << " | " << h.getNodes()[2].label << "\n";
        h.restore (s, 1);
        log << "restore node 1: cell1 note " << s.patterns[0].at (1, 0).note << " (want -1), cell0 " << s.patterns[0].at (0, 0).note << " (want 60)\n";
        s.patterns[0].at (5, 0).note = 70; settle();
        log << "branch: nodes " << (int) h.getNodes().size() << " (want 4), parent of new = " << h.getNodes().back().parent << " (want 1)\n";
        h.restore (s, 2);
        log << "restore node 2: cell2 " << s.patterns[0].at (2, 0).note << " (want 62), cell5 " << s.patterns[0].at (5, 0).note << " (want -1)\n";
    }
    // ---- slicer
    {
        juce::AudioBuffer<float> b (1, 88200);
        juce::Random rnd (5);
        for (int i = 0; i < 88200; ++i) b.setSample (0, i, (rnd.nextFloat() - 0.5f) * 0.002f);
        for (double t : { 0.0, 0.5, 1.0, 1.5 })
            for (int i = 0; i < 8000; ++i)
            {
                const int p = (int) (t * 44100) + i;
                if (p < 88200) b.setSample (0, p, b.getSample (0, p) + (rnd.nextFloat() - 0.5f) * 1.6f * std::exp (-i / 1500.0f));
            }
        const auto v = detectSlices (b, 44100.0, 0.55f, 64);
        log << "slicer detected (want 0, 0.5, 1.0, 1.5 s):";
        for (int x : v) log << " " << juce::String (x / 44100.0, 3);
        log << "\nequal 4 of 100 frames: ";
        for (int x : equalSlices (100, 4)) log << x << " ";
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        ftBase (s, 16, 1);
        Instrument in; in.type = Instrument::Sampler; in.sample = b; in.sampleRate = 44100.0; in.rootNote = 60; in.attack = 0.0f; in.gain = 1.0f; in.release = 0.01f;
        in.slices = { 0, 22050, 44100, 66150 };
        s.instruments[0] = in;
        s.patterns[0].at (0, 0) = { 62, 0, kNone, 0, 0 }; // slice 2 = 1.0 .. 1.5 s of the source
        auto a = ftRender (s, 1.2);
        log << "\nslice 2 playback rms 0-0.1s: " << ftRms (a, 0.0, 0.1) << " (loud), 0.4-0.6s: " << ftRms (a, 0.4, 0.6) << " (quiet)\n";
        s.patterns[0].at (0, 0).note = 70; // outside the slice range: silent
        a = ftRender (s, 0.5);
        log << "note outside the slice range rms: " << ftRms (a, 0, 0.5) << " (want 0)\n";
    }
    // ---- modulation: sidechain duck
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        ftBase (s, 16, 4);
        Instrument pad; pad.type = Instrument::Synth; pad.wave = Instrument::Saw; pad.attack = 0.0f; pad.sustain = 1.0f; pad.release = 0.05f; pad.gain = 0.6f;
        s.instruments.push_back (pad);
        s.tracks[1].inst = 1;
        s.tracks[0].pan = -1.0f; // the click only reaches the left channel, so the right channel measures the pad alone
        s.patterns[0].at (0, 0) = { 60, 0, kNone, 0, 0 };
        s.patterns[0].at (0, 1) = { 48, 1, kNone, 0, 0 };
        std::vector<float> r1, r2;
        ftRender (s, 1.0, {}, -1, &r1);
        ModRoute m; m.srcKind = 0; m.src = 0; m.dstTrack = 1; m.param = 0; m.amount = -1.0f; m.release = 0.3f;
        s.mods.push_back (m);
        ftRender (s, 1.0, {}, -1, &r2);
        log << "sidechain: pad right-channel rms 0.02-0.1 s after the click, plain " << ftRms (r1, 0.02, 0.1) << " vs ducked " << ftRms (r2, 0.02, 0.1)
            << "; late 0.7-0.95 s plain " << ftRms (r1, 0.7, 0.95) << " vs ducked " << ftRms (r2, 0.7, 0.95) << "\n";
        // snappy settings: attack 1 ms, release 80 ms, pump mode -> recovers quickly and does not wait for the source to ring out
        s.mods[0].attack = 0.001f; s.mods[0].release = 0.08f; s.mods[0].mode = 1;
        std::vector<float> r4; ftRender (s, 1.0, {}, -1, &r4);
        log << "snappy duck (1 ms / 80 ms): pad rms 0.003-0.012 s " << ftRms (r4, 0.003, 0.012) << " (want ~0 vs plain " << ftRms (r1, 0.003, 0.012)
            << "), 0.15-0.2 s " << ftRms (r4, 0.15, 0.2) << " (want ~plain " << ftRms (r1, 0.15, 0.2) << ")\n";
        s.mods[0].mode = 0; // follow level
        std::vector<float> r5; ftRender (s, 1.0, {}, -1, &r5);
        log << "follow duck: pad rms 0.003-0.012 s " << ftRms (r5, 0.003, 0.012) << ", 0.3-0.4 s " << ftRms (r5, 0.3, 0.4) << "\n";
        s.mods[0].mode = 1;
        s.mods[0].srcKind = 1; s.mods[0].amount = -1.0f; s.lfos[0].beats = 1.0f; s.lfos[0].shape = 3; // square LFO, 1 beat: half on, half off
        std::vector<float> r3;
        ftRender (s, 1.0, {}, -1, &r3);
        log << "lfo (square, 1 beat at 240 bpm = 0.25 s): pad rms 0.02-0.1 s " << ftRms (r3, 0.02, 0.1) << ", 0.15-0.24 s " << ftRms (r3, 0.15, 0.24) << "\n";
    }
    // ---- live mode
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        ftBase (s, 32, 1);
        s.patterns.emplace_back (32);
        double flipAt = -1.0;
        for (int q : { 2, 3, 0 })
        {
            flipAt = -1.0;
            ftRender (s, 3.0, [&] (Engine& e, double t)
            {
                e.liveQuant = q;
                if (t > 0.30 && t < 0.32) e.liveQueued = 1;
                if (flipAt < 0 && e.getLivePattern() == 1) flipAt = t;
            }, 0);
            log << "live: queued at 0.31 s with quantise " << (q == 0 ? "row" : q == 2 ? "bar" : "pattern end") << " -> switched at " << juce::String (flipAt, 2) << " s"
                << (q == 2 ? " (want 1.00)" : q == 3 ? " (want 2.00)" : " (want ~0.31)") << "\n";
        }
    }
    // ---- spectrum analyser
    {
        auto fftp = std::make_unique<SpectrumFft>();
        std::vector<float> in (SpectrumFft::N);
        float bands[SpectrumFft::kBands];
        for (float hz : { 100.0f, 1000.0f, 8000.0f })
        {
            for (int i = 0; i < SpectrumFft::N; ++i) in[(size_t) i] = 0.5f * std::sin (2.0f * juce::MathConstants<float>::pi * hz * (float) i / 44100.0f);
            fftp->analyse (in.data(), 44100.0, bands);
            int best = 0;
            for (int b = 1; b < SpectrumFft::kBands; ++b) if (bands[b] > bands[best]) best = b;
            log << "fft: 0.5 sine at " << hz << " Hz -> peak band centre " << juce::String (SpectrumFft::bandCentre (best), 0) << " Hz at " << juce::String (bands[best], 1) << " dB (want about -6)\n";
        }
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        ftBase (s, 32, 1);
        for (int r = 0; r < 32; r += 2) { s.patterns[0].at (r, 0).note = 60; s.patterns[0].at (r, 0).inst = 0; }
        float peakDb = -200.0f; int peakBand = -1;
        ftRender (s, 1.0, [&] (Engine& e, double t)
        {
            if (t > 0.5 && t < 0.52)
            {
                std::vector<float> sc (SpectrumFft::N);
                e.copyMasterScope (sc.data(), SpectrumFft::N);
                fftp->analyse (sc.data(), e.getSampleRate(), bands);
                for (int b = 0; b < SpectrumFft::kBands; ++b) if (bands[b] > peakDb) { peakDb = bands[b]; peakBand = b; }
            }
        }, 0);
        log << "master scope spectrum of the test song: peak " << juce::String (peakDb, 1) << " dB near "
            << (peakBand >= 0 ? juce::String (SpectrumFft::bandCentre (peakBand), 0) : juce::String ("?")) << " Hz\n";
    }
    // ---- chords, mutation, melody learner
    {
        log << "chord parse:";
        for (auto sym : { "Am7", "F#m", "C/E", "Bbmaj7", "Dsus4", "G7", "H" })
        {
            ChordMark m;
            log << " " << sym << "->" << (parseChord (sym, m) ? chordName (m) : juce::String ("(rejected)"));
        }
        log << "\n";
        ChordMark cMaj; parseChord ("C", cMaj);
        log << "snap C# (61) to C: " << snapToChord (61, cMaj) << " (want 60), F# (66): " << snapToChord (66, cMaj) << " (want 67), bass near E4 (64): " << chordBassNear (64, cMaj) << " (want 60)\n";
        {   // engine: a track that follows the chords plays the chord tone, not the written note
            auto freq = [] (const std::vector<float>& v)
            {
                int zc = 0; const size_t a = (size_t) (0.1 * 44100), b = (size_t) (0.45 * 44100);
                for (size_t i = a + 1; i < b; ++i) if (v[i - 1] < 0.0f && v[i] >= 0.0f) ++zc;
                return zc / 0.35;
            };
            double f[3];
            for (int mode = 0; mode < 3; ++mode)
            {
                auto sp = std::make_unique<Song>(); Song& so = *sp;
                ftBase (so, 16, 1);
                Instrument in; in.wave = Instrument::Sine; in.attack = 0.0f; in.sustain = 1.0f; in.release = 0.05f; in.gain = 0.8f;
                so.instruments.clear(); so.instruments.push_back (in);
                so.patterns[0].at (0, 0).note = 61; so.patterns[0].at (0, 0).inst = 0;
                ChordMark am; parseChord ("Am", am); am.row = 0; so.patterns[0].chords.push_back (am); // A C E
                so.tracks[0].chordMode = mode;
                f[mode] = freq (ftRender (so, 0.5));
            }
            log << "follow chords, written C#4 (277 Hz) over Am: off " << juce::String (f[0], 0) << " Hz, snap " << juce::String (f[1], 0) << " Hz (want C4 262), bass " << juce::String (f[2], 0) << " Hz (want A3 220)\n";
        }
        {   // detect + generate + save/load
            Pattern p (32);
            p.at (0, 0).note = 60; p.at (0, 1).note = 64; p.at (0, 2).note = 67;
            p.at (16, 0).note = 57; p.at (16, 1).note = 60; p.at (16, 2).note = 64;
            auto d = detectChords (p, 4, 16);
            log << "detected chords:"; for (auto& m : d) log << " " << m.row << ":" << chordName (m); log << " (want 0:C 16:Am)\n";
            Pattern q (32);
            q.chords = d;
            const int nBass = generateFromChords (q, 0, 1, CsBassBeat, 2, 0, 4);
            log << "bass-on-beat notes: " << nBass << " (want 8), first " << q.at (0, 0).note << " (C2=36), at row 16: " << q.at (16, 0).note << " (A2=45)\n";
            const int nStab = generateFromChords (q, 0, 3, CsStabs, 3, 0, 4);
            log << "stabs notes: " << nStab << " (3 voices x 3 hits x 2 chords = 18)\n";
            auto sp = std::make_unique<Song>(); Song& so = *sp;
            so.initEmpty();
            so.patterns[0].chords = d; so.tracks[2].chordMode = 2;
            juce::var v = so.toVar();
            auto s2 = std::make_unique<Song>();
            s2->fromVar (v);
            log << "save/load: chords " << (int) s2->patterns[0].chords.size() << " (want 2), chordMode of track 2: " << s2->tracks[2].chordMode << " (want 2)\n";
        }
        {   // mutation
            Pattern p (64);
            const int sc[] = { 60, 62, 64, 65, 67, 69, 71 };
            for (int r = 0; r < 64; r += 2) { p.at (r, 0).note = sc[(r / 2) % 7]; p.at (r, 0).inst = 0; p.at (r, 0).vol = 100; p.at (r, 1).note = 48; }
            MutateParams mp; mp.amount = 0.5f; mp.scale = 0; mp.root = 0; mp.rhythm = false; mp.dynamics = false; mp.seed = 7;
            mp.t0 = 0; mp.t1 = 0; mp.lock = true; mp.lr0 = 0; mp.lr1 = 15; mp.lt0 = 0; mp.lt1 = 0;
            Pattern a = p;
            const int n = mutatePattern (a, mp);
            int outScale = 0, lockedChanged = 0, otherTrack = 0;
            for (int r = 0; r < 64; ++r)
            {
                if (a.at (r, 0).note >= 0 && ! ((scaleMask (0, 0) >> (a.at (r, 0).note % 12)) & 1)) ++outScale;
                if (r < 16 && a.at (r, 0).note != p.at (r, 0).note) ++lockedChanged;
                if (a.at (r, 1).note != p.at (r, 1).note) ++otherTrack;
            }
            log << "mutate pitch only 50% (rows 0-15 protected, track 0 only): changed " << n << " (of 24 unprotected notes), notes out of scale " << outScale << " (want 0), protected rows changed " << lockedChanged << " (want 0), other track changed " << otherTrack << " (want 0)\n";
            MutateParams mr = mp; mr.pitch = false; mr.rhythm = true; mr.lock = false; mr.amount = 0.8f;
            Pattern b = p;
            mutatePattern (b, mr);
            int before = 0, after = 0;
            for (int r = 0; r < 64; ++r) { before += p.at (r, 0).note >= 0; after += b.at (r, 0).note >= 0; }
            MutateParams z = mp; z.amount = 0.0f; z.lock = false;
            Pattern c = p;
            log << "mutate rhythm 80%: notes on track 0 " << before << " -> " << after << "; amount 0 changes: " << mutatePattern (c, z) << " (want 0)\n";
            int sc2, rt2; detectKey (p, 2, sc2, rt2);
            log << "detected key of the C major test melody: " << melodyScales()[(size_t) sc2].name << " root " << pitchClassName (rt2) << " (C major or A minor family)\n";
        }
        {   // melody learner
            Pattern src (64);
            const int seq[] = { 60, 62, 64, 60, 67, 65, 64, 62 };
            const int gap[] = { 4, 4, 2, 6, 4, 4, 4, 4 };
            for (int r = 0, i = 0; r < 64; r += gap[i % 8], ++i) { src.at (r, 0).note = seq[i % 8]; src.at (r, 0).inst = 0; src.at (r, 0).vol = 110; }
            MarkovModel m; m.learn (src, 0);
            log << "learned " << m.notes << " notes, " << m.distinct() << " distinct steps, range " << m.lo << "-" << m.hi << "\n";
            Pattern dst (64);
            MarkovModel::GenParams gp; gp.order = 2; gp.temperature = 0.3f; gp.wildness = 0.0f; gp.seed = 3;
            const int n = m.generate (dst, 3, 0, gp);
            juce::String notes; int bad = 0;
            for (int r = 0; r < 64; ++r)
            {
                const int nn = dst.at (r, 3).note;
                if (nn >= 0) { notes << nn << "@" << r << " "; if (nn < 57 || nn > 70 || r % 2 != 0) ++bad; }
            }
            log << "generated " << n << " notes (order 2, predictable): " << notes.substring (0, 110) << "... out-of-range/odd-row notes " << bad << " (want 0)\n";
            gp.wildness = 0.5f; gp.temperature = 1.5f; gp.keyLock = true; gp.scale = 0; gp.rootNote = 0; gp.seed = 9;
            const int n2 = m.generate (dst, 3, 0, gp);
            int outKey = 0;
            for (int r = 0; r < 64; ++r) if (dst.at (r, 3).note >= 0 && ! ((scaleMask (0, 0) >> (dst.at (r, 3).note % 12)) & 1)) ++outKey;
            log << "wild + key lock: " << n2 << " notes, out of key " << outKey << " (want 0)\n";
        }
    }
    // ---- sample effects: every effect must give finite, audible, non-clipping output
    {
        juce::AudioBuffer<float> src (2, 22050);
        for (int i = 0; i < 22050; ++i) { const float x = 0.8f * std::sin (i * 0.05f); src.setSample (0, i, x); src.setSample (1, i, -x); }
        for (size_t fx = 0; fx < samplefx::defs().size(); ++fx)
        {
            std::array<float, samplefx::kParams> v {}; const auto& d = samplefx::defs()[fx];
            for (size_t k = 0; k < d.p.size(); ++k) v[k] = (float) d.p[k].def;
            auto r = samplefx::render ((int) fx, v, src, 44100.0);
            bool finite = true; for (int c = 0; c < r.getNumChannels(); ++c) for (int i = 0; i < r.getNumSamples(); ++i) if (! std::isfinite (r.getSample (c, i))) finite = false;
            const float pk = r.getMagnitude (0, r.getNumSamples());
            log << "fx " << d.name << ": len " << r.getNumSamples() << ", peak " << juce::String (pk, 2) << (finite && pk > 0.01f && pk <= 1.0f ? "" : "  FAIL") << "\n";
        }
    }
    // ---- an edited sample keeps its edit when the song is saved and loaded again
    {
        Instrument a; a.loadSource ("builtin:kick");
        const int n0 = a.sample.getNumSamples();
        const float p0 = a.sample.getMagnitude (0, n0);
        a.sample.applyGain (0.25f); a.sampleEdited = true;
        const auto back = Song::instrumentFromVar (Song::instrumentToVar (a, true));
        const float p1 = back.sample.getMagnitude (0, back.sample.getNumSamples());
        Instrument b; b.loadSource ("builtin:kick");
        const auto back2 = Song::instrumentFromVar (Song::instrumentToVar (b, true));
        const float p2 = back2.sample.getMagnitude (0, back2.sample.getNumSamples());
        log << "edited sample after save/load: peak " << juce::String (p1, 3) << " (want ~" << juce::String (p0 * 0.25f, 3) << "), untouched " << juce::String (p2, 3) << " (want " << juce::String (p0, 3) << ")"
            << (std::abs (p1 - p0 * 0.25f) < 0.02f && std::abs (p2 - p0) < 0.02f && back.sampleEdited ? "" : "  FAIL") << "\n";
    }
    // ---- keep length: a sample played an octave up lasts as long as the original (and sounds an octave higher); without it, half as long
    {
        for (int keep = 0; keep < 2; ++keep)
        {
            Song so; so.initEmpty();
            Instrument in; in.type = Instrument::Sampler; in.sampleRate = 44100.0; in.rootNote = 60; in.keepLength = keep == 1;
            in.sample.setSize (1, 44100);
            for (int i = 0; i < 44100; ++i) in.sample.setSample (0, i, 0.6f * std::sin (juce::MathConstants<float>::twoPi * 220.0f * (float) i / 44100.0f));
            so.instruments.push_back (std::move (in));
            const int ii = (int) so.instruments.size() - 1;
            auto out = ftRender (so, 1.2, [&] (Engine& e, double t) { if (t < 0.001) e.previewNote (0, ii, 72); });
            auto rms = [&] (double a0, double a1) { double sum = 0; int n = 0; for (int i = (int) (a0 * 44100); i < (int) (a1 * 44100) && i < (int) out.size(); ++i, ++n) sum += out[(size_t) i] * out[(size_t) i]; return std::sqrt (sum / juce::jmax (1, n)); };
            int zc = 0; for (int i = (int) (0.2 * 44100) + 1; i < (int) (0.6 * 44100); ++i) if ((out[(size_t) i - 1] < 0) != (out[(size_t) i] < 0)) ++zc;
            const double hz = zc / 2.0 / 0.4;
            const double late = rms (0.8, 0.95);
            const bool ok = keep == 1 ? (std::abs (hz - 440.0) < 25.0 && late > 0.5 * rms (0.1, 0.15)) : (late < 0.01);
            log << "keep length " << (keep ? "on" : "off") << ": " << juce::String (hz, 0) << " Hz, rms @0.1/0.3/0.5/0.7/0.9 s: " << juce::String (rms (0.1, 0.15), 2) << " " << juce::String (rms (0.3, 0.35), 2) << " " << juce::String (rms (0.5, 0.55), 2) << " " << juce::String (rms (0.7, 0.75), 2) << " " << juce::String (rms (0.9, 0.95), 2) << ", late " << juce::String (late, 3) << (ok ? "" : "  FAIL") << "\n";
        }
    }
    ftMpeTest (log);
    ftSynthAutoTest (log);
    ftSynthLayerAutoTest (log);
    ftWaveHeadTest (log);
    ftSampleEditTest (log);
    ftLoopModeTest (log);
    ftEnvScreenTest (log);
    ftSliceScreenTest (log);
    ftLumenThemesTest (log);
    ftRowScaleTest (log);
    ftGrooveCpuTest (log);
    ftBeatFeelTest (log);
    ftMt2ImportTest (log);
    ftPluginListTest (log);
    ftMixerSlotTest (log);
    ftFxCommandsTest (log);
    ftFloatWinTest (log);
    ftInstanceTest (log);
    ftFingerprintTest (log);
    ftFattenTest (log);
    ftVocalSliceTest (log);
    ftTempoTest (log);
    pitchEditTest (log);
    ftMetronomeTest (log);
    ftRhythmTest (log);
    ftNewTests148 (log);
    ftNewEffectsTest (log);
    ftMixGroupsTest (log);
    ftStereoMeterTest (log);
    ftRouteFaderTest (log);
    ftHalftimeStretchTest (log);
    ftFxPanelsTest (log);
    ftSampleStretchTest (log);
    ftPluginTrackBarTest (log);
    ftTrackBarMoreTest (log);
    // ---- AZERTY: the top-row keys give digits without Shift
    {
        const juce::ModifierKeys none, shift (juce::ModifierKeys::shiftModifier);
        const int a = digitKeyValue (juce::KeyPress ('2', none, 0xe9), 1);                 // the key labelled 2 / e-acute, by key code
        const int b = digitKeyValue (juce::KeyPress (0, none, 0xa7), 1);                   // Belgian section sign = 6, by symbol
        const int c = digitKeyValue (juce::KeyPress ('1', shift, '1'), 1);
        const int d = digitKeyValue (juce::KeyPress ('2', none, '2'), 0);                  // QWERTY: untouched (-1, the normal path handles it)
        const int e = digitKeyValue (juce::KeyPress (0, none, 0xe0), 1);                   // a-grave = 0
        log << "azerty digits: " << a << " " << b << " " << c << " " << d << " " << e << " (want 2 6 1 -1 0)" << ((a == 2 && b == 6 && c == 1 && d == -1 && e == 0) ? "" : "  FAIL") << "\n";
    }
    // ---- the notepad is saved with the song
    {
        Song n1; n1.initEmpty(); n1.notes = juce::String ("Idea: bridge in D minor") + juce::String::charToString (10) + "TODO: vocals";
        Song n2; n2.initEmpty(); n2.applyMeta (n1.metaToVar());
        Song n3; n3.initEmpty(); n3.applyMeta (Song().metaToVar());
        log << "notes round trip: " << (n2.notes == n1.notes ? "ok" : "FAIL") << ", empty stays empty: " << (n3.notes.isEmpty() ? "ok" : "FAIL") << "\n";
    }
    // ---- 32-bit plug-ins through the bridge program: scan, load, parameter, MIDI, audio, state (needs test32.dll + the bridge next to the exe)
    {
        const auto dll = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile ("test32.dll");
        if (! dll.existsAsFile()) log << "32-bit bridge: skipped (no test32.dll)\n";
        else
        {
            vst2::Format fmt;
            juce::OwnedArray<juce::PluginDescription> found;
            fmt.findAllTypesForFile (found, dll.getFullPathName());
            bool scanned = found.size() == 1 && found[0]->name == "Test32", audioOk = false, paramOk = false, stateOk = false, textOk = false, midiOk = false;
            float first = 0.0f;
            if (scanned)
            {
                auto m = std::make_unique<vst2::Module>();
                juce::String err;
                if (m->open (dll, &vst2::Instance::hostCallback, err))
                {
                    vst2::Instance inst (std::move (m), *found[0]);
                    inst.prepareToPlay (44100.0, 256);
                    auto& ps = inst.getParameters();
                    if (ps.size() == 1)
                    {
                        ps[0]->setValue (1.0f);
                        paramOk = std::abs (ps[0]->getValue() - 1.0f) < 1.0e-6f;
                        textOk = ps[0]->getName (32) == "Gain" && ps[0]->getText (0.0f, 32).startsWith ("full");
                    }
                    juce::AudioBuffer<float> b (2, 256);
                    for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) b.setSample (c, i, 0.5f);
                    juce::MidiBuffer mb;
                    inst.processBlock (b, mb);
                    audioOk = std::abs (b.getSample (0, 100) - 0.5f) < 1.0e-5f;                    // gain 1: out = in
                    juce::MidiBuffer mb2; mb2.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 10);
                    for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) b.setSample (c, i, 0.5f);
                    inst.processBlock (b, mb2);
                    first = b.getSample (1, 100);
                    midiOk = std::abs (first - 0.75f) < 1.0e-5f;                                    // note held: + 0.25
                    juce::MemoryBlock st; inst.getStateInformation (st);
                    stateOk = st.getSize() == 17 && std::memcmp ((const char*) st.getData() + 1, "chunk-ok", 8) == 0;
                    ps[0]->setValue (0.2f);
                    inst.setStateInformation (st.getData(), (int) st.getSize());
                }
            }
            const bool ok = scanned && paramOk && textOk && audioOk && midiOk && stateOk;
            log << "32-bit bridge: scan " << (scanned ? "ok" : "FAIL") << ", param " << (paramOk ? "ok" : "FAIL") << ", name/text " << (textOk ? "ok" : "FAIL")
                << ", audio " << (audioOk ? "ok" : "FAIL") << ", midi " << (midiOk ? "ok" : "FAIL") << " (" << juce::String (first, 3) << "), state " << (stateOk ? "ok" : "FAIL") << (ok ? "" : "  FAIL") << "\n";
        }
    }
    // ---- plug-in identity: the same plug-in on two machines (other file path) is recognised, the path never travels
    {
        PluginRef a;
        a.name = "Serum";
        a.desc = "<PLUGIN name=\"Serum\" descriptiveName=\"Serum\" format=\"VST3\" manufacturer=\"Xfer Records\" version=\"1.3\" file=\"C:\\Plugins\\Serum.vst3\" uniqueId=\"1\" uid=\"abc123\"/>";
        PluginRef b = a;
        b.desc = b.desc.replace ("C:\\Plugins\\Serum.vst3", "D:\\VST3\\Xfer\\Serum.vst3");
        PluginRef w; w.name = a.name; w.desc = pluginSyncDesc (a); w.remote = true;
        const bool sameId = pluginIdent (a) == pluginIdent (b) && pluginIdent (a) == pluginIdent (w);
        const bool noPath = ! w.desc.contains ("file=") && ! w.desc.contains ("Plugins") && w.desc.contains ("abc123") && ! w.canLoad() && a.canLoad();
        PluginRef c = a; c.name = "Massive"; c.desc = c.desc.replace ("abc123", "zzz999");
        const bool differs = pluginIdent (a) != pluginIdent (c);
        log << "plug-in identity: same across paths " << (sameId ? "ok" : "FAIL") << ", sync copy has no path and cannot be loaded " << (noPath ? "ok" : "FAIL")
            << ", other plug-in differs " << (differs ? "ok" : "FAIL") << (sameId && noPath && differs ? "" : "  FAIL") << "\n";
    }
    // ---- plug-in categories: from the VST3 sub-category, else from the name; a category set by hand wins
    {
        auto mk = [] (const char* name, const char* cat, bool inst) { juce::PluginDescription d; d.name = name; d.category = cat; d.isInstrument = inst; d.pluginFormatName = "VST3"; d.fileOrIdentifier = name; return d; };
        const bool autoOk = autoPluginCategory (mk ("ValhallaRoom", "Fx|Reverb", false)) == "Reverb" && autoPluginCategory (mk ("Pro-C 2", "Fx|Dynamics", false)) == "Dynamics"
                         && autoPluginCategory (mk ("Battery 4", "Synth", true)) == "Drums" && autoPluginCategory (mk ("Serum", "Instrument|Synth", true)) == "Synth"
                         && autoPluginCategory (mk ("Tape Echo", "Effect", false)) == "Delay" && autoPluginCategory (mk ("Thing", "Effect", false)) == "Other"
                         && autoPluginCategory (mk ("Addictive Keys", "Synth", true)) == "Piano & keys";
        const auto d = mk ("Thing", "Effect", false);
        const auto saved = Config::get().pluginCats;
        Config::get().pluginCats.set (d.createIdentifierString(), "My favourites");
        const bool ownOk = pluginCategory (d) == "My favourites";
        Config::get().pluginCats = saved;
        const bool backOk = pluginCategory (d) == "Other";
        log << "plug-in categories: automatic " << (autoOk ? "ok" : "FAIL") << ", set by hand " << (ownOk ? "ok" : "FAIL") << ", back to automatic " << (backOk ? "ok" : "FAIL")
            << (autoOk && ownOk && backOk ? "" : "  FAIL") << "\n";
    }
    // ---- co-op: a plug-in instrument that only the other player owns becomes a placeholder; sound and path stay with the owner
    {
        Song A, B;
        A.initEmpty(); B.initEmpty();
        A.instruments.clear(); B.instruments.clear();
        A.instruments.push_back (Instrument {});
        {
            auto& pi = A.instruments[0];
            pi.type = Instrument::Plugin; pi.name = "Serum lead"; pi.owner = "Anna";
            pi.plugin.name = "Serum";
            pi.plugin.desc = "<PLUGIN name=\"Serum\" format=\"VST3\" manufacturer=\"Xfer Records\" version=\"1.3\" file=\"C:\\Plugins\\Serum.vst3\" uid=\"abc123\"/>";
            const char bytes[4] = { 1, 2, 3, 4 };
            pi.plugin.state.append (bytes, 4);
        }
        A.instruments.push_back (ftClick());
        A.instruments[1].frozen = true; A.instruments[1].owner = "Anna"; A.instruments[1].name = "Freeze: Track 02";
        A.tracks[2].freezeInst = 1; A.tracks[2].freezeHash = 0x1234abcd5678ef01ull;
        B.instruments.push_back (Instrument {});   // Ben has a plain synth in slot 0 and does not own Serum
        CoopSession ca (A), cb (B);
        ca.testSetName ("Anna"); cb.testSetName ("Ben");
        cb.testApplyPatch (ca.testBuildPatch());
        const auto& bi = B.instruments[0];
        const bool placeholder = bi.type == Instrument::Plugin && bi.plugin.remote && ! bi.plugin.canLoad() && bi.name == "Serum lead" && bi.owner == "Anna"
                                 && ! bi.plugin.desc.contains ("file=") && bi.plugin.state.getSize() == 4 && pluginIdent (bi.plugin) == pluginIdent (A.instruments[0].plugin);
        const bool frozenOk = B.instruments.size() == 2 && B.instruments[1].frozen && B.instruments[1].sample.getNumSamples() == 200
                              && B.tracks[2].freezeInst == 1 && B.tracks[2].freezeHash == 0x1234abcd5678ef01ull;
        auto back = cb.testBuildPatch();                       // Ben sends everything back: no sound state (not his), no path
        const auto plugBack = back["comps"]["i0"]["plugin"];
        const bool noStateBack = ! plugBack.hasProperty ("state") && ! plugBack["desc"].toString().contains ("file=");
        ca.testApplyPatch (back);
        const auto& ai = A.instruments[0];
        const bool ownerKeeps = ai.type == Instrument::Plugin && ! ai.plugin.remote && ai.plugin.canLoad() && ai.plugin.desc.contains ("C:\\Plugins\\Serum.vst3")
                                && ai.plugin.state.getSize() == 4 && ((const char*) ai.plugin.state.getData())[3] == 4;
        log << "co-op plug-in placeholder: " << (placeholder ? "ok" : "FAIL") << ", frozen track + audio synced " << (frozenOk ? "ok" : "FAIL")
            << ", guest sends no state/path " << (noStateBack ? "ok" : "FAIL") << ", owner keeps path+state " << (ownerKeeps ? "ok" : "FAIL")
            << (placeholder && frozenOk && noStateBack && ownerKeeps ? "" : "  FAIL") << "\n";
        // saving and loading keeps the freeze link
        Song C;
        const bool loaded = C.fromVar (A.toVar());
        log << "freeze link save/load: " << (loaded && C.tracks[2].freezeInst == 1 && C.tracks[2].freezeHash == 0x1234abcd5678ef01ull && C.instruments[1].frozen ? "ok" : "FAIL") << "\n";
    }
    // ---- freeze: every note of a frozen track plays the slice recorded for it (same sound as live, also after notes were moved / added)
    {
        auto build = [] (Song& s)
        {
            ftBase (s, 32, 2);                                          // 2 passes of 32 rows at 16 rows/s = 4 s
            for (int r = 0; r < 32; r += 4) { s.patterns[0].at (r, 0).note = 60 + (r % 12); s.patterns[0].at (r, 0).inst = 0; }
            s.tracks[0].vol = 0.8f;
        };
        auto edit = [] (Song& s)                                        // move the note of row 8 to row 10, add a pitch that exists (64) at row 2, remove row 20
        {
            auto& p = s.patterns[0];
            p.at (10, 0) = p.at (8, 0); p.at (8, 0) = Cell {};
            p.at (2, 0).note = 64; p.at (2, 0).inst = 0;
            p.at (20, 0) = Cell {};
        };
        auto play = [] (Song& s, int order, int row, bool useFrozen, double secs)
        {
            return ftRender (s, secs, [order, row, useFrozen] (Engine& e, double t)
            {
                if (t < 0.001) { e.play (order, row); e.setFrozenUse (0, useFrozen); }
            });
        };
        auto liveH = std::make_unique<Song>(), fzH = std::make_unique<Song>(), fzEditH = std::make_unique<Song>(), liveEditH = std::make_unique<Song>();   // songs are big: keep them off the stack
        Song& live = *liveH; build (live);
        // record the lane the way MainComponent::freezeTrack does
        std::vector<float> tapL, tapR;
        std::vector<Engine::FrozenTrig> trig;
        {
            auto eh = std::make_unique<Engine> (live);
            Engine& e = *eh;
            e.prepareToPlay (512, 44100.0);
            e.tapTrack = 0; e.play (0, 0);
            juce::AudioBuffer<float> buf (2, 512);
            for (int i = 0; i < 400; ++i) { buf.clear(); juce::AudioSourceChannelInfo info (&buf, 0, 512); e.getNextAudioBlock (info); }
            tapL = e.tap[0]; tapR = e.tap[1]; trig = e.trigLog;
        }
        auto fs = buildFreezeSlices (tapL, tapR, trig);
        const int numSlices = (int) fs.slices.size(), numNotes = (int) fs.map.size(), sliceFrames = fs.sample.getNumSamples();
        Song& fz = *fzH; Song& fzEdit = *fzEditH; Song& liveEdit = *liveEditH;
        for (auto* s : { &fz, &fzEdit })
        {
            build (*s);
            Instrument in; in.type = Instrument::Sampler; in.frozen = true; in.sampleRate = 44100.0; in.gain = 0.8f;
            in.sample.makeCopyOf (fs.sample);
            in.sample.applyGain (0.5f);                                // half level: proves the slices replace the notes
            in.slices = fs.slices; in.freezeMap = fs.map;
            s->instruments.push_back (std::move (in));
            s->tracks[0].freezeInst = 1;
        }
        build (liveEdit); edit (liveEdit); edit (fzEdit);
        auto relErr = [] (const std::vector<float>& frozenOut, const std::vector<float>& liveOut)
        {
            double num = 0.0, den = 0.0;
            for (size_t i = 0; i < juce::jmin (frozenOut.size(), liveOut.size()); ++i) { const double d = (double) frozenOut[i] - 0.5 * (double) liveOut[i]; num += d * d; den += (0.5 * (double) liveOut[i]) * (0.5 * (double) liveOut[i]); }
            return den > 0.0 ? std::sqrt (num / den) : 9.0;
        };
        const auto liveA = play (live, 0, 0, false, 4.0), frozenA = play (fz, 0, 0, true, 4.0);
        const auto liveB = play (live, 1, 8, false, 1.8), frozenB = play (fz, 1, 8, true, 1.8);
        const auto liveE = play (liveEdit, 0, 0, false, 4.0), frozenE = play (fzEdit, 0, 0, true, 4.0);
        const auto frozenOff = play (fz, 0, 0, false, 4.0);                // flag off: the notes play again (full level)
        const double eA = relErr (frozenA, liveA), eB = relErr (frozenB, liveB), eE = relErr (frozenE, liveE);
        const float levelOn = ftRms (frozenA, 0.0, 3.5), levelLive = ftRms (liveA, 0.0, 3.5), levelOff = ftRms (frozenOff, 0.0, 3.5);
        const bool slicesOk = numSlices == 8 && numNotes == 8 && sliceFrames > 0 && sliceFrames < (int) tapL.size();   // 8 distinct cells; the second pass adds no audio
        const bool ok = slicesOk && levelLive > 0.001f && eA < 0.08 && eB < 0.08 && eE < 0.08 && std::abs (levelOn - 0.5f * levelLive) < 0.1f * levelLive && std::abs (levelOff - levelLive) < 0.05f * levelLive;
        log << "freeze slices: " << numNotes << " notes in " << numSlices << " slices (want 8 in 8), " << juce::String ((double) sliceFrames / 44100.0, 2) << " s stored of " << juce::String ((double) tapL.size() / 44100.0, 2)
            << " s; replay error from the start " << juce::String (eA, 3) << ", from order 1 row 8 " << juce::String (eB, 3) << ", after moving / adding / removing notes " << juce::String (eE, 3)
            << " (want < 0.08), level frozen/live " << juce::String (levelOn / juce::jmax (1.0e-9f, levelLive), 2) << " (want 0.50), flag off " << juce::String (levelOff / juce::jmax (1.0e-9f, levelLive), 2) << " (want 1.00)" << (ok ? "" : "  FAIL") << "\n";
    }
    // ---- advanced synth: wavetable and granular engines, FM, glide, lo-fi, and their save format
    {
        auto render = [] (std::function<void (Instrument&)> setup, bool twoNotes = false)
        {
            auto sp = std::make_unique<Song>(); Song& s = *sp;
            ftBase (s, 16, 4);
            Instrument pad; pad.type = Instrument::Synth; pad.wave = Instrument::Saw; pad.attack = 0.0f; pad.sustain = 1.0f; pad.release = 0.05f; pad.gain = 0.6f;
            setup (pad);
            s.instruments.push_back (pad);
            s.tracks[1].inst = 1;
            s.patterns[0].at (0, 1) = { 48, 1, kNone, 0, 0 };
            if (twoNotes) s.patterns[0].at (4, 1) = { 60, 1, kNone, 0, 0 };
            return ftRender (s, 1.0);
        };
        auto diff = [] (const std::vector<float>& a, const std::vector<float>& b)
        {
            double d = 0.0;
            for (size_t i = 0; i < a.size() && i < b.size(); ++i) d += std::abs (a[i] - b[i]);
            return d / (double) juce::jmax ((size_t) 1, a.size());
        };
        auto finite = [] (const std::vector<float>& a) { for (float x : a) if (! std::isfinite (x) || std::abs (x) > 8.0f) return false; return true; };
        const auto classic = render ([] (Instrument&) {});
        const auto classic2 = render ([] (Instrument&) {});
        juce::String wtLine;
        bool wtOk = true;
        for (int t = 0; t < SynthTables::kTables; ++t)
        {
            const auto a = render ([t] (Instrument& i) { i.engine = 1; i.wtTable = t; i.wtPos = 0.5f; });
            const float r = ftRms (a, 0.05, 0.5);
            wtLine << juce::String (r, 3) << " ";
            wtOk = wtOk && r > 0.01f && finite (a);
        }
        const auto wtMove = render ([] (Instrument& i) { i.engine = 1; i.wtTable = 2; i.wtPos = 0.0f; i.wtEnv = 1.0f; i.wtWarpMode = 2; i.wtWarp = 0.6f; i.uniVoices = 5; i.uniDetune = 20.0f; });
        const auto wtStill = render ([] (Instrument& i) { i.engine = 1; i.wtTable = 2; i.wtPos = 0.0f; });
        const bool wtAll = wtOk && diff (wtMove, wtStill) > 0.005 && finite (wtMove) && diff (classic, classic2) == 0.0;
        log << "wavetable engine: level of the 12 tables " << wtLine << "(want all > 0.01), envelope + sync warp + unison change the sound by " << juce::String (diff (wtMove, wtStill), 4)
            << " (want > 0.005), classic render repeatable " << (diff (classic, classic2) == 0.0 ? "yes" : "no") << (wtAll ? "" : "  FAIL") << "\n";

        juce::String grLine;
        bool grOk = true;
        for (int t = 0; t <= SynthTables::kTextures; ++t)    // 0 = own sample (none loaded here: falls back to the first texture)
        {
            const auto a = render ([t] (Instrument& i) { i.engine = 2; i.grSource = t; i.grSpray = 0.3f; i.grPitch = 0.2f; i.grReverse = 0.3f; i.grScan = 0.5f; i.grShape = t % 5; });
            const float r = ftRms (a, 0.1, 0.9);
            grLine << juce::String (r, 3) << " ";
            grOk = grOk && r > 0.003f && finite (a);
        }
        const auto grOwn = render ([] (Instrument& i)
        {
            i.engine = 2; i.grSource = 0; i.sampleRate = 44100.0; i.sample.setSize (1, 22050);
            for (int k = 0; k < 22050; ++k) i.sample.setSample (0, k, 0.8f * std::sin (k * 0.05f));
        });
        const bool grAll = grOk && ftRms (grOwn, 0.1, 0.9) > 0.01f && finite (grOwn);
        log << "granular engine: level with own sample missing / 4 textures " << grLine << "(want all > 0.003), with a loaded sample " << juce::String (ftRms (grOwn, 0.1, 0.9), 3)
            << " (want > 0.01)" << (grAll ? "" : "  FAIL") << "\n";

        // ---- granular extras: every new control changes the sound, nothing blows up, and the settings survive save / load
        {
            auto base = [] (Instrument& i) { i.engine = 2; i.grSource = 1; i.grScan = 0.5f; i.grDensity = 40.0f; i.grSize = 120.0f; };
            const auto g0 = render (base), g0b = render (base);
            struct V { const char* name; std::function<void (Instrument&)> set; };
            const std::vector<V> vars {
                { "tune", [] (Instrument& i) { i.grTune = 7.0f; } }, { "key", [] (Instrument& i) { i.grKey = 0.0f; i.grTune = 5.0f; } },
                { "harmony", [] (Instrument& i) { i.grHarmMode = 3; i.grHarm = 0.8f; } }, { "size jit", [] (Instrument& i) { i.grSizeJit = 0.8f; } },
                { "time jit", [] (Instrument& i) { i.grTimeJit = 0.9f; } }, { "level jit", [] (Instrument& i) { i.grAmpJit = 0.9f; } },
                { "ping-pong", [] (Instrument& i) { i.grScanMode = 1; i.grRange = 0.05f; i.grScan = 2.0f; } }, { "once", [] (Instrument& i) { i.grScanMode = 2; i.grRange = 0.02f; i.grScan = 2.0f; } },
                { "pos env", [] (Instrument& i) { i.grPosEnv = 0.8f; i.grPosEnvTime = 0.3f; } }, { "sync", [] (Instrument& i) { i.grSync = 3; } },
                { "big", [] (Instrument& i) { i.grSize = 1000.0f; i.grDensity = 200.0f; } },
                { "layers", [] (Instrument& i) { i.grLayers = 4; i.grDetune = 30.0f; } }, { "bend", [] (Instrument& i) { i.grBend = -1.0f; } },
                { "tone", [] (Instrument& i) { i.grTone = 0.2f; i.grToneJit = 0.5f; } }, { "wander", [] (Instrument& i) { i.grWander = 1.0f; i.grWanderRate = 8.0f; } },
                { "lfo size", [] (Instrument& i) { i.lfo2Target = 5; i.lfo2Depth = 1.0f; i.lfo2Rate = 4.0f; } },
                { "lfo density", [] (Instrument& i) { i.lfo2Target = 6; i.lfo2Depth = 1.0f; i.lfo2Rate = 4.0f; } } };
            juce::String bad;
            for (auto& v : vars)
            {
                const auto a = render ([&] (Instrument& i) { base (i); v.set (i); });
                if (! (diff (a, g0) > 0.0005 && finite (a) && ftRms (a, 0.1, 0.9) > 0.002f)) bad << v.name << " ";
            }
            Instrument a; a.type = Instrument::Synth; a.engine = 2;
            a.grTune = -5.0f; a.grKey = 0.3f; a.grHarmMode = 4; a.grHarm = 0.4f; a.grSizeJit = 0.2f; a.grTimeJit = 0.6f; a.grAmpJit = 0.1f; a.grScanMode = 2; a.grRange = 0.25f;
            a.grPosEnv = -0.5f; a.grPosEnvTime = 2.0f; a.grSync = 4;
            a.grLayers = 3; a.grDetune = 22.0f; a.grBend = 0.5f; a.grTone = 0.6f; a.grToneJit = 0.25f; a.grWander = 0.75f; a.grWanderRate = 2.5f; a.lfo2Target = 6;
            const auto b = Song::instrumentFromVar (juce::JSON::parse (juce::JSON::toString (Song::instrumentToVar (a, true, false))));
            const bool kept = b.grTune == a.grTune && b.grKey == a.grKey && b.grHarmMode == 4 && b.grHarm == a.grHarm && b.grSizeJit == a.grSizeJit && b.grTimeJit == a.grTimeJit
                              && b.grAmpJit == a.grAmpJit && b.grScanMode == 2 && b.grRange == a.grRange && b.grPosEnv == a.grPosEnv && b.grPosEnvTime == a.grPosEnvTime && b.grSync == 4
                              && b.grLayers == 3 && b.grDetune == a.grDetune && b.grBend == a.grBend && b.grTone == a.grTone && b.grToneJit == a.grToneJit
                              && b.grWander == a.grWander && b.grWanderRate == a.grWanderRate && b.lfo2Target == 6;
            const bool rep = diff (g0, g0b) == 0.0;
            log << "granular extras: " << (int) vars.size() << " new controls change the sound " << (bad.isEmpty() ? juce::String ("ok") : "FAIL (" + bad.trim() + ")")
                << ", 20 settings " << (kept ? "kept" : "LOST") << " over save / load, plain grains repeatable " << (rep ? "yes" : "no")
                << (bad.isEmpty() && kept && rep ? "" : "  FAIL") << "\n";
        }

        // ---- wavetable extras + additive engine: every new control changes the sound, nothing blows up, settings survive save / load
        {
            struct V { const char* name; std::function<void (Instrument&)> set; };
            auto check = [&] (std::function<void (Instrument&)> base, const std::vector<V>& vars)
            {
                const auto b0 = render (base);
                juce::String bad;
                if (! (finite (b0) && ftRms (b0, 0.05, 0.5) > 0.01f)) bad << "base ";
                for (auto& v : vars)
                {
                    const auto a = render ([&] (Instrument& i) { base (i); v.set (i); });
                    if (! (diff (a, b0) > 0.0005 && finite (a) && ftRms (a, 0.05, 0.5) > 0.003f)) bad << v.name << " ";
                }
                return bad;
            };
            auto wtBase = [] (Instrument& i) { i.engine = 1; i.wtTable = 2; i.wtPos = 0.4f; i.uniVoices = 3; i.uniDetune = 15.0f; };
            const auto wtBad = check (wtBase, {
                { "layer B", [] (Instrument& i) { i.wtTableB = 5; i.wtPosB = 0.8f; i.wtMixB = 0.6f; } }, { "spread", [] (Instrument& i) { i.wtSpread = 1.0f; } },
                { "stepped", [] (Instrument& i) { i.wtStep = 1; i.wtPos = 0.45f; } }, { "fold", [] (Instrument& i) { i.wtFold = 0.7f; } },
                { "key", [] (Instrument& i) { i.wtKey = 1.0f; i.octave = 2; i.wtPos = 0.2f; } }, { "random", [] (Instrument& i) { i.wtRand = 1.0f; } },
                { "mirror", [] (Instrument& i) { i.wtWarpMode = 5; i.wtWarp = 0.5f; } }, { "feedback", [] (Instrument& i) { i.wtWarpMode = 6; i.wtWarp = 0.8f; } },
                { "table 9", [] (Instrument& i) { i.wtTable = 8; } }, { "table 10", [] (Instrument& i) { i.wtTable = 9; } },
                { "table 11", [] (Instrument& i) { i.wtTable = 10; } }, { "table 12", [] (Instrument& i) { i.wtTable = 11; } },
                { "bend -", [] (Instrument& i) { i.wtWarpMode = 7; i.wtWarp = 0.6f; } }, { "pulse width", [] (Instrument& i) { i.wtWarpMode = 8; i.wtWarp = 0.6f; } },
                { "asym", [] (Instrument& i) { i.wtWarpMode = 9; i.wtWarp = 0.6f; } }, { "flip", [] (Instrument& i) { i.wtWarpMode = 10; i.wtWarp = 0.4f; } },
                { "FM from B", [] (Instrument& i) { i.wtWarpMode = 11; i.wtWarp = 0.7f; i.wtTableB = 5; } }, { "AM from B", [] (Instrument& i) { i.wtWarpMode = 12; i.wtWarp = 0.7f; i.wtTableB = 5; } },
                { "RM from B", [] (Instrument& i) { i.wtWarpMode = 13; i.wtWarp = 0.7f; i.wtTableB = 5; } },
                { "warp 2", [] (Instrument& i) { i.wtWarpMode = 1; i.wtWarp = 0.5f; i.wtWarpMode2 = 2; i.wtWarp2 = 0.5f; } },
                { "phase", [] (Instrument& i) { i.wtPhase = 0.5f; i.uniVoices = 1; } }, { "stack octave", [] (Instrument& i) { i.uniStack = 1; } },
                { "stack 5th", [] (Instrument& i) { i.uniStack = 2; } }, { "16 voices", [] (Instrument& i) { i.uniVoices = 16; } },
                { "user table", [] (Instrument& i) { std::vector<float> s ((size_t) SynthTables::kFrames * SynthTables::kSize); for (size_t k = 0; k < s.size(); ++k) s[k] = (k % 2048) < 300 ? 1.0f : -0.2f; i.wtUser = SynthTables::buildUser ("t", s); i.wtTable = SynthTables::kUser; } } });
            auto adBase = [] (Instrument& i) { i.engine = 3; };
            const auto adBad = check (adBase, {
                { "partials", [] (Instrument& i) { i.adPartials = 4; } }, { "bright", [] (Instrument& i) { i.adBright = 0.1f; } },
                { "odd", [] (Instrument& i) { i.adOddEven = -1.0f; } }, { "stretch", [] (Instrument& i) { i.adStretch = 0.8f; } },
                { "fat off", [] (Instrument& i) { i.adFat = 0.0f; } }, { "peak", [] (Instrument& i) { i.adPeakAmt = 0.9f; i.adPeak = 0.5f; } },
                { "damp", [] (Instrument& i) { i.adDamp = 0.8f; } }, { "shimmer", [] (Instrument& i) { i.adShimmer = 1.0f; i.adShimRate = 6.0f; } },
                { "bright env", [] (Instrument& i) { i.adBrightEnv = -1.0f; i.adBrightTime = 0.3f; } }, { "organ", [] (Instrument& i) { i.adShape = 1; } },
                { "comb", [] (Instrument& i) { i.adShape = 2; } }, { "random", [] (Instrument& i) { i.adShape = 3; } },
                { "square", [] (Instrument& i) { i.adShape = 4; } }, { "triangle", [] (Instrument& i) { i.adShape = 5; } }, { "vowel A", [] (Instrument& i) { i.adShape = 6; } },
                { "vowel I", [] (Instrument& i) { i.adShape = 8; } }, { "bell", [] (Instrument& i) { i.adShape = 11; } },
                { "drawn", [] (Instrument& i) { i.adShape = 12; for (int k = 0; k < 64; ++k) i.adDrawn.v[k] = (k % 5) == 0 ? 1.0f : 0.0f; } },
                { "morph", [] (Instrument& i) { i.adShapeB = 4; i.adMorph = 1.0f; } }, { "morph env", [] (Instrument& i) { i.adShapeB = 1; i.adMorphEnv = 1.0f; } },
                { "formant peak", [] (Instrument& i) { i.adPeakMode = 1; i.adPeakAmt = 0.9f; i.adPeak = 0.5f; } }, { "key track", [] (Instrument& i) { i.adKeyTrack = 1.0f; i.octave = 2; } },
                { "pan spread", [] (Instrument& i) { i.adPanSpread = 1.0f; } },
                { "bloom", [] (Instrument& i) { i.adBloom = 0.8f; } }, { "aligned phase", [] (Instrument& i) { i.adPhase = 1; } }, { "128 partials", [] (Instrument& i) { i.adPartials = 128; i.octave = -2; } } });
            // the additive sound must be in tune: one partial at C-4 is a 261.6 Hz sine (count the zero crossings)
            const auto sine = render ([] (Instrument& i) { i.engine = 3; i.adPartials = 1; i.adFat = 0.0f; i.attack = 0.001f; i.sustain = 1.0f; });
            const auto sineRef = render ([] (Instrument& i) { i.wave = Instrument::Sine; i.attack = 0.001f; i.sustain = 1.0f; });
            int zc = 0, zcRef = 0;
            const size_t z0 = sine.size() / 8, z1 = sine.size() / 2;
            for (size_t k = z0 + 1; k < z1; ++k) if (sine[k - 1] <= 0.0f && sine[k] > 0.0f) ++zc;
            for (size_t k = z0 + 1; k < z1 && k < sineRef.size(); ++k) if (sineRef[k - 1] <= 0.0f && sineRef[k] > 0.0f) ++zcRef;
            const bool tuned = std::abs (zc - zcRef) <= 2 && zc > 20;
            Instrument a; a.type = Instrument::Synth; a.engine = 3;
            a.wtTableB = 9; a.wtPosB = 0.3f; a.wtMixB = 0.4f; a.wtSpread = 0.5f; a.wtStep = 1; a.wtFold = 0.2f; a.wtVel = -0.5f; a.wtKey = 0.25f; a.wtRand = 0.75f; a.wtWarpMode = 6;
            a.adPartials = 48; a.adShape = 2; a.adBright = 0.3f; a.adOddEven = -0.5f; a.adStretch = 0.25f; a.adFat = 0.9f; a.adPeak = 0.7f; a.adPeakAmt = 0.4f;
            a.adDamp = 0.35f; a.adShimmer = 0.45f; a.adShimRate = 3.0f; a.adBrightEnv = -0.25f; a.adBrightTime = 1.5f;
            a.wtWarpMode = 11; a.wtWarpMode2 = 9; a.wtWarp2 = 0.25f; a.wtPhase = 0.5f; a.wtPhaseRand = 0.75f; a.uniStack = 2; a.uniVoices = 12;
            { std::vector<float> s ((size_t) SynthTables::kFrames * SynthTables::kSize); for (size_t k = 0; k < s.size(); ++k) s[k] = std::sin ((float) k * 0.01f); a.wtUser = SynthTables::buildUser ("mine", s); a.wtTable = SynthTables::kUser; }
            a.adPartials = 100; a.adShapeB = 12; a.adMorph = 0.25f; a.adMorphEnv = -0.5f; a.adPeakMode = 1; a.adKeyTrack = 0.5f; a.adVelBright = 0.75f; a.adBloom = 0.25f; a.adWidth = 1.0f; a.adPanSpread = 0.5f; a.adPhase = 2; a.adDrawn.v[7] = 0.875f;
            const auto b = Song::instrumentFromVar (juce::JSON::parse (juce::JSON::toString (Song::instrumentToVar (a, true, false))));
            const bool kept = b.engine == 3 && b.wtTableB == 9 && b.wtPosB == a.wtPosB && b.wtMixB == a.wtMixB && b.wtSpread == a.wtSpread && b.wtStep == 1 && b.wtFold == a.wtFold
                              && b.wtVel == a.wtVel && b.wtKey == a.wtKey && b.wtRand == a.wtRand && b.wtWarpMode == 11 && b.wtWarpMode2 == 9 && b.wtWarp2 == a.wtWarp2 && b.wtPhase == a.wtPhase && b.wtPhaseRand == a.wtPhaseRand && b.uniStack == 2 && b.uniVoices == 12 && b.wtTable == SynthTables::kUser && b.wtUser != nullptr && b.wtUser->name == "mine" && std::abs (b.wtUser->src[100] - a.wtUser->src[100]) < 0.0001f && b.wtUser->mip.size() == a.wtUser->mip.size() && b.adPartials == 100 && b.adShape == 2 && b.adShapeB == 12 && b.adMorph == a.adMorph && b.adMorphEnv == a.adMorphEnv && b.adPeakMode == 1 && b.adKeyTrack == a.adKeyTrack && b.adVelBright == a.adVelBright && b.adBloom == a.adBloom && b.adWidth == a.adWidth && b.adPanSpread == a.adPanSpread && b.adPhase == 2 && b.adDrawn.v[7] == 0.875f && b.adBright == a.adBright
                              && b.adOddEven == a.adOddEven && b.adStretch == a.adStretch && b.adFat == a.adFat && b.adPeak == a.adPeak && b.adPeakAmt == a.adPeakAmt && b.adDamp == a.adDamp
                              && b.adShimmer == a.adShimmer && b.adShimRate == a.adShimRate && b.adBrightEnv == a.adBrightEnv && b.adBrightTime == a.adBrightTime;
            log << "wavetable extras: 25 new controls / tables change the sound " << (wtBad.isEmpty() ? juce::String ("ok") : "FAIL (" + wtBad.trim() + ")") << (wtBad.isEmpty() ? "" : "  FAIL") << "\n";
            log << "additive engine: 26 controls change the sound " << (adBad.isEmpty() ? juce::String ("ok") : "FAIL (" + adBad.trim() + ")")
                << ", one partial is in tune with the classic sine (" << zc << " / " << zcRef << " cycles) " << (tuned ? "yes" : "no")
                << ", 24 settings " << (kept ? "kept" : "LOST") << " over save / load" << (adBad.isEmpty() && kept && tuned ? "" : "  FAIL") << "\n";
        }

        const auto fmOn = render ([] (Instrument& i) { i.fmAmount = 0.7f; i.fmRatio = 3.0f; });
        const auto lofi = render ([] (Instrument& i) { i.crush = 0.8f; i.crushRate = 0.5f; });
        const auto notch = render ([] (Instrument& i) { i.filtType = Instrument::Notch; i.cutoff = 800.0f; i.reso = 0.5f; });
        const auto lfo2 = render ([] (Instrument& i) { i.lfo2Depth = 0.8f; i.lfo2Target = 3; i.lfo2Rate = 6.0f; i.drift = 1.0f; });
        const auto plain2 = render ([] (Instrument&) {}, true);
        const auto glide = render ([] (Instrument& i) { i.glide = 0.2f; }, true);
        // the second note starts at row 4 (0.25 s at 240 bpm, 4 rows per beat): right after it the gliding voice is still lower in pitch
        const double dGlideBefore = diff (std::vector<float> (plain2.begin(), plain2.begin() + 8000), std::vector<float> (glide.begin(), glide.begin() + 8000));
        const double dGlide = diff (plain2, glide);
        const bool exOk = diff (classic, fmOn) > 0.005 && diff (classic, lofi) > 0.005 && diff (classic, notch) > 0.002 && diff (classic, lfo2) > 0.005
                          && dGlideBefore == 0.0 && dGlide > 0.002 && finite (fmOn) && finite (lofi) && finite (notch) && finite (lfo2) && finite (glide);
        log << "synth extras change the sound: FM " << juce::String (diff (classic, fmOn), 4) << ", lo-fi " << juce::String (diff (classic, lofi), 4) << ", notch " << juce::String (diff (classic, notch), 4)
            << ", LFO 2 + drift " << juce::String (diff (classic, lfo2), 4) << ", glide " << juce::String (dGlide, 4) << " (want all > 0.002), glide before the second note "
            << juce::String (dGlideBefore, 6) << " (want 0)" << (exOk ? "" : "  FAIL") << "\n";

        Instrument a; a.type = Instrument::Synth; a.name = "adv";
        const auto plainVar = Song::instrumentToVar (a, true, false);
        const bool plainClean = ! plainVar.hasProperty ("eng") && ! plainVar.hasProperty ("grs") && ! plainVar.hasProperty ("fma") && ! plainVar.hasProperty ("pcm") && ! plainVar.hasProperty ("pcmf");
        a.engine = 2; a.wtTable = 5; a.wtWarpMode = 3; a.wtPos = 0.42f; a.wtEnv = -0.5f; a.wtEnvTime = 1.5f; a.wtWarp = 0.33f;
        a.grSource = 0; a.grShape = 2; a.grPos = 0.7f; a.grSize = 120.0f; a.grDensity = 40.0f; a.grSpray = 0.25f; a.grPitch = 1.5f; a.grSpread = 0.9f; a.grScan = -0.5f; a.grReverse = 0.4f;
        a.fmAmount = 0.6f; a.fmRatio = 3.5f; a.lfo2Shape = 3; a.lfo2Target = 4; a.lfo2Rate = 7.0f; a.lfo2Depth = 0.45f; a.glide = 0.12f; a.drift = 0.3f; a.crush = 0.2f; a.crushRate = 0.1f;
        a.filtType = Instrument::Notch; a.lfoTarget = Instrument::LfoPos;
        a.sampleRate = 48000.0; a.sample.setSize (1, 500);
        for (int k = 0; k < 500; ++k) a.sample.setSample (0, k, std::sin (k * 0.1f) * 0.5f);
        const auto b = Song::instrumentFromVar (juce::JSON::parse (juce::JSON::toString (Song::instrumentToVar (a, true, false))));
        const bool same = b.engine == 2 && b.wtTable == 5 && b.wtWarpMode == 3 && b.wtPos == a.wtPos && b.wtEnv == a.wtEnv && b.wtEnvTime == a.wtEnvTime && b.wtWarp == a.wtWarp
                          && b.grSource == 0 && b.grShape == 2 && b.grPos == a.grPos && b.grSize == a.grSize && b.grDensity == a.grDensity && b.grSpray == a.grSpray && b.grPitch == a.grPitch
                          && b.grSpread == a.grSpread && b.grScan == a.grScan && b.grReverse == a.grReverse && b.fmAmount == a.fmAmount && b.fmRatio == a.fmRatio && b.lfo2Shape == 3
                          && b.lfo2Target == 4 && b.lfo2Rate == a.lfo2Rate && b.lfo2Depth == a.lfo2Depth && b.glide == a.glide && b.drift == a.drift && b.crush == a.crush && b.crushRate == a.crushRate
                          && b.filtType == Instrument::Notch && b.lfoTarget == Instrument::LfoPos;
        const bool pcmOk = b.type == Instrument::Synth && b.sample.getNumSamples() == 500 && b.sampleRate == 48000.0 && std::abs (b.sample.getSample (0, 100) - a.sample.getSample (0, 100)) < 0.001f;
        log << "advanced synth save / load: 29 settings " << (same ? "kept" : "LOST") << ", grain sample " << b.sample.getNumSamples() << " frames at " << (int) b.sampleRate
            << " Hz (want 500 at 48000), a plain synth writes no advanced keys: " << (plainClean ? "yes" : "no") << (same && pcmOk && plainClean ? "" : "  FAIL") << "\n";

        // ---- more synth (0.3.48): every new control changes the sound in all four engines, stays finite, and survives save / load
        {
            struct V { const char* name; std::function<void (Instrument&)> pre, change; };
            auto lp = [] (Instrument& i) { i.filtType = Instrument::LowPass; i.cutoff = 1200.0f; i.reso = 0.4f; };
            auto osc2 = [] (Instrument& i) { i.mix2 = 0.8f; i.semi2 = 7.0f; i.wave2 = Instrument::Square; };
            const std::vector<V> vars {
                { "ring mod", osc2, [] (Instrument& i) { i.osc2Mode = 1; } }, { "hard sync", osc2, [] (Instrument& i) { i.osc2Mode = 2; } },
                { "sub wave", [] (Instrument& i) { i.subLevel = 0.8f; }, [] (Instrument& i) { i.subWave = 3; } }, { "sub -2 oct", [] (Instrument& i) { i.subLevel = 0.8f; }, [] (Instrument& i) { i.subOct = 2; } },
                { "pink noise", [] (Instrument& i) { i.noiseLevel = 0.8f; }, [] (Instrument& i) { i.noiseColor = 1; } }, { "brown noise", [] (Instrument& i) { i.noiseLevel = 0.8f; }, [] (Instrument& i) { i.noiseColor = 2; } },
                { "blue noise", [] (Instrument& i) { i.noiseLevel = 0.8f; }, [] (Instrument& i) { i.noiseColor = 3; } },
                { "hard clip", [] (Instrument& i) { i.drive = 0.7f; }, [] (Instrument& i) { i.driveMode = 1; } }, { "fold", [] (Instrument& i) { i.drive = 0.7f; }, [] (Instrument& i) { i.driveMode = 2; } },
                { "tube", [] (Instrument& i) { i.drive = 0.7f; }, [] (Instrument& i) { i.driveMode = 3; } },
                { "semi 1", [] (Instrument&) {}, [] (Instrument& i) { i.semi1 = 5; } }, { "fine 1", [] (Instrument&) {}, [] (Instrument& i) { i.fine1 = 60.0f; } },
                { "random tune", [] (Instrument&) {}, [] (Instrument& i) { i.detuneRand = 80.0f; } },
                { "24 dB", lp, [] (Instrument& i) { i.fltSlope = 1; } }, { "filter drive", lp, [] (Instrument& i) { i.fltDrive = 0.8f; } },
                { "peak filter", lp, [] (Instrument& i) { i.filtType = Instrument::Peak; } },
                { "morph filter", [] (Instrument& i) { i.filtType = Instrument::Morph; i.cutoff = 1200.0f; i.reso = 0.4f; }, [] (Instrument& i) { i.fltMorph = 0.7f; } },
                { "tilt", [] (Instrument&) {}, [] (Instrument& i) { i.tilt = 0.8f; } },
                { "env key", [] (Instrument& i) { i.sustain = 0.2f; i.decay = 0.4f; i.release = 0.3f; }, [] (Instrument& i) { i.envKey = 1.0f; } },
                { "LFO fade", [] (Instrument& i) { i.lfoDepth = 0.8f; i.lfoRate = 6.0f; }, [] (Instrument& i) { i.lfoFade = 1.5f; } },
                { "LFO resonance", [lp] (Instrument& i) { lp (i); i.lfoDepth = 0.8f; i.lfoRate = 6.0f; i.reso = 0.6f; }, [] (Instrument& i) { i.lfoTarget = Instrument::LfoReso; } },
                { "LFO drive", [] (Instrument& i) { i.lfoDepth = 0.9f; i.lfoRate = 6.0f; i.lfoTarget = Instrument::LfoAmp; }, [] (Instrument& i) { i.lfoTarget = Instrument::LfoDrive; i.drive = 0.4f; } },
                { "LFO 2 resonance", [lp] (Instrument& i) { lp (i); i.lfo2Depth = 0.9f; i.lfo2Rate = 6.0f; i.reso = 0.6f; }, [] (Instrument& i) { i.lfo2Target = 7; } },
                { "LFO 2 drive", [] (Instrument& i) { i.lfo2Depth = 0.9f; i.lfo2Rate = 6.0f; i.drive = 0.3f; }, [] (Instrument& i) { i.lfo2Target = 8; } } };
            const std::vector<V> fmVars {
                { "FM env", [] (Instrument& i) { i.fmAmount = 0.7f; i.fmRatio = 3.0f; i.fltDecay = 0.2f; }, [] (Instrument& i) { i.fmEnv = 1.0f; } },
                { "FM feedback", [] (Instrument&) {}, [] (Instrument& i) { i.fmFeedback = 0.8f; } },
                { "LFO 2 FM", [] (Instrument& i) { i.fmAmount = 0.5f; i.lfo2Depth = 0.9f; i.lfo2Rate = 6.0f; }, [] (Instrument& i) { i.lfo2Target = 9; } } };
            juce::String bad; int cases = 0;
            auto run = [&] (const std::vector<V>& list, int eng)
            {
                for (auto& v : list)
                {
                    auto engPre = [&] (Instrument& i) { i.engine = eng; if (eng == 2) { i.grSource = 1; i.grScan = 0.5f; i.grDensity = 40.0f; i.grSize = 120.0f; } v.pre (i); };
                    const auto b0 = render (engPre);
                    const auto b1 = render ([&] (Instrument& i) { engPre (i); v.change (i); });
                    ++cases;
                    if (! (diff (b0, b1) > 0.0003 && finite (b1) && ftRms (b1, 0.1, 0.9) > 0.002f)) bad << v.name << "/e" << eng << " ";
                }
            };
            for (int eng = 0; eng < 4; ++eng) run (vars, eng);
            run (fmVars, 0); run (fmVars, 1);
            Instrument m; m.type = Instrument::Synth;
            m.osc2Mode = 2; m.semi1 = -7; m.fine1 = 33.0f; m.subWave = 2; m.subOct = 2; m.noiseColor = 3; m.driveMode = 2; m.fltSlope = 1; m.fltDrive = 0.4f; m.fltVel = -0.5f; m.fltMorph = 0.6f;
            m.ampVel = 0.25f; m.envKey = 0.5f; m.lfoFade = 1.25f; m.width = 1.5f; m.tilt = -0.25f; m.detuneRand = 12.0f; m.fmEnv = -0.5f; m.fmFeedback = 0.3f;
            m.filtType = Instrument::Morph; m.lfoTarget = Instrument::LfoDrive; m.lfo2Target = 9;
            const auto mv = Song::instrumentToVar (m, true, false);
            const auto m2 = Song::instrumentFromVar (juce::JSON::parse (juce::JSON::toString (mv)));
            const bool kept2 = m2.osc2Mode == 2 && m2.semi1 == -7 && m2.fine1 == m.fine1 && m2.subWave == 2 && m2.subOct == 2 && m2.noiseColor == 3 && m2.driveMode == 2 && m2.fltSlope == 1
                               && m2.fltDrive == m.fltDrive && m2.fltVel == m.fltVel && m2.fltMorph == m.fltMorph && m2.ampVel == m.ampVel && m2.envKey == m.envKey && m2.lfoFade == m.lfoFade
                               && m2.width == m.width && m2.tilt == m.tilt && m2.detuneRand == m.detuneRand && m2.fmEnv == m.fmEnv && m2.fmFeedback == m.fmFeedback
                               && m2.filtType == Instrument::Morph && m2.lfoTarget == Instrument::LfoDrive && m2.lfo2Target == 9;
            const bool clean2 = ! plainVar.hasProperty ("o2m") && ! plainVar.hasProperty ("avl") && ! plainVar.hasProperty ("wid") && ! plainVar.hasProperty ("sbo") && ! plainVar.hasProperty ("fsl");
            // width 0 makes the sound mono: both channels equal
            auto sw = std::make_unique<Song>(); ftBase (*sw, 16, 4);
            Instrument wi; wi.type = Instrument::Synth; wi.attack = 0.0f; wi.sustain = 1.0f; wi.uniVoices = 6; wi.uniSpread = 1.0f; wi.width = 0.0f;
            sw->instruments.push_back (wi); sw->tracks[1].inst = 1; sw->patterns[0].at (0, 1) = { 48, 1, kNone, 0, 0 };
            float sideMax = 0.0f; { std::vector<float> R; const auto M = ftRender (*sw, 0.5, {}, -1, &R); for (size_t k = 0; k < M.size() && k < R.size(); ++k) sideMax = juce::jmax (sideMax, std::abs (M[k] - R[k])); }
            log << "more synth: " << cases << " new controls change the sound in the engines they apply to " << (bad.isEmpty() ? juce::String ("ok") : "FAIL (" + bad.trim() + ")")
                << ", 21 settings " << (kept2 ? "kept" : "LOST") << " over save / load, defaults write no keys: " << (clean2 ? "yes" : "no")
                << ", width 0 leaves a side signal of " << juce::String (sideMax, 5) << " (want 0)" << (bad.isEmpty() && kept2 && clean2 && sideMax < 1.0e-5f ? "" : "  FAIL") << "\n";
        }
    }
    // ---- granular display: the engine reports the live grains and the (modulated) play position, and watching does not change the sound
    {
        auto run = [] (bool watch, int& maxGrains, int& voices, float& travel, float& swing, bool& inRange)
        {
            auto sp = std::make_unique<Song>(); Song& s = *sp;
            ftBase (s, 16, 4);
            Instrument gi; gi.type = Instrument::Synth; gi.attack = 0.0f; gi.sustain = 1.0f; gi.release = 0.05f; gi.gain = 0.6f;
            gi.engine = 2; gi.grSource = 1; gi.grPos = 0.2f; gi.grScan = 0.5f; gi.grDensity = 40.0f; gi.grSize = 120.0f; gi.grReverse = 0.5f; gi.grSpread = 1.0f;
            gi.lfoTarget = Instrument::LfoPos; gi.lfoDepth = 0.6f; gi.lfoRate = 3.0f;
            s.instruments.push_back (gi);
            s.tracks[1].inst = 1;
            s.patterns[0].at (0, 1) = { 48, 1, kNone, 0, 0 };
            auto snap = std::make_unique<Engine::GrainSnap>();
            float b0 = -1.0f, b1 = -1.0f;
            maxGrains = 0; voices = 0; travel = 0.0f; swing = 0.0f; inRange = true;
            return ftRender (s, 1.0, [&] (Engine& e, double t)
            {
                e.grainWatch.store (watch ? 1 : -1);
                if (t < 0.1 || ! e.readGrains (*snap)) return;
                maxGrains = juce::jmax (maxGrains, snap->grains); voices = juce::jmax (voices, snap->voices);
                for (int i = 0; i < snap->grains; ++i)
                    inRange = inRange && snap->g[i].pos >= 0.0f && snap->g[i].pos <= 1.0f && snap->g[i].phase >= 0.0f && snap->g[i].phase <= 1.0f && std::abs (snap->g[i].pan) <= 1.001f;
                for (int i = 0; i < snap->grains; ++i)   // 0.3.257: the part of the source a grain reads, and where it is in it
                {
                    const auto& q = snap->g[i];
                    float d = std::abs (q.pos - (q.from + q.span * (q.reverse ? 1.0f - q.phase : q.phase))); d -= std::floor (d); d = juce::jmin (d, 1.0f - d);
                    inRange = inRange && q.span > 0.005f && q.span < 0.2f && d < 0.002f;
                }
                if (snap->voices > 0)
                {
                    if (b0 < 0.0f) b0 = snap->base[0];
                    b1 = snap->base[0];
                    float d = std::abs (snap->centre[0] - snap->base[0]); d = juce::jmin (d, 1.0f - d);
                    swing = juce::jmax (swing, d);
                    float tr = std::abs (b1 - b0); travel = juce::jmax (travel, juce::jmin (tr, 1.0f - tr));
                }
            });
        };
        int g1 = 0, v1 = 0, g0 = 0, v0 = 0; float tr1 = 0.0f, sw1 = 0.0f, tr0 = 0.0f, sw0 = 0.0f; bool r1 = true, r0 = true;
        const auto on = run (true, g1, v1, tr1, sw1, r1);
        const auto off = run (false, g0, v0, tr0, sw0, r0);
        const bool ok = g1 >= 3 && v1 == 1 && tr1 > 0.01f && sw1 > 0.1f && r1 && g0 == 0 && v0 == 0 && on == off;
        log << "granular display: grains reported " << g1 << " (want >= 3), voices " << v1 << " (want 1), position travel " << juce::String (tr1, 3) << " (want > 0.01), LFO swing "
            << juce::String (sw1, 3) << " (want > 0.1), values in range " << (r1 ? "yes" : "no") << ", not watched: " << g0 << " grains (want 0), same sound " << (on == off ? "yes" : "no")
            << (ok ? "" : "  FAIL") << "\n";
    }

    // Beat generator: every style is a valid groove, repeats exactly for the same seed, differs from the others, follows its genre rule and ends the phrase in a fill
    {
        const auto& styles = beatStyles();
        const std::array<int, kBeatVoices> lanes { 0, 1, 2, 3, 4, 5 }, ins { 0, 1, 2, 3, 4, 5 };
        auto gen = [&] (int style, float fills, unsigned seed)
        {
            Pattern p; p.resize (128);
            BeatParams bp; bp.style = style; bp.voices = 6; bp.seed = seed; bp.swing = styles[(size_t) style].swing; bp.fills = fills; bp.breaks = 0.0f;
            generateBeat (p, lanes, ins, 4, 6, bp);
            return p;
        };
        auto has = [] (const Pattern& p, int r, int lane) { return p.at (r, lane).note != kNone; };
        juce::StringArray bad, sigs, noFillNames;
        int same = 0, noFill = 0;
        for (int i = 0; i < (int) styles.size(); ++i)
        {
            const auto& st = styles[(size_t) i];
            bool valid = true;
            for (const char* s : { st.kick, st.snare, st.hat, st.rim, st.ohat, st.clap })
            {
                const auto len = std::strlen (s);
                valid = valid && (len == 0 || len == 16 || len == 32) && std::strspn (s, "Xxog?.") == len;
            }
            const Pattern p = gen (i, 1.0f, 7), q = gen (i, 1.0f, 7);
            int kicks = 0, hats = 0, fillHits = 0; bool equal = true;
            juce::String sig;
            for (int r = 0; r < 128; ++r)
                for (int l = 0; l < kBeatVoices; ++l)
                {
                    const auto& a = p.at (r, l); const auto& b = q.at (r, l);
                    equal = equal && a.note == b.note && a.vol == b.vol && a.fx == b.fx && a.fxVal == b.fxVal;
                    if (l == 0 && a.note != kNone) ++kicks;
                    if (l == 2 && a.note != kNone) ++hats;
                    if (r < 32 && l < 4) sig << (a.note != kNone ? "x" : ".");
                    if (r >= 60 && r < 64 && (l == 0 || l == 1 || l == 3) && a.note != kNone) ++fillHits;   // the groove is muted there: kick, snare and rim hits in the last beat are the fill (a drop fill is a kick and one snare)
                }
            if (! valid || kicks == 0 || hats == 0 || ! equal) bad.add (st.name);
            if (sigs.contains (sig)) ++same;
            sigs.add (sig);
            if (fillHits < 2) { ++noFill; noFillNames.add (st.name); }
        }
        const Pattern house = gen (0, 0.0f, 3), trap = gen (2, 0.0f, 3), dnb = gen (9, 0.0f, 3), reggae = gen (13, 0.0f, 3), drill = gen (17, 0.0f, 3), blues = gen (27, 0.0f, 3), dembow = gen (6, 0.0f, 3);
        const bool rHouse = has (house, 0, 0) && has (house, 4, 0) && has (house, 8, 0) && has (house, 12, 0) && has (house, 4, 1) && has (house, 12, 1);
        const bool rTrap = has (trap, 8, 1) && ! has (trap, 4, 1) && ! has (trap, 12, 1);
        const bool rDnb = has (dnb, 0, 0) && has (dnb, 10, 0) && has (dnb, 4, 1) && has (dnb, 12, 1) && ! has (dnb, 4, 0) && ! has (dnb, 8, 0);
        const bool rReggae = ! has (reggae, 0, 0) && has (reggae, 8, 0);
        const bool rDrill = has (drill, 8, 1) && has (drill, 28, 1) && ! has (drill, 12, 1);
        const bool rBlues = has (blues, 2, 2) && fxc::isExt (blues.at (2, 2), 0xD) && fxc::low (blues.at (2, 2).fxVal) == 4;
        const bool rDembow = has (dembow, 3, 1) && has (dembow, 11, 1) && has (dembow, 4, 0);
        // styles corrected by the groove audit: the slow beats keep the backbeat on 2 and 4 (a lone snare on beat 3 is a half-time feel, only right from ~140 BPM)
        auto idxOf = [&] (const char* name) { for (size_t i = 0; i < styles.size(); ++i) if (juce::String (styles[i].name) == name) return (int) i; return -1; };
        juce::StringArray wrongBackbeat;
        for (const char* nm : { "Lo-fi hip hop", "Ballad", "Doom / sludge" })
        {
            const int si = idxOf (nm);
            if (si < 0) { wrongBackbeat.add (juce::String (nm) + " (missing)"); continue; }
            const Pattern bp0 = gen (si, 0.0f, 3);
            if (! (has (bp0, 4, 1) && has (bp0, 12, 1) && ! has (bp0, 8, 1))) wrongBackbeat.add (nm);
        }
        // 2024-2026 styles are there, each with a kick, in a sensible tempo
        juce::StringArray missingNew;
        for (const char* nm : { "Afrobeats (modern)", "Baile funk (tamborzao)", "Hyperpop", "Drift phonk", "Rage", "Plugg / pluggnb", "Tech house", "Melodic techno",
                                "Speed garage (4x4)", "Hard techno", "Liquid drum & bass", "Minimal pop (bedroom)" })
        {
            const int si = idxOf (nm);
            if (si < 0 || styles[(size_t) si].bpm < 90 || styles[(size_t) si].bpm > 180 || std::strlen (styles[(size_t) si].kick) == 0) missingNew.add (nm);
        }
        // the style menu: grouped by category, A-Z, every style once
        auto menuErr = checkStyleGroups (beatStyleGroups(), (int) styles.size(), [&] (int i) { return juce::String (styles[(size_t) i].name); });
        {
            juce::ComboBox box; fillStyleBox (box, beatStyleGroups(), [&] (int i) { return juce::String (styles[(size_t) i].name); });   // id = style number + 1, headings in between
            for (int i = 0; i < (int) styles.size(); ++i)
            {
                box.setSelectedId (i + 1, juce::dontSendNotification);
                if (box.getSelectedId() != i + 1 || box.getText() != juce::String (styles[(size_t) i].name)) { menuErr << " selecting style " << i << " shows '" << box.getText() << "';"; break; }
            }
        }
        const bool ok = bad.isEmpty() && menuErr.isEmpty() && same == 0 && noFill == 0 && wrongBackbeat.isEmpty() && missingNew.isEmpty() && rHouse && rTrap && rDnb && rReggae && rDrill && rBlues && rDembow;
        log << "beat generator: " << (int) styles.size() << " styles, broken " << bad.size() << (bad.isEmpty() ? juce::String() : " (" + bad.joinIntoString (", ") + ")")
            << ", identical grooves " << same << " (want 0), without a fill " << noFill << (noFillNames.isEmpty() ? juce::String() : " (" + noFillNames.joinIntoString (", ") + ")") << " (want 0), genre rules: house " << (rHouse ? "ok" : "no") << ", trap " << (rTrap ? "ok" : "no")
            << ", drum & bass " << (rDnb ? "ok" : "no") << ", one drop " << (rReggae ? "ok" : "no") << ", drill " << (rDrill ? "ok" : "no") << ", shuffle " << (rBlues ? "ok" : "no")
            << ", dembow " << (rDembow ? "ok" : "no")
            << ", backbeat on 2 and 4 in the slow styles " << (wrongBackbeat.isEmpty() ? juce::String ("ok") : "wrong: " + wrongBackbeat.joinIntoString (", "))
            << ", 2024-2026 styles " << (missingNew.isEmpty() ? juce::String ("ok") : "missing: " + missingNew.joinIntoString (", "))
            << ", style menu (" << (int) beatStyleGroups().size() << " categories, A-Z) " << (menuErr.isEmpty() ? juce::String ("ok") : "wrong:" + menuErr) << (ok ? "" : "  FAIL") << "\n";
    }

    // ---- mix analyser timeline: what was heard where
    {
        MixLog ml;
        juce::StringArray bad;
        auto pass = [&] (int pos, std::initializer_list<const char*> keys, int back = 0)
        {
            std::vector<MixLog::Seen> seen;
            for (auto* k : keys) seen.push_back ({ k, juce::String (k) + " at " + juce::String (pos), juce::String (k) == "clip" ? 2 : 1 });
            return ml.update (seen, pos, back);
        };
        auto find = [&] (const char* key, int n = 0) -> const MixLogEntry*
        {
            for (auto& e : ml.entries) if (e.key == key && n-- == 0) return &e;
            return nullptr;
        };
        // "mud" from row 16 to 40, reported with 8 rows of back-dating; "clip" only around row 32
        for (int pos = 16; pos <= 40; pos += 4) pass (pos, pos == 32 ? std::initializer_list<const char*> { "mud", "clip" } : std::initializer_list<const char*> { "mud" }, 8);
        if (ml.entries.size() != 2) bad.add ("entries after the first stretch " + juce::String ((int) ml.entries.size()));
        if (auto* m = find ("mud")) { if (m->pos0 != 8 || m->pos1 != 40 || ! m->open || m->text != "mud at 40") bad.add ("mud span " + juce::String (m->pos0) + "-" + juce::String (m->pos1)); } else bad.add ("no mud");
        // nothing heard for three passes: both close and keep their place
        for (int pos = 44; pos <= 52; pos += 4) pass (pos, {});
        if (auto* m = find ("mud")) { if (m->open || m->pos1 != 40) bad.add ("mud not closed"); }
        if (auto* c = find ("clip")) { if (c->open || c->pos0 != 24 || c->pos1 != 32 || c->severity != 2) bad.add ("clip span " + juce::String (c->pos0) + "-" + juce::String (c->pos1)); } else bad.add ("no clip");
        // the same problem much later is a new entry with its own time
        pass (200, { "mud" }); pass (204, { "mud" });
        if (auto* m2 = find ("mud", 1)) { if (m2->pos0 != 200 || m2->pos1 != 204 || ! m2->open) bad.add ("second mud span"); } else bad.add ("no second mud entry");
        // the song loops: what was open ends, and hearing it again at the same place continues the old entry instead of adding one
        const bool changed = pass (20, { "mud" });
        const size_t afterLoop = ml.entries.size();
        if (! changed || afterLoop != 3) bad.add ("loop made " + juce::String ((int) afterLoop) + " entries");
        if (auto* m2 = find ("mud", 1)) { if (m2->open) bad.add ("entry at 200 still open after the loop"); }
        if (auto* m = find ("mud")) { if (! m->open || m->pos0 != 8 || m->pos1 != 40) bad.add ("first mud not continued"); }
        // sorted by place, and capped
        bool sorted = true;
        for (size_t i = 1; i < ml.entries.size(); ++i) sorted = sorted && ml.entries[i - 1].pos0 <= ml.entries[i].pos0;
        if (! sorted) bad.add ("not sorted");
        ml.closeAll();
        for (int i = 0; i < 600; ++i) { ml.update ({ { "k" + juce::String (i), "x", 1 } }, 1000 + i * 40); }
        if ((int) ml.entries.size() > MixLog::kMaxEntries) bad.add ("cap " + juce::String ((int) ml.entries.size()));
        log << "mix timeline: stretch 8-40 kept with its place, short problem 24-32, later repeat separate, loop continues the old entry, "
            << (int) afterLoop << " entries, capped at " << (int) ml.entries.size() << (bad.isEmpty() ? juce::String (" - ok") : " - " + bad.joinIntoString ("; ") + "  FAIL") << "\n";
    }

    // the mix assistant's own moves
    {
        juce::StringArray bad;
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        auto& tr = s.tracks[0];
        tr.eqOn = false; tr.eqGain[0] = tr.eqGain[1] = tr.eqGain[2] = 0.0f; tr.eqFreq[1] = 1000.0f; tr.eqQ = 1.0f;
        MixFix::eq (tr, 1, 300.0f, -3.0f, 1.4f);
        if (! tr.eqOn || std::abs (tr.eqFreq[1] - 300.0f) > 0.01f || std::abs (tr.eqGain[1] + 3.0f) > 0.01f || std::abs (tr.eqQ - 1.4f) > 0.01f) bad.add ("free band");
        MixFix::eq (tr, 1, 2500.0f, -2.0f, 4.0f);   // the band is in use now: it keeps its place and width
        if (std::abs (tr.eqFreq[1] - 300.0f) > 0.01f || std::abs (tr.eqGain[1] + 5.0f) > 0.01f || std::abs (tr.eqQ - 1.4f) > 0.01f) bad.add ("used band");
        for (int i = 0; i < 10; ++i) MixFix::eq (tr, 1, 300.0f, -3.0f);
        if (std::abs (tr.eqGain[1] + 12.0f) > 0.01f) bad.add ("clamp");
        MixFix::eq (tr, 2, 50.0f, 2.0f);
        if (tr.eqFreq[2] < 2000.0f) bad.add ("shelf range");
        s.numTracks = juce::jmax (s.numTracks, 3);
        s.tracks[0].pan = -0.9f; s.tracks[1].pan = 0.6f; s.tracks[2].pan = 0.0f;
        MixFix::narrow (s, 0.5f);
        if (std::abs (s.tracks[0].pan + 0.45f) > 0.001f || std::abs (s.tracks[1].pan - 0.3f) > 0.001f || s.tracks[2].pan != 0.0f) bad.add ("narrow");
        MixFix::unlean (s, true, 0.5f);
        if (std::abs (s.tracks[0].pan + 0.225f) > 0.001f || std::abs (s.tracks[1].pan - 0.3f) > 0.001f) bad.add ("unlean");
        bool falling = true;
        for (float f = 63.0f; f < 16000.0f; f *= 2.0f) falling = falling && MixFix::reference (f * 2.0f) < MixFix::reference (f);
        if (! falling || std::abs (MixFix::reference (500.0f)) > 0.01f || MixFix::reference (20.0f) >= MixFix::reference (31.0f)) bad.add ("reference curve");
        log << "mix fixes: EQ nudge sets a free band and only changes the gain of a used one, clamps at 12 dB, narrow and pull-in scale the pans, reference balance falls towards the highs"
            << (bad.isEmpty() ? juce::String (" - ok") : " - " + bad.joinIntoString ("; ") + "  FAIL") << "\n";
    }

    // sampler -> granular synth (instrument window "To granular")
    {
        juce::StringArray bad;
        Instrument a;
        a.type = Instrument::Sampler; a.name = "Vox"; a.gain = 0.37f; a.sampleRate = 1000.0; a.source = "c:/x/vox.wav";
        a.sample.setSize (2, 40000);
        for (int k = 0; k < 40000; ++k) { a.sample.setSample (0, k, 0.5f); a.sample.setSample (1, k, -0.1f); }
        a.loopStart = 10; a.loopEnd = 500; a.slices = { 0, 100 }; a.keepLength = true;
        if (! a.toGranular()) bad.add ("refused");
        if (a.type != Instrument::Synth || a.engine != 2 || a.grSource != 0) bad.add ("not a granular synth");
        if (a.sample.getNumChannels() != 1 || a.sample.getNumSamples() != 30000 || std::abs (a.sample.getSample (0, 29999) - 0.2f) > 0.001f) bad.add ("mono / 30 s");
        if (a.name != "Vox" || std::abs (a.gain - 0.37f) > 0.0001f) bad.add ("name / volume");
        if (a.source.isNotEmpty() || a.loopEnd != 0 || ! a.slices.empty() || a.keepLength) bad.add ("sampler leftovers");
        const auto b = Song::instrumentFromVar (juce::JSON::parse (juce::JSON::toString (Song::instrumentToVar (a, true))));
        if (b.type != Instrument::Synth || b.engine != 2 || b.grSource != 0 || b.sample.getNumSamples() != 30000 || std::abs (b.sample.getSample (0, 100) - 0.2f) > 0.001f) bad.add ("save / load");
        if (a.toGranular()) bad.add ("converts a synth");
        Instrument f; f.type = Instrument::Sampler; f.sample.setSize (1, 1000); f.frozen = true;
        if (f.toGranular()) bad.add ("converts a frozen track");
        Instrument e; e.type = Instrument::Sampler;
        if (e.toGranular()) bad.add ("converts an empty sampler");
        log << "to granular: a sampler becomes a granular synth on its own sample (mono, max 30 s), keeps name and volume, survives save / load; synths, frozen and empty samplers are refused"
            << (bad.isEmpty() ? juce::String (" - ok") : " - " + bad.joinIntoString ("; ") + "  FAIL") << "\n";
    }

    // sampler: cut a range out into a new instrument (instrument window "Cut to new")
    {
        juce::StringArray bad;
        Instrument a;
        a.type = Instrument::Sampler; a.name = "Loop"; a.gain = 0.4f; a.rootNote = 48; a.source = "c:/x/loop.wav"; a.owner = "me";
        a.sample.setSize (2, 1000);
        for (int k = 0; k < 1000; ++k) { a.sample.setSample (0, k, (float) k * 0.001f); a.sample.setSample (1, k, -(float) k * 0.001f); }
        a.loopStart = 600; a.loopEnd = 900; a.slices = { 0, 250, 300, 700 };
        auto p = a.cutRange (200, 500);
        if (p.type != Instrument::Sampler || p.sample.getNumSamples() != 300 || p.sample.getNumChannels() != 2
            || std::abs (p.sample.getSample (0, 0) - 0.2f) > 1.0e-5f || std::abs (p.sample.getSample (1, 299) + 0.499f) > 1.0e-5f) bad.add ("piece");
        if (a.sample.getNumSamples() != 700 || std::abs (a.sample.getSample (0, 199) - 0.199f) > 1.0e-5f || std::abs (a.sample.getSample (0, 200) - 0.5f) > 1.0e-5f) bad.add ("rest");
        if (std::abs (p.gain - 0.4f) > 1.0e-5f || p.rootNote != 48 || p.source.isNotEmpty() || ! p.sampleEdited || p.owner.isNotEmpty() || ! p.slices.empty() || p.loopEnd != 0) bad.add ("piece settings");
        if (! a.sampleEdited || a.loopStart != 300 || a.loopEnd != 600) bad.add ("loop moved");
        if (a.slices != std::vector<int> { 0, 200, 400 }) bad.add ("slices moved");
        if (a.cutRange (10, 11).sample.getNumSamples() != 0 || a.sample.getNumSamples() != 700) bad.add ("tiny range");
        Instrument sy;
        if (sy.cutRange (0, 100).type == Instrument::Sampler) bad.add ("cuts a synth");
        auto all = a.cutRange (-50, 5000);
        if (all.sample.getNumSamples() != 700 || a.sample.getNumSamples() != 0 || a.loopEnd != 0 || ! a.slices.empty()) bad.add ("whole sample");
        log << "cut to new: the range leaves the sample and comes back as a sampler with the same settings, the rest closes up, loop and slices move with it, tiny ranges and synths are refused"
            << (bad.isEmpty() ? juce::String (" - ok") : " - " + bad.joinIntoString ("; ") + "  FAIL") << "\n";
    }

    {
        juce::StringArray bad;
        for (int loop = 0; loop < 2; ++loop)
        {
            Song s;
            if (s.patterns.empty()) s.patterns.emplace_back (8);
            s.patterns[0].numRows = 8;
            s.order = { 0 };
            auto eh = std::make_unique<Engine> (s);
            Engine& e = *eh;
            e.prepareToPlay (512, 44100.0);
            e.endOnWrap = loop == 0;
            e.loopPattern = false;
            e.play (0, 0);
            juce::AudioBuffer<float> buf (2, 512);
            for (int i = 0; i < 600; ++i) { buf.clear(); juce::AudioSourceChannelInfo info (&buf, 0, 512); e.getNextAudioBlock (info); }   // ~7 s, several times the song
            if (loop == 0 && e.isPlaying()) bad.add ("loop off keeps playing");
            if (loop == 1 && ! e.isPlaying()) bad.add ("loop on stops");
        }
        log << "loop song: with the toggle off playback stops after the last pattern, with it on the song starts over"
            << (bad.isEmpty() ? juce::String (" - ok") : " - " + bad.joinIntoString ("; ") + "  FAIL") << "\n";
    }

    log << ftHardware();
    log << ftHardwareIn();
    log << ftSampleIndex();
    log << ftMidiImport();

    return log;
}
}
