#pragma once
// A sound that keeps its pitch while its speed follows the tempo (0.3.266, the audio clips). The same method as the stretched copies of the samplers (Tempo.h:
// WSOLA, cut at the hits so that attacks stay sharp), but made while it plays: nothing is rendered beforehand, and a tempo that moves during the song is followed.
// The audio thread calls next() for every output sample; nothing here allocates.
#include "HqDsp.h"

namespace tk
{
class ClipStretch
{
public:
    bool on = false;

    // mode as Instrument::syncMode: 0 mixed, 2 tonal (long frames), 3 drums (short frames)
    void begin (const juce::AudioBuffer<float>& audio, double rate, double outRate, int mode, const std::vector<int>* hitList, double pos)
    {
        a0 = audio.getReadPointer (0); a1 = audio.getNumChannels() > 1 ? audio.getReadPointer (1) : nullptr; len = audio.getNumSamples();
        step = rate / outRate; if (std::abs (step - 1.0) < 1.0e-9) step = 1.0;
        const double frame = mode == 2 ? 0.090 : mode == 3 ? 0.024 : 0.046, look = mode == 2 ? 0.022 : mode == 3 ? 0.008 : 0.011;
        win = juce::jmax (256, ((int) (frame * outRate)) & ~3); hop = win / 4;
        tol = juce::jmax (32, (int) (look * rate));
        srcWin = juce::jmax (64, (int) (win * step));
        thin = juce::jmax (1, (int) std::lround (4.0 * rate / 44100.0));
        while ((srcWin + 2 * tol) / thin + 4 > kMax) ++thin;   // (a very high rate: look coarser, never outside the buffers)
        fadeLen = juce::jmax (16, (int) (0.0015 * outRate)); fade = 0;
        taper = juce::jmax (1.0, 0.002 * rate);
        minGap = juce::jmax (0.08, frame * 1.6) * rate;
        hits = hitList; hit = hits == nullptr ? 0 : (size_t) (std::upper_bound (hits->begin(), hits->end(), (int) pos) - hits->begin());
        start (cur, pos); on = true;
    }

    // pos: where the sound should be now (frames of the source). Never runs back.
    void next (double pos, float& l, float& r)
    {
        if (hits != nullptr && hit < hits->size() && pos >= (double) (*hits)[hit])   // a hit: what follows starts afresh, exactly there
        {
            old = cur; fade = fadeLen;
            ++hit;
            start (cur, pos);
        }
        play (cur, pos, true, l, r);
        if (fade > 0)
        {
            float ol = 0.0f, orr = 0.0f; play (old, pos, false, ol, orr);
            const float w = (float) fade / (float) fadeLen; --fade;
            l += (ol - l) * w; r += (orr - r) * w;
        }
    }

private:
    static constexpr int kMax = 4096;
    struct Grain { double src = 0.0; int age = 0; bool first = false, live = false; float mask = 1.0f; };   // src: the frame its first sample reads
    struct Stream { Grain g[5]; int wait = 0; double last = 0.0, limit = 1.0e15; };   // limit: the next hit; it may not be heard early

    void start (Stream& s, double pos)
    {
        s = {};
        if (hits != nullptr)
        {
            while (hit < hits->size() && (*hits)[hit] - pos < minGap) ++hit;   // (hits that follow each other this fast stay in one piece)
            if (hit < hits->size()) s.limit = (*hits)[hit];
        }
        s.last = step == 1.0 ? std::round (pos) : pos;
        s.g[0].src = s.last; s.g[0].first = s.g[0].live = true; s.wait = hop;
    }
    float mono (int i, bool leftOnly) const { return i < 0 || i >= len ? 0.0f : a1 == nullptr || leftOnly ? a0[i] : a0[i] + a1[i]; }

    // The frame that goes on best after the one before it, near where the sound should be
    double match (double cont, double pos) const
    {
        const int c0 = (int) std::floor (cont), want = (int) std::llround (pos - cont);   // (whole frames away from the exact continuation, so the phase between two frames stays the same)
        if (want == 0 || c0 + srcWin >= len || c0 < 0) return want == 0 ? cont : pos;
        const int lo = juce::jmax (-c0, want - tol), hi = juce::jmin (len - 1 - c0, want + tol);
        if (hi < lo) return pos;
        float ref[kMax], in[kMax];
        const int n = juce::jmin (kMax, srcWin / thin), m = juce::jmin (kMax, (hi - lo) / thin + n + 1);
        bool leftOnly = false;
        if (a1 != nullptr)   // channels in opposite phase cancel in the mix: then the left one alone is looked at
        {
            double em = 0.0, el = 0.0;
            for (int i = c0; i < c0 + srcWin; i += 3) { const double x = mono (i, false), y = mono (i, true); em += x * x; el += y * y; }
            leftOnly = em < 0.4 * el;
        }
        const auto thinned = [&] (int at) { float x = 0.0f; for (int q = 0; q < thin; ++q) x += mono (at + q, leftOnly); return x; };
        for (int i = 0; i < n; ++i) ref[i] = thinned (c0 + i * thin);
        for (int i = 0; i < m; ++i) in[i] = thinned (c0 + lo + i * thin);
        double e0 = 0.0; for (int i = 0; i < n; i += 2) e0 += (double) ref[i] * ref[i];
        double bestV = -10.0; int best = want;
        for (int d = 0; lo + d * thin <= hi && d + n <= m; ++d)
        {
            float num = 0.0f, e1 = 0.0f;
            for (int i = 0; i < n; i += 2) { num += ref[i] * in[d + i]; e1 += in[d + i] * in[d + i]; }
            const int off = lo + d * thin;
            const double v = num / std::sqrt (e0 * e1 + 1.0e-9) - 0.03 * std::abs (off - want) / tol;   // (a faint pull to where it should be)
            if (v > bestV) { bestV = v; best = off; }
        }
        const int a = juce::jmax (lo, best - thin), b = juce::jmin (hi, best + thin), by = juce::jmax (2, thin / 2);
        bestV = -1.0e30;
        for (int off = a; off <= b; ++off)
        {
            double num = 0.0, e1 = 0.0;
            for (int i = 0; i < srcWin; i += by) { const double x = mono (c0 + i, leftOnly), y = mono (c0 + off + i, leftOnly); num += x * y; e1 += y * y; }
            const double v = num / std::sqrt (e1 + 1.0e-9);
            if (v > bestV) { bestV = v; best = off; }
        }
        return cont + best;
    }

    void play (Stream& s, double pos, bool running, float& l, float& r)
    {
        if (running && s.wait <= 0)
        {
            s.last = match (s.last + hop * step, pos); s.wait = hop;
            for (auto& g : s.g) if (! g.live) { g = {}; g.src = s.last; g.live = true; break; }
        }
        --s.wait;
        float y0 = 0.0f, y1 = 0.0f, sum = 0.0f;
        hq::SincRead rd;
        for (auto& g : s.g)
        {
            if (! g.live) continue;
            const double at = g.src + g.age * step;
            if (running) g.mask = at >= s.limit ? 0.0f : (float) juce::jmin (1.0, (s.limit - at) / taper);
            const float w = g.mask * (g.first && g.age < hop ? 1.0f : hann ((g.age + 0.5f) / (float) win));
            if (w > 0.0f)
            {
                sum += w;
                if (step == 1.0) { const int i = (int) at; if (i >= 0 && i < len) { y0 += w * a0[i]; y1 += w * (a1 != nullptr ? a1[i] : a0[i]); } }
                else { rd.set (at, step); const float x = rd.at (a0, len); y0 += w * x; y1 += w * (a1 != nullptr ? rd.at (a1, len) : x); }
            }
            if (++g.age >= win) g.live = false;
        }
        const float k = sum > 1.0e-8f ? 1.0f / sum : 0.0f;
        l = y0 * k; r = y1 * k;
    }
    static float hann (float p)
    {
        struct Table { float h[1026]; Table() { for (int i = 0; i < 1026; ++i) h[i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / 1024.0f); } };
        static const Table t;
        const float x = juce::jlimit (0.0f, 1024.0f, p * 1024.0f); const int i = (int) x;
        return t.h[i] + (t.h[i + 1] - t.h[i]) * (x - (float) i);
    }

    const float* a0 = nullptr; const float* a1 = nullptr;
    int len = 0, win = 1024, hop = 256, tol = 256, srcWin = 1024, thin = 4, fade = 0, fadeLen = 64;
    double step = 1.0, taper = 64.0, minGap = 4000.0;
    const std::vector<int>* hits = nullptr; size_t hit = 0;
    Stream cur, old;
};
}
