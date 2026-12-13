#pragma once
// The track side of the Renoise importer (0.3.190): the devices of a track, of the groups around it and of the master become this program's
// own track effects, 3-band EQ, fader and automation lanes. Its LFO / Hydra / key tracking devices and the device commands of the patterns
// are played through here, and what they move becomes automation. Included by RenoiseImport.h.
#include "RenoiseBake.h"
#include "Effects.h"

namespace tk
{
namespace rns
{
struct DevTrack { juce::String name; int level = 0; bool group = false, master = false; std::vector<Dev> devs; };
struct DevCmd { double row; int device, param, value; };

// A filter device as stages of this program's filter: type 0 low-pass, 1 high-pass, 2 band-pass; false: it is not a filter (or it is a shelf)
inline bool asFilter (const Dev& d, int& type, int& stages, double& hz, double& res, double& q)
{
    const auto model = d.str ("Model");
    q = 0.707; res = 0.0;
    if (d.type == "DigitalFilter")
    {
        const int t = (int) d.num ("Type");
        type = t == 3 || t == 1 ? 1 : t == 2 ? 2 : 0;
        stages = model.contains ("8n") ? 4 : model.contains ("2n") ? 1 : 2;
        hz = filterHz (d.num ("Cutoff", 1.0));
        return true;
    }
    if (d.type == "AnalogFilter")
    {
        const int t = (int) d.num ("Type");
        type = t == 2 ? 1 : t == 1 ? 2 : 0;
        stages = model.startsWith ("2P") ? 1 : 2;
        hz = filterHz (d.num ("Cutoff", 1.0)); res = d.num ("Resonance") * (model.contains ("Moog") ? 0.25 : 1.0);   // (a Moog model barely peaks)
        return true;
    }
    if (d.type == "Filter3")
    {
        const int t = (int) d.num ("Type");
        if (t == 1 || t == 4 || t == 3) return false;
        type = t == 5 ? 1 : t == 2 ? 2 : 0;
        stages = type == 2 ? 1 : 2;
        hz = filterHz (d.num ("Frequency", 1.0));
        q = type == 2 ? juce::jlimit (0.7, 12.0, d.num ("Q", 1.0) * 0.1) : 0.707;   // (Renoise lets far more through than the number suggests)
        res = type == 2 ? 0.0 : juce::jlimit (0.0, 1.0, d.num ("Q") / 14.0);
        return true;
    }
    return false;
}

// Renoise's distortion adds a dry and a wet signal, each with its own level: the two levels together
inline double distortSum (const Dev& d) { return juce::jlimit (0.1, 4.0, d.num ("WetOut", 1.0) + d.num ("DryOut")); }

// The 3 bands of the track EQ that come closest to a chain of biquads
struct EqFit { float gain[3] { 0, 0, 0 }, freq[3] { 120, 1000, 6000 }, q = 0.9f; bool on = false; };
inline EqFit fitEq (const std::vector<Biquad>& bands)
{
    EqFit best;
    if (bands.empty()) return best;
    constexpr int N = 48;
    double f[N], target[N], weight[N];
    for (int i = 0; i < N; ++i)
    {
        f[i] = 30.0 * std::pow (16000.0 / 30.0, (double) i / (N - 1));
        double m = 1.0;
        for (const auto& b : bands) m *= magnitude (b, f[i]);
        const double db = 20.0 * std::log10 (m + 1.0e-9);
        target[i] = juce::jlimit (-24.0, 24.0, db);
        weight[i] = db < -15.0 ? 0.3 : 1.0;   // (how deep a deep cut is matters less)
    }
    struct P { double v[7]; };   // 3 gains, 3 frequencies (log2), Q (log2)
    const double lo[7] = { -18, -18, -18, std::log2 (30.0), std::log2 (120.0), std::log2 (1200.0), std::log2 (0.25) };
    const double hi[7] = { 18, 18, 18, std::log2 (900.0), std::log2 (9000.0), std::log2 (16000.0), std::log2 (5.0) };
    auto error = [&] (const P& p)
    {
        Biquad b[3];
        b[0].set (Biquad::LowShelf, std::pow (2.0, p.v[3]), 0.707, p.v[0]);
        b[1].set (Biquad::Peak, std::pow (2.0, p.v[4]), std::pow (2.0, p.v[6]), p.v[1]);
        b[2].set (Biquad::HighShelf, std::pow (2.0, p.v[5]), 0.707, p.v[2]);
        double e = 0.0;
        for (int i = 0; i < N; ++i)
        {
            const double d = 20.0 * std::log10 (magnitude (b[0], f[i]) * magnitude (b[1], f[i]) * magnitude (b[2], f[i]) + 1.0e-9) - target[i];
            e += weight[i] * d * d;
        }
        return e;
    };
    P top {};
    double topE = 1.0e30;
    juce::Random rnd (12345);
    for (int start = 0; start < 12; ++start)
    {
        P p {};
        for (int k = 0; k < 7; ++k) p.v[k] = start == 0 ? (k < 3 ? 0.0 : (lo[k] + hi[k]) * 0.5) : lo[k] + (hi[k] - lo[k]) * (k < 3 ? 0.25 + 0.5 * rnd.nextDouble() : rnd.nextDouble());
        double e = error (p), step = 0.25;
        for (int it = 0; it < 120 && step > 0.002; ++it)
        {
            bool better = false;
            for (int k = 0; k < 7; ++k)
                for (double dir : { 1.0, -1.0 })
                {
                    P c = p;
                    c.v[k] = juce::jlimit (lo[k], hi[k], c.v[k] + dir * step * (hi[k] - lo[k]) * 0.5);
                    const double ce = error (c);
                    if (ce < e) { e = ce; p = c; better = true; break; }
                }
            if (! better) step *= 0.5;
        }
        if (e < topE) { topE = e; top = p; }
    }
    for (int i = 0; i < 3; ++i) { best.gain[i] = (float) top.v[i]; best.freq[i] = (float) std::pow (2.0, top.v[3 + i]); best.on = best.on || std::abs (best.gain[i]) > 0.25f; }
    best.q = (float) std::pow (2.0, top.v[6]);
    return best;
}

// Automation points of a value that was sampled over the timeline: only the points that are needed to draw it
inline void writeLane (std::vector<Pattern>& grid, const std::vector<int>& startRow, int lane, int param, const std::vector<float>& v, int perRow)
{
    for (size_t k = 0; k < grid.size(); ++k)
    {
        auto& p = grid[k];
        const int a = startRow[k] * perRow, n = p.numRows * perRow;
        AutoLane l;
        l.track = lane; l.param = param;
        int last = 0;
        auto at = [&] (int i) { return v[(size_t) juce::jlimit (0, (int) v.size() - 1, a + i)]; };
        auto add = [&] (int i) { l.points.push_back ({ (float) i / (float) perRow, at (i), 0.0f }); last = i; };
        add (0);
        for (int i = 1; i < n - 1; ++i)
        {
            // still on the straight line from the last point to the next value?
            bool straight = true;
            for (int j = last + 1; j <= i && straight; ++j)
                straight = std::abs (at (j) - (at (last) + (at (i + 1) - at (last)) * (float) (j - last) / (float) (i + 1 - last))) < 0.004f;
            if (! straight || i - last >= 64) add (i);
        }
        if (n > 1) add (n - 1);
        p.lanes.push_back (std::move (l));
    }
}

inline void applyTrackDevices (Song& song, const std::vector<DevTrack>& tracks, const std::vector<int>& childOfLeaf, const std::vector<int>& leaderOfLeaf,
                               const std::vector<std::vector<double>>& noteRows, const std::vector<std::vector<DevCmd>>& cmds,
                               std::vector<Pattern>& grid, const std::vector<int>& startRow, int totalRows, int lpb, float headroom)
{
    constexpr int perRow = 4;
    const int steps = juce::jmax (1, totalRows * perRow);
    song.masterVol = 1.0f;   // (the track faders carry Renoise's headroom and master gain, so the effects of a track hear the levels Renoise's do)

    // key tracking devices that restart an LFO of another track: when
    std::map<std::pair<int, int>, std::vector<int>> restarts;   // (track, device) -> steps
    for (size_t i = 0; i < tracks.size(); ++i)
        for (const auto& d : tracks[i].devs)
        {
            if (d.type != "KeyTracking" || ! d.active || (int) d.num ("DestParameter", -1) != 8) continue;
            const int to = (int) d.num ("DestTrack", -1) < 0 ? (int) i : (int) d.num ("DestTrack");
            auto& r = restarts[{ to, (int) d.num ("DestEffect", -1) }];
            for (double row : noteRows[i]) r.push_back ((int) (row * perRow + 1.0e-6));
        }

    for (size_t leaf = 0; leaf < childOfLeaf.size(); ++leaf)
    {
        const int self = childOfLeaf[leaf], lane = leaderOfLeaf[leaf];
        if (self < 0 || self >= (int) tracks.size() || lane < 0 || lane >= song.numTracks) continue;
        // the chain this track's sound goes through: its own devices, the groups around it, the master
        std::vector<int> path { self };
        for (int j = self + 1, level = tracks[(size_t) self].level; j < (int) tracks.size() && level > 0; ++j)
            if (tracks[(size_t) j].group && tracks[(size_t) j].level < level) { path.push_back (j); level = tracks[(size_t) j].level; }
        for (int j = 0; j < (int) tracks.size(); ++j) if (tracks[(size_t) j].master) path.push_back (j);

        struct Item { Dev d; int track, index; };
        std::vector<Item> chain;
        double mixer = 1.0, pan = 0.5;
        for (int t : path)
        {
            const auto& tr = tracks[(size_t) t];
            if (! tr.devs.empty())
            {
                const auto& m = tr.devs[0];
                mixer *= m.num ("Volume", 1.0) * m.num ("PostVolume", 1.0);
                pan += (m.num ("Panning", 0.5) - 0.5) + (m.num ("PostPanning", 0.5) - 0.5);
            }
            for (int k = 1; k < (int) tr.devs.size(); ++k) if (tr.devs[(size_t) k].active) chain.push_back ({ tr.devs[(size_t) k], t, k });
        }

        // play the devices through the song: the gain of the track and the cutoff of every filter at every quarter line
        std::vector<float> gain ((size_t) steps, 1.0f);
        std::map<int, std::vector<float>> cut;   // chain index -> cutoff (Hz)
        {
            std::vector<Dev> own = tracks[(size_t) self].devs;
            std::vector<double> phase (own.size(), 0.0);
            std::vector<size_t> nextRestart (own.size(), 0);
            size_t nc = 0;
            const auto& myCmds = cmds[(size_t) self];
            auto put = [&] (int device, int param, double norm)
            {
                if (device < 0 || device >= (int) own.size()) return;
                auto& d = own[(size_t) device];
                if (auto* name = paramName (d.type, param)) d.v[name] = juce::String (fromNorm (d.type, name, norm), 9);
            };
            for (int s = 0; s < steps; ++s)
            {
                while (nc < myCmds.size() && myCmds[nc].row * perRow < s + 1.0 - 1.0e-6)
                {
                    const auto& c = myCmds[nc++];
                    if (c.device > 0 && c.device < (int) own.size() && own[(size_t) c.device].type == "Lfo" && c.param == 8) phase[(size_t) c.device] = c.value / 255.0;
                    else put (c.device, c.param, c.value / 255.0);
                }
                for (int k = 1; k < (int) own.size(); ++k)
                {
                    auto& d = own[(size_t) k];
                    if (! d.active) continue;
                    if (d.type == "Lfo")
                    {
                        auto r = restarts.find ({ self, k });
                        if (r != restarts.end())
                            while (nextRestart[(size_t) k] < r->second.size() && r->second[nextRestart[(size_t) k]] <= s) { phase[(size_t) k] = 0.0; ++nextRestart[(size_t) k]; }
                        if ((int) d.num ("DestTrack", -1.0) < 0) put ((int) d.num ("DestEffect", -1.0), (int) d.num ("DestParameter", -1.0), lfoAt (d, phase[(size_t) k]));
                        const double f = d.num ("Frequency", 4.0);
                        if (f > 0.001) phase[(size_t) k] += (1.0 / perRow) * f / 60.0;
                    }
                    else if (d.type == "Hydra")
                        for (int o = 1; o <= 9; ++o)
                        {
                            const juce::String n = "Out" + juce::String (o);
                            const int eff = (int) d.num ((n + "DestEffect").toRawUTF8(), -1.0);
                            if (eff < 0 || (int) d.num ((n + "DestTrack").toRawUTF8(), -1.0) >= 0) continue;
                            const double lo = d.num ((n + "Min").toRawUTF8()), hi = d.num ((n + "Max").toRawUTF8(), 1.0);
                            put (eff, (int) d.num ((n + "DestParameter").toRawUTF8(), -1.0), lo + (hi - lo) * faderShape (d.str ((n + "Scaling").toRawUTF8(), "Linear"), d.num ("InputValue")));
                        }
                }
                double g = 1.0;
                for (size_t k = 0; k < chain.size(); ++k)
                {
                    const Dev& d = chain[k].track == self ? own[(size_t) chain[k].index] : chain[k].d;
                    if (d.type == "Gainer") g *= d.num ("Volume", 1.0);
                    if (d.type == "Distortion2" || d.type == "Distortion") g *= distortSum (d);
                    int type, stages; double hz, res, q;
                    if (asFilter (d, type, stages, hz, res, q))
                    {
                        auto& c = cut[(int) k];
                        if (c.empty()) c.assign ((size_t) steps, 0.0f);
                        c[(size_t) s] = (float) hz;
                    }
                }
                gain[(size_t) s] = (float) g;
            }
        }

        // ---- the effect slots
        struct Slot { int type; float p[6]; int filterOf; bool lane; };
        std::vector<Slot> slots;
        std::vector<Biquad> eq;
        double gainBefore = 1.0;
        int eqAt = -1, eqPos = -1;   // the slot count at the first EQ band; the same, once a compressor follows it
        const double lineBeats = 1.0 / juce::jmax (1, lpb);
        for (size_t k = 0; k < chain.size(); ++k)
        {
            const Dev& d = chain[k].d;
            const bool isMaster = tracks[(size_t) chain[k].track].master;
            auto add = [&] (int type, std::initializer_list<double> values)
            {
                Slot s {}; s.type = type; s.filterOf = -1;
                int i = 0;
                for (double v : values) s.p[i++] = (float) v;
                slots.push_back (s);
            };
            int type, stages; double hz, res, q;
            if (d.type == "Gainer")
            {
                double top = d.num ("Volume", 1.0);
                if (chain[k].track == self) for (float g : gain) if (g > top && g < 8.0f) top = g;
                gainBefore *= juce::jmax (0.05, top);
            }
            else if (asFilter (d, type, stages, hz, res, q))
            {
                const auto& c = cut[(int) k];
                float lo = 1.0e9f, hi = 0.0f;
                for (float x : c) { lo = juce::jmin (lo, x); hi = juce::jmax (hi, x); }
                const bool moves = hi - lo > 5.0f;
                const bool open = ! moves && res < 0.05 && ((type == 0 && lo > 17000.0f) || (type == 1 && hi < 25.0f));
                if (open) continue;
                static const double bw4[2] = { 0.5412, 1.3066 };
                const int n = juce::jmin (stages, 2);   // (two 12 dB stages at most: the slots of a track are few)
                for (int s = 0; s < n; ++s)
                {
                    double sq = type == 2 ? q : n == 2 ? bw4[s] : 0.707;
                    if (s == n - 1) sq += res * 8.0;
                    add (1, { (double) type, juce::jlimit (20.0, 20000.0, (double) c[0]), juce::jlimit (0.5, 12.0, sq) });
                    slots.back().filterOf = (int) k; slots.back().lane = moves;
                }
            }
            else if (d.type == "Filter3")
            {
                const int t = (int) d.num ("Type");
                Biquad b;
                b.set (t == 3 ? Biquad::Notch : t == 1 ? Biquad::HighShelf : Biquad::LowShelf, filterHz (d.num ("Frequency", 1.0)), 0.707, t == 3 ? 0.0 : d.num ("Gain"));
                eq.push_back (b);
                if (eqAt < 0) eqAt = (int) slots.size();
            }
            else if (d.type == "Eq5" || d.type == "Eq10" || d.type == "MixerEq") { for (auto& b : eqBands (d)) eq.push_back (b); if (eqAt < 0 && ! eq.empty()) eqAt = (int) slots.size(); }
            else if (d.type == "Compressor" || d.type == "BusCompressor")
            {
                const bool bus = d.type == "BusCompressor";
                if (eqAt >= 0 && eqPos < 0) eqPos = eqAt;
                const double thr = bus ? d.num ("Threshold", -20.0) : (d.num ("LogThreshold", 12.0) - 12.0) * 6.0206;
                const double ratio = bus ? 1.0 / (1.0 - juce::jlimit (0.0, 0.95, d.num ("Ratio", 0.5))) : d.num ("Ratio", 4.0);
                const double makeup = bus ? d.num ("MakeUp") : 20.0 * std::log10 (juce::jmax (0.01, d.num ("Gain", 1.0)));
                add (6, { juce::jlimit (-60.0, 0.0, thr - 20.0 * std::log10 (gainBefore)), juce::jlimit (1.0, 20.0, ratio),
                          bus ? 10.0 : juce::jlimit (0.1, 100.0, d.num ("Attack", 10.0)), bus ? 150.0 : juce::jlimit (10.0, 1000.0, d.num ("Release", 10.0) * 4.0),
                          juce::jlimit (0.0, 24.0, makeup) });
            }
            else if (d.type == "Delay")
            {
                const double beats = d.num ("LineSync") > 0.5 ? d.num ("LSyncTime", 4.0) * lineBeats : d.num ("LDelay", 250.0) * 0.001 * song.bpm / 60.0;
                const double mix = juce::jlimit (0.0, 1.0, d.num ("TrackSend", 127.0) / 127.0);
                add (2, { juce::jlimit (0.0625, 4.0, beats), juce::jlimit (0.0, 0.95, d.num ("LFeedback", 0.4)), mix, std::abs (d.num ("LSyncTime") - d.num ("RSyncTime")) > 0.5 ? 1.0 : 0.0 });
            }
            else if (d.type == "Multitap")
            {
                const double beats = d.num ("Tap1LineSync", 1.0) > 0.5 ? d.num ("Tap1LSyncTime", 4.0) * lineBeats : d.num ("Tap1DelayLeft", 250.0) * 0.001 * song.bpm / 60.0;
                const double mix = juce::jlimit (0.0, 1.0, d.num ("Tap1InputAmount", 0.5) * d.num ("Tap1Amount", 0.7));
                // taps panned apart echo on alternating sides
                const double spread = juce::jlimit (0.0, 1.0, std::abs (d.num ("Tap3LeftTapPan", 0.5) - d.num ("Tap1LeftTapPan", 0.5)));
                add (2, { juce::jlimit (0.0625, 4.0, beats), 0.5, mix, 1.0, spread });
            }
            else if (d.type == "Reverb") add (3, { d.num ("RoomSize", 0.5), d.num ("Damp", 0.4), juce::jlimit (0.0, 1.0, d.num ("Send", 1.0) * 0.18), d.num ("Width", 1.0) });
            else if (d.type == "Reverb3" || d.type == "Reverb2")
                add (3, { juce::jlimit (0.0, 1.0, 0.5 + d.num ("ReverbTime", 30.0) / 170.0), 0.4, juce::jlimit (0.0, 1.0, d.num ("WetMix", 0.25) * 0.6), d.num ("Width", 1.0) });
            else if (d.type == "Convolver")
                add (13, { d.num ("Dry", 1.0) < 0.9 ? 0.0 : 1.0, 1.2, 12.0, 4000.0 + 12000.0 * d.num ("Color", 0.5), 1.0,
                           juce::jlimit (0.0, 1.0, d.num ("Wet", 0.3) * d.num ("Gain", 0.5)) });
            else if (d.type == "Distortion2" || d.type == "Distortion")
            {
                const double wet = d.num ("WetOut", 1.0), dry = d.num ("DryOut"), mix = wet / juce::jmax (0.01, wet + dry);
                add (5, { juce::jlimit (0.0, 1.0, d.num ("Drive", 0.2) * 0.3), 500.0 * std::pow (36.0, d.num ("Tone", 0.7)), mix, 1.0 });
                gainBefore *= distortSum (d);   // (the dry and the wet level add up: the effect only blends, so their sum goes to the fader)
            }
            else if (d.type == "Maximizer" && isMaster && song.masterFx[0].type == 0)
            {
                resetSlot (song.masterFx[0], 8);
                song.masterFx[0].p[0] = (float) juce::jlimit (0.0, 24.0, 20.0 * std::log10 (juce::jmax (1.0, d.num ("InputGain", 1.0))));
                song.masterFx[0].p[1] = (float) juce::jlimit (-12.0, 0.0, d.num ("Ceiling", -0.5));
                song.masterFx[0].p[2] = (float) juce::jlimit (10.0, 1000.0, d.num ("LongTermRelease", 100.0));
            }
        }
        // too many for the slots of a track: a filter keeps one stage first, then the last effects go
        for (int i = (int) slots.size() - 1; i > 0 && (int) slots.size() > kNumFxSlots; --i)
            if (slots[(size_t) i].filterOf >= 0 && slots[(size_t) i - 1].filterOf == slots[(size_t) i].filterOf) slots.erase (slots.begin() + i);
        if ((int) slots.size() > kNumFxSlots) slots.resize (kNumFxSlots);

        const auto fit = fitEq (eq);
        auto& tr = song.tracks[lane];
        const double base = headroom * mixer;
        float lo = 1.0e9f, hi = -1.0e9f;
        for (float g : gain) { lo = juce::jmin (lo, g); hi = juce::jmax (hi, g); }
        for (int c = lane; c < song.numTracks && (c == lane || song.tracks[c].joined); ++c)
        {
            song.tracks[c].vol = (float) juce::jlimit (0.0, 1.5, base * gain[0]);
            song.tracks[c].pan = (float) juce::jlimit (-1.0, 1.0, pan * 2.0 - 1.0);
        }
        tr.eqOn = fit.on;
        for (int i = 0; i < 3; ++i) { tr.eqGain[i] = fit.gain[i]; tr.eqFreq[i] = fit.freq[i]; }
        tr.eqQ = fit.q;
        tr.eqPos = fit.on && eqPos >= 0 && eqPos < (int) slots.size() ? eqPos : -1;
        for (int i = 0; i < (int) slots.size(); ++i)
        {
            resetSlot (tr.fx[i], slots[(size_t) i].type);
            const auto& def = effectDef (slots[(size_t) i].type);
            for (int k = 0; k < juce::jmin (6, def.numParams); ++k) tr.fx[i].p[k] = juce::jlimit (def.params[k].min, def.params[k].max, slots[(size_t) i].p[k]);
        }
        // ---- automation: what moves while the song plays
        std::vector<float> v ((size_t) steps);
        if (hi - lo > 0.005f)
        {
            for (int s = 0; s < steps; ++s) v[(size_t) s] = valueToNorm (volumeDef(), (float) (base * gain[(size_t) s]));
            writeLane (grid, startRow, lane, 0, v, perRow);
        }
        for (int i = 0; i < (int) slots.size(); ++i)
        {
            if (! slots[(size_t) i].lane) continue;
            const auto& c = cut[slots[(size_t) i].filterOf];
            for (int s = 0; s < steps; ++s) v[(size_t) s] = valueToNorm (effectDef (1).params[1], c[(size_t) s]);
            writeLane (grid, startRow, lane, fxParamId (i, 1), v, perRow);
        }
    }
}
} // namespace rns
} // namespace tk
