#include "Song.h"
#include "Multisample.h"
#include "FxCmd.h"
#include "Effects.h"
#include "SynthTables.h"
#include "AnalogPresets.h"
#include "NeuroData.h"
#include "Slicer.h"
#include <algorithm>
#include <cmath>

namespace tk
{
juce::String noteName (int note)
{
    if (note == kNoteOff) return "OFF";
    if (note < 0) return "---";
    static const char* names[] = { "C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-" };
    return juce::String (names[note % 12]) + juce::String (note / 12 - 1);
}

juce::String noteName (int note, const Tuning& t)
{
    if (t.standard() || note < 0) return noteName (note);
    return juce::String (t.stepOf (note)).paddedLeft ('0', 2) + juce::String (juce::jlimit (0, 9, t.periodOf (note) + 4));   // step in the period, then the period (middle C is in period 4)
}

juce::String trackName (int index) { return "Track " + juce::String (index + 1).paddedLeft ('0', 2); }   // (the first track is Track 01, as in the mixer)


static juce::var pluginToVar (const PluginRef& p)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("desc", p.desc);
    o->setProperty ("name", p.name);
    o->setProperty ("state", p.state.toBase64Encoding());
    return juce::var (o);
}

// A sample rate from a song file: a damaged one (0, negative, huge, not a number) is 44.1 kHz (0.3.262: an endless rate made the sampler read
// outside the sample)
static double sampleRateFromVar (const juce::var& v)
{
    const double r = (double) v;
    return std::isfinite (r) && r >= 1000.0 && r <= 1536000.0 ? r : 44100.0;
}

static PluginRef pluginFromVar (const juce::var& v)
{
    PluginRef p;
    p.desc = v["desc"].toString();
    p.name = v["name"].toString();
    p.state.fromBase64Encoding (v["state"].toString());
    return p;
}

static juce::var fxToVar (const EffectSlot* fx)
{
    juce::Array<juce::var> a;
    for (int i = 0; i < kNumFxSlots; ++i)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("type", fx[i].type);
        o->setProperty ("bypass", fx[i].bypass);
        juce::Array<juce::var> p;
        for (int k = 0; k < juce::jmax (kFxMidParams, effectDef (fx[i].type == kPluginFx ? 0 : fx[i].type).numParams); ++k) p.add (fx[i].p[k]);   // (twelve at least, as before 0.3.260)
        o->setProperty ("p", p);
        if (fx[i].type > 0 && fx[i].type < kNumEffects && effectDef (fx[i].type).numParams != oldParamCount (fx[i].type)) o->setProperty ("np", effectDef (fx[i].type).numParams);   // (0.3.264: how many of them mean something)
        if (fx[i].side >= 0) o->setProperty ("side", fx[i].side);
        if (fx[i].type == 13 && fx[i].impulse != nullptr) o->setProperty ("ir", fx[i].impulse->toVar());
        if (fx[i].plugin.isSet()) o->setProperty ("plugin", pluginToVar (fx[i].plugin));
        a.add (juce::var (o));
    }
    return juce::var (a);
}

// 0.3.264: sound inside a song file as FLAC
juce::String Song::toFlac (const juce::AudioBuffer<float>& b, double rate, int bits, float& scale)
{
    const int nc = juce::jlimit (0, 2, b.getNumChannels()), n = b.getNumSamples();
    scale = 1.0f;
    if (nc < 1 || n < 1) return {};
    float pk = 0.0f;
    for (int c = 0; c < nc; ++c) pk = juce::jmax (pk, b.getMagnitude (c, 0, n));
    juce::AudioBuffer<float> t;
    const juce::AudioBuffer<float>* src = &b;
    if (pk > 0.9999f) { scale = pk * 1.0002f; t.makeCopyOf (b); t.applyGain (1.0f / scale); src = &t; }
    juce::MemoryBlock mb;
    juce::FlacAudioFormat flac;
    auto os = std::make_unique<juce::MemoryOutputStream> (mb, false);
    std::unique_ptr<juce::AudioFormatWriter> w (flac.createWriterFor (os.get(), juce::jlimit (8000.0, 192000.0, std::round (rate)), (unsigned) nc, bits, {}, 3));
    if (w == nullptr) return {};
    os.release();
    w->writeFromAudioSampleBuffer (*src, 0, n);
    w.reset();
    return mb.toBase64Encoding();
}
bool Song::fromFlac (const juce::String& s, juce::AudioBuffer<float>& out, double maxSeconds)
{
    juce::MemoryBlock mb;
    if (s.isEmpty() || ! mb.fromBase64Encoding (s) || mb.getSize() == 0) return false;
    juce::FlacAudioFormat flac;
    std::unique_ptr<juce::AudioFormatReader> rd (flac.createReaderFor (new juce::MemoryInputStream (mb, false), true));
    if (rd == nullptr || rd->lengthInSamples <= 0 || rd->numChannels < 1 || (double) rd->lengthInSamples > 192000.0 * maxSeconds) return false;
    out.setSize ((int) juce::jmin (rd->numChannels, 2u), (int) rd->lengthInSamples);
    return rd->read (&out, 0, out.getNumSamples(), 0, true, true);
}
// a number that says which sound this is (never 0)
static juce::int64 soundId (const juce::AudioBuffer<float>& b, double rate)
{
    juce::uint64 h = 1469598103934665603ull;
    auto mix = [&h] (juce::uint64 v) { h = (h ^ v) * 1099511628211ull; h ^= h >> 29; };
    const int n = b.getNumSamples(), nc = b.getNumChannels();
    mix ((juce::uint64) n); mix ((juce::uint64) nc); mix ((juce::uint64) juce::roundToInt (rate));
    if (n > 0 && nc > 0)
        for (int k = 0; k < 4096; ++k) mix ((juce::uint64) (juce::roundToInt (b.getSample (k % nc, (int) ((juce::int64) (n - 1) * k / 4095)) * 30000.0f) + 400000));
    h &= 0x7fffffffffffull;   // (a JSON number keeps 53 bits)
    return h == 0 ? 1 : (juce::int64) h;
}
// the impulse responses that are in use, by number: a co-op player's settings only name them
static std::vector<std::pair<juce::int64, std::weak_ptr<const ImpulseFile>>>& impulsePool() { static std::vector<std::pair<juce::int64, std::weak_ptr<const ImpulseFile>>> p; return p; }
static juce::CriticalSection& impulsePoolLock() { static juce::CriticalSection l; return l; }
static void poolImpulse (juce::int64 id, const std::shared_ptr<const ImpulseFile>& f)
{
    const juce::ScopedLock sl (impulsePoolLock());
    auto& p = impulsePool();
    p.erase (std::remove_if (p.begin(), p.end(), [id] (const auto& e) { return e.second.expired() || e.first == id; }), p.end());
    p.push_back ({ id, f });
}
std::shared_ptr<const ImpulseFile> ImpulseFile::make (const juce::String& name, juce::AudioBuffer<float> audio, double rate)
{
    if (audio.getNumSamples() < 2 || audio.getNumChannels() < 1 || ! (rate >= 2000.0 && rate <= 768000.0)) return nullptr;
    auto f = std::make_shared<ImpulseFile>();
    const int n = juce::jmin (audio.getNumSamples(), (int) (rate * 6.0));   // (the effect plays at most four seconds of it)
    f->name = name.substring (0, 120); f->rate = rate;
    f->audio.setSize (juce::jmin (2, audio.getNumChannels()), n);
    for (int c = 0; c < f->audio.getNumChannels(); ++c)
        for (int i = 0; i < n; ++i) { const float x = audio.getSample (c, i); f->audio.setSample (c, i, std::isfinite (x) ? x : 0.0f); }
    f->id = soundId (f->audio, rate);
    float scale = 1.0f;
    f->flac = Song::toFlac (f->audio, rate, 24, scale);   // (the level does not matter: the effect sets its own)
    poolImpulse (f->id, f);
    return f;
}
juce::var ImpulseFile::toVar() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("id", id); o->setProperty ("n", name); o->setProperty ("sr", rate); o->setProperty ("flac", flac);
    return juce::var (o);
}
std::shared_ptr<const ImpulseFile> ImpulseFile::fromVar (const juce::var& v)
{
    if (! v.isObject()) return nullptr;
    const auto want = (juce::int64) v["id"];
    if (want != 0)
    {
        const juce::ScopedLock sl (impulsePoolLock());
        for (auto& e : impulsePool()) if (e.first == want) if (auto f = e.second.lock()) return f;
    }
    auto made = readVar (v);
    if (made != nullptr && want != 0)
    {
        if (made->id != want) const_cast<ImpulseFile&> (*made).id = want;   // (rounding to 24 bits may give another number: the one of the file counts)
        poolImpulse (want, made);
    }
    return made;
}
std::shared_ptr<const ImpulseFile> ImpulseFile::readVar (const juce::var& v)
{
    juce::AudioBuffer<float> b;
    const double sr = (double) v["sr"];
    if (! v.isObject() || ! Song::fromFlac (v["flac"].toString(), b, 10.0)) return nullptr;
    return make (v["n"].toString(), std::move (b), sr);
}
// Clips that were read know only the number of their sound until this has run (patternFromVar looks it up among the sounds that are known)
static juce::CriticalSection& clipPoolLock() { static juce::CriticalSection l; return l; }
static std::vector<std::pair<juce::int64, std::weak_ptr<const ClipAudio>>>& clipPool() { static std::vector<std::pair<juce::int64, std::weak_ptr<const ClipAudio>>> p; return p; }
static void rememberClip (juce::int64 id, const std::shared_ptr<const ClipAudio>& a)
{
    const juce::ScopedLock sl (clipPoolLock());
    auto& p = clipPool();
    p.erase (std::remove_if (p.begin(), p.end(), [id] (const auto& e) { return e.second.expired() || e.first == id; }), p.end());
    p.push_back ({ id, a });
}
static std::shared_ptr<const ClipAudio> findClip (juce::int64 id)
{
    const juce::ScopedLock sl (clipPoolLock());
    for (auto& e : clipPool()) if (e.first == id) return e.second.lock();
    return nullptr;
}

std::shared_ptr<const ClipAudio> ClipAudio::make (const juce::String& name, juce::AudioBuffer<float> audio, double rate)
{
    if (audio.getNumSamples() < 2 || audio.getNumChannels() < 1 || ! (rate >= 2000.0 && rate <= 768000.0)) return nullptr;
    auto f = std::make_shared<ClipAudio>();
    f->name = name.substring (0, 120); f->rate = rate; f->audio = std::move (audio);
    const int n = f->audio.getNumSamples(), nc = f->audio.getNumChannels();
    for (int c = 0; c < nc; ++c) { float* d = f->audio.getWritePointer (c); for (int i = 0; i < n; ++i) if (! std::isfinite (d[i])) d[i] = 0.0f; }
    f->id = soundId (f->audio, rate);
    f->peaks.resize ((size_t) (n / 256 + 1), 0.0f);
    for (size_t k = 0; k < f->peaks.size(); ++k)
        for (int c = 0; c < nc; ++c) if (const int at = (int) k * 256, m = juce::jmin (256, n - at); m > 0) f->peaks[k] = juce::jmax (f->peaks[k], f->audio.getMagnitude (c, at, m));
    rememberClip (f->id, f);
    return f;
}

const std::vector<int>& ClipAudio::hits (int mode) const
{
    const int i = mode == 2 ? 1 : mode == 3 ? 2 : 0;
    std::call_once (hitOnce[i], [&] { hitList[i] = detectSlices (audio, rate, i == 1 ? 0.3f : i == 2 ? 0.55f : 0.45f, 1 << 20);
        // (a slice begins a little before its attack; here the attack itself has to be in the right place: it starts where the sound reaches a seventh of what it rises to, less the short fade between two pieces)
        const int len = audio.getNumSamples(), nc = audio.getNumChannels(), look = (int) (0.025 * rate), back = (int) (0.0017 * rate);
        for (auto& h : hitList[i])
        {
            if (h <= 0) continue;
            const int n = juce::jmin (look, len - h); float pk = 0.0f;
            for (int c = 0; c < nc; ++c) pk = juce::jmax (pk, audio.getMagnitude (c, h, n));
            for (int p = h; p < h + n; ++p) { float a = 0.0f; for (int c = 0; c < nc; ++c) a = juce::jmax (a, std::abs (audio.getSample (c, p))); if (a >= pk * 0.14f) { h = juce::jmax (h, p - back); break; } }
        } });
    return hitList[i];
}

static void fxFromVar (const juce::var& v, EffectSlot* fx)
{
    for (int i = 0; i < kNumFxSlots; ++i) fx[i] = EffectSlot {};
    if (auto* a = v.getArray())
        for (int i = 0; i < juce::jmin (kNumFxSlots, a->size()); ++i)
        {
            const auto o = (*a)[i];
            // older songs stored hosted plug-ins as type 7, which is now the Halftime effect
            int ty = (int) o["type"];
            if (ty == 7 && o.hasProperty ("plugin")) ty = kPluginFx;
            resetSlot (fx[i], ty);
            fx[i].bypass = (bool) o["bypass"];
            fx[i].side = o.hasProperty ("side") ? juce::jlimit (-1, kMaxTracks - 1, (int) o["side"]) : -1;
            if (fx[i].type == 13 && o.hasProperty ("ir")) fx[i].impulse = ImpulseFile::fromVar (o["ir"]);
            if (auto* p = o["p"].getArray())
            {
                // (0.3.262: inside the range of each setting - a damaged file could hand an effect a delay time or size it was never made for)
                const auto& d = effectDef (fx[i].type);
                const int known = fx[i].type == kPluginFx ? kMaxFxParams : o.hasProperty ("np") ? juce::jlimit (0, kMaxFxParams, (int) o["np"]) : oldParamCount (fx[i].type);
                for (int k = 0; k < juce::jmin (kMaxFxParams, p->size()); ++k)
                {
                    if (k >= known && k < d.numParams) continue;   // (a setting this song did not have yet: its default)
                    const double x = (double) (*p)[k];
                    if (k < d.numParams && fx[i].type != kPluginFx)
                        fx[i].p[k] = std::isfinite (x) ? (float) juce::jlimit ((double) d.params[k].min, (double) d.params[k].max, x) : d.params[k].def;
                    else
                        fx[i].p[k] = std::isfinite (x) ? (float) x : 0.0f;
                }
            }
            if (o.hasProperty ("plugin")) fx[i].plugin = pluginFromVar (o["plugin"]);
        }
}

bool Song::insertColumn (int leader)
{
    leader = leaderOf (juce::jlimit (0, numTracks - 1, leader));
    if (numTracks >= kMaxTracks || columnsOf (leader) >= 8) return false;
    const int at = leader + columnsOf (leader);
    std::vector<bool> isDefault ((size_t) kMaxTracks);
    for (int t = 0; t < kMaxTracks; ++t) isDefault[(size_t) t] = tracks[t].name == trackName (t);
    for (auto& p : patterns)
        for (int r = 0; r < p.numRows; ++r)
        {
            for (int t = numTracks; t > at; --t) p.at (r, t) = p.at (r, t - 1);
            p.at (r, at) = Cell {};
        }
    for (int t = numTracks; t > at; --t) { tracks[t] = tracks[t - 1]; isDefault[(size_t) t] = isDefault[(size_t) t - 1]; }
    tracks[at] = Track { trackName (at) };
    tracks[at].joined = true;
    for (auto& p : patterns)
        for (auto& l : p.lanes)
            if (l.track >= at) ++l.track;
    for (auto& in : instruments) if (in.outTrack >= at) ++in.outTrack;   // (the lane a plug-in instrument plays into moves with its track)
    for (int t = 0; t <= numTracks && t < kMaxTracks; ++t) if (tracks[t].mixOut >= at) ++tracks[t].mixOut;
    sessionColumnInserted (at);
    ++numTracks;
    for (int t = at; t < numTracks; ++t)
        if (isDefault[(size_t) t] || t == at) tracks[t].name = trackName (t);
    return true;
}

bool Song::removeColumn (int leader)
{
    leader = leaderOf (juce::jlimit (0, numTracks - 1, leader));
    const int cols = columnsOf (leader);
    if (cols <= 1) return false;
    const int at = leader + cols - 1;
    std::vector<bool> isDefault ((size_t) kMaxTracks);
    for (int t = 0; t < kMaxTracks; ++t) isDefault[(size_t) t] = tracks[t].name == trackName (t);
    for (auto& p : patterns)
    {
        for (int r = 0; r < p.numRows; ++r)
        {
            for (int t = at; t < numTracks - 1; ++t) p.at (r, t) = p.at (r, t + 1);
            p.at (r, numTracks - 1) = Cell {};
        }
        for (auto it = p.lanes.begin(); it != p.lanes.end();)
        {
            if (it->track == at) it = p.lanes.erase (it);
            else { if (it->track > at) --it->track; ++it; }
        }
    }
    for (int t = at; t < numTracks - 1; ++t) { tracks[t] = tracks[t + 1]; isDefault[(size_t) t] = isDefault[(size_t) t + 1]; }
    tracks[numTracks - 1] = Track { trackName (numTracks - 1) };
    for (auto& in : instruments) { if (in.outTrack == at) in.outTrack = kOutAuto; else if (in.outTrack > at) --in.outTrack; }
    for (int t = 0; t < numTracks && t < kMaxTracks; ++t) { if (tracks[t].mixOut == at) tracks[t].mixOut = -1; else if (tracks[t].mixOut > at) --tracks[t].mixOut; }
    sessionColumnRemoved (at);
    --numTracks;
    for (int t = at; t < numTracks; ++t)
        if (isDefault[(size_t) t]) tracks[t].name = trackName (t);
    return true;
}

EffectSlot* Song::fxChain (int addr)
{
    if (addr == -1) return masterFx;
    if (isRackAddr (addr)) return rackIndex (addr) < kMaxRacks ? racks[rackIndex (addr)].fx : nullptr;
    return addr >= 0 && addr < kMaxTracks ? tracks[addr].fx : nullptr;
}

// the effect slot a lane / modulation parameter belongs to (-1: it is not a parameter of an effect: volume, pan, MPE, ...) and the same parameter in another slot
static int fxParamSlot (int param)
{
    if (param >= kPluginParamBase) return (param - kPluginParamBase) / kPluginParamStride;
    if (isFxParamId (param)) return fxIdSlot (param);
    return -1;
}
static int fxParamInSlot (int param, int slot)
{
    if (param >= kPluginParamBase) return pluginParamId (slot, (param - kPluginParamBase) % kPluginParamStride);
    return fxParamId (slot, fxIdIndex (param));
}

int Song::moveEffect (int fromAddr, int slot, int toAddr)
{
    if (slot < 0 || slot >= kNumFxSlots || toAddr < -1 || toAddr >= numTracks) return -1;
    if (toAddr >= 0) toAddr = leaderOf (toAddr);   // (the extra note columns of a track have no chain of their own)
    auto* src = fxChain (fromAddr);
    auto* dst = fxChain (toAddr);
    if (src == nullptr || dst == nullptr || src == dst || src[slot].type == 0) return -1;
    int ns = -1;
    for (int s = 0; s < kNumFxSlots && ns < 0; ++s) if (dst[s].type == 0) ns = s;
    if (ns < 0) return -1;
    dst[ns] = src[slot];
    src[slot] = EffectSlot {};
    // automation and modulation of the effect's parameters follow it (a lane left over on the free slot it lands on is dropped)
    for (auto& p : patterns)
    {
        for (auto it = p.lanes.begin(); it != p.lanes.end();)
            if (it->track == toAddr && fxParamSlot (it->param) == ns) it = p.lanes.erase (it);
            else ++it;
        for (auto& l : p.lanes)
            if (l.track == fromAddr && fxParamSlot (l.param) == slot) { l.track = toAddr; l.param = fxParamInSlot (l.param, ns); }
    }
    mods.erase (std::remove_if (mods.begin(), mods.end(), [&] (const ModRoute& r) { return r.dstTrack == toAddr && fxParamSlot (r.param) == ns; }), mods.end());
    for (auto& r : mods)
        if (r.dstTrack == fromAddr && fxParamSlot (r.param) == slot) { r.dstTrack = toAddr; r.param = fxParamInSlot (r.param, ns); }
    return ns;
}

void Song::resetRacks()
{
    for (int r = 0; r < kMaxRacks; ++r)
    {
        racks[r] = Rack {};
        racks[r].name = "Rack " + juce::String (r + 1);
    }
}

void Song::resetTrackNames()
{
    for (int t = 0; t < kMaxTracks; ++t)
        tracks[t] = Track { trackName (t) };
}

namespace
{
// Small DSP helpers for the drum synthesis below
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void set (int type, double fc, double q, double sr) // 0 low-pass, 1 high-pass, 2 band-pass
    {
        const double w = juce::MathConstants<double>::twoPi * fc / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q), a0 = 1.0 + al;
        if (type == 0) { b0 = (1 - c) / 2 / a0; b1 = (1 - c) / a0; b2 = b0; }
        else if (type == 1) { b0 = (1 + c) / 2 / a0; b1 = -(1 + c) / a0; b2 = b0; }
        else { b0 = al / a0; b1 = 0; b2 = -al / a0; }
        a1 = -2 * c / a0; a2 = (1 - al) / a0;
    }
    double process (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
};

struct Comb
{
    std::vector<double> buf; int pos = 0; double fb, damp, lp = 0;
    Comb (int n, double f, double d) : buf ((size_t) n, 0.0), fb (f), damp (d) {}
    double process (double x) { const double y = buf[(size_t) pos]; lp = y * (1 - damp) + lp * damp; buf[(size_t) pos] = x + lp * fb; if (++pos >= (int) buf.size()) pos = 0; return y; }
};

struct Allpass
{
    std::vector<double> buf; int pos = 0;
    explicit Allpass (int n) : buf ((size_t) n, 0.0) {}
    double process (double x) { const double b = buf[(size_t) pos]; const double y = b - x; buf[(size_t) pos] = x + b * 0.5; if (++pos >= (int) buf.size()) pos = 0; return y; }
};

// Small-room reverb for one channel (the two channels use different delay sets so the tail is wide)
static std::vector<double> roomTail (const std::vector<double>& in, int outLen, bool right, double size)
{
    static const int cd[2][4] = { { 1116, 1188, 1277, 1356 }, { 1139, 1211, 1300, 1379 } };
    static const int ad[2][2] = { { 556, 441 }, { 579, 464 } };
    const int c = right ? 1 : 0;
    std::vector<Comb> combs;
    for (int i = 0; i < 4; ++i) combs.emplace_back ((int) (cd[c][i] * size), 0.82, 0.3);
    Allpass a1 (ad[c][0]), a2 (ad[c][1]);
    std::vector<double> out ((size_t) outLen, 0.0);
    for (int i = 0; i < outLen; ++i)
    {
        const double x = i < (int) in.size() ? in[(size_t) i] : 0.0;
        double s = 0.0;
        for (auto& cb : combs) s += cb.process (x);
        out[(size_t) i] = a2.process (a1.process (s));
    }
    return out;
}
} // namespace

// Built-in drum synthesis. spec = "kind" or "kind:kit" (kits: 909, 808, acoustic, lofi, hard; no kit = 909).
// Layered, filtered and saturated sources, modal drum heads, an FM metal cluster for the cymbals and a small room
// on the snare / clap / rim / hats (the latter make those samples stereo).
static void genDrum (Instrument& in, const juce::String& spec)
{
    const double tp = juce::MathConstants<double>::twoPi;
    const juce::String kind = spec.upToFirstOccurrenceOf (":", false, false);
    const juce::String kit = spec.contains (":") ? spec.fromFirstOccurrenceOf (":", false, false) : juce::String ("909");
    const bool k808 = kit == "808", kAc = kit == "acoustic", kLo = kit == "lofi", kHard = kit == "hard";
    const double sr = 48000.0;
    juce::Random rnd (1234);

    double len = 0.12, wet = 0.0, tail = 0.0, roomSize = 1.0;
    if (kind == "kick") len = k808 ? 1.1 : kHard ? 0.26 : kAc ? 0.32 : kLo ? 0.42 : 0.5;
    else if (kind == "snare") { len = k808 ? 0.3 : kAc ? 0.42 : kLo ? 0.36 : 0.34; wet = kAc ? 0.32 : k808 ? 0.10 : 0.17; tail = kAc ? 0.4 : 0.28; roomSize = kAc ? 1.5 : 1.0; }
    else if (kind == "ohat") { len = 0.45; wet = 0.07; tail = 0.12; }
    else if (kind == "hat") { len = 0.12; wet = 0.05; tail = 0.06; }
    else if (kind == "clap") { len = 0.3; wet = kAc ? 0.34 : 0.28; tail = 0.3; roomSize = kAc ? 1.4 : 1.0; }
    else if (kind == "rim") { len = 0.12; wet = 0.12; tail = 0.15; }
    else if (kind == "riser") len = 3.6;                                    // (song builder) a noise sweep that swells up and stops dead
    else if (kind == "impact") { len = 2.0; wet = 0.30; tail = 1.4; roomSize = 2.0; }   // a sub boom for the first beat of a drop
    else if (kind == "crash") { len = 2.2; wet = 0.18; tail = 1.0; roomSize = 1.5; }   // a crash cymbal
    const int nd = (int) (len * sr);
    std::vector<double> dry ((size_t) nd, 0.0);

    static const double hatF[6] = { 205.3, 304.4, 369.6, 522.7, 540.0, 800.0 }; // the classic 808 cymbal oscillator set
    if (kind == "kick")
    {
        double f0 = 175.0, f1 = 48.0, kp = 36.0, kd = 7.5, drive = 1.7, click = 0.3;
        if (k808)       { f0 = 130.0; f1 = 47.0; kp = 15.0; kd = 3.0; drive = 1.6; click = 0.07; }
        else if (kAc)   { f0 = 118.0; f1 = 64.0; kp = 26.0; kd = 13.0; drive = 1.15; click = 0.4; }
        else if (kLo)   { f0 = 145.0; f1 = 52.0; kp = 28.0; kd = 8.5; drive = 2.1; click = 0.12; }
        else if (kHard) { f0 = 230.0; f1 = 55.0; kp = 60.0; kd = 14.0; drive = 3.6; click = 0.55; }
        Biquad clickBp, skin; clickBp.set (2, 3200.0, 0.9, sr); skin.set (0, 240.0, 0.7, sr);
        double ph = 0.0, xp = 0.0, yp = 0.0;
        for (int i = 0; i < nd; ++i)
        {
            const double t = i / sr, noise = rnd.nextDouble() * 2.0 - 1.0;
            ph += (f1 + (f0 - f1) * std::exp (-t * kp) + 55.0 * std::exp (-t * 400.0)) / sr; // sweep plus a quick initial snap
            const double sub = std::sin (tp * ph) * std::exp (-t * kd) + 0.18 * std::sin (2.0 * tp * ph) * std::exp (-t * kd * 2.2);
            double s = std::tanh (drive * sub);
            s += clickBp.process (noise) * std::exp (-t * 520.0) * click * 2.0 + std::sin (tp * 1900.0 * t) * std::exp (-t * 1100.0) * click * 0.35;
            if (kAc) s += skin.process (noise) * std::exp (-t * 50.0) * 0.9; // skin thump
            s *= juce::jmin (1.0, t / 0.0006);
            const double y = s - xp + 0.995 * yp; // remove DC
            xp = s; yp = y;
            dry[(size_t) i] = y;
        }
    }
    else if (kind == "snare")
    {
        double fA = 188.0, kt = 24.0, tone = 0.5, kn = 15.0, nz = 0.8, hpF = 1300.0, drive = 1.0;
        if (k808)       { fA = 182.0; kt = 28.0; tone = 0.6; kn = 22.0; nz = 0.45; hpF = 2300.0; }
        else if (kAc)   { fA = 205.0; kt = 34.0; tone = 0.42; kn = 11.0; nz = 0.9; hpF = 900.0; }
        else if (kLo)   { fA = 192.0; kt = 30.0; tone = 0.5; kn = 15.0; nz = 0.7; hpF = 1000.0; }
        else if (kHard) { fA = 228.0; kt = 19.0; tone = 0.5; kn = 9.0; nz = 1.0; hpF = 1100.0; drive = 2.2; }
        static const double ratio[5] = { 1.0, 1.59, 2.14, 2.30, 2.65 }, amp[5] = { 1.0, 0.6, 0.4, 0.3, 0.2 }; // circular membrane modes
        double ph[5] = {};
        Biquad hpN, bpW, hpC; hpN.set (1, hpF, 0.7, sr); bpW.set (2, 5200.0, 0.7, sr); hpC.set (1, 2500.0, 0.7, sr);
        for (int i = 0; i < nd; ++i)
        {
            const double t = i / sr, noise = rnd.nextDouble() * 2.0 - 1.0;
            double body = 0.0;
            for (int m = 0; m < 5; ++m)
            {
                ph[m] += fA * ratio[m] * (1.0 + 0.25 * std::exp (-t * 70.0)) / sr;
                body += amp[m] * std::sin (tp * ph[m]) * std::exp (-t * kt * (1.0 + 0.5 * m));
            }
            const double n1 = hpN.process (noise);
            const double wires = (n1 * 0.6 + bpW.process (n1) * 1.2) * (std::exp (-t * kn) * 0.75 + std::exp (-t * kn * 0.4) * 0.25);
            const double crack = hpC.process (noise) * std::exp (-t * 480.0) * 0.4;
            dry[(size_t) i] = std::tanh (drive * (tone * 0.5 * body + nz * 0.8 * wires + crack)) * juce::jmin (1.0, t / 0.0004);
        }
    }
    else if (kind == "hat" || kind == "ohat")
    {
        const bool open = kind == "ohat";
        double mMix = 0.7, nMix = 0.6, kc = 62.0, ko = 8.5;
        if (k808)       { mMix = 1.0; nMix = 0.2; kc = 70.0; ko = 6.5; }
        else if (kAc)   { mMix = 0.3; nMix = 1.0; kc = 44.0; ko = 5.0; }
        else if (kLo)   { mMix = 0.55; nMix = 0.55; kc = 55.0; ko = 7.5; }
        else if (kHard) { mMix = 0.8; nMix = 0.7; kc = 85.0; ko = 10.5; }
        Biquad b1, b2, hpM, hpN; b1.set (2, 7400.0, 1.4, sr); b2.set (2, 10800.0, 1.8, sr); hpM.set (1, 6500.0, 0.7, sr); hpN.set (1, 8000.0, 0.7, sr);
        for (int i = 0; i < nd; ++i)
        {
            const double t = i / sr, noise = rnd.nextDouble() * 2.0 - 1.0;
            double metal = 0.0;
            for (double f : hatF) metal += std::sin (tp * f * t + 2.3 * std::sin (tp * f * 1.41 * t)); // FM cluster: inharmonic, not aliased like squares
            metal /= 6.0;
            const double m = hpM.process (b1.process (metal) + 0.8 * b2.process (metal));
            double env = open ? std::exp (-t * ko) * (0.88 + 0.12 * std::sin (tp * 29.0 * t)) : std::exp (-t * kc) + 0.25 * std::exp (-t * kc * 0.3);
            if (open && t < 0.008) env = 1.0;
            dry[(size_t) i] = (m * mMix * 1.5 + hpN.process (noise) * nMix) * env * juce::jmin (1.0, t / 0.0003);
        }
    }
    else if (kind == "clap")
    {
        double kc = 24.0;
        if (k808) kc = 30.0; else if (kAc) kc = 17.0; else if (kLo) kc = 28.0; else if (kHard) kc = 20.0;
        static const double start[4] = { 0.0, 0.0092, 0.0185, 0.0285 }, bamp[4] = { 1.0, 0.85, 0.9, 1.0 };
        Biquad bp, hp; bp.set (2, 1150.0, 1.1, sr); hp.set (1, 500.0, 0.7, sr);
        for (int i = 0; i < nd; ++i)
        {
            const double t = i / sr, noise = rnd.nextDouble() * 2.0 - 1.0;
            double e = 0.0;
            for (int b = 0; b < 3; ++b) if (t >= start[b] && t < start[b + 1]) e = bamp[b] * std::exp (-(t - start[b]) * 380.0);
            if (t >= start[3]) e = std::exp (-(t - start[3]) * kc) * bamp[3];
            dry[(size_t) i] = bp.process (hp.process (noise)) * e * 2.2;
        }
    }
    else if (kind == "riser")
    {
        Biquad bp, hp; hp.set (1, 250.0, 0.7, sr);
        double ph = 0.0;
        for (int i = 0; i < nd; ++i)
        {
            const double t = i / sr, u = t / len, noise = rnd.nextDouble() * 2.0 - 1.0;
            if (i % 32 == 0) bp.set (2, 300.0 * std::pow (30.0, u), 1.1 + 2.2 * u, sr);          // the band sweeps 300 Hz -> 9 kHz
            ph += 110.0 * std::pow (8.0, u) / sr;                                                 // a tone climbs 110 Hz -> 880 Hz with it
            const double env = std::pow (u, 2.0) * (0.35 + 0.65 * u);
            const double tone = std::sin (tp * ph) + 0.4 * std::sin (tp * 2.0 * ph + 0.7);
            dry[(size_t) i] = (hp.process (bp.process (noise)) * 1.5 + 0.3 * tone) * env * juce::jmin (1.0, t / 0.01);
        }
    }
    else if (kind == "impact")
    {
        Biquad lpN; lpN.set (0, 800.0, 0.7, sr);
        double ph = 0.0;
        for (int i = 0; i < nd; ++i)
        {
            const double t = i / sr, noise = rnd.nextDouble() * 2.0 - 1.0;
            ph += (27.0 + 70.0 * std::exp (-t * 5.5)) / sr;                                       // a drop from ~95 Hz to a 27 Hz rumble
            const double sub = std::sin (tp * ph) * std::exp (-t * 1.5) + 0.3 * std::sin (tp * 2.0 * ph) * std::exp (-t * 3.2);
            const double boom = lpN.process (noise) * std::exp (-t * 7.0) * 0.9;
            dry[(size_t) i] = (std::tanh (1.9 * (sub + boom)) + noise * std::exp (-t * 260.0) * 0.4) * juce::jmin (1.0, t / 0.0008);
        }
    }
    else if (kind == "crash")
    {
        Biquad hpN, hpM, b1; hpN.set (1, 3200.0, 0.7, sr); hpM.set (1, 5200.0, 0.7, sr); b1.set (2, 8200.0, 0.9, sr);
        for (int i = 0; i < nd; ++i)
        {
            const double t = i / sr, noise = rnd.nextDouble() * 2.0 - 1.0;
            double metal = 0.0;
            for (double f : hatF) metal += std::sin (tp * f * 1.7 * t + 2.6 * std::sin (tp * f * 1.41 * t));
            metal /= 6.0;
            const double env = 0.7 * std::exp (-t * 2.3) + 0.6 * std::exp (-t * 16.0);
            dry[(size_t) i] = (hpN.process (noise) * 0.9 + hpM.process (b1.process (metal)) * 1.4) * env * juce::jmin (1.0, t / 0.0004);
        }
    }
    else // rim: a woody side-stick built from a few resonances
    {
        Biquad hp; hp.set (1, 2500.0, 0.7, sr);
        for (int i = 0; i < nd; ++i)
        {
            const double t = i / sr, noise = rnd.nextDouble() * 2.0 - 1.0;
            dry[(size_t) i] = std::sin (tp * 1750.0 * t) * std::exp (-t * 110.0) * 0.5 + std::sin (tp * 3100.0 * t) * std::exp (-t * 160.0) * 0.25
                              + std::sin (tp * 480.0 * t) * std::exp (-t * 60.0) * 0.5 + std::sin (tp * 270.0 * t) * std::exp (-t * 40.0) * 0.25
                              + hp.process (noise) * std::exp (-t * 300.0) * 0.25;
        }
    }

    if (kLo) // dusty sampler: roll off the top, drop the sample rate a little
    {
        Biquad lp; lp.set (0, 5200.0, 0.7, sr);
        double held = 0.0;
        for (int i = 0; i < nd; ++i) { const double s = lp.process (dry[(size_t) i]); if (i % 2 == 0) held = std::round (s * 48.0) / 48.0; dry[(size_t) i] = held; }
    }

    const int n = nd + (int) (tail * sr);
    const bool stereo = wet > 0.0;
    in.sample.setSize (stereo ? 2 : 1, n);
    in.sampleRate = sr;
    std::vector<double> chan[2];
    for (int c = 0; c < (stereo ? 2 : 1); ++c)
    {
        chan[c].assign ((size_t) n, 0.0);
        for (int i = 0; i < nd; ++i) chan[c][(size_t) i] = dry[(size_t) i];
        if (! stereo) break;
        const auto rv = roomTail (dry, n, c == 1, roomSize);
        double ed = 0.0, er = 0.0;
        for (double v : dry) ed += v * v;
        for (double v : rv) er += v * v;
        const double g = er > 0.0 ? std::sqrt (wet * ed / er) : 0.0; // the room carries `wet` of the dry energy
        for (int i = 0; i < n; ++i) chan[c][(size_t) i] += rv[(size_t) i] * g;
    }
    // normalise and fade the tail so it never clicks
    double peak = 0.0;
    for (int c = 0; c < (stereo ? 2 : 1); ++c) for (double v : chan[c]) peak = juce::jmax (peak, std::abs (v));
    const double g = peak > 0.0 ? (kind == "kick" ? 0.95 : 0.9) / peak : 1.0;
    const int fade = juce::jmin (n, 192);
    for (int c = 0; c < (stereo ? 2 : 1); ++c)
    {
        auto* d = in.sample.getWritePointer (c);
        for (int i = 0; i < n; ++i) d[i] = (float) (chan[c][(size_t) i] * g * (i >= n - fade ? (double) (n - 1 - i) / (double) fade : 1.0));
    }
}

bool Instrument::loadSource (const juce::String& src)
{
    sampleEdited = false;
    if (src.startsWith ("builtin:"))
    {
        genDrum (*this, src.fromFirstOccurrenceOf (":", false, false));
        type = Sampler;
        source = src;
        sustain = 1.0f;
        attack = 0.0f;
        release = 0.02f;
        return true;
    }

    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (juce::File (src)));
    if (reader == nullptr || reader->lengthInSamples <= 0)
        return false;

    const auto len = (int) juce::jmin<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 60.0));
    sample.setSize ((int) juce::jmin<unsigned> (reader->numChannels, 2u), len);
    reader->read (&sample, 0, len, 0, true, true);
    sampleRate = reader->sampleRate;
    type = Sampler;
    source = src;
    attack = 0.0f;
    sustain = 1.0f;
    release = 0.03f;
    return true;
}

void Song::initEmpty()
{
    title = "Untitled";
    notes.clear(); scaleType = -1; scaleRoot = 0;
    tuning = Tuning {};
    grooves.clear(); grooveSel = -1; grooveAmount = 0.7f; grooveTiming = 1.0f; grooveAccent = 0.5f; grooveLive = true;
    scenes.clear(); sessionQuant = 2; midiMap.clear();
    mods.clear();
    for (auto& l : lfos) l = ModLfo {};
    bpm = 125.0f;
    lpb = 4;
    ticks = 6;
    sigNum = sigDen = 4;
    hqSound = false;
    trackerFx = 0; pressOut = 0;
    numTracks = 16;
    masterVol = 0.8f;
    visual.reset();
    visualRig.reset();
    instruments.clear();
    patterns.clear();
    order.clear(); orderB.clear();
    resetTrackNames();
    for (auto& f : masterFx) f = EffectSlot {};
    resetRacks();
    patterns.emplace_back (64);
    order.push_back (0);
    instruments.push_back (vaInit());   // the default synth: the analog engine (0.3.72)
}

// loudness of every demo voice against its preset (tuned so the demos stay as loud as before)
static constexpr float L_BASS = 1.0f, L_LEAD = 1.0f, L_PAD = 0.9f,
    F_FBASS = 1.0f, F_SUB = 1.0f, F_CLAV = 1.0f, F_KEYS = 1.0f, F_LEAD = 1.0f,
    H_SUB = 1.0f, H_REESE = 1.0f, H_SAWS = 1.0f, H_PLUCK = 1.0f, H_LEAD = 0.8f, H_PAD = 0.6f, H_RISER = 1.0f, H_GLASS = 1.0f;
// A demo voice: a factory preset of the analog engine (the demos used plain oscillators before 0.3.84), at `level` times its own loudness
static Instrument demoVoice (const char* preset, const char* name, float level)
{
    const int i = vaFindPreset (preset);
    Instrument in = i >= 0 ? vaPresetInstrument (i) : vaInit();
    in.name = name;
    in.gain *= level;
    return in;
}

void Song::initDemo()
{
    initEmpty();
    title = "Demo - Four on the floor";
    instruments.clear();

    const char* drums[] = { "kick", "snare", "hat" };
    for (auto* d : drums)
    {
        Instrument in;
        in.name = juce::String (d).substring (0, 1).toUpperCase() + juce::String (d).substring (1);
        in.gain = 0.9f;
        in.loadSource ("builtin:" + juce::String (d));
        instruments.push_back (std::move (in));
    }

    instruments.push_back (demoVoice ("Moog Sub", "Deep Bass", L_BASS));
    instruments.push_back (demoVoice ("Echo Pluck", "Pluck Lead", L_LEAD));
    instruments.push_back (demoVoice ("Dark Pad", "Dark Pad", L_PAD));   // long chords under the arpeggio
    instruments[0].rootNote += 3;   // a kick a minor third lower: deeper and longer

    const char* names[] = { "Kick", "Snare", "Hat", "Bass", "Lead", "Pad", "Pad 2", "Pad 3", "Pad 4" };
    for (int t = 0; t < 9; ++t)
        tracks[t].name = names[t];
    for (int t : { 6, 7, 8 }) tracks[t].joined = true;   // the pad is a four-note chord over four columns
    tracks[5].vol = 0.55f;
    resetSlot (tracks[5].fx[0], 1); tracks[5].fx[0].p[1] = 2400.0f; tracks[5].fx[0].p[2] = 0.8f;        // warm filter
    resetSlot (tracks[5].fx[1], 4); tracks[5].fx[1].p[4] = 0.4f;                                        // chorus
    resetSlot (tracks[5].fx[2], 3); tracks[5].fx[2].p[0] = 0.92f; tracks[5].fx[2].p[1] = 0.55f; tracks[5].fx[2].p[2] = 0.42f;   // a big hall
    resetSlot (tracks[3].fx[0], 1);
    tracks[3].fx[0].p[1] = 1400.0f;
    tracks[3].fx[0].p[2] = 3.0f;
    resetSlot (tracks[4].fx[0], 2);
    resetSlot (tracks[4].fx[1], 3);
    tracks[4].fx[1].p[0] = 0.85f; tracks[4].fx[1].p[2] = 0.34f;
    resetSlot (tracks[1].fx[0], 3);
    tracks[1].fx[0].p[2] = 0.3f;
    resetSlot (masterFx[0], 6);
    masterFx[0].p[0] = -10.0f;
    masterFx[0].p[1] = 3.0f;
    tracks[4].pan = 0.2f;
    tracks[2].pan = -0.25f;

    Pattern p (64);
    p.name = "Groove";
    static const int bassNotes[] = { 33, 33, 36, 31 };
    static const int arp[] = { 57, 60, 64, 67, 64, 60 };
    for (int r = 0; r < 64; ++r)
    {
        const int m = r % 16;
        if (m == 0 || m == 8) p.at (r, 0) = { 36, 0, kNone, 0, 0 };
        if (m == 4 || m == 12) p.at (r, 1) = { 38, 1, kNone, 0, 0 };
        if (r % 2 == 0) p.at (r, 2) = { 60, 2, (r % 4 == 0) ? 0x70 : 0x40, 0, 0 };
        if (m == 0 || m == 6 || m == 8 || m == 14)
            p.at (r, 3) = { bassNotes[(r / 16) % 4], 3, kNone, 0, 0 };
        if (r % 2 == 0)
            p.at (r, 4) = { arp[(r / 2) % 6] + ((r / 16) % 4 == 3 ? -2 : 0), 4, (r % 4 == 0) ? kNone : 0x50, 0, 0 };
    }
    {   // the pad: Am7 | Am(add9) | Cmaj7 | G6 over the bass A A C G, one chord per bar
        static const int chord[4][4] = { { 57, 60, 64, 67 }, { 57, 60, 64, 71 }, { 60, 64, 67, 71 }, { 55, 59, 62, 64 } };
        for (int b = 0; b < 4; ++b)
            for (int k = 0; k < 4; ++k)
                p.at (b * 16, 5 + k) = { chord[b][k], 5, k == 0 ? 0x60 : 0x50, 0, 0 };
    }
    AutoLane sweep;
    sweep.track = 3;
    sweep.param = fxParamId (0, 1); // bass filter cutoff
    sweep.points = { { 0.0f, 0.25f }, { 32.0f, 0.85f }, { 64.0f, 0.25f } };
    p.lanes.push_back (sweep);
    patterns.clear();
    patterns.push_back (std::move (p));
    order.clear(); orderB.clear();
    order.push_back (0);
}

#include "FunkDemo.inc"
#include "HalfPastTwo.inc"
#include "ElectroDemo.inc"
#include "TrapDemo.inc"
#include "DeepHouseDemo.inc"
#include "NeuroDemo.inc"
#include "VictoryDemo.inc"

juce::var Song::metaToVar() const
{
    auto* root = new juce::DynamicObject();
    root->setProperty ("title", title);
    if (notes.isNotEmpty()) root->setProperty ("notes", notes);
    if (scaleType >= 0) { root->setProperty ("scaleType", scaleType); root->setProperty ("scaleRoot", scaleRoot); }
    if (! tuning.standard())
    {
        auto* tn = new juce::DynamicObject();
        tn->setProperty ("steps", tuning.steps); tn->setProperty ("period", tuning.period); tn->setProperty ("label", juce::String (tuning.label));
        if (tuning.custom)
        {
            juce::Array<juce::var> cs; for (int i = 0; i < tuning.steps; ++i) cs.add (tuning.list[i]);
            tn->setProperty ("cents", cs);
        }
        root->setProperty ("tuning", juce::var (tn));
    }
    root->setProperty ("bpm", bpm);
    root->setProperty ("lpb", lpb);
    root->setProperty ("ticks", ticks);
    if (sigNum != 4 || sigDen != 4) { juce::Array<juce::var> m; m.add (sigNum); m.add (sigDen); root->setProperty ("meter", m); }
    if (hqSound) root->setProperty ("hq", 1);
    if (trackerFx != 0) root->setProperty ("tfx", trackerFx);
    if (pressOut != 0) root->setProperty ("pressOut", pressOut);
    root->setProperty ("numTracks", numTracks);
    root->setProperty ("master", masterVol);
    if (! visual.isDefault()) root->setProperty ("visual", visual.toVar());
    if (! visualRig.isDefault()) root->setProperty ("visualRig", visualRig.toVar());
    if (! grooves.empty())   // (0.3.221) the groove pool
    {
        juce::Array<juce::var> gl;
        for (const auto& gd : grooves)
        {
            auto* go = new juce::DynamicObject();
            go->setProperty ("name", gd.name); go->setProperty ("src", gd.source);
            juce::Array<juce::var> sh, ac;
            for (float x : gd.shift) sh.add (x);
            for (float x : gd.accent) ac.add (x);
            go->setProperty ("shift", sh); go->setProperty ("accent", ac);
            gl.add (juce::var (go));
        }
        root->setProperty ("grooves", gl);
        root->setProperty ("grooveSel", grooveSel);
        root->setProperty ("grooveAmt", grooveAmount); root->setProperty ("grooveTim", grooveTiming); root->setProperty ("grooveAcc", grooveAccent);
        root->setProperty ("grooveLive", grooveLive);
    }

    juce::Array<juce::var> trk;
    for (int i = 0; i < numTracks; ++i)
    {
        const auto& t = tracks[i];
        auto* o = new juce::DynamicObject();
        o->setProperty ("name", t.name);
        o->setProperty ("vol", t.vol);
        o->setProperty ("pan", t.pan);
        o->setProperty ("mute", t.mute);
        o->setProperty ("solo", t.solo);
        if (t.dcRemove) o->setProperty ("dcRemove", true);
        if (t.mixOut >= 0) o->setProperty ("mixOut", t.mixOut);
        if (t.eqOn || t.eqGain[0] != 0.0f || t.eqGain[1] != 0.0f || t.eqGain[2] != 0.0f)
        {
            juce::Array<juce::var> e; e.add (t.eqOn);
            for (float g : t.eqGain) e.add (g);
            for (float f : t.eqFreq) e.add (f);
            e.add (t.eqQ);
            o->setProperty ("eq", e);
        }
        if (t.eqPos >= 0) o->setProperty ("eqPos", t.eqPos);
        o->setProperty ("inst", t.inst);
        o->setProperty ("joined", t.joined);
        if (t.chordMode != 0) o->setProperty ("chordMode", t.chordMode);
        if (t.grooveOn) o->setProperty ("groove", true);
        if (! t.nfx.isDefault())
        {
            const auto& n = t.nfx;
            juce::Array<juce::var> a;
            for (int x : { n.on ? 1 : 0, n.stack, n.strum, n.strumDir, n.arp, n.arpRate, n.arpOct, n.gate, n.repeat, n.ratchet, n.decay, n.euclidK, n.euclidN, n.euclidRot, n.loopRows }) a.add (x);
            o->setProperty ("nfx", a);
        }
        if (t.freezeInst >= 0) { o->setProperty ("freeze", t.freezeInst); o->setProperty ("freezeHash", juce::String::toHexString ((juce::int64) t.freezeHash)); }
        { juce::Array<juce::var> sd; bool any = false; for (float x : t.send) { sd.add (x); any |= x > 0.0f; } if (any) o->setProperty ("send", sd); }
        o->setProperty ("fx", fxToVar (t.fx));
        trk.add (juce::var (o));
    }
    root->setProperty ("tracks", trk);
    root->setProperty ("masterFx", fxToVar (masterFx));
    {
        juce::Array<juce::var> rk;
        for (const auto& r : racks)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("name", r.name);
            o->setProperty ("group", r.group);
            o->setProperty ("mute", r.mute);
            o->setProperty ("level", r.level);
            o->setProperty ("fx", fxToVar (r.fx));
            rk.add (juce::var (o));
        }
        root->setProperty ("racks", rk);
    }


    juce::Array<juce::var> ord;
    for (int o : order) ord.add (o);
    root->setProperty ("order", ord);
    if (! orderB.empty())   // (0.3.267) deck B
    {
        juce::Array<juce::var> ob;
        for (int o : orderB) ob.add (o);
        root->setProperty ("orderB", ob);
        root->setProperty ("xfadeBars", xfadeBars);
        if (deckSeed != 7) root->setProperty ("deckSeed", deckSeed);
        if (deckInTime) root->setProperty ("deckInTime", 1);
    }
    if (! scenes.empty())
    {
        juce::Array<juce::var> sa;
        for (auto& s : scenes)
        {
            auto* so = new juce::DynamicObject();
            so->setProperty ("name", s.name);
            juce::Array<juce::var> cl;
            for (int t = 0; t < kMaxTracks; ++t)
                if (s.clip[(size_t) t] >= 0) { juce::Array<juce::var> pr; pr.add (t); pr.add (s.clip[(size_t) t]); cl.add (juce::var (pr)); }
            so->setProperty ("clips", cl);
            sa.add (juce::var (so));
        }
        root->setProperty ("scenes", sa);
        root->setProperty ("squant", sessionQuant);
    }
    if (! mods.empty())
    {
        juce::Array<juce::var> ma;
        for (auto& m : mods)
        {
            auto* mo = new juce::DynamicObject();
            mo->setProperty ("sk", m.srcKind); mo->setProperty ("src", m.src); mo->setProperty ("dst", m.dstTrack); mo->setProperty ("param", m.param);
            mo->setProperty ("amt", m.amount); mo->setProperty ("rel", m.release); mo->setProperty ("on", m.enabled);
            mo->setProperty ("atk", m.attack); mo->setProperty ("mode", m.mode); mo->setProperty ("thr", m.threshold);
            ma.add (juce::var (mo));
        }
        root->setProperty ("mods", ma);
        juce::Array<juce::var> la;
        for (auto& l : lfos) { juce::Array<juce::var> a; a.add (l.shape); a.add (l.beats); la.add (juce::var (a)); }
        root->setProperty ("lfos", la);
    }
    return juce::var (root);
}

bool Song::embedsPcm (const Instrument& i, bool embedFileSamples)
{
    return (i.source.isEmpty() || i.sampleEdited || (embedFileSamples && ! i.source.startsWith ("builtin:")))
           && (i.type == Instrument::Sampler || (i.type == Instrument::Synth && i.engine == 2 && i.grSource == 0)
               || (i.type == Instrument::Synth && i.engine == 5 && std::any_of (i.lySnd.begin(), i.lySnd.end(), [] (const std::shared_ptr<const Instrument>& s) { return s != nullptr && s->engine == 2 && s->grSource == 0; })))   // (a granular layer reads the sample of the instrument)
           && i.sample.getNumSamples() > 0;
}

void Song::addPcm (juce::DynamicObject& o, const Instrument& i)
{
    const int nc = i.sample.getNumChannels(), n = i.sample.getNumSamples();
    // (0.3.264) a sound with more in it than 16 bits can hold (a 24-bit recording, an edited sample, anything above full scale) is kept as 24-bit FLAC
    bool fine = false;
    for (int c = 0; c < nc && ! fine; ++c)
    {
        const float* d = i.sample.getReadPointer (c);
        for (int k = 0; k < n && ! fine; ++k) { const float a = d[k] * 32767.0f, b = d[k] * 32768.0f; fine = (std::abs (a - std::round (a)) > 0.02f && std::abs (b - std::round (b)) > 0.02f) || std::abs (d[k]) > 1.00001f; }
    }
    if (fine)
    {
        static juce::CriticalSection cacheLock;
        struct Kept { juce::int64 id; juce::String flac; float scale; };
        static std::vector<Kept> cache;                                // (encoding takes a moment and songs are saved again and again)
        juce::int64 id = soundId (i.sample, i.sampleRate);
        {   // every sample counts here: one changed sample is another sound
            juce::uint64 h = (juce::uint64) id;
            for (int c = 0; c < nc; ++c) { const auto* d = reinterpret_cast<const juce::uint32*> (i.sample.getReadPointer (c)); for (int k = 0; k < n; ++k) h = (h ^ d[k]) * 1099511628211ull; }
            id = (juce::int64) h;
        }
        Kept kept { 0, {}, 1.0f };
        { const juce::ScopedLock sl (cacheLock); for (auto& k : cache) if (k.id == id) kept = k; }
        if (kept.flac.isEmpty())
        {
            kept.id = id; kept.flac = toFlac (i.sample, i.sampleRate, 24, kept.scale);
            const juce::ScopedLock sl (cacheLock);
            if (cache.size() >= 64) cache.erase (cache.begin());
            cache.push_back (kept);
        }
        if (kept.flac.isNotEmpty())
        {
            o.setProperty ("pcmf", kept.flac); o.setProperty ("pcmg", (double) kept.scale); o.setProperty ("pcmCh", nc); o.setProperty ("rate", i.sampleRate);
            return;
        }
    }
    juce::MemoryBlock mb ((size_t) nc * (size_t) n * 2);
    auto* d = static_cast<juce::int16*> (mb.getData());
    for (int c = 0; c < nc; ++c)
        for (int k = 0; k < n; ++k)
            d[(size_t) k * (size_t) nc + (size_t) c] = (juce::int16) juce::jlimit (-32768, 32767, juce::roundToInt (i.sample.getSample (c, k) * 32767.0f));
    o.setProperty ("pcm", mb.toBase64Encoding());
    o.setProperty ("pcmCh", nc);
    o.setProperty ("rate", i.sampleRate);
}

juce::int64 Song::zonesId (const std::vector<SampleZone>& zones)
{
    juce::uint64 h = 1469598103934665603ull;
    auto mix = [&] (juce::uint64 v) { h = (h ^ v) * 1099511628211ull; h ^= h >> 29; };
    mix ((juce::uint64) zones.size());
    for (const auto& z : zones)
    {
        const int n = z.sample.getNumSamples(), nc = z.sample.getNumChannels();
        mix ((juce::uint64) n); mix ((juce::uint64) nc); mix ((juce::uint64) juce::roundToInt (z.sampleRate));
        for (int v : { z.root, z.keyLo, z.keyHi, z.velLo, z.velHi, z.loopStart, z.loopEnd, juce::roundToInt (z.gain * 100000.0f), juce::roundToInt (z.tuneCents * 100.0f), z.stereo ? 1 : 0 })
            mix ((juce::uint64) (juce::int64) v);
        // 256 places of the sound (saved as 16 bit, so rounded to coarser steps: the same after saving and loading)
        if (n > 0 && nc > 0)
            for (int k = 0; k < 256; ++k) mix ((juce::uint64) (juce::roundToInt (z.sample.getSample (k % nc, (int) ((juce::int64) (n - 1) * k / 255)) * 1000.0f) + 40000));
    }
    return (juce::int64) h;
}

void Song::addZones (juce::DynamicObject& o, const Instrument& i)
{
    if (! embedsZones (i)) return;
    // Encoding takes a moment and a song is saved (autosave, co-op) again and again: what a set of zones became is remembered.
    static juce::CriticalSection cacheLock;
    static std::vector<std::pair<juce::int64, juce::var>> cache;
    const juce::int64 id = zonesId (*i.zones);
    {
        const juce::ScopedLock sl (cacheLock);
        for (auto& c : cache) if (c.first == id) { o.setProperty ("zones", c.second); return; }
    }
    juce::Array<juce::var> list;
    juce::FlacAudioFormat flac;
    for (const auto& z : *i.zones)
    {
        auto* v = new juce::DynamicObject();
        v->setProperty ("n", z.name);
        v->setProperty ("r", z.root); v->setProperty ("kl", z.keyLo); v->setProperty ("kh", z.keyHi); v->setProperty ("vl", z.velLo); v->setProperty ("vh", z.velHi);
        if (z.loopEnd > z.loopStart) { v->setProperty ("ls", z.loopStart); v->setProperty ("le", z.loopEnd); }
        v->setProperty ("g", (double) z.gain);
        if (z.tuneCents != 0.0f) v->setProperty ("t", (double) z.tuneCents);
        v->setProperty ("sr", z.sampleRate);
        if (z.stereo) v->setProperty ("st", 1);
        const int nc = juce::jlimit (1, 2, z.sample.getNumChannels()), n = z.sample.getNumSamples();
        if (n > 0 && z.sample.getNumChannels() > 0)
        {
            juce::MemoryBlock mb;
            {
                auto os = std::make_unique<juce::MemoryOutputStream> (mb, false);
                std::unique_ptr<juce::AudioFormatWriter> w (flac.createWriterFor (os.get(), juce::jlimit (8000.0, 192000.0, std::round (z.sampleRate)), (unsigned) nc, 16, {}, 3));
                if (w != nullptr) { os.release(); w->writeFromAudioSampleBuffer (z.sample, 0, n); }
            }
            v->setProperty ("flac", mb.toBase64Encoding());
        }
        list.add (juce::var (v));
    }
    const juce::var all (list);
    {
        const juce::ScopedLock sl (cacheLock);
        if (cache.size() >= 96) cache.erase (cache.begin());
        cache.push_back ({ id, all });
    }
    o.setProperty ("zones", all);
}

// The zones a song carries (see addZones)
static std::shared_ptr<const std::vector<SampleZone>> zonesFromVar (const juce::var& v)
{
    const auto* a = v.getArray();
    if (a == nullptr || a->isEmpty()) return nullptr;
    auto zones = std::make_shared<std::vector<SampleZone>>();
    juce::FlacAudioFormat flac;
    for (const auto& e : *a)
    {
        if (zones->size() >= 256) break;
        SampleZone z;
        z.name = e["n"].toString();
        z.root = juce::jlimit (0, 127, (int) e["r"]);
        z.keyLo = juce::jlimit (0, 127, (int) e["kl"]); z.keyHi = juce::jlimit (0, 127, (int) e["kh"]);
        z.velLo = juce::jlimit (0, 127, (int) e["vl"]); z.velHi = juce::jlimit (0, 127, (int) e["vh"]);
        z.loopStart = juce::jmax (0, (int) e["ls"]); z.loopEnd = juce::jmax (0, (int) e["le"]);
        z.gain = juce::jlimit (0.0f, 64.0f, (float) (double) e["g"]);
        const double tc = (double) e["t"];
        z.tuneCents = std::isfinite (tc) ? (float) juce::jlimit (-9600.0, 9600.0, tc) : 0.0f;
        z.sampleRate = sampleRateFromVar (e["sr"]);
        z.stereo = (int) e["st"] != 0;
        juce::MemoryBlock mb;
        if (! mb.fromBase64Encoding (e["flac"].toString()) || mb.getSize() == 0) continue;
        std::unique_ptr<juce::AudioFormatReader> rd (flac.createReaderFor (new juce::MemoryInputStream (mb, false), true));
        if (rd == nullptr || rd->lengthInSamples <= 0 || rd->lengthInSamples > (juce::int64) 44100 * 600) continue;
        z.sample.setSize ((int) juce::jmin (rd->numChannels, 2u), (int) rd->lengthInSamples);
        rd->read (&z.sample, 0, z.sample.getNumSamples(), 0, true, true);
        zones->push_back (std::move (z));
    }
    if (zones->empty()) return nullptr;
    return zones;
}

juce::var Song::toVarForFile()
{
    juce::var v;
    std::vector<const Instrument*> audio, zoned;
    {
        const juce::ScopedLock sl (lock);
        v = toVar (false);
        for (auto& i : instruments) { audio.push_back (embedsPcm (i) ? &i : nullptr); zoned.push_back (embedsZones (i) ? &i : nullptr); }
    }
    if (auto* ins = v["instruments"].getArray())
        for (int k = 0; k < juce::jmin (ins->size(), (int) audio.size()); ++k)
            if (auto* o = (*ins)[k].getDynamicObject())   // (the array keeps the object alive)
            {
                if (audio[(size_t) k] != nullptr) addPcm (*o, *audio[(size_t) k]);
                if (zoned[(size_t) k] != nullptr) addZones (*o, *zoned[(size_t) k]);
            }
    if (const auto ca = clipAudioToVar(); ca.size() > 0) v.getDynamicObject()->setProperty ("clipAudio", ca);   // (the clips share their sounds: nothing here changes while it is encoded)
    return v;
}

juce::int64 Song::fingerprint()
{
    juce::var v;
    std::vector<const Instrument*> audio;
    {
        const juce::ScopedLock sl (lock);
        v = toVar (false);
        for (auto& i : instruments) audio.push_back (embedsPcm (i) ? &i : nullptr);
    }
    juce::uint64 h = (juce::uint64) juce::JSON::toString (v, true).hashCode64();
    for (size_t k = 0; k < audio.size(); ++k)
    {
        if (audio[k] == nullptr) continue;
        const auto& b = audio[k]->sample;
        h = (h ^ (juce::uint64) (k + 1)) * 1099511628211ull;
        h = (h ^ (juce::uint64) b.getNumChannels()) * 1099511628211ull;
        h = (h ^ (juce::uint64) b.getNumSamples()) * 1099511628211ull;
        h = (h ^ (juce::uint64) juce::roundToInt (audio[k]->sampleRate)) * 1099511628211ull;
        for (int c = 0; c < b.getNumChannels(); ++c)   // (whole words at a time: a long sample takes milliseconds, not the time of turning it into text)
        {
            const auto* p = reinterpret_cast<const juce::uint32*> (b.getReadPointer (c));
            const int n = b.getNumSamples();
            juce::uint64 a = 0x9e3779b97f4a7c15ull ^ (juce::uint64) c, z = 0xc2b2ae3d27d4eb4full;
            int s = 0;
            for (; s + 1 < n; s += 2) { a = (a ^ p[s]) * 0x100000001b3ull; z = (z ^ p[s + 1]) * 0x100000001b3ull; }
            if (s < n) a = (a ^ p[s]) * 0x100000001b3ull;
            h = (h ^ a) * 1099511628211ull;
            h = (h ^ z) * 1099511628211ull;
        }
    }
    return (juce::int64) h;
}

juce::var Song::instrumentToVar (const Instrument& i, bool withPcm, bool embedFileSamples)
{
        auto* o = new juce::DynamicObject();
        o->setProperty ("name", i.name);
        o->setProperty ("type", (int) i.type);
        o->setProperty ("wave", (int) i.wave);
        o->setProperty ("a", i.attack);
        o->setProperty ("d", i.decay);
        o->setProperty ("s", i.sustain);
        o->setProperty ("r", i.release);
        if (i.envCurveA != 0.0f) o->setProperty ("ca", i.envCurveA);   // (only a bent slope is written: songs without one stay as they were)
        if (i.envCurveD != 0.0f) o->setProperty ("cd", i.envCurveD);
        if (i.envCurveR != 0.0f) o->setProperty ("cr", i.envCurveR);
        o->setProperty ("gain", i.gain);
        if (i.type == Instrument::Synth)
        {
            o->setProperty ("pw", i.pulseW); o->setProperty ("oct", i.octave);
            o->setProperty ("w2", (int) i.wave2); o->setProperty ("m2", i.mix2); o->setProperty ("s2", i.semi2); o->setProperty ("f2", i.fine2);
            o->setProperty ("sub", i.subLevel); o->setProperty ("noi", i.noiseLevel); o->setProperty ("drv", i.drive);
            o->setProperty ("uv", i.uniVoices); o->setProperty ("ud", i.uniDetune); o->setProperty ("us", i.uniSpread);
            o->setProperty ("ft", (int) i.filtType); o->setProperty ("fc", i.cutoff); o->setProperty ("fr", i.reso);
            o->setProperty ("fe", i.fltEnv); o->setProperty ("fd", i.fltDecay); o->setProperty ("fk", i.fltKey);
            o->setProperty ("lsh", i.lfoShape); o->setProperty ("lt", (int) i.lfoTarget); o->setProperty ("lr", i.lfoRate); o->setProperty ("ld", i.lfoDepth);
            o->setProperty ("pe", i.pitchEnv); o->setProperty ("pt", i.pitchTime);
            // the advanced engines: only what differs from a plain synth is written, so old songs stay byte-for-byte the same
            static const Instrument def;
            auto ai = [&] (const char* k, int v, int d) { if (v != d) o->setProperty (k, v); };
            auto af = [&] (const char* k, float v, float d) { if (v != d) o->setProperty (k, v); };
            ai ("eng", i.engine, def.engine); ai ("wtt", i.wtTable, def.wtTable); ai ("wtw", i.wtWarpMode, def.wtWarpMode);
            af ("wtp", i.wtPos, def.wtPos); af ("wte", i.wtEnv, def.wtEnv); af ("wtet", i.wtEnvTime, def.wtEnvTime); af ("wtwa", i.wtWarp, def.wtWarp);
            ai ("grs", i.grSource, def.grSource); ai ("grsh", i.grShape, def.grShape);
            af ("grp", i.grPos, def.grPos); af ("grz", i.grSize, def.grSize); af ("grd", i.grDensity, def.grDensity); af ("gry", i.grSpray, def.grSpray);
            af ("grpi", i.grPitch, def.grPitch); af ("grsp", i.grSpread, def.grSpread); af ("grsc", i.grScan, def.grScan); af ("grr", i.grReverse, def.grReverse);
            af ("grtu", i.grTune, def.grTune); af ("grk", i.grKey, def.grKey); ai ("grhm", i.grHarmMode, def.grHarmMode); af ("grh", i.grHarm, def.grHarm);
            af ("grzj", i.grSizeJit, def.grSizeJit); af ("grtj", i.grTimeJit, def.grTimeJit); af ("graj", i.grAmpJit, def.grAmpJit);
            ai ("grsm", i.grScanMode, def.grScanMode); af ("grrg", i.grRange, def.grRange); af ("grpe", i.grPosEnv, def.grPosEnv); af ("grpt", i.grPosEnvTime, def.grPosEnvTime);
            ai ("grsy", i.grSync, def.grSync);
            ai ("grly", i.grLayers, def.grLayers); af ("grdt", i.grDetune, def.grDetune); af ("grb", i.grBend, def.grBend); af ("grtn", i.grTone, def.grTone);
            af ("grtnj", i.grToneJit, def.grToneJit); af ("grw", i.grWander, def.grWander); af ("grwr", i.grWanderRate, def.grWanderRate);
            ai ("wtb", i.wtTableB, def.wtTableB); af ("wtpb", i.wtPosB, def.wtPosB); af ("wtmb", i.wtMixB, def.wtMixB); af ("wtsp", i.wtSpread, def.wtSpread);
            ai ("wtst", i.wtStep, def.wtStep); af ("wtf", i.wtFold, def.wtFold); af ("wtv", i.wtVel, def.wtVel); af ("wtk", i.wtKey, def.wtKey); af ("wtr", i.wtRand, def.wtRand);
            ai ("adn", i.adPartials, def.adPartials); ai ("adsp", i.adShape, def.adShape); af ("adb", i.adBright, def.adBright); af ("ado", i.adOddEven, def.adOddEven);
            af ("adst", i.adStretch, def.adStretch); af ("adf", i.adFat, def.adFat); af ("adp", i.adPeak, def.adPeak); af ("adpa", i.adPeakAmt, def.adPeakAmt);
            af ("add", i.adDamp, def.adDamp); af ("adsh", i.adShimmer, def.adShimmer); af ("adsr", i.adShimRate, def.adShimRate);
            af ("adbe", i.adBrightEnv, def.adBrightEnv); af ("adbt", i.adBrightTime, def.adBrightTime);
            ai ("wtw2", i.wtWarpMode2, def.wtWarpMode2); af ("wtwa2", i.wtWarp2, def.wtWarp2); af ("wtph", i.wtPhase, def.wtPhase); af ("wtpr", i.wtPhaseRand, def.wtPhaseRand); ai ("ust", i.uniStack, def.uniStack);
            af ("scw", i.uniScatter, def.uniScatter); af ("sca", i.uniScatterAt, def.uniScatterAt); af ("scg", i.uniGather, def.uniGather);
            if (i.wtUser != nullptr && i.wtUser->src.size() == (size_t) SynthTables::kFrames * SynthTables::kSize)   // the imported wavetable: 16-bit, base64
            {
                juce::MemoryBlock mb (i.wtUser->src.size() * 2);
                auto* d = static_cast<juce::int16*> (mb.getData());
                for (size_t k = 0; k < i.wtUser->src.size(); ++k) d[k] = (juce::int16) juce::roundToInt (juce::jlimit (-1.0f, 1.0f, i.wtUser->src[k]) * 32767.0f);
                o->setProperty ("wtun", i.wtUser->name); o->setProperty ("wtud", juce::Base64::toBase64 (mb.getData(), mb.getSize()));
            }
            ai ("adsb", i.adShapeB, def.adShapeB); af ("admo", i.adMorph, def.adMorph); af ("adme", i.adMorphEnv, def.adMorphEnv); ai ("adpm", i.adPeakMode, def.adPeakMode);
            af ("adkt", i.adKeyTrack, def.adKeyTrack); af ("advb", i.adVelBright, def.adVelBright); af ("adbl", i.adBloom, def.adBloom);
            af ("adw", i.adWidth, def.adWidth); af ("adps", i.adPanSpread, def.adPanSpread); ai ("adph", i.adPhase, def.adPhase);
            if (i.adShape == Instrument::kAdDrawn || i.adShapeB == Instrument::kAdDrawn) { juce::Array<juce::var> dv; for (float x : i.adDrawn.v) dv.add (x); o->setProperty ("addr", dv); }
            af ("fma", i.fmAmount, def.fmAmount); af ("fmr", i.fmRatio, def.fmRatio);
            ai ("l2s", i.lfo2Shape, def.lfo2Shape); ai ("l2t", i.lfo2Target, def.lfo2Target); af ("l2r", i.lfo2Rate, def.lfo2Rate); af ("l2d", i.lfo2Depth, def.lfo2Depth);
            af ("gld", i.glide, def.glide); af ("dft", i.drift, def.drift); af ("crb", i.crush, def.crush); af ("crr", i.crushRate, def.crushRate);
            ai ("o2m", i.osc2Mode, def.osc2Mode); ai ("s1", i.semi1, def.semi1); af ("f1", i.fine1, def.fine1); ai ("sbw", i.subWave, def.subWave); ai ("sbo", i.subOct, def.subOct);
            ai ("nco", i.noiseColor, def.noiseColor); ai ("dvm", i.driveMode, def.driveMode); ai ("fsl", i.fltSlope, def.fltSlope); af ("fdr", i.fltDrive, def.fltDrive);
            af ("fvl", i.fltVel, def.fltVel); af ("fmo", i.fltMorph, def.fltMorph); af ("avl", i.ampVel, def.ampVel); af ("ekey", i.envKey, def.envKey);
            af ("lfd", i.lfoFade, def.lfoFade); af ("wid", i.width, def.width); af ("tlt", i.tilt, def.tilt); af ("dtr", i.detuneRand, def.detuneRand);
            af ("fme", i.fmEnv, def.fmEnv); af ("fmf", i.fmFeedback, def.fmFeedback);
            af ("fbd", i.fatBody, def.fatBody); af ("fwm", i.fatWarm, def.fatWarm);
            af ("vwx", i.vwX, def.vwX); af ("vwy", i.vwY, def.vwY); af ("vwr", i.vwRound, def.vwRound);   // the vowel engine (0.3.247)
            af ("vwxb", i.vwXB, def.vwXB); af ("vwyb", i.vwYB, def.vwYB); af ("vwrb", i.vwRoundB, def.vwRoundB); af ("vwm", i.vwMorph, def.vwMorph);
            ai ("vwmo", i.vwMotion, def.vwMotion); af ("vwra", i.vwRate, def.vwRate); af ("vwsh", i.vwShift, def.vwShift); af ("vwre", i.vwReso, def.vwReso);
            af ("vwbr", i.vwBreath, def.vwBreath); af ("vwte", i.vwTension, def.vwTension); ai ("vwso", i.vwSource, def.vwSource);
            af ("vwli", i.vwLip, def.vwLip); af ("vwja", i.vwJaw, def.vwJaw); af ("vwti", i.vwTip, def.vwTip); af ("vwts", i.vwTeeth, def.vwTeeth);   // the mouth (0.3.254)
            af ("vwpa", i.vwPalate, def.vwPalate); af ("vwna", i.vwNasal, def.vwNasal); af ("vwtr", i.vwThroat, def.vwThroat);
            af ("vwvi", i.vwVib, def.vwVib); af ("vwvr", i.vwVibRate, def.vwVibRate);
            if (i.engine == 8)   // the drum synth (0.3.271): its twelve pads (each only with what differs from a plain pad) and how the notes pick them
            {
                juce::Array<juce::var> dk;
                for (const auto& pd : i.dPads) dk.add (drum::toVar (pd));
                o->setProperty ("dk", dk);
                ai ("dkm", i.dkMode, def.dkMode); ai ("dkp", i.dkPad, def.dkPad);
            }
            for (int k = 0; k < Instrument::kLayers; ++k)   // the layers (0.3.124), again only when they differ
            {
                const juce::String ks (k);
                ai (("lym" + ks).toRawUTF8(), i.lyMode[k], def.lyMode[k]); af (("lyl" + ks).toRawUTF8(), i.lyLevel[k], def.lyLevel[k]);
                af (("lyp" + ks).toRawUTF8(), i.lyPan[k], def.lyPan[k]); af (("lyt" + ks).toRawUTF8(), i.lyTune[k], def.lyTune[k]);
                af (("lys" + ks).toRawUTF8(), i.lySend[k], def.lySend[k]);   // (0.3.128: the effect send of the layer)
            }
            if (i.engine == 5)   // Layers 3 (0.3.192): the sound of every used slot; a layered instrument without "lyv" or with 2 is an older one (see convertOldLayers / convertTabLayers)
            {
                o->setProperty ("lyv", 3);
                juce::Array<juce::var> la;
                for (int k = 0; k < Instrument::kLayers; ++k)
                    if (i.lySnd[(size_t) k] != nullptr)
                    {
                        auto* lo = new juce::DynamicObject();
                        lo->setProperty ("k", k); lo->setProperty ("d", instrumentToVar (*i.lySnd[(size_t) k], false));
                        la.add (juce::var (lo));
                    }
                o->setProperty ("lysnd", la);
            }
            ai ("lyxr", i.lyExtraRoute, def.lyExtraRoute); ai ("lysl", i.lySmpLoop, def.lySmpLoop);
            ai ("f2t", i.f2Type, def.f2Type); ai ("f2md", i.f2Mode, def.f2Mode); af ("f2c", i.f2Cut, def.f2Cut); af ("f2r", i.f2Reso, def.f2Reso); af ("f2e", i.f2Env, def.f2Env); af ("f2k", i.f2Key, def.f2Key);
            for (int k = 0; k < Instrument::kMods; ++k)   // the modulation matrix (0.3.125): only the rows that are not empty
            {
                const juce::String ks (k);
                ai (("mms" + ks).toRawUTF8(), i.mmSrc[k], def.mmSrc[k]); ai (("mmd" + ks).toRawUTF8(), i.mmDst[k], def.mmDst[k]);
                af (("mma" + ks).toRawUTF8(), i.mmAmt[k], def.mmAmt[k]); ai (("mmv" + ks).toRawUTF8(), i.mmVia[k], def.mmVia[k]);
            }
            for (int k = 0; k < Instrument::kMEnv; ++k)   // the free envelopes
            {
                const juce::String ks (k);
                af (("mea" + ks).toRawUTF8(), i.meA[k], def.meA[k]); af (("med" + ks).toRawUTF8(), i.meD[k], def.meD[k]);
                af (("mes" + ks).toRawUTF8(), i.meS[k], def.meS[k]); af (("mer" + ks).toRawUTF8(), i.meR[k], def.meR[k]);
            }
            for (int k = 0; k < Instrument::kMLfo; ++k)   // the free LFOs (the curve only when the shape is Drawn)
            {
                const juce::String ks (k);
                ai (("mls" + ks).toRawUTF8(), i.mlShape[k], def.mlShape[k]); ai (("mly" + ks).toRawUTF8(), i.mlSync[k], def.mlSync[k]); ai (("mlm" + ks).toRawUTF8(), i.mlMode[k], def.mlMode[k]);
                af (("mlr" + ks).toRawUTF8(), i.mlRate[k], def.mlRate[k]); af (("mlp" + ks).toRawUTF8(), i.mlPhase[k], def.mlPhase[k]); af (("mlf" + ks).toRawUTF8(), i.mlFade[k], def.mlFade[k]);
                if (i.mlShape[k] == modsys::ShDrawn) { juce::Array<juce::var> cv; for (float x : i.mlCurve[(size_t) k]) cv.add (x); o->setProperty (("mlc" + ks).toRawUTF8(), cv); }
            }
            for (int k = 0; k < Instrument::kMacros; ++k) af (("mac" + juce::String (k)).toRawUTF8(), i.macro[k], def.macro[k]);
            for (int k = 0; k < Instrument::kSynFx; ++k)   // the effects of the synth (0.3.126): a slot that is not empty
            {
                const juce::String ks (k);
                ai (("fxt" + ks).toRawUTF8(), i.fxType[k], def.fxType[k]); ai (("fxb" + ks).toRawUTF8(), i.fxBypass[k], def.fxBypass[k]);
                if (i.fxType[k] != 0) { juce::Array<juce::var> pv; for (int n = 0; n < juce::jmax (kFxMidParams, effectDef (i.fxType[k]).numParams); ++n) pv.add (i.fxP[k][n]); o->setProperty (("fxp" + ks).toRawUTF8(), pv);
                    if (effectDef (i.fxType[k]).numParams != oldParamCount (i.fxType[k])) o->setProperty (("fxn" + ks).toRawUTF8(), effectDef (i.fxType[k]).numParams); }
            }
            ai ("ovs", i.overs, def.overs); ai ("pmd", i.playMode, def.playMode); ai ("pvc", i.playVoices, def.playVoices); ai ("pgm", i.glideMode, def.glideMode); af ("pbr", i.bendRange, def.bendRange); ai ("mpo", i.mpeOff, def.mpeOff);
            af ("fmba", i.fmB2A, def.fmB2A); af ("fmab", i.fmA2B, def.fmA2B);
            {   // the sounds of the other engine tabs (0.3.127): only the tabs that were left; a snapshot holds no stash of its own
                juce::Array<juce::var> st;
                for (int e = 0; e < (int) i.engStash.size(); ++e)
                    if (i.engStash[(size_t) e] != nullptr)
                    {
                        auto* so = new juce::DynamicObject();
                        so->setProperty ("e", e); so->setProperty ("d", instrumentToVar (*i.engStash[(size_t) e], false));
                        st.add (juce::var (so));
                    }
                if (! st.isEmpty()) o->setProperty ("stash", st);
            }
            for (const auto& k : vaKeys())   // the analog engine's own controls (0.3.72), again only when they differ
                if (k.ser != nullptr && k.get (i) != k.get (def)) o->setProperty (k.ser, k.isInt ? juce::var ((int) std::lround (k.get (i))) : juce::var (k.get (i)));
        }
        o->setProperty ("root", i.rootNote);
        o->setProperty ("source", i.source);
        if (i.sampleEdited && i.source.isNotEmpty()) o->setProperty ("edited", 1);
        if (i.owner.isNotEmpty()) o->setProperty ("owner", i.owner);
        if (i.frozen)
        {
            o->setProperty ("frozen", 1);
            juce::Array<juce::var> fm;
            for (const auto& m : i.freezeMap) { fm.add (m.pat); fm.add (m.row); fm.add (m.col); fm.add (m.note); fm.add (m.inst); fm.add (m.slice); }
            o->setProperty ("fmap", fm);
        }
        if (i.sampleBpm > 0.0f) { o->setProperty ("sbpm", (double) i.sampleBpm); if (i.bpmSync) o->setProperty ("bsync", 1); if (i.syncMode != 0) o->setProperty ("smode", i.syncMode); }
        if (i.keepLength) { o->setProperty ("kl", 1); o->setProperty ("gm", (double) i.grainMs); }
        if (i.type == Instrument::Sampler)   // the Envelope screen (0.3.216): only what differs from the default
        {
            if (i.smpStart > 0) o->setProperty ("sst", i.smpStart);
            if (i.smpVelStart > 0.0f) o->setProperty ("svs", (double) i.smpVelStart);
            if (i.smpFine != 0.0f) o->setProperty ("sfn", (double) i.smpFine);
            if (i.smpVelVol != 1.0f) o->setProperty ("svv", (double) i.smpVelVol);
            if (i.smpMono != 0) o->setProperty ("smo", 1);
            if (i.chokeGroup != 0) o->setProperty ("chk", i.chokeGroup);
            if (i.smpPanOn != 0) o->setProperty ("span", (double) i.smpPan);
            if (i.smpVibDepth > 0.0f) { o->setProperty ("svd", (double) i.smpVibDepth); o->setProperty ("svr", (double) i.smpVibRate); if (i.smpVibRise > 0.0f) o->setProperty ("svi", (double) i.smpVibRise); }
            if (i.sliceRunOn != 0) o->setProperty ("sro", 1);
            if (i.sliceFade > 0.0f) o->setProperty ("sfd", i.sliceFade);
        }
        if (i.loopEnd > i.loopStart)
        {
            o->setProperty ("ls", i.loopStart); o->setProperty ("le", i.loopEnd);
            if (i.loopMode != 0) o->setProperty ("lm", i.loopMode);
            if (i.loopXfade > 0.0f) o->setProperty ("lxf", (double) i.loopXfade);
            if (i.loopInRel) o->setProperty ("lrel", 1);
        }
        if (i.zones && ! i.zones->empty() && i.zonesSource.isNotEmpty()) { o->setProperty ("zsrc", i.zonesSource); if (i.zonesPreset != 0) o->setProperty ("zpre", i.zonesPreset); }   // a multisample is loaded from its file
        if (! i.slices.empty()) { juce::Array<juce::var> sa; for (int x : i.slices) sa.add (x); o->setProperty ("slices", sa); }
        if (withPcm && embedsPcm (i, embedFileSamples)) addPcm (*o, i);
        if (embedsZones (i)) { o->setProperty ("zid", juce::String (zonesId (*i.zones))); if (withPcm) addZones (*o, i); }
        if (i.type == Instrument::Hardware)
        {
            static const Instrument hd;
            if (i.hwPort.isNotEmpty()) o->setProperty ("hwp", i.hwPort);
            auto hi = [&] (const char* k, int v, int d) { if (v != d) o->setProperty (k, v); };
            auto hf = [&] (const char* k, float v, float d) { if (v != d) o->setProperty (k, v); };
            hi ("hwc", i.hwChan, hd.hwChan); hi ("hwcm", i.hwChanMode, hd.hwChanMode); hi ("hwb", i.hwBank, hd.hwBank); hi ("hwpg", i.hwProgram, hd.hwProgram);
            hi ("hwtr", i.hwTranspose, hd.hwTranspose); hi ("hwvm", i.hwVelMode, hd.hwVelMode); hi ("hwvf", i.hwVelFixed, hd.hwVelFixed); hf ("hwvs", i.hwVelScale, hd.hwVelScale);
            hf ("hwt", i.hwTime, hd.hwTime); hf ("hwhv", i.hwHumanVel, hd.hwHumanVel); hf ("hwht", i.hwHumanTime, hd.hwHumanTime);
            hi ("hwg", i.hwGateRows, hd.hwGateRows); hi ("hwck", i.hwClock ? 1 : 0, 0);
            hi ("hwia", i.hwIn ? 1 : 0, 0); hi ("hwim", i.hwInMono ? 1 : 0, 0); hf ("hwig", i.hwInGain, hd.hwInGain);
            if (! i.hwRoutes.empty())
            {
                juce::Array<juce::var> ra;
                for (const auto& r : i.hwRoutes)
                {
                    juce::Array<juce::var> a;
                    a.add (r.enabled ? 1 : 0); a.add (r.target); a.add (r.cc); a.add (r.src); a.add (r.srcIdx); a.add (r.shape); a.add (r.rate); a.add (r.beats);
                    a.add (r.envTime); a.add (r.centre); a.add (r.depth); a.add (r.lo); a.add (r.hi); a.add (r.smooth); a.add (r.retrig ? 1 : 0);
                    ra.add (juce::var (a));
                }
                o->setProperty ("hwr", ra);
            }
        }
        if (i.plugin.isSet()) o->setProperty ("plugin", pluginToVar (i.plugin));
        if (i.outTrack != kOutAuto) o->setProperty ("outTrack", i.outTrack);
        if (i.multiOut) o->setProperty ("mout", 1);
        return juce::var (o);
}

juce::var Song::patternToVar (const Pattern& p)
{
        auto* o = new juce::DynamicObject();
        o->setProperty ("rows", p.numRows);
        o->setProperty ("name", p.name);
        if (p.section.isNotEmpty()) o->setProperty ("section", p.section);
        if (p.sectionColour >= 0) o->setProperty ("sectionColour", p.sectionColour);
        if (p.colour >= 0) o->setProperty ("colour", p.colour);
        if (p.off.any())
        {
            juce::Array<juce::var> oa;
            for (int t = 0; t < kMaxTracks; ++t) if (p.off[(size_t) t]) oa.add (t);
            o->setProperty ("off", oa);
        }
        o->setProperty ("fxset", 2);   // 2 = the FastTracker command letters (0.3.116); a pattern without it has the older letters (see fxc::migrateLegacyCell)
        juce::Array<juce::var> cells;
        for (int r = 0; r < p.numRows; ++r)
            for (int t = 0; t < kMaxTracks; ++t)
            {
                const auto& c = p.at (r, t);
                if (c.isEmpty()) continue;
                juce::Array<juce::var> a;
                a.add (r); a.add (t); a.add (c.note); a.add (c.inst); a.add (c.vol); a.add ((int) c.fx); a.add (c.fxVal);
                if (c.prob != 100 || c.cond != 0) { a.add (c.prob); a.add (c.cond); }
                cells.add (juce::var (a));
            }
        o->setProperty ("cells", cells);
        juce::Array<juce::var> lanes;
        for (auto& ln : p.lanes)
        {
            auto* lo = new juce::DynamicObject();
            lo->setProperty ("track", ln.track);
            lo->setProperty ("param", ln.param);
            juce::Array<juce::var> pts;
            for (auto& pt : ln.points) { juce::Array<juce::var> a; a.add (pt.row); a.add (pt.value); if (pt.curve != 0.0f) a.add (pt.curve); pts.add (juce::var (a)); }
            lo->setProperty ("points", pts);
            lanes.add (juce::var (lo));
        }
        o->setProperty ("lanes", lanes);
        if (! p.chords.empty())
        {
            juce::Array<juce::var> ch;
            for (auto& m : p.chords) { juce::Array<juce::var> a; a.add (m.row); a.add (m.root); a.add (m.type); a.add (m.bass); ch.add (juce::var (a)); }
            o->setProperty ("chords", ch);
        }
        if (! p.clips.empty())
        {
            juce::Array<juce::var> ca;
            for (auto& k : p.clips)
            {
                if (k.src == nullptr) continue;
                auto* co = new juce::DynamicObject();
                co->setProperty ("t", k.track); co->setProperty ("r", k.row); co->setProperty ("id", k.src->id);
                co->setProperty ("from", k.from); co->setProperty ("len", k.length); co->setProperty ("g", k.gain); co->setProperty ("fi", k.fadeIn); co->setProperty ("fo", k.fadeOut);
                if (k.mute) co->setProperty ("m", 1);
                if (k.bpm > 0.0f) { co->setProperty ("bpm", k.bpm); if (k.mode != 0) co->setProperty ("how", k.mode); }
                if (k.cross) co->setProperty ("x", 1);
                if (k.takes != nullptr && k.takes->size() > 1)
                {
                    juce::Array<juce::var> ta;
                    for (const auto& t : *k.takes) if (t.src != nullptr) ta.add (juce::Array<juce::var> { t.src->id, t.lead });
                    co->setProperty ("takes", ta); co->setProperty ("take", k.take);
                }
                ca.add (juce::var (co));
            }
            o->setProperty ("clips", ca);
        }
        return juce::var (o);
}

// The sounds of the clips, each once. Encoding takes a moment: what a sound became is kept with it (only here, on the thread that saves).
juce::var Song::clipAudioToVar() const
{
    juce::Array<juce::var> list;
    std::vector<juce::int64> done;
    static juce::CriticalSection once;
    const juce::ScopedLock sl (once);
    for (const auto& p : patterns)
        for (const auto& k : p.clips)
        {
            k.eachSound ([&] (const std::shared_ptr<const ClipAudio>& s)
            {
                if (std::find (done.begin(), done.end(), s->id) != done.end()) return;
                done.push_back (s->id);
                list.add (clipSoundToVar (*s));
            });
        }
    return juce::var (list);
}
juce::var Song::clipSoundToVar (const ClipAudio& src)
{
    static juce::CriticalSection once;
    const juce::ScopedLock sl (once);
    auto& a = const_cast<ClipAudio&> (src);
    float scale = 1.0f;
    if (a.flac.isEmpty()) { a.flac = toFlac (a.audio, a.rate, 24, scale); if (scale > 1.0f) a.flac = juce::String (scale, 8) + "|" + a.flac; }
    auto* o = new juce::DynamicObject();
    o->setProperty ("id", a.id); o->setProperty ("n", a.name); o->setProperty ("sr", a.rate); o->setProperty ("flac", a.flac);
    return juce::var (o);
}
std::vector<std::shared_ptr<const ClipAudio>> Song::clipAudioFromVar (const juce::var& list, double maxSeconds)
{
    std::vector<std::shared_ptr<const ClipAudio>> sounds;
    if (auto* ca = list.getArray())
        for (auto& o : *ca)
        {
            if (sounds.size() >= 1024) break;
            const auto id = (juce::int64) o["id"];
            if (id == 0) continue;
            if (auto known = findClip (id)) { sounds.push_back (known); continue; }
            auto f = o["flac"].toString();
            double g = 1.0;
            if (const int bar = f.substring (0, 24).indexOfChar ('|'); bar > 0) { g = f.substring (0, bar).getDoubleValue(); f = f.substring (bar + 1); }
            juce::AudioBuffer<float> b;
            if (! fromFlac (f, b, maxSeconds)) continue;
            if (std::isfinite (g) && g > 1.0 && g < 10000.0) b.applyGain ((float) g);
            if (auto a = ClipAudio::make (o["n"].toString(), std::move (b), (double) o["sr"])) { if (a->id != id) { const_cast<ClipAudio&> (*a).id = id; rememberClip (id, a); } sounds.push_back (a); }   // (rounding to 24 bits may give another number: the one of the file counts)
        }
    return sounds;
}
juce::var Song::toVar (bool withPcm) const
{
    juce::var meta = metaToVar();
    auto* root = meta.getDynamicObject();
    juce::Array<juce::var> ins, pats;
    for (auto& i : instruments) ins.add (instrumentToVar (i, withPcm));
    for (auto& p : patterns) pats.add (patternToVar (p));
    root->setProperty ("instruments", ins);
    root->setProperty ("patterns", pats);
    if (withPcm) if (const auto ca = clipAudioToVar(); ca.size() > 0) root->setProperty ("clipAudio", ca);
    if (! midiMap.empty())
    {
        juce::Array<juce::var> mm;
        for (const auto& b : midiMap) mm.add (juce::Array<juce::var> { b.chan, b.num, b.note ? 1 : 0, b.track, b.param });
        root->setProperty ("midiMap", mm);
    }
    return meta;
}

// Layers 1 (0.3.124 - 0.3.127) kept a Layers instrument as one flat sound: the wavetable, grain, additive and oscillator layers shared the filters, the envelope and the amp. In the new
// model (0.3.128) every layer is a complete sound of its own engine tab, so the flat sound becomes up to four of those: a copy of the flat sound made into that engine, with the filter
// the layer was sent to (filter 2 and "no filter" are carried over), and oscillator 2 / sub / noise (which the flat sound added once) kept on the first layer only. The sample layer has no
// counterpart (the analog VA layer took its place) and is switched off. The result can sound a little different from what the song had; the layers' levels, balance and tuning stay.
static void convertOldLayers (Instrument& host)
{
    std::shared_ptr<const Instrument> flatSnap;   // (the Layers sound of an instrument whose live tab is another one is kept in its stash)
    const Instrument* flat = nullptr;
    if (host.engine == 5 && host.lyVer < 2) flat = &host;
    else if (host.engStash[5] != nullptr && host.engStash[5]->lyVer < 2) { flatSnap = host.engStash[5]; flat = flatSnap.get(); }
    if (flat == nullptr) return;

    Instrument base = *flat;
    base.type = Instrument::Synth; base.engStash = {}; base.lyVer = 2;
    base.sample.setSize (0, 0);   // (a layer has no sample of its own: the instrument's stays with the instrument)
    const Instrument defLy;
    for (int k = 0; k < Instrument::kLayers; ++k) { base.lyMode[k] = defLy.lyMode[k]; base.lyLevel[k] = defLy.lyLevel[k]; base.lyPan[k] = defLy.lyPan[k]; base.lyTune[k] = defLy.lyTune[k]; base.lySend[k] = defLy.lySend[k]; }
    bool first = true;
    for (int k = 0; k < 4; ++k)   // wavetable, granular, additive, oscillator (the sample layer, 4, is not carried over)
    {
        if (flat->lyMode[k] == 0) continue;
        const int e = Instrument::layerEngine (k);
        const bool live = host.engine == e;   // (the sound of the tab that is showing is the instrument itself: it keeps its sound)
        if (! live)
        {
            auto snap = std::make_shared<Instrument> (base);
            snap->engine = e;
            if (flat->lyMode[k] == 4) snap->filtType = Instrument::FilterOff;
            else if (flat->lyMode[k] == 2)   // filter 2 only: it becomes the filter of the layer
            {
                snap->filtType = (Instrument::FilterType) juce::jlimit (0, 4, flat->f2Type);
                snap->cutoff = flat->f2Cut; snap->reso = flat->f2Reso;
            }
            if (! first) { snap->mix2 = 0.0f; snap->subLevel = 0.0f; snap->noiseLevel = 0.0f; }
            host.engStash[(size_t) e] = snap;
        }
        first = false;
    }
    const float masterGain = Instrument().gain;   // (the layers carry the gain of the flat sound; the instrument's own gain is the master of the mix and stays neutral)
    if (flat == &host) { host.lyVer = 2; host.lyMode[4] = 0; host.gain = masterGain; }
    else { auto c = std::make_shared<Instrument> (*flatSnap); c->lyVer = 2; c->lyMode[4] = 0; c->gain = masterGain; host.engStash[5] = c; }
}

// Up to 0.3.191 layer k of a layered instrument played the remembered sound of one engine tab (layerEngine (k); a tab that was never visited: its default sound). Those
// sounds become the slots: every layer that was on, and every one that was off but whose tab holds a sound (so nothing is lost; it stays switched off).
static void convertTabLayers (Instrument& host)
{
    if (host.engine != 5 || host.lyVer >= 3) return;
    bool any = false;
    for (int k = 0; k < Instrument::kLayers; ++k)
    {
        const int e = Instrument::layerEngine (k);
        const auto kept = host.engStash[(size_t) e];
        const bool on = host.lyMode[k] != 0;
        if (! on && kept == nullptr) { host.lySnd[(size_t) k] = nullptr; continue; }
        host.lySnd[(size_t) k] = kept != nullptr ? kept : std::make_shared<const Instrument> (layerDefaultSound (e));
        host.lyMode[k] = on ? 1 : 0;
        any = true;
    }
    if (! any) host.lySnd[0] = std::make_shared<const Instrument> (layerDefaultSound (1));   // (every layer was off: it stays silent)
    host.engStash = {}; host.lyVer = 3;
}

Instrument Song::instrumentFromVar (const juce::var& o, bool convertLayers)
{
            Instrument in;
            in.name = o["name"].toString();
            in.type = (Instrument::Type) (int) o["type"];
            in.wave = (Instrument::Wave) (int) o["wave"];
            in.attack = (float) (double) o["a"];
            in.decay = (float) (double) o["d"];
            in.sustain = (float) (double) o["s"];
            in.release = (float) (double) o["r"];
            in.envCurveA = o.hasProperty ("ca") ? juce::jlimit (-1.0f, 1.0f, (float) (double) o["ca"]) : 0.0f;
            in.envCurveD = o.hasProperty ("cd") ? juce::jlimit (-1.0f, 1.0f, (float) (double) o["cd"]) : 0.0f;
            in.envCurveR = o.hasProperty ("cr") ? juce::jlimit (-1.0f, 1.0f, (float) (double) o["cr"]) : 0.0f;
            in.gain = (float) (double) o["gain"];
            in.rootNote = juce::jlimit (0, 127, (int) o["root"]);
            if (o.hasProperty ("ft"))
            {
                auto f = [&] (const char* k, float& dst) { if (o.hasProperty (k)) dst = (float) (double) o[k]; };
                f ("pw", in.pulseW); f ("m2", in.mix2); f ("s2", in.semi2); f ("f2", in.fine2); f ("sub", in.subLevel); f ("noi", in.noiseLevel);
                f ("drv", in.drive); f ("ud", in.uniDetune); f ("us", in.uniSpread); f ("fc", in.cutoff); f ("fr", in.reso); f ("fe", in.fltEnv);
                f ("fd", in.fltDecay); f ("fk", in.fltKey); f ("lr", in.lfoRate); f ("ld", in.lfoDepth); f ("pe", in.pitchEnv); f ("pt", in.pitchTime);
                in.octave = (int) o["oct"]; in.wave2 = (Instrument::Wave) (int) o["w2"]; in.uniVoices = juce::jlimit (1, 16, (int) o["uv"]);
                in.filtType = (Instrument::FilterType) (int) o["ft"]; in.lfoShape = (int) o["lsh"]; in.lfoTarget = (Instrument::LfoTarget) juce::jlimit (0, (int) Instrument::LfoMixB, (int) o["lt"]);
                auto n = [&] (const char* k, int& dst, int lo, int hi) { if (o.hasProperty (k)) dst = juce::jlimit (lo, hi, (int) o[k]); };
                if (o.hasProperty ("eng")) { const int e = (int) o["eng"]; in.engine = e == 6 ? 0 : e == 7 || e == 8 ? e : juce::jlimit (0, 5, e); }   // (7: the vowel engine, 0.3.247)   // (6: the physical engine of 0.3.176-0.3.179, removed in 0.3.180: such an instrument plays the Classic engine)
                n ("wtt", in.wtTable, 0, 63); n ("wtw", in.wtWarpMode, 0, 13); n ("grs", in.grSource, 0, 63); n ("grsh", in.grShape, 0, 4);
                n ("l2s", in.lfo2Shape, 0, 6); n ("l2t", in.lfo2Target, 0, 10);
                f ("wtp", in.wtPos); f ("wte", in.wtEnv); f ("wtet", in.wtEnvTime); f ("wtwa", in.wtWarp);
                f ("grp", in.grPos); f ("grz", in.grSize); f ("grd", in.grDensity); f ("gry", in.grSpray); f ("grpi", in.grPitch); f ("grsp", in.grSpread);
                f ("grsc", in.grScan); f ("grr", in.grReverse); f ("fma", in.fmAmount); f ("fmr", in.fmRatio); f ("l2r", in.lfo2Rate); f ("l2d", in.lfo2Depth);
                f ("grtu", in.grTune); f ("grk", in.grKey); f ("grh", in.grHarm); f ("grzj", in.grSizeJit); f ("grtj", in.grTimeJit); f ("graj", in.grAmpJit);
                f ("grrg", in.grRange); f ("grpe", in.grPosEnv); f ("grpt", in.grPosEnvTime);
                n ("grhm", in.grHarmMode, 0, 4); n ("grsm", in.grScanMode, 0, 2); n ("grsy", in.grSync, 0, 5);
                n ("grly", in.grLayers, 1, 4); f ("grdt", in.grDetune); f ("grb", in.grBend); f ("grtn", in.grTone); f ("grtnj", in.grToneJit); f ("grw", in.grWander); f ("grwr", in.grWanderRate);
                n ("wtb", in.wtTableB, 0, 63); n ("wtst", in.wtStep, 0, 1); n ("adn", in.adPartials, 1, Instrument::kAdMax); n ("adsp", in.adShape, 0, Instrument::kAdShapes - 1);
                f ("wtpb", in.wtPosB); f ("wtmb", in.wtMixB); f ("wtsp", in.wtSpread); f ("wtf", in.wtFold); f ("wtv", in.wtVel); f ("wtk", in.wtKey); f ("wtr", in.wtRand);
                f ("adb", in.adBright); f ("ado", in.adOddEven); f ("adst", in.adStretch); f ("adf", in.adFat); f ("adp", in.adPeak); f ("adpa", in.adPeakAmt);
                f ("add", in.adDamp); f ("adsh", in.adShimmer); f ("adsr", in.adShimRate); f ("adbe", in.adBrightEnv); f ("adbt", in.adBrightTime);
                n ("wtw2", in.wtWarpMode2, 0, 13); n ("ust", in.uniStack, 0, 4); f ("scw", in.uniScatter); f ("sca", in.uniScatterAt); f ("scg", in.uniGather); f ("wtwa2", in.wtWarp2); f ("wtph", in.wtPhase); f ("wtpr", in.wtPhaseRand);
                if (o.hasProperty ("wtud"))
                {
                    juce::MemoryOutputStream ms;
                    if (juce::Base64::convertFromBase64 (ms, o["wtud"].toString()) && ms.getDataSize() >= (size_t) SynthTables::kFrames * SynthTables::kSize * 2)
                    {
                        std::vector<float> src ((size_t) SynthTables::kFrames * SynthTables::kSize);
                        const auto* d = static_cast<const juce::int16*> (ms.getData());
                        for (size_t k = 0; k < src.size(); ++k) src[k] = (float) d[k] / 32767.0f;
                        in.wtUser = SynthTables::buildUser (o["wtun"].toString(), std::move (src));
                    }
                }
                n ("adsb", in.adShapeB, 0, Instrument::kAdShapes - 1); n ("adpm", in.adPeakMode, 0, 1); n ("adph", in.adPhase, 0, 2);
                f ("admo", in.adMorph); f ("adme", in.adMorphEnv); f ("adkt", in.adKeyTrack); f ("advb", in.adVelBright); f ("adbl", in.adBloom); f ("adw", in.adWidth); f ("adps", in.adPanSpread);
                if (auto* dv = o["addr"].getArray()) for (int k = 0; k < juce::jmin ((int) Instrument::kAdMax, dv->size()); ++k) in.adDrawn.v[k] = juce::jlimit (0.0f, 1.0f, (float) (double) (*dv)[k]);
                f ("gld", in.glide); f ("dft", in.drift); f ("crb", in.crush); f ("crr", in.crushRate);
                n ("o2m", in.osc2Mode, 0, 2); n ("s1", in.semi1, -24, 24); n ("sbw", in.subWave, 0, 3); n ("sbo", in.subOct, 1, 2); n ("nco", in.noiseColor, 0, 3);
                n ("dvm", in.driveMode, 0, 3); n ("fsl", in.fltSlope, 0, 1);
                f ("f1", in.fine1); f ("fdr", in.fltDrive); f ("fvl", in.fltVel); f ("fmo", in.fltMorph); f ("avl", in.ampVel); f ("ekey", in.envKey);
                f ("lfd", in.lfoFade); f ("wid", in.width); f ("tlt", in.tilt); f ("dtr", in.detuneRand); f ("fme", in.fmEnv); f ("fmf", in.fmFeedback);
                f ("fbd", in.fatBody); f ("fwm", in.fatWarm);
                {   // the vowel engine (0.3.247), every value back inside its range
                    f ("vwx", in.vwX); f ("vwy", in.vwY); f ("vwr", in.vwRound); f ("vwxb", in.vwXB); f ("vwyb", in.vwYB); f ("vwrb", in.vwRoundB); f ("vwm", in.vwMorph);
                    n ("vwmo", in.vwMotion, 0, 3); f ("vwra", in.vwRate); f ("vwsh", in.vwShift); f ("vwre", in.vwReso); f ("vwbr", in.vwBreath); f ("vwte", in.vwTension);
                    n ("vwso", in.vwSource, 0, 3); f ("vwvi", in.vwVib); f ("vwvr", in.vwVibRate);
                    if (auto* dk = o["dk"].getArray())   // the drum synth (0.3.271)
                        for (int k = 0; k < juce::jmin ((int) in.dPads.size(), dk->size()); ++k) in.dPads[(size_t) k] = drum::fromVar ((*dk)[k]);
                    n ("dkm", in.dkMode, 0, 1); n ("dkp", in.dkPad, 0, 11);
                    f ("vwli", in.vwLip); f ("vwja", in.vwJaw); f ("vwti", in.vwTip); f ("vwts", in.vwTeeth); f ("vwpa", in.vwPalate); f ("vwna", in.vwNasal); f ("vwtr", in.vwThroat);
                    for (float* u : { &in.vwLip, &in.vwJaw, &in.vwPalate, &in.vwThroat })
                        *u = std::isfinite (*u) ? juce::jlimit (-1.0f, 1.0f, *u) : 0.0f;
                    for (float* u : { &in.vwX, &in.vwY, &in.vwRound, &in.vwXB, &in.vwYB, &in.vwRoundB, &in.vwMorph, &in.vwReso, &in.vwBreath, &in.vwTension, &in.vwVib, &in.vwTip, &in.vwTeeth, &in.vwNasal })
                        *u = std::isfinite (*u) ? juce::jlimit (0.0f, 1.0f, *u) : 0.0f;
                    in.vwRate = std::isfinite (in.vwRate) ? juce::jlimit (0.05f, 20.0f, in.vwRate) : 1.0f;
                    in.vwShift = std::isfinite (in.vwShift) ? juce::jlimit (-12.0f, 12.0f, in.vwShift) : 0.0f;
                    in.vwVibRate = std::isfinite (in.vwVibRate) ? juce::jlimit (0.5f, 12.0f, in.vwVibRate) : 5.5f;
                }
                for (int k = 0; k < Instrument::kLayers; ++k)   // the layers (0.3.124)
                {
                    const juce::String ks (k);
                    n (("lym" + ks).toRawUTF8(), in.lyMode[k], 0, 4); f (("lyl" + ks).toRawUTF8(), in.lyLevel[k]); f (("lyp" + ks).toRawUTF8(), in.lyPan[k]); f (("lyt" + ks).toRawUTF8(), in.lyTune[k]);
                    in.lyLevel[k] = juce::jlimit (0.0f, 1.0f, in.lyLevel[k]); in.lyPan[k] = juce::jlimit (-1.0f, 1.0f, in.lyPan[k]); in.lyTune[k] = juce::jlimit (-24.0f, 24.0f, in.lyTune[k]);
                    f (("lys" + ks).toRawUTF8(), in.lySend[k]); in.lySend[k] = juce::jlimit (0.0f, 1.0f, in.lySend[k]);
                }
                in.lyVer = in.engine != 5 ? 3 : o.hasProperty ("lyv") ? juce::jlimit (1, 3, (int) o["lyv"]) : 1;   // (an older layered instrument is turned into the new kind below)
                n ("lyxr", in.lyExtraRoute, 0, 3); n ("lysl", in.lySmpLoop, 0, 1); n ("f2t", in.f2Type, 0, 4); n ("f2md", in.f2Mode, 0, 1);
                f ("f2c", in.f2Cut); f ("f2r", in.f2Reso); f ("f2e", in.f2Env); f ("f2k", in.f2Key);
                for (int k = 0; k < Instrument::kMods; ++k)   // the modulation matrix (0.3.125)
                {
                    const juce::String ks (k);
                    n (("mms" + ks).toRawUTF8(), in.mmSrc[k], 0, modsys::SrcCount - 1); n (("mmd" + ks).toRawUTF8(), in.mmDst[k], 0, modsys::kDstKeyEnd - 1); if (! modsys::validDst (in.mmDst[k])) in.mmDst[k] = 0;   // (0.3.258: or the number of a key)
                    n (("mmv" + ks).toRawUTF8(), in.mmVia[k], 0, modsys::SrcCount - 1); f (("mma" + ks).toRawUTF8(), in.mmAmt[k]);
                    in.mmAmt[k] = juce::jlimit (-1.0f, 1.0f, in.mmAmt[k]);
                }
                for (int k = 0; k < Instrument::kMEnv; ++k)
                {
                    const juce::String ks (k);
                    f (("mea" + ks).toRawUTF8(), in.meA[k]); f (("med" + ks).toRawUTF8(), in.meD[k]); f (("mes" + ks).toRawUTF8(), in.meS[k]); f (("mer" + ks).toRawUTF8(), in.meR[k]);
                    in.meA[k] = juce::jlimit (0.0f, 4.0f, in.meA[k]); in.meD[k] = juce::jlimit (0.001f, 8.0f, in.meD[k]);
                    in.meS[k] = juce::jlimit (0.0f, 1.0f, in.meS[k]); in.meR[k] = juce::jlimit (0.002f, 8.0f, in.meR[k]);
                }
                for (int k = 0; k < Instrument::kMLfo; ++k)
                {
                    const juce::String ks (k);
                    n (("mls" + ks).toRawUTF8(), in.mlShape[k], 0, modsys::kShapes - 1); n (("mly" + ks).toRawUTF8(), in.mlSync[k], 0, 8); n (("mlm" + ks).toRawUTF8(), in.mlMode[k], 0, 1);
                    f (("mlr" + ks).toRawUTF8(), in.mlRate[k]); f (("mlp" + ks).toRawUTF8(), in.mlPhase[k]); f (("mlf" + ks).toRawUTF8(), in.mlFade[k]);
                    in.mlRate[k] = juce::jlimit (0.02f, 40.0f, in.mlRate[k]); in.mlPhase[k] = juce::jlimit (0.0f, 0.999f, in.mlPhase[k]); in.mlFade[k] = juce::jlimit (0.0f, 5.0f, in.mlFade[k]);
                    if (auto* cv = o[("mlc" + ks).toRawUTF8()].getArray())
                        for (int j = 0; j < juce::jmin ((int) modsys::kCurve, cv->size()); ++j) in.mlCurve[(size_t) k][(size_t) j] = juce::jlimit (-1.0f, 1.0f, (float) (double) (*cv)[j]);
                }
                for (int k = 0; k < Instrument::kMacros; ++k) { const auto key = "mac" + juce::String (k); f (key.toRawUTF8(), in.macro[k]); in.macro[k] = juce::jlimit (0.0f, 1.0f, in.macro[k]); }
                for (int k = 0; k < Instrument::kSynFx; ++k)   // the effects of the synth (0.3.126): the values are clamped to the range of their effect
                {
                    const juce::String ks (k);
                    n (("fxt" + ks).toRawUTF8(), in.fxType[k], 0, kNumEffects - 1); n (("fxb" + ks).toRawUTF8(), in.fxBypass[k], 0, 1);
                    if (in.fxType[k] != 0)
                    {
                        const auto& d = effectDef (in.fxType[k]);
                        for (int j = 0; j < kMaxFxParams; ++j) in.fxP[k][j] = j < d.numParams ? d.params[j].def : 0.0f;
                        const int known = o.hasProperty (("fxn" + ks).toRawUTF8()) ? juce::jlimit (0, kMaxFxParams, (int) o[("fxn" + ks).toRawUTF8()]) : oldParamCount (in.fxType[k]);
                        if (auto* pv = o[("fxp" + ks).toRawUTF8()].getArray())
                            for (int j = 0; j < juce::jmin (d.numParams, known, pv->size()); ++j) in.fxP[k][j] = juce::jlimit (d.params[j].min, d.params[j].max, (float) (double) (*pv)[j]);
                    }
                }
                n ("ovs", in.overs, 0, 2); n ("pmd", in.playMode, 0, 2); n ("pvc", in.playVoices, 0, 16); n ("pgm", in.glideMode, 0, 1); f ("pbr", in.bendRange); in.bendRange = juce::jlimit (0.0f, 48.0f, in.bendRange); n ("mpo", in.mpeOff, 0, 1);
                f ("fmba", in.fmB2A); f ("fmab", in.fmA2B); in.fmB2A = juce::jlimit (0.0f, 1.0f, in.fmB2A); in.fmA2B = juce::jlimit (0.0f, 1.0f, in.fmA2B);
                if (auto* sa = o["stash"].getArray())   // the sounds of the other engine tabs (0.3.127); a snapshot of a snapshot is dropped
                    for (const auto& e : *sa)
                        if (e.hasProperty ("d") && e.hasProperty ("e") && (int) e["e"] >= 0 && ((int) e["e"] <= 5 || (int) e["e"] == 7 || (int) e["e"] == 8))   // (6: the removed physical engine's tab; 7: the vowel engine; 8: the drum synth)
                        {
                            const int eng = (int) e["e"];
                            auto snap = std::make_shared<Instrument> (instrumentFromVar (e["d"], false));
                            snap->engStash = {}; snap->type = Instrument::Synth; snap->engine = eng;
                            in.engStash[(size_t) eng] = snap;
                        }
                if (auto* la = o["lysnd"].getArray())   // the sounds of the layers (0.3.192)
                    for (const auto& e : *la)
                        if (e.hasProperty ("d") && e.hasProperty ("k") && (int) e["k"] >= 0 && (int) e["k"] < Instrument::kLayers)
                        {
                            auto snd = std::make_shared<Instrument> (instrumentFromVar (e["d"], false));
                            if (snd->engine == 5 || snd->engine == 8) continue;   // (a layer is never a stack itself, nor a drum kit)
                            snd->type = Instrument::Synth;
                            in.lySnd[(size_t) (int) e["k"]] = snd;
                        }
                if (convertLayers) { convertOldLayers (in); convertTabLayers (in); }
                in.f2Cut = juce::jlimit (20.0f, 20000.0f, in.f2Cut); in.f2Reso = juce::jlimit (0.0f, 1.0f, in.f2Reso); in.f2Env = juce::jlimit (-1.0f, 1.0f, in.f2Env); in.f2Key = juce::jlimit (0.0f, 1.0f, in.f2Key);
                in.fatBody = juce::jlimit (0.0f, 1.0f, in.fatBody); in.fatWarm = juce::jlimit (0.0f, 1.0f, in.fatWarm);
                in.uniScatter = juce::jlimit (0.0f, 24.0f, in.uniScatter); in.uniScatterAt = juce::jlimit (-24.0f, 60.0f, in.uniScatterAt); in.uniGather = juce::jlimit (0.5f, 30.0f, in.uniGather);
                in.fine1 = juce::jlimit (-100.0f, 100.0f, in.fine1); in.fltDrive = juce::jlimit (0.0f, 1.0f, in.fltDrive); in.fltVel = juce::jlimit (-1.0f, 1.0f, in.fltVel);
                in.fltMorph = juce::jlimit (0.0f, 1.0f, in.fltMorph); in.ampVel = juce::jlimit (0.0f, 1.0f, in.ampVel); in.envKey = juce::jlimit (-1.0f, 1.0f, in.envKey);
                in.lfoFade = juce::jlimit (0.0f, 5.0f, in.lfoFade); in.width = juce::jlimit (0.0f, 2.0f, in.width); in.tilt = juce::jlimit (-1.0f, 1.0f, in.tilt);
                in.detuneRand = juce::jlimit (0.0f, 100.0f, in.detuneRand); in.fmEnv = juce::jlimit (-1.0f, 1.0f, in.fmEnv); in.fmFeedback = juce::jlimit (0.0f, 1.0f, in.fmFeedback);
                in.lfoTarget = (Instrument::LfoTarget) juce::jlimit (0, (int) Instrument::LfoMixB, (int) in.lfoTarget); in.filtType = (Instrument::FilterType) juce::jlimit (0, 6, (int) in.filtType);
                in.lfoShape = juce::jlimit (0, 6, in.lfoShape);
                for (const auto& k : vaKeys())
                    if (k.ser != nullptr && o.hasProperty (k.ser)) k.set (in, juce::jlimit (k.lo, k.hi, (float) (double) o[k.ser]));
            }
            if (o.hasProperty ("plugin")) in.plugin = pluginFromVar (o["plugin"]);
            in.multiOut = (int) o["mout"] != 0;
            if (o.hasProperty ("outTrack")) in.outTrack = juce::jlimit (kOutMaster, kMaxTracks - 1, (int) o["outTrack"]);
            if (in.type == Instrument::Hardware)
            {
                in.hwPort = o["hwp"].toString();
                auto hn = [&] (const char* k, int& dst, int lo, int hi) { if (o.hasProperty (k)) dst = juce::jlimit (lo, hi, (int) o[k]); };
                auto hf = [&] (const char* k, float& dst, float lo, float hi) { if (o.hasProperty (k)) dst = juce::jlimit (lo, hi, (float) (double) o[k]); };
                hn ("hwc", in.hwChan, 1, 16); hn ("hwcm", in.hwChanMode, 0, 1); hn ("hwb", in.hwBank, -1, 16383); hn ("hwpg", in.hwProgram, -1, 127);
                hn ("hwtr", in.hwTranspose, -48, 48); hn ("hwvm", in.hwVelMode, 0, 1); hn ("hwvf", in.hwVelFixed, 1, 127); hf ("hwvs", in.hwVelScale, 0.1f, 3.0f);
                hf ("hwt", in.hwTime, -200.0f, 500.0f); hf ("hwhv", in.hwHumanVel, 0.0f, 1.0f); hf ("hwht", in.hwHumanTime, 0.0f, 100.0f);
                hn ("hwg", in.hwGateRows, 0, 64); in.hwClock = (int) o["hwck"] != 0;
                in.hwIn = (int) o["hwia"] != 0; in.hwInMono = (int) o["hwim"] != 0; hf ("hwig", in.hwInGain, -36.0f, 24.0f);
                if (auto* ra = o["hwr"].getArray())
                    for (auto& rv : *ra)
                    {
                        auto* a = rv.getArray();
                        if (a == nullptr || a->size() < 15 || (int) in.hwRoutes.size() >= kMaxHwRoutes) continue;
                        HwRoute r;
                        r.enabled = (int) (*a)[0] != 0; r.target = juce::jlimit (0, 2, (int) (*a)[1]); r.cc = juce::jlimit (0, 127, (int) (*a)[2]);
                        r.src = juce::jlimit (0, (int) HwNumSrc - 1, (int) (*a)[3]); r.srcIdx = juce::jmax (0, (int) (*a)[4]); r.shape = juce::jlimit (0, 4, (int) (*a)[5]);
                        r.rate = (float) (double) (*a)[6]; r.beats = (float) (double) (*a)[7]; r.envTime = (float) (double) (*a)[8];
                        r.centre = (float) (double) (*a)[9]; r.depth = (float) (double) (*a)[10]; r.lo = (float) (double) (*a)[11]; r.hi = (float) (double) (*a)[12];
                        r.smooth = (float) (double) (*a)[13]; r.retrig = (int) (*a)[14] != 0;
                        in.hwRoutes.push_back (r);
                    }
            }
            in.owner = o["owner"].toString();
            in.frozen = (int) o["frozen"] != 0;
            if (auto* fm = o["fmap"].getArray())
                for (int k = 0; k + 5 < fm->size(); k += 6)
                    in.freezeMap.push_back ({ (int) (*fm)[k], (int) (*fm)[k + 1], (int) (*fm)[k + 2], (int) (*fm)[k + 3], (int) (*fm)[k + 4], (int) (*fm)[k + 5] });
            in.keepLength = (int) o["kl"] != 0;
            if (o.hasProperty ("sbpm")) { in.sampleBpm = juce::jlimit (0.0f, 600.0f, (float) (double) o["sbpm"]); in.bpmSync = (int) o["bsync"] != 0; in.syncMode = juce::jlimit (0, 3, (int) o["smode"]); }
            if (o.hasProperty ("gm")) in.grainMs = juce::jlimit (10.0f, 200.0f, (float) (double) o["gm"]);
            in.loopStart = juce::jmax (0, (int) o["ls"]);   // (0.3.262: never below 0 - the sampler read before the start of the sample)
            in.loopEnd = juce::jmax (0, (int) o["le"]);
            in.loopMode = juce::jlimit (0, 2, (int) o["lm"]);
            in.loopXfade = juce::jlimit (0.0f, 1000.0f, (float) (double) o["lxf"]);
            in.loopInRel = (int) o["lrel"] != 0;
            in.smpStart = juce::jmax (0, (int) o["sst"]);
            in.smpVelStart = juce::jlimit (0.0f, 2000.0f, (float) (double) o["svs"]);
            in.smpFine = juce::jlimit (-100.0f, 100.0f, (float) (double) o["sfn"]);
            in.smpVelVol = o.hasProperty ("svv") ? juce::jlimit (0.0f, 1.0f, (float) (double) o["svv"]) : 1.0f;
            in.smpMono = (int) o["smo"] != 0 ? 1 : 0;
            in.chokeGroup = juce::jlimit (0, 4, (int) o["chk"]);
            in.smpPanOn = o.hasProperty ("span") ? 1 : 0;
            in.smpPan = juce::jlimit (-1.0f, 1.0f, (float) (double) o["span"]);
            in.smpVibDepth = juce::jlimit (0.0f, 200.0f, (float) (double) o["svd"]);
            in.smpVibRate = o.hasProperty ("svr") ? juce::jlimit (0.05f, 50.0f, (float) (double) o["svr"]) : 5.0f;
            in.smpVibRise = juce::jlimit (0.0f, 20.0f, (float) (double) o["svi"]);
            in.sliceRunOn = (int) o["sro"] != 0 ? 1 : 0;
            in.sliceFade = juce::jlimit (0.0f, 50.0f, (float) (double) o["sfd"]);
            if (auto* sa = o["slices"].getArray()) for (auto& x : *sa) if (in.slices.size() < 4096) in.slices.push_back (juce::jmax (0, (int) x));
            if (o.hasProperty ("pcmf"))
            {
                juce::AudioBuffer<float> b;
                if (fromFlac (o["pcmf"].toString(), b))
                {
                    const double g = (double) o["pcmg"];
                    if (std::isfinite (g) && g > 1.0 && g < 10000.0) b.applyGain ((float) g);
                    in.sample = std::move (b);
                    in.sampleRate = sampleRateFromVar (o["rate"]);
                }
            }
            else if (o.hasProperty ("pcm"))
            {
                juce::MemoryBlock mb;
                mb.fromBase64Encoding (o["pcm"].toString());
                const int nc = juce::jlimit (1, 2, (int) o["pcmCh"]);
                const int n = (int) (mb.getSize() / 2 / (size_t) nc);
                in.sample.setSize (nc, n);
                auto* d = static_cast<const juce::int16*> (mb.getData());
                for (int c = 0; c < nc; ++c)
                    for (int k = 0; k < n; ++k)
                        in.sample.setSample (c, k, d[(size_t) k * (size_t) nc + (size_t) c] / 32768.0f);
                in.sampleRate = sampleRateFromVar (o["rate"]);
            }
            if (o.hasProperty ("zsrc"))
            {
                const juce::File zf (o["zsrc"].toString());
                if (pathMayBeOpened (o["zsrc"].toString()) && juce::File::isAbsolutePath (o["zsrc"].toString()) && zf.existsAsFile())
                {
                    const int zp = (int) o["zpre"];
                    auto r = zf.getFileExtension().equalsIgnoreCase (".sfz") ? ms::loadSfz (zf) : ms::loadSf2 (zf, zp);
                    if (r.zones != nullptr) { in.zones = r.zones; in.zonesSource = zf.getFullPathName(); in.zonesPreset = zp; }
                }
                else in.zonesSource = o["zsrc"].toString();   // (the file is gone: the instrument stays silent; the path is kept so it saves again)
            }
            else if (o.hasProperty ("zones")) in.zones = zonesFromVar (o["zones"]);
            const auto src = o["source"].toString();
            if (src.isNotEmpty() && (int) o["edited"] != 0 && in.sample.getNumSamples() > 0)
            {
                in.source = src; in.sampleEdited = true;   // an edited sample: the audio comes from the song, not from the original file
            }
            else if (src.isNotEmpty() && ! pathMayBeOpened (src))
            {
                in.source = src;   // a sample on another computer of the network is not opened (see pathMayBeOpened); the path is kept so it saves again
            }
            else if (src.isNotEmpty())
            {
                const float a = in.attack, d = in.decay, s = in.sustain, r = in.release, ca = in.envCurveA, cd = in.envCurveD, cr = in.envCurveR;
                in.loadSource (src);
                in.attack = a; in.decay = d; in.sustain = s; in.release = r; in.envCurveA = ca; in.envCurveD = cd; in.envCurveR = cr;
            }
            return in;
}

Pattern Song::patternFromVar (const juce::var& o)
{
        Pattern p (juce::jlimit (1, 512, (int) o["rows"]));
        p.name = o["name"].toString();
        p.section = o["section"].toString();
        if (o.hasProperty ("sectionColour")) p.sectionColour = juce::jlimit (-1, 7, (int) o["sectionColour"]);
        if (o.hasProperty ("colour")) p.colour = juce::jlimit (-1, 11, (int) o["colour"]);
        if (auto* oa = o["off"].getArray()) for (auto& t : *oa) if ((int) t >= 0 && (int) t < kMaxTracks) p.off[(size_t) (int) t] = true;
        const bool legacyFx = (int) o["fxset"] < 2;   // saved before 0.3.116: A arpeggio, C cut, D delay, P pan, R retrigger, O offset, U / J slides
        if (auto* ca = o["cells"].getArray())
            for (auto& c : *ca)
            {
                const int r = c[0], t = c[1];
                if (r < 0 || r >= p.numRows || t < 0 || t >= kMaxTracks) continue;
                // (0.3.262: every field inside what the program writes - note 0..127 / off / none, instrument 0..255 / none, volume 0..128 / none, effect value 0..255)
                const int nt = (int) c[2], in = (int) c[3], vo = (int) c[4];
                p.at (r, t) = { nt == kNoteOff ? kNoteOff : (nt >= 0 && nt <= 127 ? nt : kNone),
                                in >= 0 && in < kMaxInstruments ? in : kNone,
                                vo >= 0 ? juce::jmin (vo, 128) : kNone,
                                (char) (int) c[5], juce::jlimit (0, 255, (int) c[6]) };
                if (legacyFx) fxc::migrateLegacyCell (p.at (r, t));
                if (c.size() > 8) { p.at (r, t).prob = juce::jlimit (0, 100, (int) c[7]); p.at (r, t).cond = juce::jlimit (0, kNumConds - 1, (int) c[8]); }
            }
        if (auto* la = o["lanes"].getArray())
            for (auto& lo : *la)
            {
                AutoLane ln;
                ln.track = (int) lo["track"];
                ln.param = (int) lo["param"];
                if (auto* pa = lo["points"].getArray())
                    for (auto& pt : *pa) ln.points.push_back ({ (float) (double) pt[0], (float) (double) pt[1], pt.size() > 2 ? (float) (double) pt[2] : 0.0f });
                p.lanes.push_back (std::move (ln));
            }
        if (auto* ch = o["chords"].getArray())
            for (auto& c : *ch)
            {
                ChordMark m;
                m.row = juce::jlimit (0, p.numRows - 1, (int) c[0]); m.root = juce::jlimit (0, 11, (int) c[1]);
                m.type = juce::jmax (0, (int) c[2]); m.bass = juce::jlimit (-1, 127, (int) c[3]);
                p.chords.push_back (m);
            }
        if (auto* ka = o["clips"].getArray())
            for (auto& c : *ka)
            {
                if (p.clips.size() >= 512) break;
                AudioClip k;
                auto num = [&c] (const char* key, double lo, double hi, double def) { const double x = c.hasProperty (key) ? (double) c[key] : def; return std::isfinite (x) ? juce::jlimit (lo, hi, x) : def; };
                k.track = (int) num ("t", 0, kMaxTracks - 1, 0); k.row = (int) num ("r", 0, 4095, 0);   // (past the end of a pattern that was made shorter: kept, silent)
                k.from = num ("from", 0.0, 1.0e5, 0.0); k.length = num ("len", 0.0, 1.0e5, 0.0);
                k.gain = (float) num ("g", 0.0, 16.0, 1.0); k.fadeIn = (float) num ("fi", 0.0, 60.0, 0.0); k.fadeOut = (float) num ("fo", 0.0, 60.0, 0.0);
                k.mute = (int) c["m"] != 0; k.cross = (int) c["x"] != 0;
                if (c.hasProperty ("bpm")) { k.bpm = (float) num ("bpm", 10.0, 2000.0, 0.0); k.mode = (int) num ("how", 0, 3, 0); }
                k.src = findClip ((juce::int64) c["id"]);
                if (auto* ta = c["takes"].getArray(); ta != nullptr && k.src != nullptr)
                {
                    auto v = std::make_shared<std::vector<ClipTake>>(); const int want = (int) num ("take", 0, 255, 0); int at = -1;
                    for (int i = 0; i < juce::jmin (256, ta->size()); ++i)
                    {
                        auto* t = ta->getReference (i).getArray(); if (t == nullptr || t->size() < 2) continue;   // (a damaged file)
                        ClipTake x; x.src = findClip ((juce::int64) (*t)[0]); const double ld = (double) (*t)[1]; x.lead = std::isfinite (ld) ? juce::jlimit (-1.0e5, 1.0e5, ld) : 0.0;
                        if (x.src == nullptr) continue;   // (a sound that could not be read: the take is gone, the others stay)
                        if (i == want && x.src == k.src) at = (int) v->size();
                        v->push_back (x);
                    }
                    if (at >= 0 && v->size() > 1) { k.takes = v; k.take = at; }
                }
                if (k.src != nullptr && k.bpm > 0.0f && k.mode != 1) k.src->hits (k.mode);
                if (k.src != nullptr) p.clips.push_back (std::move (k));
            }
        return p;
}

// A level from a song file: missing or not a number -> the default; otherwise inside the range the control has (a damaged file with a master
// volume of 65536 played at full scale, as loud as the sound card goes)
static float levelFromVar (const juce::var& v, float lo, float hi, float def)
{
    if (v.isVoid() || v.isUndefined()) return def;
    const double x = (double) v;
    return std::isfinite (x) ? (float) juce::jlimit ((double) lo, (double) hi, x) : def;
}

void Song::applyMeta (const juce::var& v)
{
    if (v.hasProperty ("title")) title = v["title"].toString();
    notes = v["notes"].toString();
    scaleType = v.hasProperty ("scaleType") ? juce::jlimit (-1, 200, (int) v["scaleType"]) : -1;
    scaleRoot = juce::jlimit (0, 11, (int) v["scaleRoot"]);
    if (title.isEmpty()) title = "Untitled";
    tuning = Tuning {};
    if (auto* tn = v["tuning"].getDynamicObject())
    {
        Tuning t;
        t.steps = juce::jlimit (1, Tuning::kMaxSteps, (int) tn->getProperty ("steps"));
        t.period = juce::jlimit (50.0, 4800.0, (double) tn->getProperty ("period"));
        t.label = tn->getProperty ("label").toString().substring (0, 60).toStdString();
        if (auto* cs = tn->getProperty ("cents").getArray())
            if (cs->size() == t.steps)
            {
                t.custom = true;
                for (int i = 0; i < t.steps; ++i) t.list[i] = juce::jlimit (0.0, t.period, (double) (*cs)[i]);
                t.list[0] = 0.0;
            }
        tuning = t;
    }
    {   // a tempo of 0 (or none, or a broken number) stopped the rows: the song was silent and an export ran for 30 minutes
        const double b = v.hasProperty ("bpm") ? (double) v["bpm"] : 0.0;
        bpm = std::isfinite (b) && b > 0.0 ? (float) juce::jlimit (1.0, 999.0, b) : 125.0f;
    }
    lpb = juce::jlimit (1, 32, (int) v["lpb"]);
    sigNum = sigDen = 4;
    if (auto* m = v["meter"].getArray(); m != nullptr && m->size() > 1)
    {
        sigNum = juce::jlimit (1, 32, (int) (*m)[0]);
        const int d = (int) (*m)[1]; sigDen = d == 1 || d == 2 || d == 8 || d == 16 ? d : 4;
    }
    hqSound = (int) v["hq"] != 0;
    trackerFx = juce::jlimit (0, 2, (int) v["tfx"]);
    pressOut = juce::jlimit (0, 2, (int) v["pressOut"]);
    ticks = v.hasProperty ("ticks") ? juce::jlimit (1, 32, (int) v["ticks"]) : 6;
    masterVol = levelFromVar (v["master"], volumeDef().min, volumeDef().max, 0.8f);
    visual.fromVar (v["visual"]);
    visualRig.fromVar (v["visualRig"]);
    grooves.clear();
    if (const auto* gl = v["grooves"].getArray())   // (0.3.221)
        for (const auto& g : *gl)
        {
            GrooveDef gd;
            gd.name = g["name"].toString(); gd.source = g["src"].toString();
            if (const auto* sh = g["shift"].getArray()) for (const auto& x : *sh) gd.shift.push_back (juce::jlimit (-0.5f, 0.5f, (float) (double) x));
            if (const auto* ac = g["accent"].getArray()) for (const auto& x : *ac) gd.accent.push_back (juce::jlimit (0.0f, 1.0f, (float) (double) x));
            gd.accent.resize (gd.shift.size(), 1.0f);
            if (gd.steps() > 0 && gd.steps() <= 64) grooves.push_back (std::move (gd));
        }
    grooveSel = v.hasProperty ("grooveSel") ? juce::jlimit (-1, (int) grooves.size() - 1, (int) v["grooveSel"]) : -1;
    grooveAmount = v.hasProperty ("grooveAmt") ? juce::jlimit (0.0f, 1.0f, (float) (double) v["grooveAmt"]) : 0.7f;
    grooveTiming = v.hasProperty ("grooveTim") ? juce::jlimit (0.0f, 1.0f, (float) (double) v["grooveTim"]) : 1.0f;
    grooveAccent = v.hasProperty ("grooveAcc") ? juce::jlimit (0.0f, 1.0f, (float) (double) v["grooveAcc"]) : 0.5f;
    grooveLive = v.hasProperty ("grooveLive") ? (bool) v["grooveLive"] : true;
    numTracks = v.hasProperty ("numTracks") ? juce::jlimit (1, kMaxTracks, (int) v["numTracks"]) : 8;

    resetTrackNames();
    fxFromVar (v["masterFx"], masterFx);
    resetRacks();
    if (auto* ra = v["racks"].getArray())
        for (int r = 0; r < juce::jmin (kMaxRacks, ra->size()); ++r)
        {
            const auto o = (*ra)[r];
            racks[r].name = o["name"].toString();
            if (racks[r].name.isEmpty()) racks[r].name = "Rack " + juce::String (r + 1);
            racks[r].group = (bool) o["group"];
            racks[r].mute = (bool) o["mute"];
            racks[r].level = levelFromVar (o["level"], 0.0f, 2.0f, 1.0f);
            fxFromVar (o["fx"], racks[r].fx);
        }
    if (auto* ta = v["tracks"].getArray())
        for (int t = 0; t < juce::jmin (kMaxTracks, ta->size()); ++t)
        {
            const auto o = (*ta)[t];
            auto& tr = tracks[t];
            tr.name = o["name"].toString();
            if (tr.name == "Track " + juce::String (t).paddedLeft ('0', 2)) tr.name = trackName (t);   // a song from before 0.3.150 numbered the default names from 00
            tr.vol = levelFromVar (o["vol"], volumeDef().min, volumeDef().max, 0.8f);
            tr.pan = levelFromVar (o["pan"], panDef().min, panDef().max, 0.0f);
            tr.mute = (bool) o["mute"];
            tr.solo = (bool) o["solo"];
            tr.dcRemove = o.hasProperty ("dcRemove") && (bool) o["dcRemove"];
            tr.mixOut = o.hasProperty ("mixOut") ? juce::jlimit (-1, kMaxTracks - 1, (int) o["mixOut"]) : -1;
            if (auto* ea = o["eq"].getArray(); ea != nullptr && ea->size() >= 8)
            {
                tr.eqOn = (bool) (*ea)[0];
                for (int i = 0; i < 3; ++i) { tr.eqGain[i] = juce::jlimit (-18.0f, 18.0f, (float) (double) (*ea)[1 + i]); tr.eqFreq[i] = juce::jlimit (20.0f, 20000.0f, (float) (double) (*ea)[4 + i]); }
                tr.eqQ = juce::jlimit (0.2f, 8.0f, (float) (double) (*ea)[7]);
            }
            tr.eqPos = o.hasProperty ("eqPos") ? juce::jlimit (-1, kNumFxSlots - 1, (int) o["eqPos"]) : -1;
            tr.inst = o.hasProperty ("inst") ? (int) o["inst"] : -1;
            tr.joined = o.hasProperty ("joined") && (bool) o["joined"] && t > 0;
            tr.chordMode = o.hasProperty ("chordMode") ? juce::jlimit (0, 2, (int) o["chordMode"]) : 0;
            tr.grooveOn = o.hasProperty ("groove") && (bool) o["groove"];
            tr.nfx = NoteFx {};
            if (auto* na = o["nfx"].getArray(); na != nullptr && na->size() >= 15)
            {
                auto g = [na] (int i, int lo, int hi) { return juce::jlimit (lo, hi, (int) (*na)[i]); };
                auto& n = tr.nfx;
                n.on = g (0, 0, 1) != 0; n.stack = g (1, 0, (int) nfxStacks().size() - 1); n.strum = g (2, 0, 16); n.strumDir = g (3, 0, 3);
                n.arp = g (4, 0, 4); n.arpRate = g (5, 1, 32); n.arpOct = g (6, 1, 4); n.gate = g (7, 5, 100); n.repeat = g (8, 0, 32);
                n.ratchet = g (9, 0, 8); n.decay = g (10, -90, 50); n.euclidK = g (11, 0, 64); n.euclidN = g (12, 0, 64); n.euclidRot = g (13, 0, 63);
                n.loopRows = g (14, 0, 512);
            }
            tr.freezeInst = o.hasProperty ("freeze") ? (int) o["freeze"] : -1;
            tr.freezeHash = o.hasProperty ("freezeHash") ? (juce::uint64) o["freezeHash"].toString().getHexValue64() : 0;
            fxFromVar (o["fx"], tr.fx);
            if (auto* sa = o["send"].getArray()) for (int k = 0; k < juce::jmin (kMaxRacks, sa->size()); ++k) tr.send[k] = levelFromVar ((*sa)[k], 0.0f, 1.0f, 0.0f);
            if (! o.hasProperty ("fx")) // songs saved before effect slots existed
            {
                int slot = 0;
                if (o.hasProperty ("cutoff") && (double) o["cutoff"] < 19000.0)
                {
                    resetSlot (tr.fx[slot], 1);
                    tr.fx[slot].p[1] = (float) (double) o["cutoff"];
                    ++slot;
                }
                if (o.hasProperty ("dmix") && (double) o["dmix"] > 0.001)
                {
                    resetSlot (tr.fx[slot], 2);
                    tr.fx[slot].p[0] = (float) (double) o["dtime"];
                    tr.fx[slot].p[1] = (float) (double) o["dfb"];
                    tr.fx[slot].p[2] = (float) (double) o["dmix"];
                }
            }
        }

    order.clear(); orderB.clear();
    for (auto& o : *v["order"].getArray())
        order.push_back (juce::jlimit (0, (int) patterns.size() - 1, (int) o));
    if (order.empty()) order.push_back (0);
    orderB.clear();
    if (const auto* ob = v["orderB"].getArray())
        for (const auto& o : *ob) if (orderB.size() < 4096) orderB.push_back (juce::jlimit (0, juce::jmax (0, (int) patterns.size() - 1), (int) o));
    xfadeBars = v.hasProperty ("xfadeBars") ? juce::jlimit (0, 64, (int) v["xfadeBars"]) : 4;
    deckSeed = v.hasProperty ("deckSeed") ? juce::jlimit (1, 9999, (int) v["deckSeed"]) : 7;
    deckInTime = (int) v["deckInTime"] != 0;
    scenes.clear();
    sessionQuant = juce::jlimit (0, 5, v.hasProperty ("squant") ? (int) v["squant"] : 2);
    if (auto* sa = v["scenes"].getArray())
        for (auto& so : *sa)
        {
            if ((int) scenes.size() >= kMaxScenes) break;
            Scene s; s.name = so["name"].toString();
            if (auto* cl = so["clips"].getArray())
                for (auto& pr : *cl)
                {
                    const int t = pr[0], pi = pr[1];
                    if (t >= 0 && t < kMaxTracks && pi >= 0 && pi < (int) patterns.size()) s.clip[(size_t) t] = pi;
                }
            scenes.push_back (std::move (s));
        }
    mods.clear();
    for (auto& l : lfos) l = ModLfo {};
    if (auto* ma = v["mods"].getArray())
        for (auto& mo : *ma)
        {
            ModRoute m;
            m.srcKind = juce::jlimit (0, kNumLfos, (int) mo["sk"]); m.src = juce::jlimit (0, kMaxTracks - 1, (int) mo["src"]);
            m.dstTrack = juce::jlimit (-1, kMaxTracks - 1, (int) mo["dst"]); m.param = juce::jmax (0, (int) mo["param"]);
            m.amount = juce::jlimit (-1.0f, 1.0f, (float) (double) mo["amt"]); m.release = juce::jlimit (0.005f, 2.0f, (float) (double) mo["rel"]);
            m.enabled = ! mo.hasProperty ("on") || (bool) mo["on"];
            if (mo.hasProperty ("atk")) m.attack = juce::jlimit (0.0001f, 0.2f, (float) (double) mo["atk"]);
            if (mo.hasProperty ("mode")) m.mode = (int) mo["mode"] == 0 ? 0 : 1;
            if (mo.hasProperty ("thr")) m.threshold = juce::jlimit (0.005f, 0.9f, (float) (double) mo["thr"]);
            mods.push_back (m);
        }
    if (auto* la = v["lfos"].getArray())
        for (int i = 0; i < juce::jmin (kNumLfos, la->size()); ++i)
        {
            const auto a = (*la)[i];
            lfos[i].shape = juce::jlimit (0, 4, (int) a[0]); lfos[i].beats = juce::jlimit (0.01f, 64.0f, (float) (double) a[1]);
        }
}

// The Loop of the Halftime effect went from 0.25 .. 8 beats to 0.125 .. 32 (0.3.157). Automation of it is stored as a position in that range, so in an older
// song (at most six values per effect slot) its points are moved to the position that means the same length now.
static void convertOldHalftimeLanes (Song& s, const juce::var& fx, int track)
{
    auto* a = fx.getArray();
    if (a == nullptr) return;
    const ParamDef was { "Loop", 0.25f, 8.0f, 2.0f, 2.0f, "beat" };
    for (int i = 0; i < juce::jmin (kNumFxSlots, a->size()); ++i)
    {
        const auto o = (*a)[i];
        auto* p = o["p"].getArray();
        if ((int) o["type"] != kFxHalftime || o.hasProperty ("plugin") || p == nullptr || p->size() > kFxBaseParams) continue;
        for (auto& pat : s.patterns)
            for (auto& l : pat.lanes)
                if (l.track == track && l.param == fxParamId (i, 0))
                    for (auto& pt : l.points) pt.value = valueToNorm (effectDef (kFxHalftime).params[0], normToValue (was, pt.value));
    }
}

bool Song::fromVar (const juce::var& v)
{
    if (! v.isObject() || ! v["patterns"].isArray() || ! v["order"].isArray())
        return false;

    instruments.clear();
    if (auto* ia = v["instruments"].getArray())
        for (auto& o : *ia) instruments.push_back (instrumentFromVar (o));
    if (instruments.empty()) instruments.push_back (Instrument {});

    // the sounds of the clips first: the patterns only name them
    const auto sounds = clipAudioFromVar (v["clipAudio"]);
    patterns.clear();
    for (auto& o : *v["patterns"].getArray()) patterns.push_back (patternFromVar (o));
    if (patterns.empty()) patterns.emplace_back (64);

    midiMap.clear();
    if (auto* mm = v["midiMap"].getArray())
        for (auto& o : *mm)
            if (auto* a = o.getArray(); a != nullptr && a->size() >= 5 && midiMap.size() < (size_t) kMaxMidiBinds)
            {
                MidiBind b; b.chan = (int) (*a)[0]; b.num = (int) (*a)[1]; b.note = (int) (*a)[2] != 0; b.track = (int) (*a)[3]; b.param = (int) (*a)[4];
                if (b.chan >= 1 && b.chan <= 16 && b.num >= 0 && b.num <= 127 && b.track < kMaxTracks) midiMap.push_back (b);
            }
    applyMeta (v);
    convertOldHalftimeLanes (*this, v["masterFx"], -1);
    if (auto* ta = v["tracks"].getArray())
        for (int t = 0; t < juce::jmin (kMaxTracks, ta->size()); ++t) convertOldHalftimeLanes (*this, (*ta)[t]["fx"], t);
    return true;
}
} // namespace tk
