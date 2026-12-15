#pragma once
// The voice as an instrument (0.3.267): what is hummed, sung, whistled or beatboxed into a microphone becomes notes at once.
//   melody    the pitch tracker of "Audio to notes" (YIN, a2nDip) runs on the input as it comes in: a signal of about 11 kHz, a frame every 10 ms. The rules that cut a
//             take into notes are the same ones, on the last frames only: a note ends where the voice stops, where the pitch moves to another note for a few frames, and
//             where the level jumps again on the same pitch. A frame that is an octave off does not count (the octave nearest the note before wins, when the signal allows
//             it). The pitch snaps to the steps of the song's tuning (and to its key, when asked), and a singer who is always a bit flat is followed.
//   beatbox   the two onset detectors and the sorting by spectrum of "Audio to notes": kick, snare, hi-hat, about 30 ms after the hit.
// VoiceTracker::process() runs on the audio thread: everything it needs is made in prepare(), and it never allocates, waits or touches the song.
// The notes go to the engine (Engine::voiceSend), which plays them as it plays a keyboard, and says where the song was (VoiceMark). VoiceCapture writes those into the
// pattern, on the message thread.
#include "VoiceEvents.h"
#include "AudioToNotes.h"

namespace tk
{
class VoiceTracker
{
public:
    void prepare (double deviceRate)   // (never while process() runs)
    {
        sr = juce::jmax (8000.0, deviceRate);
        x.assign (kWin, 0.0f); d.assign (1024, 0.0f); cm.assign (1024, 1.0f);
        held.assign (2048, 0.0f); sorted.assign (2048, 0.0f);
        raw.assign (kRaw, 0.0f); rawH.assign (kRaw, 0.0f);
        fa.assign (kFft, {}); fb.assign (kFft, {});
        configure(); reset();
    }
    void set (const VoiceSetup& s) { const juce::SpinLock::ScopedLockType sl (setLock); next = s; fresh = true; }
    double rate() const { return sr; }
    float level() const { return shownLevel.load(); }
    float tuningCents() const { return shownTune.load() * 100.0f; }

    // in: the input channels (averaged). emit (const VoiceEvent&) is called for what happened in this block, frame (const VoiceFrame&) for the picture.
    template <typename Emit, typename Frame> void process (const float* const* in, int nIn, int n, Emit&& emit, Frame&& frame)
    {
        if (x.empty()) return;
        {
            const juce::SpinLock::ScopedTryLockType tl (setLock);
            if (tl.isLocked() && fresh)
            {
                fresh = false;
                if (next.mode != now.mode || next.range != now.range) { endNote (count, count + n, emit); now = next; configure(); reset (count); }
                else now = next;
            }
        }
        const juce::int64 end = count + n;
        for (int i = 0; i < n; ++i)
        {
            float v = 0.0f;
            for (int c = 0; c < nIn; ++c) if (in[c] != nullptr) v += in[c][i];
            if (nIn > 1) v /= (float) nIn;
            if (! std::isfinite (v)) v = 0.0f;
            ++count;
            if (now.mode == 0) melodySample (v, end, emit, frame);
            else beatSample (v, end, emit, frame);
        }
    }

    // About how long a note sounds before it is recognised, in seconds (shown in the window; the sound card comes on top of it)
    double listening() const { return now.mode == 1 ? 0.029 : (double) (W + tauMax) / rd * 0.55 + 0.02; }

private:
    static constexpr int kWin = 2048, kRaw = 32768, kFft = 2048;

    void configure()
    {
        static const int lo[3] = { 33, 36, 57 }, hi[3] = { 69, 88, 103 };
        const int r = juce::jlimit (0, 2, now.range);
        dec = juce::jmax (1, (int) std::lround (sr / (r == 2 ? 22050.0 : 11025.0)));
        rd = sr / (double) dec;
        const double fLo = 440.0 * std::pow (2.0, (lo[r] - 69) / 12.0), fHi = 440.0 * std::pow (2.0, (hi[r] - 69) / 12.0);
        tauMin = juce::jmax (2, (int) std::floor (rd / fHi)); tauMax = juce::jmin ((int) std::ceil (rd / fLo), 700);
        W = juce::jmax (tauMax, (int) (rd * 0.018));
        hop = juce::jlimit (1, 1024, (int) std::lround (rd * 0.01));
        hpA = 1.0f - std::exp (-6.2831853f * 40.0f / (float) rd);
        hopB = 128; for (double q = sr; q > 64000.0 && hopB < 1024; q *= 0.5) hopB *= 2;
        ahB = 1.0f - std::exp (-6.2831853f * 600.0f / (float) sr);
        fftN = 1024; while (fftN < (int) (0.02 * sr) && fftN < kFft) fftN *= 2;
    }
    void reset (juce::int64 at = 0)
    {
        count = at;
        std::fill (x.begin(), x.end(), 0.0f); std::fill (raw.begin(), raw.end(), 0.0f); std::fill (rawH.begin(), rawH.end(), 0.0f);
        acc = 0.0f; accN = 0; lp = 0.0f; sinceHop = 0; heldN = 0;
        playing = -1; struck = -1; run = gap = dev = 0; loud = 0.05f; floorL = 0.0f; riseAt = -1; wasLoud = false; lastPitch = -100.0f; lastPitchAge = 1000;
        for (auto& h : hist) h = 0.0f;
        for (auto& e : hopLev) e = 0.0f;
        lp1 = lp2 = 0.0f; sinceB = 0; pend = -1; lastHit = at - (juce::int64) sr; pkA = pkH = 0.02f;
        for (auto& r : env) for (auto& e : r) e = 0.0f;
        envN = 0;
    }

    // ------------------------------------------------------------ melody
    template <typename Emit, typename Frame> void melodySample (float v, juce::int64 end, Emit&& emit, Frame&& frame)
    {
        acc += v;
        if (++accN < dec) return;
        float s = acc / (float) dec; acc = 0.0f; accN = 0;
        lp += hpA * (s - lp); s -= lp;                                            // no DC / rumble
        newest[sinceHop] = s;
        if (++sinceHop < hop) return;
        sinceHop = 0;
        std::memmove (x.data(), x.data() + hop, sizeof (float) * (size_t) (kWin - hop));
        std::memcpy (x.data() + kWin - hop, newest, sizeof (float) * (size_t) hop);
        melodyFrame (end, emit, frame);
    }

    static float med3 (float a, float b, float c) { return juce::jmax (juce::jmin (a, b), juce::jmin (juce::jmax (a, b), c)); }

    template <typename Emit, typename Frame> void melodyFrame (juce::int64 end, Emit&& emit, Frame&& frame)
    {
        const float* p = x.data() + kWin - (W + tauMax);
        auto rms = [] (const float* q, int n) { double e = 0.0; for (int i = 0; i < n; ++i) e += (double) q[i] * q[i]; return (float) std::sqrt (e / juce::jmax (1, n)); };
        const float lev = rms (x.data() + kWin - 2 * hop, 2 * hop), lev1 = rms (x.data() + kWin - hop, hop);
        shownLevel = lev;
        loud = juce::jmax (lev, loud * 0.9994f, 0.004f);                           // the loud parts of the singer (falls 0.5 dB a second)
        floorL = lev < floorL || floorL <= 0.0f ? lev : juce::jmin (floorL * 1.002f + 1.0e-7f, loud * 0.1f);
        const float gate = juce::jmax (std::pow (10.0f, (-42.0f - 16.0f * now.sens) / 20.0f), juce::jmax (floorL * 2.5f, loud * std::pow (10.0f, (-22.0f - 16.0f * now.sens) / 20.0f)));
        const bool loudNow = lev >= (playing >= 0 ? gate * 0.7f : gate);
        const juce::int64 hopRaw = (juce::int64) hop * dec;
        if (loudNow && ! wasLoud) riseAt = count - hopRaw;
        wasLoud = loudNow;

        const float thr = 0.10f + 0.15f * (1.0f - now.sens);
        float midi = 0.0f; bool voiced = false;
        if (loudNow)
            if (int best = a2nDip (p, W, tauMin, tauMax, thr, d.data(), cm.data()); best > 0)
            {
                if (lastPitchAge < 60)                                              // the octave: the one nearest the note before, when its dip is there as well
                {
                    const float m0 = midiOf (a2nLag (cm.data(), best, tauMax));
                    auto dipBy = [&] (int c) { int b = juce::jlimit (tauMin, tauMax - 1, c); for (int k = -2; k <= 2; ++k) if (const int q = c + k; q >= tauMin && q < tauMax && cm[(size_t) q] < cm[(size_t) b]) b = q; return b; };
                    if (std::abs (m0 - 12.0f - lastPitch) < 1.0f && best * 2 < tauMax) { const int b = dipBy (best * 2); if (cm[(size_t) b] < cm[(size_t) best] - 0.05f) best = b; }
                    else if (std::abs (m0 + 12.0f - lastPitch) < 1.0f && best / 2 >= tauMin) { const int b = dipBy (best / 2); if (cm[(size_t) b] < thr + 0.12f) best = b; }
                }
                float lag = a2nLag (cm.data(), best, tauMax);
                for (int k = 2; (int) (lag * (float) k) + 2 < tauMax && k <= 8; k *= 2)     // a few periods measured together: finer than one (it matters for a whistle)
                {
                    const int c = (int) std::lround (lag * (float) k); int b = c;
                    for (int q = c - 1; q <= c + 1; ++q) if (cm[(size_t) q] < cm[(size_t) b]) b = q;
                    if (cm[(size_t) b] > thr + 0.05f) break;
                    lag = a2nLag (cm.data(), b, tauMax) / (float) k;
                }
                midi = midiOf (lag); voiced = midi > 12.0f && midi < 120.0f;
            }
        if (voiced) { lastPitch = midi; lastPitchAge = 0; } else ++lastPitchAge;

        // where the level jumps again: against the quietest of the last frames
        float quiet = 1.0f; for (float q : hopLev) quiet = juce::jmin (quiet, q);
        const bool jump = lev1 > gate && 20.0f * std::log10 ((lev1 + 1.0e-5f) / (quiet + 1.0e-5f)) > 13.0f - 8.0f * now.sens;
        for (int i = 4; i > 0; --i) hopLev[i] = hopLev[i - 1];
        hopLev[0] = lev1;

        follow (voiced, midi, lev, jump, end, emit);
        frame (VoiceFrame { voiced ? midi - tune + 12.0f * (float) now.octave : 0.0f, lev, playing, voiced });
    }
    float midiOf (float lag) const { return (float) (69.0 + 12.0 * std::log2 (rd / (double) juce::jmax (1.0f, lag) / 440.0)); }

    // The rules that make notes of the frames
    template <typename Emit> void follow (bool voiced, float midi, float lev, bool jump, juce::int64 end, Emit&& emit)
    {
        const juce::int64 hopRaw = (juce::int64) hop * dec, half = (juce::int64) ((W + tauMax) / 2) * dec;   // half: a frame tells about the middle of what it looked at
        if (! voiced)
        {
            ++gap;
            if (playing >= 0 && gap >= 3) endNote (juce::jmax (startAt + hopRaw, count - gap * hopRaw), end, emit);
            if (gap >= 2) { run = 0; dev = 0; }
            return;
        }
        gap = 0;
        hist[2] = hist[1]; hist[1] = hist[0]; hist[0] = midi; ++run;
        const float sm = (run >= 3 ? med3 (hist[0], hist[1], hist[2]) : midi) - tune + 12.0f * (float) now.octave;
        if (playing < 0)
        {
            const bool steady = run >= 2 && std::abs (hist[0] - hist[1]) < 0.6f && (run >= 3 || lev > loud * 0.12f);
            if (! steady && run < 6) return;                                        // (a voice that scoops up to its note)
            const juce::int64 from = riseAt >= 0 && count - riseAt < (juce::int64) (0.14 * sr) ? riseAt : count - run * hopRaw;
            begin (now.nearest (sm), sm, lev, from, false, end, emit);
            return;
        }
        ++age;
        // the same pitch again
        if (jump && age >= 6) { const auto at = count - hopRaw; const int n = playing; endNote (at, end, emit); begin (n, sm, lev, at, false, end, emit); return; }
        // another note
        const int s = now.nearest (sm);
        const float dNow = std::abs (sm - now.pitch[(size_t) playing]), dNew = std::abs (sm - now.pitch[(size_t) s]), move = std::abs (now.pitch[(size_t) s] - now.pitch[(size_t) playing]);
        if (s != playing && dNow - dNew > juce::jmin (0.3f, 0.3f * move)) ++dev; else dev = 0;
        const bool octaveJump = std::abs (move - 12.0f) < 0.6f || std::abs (move - 24.0f) < 0.6f;
        if (dev >= (octaveJump ? 5 : 3))
        {
            const juce::int64 at = juce::jmax (startAt + hopRaw, count - (dev - 1) * hopRaw - half);
            if (age < 10 && move <= 2.6f)   // the note had only just begun: it is the same one, which was still looking for its pitch
            {
                playing = s; dev = 0; heldN = 0;
                VoiceEvent e; e.kind = VoiceEvent::Bend; e.id = id; e.note = struck; e.bend = now.pitch[(size_t) s] - now.pitch[(size_t) struck]; e.glide = now.glide; e.amp = ampNow (lev); e.behind = (int) (end - count);
                emit (e);
            }
            else { const float was = now.exact ? now.pitch[(size_t) playing] : sm; endNote (at, end, emit); begin (s, was, lev, at, true, end, emit); }
            return;
        }
        if (heldN < (int) held.size()) held[(size_t) heldN++] = midi;
        if (! now.exact || now.dynamics)
        {
            VoiceEvent e; e.kind = VoiceEvent::Bend; e.id = id; e.note = struck; e.glide = (float) hopRaw / (float) sr; e.behind = (int) (end - count); e.amp = ampNow (lev);
            e.bend = now.exact ? now.pitch[(size_t) playing] - now.pitch[(size_t) struck] : sm - now.pitch[(size_t) struck];
            emit (e);
        }
    }
    float ampNow (float lev) const { return now.dynamics ? juce::jlimit (0.08f, 1.6f, std::pow (lev / juce::jmax (1.0e-5f, startLev), 0.8f)) : 1.0f; }

    template <typename Emit> void begin (int note, float from, float lev, juce::int64 at, bool joined, juce::int64 end, Emit&& emit)
    {
        playing = struck = note; age = 0; dev = 0; heldN = 0; startAt = at; startLev = lev;
        VoiceEvent e; e.kind = VoiceEvent::On; e.id = ++id; e.note = note;
        e.vel = (float) std::pow (juce::jlimit (0.15, 1.0, (double) lev / (double) loud), 0.7);
        const float off = juce::jlimit (-12.0f, 12.0f, from - now.pitch[(size_t) note]);
        e.from = joined || ! now.exact ? off : 0.0f; e.bend = now.exact ? 0.0f : off; e.glide = now.exact ? now.glide : 0.01f;
        e.behind = (int) juce::jlimit ((juce::int64) 0, (juce::int64) (sr * 0.5), end - at);
        emit (e);
    }
    template <typename Emit> void endNote (juce::int64 at, juce::int64 end, Emit&& emit)
    {
        if (playing < 0) return;
        VoiceEvent e; e.kind = VoiceEvent::Off; e.id = id; e.note = playing; e.behind = (int) juce::jlimit ((juce::int64) 0, (juce::int64) (sr * 0.5), end - at);
        if (heldN >= 5)                                                             // the whole note: the median of its middle part
        {
            const int a = heldN / 5, n = heldN - 2 * a;
            std::copy (held.begin() + a, held.begin() + a + n, sorted.begin());
            std::nth_element (sorted.begin(), sorted.begin() + n / 2, sorted.begin() + n);
            const float m = sorted[(size_t) (n / 2)] - tune + 12.0f * (float) now.octave;
            e.note = now.nearest (m);
            if (now.followTuning && heldN >= 8) { const float off = m - now.pitch[(size_t) e.note]; if (std::abs (off) < 0.5f) tune = juce::jlimit (-0.5f, 0.5f, tune + 0.35f * off); }
        }
        if (! now.followTuning) tune = 0.0f;
        shownTune = tune;
        playing = struck = -1; heldN = 0; dev = 0;
        emit (e);
    }

    // ------------------------------------------------------------ beatbox
    static float rawAt (const std::vector<float>& v, juce::int64 i) { return v[(size_t) (i & (kRaw - 1))]; }

    template <typename Emit, typename Frame> void beatSample (float v, juce::int64 end, Emit&& emit, Frame&& frame)
    {
        const juce::int64 at = count - 1;
        lp1 += ahB * (v - lp1); const float h1 = v - lp1; lp2 += ahB * (h1 - lp2); const float h2 = h1 - lp2;
        raw[(size_t) (at & (kRaw - 1))] = v; rawH[(size_t) (at & (kRaw - 1))] = h2;
        pkA = juce::jmax (pkA, std::abs (v)); pkH = juce::jmax (pkH, std::abs (h2));
        if (++sinceB < hopB) return;
        sinceB = 0;
        pkA = juce::jmax (0.02f, pkA * 0.9998f); pkH = juce::jmax (0.01f, pkH * 0.9998f);
        double ea = 0.0, eh = 0.0;
        for (int i = 0; i < 2 * hopB; ++i) { const double a = rawAt (raw, at - i), h = rawAt (rawH, at - i); ea += a * a; eh += h * h; }
        const float e[2] = { (float) std::sqrt (ea / (2 * hopB)), (float) std::sqrt (eh / (2 * hopB)) };
        shownLevel = e[0];
        const float sd = juce::jlimit (0.0f, 1.0f, 0.4f + 1.2f * now.sens), thr = 16.0f - 12.0f * sd;
        const float gate = juce::jmax (std::pow (10.0f, (-40.0f - 14.0f * now.sens) / 20.0f), 0.05f * pkA);
        bool on = false;
        for (int c = 0; c < 2; ++c)
        {
            float avg = 0.0f; for (int k = 0; k < 6; ++k) avg += env[c][k]; avg /= 6.0f;
            if (envN >= 6 && e[c] > (c == 0 ? gate : gate * 0.35f) && 20.0f * std::log10 ((e[c] + 1.0e-4f) / (avg + 1.0e-4f)) >= thr) on = true;
            for (int k = 5; k > 0; --k) env[c][k] = env[c][k - 1];
            env[c][0] = e[c];
        }
        ++envN;
        const juce::int64 s = at + 1 - 2 * hopB;
        if (on && pend < 0 && s - lastHit > (juce::int64) (0.06 * sr)) pend = s;
        if (pend >= 0 && at + 1 - pend >= (juce::int64) juce::jmax (fftN, (int) (0.026 * sr))) { const auto h = pend; pend = -1; sortHit (h, at + 1, end, emit, frame); }
    }
    template <typename Emit, typename Frame> void sortHit (juce::int64 s, juce::int64 e, juce::int64 end, Emit&& emit, Frame&& frame)
    {
        const int before = (int) (0.04 * sr); const float a1 = 1.0f - std::exp (-6.2831853f * 200.0f / (float) sr);
        float l1 = 0.0f, pk = 0.0f, pH = 0.0f; double lowA = 0.0, lowB = 0.0, all = 0.0;
        for (juce::int64 i = s - before - 256; i < e; ++i)
        {
            const float v = i < 0 ? 0.0f : rawAt (raw, i);
            l1 += a1 * (v - l1);
            if (i < s - before) continue;
            if (i < s) { lowB += (double) l1 * l1; continue; }
            all += (double) v * v; lowA += (double) l1 * l1; pk = juce::jmax (pk, std::abs (v)); pH = juce::jmax (pH, std::abs (rawAt (rawH, i)));
        }
        if (all < 1.0e-9) return;
        const double lowFrac = lowA / all, rise = (lowA / (double) (e - s)) / (lowB / (double) before + 1.0e-9);
        const bool kick = (lowFrac > 0.5 && rise > 2.0) || (lowFrac > 0.7 && rise > 1.4);
        double high = 0.0;
        if (! kick)
        {
            const int N = fftN;
            fa.resize ((size_t) N); fb.resize ((size_t) N);                          // (never more than prepare() made: no allocation)
            for (int i = 0; i < N; ++i)
            {
                const float w = 0.5f - 0.5f * std::cos (6.2831853f * (float) i / (float) N);
                fa[(size_t) i] = rawAt (raw, s + i) * w; fb[(size_t) i] = s - N + i >= 0 ? rawAt (raw, s - N + i) * w : 0.0f;
            }
            a2nFft (fa); a2nFft (fb);
            const double fHi = juce::jmin (6000.0, 0.27 * sr); double hi = 0.0, fr = 0.0, total = 0.0, frLo = 0.0;
            for (int q = 1; q < N / 2; ++q)
            {
                const double f = (double) q * sr / (double) N;
                if (f < 120.0) continue;
                const double ex = (double) std::norm (fa[(size_t) q]), en = juce::jmax (0.0, ex - (double) std::norm (fb[(size_t) q]));
                total += ex; fr += en; if (f >= fHi) hi += en; if (f < 500.0) frLo += en;
            }
            if (total > 0.0 && fr < 0.05 * total) return;                             // nothing new: the ring of the hit before
            if (lowFrac > 0.9 && rise < 0.95 && frLo > 0.6 * fr) return;
            high = fr > 0.0 ? hi / fr : 0.0;
        }
        lastHit = s;
        VoiceEvent v; v.kind = VoiceEvent::Hit; v.id = ++id; v.note = kick ? 0 : high > 0.55 ? 2 : 1;
        v.vel = (float) std::pow (juce::jlimit (0.15, 1.0, kick ? (double) pk / pkA : (double) pH / pkH), 0.7); v.behind = (int) (end - s);
        emit (v);
        frame (VoiceFrame { 0.0f, pk, v.note, true });
    }

    juce::SpinLock setLock; VoiceSetup next, now; bool fresh = false;
    double sr = 48000.0, rd = 12000.0;
    juce::int64 count = 0;                                                            // input samples so far
    // melody
    int dec = 4, hop = 120, W = 220, tauMin = 8, tauMax = 170, accN = 0, sinceHop = 0;
    float hpA = 0.02f, acc = 0.0f, lp = 0.0f, newest[1024] {};
    std::vector<float> x, d, cm, held, sorted;
    float hist[3] {}, hopLev[5] {}, loud = 0.05f, floorL = 0.0f, tune = 0.0f, lastPitch = -100.0f, startLev = 0.1f;
    int playing = -1, struck = -1, id = 0, run = 0, gap = 0, dev = 0, age = 0, heldN = 0, lastPitchAge = 1000;   // playing: the note it is; struck: the one the engine was told to play
    juce::int64 startAt = 0, riseAt = -1; bool wasLoud = false;
    // beatbox
    int hopB = 128, sinceB = 0, envN = 0, fftN = 1024;
    float ahB = 0.1f, lp1 = 0.0f, lp2 = 0.0f, pkA = 0.02f, pkH = 0.02f, env[2][6] {};
    std::vector<float> raw, rawH; std::vector<std::complex<float>> fa, fb;
    juce::int64 pend = -1, lastHit = 0;
    std::atomic<float> shownLevel { 0.0f }, shownTune { 0.0f };
};

// ---------------------------------------------------------------- into the pattern
class VoiceCapture
{
public:
    explicit VoiceCapture (Song& s) : song (s) {}
    std::function<void (int, const std::function<void (Pattern&)>&)> edit;   // changes a pattern as one step of undo
    int gridRows = 1;           // 0 keep the timing, 1 every row, 2 every 2 rows, lpb every beat
    bool velocity = true;       // how loud it was sung goes into the volume column
    int written = 0;
    bool full = false;          // without the song: the pattern is over

    void start (int orderSlot, int cursorRow, bool song_) { active = true; withSong = song_; baseOrder = orderSlot; baseRow = cursorRow; t0 = -1.0; open = false; written = 0; full = false; lastAt = -1.0; }
    void stop() { active = open = false; }
    bool running() const { return active; }

    // True: something was written
    bool mark (const VoiceMark& m)
    {
        if (! active) return false;
        if (withSong && ! m.playing && m.e.kind != VoiceEvent::Off) return false;       // (counting in, or the song has stopped)
        if (m.e.kind == VoiceEvent::Hit)
        {
            if (m.track < 0 || m.track >= song.numTracks) return false;
            const auto s = settle (place (m));
            if (s.order < 0) return false;
            Cell c; c.note = 60; c.inst = m.inst; if (velocity) c.vol = juce::jlimit (16, 128, (int) std::lround (24.0f + 104.0f * m.e.vel));
            if (s.delay > 0) fxc::setDelay (c, s.delay);
            edit (song.order[(size_t) s.order], [&] (Pattern& p) { p.at (s.row, m.track) = c; });
            claim (m); ++written;
            return true;
        }
        if (m.e.kind == VoiceEvent::On) { first = m; from = place (m); open = from.order >= 0; return false; }
        if (m.e.kind != VoiceEvent::Off || ! open || m.e.id != first.e.id) return false;
        open = false;
        if (first.track < 0 || first.track >= song.numTracks) return false;
        Spot till = from;
        if (withSong && ! m.playing) till.row += ((m.clock - m.back) - (first.clock - first.back)) / juce::jmax (1.0, first.rowSamples);   // (the song stopped under the note)
        else till = place (m);
        const auto a = settle (from); auto b = settle (till, true);
        const double at = first.clock - first.back;
        if (a.order < 0 || (a.order == lastPlace.order && a.row == lastPlace.row && lastAt >= 0.0 && at - lastAt < first.rowSamples * juce::jmax (1.0, (double) gridRows))) return false;   // two notes on one row: the first one stays
        lastPlace = a; lastAt = at;
        const int col = first.track;
        Cell c; c.note = m.e.note; c.inst = first.inst; if (velocity) c.vol = juce::jlimit (1, 128, (int) std::lround (30.0f + 98.0f * first.e.vel));
        if (a.delay > 0) fxc::setDelay (c, a.delay);
        auto notes = [] (Cell& q) { if (q.note != kNone) q = Cell {}; };                // (the notes of before that are under the new one)
        const bool here = b.order == a.order && b.row >= a.row && (m.clock - first.clock) < 600.0 * first.rowSamples;
        if (here && b.row == a.row) b.row = a.row + 1;
        edit (song.order[(size_t) a.order], [&] (Pattern& p)
        {
            p.at (a.row, col) = c;
            const int to = here ? juce::jmin (b.row, p.numRows) : p.numRows;
            for (int r = a.row + 1; r < to; ++r) notes (p.at (r, col));
            if (here && b.row < p.numRows && p.at (b.row, col).note == kNone) { Cell off; off.note = kNoteOff; p.at (b.row, col) = off; }
        });
        if (! here && b.order >= 0 && b.row > 0)                                        // it went on in the next pattern (or in the next round of this one)
            edit (song.order[(size_t) b.order], [&] (Pattern& p)
            {
                for (int r = 0; r < juce::jmin (b.row, p.numRows); ++r) if (! (b.order == a.order && r >= a.row)) notes (p.at (r, col));
                if (b.row < p.numRows && ! (b.order == a.order && b.row >= a.row) && p.at (b.row, col).note == kNone) { Cell off; off.note = kNoteOff; p.at (b.row, col) = off; }
            });
        claim (first); ++written;
        return true;
    }

private:
    struct Spot { int order = -1; double row = 0.0; bool loop = false; };
    struct Place { int order = -1, row = 0, delay = 0; };
    int rowsOf (int o) const { return o >= 0 && o < (int) song.order.size() ? song.patterns[(size_t) song.order[(size_t) o]].numRows : 0; }

    Spot place (const VoiceMark& m)
    {
        if (withSong)
        {
            const double back = juce::jmin (m.back, juce::jmax (0.0, m.played)) / juce::jmax (1.0, m.rowSamples);   // (not before the song began)
            Spot s { juce::jlimit (0, juce::jmax (0, (int) song.order.size() - 1), m.order), m.row - back, m.loop };
            for (int k = 0; k < 64 && s.row < 0.0; ++k)
            {
                if (! s.loop && s.order == 0) { s.row = 0.0; break; }
                if (! s.loop) --s.order;
                if (rowsOf (s.order) < 1) { s.row = 0.0; break; }
                s.row += rowsOf (s.order);
            }
            return s;
        }
        const double t = (m.clock - m.back) / juce::jmax (1.0, m.rate);
        if (t0 < 0.0) t0 = t;                                                            // without the song the first note is on the row of the cursor
        return { baseOrder, (double) baseRow + (t - t0) / juce::jmax (1.0e-4, song.secondsPerRow()), false };
    }
    Place settle (Spot s, bool isEnd = false)
    {
        if (s.order < 0 || s.order >= (int) song.order.size()) return {};
        const int rows = rowsOf (s.order), g = gridRows; Place c { s.order, 0, 0 };
        if (g >= 1) c.row = (int) std::lround (s.row / (double) g) * g;
        else if (isEnd) c.row = (int) std::lround (s.row);
        else
        {
            c.row = (int) std::floor (s.row + 1.0e-6); c.delay = (int) std::lround ((s.row - (double) c.row) * (double) juce::jmax (1, song.ticks));
            if (c.delay >= song.ticks) { ++c.row; c.delay = 0; }
            c.delay = juce::jlimit (0, 15, c.delay);
        }
        c.row = juce::jmax (0, c.row);
        if (c.row >= rows && ! isEnd)
        {
            if (s.loop) c.row = 0;
            else if (t0 < 0.0 && s.order + 1 < (int) song.order.size()) { ++c.order; c.row = 0; }
            else { full = t0 >= 0.0; return {}; }
        }
        return c;
    }
    void claim (const VoiceMark& m)   // a track without an instrument gets the one that was played (as when a key is recorded)
    {
        const int lead = song.leaderOf (m.track);
        if (song.tracks[lead].inst >= 0 && song.tracks[lead].inst < (int) song.instruments.size()) return;
        const juce::ScopedLock sl (song.lock); song.tracks[lead].inst = m.inst;
    }

    Song& song;
    bool active = false, open = false, withSong = true;
    int baseOrder = 0, baseRow = 0; double t0 = -1.0, lastAt = -1.0;
    VoiceMark first; Spot from; Place lastPlace;
};
} // namespace tk
