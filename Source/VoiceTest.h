#pragma once
#include "DeckTest.h"
#include "ToolsTest.h"
#include "ToolsStress.h"
#include "VoicePanel.h"

// Self-test of the live voice (0.3.267). Run it alone with --test-voice FILE (it is also part of --test-features). There is no microphone in a test: the voices are
// made here (a sum of harmonics with breath noise, vibrato, slides and syllables), and they come in as a sound card gives them, a block at a time.
namespace tk
{
struct VtNote { double note, secs, gap = 0.0; double slide = 0.0; };   // slide: seconds the voice takes to get there from the note before (only when there is no gap)

static std::vector<float> vtVoice (const std::vector<VtNote>& seq, double sr, double vibCents = 20.0, double cents = 0.0, float level = 0.3f, float fundamental = 1.0f, float noise = 0.003f, double lead = 0.4)
{
    double total = lead + 0.4; for (auto& n : seq) total += n.secs + n.gap;
    std::vector<float> out ((size_t) (total * sr), 0.0f);
    juce::Random rnd (21); double ph = 0.0, at = lead, pitch = seq.empty() ? 60.0 : seq[0].note; float br = 0.0f;
    for (size_t k = 0; k < seq.size(); ++k)
    {
        const auto& n = seq[k]; const bool legato = k > 0 && seq[k - 1].gap <= 0.0, on = k + 1 < seq.size() && n.gap <= 0.0; const double from = pitch;
        const int a = (int) (at * sr), e = (int) ((at + n.secs) * sr);
        for (int i = a; i < e && i < (int) out.size(); ++i)
        {
            const double t = (double) (i - a) / sr, left = (double) (e - i) / sr;
            pitch = legato && n.slide > 0.0 && t < n.slide ? from + (n.note - from) * t / n.slide : n.note;
            ph += 440.0 * std::pow (2.0, (pitch - 69.0 + (cents + vibCents * std::sin (6.283185307 * 5.3 * t)) / 100.0) / 12.0) / sr;
            double v = 0.0; for (int h = 1; h <= 6; ++h) v += (h == 1 ? (double) fundamental : 1.0) / (double) h * std::sin (6.283185307 * h * ph + 0.4 * h);
            const double env = (legato ? 1.0 : juce::jmin (1.0, t / 0.025)) * (on ? 1.0 : juce::jmin (1.0, left / 0.03));
            out[(size_t) i] += (float) (v * 0.5 * env * level);
        }
        at += n.secs + n.gap;
    }
    for (auto& v : out) { br += 0.4f * ((rnd.nextFloat() - 0.5f) * 2.0f - br); v += br * noise; }
    return out;
}

struct VtRun
{
    struct On { double t, heard; int note, last; double end = -1.0; float vel, from; };   // t: when the tracker says it was sung, heard: when it said so (seconds)
    std::vector<On> notes; std::vector<VoiceEvent> all; std::vector<std::pair<double, VoiceEvent>> hits; int frames = 0, voiced = 0;
    juce::String list() const { juce::String s; for (auto& n : notes) s << n.last << " "; return s.trim(); }
    bool are (std::initializer_list<int> want) const { if (want.size() != notes.size()) return false; size_t i = 0; for (int w : want) if (notes[i++].last != w) return false; return true; }
};
static VtRun vtTrack (const std::vector<float>& in, double sr, const VoiceSetup& s, int block = 480, VoiceTracker* own = nullptr)
{
    VtRun r; auto tr = std::make_unique<VoiceTracker>(); VoiceTracker& t = own != nullptr ? *own : *tr;
    if (own == nullptr) t.prepare (sr);
    t.set (s);
    for (size_t pos = 0; pos < in.size(); pos += (size_t) block)
    {
        const int n = (int) juce::jmin ((size_t) block, in.size() - pos); const float* ch[1] = { in.data() + pos }; const double end = (double) (pos + (size_t) n) / sr;
        t.process (ch, 1, n, [&] (const VoiceEvent& e)
        {
            const double at = end - e.behind / sr;
            r.all.push_back (e);
            if (e.kind == VoiceEvent::On) r.notes.push_back ({ at, end, e.note, e.note, -1.0, e.vel, e.from });
            if (e.kind == VoiceEvent::Off && ! r.notes.empty()) { r.notes.back().end = at; r.notes.back().last = e.note; }
            if (e.kind == VoiceEvent::Hit) r.hits.push_back ({ at, e });
        }, [&] (const VoiceFrame& f) { ++r.frames; r.voiced += f.voiced ? 1 : 0; });
    }
    return r;
}

static juce::String ftVoice()
{
    juce::String log;
    auto line = [&log] (const juce::String& what, bool ok, const juce::String& detail = {}) { log << "live voice: " << what << ": " << (ok ? "OK" : "FAIL") << (detail.isEmpty() ? juce::String() : "  (" + detail + ")") << "\n"; };
    auto num = [] (double v, int d = 1) { return juce::String (v, d); };
    auto notesOf = [] (Song& s, int t) { juce::String r; for (int k = 0; k < s.patterns[0].numRows; ++k) { const auto& c = s.patterns[0].at (k, t); if (c.note == kNoteOff) r << k << ":off "; else if (c.note != kNone) r << k << ":" << c.note << " "; } return r.trim(); };

    // ---- the notes of a hummed melody, at the rates and block sizes of sound cards
    const std::vector<VtNote> tune = { { 60, 0.35, 0.07 }, { 64, 0.35, 0.07 }, { 67, 0.35, 0.07 }, { 72, 0.35, 0.07 }, { 55, 0.5, 0.0 } };
    {
        bool ok = true; juce::String d; double worst = 0.0, sum = 0.0; int cnt = 0; double endErr = 0.0, startErr = 0.0;
        for (double sr : { 44100.0, 48000.0, 96000.0 }) for (int bs : { 64, 480, 1024 })
        {
            const auto r = vtTrack (vtVoice (tune, sr), sr, {}, bs);
            if (! r.are ({ 60, 64, 67, 72, 55 })) { ok = false; d << sr << "/" << bs << " -> " << r.list() << "; "; continue; }
            double t = 0.4;
            for (size_t i = 0; i < r.notes.size(); ++i)
            {
                const double late = r.notes[i].heard - t - (double) bs / sr;   // (without the block itself)
                worst = juce::jmax (worst, late); sum += late; ++cnt; startErr = juce::jmax (startErr, std::abs (r.notes[i].t - t)); endErr = juce::jmax (endErr, std::abs (r.notes[i].end - (t + tune[i].secs)));
                t += tune[i].secs + tune[i].gap;
            }
        }
        line ("a hummed melody comes out note for note at 44.1, 48 and 96 kHz, in blocks of 64 to 1024", ok, d);
        line ("a note is recognised within 60 ms", cnt > 0 && worst < 0.060, "on average " + num (1000.0 * sum / juce::jmax (1, cnt)) + " ms, the slowest " + num (1000.0 * worst) + " ms after it was sung");
        line ("the times it gives are those of the singer", startErr < 0.025 && endErr < 0.05, "starts within " + num (1000.0 * startErr) + " ms, ends within " + num (1000.0 * endErr) + " ms");
    }
    const double sr = 48000.0;
    // ---- the rules that cut
    {
        auto r = vtTrack (vtVoice ({ { 60, 0.3 }, { 62, 0.3 }, { 64, 0.3 }, { 65, 0.3 }, { 67, 0.4 } }, sr), sr, {});
        bool joined = r.notes.size() == 5; for (size_t i = 1; joined && i < 5; ++i) joined = r.notes[i].from < -0.4f;
        line ("a melody without a break is cut where the pitch moves, and slides over", r.are ({ 60, 62, 64, 65, 67 }) && joined, r.list());
        r = vtTrack (vtVoice ({ { 60, 0.4 }, { 67, 0.5, 0.0, 0.12 } }, sr), sr, {});
        line ("a slow slide ends on its note", ! r.notes.empty() && r.notes.back().last == 67 && r.notes.front().last == 60 && r.notes.size() <= 4, r.list());
        r = vtTrack (vtVoice ({ { 62, 0.25, 0.04 }, { 62, 0.25, 0.04 }, { 62, 0.25, 0.04 }, { 62, 0.25 } }, sr), sr, {});
        line ("the same pitch four times is four notes", r.are ({ 62, 62, 62, 62 }), r.list());
        r = vtTrack (vtVoice ({ { 64, 1.5 } }, sr, 45.0), sr, {});
        line ("a wide vibrato stays one note", r.are ({ 64 }), r.list());
        r = vtTrack (vtVoice ({ { 57.0, 0.06 }, { 60, 0.5, 0.0, 0.05 } }, sr), sr, {});
        line ("a voice that scoops up to its note gives that note", ! r.notes.empty() && r.notes.size() <= 2 && r.notes.back().last == 60, r.list());
    }
    // ---- the octave
    {
        VoiceSetup low; low.range = 0; VoiceSetup high; high.range = 2;
        const auto weak = vtTrack (vtVoice ({ { 57, 0.5, 0.06 }, { 59, 0.5, 0.06 }, { 48, 0.5 } }, sr, 15.0, 0.0, 0.3f, 0.08f), sr, {});
        line ("a weak fundamental gives no note an octave off", weak.are ({ 57, 59, 48 }), weak.list());
        const auto leap = vtTrack (vtVoice ({ { 50, 0.4 }, { 62, 0.4 }, { 50, 0.4 } }, sr), sr, {});
        line ("a real leap of an octave is followed", leap.are ({ 50, 62, 50 }), leap.list());
        const auto bass = vtTrack (vtVoice ({ { 38, 0.5, 0.08 }, { 36, 0.5, 0.08 }, { 43, 0.5 } }, sr), sr, low);
        line ("a low voice", bass.are ({ 38, 36, 43 }), bass.list());
        std::vector<float> wh = vtVoice ({ { 84, 0.3, 0.06 }, { 88, 0.3, 0.06 }, { 91, 0.3, 0.06 }, { 96, 0.4 } }, sr, 10.0, 0.0, 0.0f);   // (the breath only; the whistle itself is a plain sine)
        {
            double ph = 0.0, at = 0.4; for (double n : { 84.0, 88.0, 91.0, 96.0 }) { const double secs = n > 95 ? 0.4 : 0.3; for (int i = 0; i < (int) (secs * sr); ++i) { ph += 440.0 * std::pow (2.0, (n - 69.0) / 12.0) / sr; wh[(size_t) (at * sr) + (size_t) i] += (float) (0.2 * std::sin (6.283185307 * ph) * juce::jmin (1.0, i / (0.02 * sr), ((int) (secs * sr) - i) / (0.02 * sr))); } at += secs + 0.06; }
        }
        const auto w = vtTrack (wh, sr, high);
        line ("a whistle, up to 2 kHz", w.are ({ 84, 88, 91, 96 }), w.list());
        VoiceSetup up; up.octave = 1; line ("an octave higher on request", vtTrack (vtVoice (tune, sr), sr, up).are ({ 72, 76, 79, 84, 67 }));
    }
    // ---- quiet, noise, silence
    {
        line ("a quiet voice is heard too", vtTrack (vtVoice (tune, sr, 20.0, 0.0, 0.04f, 1.0f, 0.0004f), sr, {}).are ({ 60, 64, 67, 72, 55 }));
        std::vector<float> none ((size_t) (3.0 * sr), 0.0f), hiss = none; juce::Random rnd (4); for (auto& v : hiss) v = (rnd.nextFloat() - 0.5f) * 0.2f;
        const auto a = vtTrack (none, sr, {}), b = vtTrack (hiss, sr, {});
        line ("silence and hiss give no notes", a.notes.empty() && b.notes.empty(), juce::String ((int) b.notes.size()) + " in the hiss");
        std::vector<float> bad ((size_t) sr, std::numeric_limits<float>::quiet_NaN()); VoiceTracker t; t.prepare (sr);
        vtTrack (bad, sr, {}, 480, &t);
        line ("a sound card that gives nonsense does no harm", vtTrack (vtVoice (tune, sr), sr, {}, 480, &t).notes.size() >= 5);
    }
    // ---- the tuning of the song, its key, and a singer who is flat
    {
        Tuning q; q.steps = 24; VoiceSetup s; s.setTuning (q, nullptr, 0); s.followTuning = false;
        const auto r = vtTrack (vtVoice ({ { 60.0, 0.35, 0.07 }, { 61.5, 0.35, 0.07 }, { 63.5, 0.35, 0.07 }, { 67.0, 0.4 } }, sr, 8.0), sr, s);   // quarter tones: step 60 + 2 x semitones
        line ("quarter tones: the voice snaps to the steps of the tuning", r.are ({ 60, 63, 67, 74 }), r.list());
        const auto just = tuningFromDef (tuningPresets()[10]); VoiceSetup j; j.setTuning (just, nullptr, 0);
        const auto r2 = vtTrack (vtVoice ({ { 60.0, 0.4, 0.07 }, { 63.86, 0.4, 0.07 }, { 67.02, 0.4 } }, sr, 8.0), sr, j);
        line ("just intonation: C, a pure third, a pure fifth", r2.are ({ 60, 64, 67 }) && std::abs (j.pitch[64] - 63.8631f) < 0.01f, r2.list());
        VoiceSetup k; k.followTuning = false; k.setTuning (Tuning {}, &melodyScales()[0].notes, 0);
        const auto r3 = vtTrack (vtVoice ({ { 60.9, 0.35, 0.07 }, { 63.2, 0.35, 0.07 }, { 66.3, 0.4 } }, sr, 8.0), sr, k);
        bool inKey = r3.notes.size() == 3; for (auto& n : r3.notes) for (int p : { 1, 3, 6, 8, 10 }) if (n.last % 12 == p) inKey = false;
        line ("only notes of the key", inKey, r3.list());
        std::vector<VtNote> flat; for (double n : { 60.0, 62.0, 64.0, 65.0, 67.0, 65.0, 64.0, 62.0, 60.0 }) flat.push_back ({ n - 0.06 * (double) juce::jmin ((int) flat.size(), 7), 0.35, 0.07 });   // sinks to 42 cents flat
        auto tr = std::make_unique<VoiceTracker>(); tr->prepare (sr);
        const auto r4 = vtTrack (vtVoice (flat, sr, 10.0), sr, {}, 480, tr.get());
        line ("a singer who goes flat is followed", r4.are ({ 60, 62, 64, 65, 67, 65, 64, 62, 60 }) && tr->tuningCents() < -20.0f, r4.list() + ", " + num (tr->tuningCents(), 0) + " cents");
    }
    // ---- following the voice: the pitch itself, and the loudness
    {
        VoiceSetup s; s.exact = false; s.dynamics = true;
        const auto r = vtTrack (vtVoice ({ { 60, 1.2 } }, sr, 60.0), sr, s);
        float lo = 9.0f, hi = -9.0f; int n = 0; for (auto& e : r.all) if (e.kind == VoiceEvent::Bend) { lo = juce::jmin (lo, e.bend); hi = juce::jmax (hi, e.bend); ++n; }
        line ("follow my voice: the vibrato goes to the synth", r.notes.size() == 1 && n > 80 && lo < -0.4f && hi > 0.4f && lo > -0.9f && hi < 0.9f, num (lo, 2) + " to " + num (hi, 2) + " semitones, " + juce::String (n) + " steps");
        auto v = vtVoice ({ { 60, 1.2 } }, sr, 10.0); for (size_t i = 0; i < v.size(); ++i) { const double t = (double) i / sr; if (t > 0.9) v[i] *= 0.25f; }
        float a0 = 0.0f, a1 = 9.0f; for (auto& e : vtTrack (v, sr, s).all) if (e.kind == VoiceEvent::Bend) { a0 = juce::jmax (a0, e.amp); a1 = juce::jmin (a1, e.amp); }
        line ("the volume follows the voice", a0 > 0.85f && a1 < 0.45f, num (a0, 2) + " down to " + num (a1, 2));
    }
    // ---- beatbox
    {
        VoiceSetup s; s.mode = 1; const double st = 0.125;
        const std::vector<FtHit> hits = { { 0.2, 0 }, { 0.2 + 2 * st, 2 }, { 0.2 + 4 * st, 1 }, { 0.2 + 6 * st, 2 }, { 0.2 + 8 * st, 0 }, { 0.2 + 10 * st, 0 }, { 0.2 + 12 * st, 1 }, { 0.2 + 14 * st, 2 } };
        bool ok = true, quick = true; juce::String d; double worst = 0.0;
        for (double rate : { 44100.0, 48000.0, 96000.0 })
        {
            const bool twice = rate > 90000.0; const auto take = ftDrumTake (hits, twice ? rate * 0.5 : rate, 3.0);   // (96 kHz: the same sound as at 48)
            std::vector<float> in (take.getReadPointer (0), take.getReadPointer (0) + take.getNumSamples());
            if (twice) { std::vector<float> w (in.size() * 2 - 1); for (size_t i = 0; i < w.size(); ++i) w[i] = (i & 1) == 0 ? in[i / 2] : 0.5f * (in[i / 2] + in[i / 2 + 1]); in = std::move (w); }
            const auto r = vtTrack (in, rate, s, 256);
            bool good = r.hits.size() == hits.size(); for (size_t i = 0; good && i < hits.size(); ++i) { good = r.hits[i].second.note == hits[i].kind; const double late = std::abs (r.hits[i].first - hits[i].t); worst = juce::jmax (worst, late); if (late > 0.012) quick = false; }
            if (! good) { ok = false; d << rate << ":"; for (auto& h : r.hits) d << " " << h.second.note << "@" << num (h.first, 2); d << "; "; }
        }
        line ("beatbox: kick, snare and hats are told apart", ok, d);
        line ("beatbox: on time", ok && quick, "within " + num (worst * 1000.0) + " ms, about 30 ms after the hit");
        const auto loop = ftBeatTake (6, 44100.0); const std::vector<float> in (loop.getReadPointer (0), loop.getReadPointer (0) + loop.getNumSamples());
        A2NParams p; p.mode = 1; const auto whole = a2nDrums (loop, 44100.0, p); const auto r = vtTrack (in, 44100.0, s, 256);
        int found = 0, same = 0, want = 0; for (auto& h : whole.hits) { if (h.vel < 0.35f) continue; ++want; for (auto& g : r.hits) if (std::abs (g.first - h.t) < 0.03) { ++found; if (g.second.note == (h.voice == 4 ? 2 : h.voice)) ++same; break; } }
        line ("beatbox: a whole drum loop, against Audio to notes", want > 8 && found >= want * 8 / 10 && same >= found * 8 / 10, juce::String (found) + " of " + juce::String (want) + " hits, " + juce::String (same) + " the same drum");
    }
    // ---- the engine plays it, like a key
    auto synthSong = [] (Song& s)
    {
        s.initEmpty(); s.instruments.clear(); s.bpm = 120.0f; s.lpb = 4; s.ticks = 6; s.numTracks = 4;
        Instrument in; in.type = Instrument::Synth; in.name = "Sine"; in.wave = Instrument::Sine; in.attack = 0.002f; in.decay = 0.1f; in.sustain = 1.0f; in.release = 0.02f; in.gain = 0.6f;
        s.instruments.push_back (in); s.instruments.push_back (in);
        s.patterns.clear(); s.patterns.emplace_back (32); s.patterns.emplace_back (32); s.order = { 0, 1 };
    };
    // feeds a voice through the tracker into an engine, as the two callbacks of a sound card do, and gives the marks to a capture
    auto jam = [&] (Song& s, Engine& e, const std::vector<float>& in, const VoiceSetup& set, VoiceCapture* cap, int lateSamples, std::vector<float>* out = nullptr)
    {
        auto tr = std::make_unique<VoiceTracker>(); tr->prepare (sr); tr->set (set); e.voiceLate = lateSamples; juce::AudioBuffer<float> b (2, 480); int made = 0;
        for (size_t pos = 0; pos < in.size(); pos += 480)
        {
            b.clear(); e.getNextAudioBlock ({ &b, 0, 480 });
            if (out != nullptr) out->insert (out->end(), b.getReadPointer (0), b.getReadPointer (0) + 480);
            const float* ch[1] = { in.data() + pos };
            tr->process (ch, 1, (int) juce::jmin ((size_t) 480, in.size() - pos), [&] (const VoiceEvent& ev) { e.voiceSend ({ ev, ev.kind == VoiceEvent::Hit ? ev.note : 1, ev.kind == VoiceEvent::Hit ? 0 : 1 }); }, [] (const VoiceFrame&) {});
            VoiceMark m; while (e.voiceHeard (m)) { if (m.e.kind == VoiceEvent::On) ++made; if (cap != nullptr) cap->mark (m); }
        }
        juce::ignoreUnused (s); return made;
    };
    auto pitchAt = [&] (const std::vector<float>& a, double t)
    {
        std::vector<float> m (a.begin() + (long long) (t * sr), a.begin() + (long long) ((t + 0.12) * sr)); const auto tr = a2nPitchTrack (m, sr, 0.5f, 36, 96);
        std::vector<float> v; for (auto& f : tr.f) if (f.voiced) v.push_back (f.midi); return v.empty() ? 0.0f : a2nMedian (v);
    };
    {
        auto s = std::make_unique<Song>(); synthSong (*s); const auto ep = std::make_unique<Engine> (*s); Engine& e = *ep; e.prepareToPlay (480, sr);
        std::vector<float> out; const auto in = vtVoice ({ { 60, 0.4 }, { 67, 0.4, 0.1 }, { 64, 0.4 } }, sr, 15.0);
        const int made = jam (*s, e, in, {}, nullptr, 0, &out);
        const float p0 = pitchAt (out, 0.62), p1 = pitchAt (out, 1.02), p2 = pitchAt (out, 1.50);
        float tail = 0.0f; for (size_t i = out.size() - 4000; i < out.size(); ++i) tail = juce::jmax (tail, std::abs (out[i]));
        line ("the synth plays what is hummed, in tune, and stops with the voice", made == 3 && std::abs (p0 - 60.0f) < 0.1f && std::abs (p1 - 67.0f) < 0.1f && std::abs (p2 - 64.0f) < 0.1f && tail < 0.001f,
              num (p0, 2) + ", " + num (p1, 2) + ", " + num (p2, 2));
        // no hard jump: the pitch goes from one note to the next
        double jump = 0.0; for (size_t i = (size_t) (0.5 * sr); i + 1 < (size_t) (1.2 * sr); ++i) jump = juce::jmax (jump, (double) std::abs (out[i + 1] - out[i]));
        line ("without clicks", jump < 0.12, "the largest step is " + num (jump, 3));
        VoiceSetup f; f.exact = false; out.clear(); jam (*s, e, vtVoice ({ { 60.4, 0.8 } }, sr, 0.0), f, nullptr, 0, &out);
        line ("follow my voice: the pitch between the notes is played", std::abs (pitchAt (out, 0.8) - 60.4f) < 0.08f, num (pitchAt (out, 0.8), 2));
        Tuning q; q.steps = 24; s->tuning = q; VoiceSetup qs; qs.setTuning (q, nullptr, 0); qs.followTuning = false; out.clear(); jam (*s, e, vtVoice ({ { 61.45, 0.8 } }, sr, 0.0), qs, nullptr, 0, &out);
        line ("a quarter tone sounds as a quarter tone", std::abs (pitchAt (out, 0.8) - 61.5f) < 0.06f, num (pitchAt (out, 0.8), 2));
    }
    // ---- into the pattern, with the song: 120 BPM, a row is 125 ms. The singer sings on the beat that comes out of the loudspeaker, which is later than the engine.
    {
        const int late = 1440;   // 30 ms there and back
        auto sung = [&] (std::vector<std::pair<double, VtNote>> at, double total)   // notes at rows, as the microphone gets them
        {
            std::vector<float> in ((size_t) (total * sr), 0.0f);
            for (auto& [row, n] : at) { const auto v = vtVoice ({ n }, sr, 12.0, 0.0, 0.3f, 1.0f, 0.0f, 0.0); const size_t a = (size_t) (row * 0.125 * sr) + (size_t) late; for (size_t i = 0; i < v.size() && a + i < in.size(); ++i) in[a + i] += v[i]; }
            return in;
        };
        auto capOf = [&] (Song& s) { auto c = std::make_unique<VoiceCapture> (s); c->edit = [&s] (int p, const std::function<void (Pattern&)>& f) { f (s.patterns[(size_t) p]); }; return c; };
        {
            auto s = std::make_unique<Song>(); synthSong (*s); const auto ep = std::make_unique<Engine> (*s); Engine& e = *ep; e.prepareToPlay (480, sr); e.endOnWrap = true; auto c = capOf (*s); c->start (0, 0, true); e.play (0, 0);
            s->patterns[0].at (9, 1).note = 40; s->patterns[0].at (9, 1).inst = 0;   // (under a sung note: it goes)
            jam (*s, e, sung ({ { 4.0, { 60, 0.22 } }, { 8.0, { 64, 0.48 } }, { 16.0, { 67, 0.35 } }, { 24.1, { 65, 0.23 } } }, 4.6), {}, c.get(), late);
            const auto got = notesOf (*s, 1);
            line ("live capture: the notes are on the rows where they were sung, as long as they were sung", got == "4:60 6:off 8:64 12:off 16:67 19:off 24:65 26:off", got);
            line ("live capture: the track gets the instrument, the notes get a volume", s->tracks[1].inst == 1 && s->patterns[0].at (4, 1).inst == 1 && s->patterns[0].at (4, 1).vol > 60, juce::String (s->patterns[0].at (4, 1).vol));
        }
        {
            auto s = std::make_unique<Song>(); synthSong (*s); const auto ep = std::make_unique<Engine> (*s); Engine& e = *ep; e.prepareToPlay (480, sr); auto c = capOf (*s); c->start (0, 0, true); c->gridRows = 0; e.play (0, 0);
            jam (*s, e, sung ({ { 4.5, { 60, 0.3 } } }, 1.5), {}, c.get(), late);
            const auto& cell = s->patterns[0].at (4, 1);
            line ("live capture without a grid: half a row late becomes a note delay", cell.note == 60 && fxc::isExt (cell, 0xD) && std::abs (fxc::low (cell.fxVal) - 3) <= 1, notesOf (*s, 1) + ", delay " + juce::String (fxc::low (cell.fxVal)));
            auto s2 = std::make_unique<Song>(); synthSong (*s2); const auto e2p = std::make_unique<Engine> (*s2); Engine& e2 = *e2p; e2.prepareToPlay (480, sr); auto c2 = capOf (*s2); c2->start (0, 0, true); c2->gridRows = 4; e2.play (0, 0);
            jam (*s2, e2, sung ({ { 4.8, { 60, 0.3 } }, { 11.4, { 62, 0.3 } } }, 2.4), {}, c2.get(), late);
            line ("live capture to the beat", s2->patterns[0].at (4, 1).note == 60 && s2->patterns[0].at (12, 1).note == 62, notesOf (*s2, 1));
        }
        {   // over the end of the pattern: into the next one, and round and round when the pattern repeats
            auto s = std::make_unique<Song>(); synthSong (*s); const auto ep = std::make_unique<Engine> (*s); Engine& e = *ep; e.prepareToPlay (480, sr); auto c = capOf (*s); c->start (0, 0, true); e.play (0, 0);
            jam (*s, e, sung ({ { 30.0, { 60, 0.5 } }, { 35.9, { 62, 0.3 } } }, 5.2), {}, c.get(), late);
            const auto& b = s->patterns[1];
            line ("live capture over the end of a pattern: the note ends in the next one", s->patterns[0].at (30, 1).note == 60 && b.at (2, 1).note == kNoteOff && b.at (4, 1).note == 62, notesOf (*s, 1));
            auto s2 = std::make_unique<Song>(); synthSong (*s2); const auto e2p = std::make_unique<Engine> (*s2); Engine& e2 = *e2p; e2.prepareToPlay (480, sr); e2.loopPattern = true; auto c2 = capOf (*s2); c2->start (0, 0, true); e2.play (0, 0);
            jam (*s2, e2, sung ({ { 4.0, { 60, 0.22 } }, { 36.0, { 69, 0.22 } }, { 43.95, { 71, 0.22 } }, { 64.02, { 72, 0.22 } } }, 8.9), {}, c2.get(), late);
            line ("live capture in a pattern that repeats: the next round writes over the one before", s2->patterns[0].at (4, 1).note == 69 && s2->patterns[0].at (12, 1).note == 71 && s2->patterns[0].at (0, 1).note == 72 && s2->patterns[1].at (4, 1).note == kNone, notesOf (*s2, 1));
        }
        {   // without the song: the first note is on the cursor
            auto s = std::make_unique<Song>(); synthSong (*s); const auto ep = std::make_unique<Engine> (*s); Engine& e = *ep; e.prepareToPlay (480, sr); auto c = capOf (*s); c->start (0, 8, false);
            jam (*s, e, sung ({ { 10.3, { 60, 0.22 } }, { 14.3, { 62, 0.22 } }, { 40.3, { 64, 0.2 } } }, 6.0), {}, c.get(), late);
            line ("live capture without the song: from the cursor, in the tempo of the song", s->patterns[0].at (8, 1).note == 60 && s->patterns[0].at (12, 1).note == 62 && c->written == 2 && c->full, notesOf (*s, 1));
        }
        {   // beatbox into three tracks
            auto s = std::make_unique<Song>(); synthSong (*s); const auto ep = std::make_unique<Engine> (*s); Engine& e = *ep; e.prepareToPlay (480, sr); auto c = capOf (*s); c->start (0, 0, true); e.play (0, 0);
            const double r = 0.125; const auto take = ftDrumTake ({ { 0.03 + 2 * r, 0 }, { 0.03 + 4 * r, 2 }, { 0.03 + 6 * r, 1 }, { 0.03 + 8 * r, 2 }, { 0.03 + 10 * r, 0 }, { 0.03 + 14 * r, 1 } }, sr, 2.4);
            VoiceSetup b; b.mode = 1; jam (*s, e, { take.getReadPointer (0), take.getReadPointer (0) + take.getNumSamples() }, b, c.get(), late);
            const auto got = notesOf (*s, 0) + " | " + notesOf (*s, 1) + " | " + notesOf (*s, 2);
            line ("live capture of beatbox: kick, snare and hats on their tracks and rows", got == "2:60 10:60 | 6:60 14:60 | 4:60 8:60", got);
        }
        {   // the window: from the microphone to the pattern, with a count-in, and the beatbox on the tracks it finds
            const auto was = Config::get().voice; const int count = Config::get().recCount; Config::get().voice = {}; Config::get().recCount = 1;
            {
                juce::AudioDeviceManager dm; auto s = std::make_unique<Song>(); synthSong (*s); s->tracks[0].inst = 0; s->tracks[2].inst = 1; s->instruments[0].name = "My kick"; s->instruments[1].name = "Hihat closed";
                const auto ep = std::make_unique<Engine> (*s); Engine& e = *ep; e.prepareToPlay (480, sr);
                VoicePanel p (dm, *s, e); p.prepareAt (sr, late); p.target = [] { return std::pair<int, int> { 1, 0 }; }; p.cursor = [] { return std::pair<int, int> { 0, 5 }; };
                p.capture.edit = [&s] (int k, const std::function<void (Pattern&)>& fn) { fn (s->patterns[(size_t) k]); };
                int plays = 0, stops = 0; p.playPattern = [&] (int bars) { e.loopPattern = true; e.playCounted (0, 0, bars); ++plays; }; p.stopSong = [&] { e.stop(); ++stops; };
                auto run = [&] (const std::vector<float>& in) { juce::AudioBuffer<float> b (2, 480); int k = 0; for (size_t at = 0; at + 480 <= in.size(); at += 480) { b.clear(); e.getNextAudioBlock ({ &b, 0, 480 }); const float* ch[1] = { in.data() + at }; p.feed (ch, 1, 480); if (++k % 3 == 0) p.testTick (0.03); } };
                p.testTick (0.0); run (std::vector<float> ((size_t) (0.5 * sr), 0.0f));
                p.startCapture();   // one bar of counting = 16 rows = 2 s
                run (sung ({ { 6.0, { 70, 0.3 } }, { 20.0, { 60, 0.22 } }, { 24.0, { 64, 0.22 } } }, 5.4));
                const bool going = p.capture.running(); p.stopCapture();
                const auto got = notesOf (*s, 1);
                line ("the window: what is sung after the count-in is on its rows, what is sung during it is not", going && plays == 1 && stops == 1 && got == "4:60 6:off 8:64 10:off", got);
                Config::get().voice.mode = 1; p.testTick (0.0); p.testTick (0.0);
                const double r = 0.125; const auto take = ftDrumTake ({ { 0.1, 0 }, { 0.1 + 2 * r, 2 }, { 0.1 + 4 * r, 0 } }, sr, 1.2); std::vector<float> in (take.getReadPointer (0), take.getReadPointer (0) + take.getNumSamples()); in.insert (in.begin(), (size_t) (0.3 * sr), 0.0f);
                Config::get().voice.withSong = false; p.startCapture(); run (in); p.stopCapture();
                line ("the window: a beatbox finds the kick and the hats by their names, from the row of the cursor", s->patterns[0].at (5, 0).note == 60 && s->patterns[0].at (9, 0).note == 60 && s->patterns[0].at (7, 2).note == 60, notesOf (*s, 0) + " | " + notesOf (*s, 2));
            }
            Config::get().voice = was; Config::get().recCount = count;
        }
        {   // an engine that nobody sings to makes the same sound as before: not one sample moves
            auto s = std::make_unique<Song>(); s->initDemo(); auto play = [&] (bool idle) { const auto ep = std::make_unique<Engine> (*s); Engine& e = *ep; e.prepareToPlay (480, sr); if (idle) { VoiceEvent x; x.kind = VoiceEvent::Silence; e.voiceSend ({ x, 0, 0 }); } e.play (0, 0); std::vector<float> o; juce::AudioBuffer<float> b (2, 480); for (int i = 0; i < 300; ++i) { b.clear(); e.getNextAudioBlock ({ &b, 0, 480 }); o.insert (o.end(), b.getReadPointer (0), b.getReadPointer (0) + 480); } return o; };
            line ("a song without a singer does not change", play (false) == play (true));
        }
    }
    return log;
}
} // namespace tk
