#pragma once
// Tempo of a sample: BPM detection for loops, high-quality time stretching (WSOLA) and the keeper of the stretched copies that
// instruments with "sync to song tempo" play. The original sample is never touched; the stretched copy is derived data.
#include "Song.h"
#include "Slicer.h"

namespace tk
{
struct BpmResult { float bpm = 0.0f; float confidence = 0.0f; int beats = 0; };

// Looks for the tempo of a loop. An onset envelope (three bands: kick, body, hats) is autocorrelated; candidates are scored on the beat
// period and its multiples (so subdivisions do not win), weighted towards usual tempos, and a loop that is cut exactly on the beat is
// recognised by its length (a whole number of beats), which also makes the result exact. confidence 0..1: below ~0.5 it is probably
// not a loop at all (a single hit, a pad, speech).
inline BpmResult detectBpm (const juce::AudioBuffer<float>& b, double sr)
{
    BpmResult res;
    const int nc = b.getNumChannels();
    const int len = juce::jmin (b.getNumSamples(), (int) (sr * 90.0));
    const double dur = (double) b.getNumSamples() / sr;
    if (nc == 0 || sr < 8000.0 || dur < 1.2 || len < (int) (sr * 1.2)) return res;
    const int hop = juce::jmax (16, (int) (sr * 0.005));
    const double fr = sr / hop;
    const int nh = len / hop;
    if (nh < 200) return res;
    std::vector<float> on ((size_t) nh, 0.0f);
    {
        const float a1 = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 200.0f / (float) sr), a2 = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 2500.0f / (float) sr);
        float l1 = 0.0f, l2 = 0.0f, prev[3] = { 0, 0, 0 };
        for (int h = 0; h < nh; ++h)
        {
            double e[3] = { 0, 0, 0 };
            for (int i = h * hop; i < (h + 1) * hop; ++i)
            {
                float x = 0.0f;
                for (int c = 0; c < nc; ++c) x += b.getSample (c, i);
                x /= (float) nc;
                l1 += a1 * (x - l1); l2 += a2 * (x - l2);
                const float b0 = l1, b1 = l2 - l1, b2 = x - l2;
                e[0] += b0 * b0; e[1] += b1 * b1; e[2] += b2 * b2;
            }
            float o = 0.0f;
            for (int k = 0; k < 3; ++k)
            {
                const float c = std::log (1.0f + 200.0f * (float) std::sqrt (e[k] / hop));
                o += juce::jmax (0.0f, c - prev[k]);
                prev[k] = c;
            }
            on[(size_t) h] = o;
        }
    }
    {   // remove the slow trend (0.4 s moving average), keep what rises above it
        const int w = juce::jmax (2, (int) (0.4 * fr));
        std::vector<float> sm ((size_t) nh);
        double acc = 0.0;
        for (int i = 0; i < nh; ++i) { acc += on[(size_t) i]; if (i >= w) acc -= on[(size_t) (i - w)]; sm[(size_t) i] = (float) (acc / juce::jmin (i + 1, w)); }
        for (int i = 0; i < nh; ++i) on[(size_t) i] = juce::jmax (0.0f, on[(size_t) i] - sm[(size_t) i]);
    }
    double mean = 0.0;
    for (float v : on) mean += v;
    mean /= nh;
    for (auto& v : on) v -= (float) mean;
    const int maxLag = juce::jmin (nh / 2, (int) (fr * 60.0 / 40.0) * 4 + 4);
    std::vector<double> r ((size_t) maxLag + 1, 0.0);
    for (int L = 0; L <= maxLag; ++L)
    {
        double s = 0.0;
        for (int t = 0; t + L < nh; ++t) s += (double) on[(size_t) t] * on[(size_t) (t + L)];
        r[(size_t) L] = s / (double) (nh - L);
    }
    if (r[0] <= 1.0e-9) return res;
    auto rAt = [&] (double lag) -> double   // linear interpolation, normalised
    {
        if (lag < 1.0 || lag >= maxLag) return 0.0;
        const int i = (int) lag; const double f = lag - i;
        return (r[(size_t) i] * (1.0 - f) + r[(size_t) i + 1] * f) / r[0];
    };
    auto score = [&] (double bpm) -> double   // the beat period and its multiples (a loop repeats every bar, too)
    {
        const double L = fr * 60.0 / bpm;
        double s = rAt (L) + 0.5 * rAt (2.0 * L) + 0.33 * rAt (3.0 * L) + 0.25 * rAt (4.0 * L);
        s /= 2.08;
        const double lg = std::log2 (bpm / 115.0) / 0.75;
        return s * (0.55 + 0.45 * std::exp (-0.5 * lg * lg));
    };
    double bestBpm = 0.0, bestSc = -1.0;
    for (double bpm = 50.0; bpm <= 200.0; bpm += 0.25)
    {
        const double sc = score (bpm);
        if (sc > bestSc) { bestSc = sc; bestBpm = bpm; }
    }
    if (bestBpm <= 0.0) return res;
    // does the length of the sample say it is a loop? try the candidate and its half / double
    double chosen = bestBpm, chosenSc = bestSc;
    bool fit = false; int fitBeats = 0;
    {
        double bestFit = -1.0;
        for (double mul : { 0.5, 1.0, 2.0 })
        {
            const double cand = bestBpm * mul;
            if (cand < 60.0 || cand > 190.0) continue;
            const int n = (int) std::lround (dur * cand / 60.0);
            if (n < 2) continue;
            const double exact = 60.0 * n / dur, err = std::abs (exact - cand) / cand;
            if (err > 0.03) continue;
            const double sc = score (exact) * (1.0 - err * 8.0) * ((n % 4 == 0) ? 1.15 : 1.0) * (mul == 1.0 ? 1.0 : 0.9);
            if (sc > bestFit) { bestFit = sc; chosen = exact; chosenSc = score (exact); fit = true; fitBeats = n; }
        }
        if (! fit) chosenSc = bestSc;
    }
    // refine a free tempo (not cut to the beat) around the peak
    if (! fit)
    {
        double bb = chosen, bs = -1.0;
        for (double bpm = chosen - 1.5; bpm <= chosen + 1.5; bpm += 0.02) { const double s = score (bpm); if (s > bs) { bs = s; bb = bpm; } }
        chosen = bb;
    }
    // fold into a usual range (the double / half of an odd candidate)
    while (chosen < 70.0) chosen *= 2.0;
    while (chosen > 190.0) chosen *= 0.5;
    res.bpm = (float) chosen;
    res.beats = fit ? fitBeats : 0;
    double conf = juce::jlimit (0.0, 1.0, (chosenSc - 0.05) / 0.30);
    if (fit && fitBeats >= 4) conf = juce::jmin (1.0, conf + 0.2);
    res.confidence = (float) conf;
    return res;
}

// Time stretch by WSOLA (waveform-similarity overlap-add): the sample is cut into 46 ms Hann-windowed frames that are laid down at a
// fixed output spacing while their source positions advance at the speed factor; every frame is moved (up to +-11 ms) to where it
// continues the previous frame best (normalised cross-correlation), so periodic sounds stay in phase and the pitch is unchanged.
// speed > 1 = faster (shorter). Both channels use the same frame positions, so the stereo image is kept.
inline juce::AudioBuffer<float> stretchWsolaCore (const juce::AudioBuffer<float>& in, double sr, double speed, int material)   // material: 0 mixed (46 ms frames), 1 tonal (90 ms), 2 drums (24 ms)
{
    const int nc = in.getNumChannels(), len = in.getNumSamples();
    if (nc == 0 || len < 64 || speed <= 0.0) return in;
    if (std::abs (speed - 1.0) < 0.0005) return in;
    const int outLen = juce::jmax (1, (int) std::llround ((double) len / speed));
    const double frameSec = material == 1 ? 0.090 : material == 2 ? 0.024 : 0.046, tolSec = material == 1 ? 0.022 : material == 2 ? 0.008 : 0.011;
    const int win = juce::jmax (256, ((int) (frameSec * sr)) & ~3), hs = win / 4;   // 75% overlap: smoother than 50% (the sum of the windows is 2, divided out below)
    const int tol = juce::jmax (32, (int) (tolSec * sr));
    const double ha = hs * speed;
    const int D = 4, winD = win / D;
    std::vector<float> mono ((size_t) len + (size_t) win * 2, 0.0f), dm ((size_t) (len + win * 2) / D + 2, 0.0f);
    for (int i = 0; i < len; ++i) { float x = 0.0f; for (int c = 0; c < nc; ++c) x += in.getSample (c, i); mono[(size_t) i] = x / (float) nc; }
    if (nc > 1)   // channels in opposite phase cancel in the mix: then the first channel alone is what the frames are matched on
    {
        double em = 0.0, el = 0.0;
        for (int i = 0; i < len; ++i) { em += (double) mono[(size_t) i] * mono[(size_t) i]; el += (double) in.getSample (0, i) * in.getSample (0, i); }
        if (em < 0.1 * el) for (int i = 0; i < len; ++i) mono[(size_t) i] = in.getSample (0, i);
    }
    for (size_t i = 0; i + 1 < dm.size() && (i + 1) * D <= mono.size(); ++i) { float a = 0.0f; for (int k = 0; k < D; ++k) a += mono[i * D + (size_t) k]; dm[i] = a; }
    std::vector<float> w ((size_t) win);
    for (int i = 0; i < win; ++i) w[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) win);   // periodic Hann: halves sum to 1
    juce::AudioBuffer<float> out (nc, outLen + win);
    out.clear();
    std::vector<float> norm ((size_t) outLen + (size_t) win, 0.0f);
    const int frames = outLen / hs + 2;
    int prev = 0;
    for (int k = 0; k < frames; ++k)
    {
        int c = 0;
        if (k > 0)
        {
            const double target = k * ha;
            const int cont = prev + hs;
            c = juce::jlimit (0, juce::jmax (0, len - 1), (int) std::llround (target));
            if (cont + win < len)
            {
                const int lo = juce::jmax (0, (int) std::llround (target) - tol), hi = juce::jmin (len - 1, (int) std::llround (target) + tol);
                double bestV = -2.0; int bestC = c;
                const int refD = cont / D;
                double e0 = 0.0;
                for (int i = 0; i < winD; ++i) e0 += (double) dm[(size_t) (refD + i)] * dm[(size_t) (refD + i)];
                for (int cd = lo / D; cd <= hi / D; ++cd)
                {
                    double num = 0.0, e1 = 0.0;
                    for (int i = 0; i < winD; i += 2) { const double a = dm[(size_t) (refD + i)], bq = dm[(size_t) (cd + i)]; num += a * bq; e1 += bq * bq; }
                    const double v = num / std::sqrt (e0 * 0.5 * e1 + 1.0e-9) - 0.03 * std::abs ((double) (cd * D) - target) / tol;   // (a faint pull towards the nominal position keeps the stretch from drifting)
                    if (v > bestV) { bestV = v; bestC = cd * D; }
                }
                bestV = -2.0;   // refine at full rate around the coarse winner
                for (int cc = juce::jmax (0, bestC - D); cc <= juce::jmin (len - 1, bestC + D); ++cc)
                {
                    double num = 0.0, e1 = 0.0;
                    for (int i = 0; i < win; i += 2) { const double a = mono[(size_t) (cont + i)], bq = mono[(size_t) (cc + i)]; num += a * bq; e1 += bq * bq; }
                    const double v = num / std::sqrt (e1 + 1.0e-9);
                    if (v > bestV) { bestV = v; c = cc; }
                }
            }
        }
        prev = c;
        const int o0 = k * hs;
        for (int i = 0; i < win && o0 + i < out.getNumSamples(); ++i)
        {
            const float wt = (k == 0 && i < hs) ? 1.0f : w[(size_t) i];   // the very start stays intact
            norm[(size_t) (o0 + i)] += wt;
            if (c + i < len) for (int ch = 0; ch < nc; ++ch) out.getWritePointer (ch)[o0 + i] += wt * in.getSample (ch, c + i);
        }
    }
    juce::AudioBuffer<float> res (nc, outLen);
    for (int ch = 0; ch < nc; ++ch)
        for (int i = 0; i < outLen; ++i) res.setSample (ch, i, norm[(size_t) i] > 1.0e-3f ? out.getSample (ch, i) / norm[(size_t) i] : 0.0f);
    return res;
}

// The stretch the app uses: the sample is cut at its hits and every piece is stretched on its own, starting with an untouched first frame
// at the exact (stretched) position of the hit, so attacks stay sharp instead of being doubled or smeared by overlapping frames; pieces
// are joined with a 1.5 ms cross-fade. keepHits = false stretches the whole sample in one go.
inline juce::AudioBuffer<float> stretchWsola (const juce::AudioBuffer<float>& in, double sr, double speed, int material = 0, bool keepHits = true)
{
    const int nc = in.getNumChannels(), len = in.getNumSamples();
    if (nc == 0 || len < 64 || speed <= 0.0 || std::abs (speed - 1.0) < 0.0005) return in;
    std::vector<int> cuts { 0 };
    if (keepHits && len > (int) (0.25 * sr))
    {
        const double minSeg = juce::jmax (0.08, (material == 1 ? 0.090 : material == 2 ? 0.024 : 0.046) * 1.6);
        for (int p : detectSlices (in, sr, material == 2 ? 0.55f : material == 1 ? 0.3f : 0.45f, 4000))
            if (p > 0 && p - cuts.back() >= (int) (minSeg * sr) && len - p >= (int) (minSeg * sr)) cuts.push_back (p);
    }
    if (cuts.size() <= 1) return stretchWsolaCore (in, sr, speed, material);
    const int outLen = juce::jmax (1, (int) std::llround ((double) len / speed));
    juce::AudioBuffer<float> out (nc, outLen);
    out.clear();
    const int X = juce::jmax (16, (int) (0.0015 * sr));
    for (size_t i = 0; i < cuts.size(); ++i)
    {
        const int a = cuts[i], b = i + 1 < cuts.size() ? cuts[i + 1] : len;
        const int ext = i + 1 < cuts.size() ? juce::jmin (len, b + (int) (X * speed) + 2) : b;
        juce::AudioBuffer<float> seg (nc, ext - a);
        for (int c = 0; c < nc; ++c) seg.copyFrom (c, 0, in, c, a, ext - a);
        const auto st = stretchWsolaCore (seg, sr, speed, material);
        const int oa = (int) std::llround ((double) a / speed), nominal = (int) std::llround ((double) (b - a) / speed);
        for (int j = 0; j < st.getNumSamples() && oa + j < outLen; ++j)
        {
            float w = 1.0f;
            if (i > 0 && j < X) w = (float) j / (float) X;                         // fade in from the previous piece
            if (i + 1 < cuts.size() && j >= nominal) w = juce::jmin (w, 1.0f - (float) (j - nominal) / (float) X);   // its own tail fades out
            if (w <= 0.0f) continue;
            for (int c = 0; c < nc; ++c) out.getWritePointer (c)[oa + j] += w * st.getSample (c, j);
        }
    }
    return out;
}

// Keeps `Instrument::synced` up to date for every sampler that has tempo sync on in "stretch" mode: the stretched copy is rendered when the
// song tempo, the sample tempo, the sample itself or the method changes (and only after the change has been still for a moment, so
// dragging the tempo does not render a copy per step), and dropped when the instrument no longer needs it.
class TempoSync
{
public:
    static juce::uint64 keyOf (const Instrument& in, double ratio)
    {
        juce::uint64 h = 1469598103934665603ull;
        auto mix = [&] (juce::uint64 v) { h ^= v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2); };
        const int len = in.sample.getNumSamples();
        mix ((juce::uint64) len); mix ((juce::uint64) in.sample.getNumChannels()); mix ((juce::uint64) in.sampleRate);
        mix ((juce::uint64) std::llround (ratio * 100000.0)); mix ((juce::uint64) in.syncMode);
        for (int k = 0; k < 64 && len > 0; ++k)
        {
            const int i = (int) ((juce::int64) k * (len - 1) / 63);
            mix ((juce::uint64) (juce::uint32) juce::roundToInt (in.sample.getSample (0, i) * 1.0e6f));
        }
        return h;
    }

    // Returns true when an instrument's synced copy changed. `force`: do not wait for the tempo to settle (tests, loading).
    bool tick (Song& song, bool force = false)
    {
        bool changed = false;
        const juce::int64 now = juce::Time::getMillisecondCounter();
        const size_t n = song.instruments.size();
        if (pend.size() != n) { pend.assign (n, 0); since.assign (n, 0); }
        const double bpm = song.bpm;
        for (size_t i = 0; i < n; ++i)
        {
            auto& in = song.instruments[i];
            if (in.type == Instrument::Sampler && in.keepLength && in.slices.empty() && in.sample.getNumSamples() > 4096 && ! in.frozen)   // the hits of the sample, for keep length
            {
                const auto ok = keyOf (in, 1.0) ^ 0x5bd1e995ull;
                if (ok != in.onsetsKey || in.onsets == nullptr)
                {
                    auto v = detectSlices (in.sample, in.sampleRate, 0.45f, 4000);
                    const juce::ScopedLock sl (song.lock);
                    in.onsets = std::make_shared<const std::vector<int>> (std::move (v)); in.onsetsKey = ok; changed = true;
                }
            }
            const bool want = in.type == Instrument::Sampler && in.bpmSync && in.syncMode != 1 && in.sampleBpm > 20.0f && in.sample.getNumSamples() > 64 && ! in.frozen;
            if (! want)
            {
                if (in.synced != nullptr) { const juce::ScopedLock sl (song.lock); in.synced.reset(); in.syncedRatio = 0.0; in.syncedKey = 0; changed = true; }
                continue;
            }
            const double ratio = Instrument::tempoRatio (in.sampleBpm, bpm);
            if (std::abs (ratio - 1.0) < 0.0005)   // already at the song tempo: nothing to render
            {
                if (in.synced != nullptr) { const juce::ScopedLock sl (song.lock); in.synced.reset(); in.syncedRatio = 0.0; in.syncedKey = 0; changed = true; }
                continue;
            }
            const auto key = keyOf (in, ratio);
            if (key == in.syncedKey && in.synced != nullptr) continue;
            if (key != pend[i]) { pend[i] = key; since[i] = now; if (! force) continue; }
            if (! force && now - since[i] < 250) continue;
            juce::AudioBuffer<float> src = in.sample;
            auto out = std::make_shared<juce::AudioBuffer<float>> (stretchWsola (src, in.sampleRate, ratio, in.syncMode == 2 ? 1 : in.syncMode == 3 ? 2 : 0));
            {
                const juce::ScopedLock sl (song.lock);
                in.synced = out; in.syncedRatio = ratio; in.syncedKey = key;
            }
            changed = true;
            if (! force) break;   // one render per tick keeps the interface responsive
        }
        return changed;
    }

private:
    std::vector<juce::uint64> pend;
    std::vector<juce::int64> since;
};
}
