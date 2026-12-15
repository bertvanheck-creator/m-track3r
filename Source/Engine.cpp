#include "Engine.h"
#include "Transport.h"
#include "Chords.h"
#include "Mpe.h"
#include "Config.h"
#include "Vst2Format.h"
#include "AnalogPresets.h"
#include "VowelModel.h"
#include "SynthAuto.h"
#include "GrooveCore.h"
#include <cmath>

namespace tk
{
using juce::MathConstants;

// The sound a voice plays: the instrument, or for a voice of a layered note the sound of its slot (renderVoice ends a voice whose slot was emptied).
const Instrument& Engine::soundOf (const Voice& v) const
{
    const auto& host = song.instruments[(size_t) v.inst];
    if (v.lyIdx < 0) return host;
    const auto& s = host.lySnd[(size_t) v.lyIdx];
    return s != nullptr ? *s : layerDefaultSound (4);
}

static float polyBlep (double t, double dt)
{
    if (t < dt) { t /= dt; return (float) (t + t - t * t - 1.0); }
    if (t > 1.0 - dt) { t = (t - 1.0) / dt; return (float) (t * t + t + t + 1.0); }
    return 0.0f;
}

// One cycle of the basic oscillators; p = phase, dt = phase step (band-limiting), pw = pulse width
// Envelope times scale with the key (Instrument::envKey): 1 = an octave up halves them
static inline float envKeyMul (const Instrument& in, int note) { return in.envKey == 0.0f ? 1.0f : std::exp2 (-in.envKey * (float) (note - 60) / 12.0f); }
// the loudness the amplifier envelope of a voice stands for now: the counted level bent by the curves of its sound (0.3.164); without curves the level itself
static inline float envOutput (const Instrument& in, int stage, float level, float relRaw, float relOut, bool fast)
{
    if (in.envCurveA == 0.0f && in.envCurveD == 0.0f && in.envCurveR == 0.0f) return level;
    switch (stage)
    {
        case 0: return Instrument::envBend (juce::jmin (1.0f, level), in.envCurveA);
        case 1: { const float span = 1.0f - in.sustain; return span < 1.0e-4f ? level : in.sustain + span * Instrument::envBend ((level - in.sustain) / span, in.envCurveD); }
        case 2: return level;
        default: return relRaw > 1.0e-6f ? relOut * Instrument::envBend (level / relRaw, fast ? 0.0f : in.envCurveR) : level;   // (a fast cut stays straight)
    }
}

static float oscSample (int wave, double p, double dt, double pw, unsigned& rng)
{
    switch (wave)
    {
        case Instrument::Sine: return (float) std::sin (MathConstants<double>::twoPi * p);
        case Instrument::Triangle: return (float) (1.0 - 4.0 * std::abs (p - 0.5));
        case Instrument::Saw: return (float) (2.0 * p - 1.0) - polyBlep (p, dt);
        case Instrument::Noise:
            rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            return (float) (rng & 0xffffff) / 8388608.0f - 1.0f;
        default:
            return (p < pw ? 1.0f : -1.0f) + polyBlep (p, dt) - polyBlep (std::fmod (p + 1.0 - pw, 1.0), dt);
    }
}

void Engine::prepareToPlay (int samplesPerBlock, double sampleRate)
{
    sr = sampleRate;
    loud.prepare (sampleRate);
    maxBlock = juce::jmax (samplesPerBlock, 2048);
    {
        const juce::ScopedLock sl (song.lock);
        pluginBuf.setSize (kPluginChans, maxBlock, false, true, false);
        prepareAllPlugins();
    }
    for (auto& v : hwIn) v.assign ((size_t) maxBlock, 0.0f);
    for (auto& v : lyTmp) v.assign ((size_t) maxBlock, 0.0f);
    outLim.prepare (sampleRate); limOn = false;
    (void) hq::sincTable();   // (built here, not on the audio thread)
    synMix.assign ((size_t) maxBlock, 0.0f);
    layerDefaultSound (0);   // (builds the default sounds of the layers here, not on the audio thread)
    mixL.assign ((size_t) maxBlock, 0.0f);
    mixR.assign ((size_t) maxBlock, 0.0f);
    for (int t = 0; t < kMaxTracks; ++t)
    {
        for (int c = 0; c < 2; ++c) { trk[t][c].assign ((size_t) maxBlock, 0.0f); frz[t][c].assign ((size_t) maxBlock, 0.0f); rtSum[t][c].assign ((size_t) maxBlock, 0.0f); sideBuf[t][c].assign ((size_t) maxBlock, 0.0f); }
        routedLv[t][0] = 0.0f; routedLv[t][1] = 0.0f;
        for (auto& f : fxProc[t]) { f.prepare (sampleRate); f.setType (0); }
        lastGL[t] = lastGR[t] = lastRouteGain[t] = -1.0f;
    }
    for (auto& made : synFx)   // the effects of the synths that were used: ready for the new rate and block size
        if (made != nullptr)
        {
            for (auto& b : made->bus) b.assign ((size_t) maxBlock, 0.0f);
            for (auto& p : made->proc) { p.prepare (sampleRate); p.setType (0); }
            made->in = false; made->on = false; made->inst = -1; made->quiet = 0;
        }
    for (auto& f : masterProc) { f.prepare (sampleRate); f.setType (0); }
    for (int r = 0; r < kMaxRacks; ++r)
    {
        for (int c = 0; c < 2; ++c) rk[r][c].assign ((size_t) maxBlock, 0.0f);
        for (auto& f : rackProc[r]) { f.prepare (sampleRate); f.setType (0); }
    }
}

void Engine::play (int fromOrder, int fromRow)
{
    const juce::ScopedLock sl (song.lock);
    counting = false; roundN = 0; roundSeen = 0;
    liveMode = false; liveQueued = -1; sessionMode = false;
    orderPos = juce::jmax (0, fromOrder);
    row = juce::jmax (0, fromRow);
    deckReset();
    samplesToRow = 0.0; rowSpr = 0.0;
    playedSamples = 0;
    for (auto& c : clipVoice) c.on = false;
    for (auto& nf : noteFrom) nf.pat = -1;
    clipChase = true;
    loud.requestReset();
    ppqPos = (double) row / (double) juce::jmax (1, song.lpb);
    transportSamples = 0;
    curPat = -1;
    for (auto& tv : fzv) for (auto& v : tv) v.on = false;
    for (auto& i : lastInst) i = -1;
        for (auto& g : glideStep) g = 0.0;
    passCount = 0;
    songEnding = false;
    for (auto& f : lastFired) f = true;
    for (auto& h : nfxHold) h.on = false;
    nfxScratch.reserve (512);
    resetFx (true);
    hwReset();
    hwNextTick = (juce::int64) std::ceil (ppqPos * 24.0 - 1.0e-9);
    hwTransport (row > 0 ? 0xFB : 0xFA);
    playing = true;
}

static float evalLane (const AutoLane& lane, float pos);
void Engine::playCounted (int fromOrder, int fromRow, int bars)
{
    const juce::ScopedLock sl (song.lock);
    if (playing.load()) stop();
    if (bars <= 0 || song.order.empty()) { play (fromOrder, fromRow); return; }
    countOrder = juce::jlimit (0, (int) song.order.size() - 1, fromOrder); countRow = juce::jmax (0, fromRow);
    double bpm = song.bpm;   // the tempo of that place: of a tempo lane, when there is one
    for (const auto& l : song.patterns[(size_t) juce::jlimit (0, (int) song.patterns.size() - 1, song.order[(size_t) countOrder])].lanes)
        if (l.track == -1 && l.param == kTempoParam && ! l.points.empty()) bpm = normToValue (tempoDef (song.bpm), evalLane (l, (float) countRow));
    countPer = juce::jmax (1, song.rowsPerBar() / juce::jmax (1, song.rowsPerClick())); countLeft = bars * countPer;
    countLen = sr * 60.0 / (juce::jmax (1.0, bpm) * juce::jmax (1, song.lpb)) * song.rowsPerClick(); countTo = 0.0;
    counting = true;
}

void Engine::playLive (int pattern)
{
    const juce::ScopedLock sl (song.lock);
    play (0, 0);
    liveCur = juce::jlimit (0, juce::jmax (0, (int) song.patterns.size() - 1), pattern);
    liveQueued = -1;
    liveMode = true;
}

void Engine::playSession()
{
    const juce::ScopedLock sl (song.lock);
    play (0, 0);
    sessReset();
    sessLog.clear();
    if (sessLog.capacity() < 16384) sessLog.reserve (16384);
    sessionMode = true;
}

void Engine::launchClip (int leader, int pattern)
{
    if (leader < 0 || leader >= kMaxTracks || pattern < 0) return;
    if (! (playing.load() && sessionMode.load())) playSession();
    sessQueued[(size_t) leader] = pattern;
}

void Engine::stopClip (int leader)
{
    if (leader < 0 || leader >= kMaxTracks || ! (playing.load() && sessionMode.load())) return;
    if (sessPlay[(size_t) leader].load() >= 0 || sessQueued[(size_t) leader].load() >= 0) sessQueued[(size_t) leader] = -1;
}

// Every track plays its clip of the scene; a track with no clip in the scene stops.
void Engine::launchScene (int scene)
{
    const juce::ScopedLock sl (song.lock);
    if (scene < 0 || scene >= (int) song.scenes.size()) return;
    const auto sc = song.scenes[(size_t) scene];
    for (int t = 0; t < song.numTracks; ++t)
    {
        if (song.tracks[t].joined) continue;
        if (sc.clip[(size_t) t] >= 0 && sc.clip[(size_t) t] < (int) song.patterns.size()) launchClip (t, sc.clip[(size_t) t]);
        else stopClip (t);
    }
}

void Engine::stopAllClips()
{
    if (! (playing.load() && sessionMode.load())) return;
    for (size_t t = 0; t < (size_t) kMaxTracks; ++t) if (sessPlay[t].load() >= 0 || sessQueued[t].load() >= 0) sessQueued[t] = -1;
}

// The state of the song-wide commands (tempo, global volume, loops, pending jumps, the 3.3 kHz filter): back to the start
void Engine::resetFx (bool rebuildVisited)
{
    fxTicks = 0; fxTickSec = 0.0;
    for (auto& m : mem) m = fxc::ChanMem {};
    for (auto& x : lanePan) x = 0.0f;
    for (int t = 0; t < kMaxTracks; ++t) { ledOn[t] = false; ledZ[t][0][0] = ledZ[t][0][1] = ledZ[t][1][0] = ledZ[t][1][1] = 0.0; }
    gvol = gvRowFrom = gvRowTo = 1.0f;
    repeatLeft = 0; skipTrigger = false;
    jumpOrder = breakRow = -1; loopJump = false; loopTarget = 0;
    resetLoops();
    if (! rebuildVisited) return;
    visitBase.assign (song.order.size(), 0);
    visitRows.assign (song.order.size(), 0);
    int total = 0;
    for (size_t i = 0; i < song.order.size(); ++i)
    {
        const int pi = song.order[i];
        const int rows = pi >= 0 && pi < (int) song.patterns.size() ? song.patterns[(size_t) pi].numRows : 0;
        visitBase[i] = total; visitRows[i] = rows; total += rows;
    }
    visited.assign ((size_t) (total + 63) / 64 + 1, 0);
}

bool Engine::visit (int order, int rw)
{
    if (order < 0 || order >= (int) visitBase.size() || rw < 0 || rw >= visitRows[(size_t) order]) return false;
    const size_t idx = (size_t) (visitBase[(size_t) order] + rw);
    if (idx / 64 >= visited.size()) return false;
    const juce::uint64 bit = 1ull << (idx & 63);
    const bool was = (visited[idx / 64] & bit) != 0;
    visited[idx / 64] |= bit;
    return was;
}

int Engine::patternAt() const
{
    if (liveMode.load()) return juce::jlimit (0, (int) song.patterns.size() - 1, liveCur.load());
    if (deckX > 0.0f && ! song.orderB.empty()) return mixing() && deckCur >= 0 ? kDeckPat : deckPattern (deckX < 0.5f ? 0 : 1, deckX < 0.5f ? orderPos : deckPosB);
    return juce::jlimit (0, (int) song.patterns.size() - 1, song.order[(size_t) orderPos]);
}

void Engine::stop()
{
    const juce::ScopedLock sl (song.lock);
    playing = false; counting = false;
    curPat = -1;
    for (auto& c : clipVoice) endClip (c);
    if (sessionMode.load()) sessEndRow = sessGlobalRow.load();
    sessionMode = false; sessReset();
    for (auto& tv : fzv) for (auto& v : tv) if (v.on) v.fading = true;   // frozen slices stop with the transport (they only ring out when the song ends by itself)
    for (int t = 0; t < kMaxTracks; ++t) releaseTrack (t, false);
    for (auto& v : voices) if (v.active && v.preview && v.gate && ! drumRings (v)) beginRelease (v, false);
    resetFx (false);
    releasePreviewPlugins (-1, 0, true);
    hwPanic();
    for (int i = 0; i < kMaxInstruments; ++i)
        if (instPlugin[i]) // belt and braces against stuck notes: all-notes-off on every channel
            for (int ch = 1; ch <= 16; ++ch) instMidi[(size_t) i].addEvent (juce::MidiMessage::allNotesOff (ch), 0);
}

void Engine::previewNote (int track, int inst, int note, float vol)
{
    const juce::ScopedLock sl (song.lock);
    if (track < 0 || track >= kMaxTracks) return;
    previewOffLocked (track, note);       // a repeated key re-triggers instead of stacking
    startVoice (track, inst, note, vol, 0, 0, true);
}

void Engine::previewPad (int track, int inst, int pad, float vol)
{
    const juce::ScopedLock sl (song.lock);
    if (track < 0 || track >= kMaxTracks || pad < 0 || pad >= drum::kPads) return;
    auditionPad = pad;
    startVoice (track, inst, 48 + pad, vol, 0, 0, true);
    auditionPad = -1;
}

void Engine::previewOff (int track, int note)
{
    const juce::ScopedLock sl (song.lock);
    previewOffLocked (track, note);
}

void Engine::previewExpression (int track, int note, double bendSemis, float filterOct, float ampMul)
{
    const juce::ScopedLock sl (song.lock);
    const double mul = std::exp2 (bendSemis / 12.0);
    for (auto& v : voices)
        if (v.active && v.preview && v.gate && v.track == track && v.note == note)
        {
            v.mpeBend = mul; v.mpeFilt = filterOct; v.mpeAmp = ampMul;
        }
}

// Aftertouch to the plug-in or the hardware behind an instrument: 1 = of the channel, 2 = of one note
void Engine::sendPressure (int inst, int chan, int note, int val, int out)
{
    if (inst < 0 || inst >= kMaxInstruments || inst >= (int) song.instruments.size() || out < 1) return;
    val = juce::jlimit (0, 127, val); note = juce::jlimit (0, 127, note);
    const auto& in = song.instruments[(size_t) inst];
    if (instPlugin[inst] != nullptr) instMidi[(size_t) inst].addEvent (out == 2 ? juce::MidiMessage::aftertouchChange (chan, note, val) : juce::MidiMessage::channelPressureChange (chan, val), 0);
    else if (hw != nullptr && in.type == Instrument::Hardware && in.hwPort.isNotEmpty())
    {
        if (out == 2) hw->send (in.hwPort, 0xA0 | ((chan - 1) & 15), note, val, 3, hwWall (in));
        else hw->send (in.hwPort, 0xD0 | ((chan - 1) & 15), val, 0, 2, hwWall (in));
    }
}

// One live note's pressure changed. Aftertouch of the channel is the note that is pushed deepest there.
template <typename Held> void Engine::pressLive (Held& notes, typename Held::value_type& n, int val, int out, int key)
{
    if (n.press == val) return;
    auto top = [&] { int m = 0; for (auto& o : notes) if (o.inst == n.inst && o.chan == n.chan && o.pressOut == 1) m = juce::jmax (m, o.press); return m; };
    const int was = top();
    n.press = val; n.pressOut = out;
    if (out == 2) sendPressure (n.inst, n.chan, key, val, 2);
    else if (const int now = top(); now != was) sendPressure (n.inst, n.chan, 0, now, 1);
}

void Engine::previewPressure (int track, int note, float filterOct, float ampMul, float pressure, int out)
{
    const juce::ScopedLock sl (song.lock);
    for (auto& v : voices)
        if (v.active && v.preview && v.gate && v.track == track && v.note == note && (v.mpeFiltTo != filterOct || v.mpeAmpTo != ampMul))
        {
            v.mpeFiltTo = filterOct; v.mpeAmpTo = ampMul; v.mpeGlide = true;
        }
    if (out < 1) return;
    const int val = juce::jlimit (0, 127, juce::roundToInt (pressure * 127.0f));
    for (auto& pn : previewNotes) if (pn.inst >= 0 && pn.track == track && pn.note == note) pressLive (previewNotes, pn, val, out, pn.note);
    const double now = juce::Time::getMillisecondCounterHiRes();
    for (auto& h : hwPrev)
        if (h.inst >= 0 && h.track == track && h.note == note && h.press != val && (now - h.pressAt > 12.0 || val == 0))   // (a MIDI cable carries a thousand messages a second, for all the notes together)
        { h.pressAt = now; pressLive (hwPrev, h, val, out, h.sent); }
}

bool Engine::previewMpeOff (int track, int note)
{
    const juce::ScopedLock sl (song.lock);
    for (auto& v : voices)
        if (v.active && v.preview && v.gate && v.track == track && v.note == note && v.inst >= 0 && v.inst < (int) song.instruments.size())
            return song.instruments[(size_t) v.inst].type == Instrument::Synth && song.instruments[(size_t) v.inst].mpeOff != 0;
    return false;
}

// The pitch wheel range of the synth that plays a held keyboard note (its Play page); 0 = none set (the range of the configuration), or no such note
int Engine::previewBendRange (int track, int note)
{
    const juce::ScopedLock sl (song.lock);
    for (auto& v : voices)
        if (v.active && v.preview && v.gate && v.track == track && v.note == note && v.inst >= 0 && v.inst < (int) song.instruments.size())
            return song.instruments[(size_t) v.inst].type == Instrument::Synth ? juce::roundToInt (song.instruments[(size_t) v.inst].bendRange) : 0;
    return 0;
}

void Engine::previewMidi (int track, int note, const juce::MidiMessage& m)
{
    const juce::ScopedLock sl (song.lock);
    for (auto& pn : previewNotes)
        if (pn.inst >= 0 && pn.track == track && pn.note == note) instMidi[(size_t) pn.inst].addEvent (m, 0);
}

void Engine::previewMidiAll (const juce::MidiMessage& m)
{
    const juce::ScopedLock sl (song.lock);
    bool done[kMaxInstruments] {};
    for (auto& pn : previewNotes)
        if (pn.inst >= 0 && ! done[pn.inst]) { done[pn.inst] = true; instMidi[(size_t) pn.inst].addEvent (m, 0); }
}

void Engine::liveController (int track, int inst, int status, int num, int value)
{
    const juce::ScopedLock sl (song.lock);
    if (track < 0 || track >= kMaxTracks) return;
    const int own = (song.leaderOf (juce::jmin (track, song.numTracks - 1)) % 16) + 1;
    auto msg = [&] (int chan) { return status == 0xD0 ? juce::MidiMessage::channelPressureChange (chan, value) : juce::MidiMessage::controllerEvent (chan, num, value); };
    const bool pedal = status == 0xB0 && num >= 64 && num <= 69;
    std::vector<std::pair<int, int>> done;
    auto plug = [&] (int i, int chan)
    {
        if (i < 0 || i >= kMaxInstruments || instPlugin[i] == nullptr || std::find (done.begin(), done.end(), std::make_pair (i, chan)) != done.end()) return;
        done.push_back ({ i, chan }); instMidi[(size_t) i].addEvent (msg (chan), 0);
        if (pedal && value >= 64 && pedalsDown.size() < 64) { const std::array<int, 3> k { i, chan, num }; if (std::find (pedalsDown.begin(), pedalsDown.end(), k) == pedalsDown.end()) pedalsDown.push_back (k); }
    };
    plug (inst, own);
    for (auto& pn : previewNotes) if (pn.inst >= 0) plug (pn.inst, pn.chan);
    if (pedal && value < 64)   // the pedal comes up: also for the plug-ins that were played when it went down
        for (size_t k = pedalsDown.size(); k-- > 0;) if (pedalsDown[k][2] == num) { plug (pedalsDown[k][0], pedalsDown[k][1]); pedalsDown.erase (pedalsDown.begin() + (long long) k); }
    if (hw == nullptr || status != 0xB0) return;
    std::vector<std::pair<int, int>> sent;
    auto hard = [&] (int i, int chan)
    {
        if (i < 0 || i >= (int) song.instruments.size() || song.instruments[(size_t) i].type != Instrument::Hardware || song.instruments[(size_t) i].hwPort.isEmpty()) return;
        if (std::find (sent.begin(), sent.end(), std::make_pair (i, chan)) != sent.end()) return;
        sent.push_back ({ i, chan }); hw->cc (song.instruments[(size_t) i].hwPort, chan, num, value, hwWall (song.instruments[(size_t) i]));
    };
    if (inst >= 0 && inst < (int) song.instruments.size()) { const auto& in = song.instruments[(size_t) inst]; hard (inst, in.hwChanMode == 1 ? own : juce::jlimit (1, 16, in.hwChan)); }
    for (auto& h : hwPrev) if (h.inst >= 0) hard (h.inst, h.chan);
}

// The Mod wheel lanes for the plug-ins and the hardware that play on the tracks: CC 1 when it changed (called with the lock held, wherever the lanes were read)
void Engine::sendWheels()
{
    for (int t = 0; t < song.numTracks; ++t)
    {
        const int v = wheelOn ? juce::roundToInt (effWheel[t] * 127.0f) : 0;
        if (v == wheelSent[t] || song.tracks[t].joined) continue;
        wheelSent[t] = v;
        int inst = song.tracks[t].inst;
        for (int c = t; c < song.numTracks && (c == t || song.tracks[c].joined); ++c) { if (pluginNote[c].inst >= 0) inst = pluginNote[c].inst; else if (hwNote[c].inst >= 0) inst = hwNote[c].inst; }
        if (inst < 0 || inst >= kMaxInstruments || inst >= (int) song.instruments.size()) continue;
        const int own = (t % 16) + 1; const auto& in = song.instruments[(size_t) inst];
        if (instPlugin[inst] != nullptr) instMidi[(size_t) inst].addEvent (juce::MidiMessage::controllerEvent (own, 1, v), 0);
        else if (hw != nullptr && in.type == Instrument::Hardware && in.hwPort.isNotEmpty()) hw->cc (in.hwPort, in.hwChanMode == 1 ? own : juce::jlimit (1, 16, in.hwChan), 1, v, hwWall (in));
    }
}

// The pressure lanes of the pattern for the plug-ins and the hardware (0.3.269): only in a song whose pressure was recorded for them. Called where the wheels are sent, with the lock held.
void Engine::sendPressures()
{
    if (song.pressOut == 0 && ! pressSent) return;
    const int nt = song.numTracks;
    auto held = [&] (int t) { PressTold p; if (pluginNote[t].inst >= 0) { p.inst = pluginNote[t].inst; p.note = pluginNote[t].note; p.chan = pluginNote[t].chan; }
                              else if (hwNote[t].inst >= 0) { p.inst = hwNote[t].inst; p.note = hwNote[t].sent; p.chan = hwNote[t].chan; } return p; };
    auto same = [] (const PressTold& a, const PressTold& b) { return a.inst == b.inst && a.chan == b.chan; };
    auto channel = [&] (const PressTold& who) { int m = 0; for (int c = 0; c < nt; ++c) if (pressTold[c].out == 1 && pressTold[c].inst >= 0 && same (pressTold[c], who)) m = juce::jmax (m, pressTold[c].val); return m; };
    bool any = false;
    for (int t = 0; t < nt; ++t)
    {
        auto& was = pressTold[t];
        auto now = held (t);
        now.out = song.pressOut;
        now.val = now.inst >= 0 && now.out > 0 && (effMpeOn[t] & 2) ? juce::jlimit (0, 127, juce::roundToInt (effMpe[t][1] * 127.0f)) : 0;
        const bool other = was.inst >= 0 && was.val > 0 && (! same (was, now) || was.note != now.note || was.out != now.out);
        if (other)   // the note it was for is over
        {
            const auto old = was; const int m0 = old.out == 1 ? channel (old) : 0;
            was = PressTold {};
            if (old.out == 2) sendPressure (old.inst, old.chan, old.note, 0, 2);
            else if (const int m = channel (old); m != m0) sendPressure (old.inst, old.chan, 0, m, 1);
        }
        if (now.val != was.val)
        {
            const int m0 = now.out == 1 ? channel (now) : 0;
            was = now;
            if (now.out == 2) sendPressure (now.inst, now.chan, now.note, now.val, 2);
            else if (const int m = channel (now); m != m0) sendPressure (now.inst, now.chan, 0, m, 1);
        }
        else if (now.inst < 0) was = PressTold {};
        any = any || was.val > 0;
    }
    pressSent = any;
}

void Engine::previewAllOff()
{
    const juce::ScopedLock sl (song.lock);
    for (auto& v : voices)
        if (v.active && v.preview && v.gate && ! drumRings (v)) beginRelease (v, false);
    releasePreviewPlugins (-1, 0, true);
}

void Engine::previewOffLocked (int track, int note)
{
    for (auto& v : voices)
        if (v.active && v.preview && v.gate && v.track == track && v.note == note && ! drumRings (v))
            beginRelease (v, false);
    releasePreviewPlugins (track, note, false);
}

void Engine::releasePreviewPlugins (int track, int note, bool anyNote)
{
    for (auto& hp : hwPrev)
        if (hp.inst >= 0 && (anyNote || (hp.track == track && hp.note == note))) { if (hp.press > 0) pressLive (hwPrev, hp, 0, hp.pressOut, hp.sent); hwRelease (hp); hp = HwHeld {}; }
    for (auto& pn : previewNotes)
        if (pn.inst >= 0 && (anyNote || (pn.track == track && pn.note == note)))
        {
            if (pn.press > 0) pressLive (previewNotes, pn, 0, pn.pressOut, pn.note);   // (0.3.269: no pressure stays behind)
            instMidi[(size_t) pn.inst].addEvent (juce::MidiMessage::noteOff (pn.chan, pn.note), 0);
            pn = PreviewNote {};
        }
}

void Engine::beginRelease (Voice& v, bool fast)
{
    float rel = fast ? 0.004f : 0.05f;
    float heard = v.level;
    if (v.inst >= 0 && v.inst < (int) song.instruments.size())
    {
        const auto& snd = soundOf (v);   // (a Layers voice lets go with the release of its own sound)
        if (! fast) rel = snd.release * (snd.type == Instrument::Synth ? envKeyMul (snd, v.note) : 1.0f);
        heard = envOutput (snd, v.stage, v.level, v.relRaw, v.relOut, v.relFast);
    }
    v.relOut = heard; v.relRaw = v.level;
    v.gate = false;
    v.stage = 3;
    v.relFast = fast;
    v.relStep = v.level / (float) (juce::jmax (rel, 0.002f) * sr * osNow);
}

void Engine::releaseTrack (int t, bool fast)
{
    if (auto& hn = hwNote[t]; hn.inst >= 0) { hwRelease (hn); hn = HwHeld {}; }
    if (auto& pn = pluginNote[t]; pn.inst >= 0)
    {
        instMidi[(size_t) pn.inst].addEvent (juce::MidiMessage::noteOff (pn.chan, pn.note), 0);
        pn.inst = -1;
    }
    for (auto& v : voices)
        if (v.active && v.track == t && v.gate && ! v.preview && ! drumRings (v))   // (a drum hit rings out: a new note or a note off does not stop it)
            beginRelease (v, fast);
}

bool Engine::drumRings (const Voice& v) const
{
    if (v.drPad < 0 || v.drPad >= drum::kPads || v.inst < 0 || v.inst >= (int) song.instruments.size()) return false;
    const auto& in = song.instruments[(size_t) v.inst];
    return in.type == Instrument::Synth && in.engine == 8 && in.dPads[(size_t) v.drPad].gate == 0;
}

void Engine::startVoiceEx (int t, int ii, int note, float vol, char fx, int fxVal, bool preview, int delaySamples, int cutSamples, bool keep)
{
    if (ii < 0 || ii >= (int) song.instruments.size()) return;
    const auto& in = song.instruments[(size_t) ii];
    if (in.type == Instrument::Sampler && in.sample.getNumSamples() == 0 && ! (in.zones && ! in.zones->empty())) return;

    // The Play page of a synth: a note of this instrument on this lane that is still held when the new one starts decides what mono, legato,
    // the voice limit and "glide: legato only" do. The defaults (poly, no limit, glide always) take none of these paths.
    bool wasHeld = false;
    const bool drumKit = in.type == Instrument::Synth && in.engine == 8;   // the drum synth (0.3.271): every pad a voice of its own, always polyphonic
    const bool padAudition = drumKit && preview && auditionPad >= 0;   // (previewPad: that pad, as it is built)
    const int drPad = drumKit ? (padAudition ? auditionPad : in.dkMode == 1 ? juce::jlimit (0, drum::kPads - 1, in.dkPad) : drum::padOf (note)) : -1;
    if (in.type == Instrument::Synth && ! drumKit && t >= 0 && t < kMaxTracks)
    {
        auto heldBy = [&] (const Voice& x) { return x.active && x.gate && x.track == t && x.inst == ii && x.preview == preview; };
        for (auto& x : voices) if (heldBy (x)) { wasHeld = true; break; }
        if (in.playMode == 2 && ! keep && wasHeld)   // legato: the held voice takes the new pitch, its envelopes carry on (no new attack)
        {
            Voice* h = nullptr;
            for (auto& x : voices) if (heldBy (x) && ! x.fol && x.delayLeft == 0 && (h == nullptr || x.id > h->id)) h = &x;
            if (h != nullptr)
            {
                const double ns = 440.0 * std::pow (2.0, (song.tuning.semis (note) - 9.0) / 12.0) / sr;
                const NoteCmd nc = preview ? NoteCmd {} : fxc::decode (fx, fxVal, mem[t], ticksNow());
                forGroup (*h, [&] (Voice& m)   // (every voice of a Layers note: each one with the glide and the detune of its own sound)
                {
                    const auto& snd = soundOf (m);
                    if (snd.glide > 0.0f && m.step > 0.0) m.glideLog += std::log2 (m.step / ns);   // keeps sounding where it was, then glides over
                    m.step = ns;
                    m.note = note;
                    if (snd.detuneRand > 0.0f)
                    {
                        m.rng ^= m.rng << 13; m.rng ^= m.rng >> 17; m.rng ^= m.rng << 5;
                        m.step *= std::exp2 ((double) snd.detuneRand * ((double) (m.rng & 0xffffff) / 8388608.0 - 1.0) / 1200.0);
                    }
                    m.vol = juce::jmax (vol, 1.0f / 64.0f); m.vbase = juce::jmax (1.0f, vol * 64.0f); m.vcur = vol * 64.0f; m.fxAmp = m.fxAmpS = m.vcur / m.vbase;
                    if (! preview) applyCmd (m, nc, tickLenNow(), false);
                    if (cutSamples > 0) m.cutLeft = m.cutLeft > 0 ? juce::jmin (m.cutLeft, cutSamples) : cutSamples;
                });
                glideStep[t] = ns;
                return;
            }
        }
        if (in.playMode == 1 && (preview || keep))   // mono: one note at a time (the tracker lane already is: a new note ends the old one)
            for (auto& x : voices) if (heldBy (x)) beginRelease (x, true);
        if (in.playVoices > 0)                       // a voice limit: the oldest held notes make room (a Layers note counts once)
            for (int guard = 0; guard < (int) voices.size(); ++guard)
            {
                int cnt = 0; Voice* oldest = nullptr;
                for (auto& x : voices) if (heldBy (x) && ! x.fol) { ++cnt; if (oldest == nullptr || x.id < oldest->id) oldest = &x; }
                if (cnt < in.playVoices || oldest == nullptr) break;
                forGroup (*oldest, [&] (Voice& m) { if (m.gate) beginRelease (m, true); });
            }
    }
    if (in.type == Instrument::Sampler && (in.smpMono != 0 || in.chokeGroup > 0))   // (0.3.216) mono: the notes of this sampler that still sound end; a choke group: those of every sampler in it
        for (auto& x : voices)
        {
            if (! x.active || x.inst < 0 || x.inst >= (int) song.instruments.size() || (x.stage == 3 && x.relFast)) continue;
            const auto& xi = song.instruments[(size_t) x.inst];
            if ((in.smpMono != 0 && x.inst == ii) || (in.chokeGroup > 0 && xi.type == Instrument::Sampler && xi.chokeGroup == in.chokeGroup)) beginRelease (x, true);
        }
    if (drumKit)   // a pad stops its own last hit (unless its hits overlap) and the pads of its choke group, on every track
    {
        const auto& pd = in.dPads[(size_t) drPad];
        for (auto& x : voices)
        {
            if (! x.active || x.inst != ii || x.drPad < 0 || x.drPad >= drum::kPads || (x.stage == 3 && x.relFast)) continue;
            const auto& xp = in.dPads[(size_t) x.drPad];
            if ((x.drPad == drPad && pd.poly == 0) || (pd.choke > 0 && xp.choke == pd.choke && (x.drPad != drPad || pd.poly == 0))) beginRelease (x, true);
        }
    }
    if (! preview && ! keep) releaseTrack (t, true);
    if (in.type == Instrument::Hardware)
    {
        char hf = fx; int hv = fxVal;
        fxc::toHardware (hf, hv, ticksNow());   // (the MIDI note understands pan, delay, cut and retrigger)
        startHardwareNote (t, ii, note, vol, hf, hv, preview);
        return;
    }
    if (in.type == Instrument::Plugin)
    {
        if (preview) startPluginPreview (t, ii, note, vol);
        else startPluginNote (t, ii, note, vol);
        return;
    }

    // A Layers instrument (engine 5) starts one voice per layer that is on; every other instrument one voice.
    const bool layered = in.type == Instrument::Synth && in.engine == 5;
    int ks[Instrument::kLayers] {}, nk = 0;
    if (layered)
    {
        for (int k = 0; k < Instrument::kLayers; ++k) if (in.lyMode[k] != 0 && in.lySnd[(size_t) k] != nullptr) ks[nk++] = k;
        if (nk == 0) return;   // (no layer is on: the note is silent)
    }
    auto grab = [this]
    {
        Voice* x = nullptr;
        for (auto& y : voices)
            if (! y.active) { x = &y; break; }
        if (x == nullptr)
        {
            x = &voices[0];
            for (auto& y : voices)
                if (y.id < x->id) x = &y;
        }
        return x;
    };
    Voice* v = grab();
    const double prevGlide = t >= 0 && t < kMaxTracks ? glideStep[t] : 0.0;   // (the pitch the track's last note had: the notes glide from there)

    *v = Voice {};
    v->active = true;
    if (! preview) ++voicesStarted;
    v->preview = preview;
    v->id = nextVoiceId++;
    v->track = t;
    v->inst = ii;
    v->note = note;
    if (layered) { v->lyIdx = ks[0]; v->grp = v->id; }
    v->vol = juce::jmax (vol, 1.0f / 64.0f);   // (a note that starts silent can still be slid up: the gain of the volume commands is vcur / vbase)
    v->vbase = juce::jmax (1.0f, vol * 64.0f);
    v->vcur = vol * 64.0f;
    v->fxAmp = v->fxAmpS = v->vcur / v->vbase;

    if (in.type == Instrument::Synth)
    {
        v->step = 440.0 * std::pow (2.0, (song.tuning.semis (note) - 9.0) / 12.0) / sr;   // (note 60 = middle C = 9 semitones below A 440, in every tuning)
        if (t >= 0 && t < kMaxTracks)
        {
            if (! layered && ! drumKit && in.glide > 0.0f && glideStep[t] > 0.0 && (in.glideMode == 0 || wasHeld)) v->glideLog = std::log2 (glideStep[t] / v->step);   // start at the previous note's pitch (glide mode "legato only": when that note was still held)
            glideStep[t] = v->step;
        }
    }
    else
        v->step = std::pow (2.0, (song.tuning.semis (note) - song.tuning.semis (in.rootNote) + (double) in.smpFine / 100.0) / 12.0) * in.sampleRate / sr;   // (smpFine: 0.3.216)
    if (drumKit)   // the pitch of the hit: in a kit the octave moves it as far as the pad follows the keys (C-3 .. B-3 as built); melodic: the note itself,
    {              // in the octave nearest the pitch of the pad
        const auto& pd = in.dPads[(size_t) drPad];
        v->drPad = drPad;
        if (in.dkMode == 1 && ! padAudition)
        {
            const double hz = v->step * sr, hz48 = 440.0 * std::pow (2.0, (song.tuning.semis (48) - 9.0) / 12.0);
            const double oct = std::round (std::log2 ((double) pd.tFreq / hz48));
            v->drSemis = (float) (12.0 * std::log2 (hz * std::exp2 (oct) / (double) pd.tFreq));
        }
        else v->drSemis = padAudition ? 0.0f : pd.keyTrack * 12.0f * (float) ((note < 0 ? note - 11 : note) / 12 - 4);
    }

    if (in.type == Instrument::Sampler && in.zones && ! in.zones->empty())   // multisample: the zone for this key and velocity (the nearest one when none covers it)
    {
        const auto& zs = *in.zones;
        const int vel = juce::jlimit (1, 127, juce::roundToInt (vol * 127.0f));
        int best = -1, bestD = 1 << 30;
        for (int k = 0; k < (int) zs.size(); ++k)
        {
            const auto& z = zs[(size_t) k];
            if (z.sample.getNumSamples() < 2) continue;
            const int dk = note < z.keyLo ? z.keyLo - note : note > z.keyHi ? note - z.keyHi : 0;
            const int dv = vel < z.velLo ? z.velLo - vel : vel > z.velHi ? vel - z.velHi : 0;
            const int d = dk * 256 + dv;
            if (d < bestD) { bestD = d; best = k; }
        }
        if (best < 0) { v->active = false; return; }
        const auto& z = zs[(size_t) best];
        v->zone = best;
        v->step = std::pow (2.0, (song.tuning.semis (note) - song.tuning.semis (z.root) + z.tuneCents / 100.0) / 12.0) * z.sampleRate / sr;
    }
    if (in.type == Instrument::Sampler && ! in.slices.empty()) // slice mode: the key picks the slice, played at its original pitch
    {
        const int idx = note - in.rootNote;
        if (idx < 0 || idx >= (int) in.slices.size()) { v->active = false; return; }
        v->step = in.sampleRate / sr;
        v->pos = v->startPos = (double) juce::jmax (0, in.slices[(size_t) idx]);
        v->endPos = idx + 1 < (int) in.slices.size() && in.sliceRunOn == 0 ? (double) in.slices[(size_t) idx + 1] : 0.0;   // (0.3.217: Runs on: no end)
    }
    else if (in.type == Instrument::Sampler && ! (in.zones && ! in.zones->empty()) && (in.smpStart > 0 || in.smpVelStart > 0.0f))   // (0.3.216) the start point, later for softer notes
    {
        const double late = (double) in.smpVelStart * 0.001 * in.sampleRate * (1.0 - (double) juce::jlimit (0.0f, 1.0f, vol));
        v->pos = v->startPos = juce::jlimit (0.0, (double) juce::jmax (0, in.sample.getNumSamples() - 2), (double) in.smpStart + late);
    }

    setVoicePan (*v, 0.0f);
    if (in.type == Instrument::Sampler && (in.smpPanOn != 0 || song.trackerFx != 0))   // (0.3.267)
    {
        const int ld = t >= 0 && t < kMaxTracks && ! preview ? song.leaderOf (t) : -1;
        setVoicePan (*v, in.smpPanOn != 0 ? in.smpPan : ld >= 0 ? lanePan[ld] : 0.0f);
        if (ld >= 0) lanePan[ld] = v->pan;
    }
    {
        fxc::ChanMem scratch;   // (a preview note has no track memory)
        const NoteCmd nc = fxc::decode (fx, fxVal, t >= 0 && t < kMaxTracks ? mem[t] : scratch, ticksNow());
        applyCmd (*v, nc, tickLenNow(), true);
    }
    if (v->cutLeft > 0) v->cutLeft += v->delayLeft;
    if (delaySamples > 0) { v->delayLeft += delaySamples; if (v->cutLeft > 0) v->cutLeft += delaySamples; }
    if (cutSamples > 0) { const int c = v->delayLeft + cutSamples; v->cutLeft = v->cutLeft > 0 ? juce::jmin (v->cutLeft, c) : c; }

    // what depends on the sound the voice plays (the instrument, or the sound of its layer): the envelope start, the random detune, the unison phases
    auto initSound = [&] (Voice& x, const Instrument& snd, int layer)
    {
        x.stage = snd.attack <= 0.0f ? 1 : 0;
        x.level = snd.attack <= 0.0f ? 1.0f : 0.0f;
        x.rng = 2463534242u ^ (unsigned) (x.id * 2654435761ull);
        if (x.fol && layer > 0) x.rng ^= (unsigned) layer * 0x9E3779B1u;   // (the other layers of a note draw their own random numbers; the first one draws what a voice of its engine draws)
        if (x.rng == 0) x.rng = 1;
        if (layer >= 0)
        {
            x.lyMul = in.lyTune[layer] != 0.0f ? std::exp2 ((double) in.lyTune[layer] / 12.0) : 1.0;
            if (snd.glide > 0.0f && prevGlide > 0.0 && x.step > 0.0 && (snd.glideMode == 0 || wasHeld)) x.glideLog = std::log2 (prevGlide / x.step);   // (the glide of the layer's own sound)
        }
        if (snd.type == Instrument::Synth && snd.detuneRand > 0.0f)   // every note a little out of tune, like an analogue synth
        {
            x.rng ^= x.rng << 13; x.rng ^= x.rng >> 17; x.rng ^= x.rng << 5;
            x.step *= std::exp2 ((double) snd.detuneRand * ((double) (x.rng & 0xffffff) / 8388608.0 - 1.0) / 1200.0);
        }
        for (int k = 1; k < 8; ++k) x.uph[k] = (double) k / 8.0;
        for (int k = 8; k < 16; ++k) x.uph[k] = ((double) (k - 8) + 0.5) / 8.0;
        for (int k = 0; k < 16; ++k) x.ouph[k] = x.uph[k];   // (the oscillator layer of the old Layers engine)
    };
    if (! layered) { initSound (*v, in, -1); return; }
    for (int j = 1; j < nk; ++j)   // the other layers: the same note (the pitch, volume, pan, delay and cut it starts with), each one playing its own sound
    {
        Voice* f = grab();
        *f = *v;
        f->fol = true; f->lyIdx = ks[j];
    }
    for (auto& x : voices)
        if (x.active && x.lyIdx >= 0 && x.grp == v->grp) initSound (x, soundOf (x), x.lyIdx);
}

//==============================================================================
// FastTracker-style effects (FxCmd.h). A command acts on the voice of its track: the row it stands on sets it up (applyCmd, tick 0), the ticks
// that follow carry on (onTick: 1 .. ticks - 1). What only lasts for a row (slide, arpeggio, vibrato, tremolo, retrigger) is reset at the next row.
Engine::Voice* Engine::trackVoice (int t)
{
    Voice* best = nullptr;
    for (auto& v : voices)
        if (v.active && ! v.preview && v.gate && ! v.fol && v.track == t && (best == nullptr || v.id > best->id)) best = &v;
    return best;
}

void Engine::setVoicePan (Voice& v, float pan)
{
    v.pan = juce::jlimit (-1.0f, 1.0f, pan);
    const float ang = (v.pan + 1.0f) * MathConstants<float>::pi * 0.25f;
    v.gl = std::cos (ang) * MathConstants<float>::sqrt2;
    v.gr = std::sin (ang) * MathConstants<float>::sqrt2;
}

// -1..1 for a position of 0..255 in the cycle
static double fxWave (int kind, int pos)
{
    pos &= 255;
    switch (kind & 3)
    {
        case 1: return 1.0 - 2.0 * pos / 256.0;           // ramp down
        case 2: return pos < 128 ? 1.0 : -1.0;            // square
        default: return std::sin (6.283185307179586 * pos / 256.0);
    }
}

// How far the vibrato and tremolo waves move at a tick, per step of their speed: 1 as always; with Song::trackerFx 4, as in FastTracker 2 (which leaves the first tick
// of a row out; Impulse Tracker does not)
int Engine::fxWaveStep (const Voice& v) const { return song.trackerFx == 0 ? 1 : song.trackerFx == 1 && v.tickIdx == 0 ? 0 : 4; }

void Engine::vibStep (Voice& v)
{
    const int kind = v.track >= 0 && v.track < kMaxTracks ? mem[v.track].vibWave : 0;
    v.fxMul = std::exp2 (fxWave (kind, v.vibPos) * v.tc.vibDepth / 8.0 / 12.0);   // (depth 15 = +-1.9 semitones, as in FastTracker 2)
    v.vibPos = (v.vibPos + v.tc.vibSpeed * fxWaveStep (v)) & 255;
}

void Engine::tremStep (Voice& v)
{
    const int kind = v.track >= 0 && v.track < kMaxTracks ? mem[v.track].tremWave : 0;
    const float d = (float) (fxWave (kind, v.tremPos) * v.tc.tremDepth * 4.0);   // (depth 15 swings nearly the whole 0..64)
    v.fxAmp = juce::jlimit (0.0f, 64.0f, v.vcur + d) / v.vbase;
    v.tremPos = (v.tremPos + v.tc.tremSpeed * fxWaveStep (v)) & 255;
}

void Engine::portaTick (Voice& v)
{
    if (! v.portaOn) return;
    const double step = v.tc.speed / 16.0 / 12.0;   // octaves per tick
    double cur = std::log2 (v.pitchMul);
    const double d = v.portaTarget - cur;
    if (std::abs (d) <= step) { cur = v.portaTarget; v.portaOn = false; }
    else cur += d > 0.0 ? step : -step;
    v.pitchMul = std::exp2 (cur);
    const bool gl = v.track >= 0 && v.track < kMaxTracks && mem[v.track].gliss;
    v.fxMul = gl ? std::exp2 (std::round (cur * 12.0) / 12.0 - cur) : 1.0;   // glissando: what is played steps from semitone to semitone
}

bool Engine::startPorta (int t, int note)
{
    auto* v = trackVoice (t);
    if (v == nullptr) return false;
    const double target = (song.tuning.semis (note) - song.tuning.semis (v->note)) / 12.0;
    forGroup (*v, [&] (Voice& x) { x.portaTarget = target; x.portaOn = true; });
    return true;
}

// fresh: the voice was started by the cell that holds the command (the delay and the offset only mean something then)
void Engine::applyCmd (Voice& v, const NoteCmd& n, int tickLen, bool fresh)
{
    const int ticks = ticksNow();
    const double spr = samplesPerRow();
    const auto& in = soundOf (v);

    v.tc = n;
    v.slideRate = 1.0; v.arpMul = 1.0; v.retrigTicks = 0; v.fxMul = 1.0; v.tickLen = 0;   // what lasted for the row before is over
    if (song.trackerFx != 0) v.tickIdx = 0;
    v.fxAmp = v.vcur / v.vbase;

    if (fresh && n.delay > 0) v.delayLeft = tickLen * n.delay;
    if (fresh && n.offset >= 0 && in.type == Instrument::Sampler) v.pos = v.startPos = n.offset * 256.0;
    if (n.pan >= 0) setVoicePan (v, (n.pan - 128) / 128.0f);
    if (n.pan >= 0 && song.trackerFx != 0 && ! v.preview && v.track >= 0 && v.track < kMaxTracks) lanePan[song.leaderOf (v.track)] = v.pan;
    if (n.volume >= 0)
    {
        const float c = (float) n.volume;
        if (fresh) { v.vol = juce::jmax (1.0f / 64.0f, c / 64.0f); v.vbase = juce::jmax (1.0f, c); }
        v.vcur = c;
        v.fxAmp = v.vcur / v.vbase;
    }
    if (n.fineVol != 0) { v.vcur = juce::jlimit (0.0f, 64.0f, v.vcur + (float) n.fineVol); v.fxAmp = v.vcur / v.vbase; }
    if (n.shift != 0.0) v.pitchMul *= std::exp2 (n.shift / 12.0);
    if (fresh && n.finetune != -99) v.pitchMul *= std::exp2 (n.finetune / 8.0 / 12.0);
    if (n.envPos >= 0 && v.gate && (in.type == Instrument::Synth || in.type == Instrument::Sampler))   // jump into the envelope
    {
        const double sec = (double) n.envPos * tickLen / sr, a = in.attack, d = juce::jmax (0.001f, in.decay);
        if (sec < a) { v.stage = 0; v.level = (float) (sec / a); }
        else if (sec < a + d) { v.stage = 1; v.level = (float) (1.0 - (sec - a) / d * (1.0 - in.sustain)); }
        else { v.stage = 2; v.level = in.sustain; }
    }
    auto cutAfter = [&] (int samples)
    {
        samples = juce::jmax (1, samples);
        v.cutLeft = v.cutLeft > 0 ? juce::jmin (v.cutLeft, samples) : samples;
    };
    if (n.cutRows >= 0.0) cutAfter ((int) (spr * n.cutRows));
    if (n.keyOff >= 0 && n.keyOff < ticks) { cutAfter (tickLen * n.keyOff); v.cutSoft = n.cutRows < 0.0; }

    switch (n.tick)
    {
        case '1': case '2': if (song.trackerFx == 0) v.slideRate = std::pow (2.0, (n.tick == '1' ? 1.0 : -1.0) * (n.speed / 16.0) / 12.0 / tickLen); break;
        case '4': case '6': vibStep (v); break;
        case '7': tremStep (v); break;
        case 'R': v.retrigTicks = n.retrig; break;
        default: break;
    }
    if (n.tick != 0) { v.tickLen = tickLen; v.tickLeft = tickLen; v.tickIdx = 0; }
}

// A cell's command on the voice that is already sounding on its track (a cell that starts a note has handed it to the new voice)
void Engine::rowFx (int t, const Cell& c, bool started)
{
    if (started || t < 0 || t >= kMaxTracks) return;
    const NoteCmd n = fxc::decode (c.fx, c.fxVal, mem[t], ticksNow());   // (the memory moves on even when nothing sounds)
    if (song.trackerFx != 0)   // (0.3.267) the track keeps its pan, also when nothing sounds; a volume without a new note changes the note that sounds
    {
        if (n.pan >= 0) lanePan[song.leaderOf (t)] = (juce::jmin (255, n.pan) - 128) / 128.0f;
        if (c.vol >= 0 && c.note != kNoteOff)
            if (auto* v = trackVoice (t)) forGroup (*v, [&] (Voice& x) { x.vcur = juce::jmin (c.vol, 128) * 0.5f; x.fxAmp = x.vcur / x.vbase; });
    }
    if (auto* v = trackVoice (t)) forGroup (*v, [&] (Voice& x) { applyCmd (x, n, tickLenNow(), false); });   // (every voice of a Layers note)
}

void Engine::onTick (Voice& v)
{
    if (v.tickIdx >= ticksNow()) return;   // (the rounding of the tick length leaves a stray tick at the end of a row)
    const auto& n = v.tc;
    auto volSlide = [&]
    {
        if (n.volUp != 0) v.vcur = juce::jmin (64.0f, v.vcur + (float) n.volUp);
        else if (n.volDown != 0) v.vcur = juce::jmax (0.0f, v.vcur - (float) n.volDown);
        v.fxAmp = v.vcur / v.vbase;
    };
    switch (n.tick)
    {
        case '0': { const int ph = v.tickIdx % 3; v.arpMul = std::exp2 ((ph == 0 ? 0 : ph == 1 ? n.arpA : n.arpB) / 12.0); break; }
        case '1': case '2':
            if (song.trackerFx != 0) v.pitchMul *= std::exp2 ((n.tick == '1' ? 1.0 : -1.0) * n.speed / 192.0);   // (0.3.267: a step at every tick but the first, as the trackers do)
            v.pitchMul = juce::jlimit (1.0 / 64.0, 64.0, v.pitchMul);
            break;
        case '3': portaTick (v); break;
        case '5': portaTick (v); volSlide(); break;
        case '4': vibStep (v); break;
        case '6': vibStep (v); volSlide(); break;
        case '7': tremStep (v); break;
        case 'A': volSlide(); break;
        case 'P':
            setVoicePan (v, v.pan + (float) (n.panRight - n.panLeft) / 128.0f);
            if (song.trackerFx != 0 && ! v.preview && v.track >= 0 && v.track < kMaxTracks) lanePan[song.leaderOf (v.track)] = v.pan;
            break;
        case 'T': { const int per = n.tremorOn + n.tremorOff + 2; v.fxAmp = v.tickIdx % per <= n.tremorOn ? v.vcur / v.vbase : 0.0f; break; }
        default: break;
    }
    if (v.retrigTicks > 0 && v.gate && v.tickIdx % v.retrigTicks == 0)   // (a released note does not retrigger: before 0.3.72 it came back to life at every tick for good)
    {
        const auto& in = soundOf (v);
        v.pos = v.startPos;
        v.loopDir = 1;
        v.phase = 0.0;
        v.gate = true;
        v.stage = in.attack <= 0.0f ? 1 : 0;
        v.level = in.attack <= 0.0f ? 1.0f : 0.0f;
        v.fenv = v.penv = 1.0f;
        v.dr.started = false;   // (a hit of the drum synth starts again)
        if (n.tick == 'R' && n.retrigVol != 0)   // Rxy: the volume changes with every retrigger
        {
            float c = v.vcur;
            switch (n.retrigVol)
            {
                case 1: c -= 1; break;  case 2: c -= 2; break;  case 3: c -= 4; break;  case 4: c -= 8; break;  case 5: c -= 16; break;
                case 6: c = c * 2.0f / 3.0f; break;  case 7: c *= 0.5f; break;
                case 9: c += 1; break;  case 10: c += 2; break;  case 11: c += 4; break;  case 12: c += 8; break;  case 13: c += 16; break;
                case 14: c = c * 1.5f; break;  case 15: c *= 2.0f; break;
                default: break;
            }
            v.vcur = juce::jlimit (0.0f, 64.0f, c);
            v.fxAmp = v.vcur / v.vbase;
        }
    }
}

// 0.3.258: the rows of the matrix that move a setting by its key (any setting that can be automated). Every kKeyChunk samples the setting is moved around its value by
// what the rows left in v.mmKey (amount 1.0 = half of its range, on a log scale where the range is one, like a cutoff), the voice renders with it, and the value
// is put back: the sound keeps the value of the knob, every voice moves it with its own sources. (The song is locked while voices render.)
// The modulation wheel without a row in the matrix: vibrato of up to half a semitone at 5.6 Hz
static constexpr double kWheelVib = 6.283185307179586 * 5.6;
template <class V> static double wheelVibrato (const V& v) { return 1.0 + 0.0293 * (double) v.wheel * std::sin (v.whPh); }
static bool wheelInMatrix (const Instrument& in)
{
    for (int k = 0; k < Instrument::kMods; ++k)
        if (in.mmDst[k] != 0 && in.mmAmt[k] != 0.0f && (in.mmSrc[k] == modsys::SrcWheel || in.mmVia[k] == modsys::SrcWheel)) return true;
    return false;
}

void Engine::renderVoice (Voice& v, float* l, float* r, int n)
{
    if (v.inst < 0 || v.inst >= (int) song.instruments.size() || song.instruments[(size_t) v.inst].type != Instrument::Synth) { renderVoicePart (v, l, r, n); return; }
    {
        const auto& h = song.instruments[(size_t) v.inst];
        if ((h.engine == 5) != (v.lyIdx >= 0) || (v.lyIdx >= 0 && (v.lyIdx >= layers::kMax || h.lySnd[(size_t) v.lyIdx] == nullptr))) { renderVoicePart (v, l, r, n); return; }   // (renderVoicePart sorts these out)
    }
    auto& snd = const_cast<Instrument&> (soundOf (v));   // (a slot sound is made by make_shared<Instrument>: not a const object)
    struct KeyMod { void (*set) (Instrument&, float); float base, lo, hi; bool lg, isInt; unsigned rows; };
    KeyMod km[modsys::kRows]; int nk = 0;
    for (int k = 0; k < modsys::kRows; ++k)
    {
        const int d = snd.mmDst[k];
        if (! modsys::isKeyDst (d) || snd.mmSrc[k] <= 0 || snd.mmAmt[k] == 0.0f) continue;
        void (*set) (Instrument&, float) = nullptr; float (*get) (const Instrument&) = nullptr; float lo = 0.0f, hi = 1.0f; bool isInt = false;
        if (d >= modsys::kDstVa) { const auto& t = vaKeys(); const int i = d - modsys::kDstVa; if (i >= (int) t.size()) continue; set = t[(size_t) i].set; get = t[(size_t) i].get; lo = t[(size_t) i].lo; hi = t[(size_t) i].hi; isInt = t[(size_t) i].isInt; }
        else { const auto& t = synKeys(); const int i = d - modsys::kDstKey; if (i >= (int) t.size()) continue; set = t[(size_t) i].set; get = t[(size_t) i].get; lo = t[(size_t) i].lo; hi = t[(size_t) i].hi; isInt = t[(size_t) i].isInt; }
        if (set == nullptr || get == nullptr || ! (hi > lo)) continue;
        int e = 0; while (e < nk && km[e].set != set) ++e;   // (two rows on one setting add up)
        if (e == nk) km[nk++] = { set, get (snd), lo, hi, lo > 0.0f && hi / lo >= 20.0f, isInt, 0u };
        km[e].rows |= 1u << k;
    }
    if (nk == 0) { renderVoicePart (v, l, r, n); return; }
    constexpr int kKeyChunk = 32;
    for (int done = 0; done < n && v.active; done += kKeyChunk)
    {
        const int m = juce::jmin (kKeyChunk, n - done);
        for (int e = 0; e < nk; ++e)
        {
            float off = 0.0f;
            for (int k = 0; k < modsys::kRows; ++k) if ((km[e].rows & (1u << k)) != 0) off += v.mmKey[k];
            const auto& q = km[e];
            const float b = juce::jlimit (q.lo, q.hi, q.base);
            float nrm = q.lg ? std::log (b / q.lo) / std::log (q.hi / q.lo) : (b - q.lo) / (q.hi - q.lo);
            nrm = juce::jlimit (0.0f, 1.0f, nrm + juce::jlimit (-2.0f, 2.0f, off) * 0.5f);
            float x = q.lg ? q.lo * std::pow (q.hi / q.lo, nrm) : q.lo + (q.hi - q.lo) * nrm;
            if (q.isInt) x = (float) std::lround (x);
            q.set (snd, x);
        }
        renderVoicePart (v, l + done, r + done, m);
        for (int e = nk; --e >= 0;) km[e].set (snd, km[e].base);   // (the value of the knob comes back)
    }
}

void Engine::renderVoicePart (Voice& v, float* l, float* r, int n)
{
    const Instrument* ins = v.inst >= 0 && v.inst < (int) song.instruments.size() ? &song.instruments[(size_t) v.inst] : nullptr;
    if (ins != nullptr && ins->type == Instrument::Synth)
    {
        const bool stack = ins->engine == 5;
        if (stack && v.lyIdx < 0) { v.lyIdx = 0; v.grp = v.id; }   // (the synth got a second layer while the note sounded: it goes on as the first)
        if (stack != (v.lyIdx >= 0) || (stack && ins->lySnd[(size_t) v.lyIdx] == nullptr)) { v.active = false; return; }   // (its layer was taken away)
    }
    int f = ins != nullptr && ins->type == Instrument::Synth && ins->overs > 0 ? 1 << juce::jmin (2, ins->overs) : 1;
    if (f == 1 && v.drPad >= 0 && ins != nullptr && ins->type == Instrument::Synth && ins->engine == 8) f = 2;   // (the drum synth always: its squares, clicks and drive stay clean)
    if (song.hqSound && f == 1 && ins != nullptr && ins->type == Instrument::Synth)   // the new sound (0.3.264): what makes new harmonics runs at twice the rate at least
    {
        const auto& sd = soundOf (v);
        const int eg = sd.engine;
        const bool osc = eg == 0 || eg == 4 || eg == 5 || eg == 7;
        if (osc || sd.drive > 0.0f || sd.fltDrive > 0.0f || sd.fatWarm > 0.0f || sd.fmAmount > 0.0f || (sd.filtType != Instrument::FilterOff && sd.reso > 0.5f)) f = 2;
    }
    if (f == 1)
    {
        if (v.osTail > 0) { v.active = false; return; }   // (oversampling was switched off while the voice ran out)
        renderVoiceRaw (v, l, r, n);
        return;
    }
    const auto& taps = ovs::taps();
    for (int done = 0; done < n && v.active;)
    {
        const int m = juce::jmin (kOsBlock, n - done);
        float* bl = osBuf[0]; float* br = osBuf[1];
        std::fill_n (bl, m * f, 0.0f); std::fill_n (br, m * f, 0.0f);
        const bool ended = v.osTail > 0;
        if (! ended)
        {
            // everything the voice counts in samples goes to the higher rate and back again
            const double slide = v.slideRate;
            v.step /= f; v.relStep /= (float) f; v.delayLeft *= f; v.tickLen *= f; v.tickLeft *= f;
            if (v.cutLeft > 0) v.cutLeft *= f;
            if (slide != 1.0) v.slideRate = std::pow (slide, 1.0 / f);
            osNow = f;
            renderVoiceRaw (v, bl, br, m * f);
            osNow = 1;
            v.step *= f; v.relStep *= (float) f; v.delayLeft = (v.delayLeft + f - 1) / f; v.tickLen /= f; v.tickLeft = v.tickLen > 0 ? (v.tickLeft + f - 1) / f : v.tickLeft / f;
            if (v.cutLeft > 0) v.cutLeft = (v.cutLeft + f - 1) / f;
            v.slideRate = slide;
        }
        for (int c = 0; c < 2; ++c)
        {
            const float* x = c == 0 ? bl : br;
            float* out = (c == 0 ? l : r) + done;
            if (f == 2) for (int i = 0; i < m; ++i) out[i] += v.dec[1][c].down (x[2 * i], x[2 * i + 1], taps.last, ovs::kLast);
            else for (int i = 0; i < m; ++i)
            {
                const float a = v.dec[0][c].down (x[4 * i], x[4 * i + 1], taps.first, ovs::kFirst);
                const float b = v.dec[0][c].down (x[4 * i + 2], x[4 * i + 3], taps.first, ovs::kFirst);
                out[i] += v.dec[1][c].down (a, b, taps.last, ovs::kLast);
            }
        }
        done += m;
        if (ended) { if ((v.osTail -= m) <= 0) { v.osTail = 0; v.active = false; } }
        else if (! v.active) { v.active = true; v.gate = false; v.osTail = 48; }   // let the filters run out, so the end of the note does not click
    }
}

void Engine::renderVoiceRaw (Voice& v, float* l, float* r, int n)
{
    const double vsr = sr * osNow;   // the rate this voice renders at
    const float nzG = osNow > 1 ? std::sqrt ((float) osNow) : 1.0f;   // white noise of an oscillator keeps its level in the audible band
    if (v.inst >= (int) song.instruments.size()) { v.active = false; return; }
    const auto& in = soundOf (v);   // (a Layers voice plays the remembered sound of its engine tab)
    if (in.type == Instrument::Synth && in.engine == 4) { renderAnalog (v, in, l, r, n); return; }
    if (in.type == Instrument::Synth && in.engine == 8) { renderDrum (v, in, l, r, n); return; }
    if (v.drPad >= 0) { v.active = false; return; }   // (the instrument stopped being a drum synth while the hit rang)
    const float ekm = in.type == Instrument::Synth ? envKeyMul (in, v.note) : 1.0f;
    const float atkStep = in.attack > 0.0f ? (float) (1.0 / (in.attack * ekm * vsr)) : 1.0f;
    const float decStep = (float) ((1.0 - in.sustain) / (juce::jmax (in.decay * ekm, 0.001f) * vsr));
    const Instrument& smp = v.lyIdx >= 0 ? song.instruments[(size_t) v.inst] : in;   // (a Layers voice has no sample of its own: the granular layer reads the sample of the instrument)
    const SampleZone* zn = (v.zone >= 0 && in.zones && v.zone < (int) in.zones->size()) ? &(*in.zones)[(size_t) v.zone] : nullptr;   // multisample: the zone this voice plays
    const juce::AudioBuffer<float>& smpBuf = zn != nullptr ? zn->sample : smp.sample;
    const double srcRate = zn != nullptr ? zn->sampleRate : smp.sampleRate;
    const int lpS = zn != nullptr ? zn->loopStart : in.loopStart, lpE = zn != nullptr ? zn->loopEnd : in.loopEnd;
    const float zGain = zn != nullptr ? zn->gain : 1.0f;
    const bool hqv = song.hqSound;   // the sound of 0.3.264
    const bool stereoZone = smpBuf.getNumChannels() > 1 && (hqv || (zn != nullptr && zn->stereo));   // (a rendered stereo zone plays in stereo, and with the new sound every stereo sample; before that they were folded to mono)
    const int len = smpBuf.getNumSamples();
    const float* s0 = len > 0 ? smpBuf.getReadPointer (0) : nullptr;
    const float* s1 = smpBuf.getNumChannels() > 1 ? smpBuf.getReadPointer (1) : nullptr;
    // Tempo sync (sampler): "stretch" plays the time-stretched copy (pitch unchanged), "speed" plays the original faster / slower (pitch follows).
    // v.pos stays in frames of the original sample; adv = original frames per frame at the sync speed, sc = original frame -> frame of the buffer read.
    const float *b0 = s0, *b1 = s1;
    int blen = len;
    double adv = 1.0, sc = 1.0;
    if (in.type == Instrument::Sampler && zn == nullptr && in.bpmSync && in.sampleBpm > 20.0f && len > 1)
    {
        if (in.syncMode != 1)
        {
            if (in.synced != nullptr && in.synced->getNumSamples() > 1 && in.syncedRatio > 0.0)
            {
                b0 = in.synced->getReadPointer (0); b1 = in.synced->getNumChannels() > 1 ? in.synced->getReadPointer (1) : nullptr;
                blen = in.synced->getNumSamples();
                adv = in.syncedRatio; sc = (double) blen / (double) len;
            }
        }
        else adv = Instrument::tempoRatio (in.sampleBpm, (float) tempoNow());
    }
    const double mScale = adv * sc;   // buffer frames per original frame at the playing speed

    // synth constants for this block
    const bool syn = in.type == Instrument::Synth;
    const int nUni = syn ? juce::jlimit (1, 16, in.uniVoices) : 1;
    // Modulation matrix (0.3.125): the rows that do something, which sources they need and which destinations they move. Without any row (the default)
    // none of this runs and the sound is exactly what it was.
    namespace ms = modsys;
    struct MmRow { int src, via, dst, row; float amt; };
    MmRow mmRows[ms::kRows]; int mmN = 0; unsigned mmSrcMask = 0; bool mmUse[ms::DstCount] {};
    if (syn)
        for (int k = 0; k < ms::kRows; ++k)
        {
            const int s = in.mmSrc[k], d = in.mmDst[k], via = in.mmVia[k] > 0 && in.mmVia[k] < ms::SrcCount ? in.mmVia[k] : 0;
            if (s <= 0 || s >= ms::SrcCount || d <= 0 || ! ms::validDst (d) || in.mmAmt[k] == 0.0f) continue;
            mmRows[mmN++] = { s, via, d, k, juce::jlimit (-1.0f, 1.0f, in.mmAmt[k]) };
            mmSrcMask |= 1u << s; if (via != 0) mmSrcMask |= 1u << via;
            if (d < ms::DstCount) mmUse[d] = true;   // (a row that moves a setting by its key: renderVoice applies what it leaves in v.mmKey)
        }
    const bool mmOn = mmN > 0;
    const bool whOn = v.wheel > 0.0f && ! (syn && wheelInMatrix (in)); const double whInc = kWheelVib / vsr;   // (0.3.266: vibrato, unless the matrix of the synth uses the wheel)
    const bool svOn = in.type == Instrument::Sampler && in.smpVibDepth > 0.0f;
    const double svInc = 6.283185307179586 * (double) in.smpVibRate / vsr, svDepth = std::exp2 ((double) in.smpVibDepth / 1200.0) - 1.0;
    const bool mmFollow = (mmSrcMask & (1u << ms::SrcFollow)) != 0;
    float eAtk[3] {}, eDecC[3] {}, eRelC[3] {}, eSus[3] {};
    double lInc[3] {}; float lFadeInc[3] {};
    if (mmOn)
    {
        for (int e = 0; e < 3; ++e)
        {
            eAtk[e] = in.meA[e] > 0.0f ? (float) (1.0 / (juce::jmax (0.0005, (double) in.meA[e]) * vsr)) : 1.0f;
            eDecC[e] = (float) std::exp (-3.0 / (juce::jmax (0.002, (double) in.meD[e]) * vsr));
            eRelC[e] = (float) std::exp (-3.0 / (juce::jmax (0.002, (double) in.meR[e]) * vsr));
            eSus[e] = juce::jlimit (0.0f, 1.0f, in.meS[e]);
        }
        for (int l = 0; l < 3; ++l)
        {
            const double beats = ms::syncBeats (in.mlSync[l]);
            lInc[l] = beats > 0.0 ? tempoNow() / 60.0 / beats / vsr : (double) juce::jlimit (0.02f, 40.0f, in.mlRate[l]) / vsr;
            lFadeInc[l] = in.mlFade[l] > 0.0f ? (float) (1.0 / ((double) in.mlFade[l] * vsr)) : 0.0f;
        }
    }
    const float follUp = 1.0f - (float) std::exp (-1.0 / (0.004 * vsr)), follDn = 1.0f - (float) std::exp (-1.0 / (0.12 * vsr));
    float lyAdj[Instrument::kLayers] { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };   // the level of every layer from the matrix (1 = as set)
    const bool lfoOn = syn && (in.lfoDepth > 0.0f || (mmSrcMask & (1u << ms::SrcLfo1)) != 0);   // (LFO 1 also runs when a matrix row reads it)
    const bool pitchMod = syn && (in.pitchEnv != 0.0f || (lfoOn && in.lfoTarget == Instrument::LfoPitch));
    const bool filt = syn && in.filtType != Instrument::FilterOff;
    const float uniNorm = 1.0f / std::sqrt ((float) nUni);
    const double octMul = std::pow (2.0, (double) in.octave + (double) in.semi1 / 12.0 + (double) in.fine1 / 1200.0);
    const double ratio2 = std::pow (2.0, (in.semi2 + in.fine2 / 100.0) / 12.0);
    const float extraNorm = 1.0f / (1.0f + 0.5f * ((in.osc2Mode == 1 ? 0.0f : in.mix2) + in.subLevel + in.noiseLevel));
    const float penvCoef = in.pitchTime > 0.0f ? (float) std::exp (-3.0 / (in.pitchTime * vsr)) : 0.0f;
    const float fenvCoef = in.fltDecay > 0.0f ? (float) std::exp (-3.0 / (in.fltDecay * vsr)) : 0.0f;
    const double lfoInc = in.lfoRate / vsr;
    const float fcMax = (float) juce::jmin (20000.0, vsr * 0.45);
    // per block instead of per sample: the detune and pan of every unison voice, the drive normaliser, the sample-rate ratio
    double uniMul[16];
    int uniLv[16];   // unison stack: how many octave copies higher a stacked voice reads its wavetable (so it does not alias)
    float uniL[16], uniR[16];
    float uniAmp[16];
    // unison stack 4 (0.3.195): an open chord in just intonation on the note: octaves and fifths, a major third on top (1 = the note, 40 = five octaves and a major third up).
    // The order spreads the first few voices over the whole range; the doubled notes get another detune and place.
    static const double chordMul[16] = { 1, 4, 8, 16, 2, 12, 6, 24, 3, 32, 40, 4, 8, 12, 16, 24 };
    static const float chordDet[16] = { 0.0f, -0.3f, 0.6f, -0.8f, 0.5f, -0.6f, 0.9f, -0.4f, 0.7f, -0.9f, 0.4f, 1.0f, -1.0f, 0.8f, -0.7f, -0.2f };
    static const float chordPan[16] = { 0.0f, -0.7f, 0.7f, -0.45f, 0.1f, 0.45f, -0.25f, -0.9f, 0.25f, 0.9f, -0.55f, 1.0f, -1.0f, 0.8f, -0.8f, 0.55f };
    const bool chord = nUni > 1 && in.uniStack == 4;
    for (int k = 0; k < nUni; ++k)
    {
        const double u = nUni > 1 ? (double) k / (nUni - 1.0) : 0.0;
        uniMul[k] = nUni > 1 ? std::exp2 ((u - 0.5) * 2.0 * in.uniDetune / 1200.0) : 1.0;
        uniLv[k] = 0;
        uniAmp[k] = 1.0f;
        if (chord)
        {
            const double m = chordMul[k];
            const double det = (double) chordDet[k] * in.uniDetune * juce::jlimit (0.15, 1.0, m / 16.0);   // (the low notes stay close together: no slow, deep beating)
            uniMul[k] = m * std::exp2 (det / 1200.0);
            for (double h = m; h > 1.01; h *= 0.5) ++uniLv[k];
            uniAmp[k] = m <= 2.0 ? 1.35f : m >= 24.0 ? 0.7f : 1.0f;
        }
        else
        if (nUni > 1 && in.uniStack > 0)
        {
            if (in.uniStack == 1 && (k & 1) != 0) { uniMul[k] *= 2.0; uniLv[k] = 1; }
            else if (in.uniStack == 2 && k % 3 == 1) { uniMul[k] *= 2.0; uniLv[k] = 1; }
            else if (in.uniStack == 2 && k % 3 == 2) { uniMul[k] *= 3.0; uniLv[k] = 2; }
            else if (in.uniStack == 3 && (k & 1) != 0) uniMul[k] *= 0.5;
        }
        const float pan = chord ? chordPan[k] * in.uniSpread * (chordMul[k] <= 3.0 ? 0.15f : 1.0f)   // (the bass in the middle)
                        : nUni > 1 ? (float) (u * 2.0 - 1.0) * in.uniSpread : 0.0f;
        const float ang = (pan + 1.0f) * MathConstants<float>::pi * 0.25f;
        uniL[k] = std::cos (ang) * uniAmp[k]; uniR[k] = std::sin (ang) * uniAmp[k];
    }
    const float driveGain = 1.0f + in.drive * 9.0f, driveNorm = 1.0f / std::tanh (driveGain);
    // more synth (0.3.48): filter drive / slope / morph, velocity, tone tilt, width, LFO fade-in
    const bool fdOn = in.fltDrive > 0.0f, slope24 = in.fltSlope != 0;
    const bool ladder = slope24 && in.filtType == Instrument::LowPass;   // the 24 dB low-pass is a transistor ladder (0.3.263; before: two state-variable stages)
    const float fdG = 1.0f + in.fltDrive * 6.0f, fdN = 1.0f / std::tanh (fdG);
    const float mMorph = juce::jlimit (0.0f, 1.0f, in.fltMorph);
    const float mLp = mMorph < 0.5f ? 1.0f - 2.0f * mMorph : 0.0f, mBp = mMorph < 0.5f ? 2.0f * mMorph : 2.0f - 2.0f * mMorph, mHp = mMorph < 0.5f ? 0.0f : 2.0f * mMorph - 1.0f;
    const bool tiltOn = in.tilt != 0.0f, widthOn = in.width != 1.0f;
    const float tiltA = 1.0f - std::exp (-MathConstants<float>::twoPi * 700.0f / (float) vsr), tiltLo = std::exp2 (-in.tilt), tiltHi = std::exp2 (in.tilt);
    // fatten (0.3.118): warmth (a gentle saturation, level-neutral around half scale), body (a low shelf) and the ensemble chorus, after the width
    const bool warmOn = syn && in.fatWarm > 0.0f, bodyOn = syn && in.fatBody > 0.0f, chorOn = syn && in.vaChorus > 0.0f;
    const float warmG = 1.0f + 2.5f * in.fatWarm, warmB = 0.25f * in.fatWarm, warmMix = juce::jmin (1.0f, 2.0f * in.fatWarm);
    const float warmTb = std::tanh (warmB), warmNorm = 0.5f / (std::tanh (0.5f * warmG + warmB) - warmTb);
    const float bodyA = 1.0f - std::exp (-MathConstants<float>::twoPi * 180.0f / (float) vsr), bodyK = 0.9f * in.fatBody, bodyMk = 1.0f / (1.0f + 0.25f * in.fatBody);
    const float chMix = in.vaChorus, chDry = 1.0f - 0.45f * chMix, chWet = 0.75f * chMix, chMsToSmp = (float) vsr / 1000.0f;
    float* chDly = chorOn ? vaDly.data() + (size_t) (&v - voices.data()) * (size_t) va::kDlyLen : nullptr;
    if (chorOn && ! v.fatInit)
    {
        v.fatInit = true;
        std::fill (chDly, chDly + va::kDlyLen, 0.0f);
        auto& S = v.vs;
        S.dW = 0; S.ctl = 0;
        for (int j = 0; j < 3; ++j) { S.cph[j] = 0.5 + 0.5 * (double) va::rnd11 (v.rng); S.cd[j] = 0.0f; S.cdInc[j] = 0.0f; }
    }
    const float fadeInc = in.lfoFade > 0.0f ? (float) (1.0 / ((double) in.lfoFade * vsr)) : 0.0f;
    const float vVel = (syn && in.ampVel != 1.0f) ? 1.0f + in.ampVel * (v.vol - 1.0f)
                     : (in.type == Instrument::Sampler && in.smpVelVol != 1.0f) ? 1.0f + in.smpVelVol * (v.vol - 1.0f) : v.vol;   // (the sampler: 0.3.216)
    const double fbK = (double) (in.fmFeedback * in.fmFeedback) * 1.5;
    const double srRatio = srcRate / vsr;
    const bool grains = in.keepLength && zn == nullptr && in.slices.empty() && srRatio > 0.0;
    // the loop (0.3.214): its direction (Keep length always loops forward) and the crossfade over the seam, in frames of the sample (at most the part before the
    // loop and half the loop, so the faded-in part is always there)
    const int lMode = grains ? 0 : juce::jlimit (0, 2, in.loopMode);
    const double xfN = lpE > lpS && lMode == 0 && in.loopXfade > 0.0f && srcRate > 0.0
                       ? juce::jmin ((double) in.loopXfade * 0.001 * srcRate, (double) lpS, (lpE - lpS) * 0.5) : 0.0;
    const double grainLen = juce::jmax (64.0, 0.001 * (double) in.grainMs * srcRate);

    // advanced engines: all of this is off (and costs one predictable branch per sample) with the default settings
    // Layers engine (engine 5): the sources of the other engines sound together; every one that is on runs its own section below, writes its sound
    // to (sL, sR), and `fold` adds it to the bus of its filter (with the level and balance of its layer). With any other engine exactly one of
    // useWt / useGr / useAd / useOsc is true and nothing is folded: the sections work as they always did.
    const bool lay = syn && in.engine == 5;
    const int eng = (syn && ! lay) ? (in.engine == 7 ? 7 : juce::jlimit (0, 3, in.engine)) : lay ? -1 : 0;
    const bool useVw = eng == 7;   // the vowel engine (0.3.247)
    const bool useWt = eng == 1 || (lay && in.lyMode[0] != 0), useGr = eng == 2 || (lay && in.lyMode[1] != 0), useAd = eng == 3 || (lay && in.lyMode[2] != 0),
               useOsc = eng == 0 || (lay && in.lyMode[3] != 0), useSmp = lay && in.lyMode[4] != 0 && len > 1;
    int lyM[Instrument::kLayers] {};
    float lyGL[Instrument::kLayers] {}, lyGR[Instrument::kLayers] {};
    double lyMul[Instrument::kLayers] { 1.0, 1.0, 1.0, 1.0, 1.0 };
    if (lay)
    {
        float sum2 = 0.0f;
        for (int k = 0; k < Instrument::kLayers; ++k)
        {
            lyM[k] = (k == 4 && len <= 1) ? 0 : in.lyMode[k];
            const float lv = juce::jlimit (0.0f, 1.0f, in.lyLevel[k]);
            if (lyM[k] != 0) sum2 += lv * lv;
            lyMul[k] = in.lyTune[k] != 0.0f ? std::exp2 ((double) in.lyTune[k] / 12.0) : 1.0;
        }
        const float norm = sum2 > 1.0f ? 1.0f / std::sqrt (sum2) : 1.0f;   // (the levels add up to more than one: the mix is scaled back, so more layers are not much louder)
        for (int k = 0; k < Instrument::kLayers; ++k)
        {
            const float lv = juce::jlimit (0.0f, 1.0f, in.lyLevel[k]) * norm, pan = juce::jlimit (-1.0f, 1.0f, in.lyPan[k]);
            lyGL[k] = lv * (pan > 0.0f ? 1.0f - pan : 1.0f); lyGR[k] = lv * (pan < 0.0f ? 1.0f + pan : 1.0f);
        }
    }
    const double smpK = in.sampleRate / (440.0 * std::pow (2.0, (song.tuning.semis (in.rootNote) - 9.0) / 12.0));   // sample layer: source frames per cycle of the note (the root note plays it as recorded)
    const bool f2On = lay && in.f2Type != 0;
    const bool fmOn = syn && (in.fmAmount > 0.0f || in.fmFeedback > 0.0f || mmUse[ms::DstFm] || in.fmB2A > 0.0f) && (useWt || useOsc);
    const bool b2aOn = syn && in.fmB2A > 0.0f && (useWt || useOsc);   // FM between the oscillators: oscillator 2 bends the phase of oscillator 1 ...
    const bool a2bOn = syn && in.fmA2B > 0.0f && (useWt || useOsc) && in.mix2 > 0.0f;   // ... and oscillator 1 the phase of oscillator 2
    const float fmB2AIdx = in.fmB2A * in.fmB2A * 1.5f, fmA2BIdx = in.fmA2B * in.fmA2B * 1.5f;
    const bool lfo2On = syn && (in.lfo2Depth > 0.0f || (mmSrcMask & (1u << ms::SrcLfo2)) != 0);
    const bool glideOn = syn && v.glideLog != 0.0, driftOn = syn && in.drift > 0.0f;
    const bool crushOn = syn && (in.crush > 0.0f || in.crushRate > 0.0f);
    const bool posLfo1 = lfoOn && in.lfoTarget == Instrument::LfoPos;
    const double lfo2Inc = in.lfo2Rate / vsr;
    const double glideCoef = in.glide > 0.0f ? std::exp (-3.0 / ((double) in.glide * vsr)) : 0.0;
    const float fmIndex = in.fmAmount * in.fmAmount * 1.5f;
    const float wenvCoef = in.wtEnvTime > 0.0f ? (float) std::exp (-3.0 / (in.wtEnvTime * vsr)) : 0.0f;
    const float crushQ = in.crush > 0.0f ? std::exp2 (15.0f - 13.5f * in.crush) : 0.0f;
    const int crushHold = (1 + (int) (juce::jlimit (0.0f, 1.0f, in.crushRate) * 47.0f)) * osNow;
    // wavetable
    const auto& tabs = SynthTables::get();
    const UserWavetable* wtU = in.wtUser.get();                                    // the imported table is table number kTables
    const int wtMaxT = wtU != nullptr ? SynthTables::kTables : SynthTables::kTables - 1;
    const int wtT = juce::jlimit (0, wtMaxT, in.wtTable);
    const int warpMode = in.wtWarp > 0.0f ? in.wtWarpMode : 0;
    const double warpBend = std::exp2 ((double) in.wtWarp * 3.0), warpSync = 1.0 + (double) in.wtWarp * 7.0, warpSq = 0.5 - 0.45 * (double) in.wtWarp;
    const double warpSteps = (double) (4 << (int) ((1.0f - juce::jlimit (0.0f, 1.0f, in.wtWarp)) * 5.99f));
    // more wavetable: layer B, stepped frames, fold, position from volume / key / chance, a position per unison voice
    const int wtTB = juce::jlimit (0, wtMaxT, in.wtTableB);
    const ptrdiff_t wtLvStride = (ptrdiff_t) SynthTables::kFrames * (SynthTables::kSize + 1);   // from one octave copy of a frame to the next
    if (useWt && ! v.wtPhInit)   // start phase of the note: fixed part + a random part per unison voice
    {
        v.wtPhInit = true;
        if (in.wtPhase > 0.0f || in.wtPhaseRand > 0.0f)
            for (int k = 0; k < nUni; ++k)
            {
                v.rng ^= v.rng << 13; v.rng ^= v.rng >> 17; v.rng ^= v.rng << 5;
                double& ph = k == 0 ? v.phase : v.uph[k];
                ph += (double) in.wtPhase + (double) in.wtPhaseRand * (double) (v.rng & 0xffffff) / 16777216.0;
                ph -= std::floor (ph);
            }
    }
    const bool mmWarp = useWt && mmUse[ms::DstWtWarp];   // the matrix moves the warp amount: the newer warp code runs and warp 1 is refreshed every few samples
    const bool mmMixB = useWt && mmUse[ms::DstWtMixB], mmPosB = useWt && mmUse[ms::DstWtPosB];   // the matrix or an LFO moves the mix of layer B (a table that evolves into another)
    const bool lfoMixB = useWt && ((lfoOn && in.lfoTarget == Instrument::LfoMixB) || (lfo2On && in.lfo2Target == 10));
    const bool wtMixBOn = useWt && (in.wtMixB > 0.0f || mmMixB || lfoMixB);
    const bool warpUsesB = useWt && (((in.wtWarp > 0.0f || mmWarp) && in.wtWarpMode >= 11 && in.wtWarpMode <= 13) || (in.wtWarp2 > 0.0f && in.wtWarpMode2 >= 11 && in.wtWarpMode2 <= 13));   // layer B is a modulator
    const bool wtLayerB = wtMixBOn || warpUsesB, wtFoldOn = useWt && in.wtFold > 0.0f, wtSpreadOn = useWt && in.wtSpread > 0.0f && nUni > 1;
    const float wtFoldGain = (1.0f + in.wtFold * 5.0f) * MathConstants<float>::halfPi, wtFoldMix = juce::jmin (1.0f, in.wtFold * 4.0f);
    const double warpMirror = 0.1 + 0.9 * (double) in.wtWarp, warpFb = 0.3 * (double) in.wtWarp;
    // the warps as one function of the phase, so a second warp can follow the first (0.3.31). Modes 1-6 are the older ones; 7 bend the
    // other way, 8 pulse width, 9 asymmetric bend, 10 flip, 11-13 use layer B as a modulator (phase, level, ring).
    struct WarpK { int mode; double amt, bend, sync, sq, steps, mirror, fb; };
    auto warpConsts = [] (int mode, float amount)
    {
        const double a = (double) juce::jlimit (0.0f, 1.0f, amount);
        return WarpK { amount > 0.0f ? mode : 0, a, std::exp2 (a * 3.0), 1.0 + a * 7.0, 0.5 - 0.45 * a, (double) (4 << (int) ((1.0 - a) * 5.99)), 0.1 + 0.9 * a, 0.3 * a };
    };
    const WarpK wk2 = warpConsts (in.wtWarpMode2, in.wtWarp2);
    const bool warp2On = useWt && wk2.mode != 0, warpNew = useWt && (warpMode >= 7 || warp2On || mmWarp);
    double warpSyncAll = (warpMode == 2 ? warpSync : 1.0) * (wk2.mode == 2 ? wk2.sync : 1.0);
    WarpK wk1 { warpMode, (double) in.wtWarp, warpBend, warpSync, warpSq, warpSteps, warpMirror, warpFb };
    auto warpPhase = [] (const WarpK& w, double p, float& win, float fbv, float bS) -> double
    {
        switch (w.mode)
        {
            case 1: return p / (p + (1.0 - p) * w.bend);
            case 2: win *= (float) juce::jmin (1.0, (1.0 - p) * 24.0); p *= w.sync; return p - std::floor (p);
            case 3: return p < w.sq ? p / w.sq * 0.5 : 0.5 + (p - w.sq) / (1.0 - w.sq) * 0.5;
            case 4: return std::floor (p * w.steps) / w.steps;
            case 5: return (1.0 - std::abs (2.0 * p - 1.0)) * w.mirror;
            case 6: p += w.fb * (double) fbv; return p - std::floor (p);
            case 7: return 1.0 - (1.0 - p) / ((1.0 - p) + p * w.bend);                                   // bend the other way
            case 8: { const double pwid = 1.0 - 0.9 * w.amt; if (p >= pwid) { win = 0.0f; return 0.0; } return p / pwid; }   // pulse width: the cycle is squeezed, the rest is silent
            case 9:                                                                                    // asymmetric: the two halves bend in opposite directions
            {
                if (p < 0.5) { const double x = 2.0 * p; return 0.5 * (x / (x + (1.0 - x) * w.bend)); }
                const double x = 2.0 - 2.0 * p; return 1.0 - 0.5 * (x / (x + (1.0 - x) * w.bend));
            }
            case 10: if (p > 1.0 - w.amt) win = -win; return p;                                        // flip: the end of the cycle is turned upside down
            case 11: p += 0.5 * w.amt * (double) bS; return p - std::floor (p);                        // FM: layer B bends the phase
            default: return p;                                                                         // (12 AM and 13 RM work on the level, after the table is read)
        }
    };
    float wtPosOff = 0.0f;
    if (useWt && (in.wtVel != 0.0f || in.wtKey != 0.0f || in.wtRand > 0.0f))
    {
        if (in.wtRand > 0.0f && v.wtRnd > 1.5f) { v.rng ^= v.rng << 13; v.rng ^= v.rng >> 17; v.rng ^= v.rng << 5; v.wtRnd = (float) (v.rng & 0xffffff) / 8388608.0f - 1.0f; }
        wtPosOff = in.wtVel * (v.vol - 1.0f) + in.wtKey * (float) (v.note - 60) / 48.0f + (in.wtRand > 0.0f ? in.wtRand * 0.5f * v.wtRnd : 0.0f);
    }
    // additive: what does not change inside a block
    int adN = 0;
    float adRatio[Instrument::kAdMax], adDet[Instrument::kAdMax], adDampMul[Instrument::kAdMax];
    const bool adDampOn = in.adDamp > 0.0f, adShimOn = in.adShimmer > 0.0f;
    const float adShimInc = MathConstants<float>::twoPi * juce::jlimit (0.02f, 20.0f, in.adShimRate) * 16.0f / (float) vsr;
    const float adBenvCoef = in.adBrightTime > 0.0f ? (float) std::exp (-3.0 * 16.0 / (in.adBrightTime * vsr)) : 0.0f;
    float adSig = (float) in.adPartials + 10.0f * (float) in.adShape + 1.37f * in.adOddEven + 2.11f * in.adPeakAmt + 3.3f * in.adStretch + 5.7f * in.adFat;
    // the newer controls: which of them need the spectrum recomputed when the pitch moves, the stereo placement of every partial, the bloom
    const bool adNeedHz = in.adPeakMode == 1 || (in.adShape >= 6 && in.adShape <= 10) || (in.adShapeB >= 6 && in.adShapeB <= 10);
    const bool adPanOn = in.adPanSpread > 0.0f, adBloomOn = in.adBloom > 0.0f;
    const float adWA = 0.5f + 0.5f * juce::jlimit (0.0f, 1.0f, in.adWidth), adWB = 1.0f - adWA;
    const float adBloomT = in.adBloom * in.adBloom * 3.0f, adBloomFade = juce::jmax (0.01f, adBloomT * 0.25f);
    float adGL[Instrument::kAdMax], adGR[Instrument::kAdMax];
    if (useAd)
    {
        adSig += 0.77f * (float) in.adShapeB + 0.31f * (float) in.adPeakMode;
        if (in.adShape == Instrument::kAdDrawn || in.adShapeB == Instrument::kAdDrawn)
            for (int k = 0; k < Instrument::kAdMax; ++k) adSig += in.adDrawn.v[k] * (0.013f * (float) (k + 1));
        if (adPanOn)
            for (int k = 0; k < Instrument::kAdMax; ++k)
            {
                const float pan = k == 0 ? 0.0f : juce::jlimit (0.0f, 1.0f, in.adPanSpread) * 0.85f * ((k & 1) != 0 ? 1.0f : -1.0f);
                adGL[k] = 1.0f - juce::jmax (0.0f, pan); adGR[k] = 1.0f + juce::jmin (0.0f, pan);
            }
        adN = juce::jlimit (1, (int) Instrument::kAdMax, in.adPartials);
        const float dk = in.adDamp * in.adDamp * 8.0f * 16.0f / (float) vsr;
        for (int k = 0; k < adN; ++k)
        {
            adRatio[k] = (float) std::pow ((double) (k + 1), 1.0 + (double) juce::jlimit (-1.0f, 1.0f, in.adStretch) * 0.12);
            unsigned r = (unsigned) (k + 1) * 2654435761u; r ^= r >> 15;
            adDet[k] = juce::jlimit (0.0f, 1.0f, in.adFat) * (0.0012f + 0.0035f * (float) (r & 0xffff) / 65536.0f);
            adDampMul[k] = std::exp (-dk * (float) k);
        }
    }
    // granular: the source is the instrument's own sample or a built-in texture; C-4 plays it at its original pitch
    const bool ownSrc = in.grSource <= 0 && len > 64;
    const auto& texBuf = tabs.texture (ownSrc ? 0 : juce::jlimit (0, SynthTables::kTextures - 1, in.grSource - 1));
    const float* g0 = ownSrc ? s0 : texBuf.data();
    const float* g1 = ownSrc ? s1 : nullptr;
    const int glen = ownSrc ? len : (int) texBuf.size();
    const double gRate = (ownSrc ? smp.sampleRate : (double) SynthTables::kTexRate) / vsr;
    const double grPitchK = vsr / 261.6256 * gRate;                               // phase step of the note -> source frames per sample
    // density: grains per second, or locked to the song tempo (1/4 .. 1/64 notes)
    const double grDens = in.grSync > 0 ? juce::jlimit (0.5, 200.0, tempoNow() / 60.0 * (double) (1 << (juce::jmin (5, in.grSync) - 1))) : (double) in.grDensity;
    const double grDensInc = juce::jlimit (0.5, 200.0, grDens) / vsr;
    const int grLen = juce::jmax (16, (int) (0.001 * juce::jlimit (2.0, 1000.0, (double) in.grSize) * vsr));
    const float grNorm = 1.0f / std::sqrt (juce::jmax (1.0f, 0.4f * (float) grDens * in.grSize * 0.001f) * (float) juce::jlimit (1, 4, in.grLayers));
    const double grScanStep = (double) in.grScan * gRate;
    // the newer grain controls; with their defaults none of this changes a sample
    const int grLayers = juce::jlimit (1, 4, in.grLayers);
    double grLayerMul[4] = { 1.0, 1.0, 1.0, 1.0 };   // detune of the extra copies of a grain: +d, -d, +2d cents
    for (int k = 1; k < 4; ++k) grLayerMul[k] = std::exp2 ((double) in.grDetune * ((k + 1) / 2) * ((k & 1) ? 1.0 : -1.0) / 1200.0);
    const bool grBendOn = in.grBend != 0.0f, grToneOn = in.grTone < 0.999f || in.grToneJit > 0.0f, grWanderOn = in.grWander > 0.0f;
    const double grToneHz = 200.0 * std::exp2 ((double) juce::jlimit (0.0f, 1.0f, in.grTone) * 6.64);   // 200 Hz .. 20 kHz
    const int grWanderEvery = juce::jmax (64, (int) (vsr / juce::jlimit (0.05, 20.0, (double) in.grWanderRate)));
    const float grWanderK = (float) (3.0 / (double) grWanderEvery);
    const bool grLfoSize = lfo2On && in.lfo2Target == 5, grLfoDens = lfo2On && in.lfo2Target == 6;
    const bool grPlainScan = in.grScanMode == 0 && in.grRange >= 0.999f;
    const double grRangeLen = juce::jmax (64.0, (double) juce::jlimit (0.0f, 1.0f, in.grRange) * (double) glen);
    const double grTuneMul = std::exp2 ((double) in.grTune / 12.0);
    const bool grKeyed = in.grKey < 0.999f, grTuned = in.grTune != 0.0f;
    const float grPosEnvCoef = in.grPosEnvTime > 0.0f ? (float) std::exp (-3.0 / (in.grPosEnvTime * vsr)) : 0.0f;
    static const int grHarmSets[4][5] = { { -12, 12, 12, 24, -12 }, { -12, -5, 7, 12, 19 }, { 4, 7, 12, 16, -12 }, { 3, 7, 12, 15, -12 } };
    const int* grHarmSet = in.grHarmMode > 0 && in.grHarm > 0.0f ? grHarmSets[juce::jmin (4, in.grHarmMode) - 1] : nullptr;

    for (int i = 0; i < n; ++i)
    {
        if (v.delayLeft > 0) { --v.delayLeft; if (v.cutLeft > 0) --v.cutLeft; continue; }

        if (v.tickLen > 0 && --v.tickLeft <= 0)
        {
            v.tickLeft += v.tickLen;
            ++v.tickIdx;
            onTick (v);
        }
        if (v.slideRate != 1.0) v.pitchMul *= v.slideRate;
        double stepNow = v.step * v.pitchMul * v.arpMul * v.mpeBend * v.fxMul * v.lyMul;
        if (svOn)   // (0.3.267) the vibrato of the sampler
        {
            const double rise = in.smpVibRise > 0.0f ? juce::jmin (1.0, v.svT / (double) in.smpVibRise) : 1.0;
            stepNow *= 1.0 + std::sin (v.svPh) * rise * svDepth;
            v.svPh += svInc; if (v.svPh > 6.283185307179586) v.svPh -= 6.283185307179586;
            v.svT += 1.0 / vsr;
        }
        if (whOn) { stepNow *= wheelVibrato (v); v.whPh += whInc; if (v.whPh > 6.283185307179586) v.whPh -= 6.283185307179586; }

        switch (v.stage)
        {
            case 0: v.level += atkStep; if (v.level >= 1.0f) { v.level = 1.0f; v.stage = 1; } break;
            case 1: v.level -= decStep; if (v.level <= in.sustain) { v.level = in.sustain; v.stage = 2; } break;
            case 2: v.level = in.sustain; break;
            default: v.level -= v.relStep; if (v.level <= 0.0f) { v.active = false; return; } break;
        }

        float s = 0.0f, sL = 0.0f, sR = 0.0f, ampMod = 1.0f, sSide = 0.0f;
        if (syn)
        {
            float fade1 = 1.0f;
            if (fadeInc > 0.0f) { v.lfoFadeLvl = juce::jmin (1.0f, v.lfoFadeLvl + fadeInc); fade1 = v.lfoFadeLvl; }
            const float lfoD = in.lfoDepth * fade1, lfo2D = in.lfo2Depth * fade1;
            float resoMod = 0.0f, driveMod = 0.0f, panMod = 0.0f, fmMod = 0.0f, mixBMod = 0.0f;
            float lfo = 0.0f;
            if (lfoOn)
            {
                v.lfoPh += lfoInc;
                if (v.lfoPh >= 1.0)
                {
                    v.lfoPh -= 1.0;
                    v.rng ^= v.rng << 13; v.rng ^= v.rng >> 17; v.rng ^= v.rng << 5;
                    v.lfoHold = (float) (v.rng & 0xffffff) / 8388608.0f - 1.0f;
                }
                const double lp = v.lfoPh;
                lfo = in.lfoShape == 0 ? (float) std::sin (MathConstants<double>::twoPi * lp)
                    : in.lfoShape == 1 ? (float) (1.0 - 4.0 * std::abs (lp - 0.5))
                    : in.lfoShape == 2 ? (lp < 0.5 ? 1.0f : -1.0f) : v.lfoHold;
                if (in.lfoTarget == Instrument::LfoAmp) ampMod = 1.0f - lfoD * (0.5f - 0.5f * lfo);
                else if (in.lfoTarget == Instrument::LfoReso) resoMod += lfo * lfoD * 0.5f;
                else if (in.lfoTarget == Instrument::LfoPan) panMod += lfo * lfoD;
                else if (in.lfoTarget == Instrument::LfoDrive) driveMod += lfo * lfoD * 0.5f;
                else if (in.lfoTarget == Instrument::LfoMixB) mixBMod += lfo * lfoD * 0.5f;
            }
            v.penv *= penvCoef;
            v.fenv *= fenvCoef;
            double st = stepNow * octMul;
            if (pitchMod)
            {
                const float semis = in.pitchEnv * v.penv + (lfoOn && in.lfoTarget == Instrument::LfoPitch ? lfo * lfoD * 3.0f : 0.0f);
                st *= std::exp2 ((double) semis / 12.0);
            }
            float lfo2 = 0.0f;
            if (lfo2On)
            {
                v.lfo2Ph += lfo2Inc;
                if (v.lfo2Ph >= 1.0)
                {
                    v.lfo2Ph -= 1.0;
                    v.rng ^= v.rng << 13; v.rng ^= v.rng >> 17; v.rng ^= v.rng << 5;
                    v.lfo2Hold = (float) (v.rng & 0xffffff) / 8388608.0f - 1.0f;
                }
                const double lp = v.lfo2Ph;
                lfo2 = in.lfo2Shape == 0 ? (float) std::sin (MathConstants<double>::twoPi * lp)
                     : in.lfo2Shape == 1 ? (float) (1.0 - 4.0 * std::abs (lp - 0.5))
                     : in.lfo2Shape == 2 ? (lp < 0.5 ? 1.0f : -1.0f) : v.lfo2Hold;
                if (in.lfo2Target == 1) st *= std::exp2 ((double) (lfo2 * lfo2D * 3.0f) / 12.0);
                else if (in.lfo2Target == 3) ampMod *= 1.0f - lfo2D * (0.5f - 0.5f * lfo2);
                else if (in.lfo2Target == 7) resoMod += lfo2 * lfo2D * 0.5f;
                else if (in.lfo2Target == 8) driveMod += lfo2 * lfo2D * 0.5f;
                else if (in.lfo2Target == 9) fmMod += lfo2 * lfo2D;
                else if (in.lfo2Target == 10) mixBMod += lfo2 * lfo2D * 0.5f;
            }
            float mm[ms::DstCount];   // what the matrix adds to every destination (only read where mmUse says a row points there)
            if (mmOn)
            {
                if (! v.mmInit)
                {
                    v.mmInit = true;
                    auto rnd = [&v] { v.rng ^= v.rng << 13; v.rng ^= v.rng >> 17; v.rng ^= v.rng << 5; return (float) (v.rng & 0xffffff) / 8388608.0f - 1.0f; };
                    v.mrand = rnd();
                    for (int l = 0; l < 3; ++l) { v.mlPh[l] = (double) juce::jlimit (0.0f, 0.999f, in.mlPhase[l]); v.mlHold[l] = rnd(); v.mlPrev[l] = v.mlHold[l]; v.mlFade[l] = lFadeInc[l] > 0.0f ? 0.0f : 1.0f; }
                }
                float sv[ms::SrcCount];
                for (int k = 0; k < ms::SrcCount; ++k) sv[k] = 0.0f;
                const unsigned M = mmSrcMask;
                for (int e = 0; e < 3; ++e)   // free envelopes: attack, decay towards the sustain level, hold, release when the note is let go
                    if ((M & (1u << (ms::SrcEnv1 + e))) != 0)
                    {
                        float& L = v.menv[e]; int& st3 = v.mest[e];
                        if (v.stage >= 3 && st3 < 3) st3 = 3;
                        switch (st3)
                        {
                            case 0: L += eAtk[e]; if (L >= 1.0f) { L = 1.0f; st3 = 1; } break;
                            case 1: L = eSus[e] + (L - eSus[e]) * eDecC[e]; if (std::abs (L - eSus[e]) < 1.0e-4f) { L = eSus[e]; st3 = 2; } break;
                            case 2: L = eSus[e]; break;
                            default: L *= eRelC[e]; if (L < 1.0e-5f) L = 0.0f; break;
                        }
                        sv[ms::SrcEnv1 + e] = L;
                    }
                sv[ms::SrcLfo1] = lfo; sv[ms::SrcLfo2] = lfo2;
                for (int l = 0; l < 3; ++l)   // free LFOs (LFO 3 - 5): loop or play one cycle, a start phase, a fade-in, optional tempo sync
                    if ((M & (1u << (ms::SrcLfo3 + l))) != 0)
                    {
                        double& ph = v.mlPh[l];
                        bool wrapped = false;
                        if (! v.mlDone[l])
                        {
                            ph += lInc[l];
                            if (ph >= 1.0) { if (in.mlMode[l] == 1) { ph = 1.0; v.mlDone[l] = true; } else { ph -= std::floor (ph); wrapped = true; } }
                        }
                        if (wrapped)
                        {
                            v.rng ^= v.rng << 13; v.rng ^= v.rng >> 17; v.rng ^= v.rng << 5;
                            v.mlPrev[l] = v.mlHold[l]; v.mlHold[l] = (float) (v.rng & 0xffffff) / 8388608.0f - 1.0f;
                        }
                        float val = ms::lfoValue (in.mlShape[l], ph, in.mlCurve[(size_t) l].data(), v.mlPrev[l], v.mlHold[l]);
                        if (lFadeInc[l] > 0.0f) { v.mlFade[l] = juce::jmin (1.0f, v.mlFade[l] + lFadeInc[l]); val *= v.mlFade[l]; }
                        sv[ms::SrcLfo3 + l] = val;
                    }
                sv[ms::SrcFollow] = v.mfollow;
                sv[ms::SrcVel] = juce::jlimit (0.0f, 1.0f, v.vol);
                sv[ms::SrcKey] = juce::jlimit (-1.0f, 1.0f, (float) (v.note - 60) / 60.0f);
                sv[ms::SrcRand] = v.mrand; sv[ms::SrcWheel] = v.wheel;
                for (int k = 0; k < ms::kMacros; ++k) sv[ms::SrcMacro1 + k] = juce::jlimit (0.0f, 1.0f, in.macro[k]);
                for (int d = 0; d < ms::DstCount; ++d) mm[d] = 0.0f;
                for (int r = 0; r < mmN; ++r)
                {
                    float x = sv[mmRows[r].src] * mmRows[r].amt;
                    if (mmRows[r].via != 0) x *= sv[mmRows[r].via];
                    if (mmRows[r].dst < ms::DstCount) mm[mmRows[r].dst] += x; else v.mmKey[mmRows[r].row] = x;
                }
                for (int d = 0; d < ms::DstCount; ++d) mm[d] = juce::jlimit (-4.0f, 4.0f, mm[d]);   // (many rows pointing at one place cannot push it to an extreme)
                if (mmUse[ms::DstLevel]) ampMod *= juce::jlimit (0.0f, 4.0f, 1.0f + mm[ms::DstLevel]);
                if (mmUse[ms::DstPan]) panMod = juce::jlimit (-1.0f, 1.0f, panMod + mm[ms::DstPan]);
                if (mmUse[ms::DstReso1]) resoMod += mm[ms::DstReso1] * 0.5f;
                if (mmUse[ms::DstDrive]) driveMod += mm[ms::DstDrive] * 0.5f;
                if (mmUse[ms::DstPitch]) st = juce::jmin (0.45, st * std::exp2 ((double) mm[ms::DstPitch]));   // (1.0 = twelve semitones; never above 0.45 of the sample rate per cycle step)
                for (int k = 0; k < Instrument::kLayers; ++k) if (mmUse[ms::DstLy1 + k]) lyAdj[k] = juce::jlimit (0.0f, 2.0f, 1.0f + mm[ms::DstLy1 + k]);
            }
            fmMod += v.mpeFilt * 0.25f;   // MPE pressure / slide: more FM
            if (glideOn && v.glideLog != 0.0)
            {
                st *= std::exp2 (v.glideLog);
                v.glideLog *= glideCoef;
                if (std::abs (v.glideLog) < 1.0e-5) v.glideLog = 0.0;
            }
            if (driftOn)   // a new random target every 1024 samples, followed slowly: about +-20 cents at full
            {
                if ((v.driftCount++ & (1024 * osNow - 1)) == 0)
                {
                    v.rng ^= v.rng << 13; v.rng ^= v.rng >> 17; v.rng ^= v.rng << 5;
                    v.driftTo = (float) (v.rng & 0xffffff) / 8388608.0f - 1.0f;
                }
                v.drift += (v.driftTo - v.drift) * (0.0004f / (float) osNow);
                st *= 1.0 + (double) (v.drift * in.drift) * 0.012;
            }
            double pwRaw = (double) in.pulseW + (lfoOn && in.lfoTarget == Instrument::LfoPulse ? lfo * lfoD * 0.4 : 0.0);
            if (mmUse[ms::DstPulse]) pwRaw += (double) mm[ms::DstPulse] * 0.4;
            const double pw = juce::jlimit (0.05, 0.95, pwRaw);
            const float posMod = (posLfo1 ? lfo * lfoD * 0.5f : 0.0f) + (lfo2On && in.lfo2Target == 0 ? lfo2 * lfo2D * 0.5f : 0.0f);
            // Layers: the pitch of every layer (its tuning on top of the note), the buses the layers are added to (filter 1, filter 2, no filter)
            const double stW = st * lyMul[0], stG = st * lyMul[1], stA = st * lyMul[2], stO = st * lyMul[3], stS = st * lyMul[4];
            float b1L = 0.0f, b1R = 0.0f, b2L = 0.0f, b2R = 0.0f, bdL = 0.0f, bdR = 0.0f;
            auto fold = [&] (int k, float aL, float aR)
            {
                aL *= lyGL[k] * lyAdj[k]; aR *= lyGR[k] * lyAdj[k];
                const int m = lyM[k];
                if (m == 1 || m == 3) { b1L += aL; b1R += aR; }
                if (m == 2 || m == 3) { b2L += aL; b2R += aR; }
                if (m == 4) { bdL += aL; bdR += aR; }
            };
            if (useGr)
            {
                // Granular: a play position in the source (it can stand still, travel or be modulated); grains start around it at the
                // density rate, each with its own pitch, direction and pan, and fade in and out with the window shape.
                if (! v.grInit) { v.grInit = true; v.pos = (double) juce::jlimit (0.0f, 1.0f, in.grPos) * (glen - 1); v.grOff = 0.0; v.grDir = 1.0; v.grEnv = 1.0f; }
                float grPm = posMod;
                if (mmUse[ms::DstGrPos]) grPm += mm[ms::DstGrPos] * 0.5f;
                if (in.grPosEnv != 0.0f) { grPm += in.grPosEnv * v.grEnv * 0.5f; v.grEnv *= grPosEnvCoef; }
                if (grWanderOn)   // the position drifts: a new random target every so often, followed smoothly
                {
                    if (v.grWanCount-- <= 0)
                    {
                        v.grWanCount = grWanderEvery;
                        v.rng ^= v.rng << 13; v.rng ^= v.rng >> 17; v.rng ^= v.rng << 5;
                        v.grWanTo = (float) (v.rng & 0xffffff) / 8388608.0f - 1.0f;
                    }
                    v.grWan += (v.grWanTo - v.grWan) * grWanderK;
                    grPm += in.grWander * 0.25f * v.grWan;
                }
                v.grMod = grPm; v.grSrcLen = glen;
                if (grPlainScan) v.pos += grScanStep;
                else
                {
                    // travel inside the range that starts at Position: around and around, back and forth, or once and stay
                    v.grOff += grScanStep * v.grDir;
                    if (in.grScanMode == 1) { if (v.grOff >= grRangeLen) { v.grOff = grRangeLen - 1.0; v.grDir = -v.grDir; } else if (v.grOff < 0.0) { v.grOff = 0.0; v.grDir = -v.grDir; } }
                    else if (in.grScanMode == 2) v.grOff = juce::jlimit (0.0, grRangeLen - 1.0, v.grOff);
                    else { if (v.grOff >= grRangeLen) v.grOff -= grRangeLen; else if (v.grOff < 0.0) v.grOff += grRangeLen; }
                    v.pos = (double) juce::jlimit (0.0f, 1.0f, in.grPos) * (glen - 1) + v.grOff;
                }
                if (v.pos >= (double) glen) v.pos -= (double) glen; else if (v.pos < 0.0) v.pos += (double) glen;
                double grDi = grLfoDens ? grDensInc * std::exp2 ((double) (lfo2 * lfo2D) * 2.0) : grDensInc;
                if (mmUse[ms::DstGrDens]) grDi = juce::jmin (400.0 / vsr, grDi * std::exp2 ((double) mm[ms::DstGrDens] * 2.0));
                v.grAcc += grDi;
                if (v.grAcc >= 1.0)
                {
                    v.grAcc -= 1.0;
                    auto rnd = [&v] { v.rng ^= v.rng << 13; v.rng ^= v.rng >> 17; v.rng ^= v.rng << 5; return (float) (v.rng & 0xffffff) / 8388608.0f - 1.0f; };
                    if (in.grTimeJit > 0.0f) v.grAcc += (double) (rnd() * in.grTimeJit * 0.95f);   // the next grain comes early or late
                    for (int layer = 0; layer < grLayers; ++layer)   // (extra layers: the same grain again, detuned and panned on its own)
                    for (auto& gn : v.grain)
                    {
                        if (gn.age < gn.len) continue;
                        int gLen = grLen;
                        if (in.grSizeJit > 0.0f) gLen = juce::jmax (16, (int) ((float) grLen * (1.0f - in.grSizeJit * 0.9f * (0.5f + 0.5f * rnd()))));
                        if (grLfoSize) gLen = juce::jmax (16, (int) ((double) gLen * std::exp2 ((double) (lfo2 * lfo2D) * 1.5)));
                        if (mmUse[ms::DstGrSize]) gLen = juce::jmax (16, (int) ((double) gLen * std::exp2 ((double) mm[ms::DstGrSize] * 1.5)));
                        gn.len = gLen; gn.age = 0; gn.inv = 1.0f / (float) gLen;
                        if (grKeyed) gn.step = std::pow (juce::jmax (1.0e-6, stG * vsr / 261.6256), (double) juce::jmax (0.0f, in.grKey)) * gRate;
                        else gn.step = stG * grPitchK;
                        if (grTuned) gn.step *= grTuneMul;
                        if (grHarmSet != nullptr && rnd() * 0.5f + 0.5f < in.grHarm)
                            gn.step *= std::exp2 ((double) grHarmSet[juce::jlimit (0, 4, (int) ((rnd() * 0.5f + 0.5f) * 5.0f))] / 12.0);
                        if (in.grPitch > 0.0f) gn.step *= std::exp2 ((double) (rnd() * in.grPitch) / 12.0);
                        if (layer > 0) gn.step *= grLayerMul[layer];
                        gn.bend = grBendOn ? std::exp2 ((double) in.grBend / (double) gLen) : 1.0;   // the pitch slides by up to an octave over the grain
                        gn.lp = 0.0f; gn.lpc = 1.0f;
                        if (grToneOn)
                        {
                            const double hz = in.grToneJit > 0.0f ? grToneHz * std::exp2 ((double) (rnd() * in.grToneJit) * 2.0) : grToneHz;
                            gn.lpc = (float) (1.0 - std::exp (-MathConstants<double>::twoPi * juce::jlimit (60.0, 0.45 * vsr, hz) / vsr));
                        }
                        double p = v.pos + (double) ((grPm + rnd() * in.grSpray * 0.5f) * (float) glen);
                        if (in.grReverse > 0.0f && rnd() * 0.5f + 0.5f < in.grReverse) { p += gn.step * gLen; gn.step = -gn.step; }
                        p -= (double) glen * std::floor (p / (double) glen);
                        gn.pos = juce::jlimit (0.0, (double) glen - 1.0, p);
                        const float ang = (rnd() * in.grSpread + 1.0f) * MathConstants<float>::pi * 0.25f;
                        gn.gl = std::cos (ang) * MathConstants<float>::sqrt2 * grNorm; gn.gr = std::sin (ang) * MathConstants<float>::sqrt2 * grNorm;
                        if (in.grAmpJit > 0.0f) { const float a = 1.0f - in.grAmpJit * (0.5f + 0.5f * rnd()); gn.gl *= a; gn.gr *= a; }
                        break;
                    }
                }
                for (auto& gn : v.grain)
                {
                    if (gn.age >= gn.len) continue;
                    const float x = (float) gn.age * gn.inv, tri = 1.0f - std::abs (2.0f * x - 1.0f);
                    float w;
                    switch (in.grShape)
                    {
                        case 1: w = tri; break;                                                        // triangle
                        case 2: w = juce::jmin (1.0f, x * 40.0f) * (1.0f - x) * (1.0f - x); break;     // plucked: fast attack, long tail
                        case 3: w = x * x * juce::jmin (1.0f, (1.0f - x) * 40.0f); break;              // swell: the reverse
                        case 4: w = juce::jmin (1.0f, tri * 5.0f); break;                              // box: flat with short fades
                        default: w = tri * tri * (3.0f - 2.0f * tri); break;                           // smooth (Hann-like)
                    }
                    // four-point (Catmull-Rom) interpolation: cleaner highs than a straight line when grains are pitched up or down
                    const int q = (int) gn.pos, q1 = q + 1 < glen ? q + 1 : 0, q2 = q1 + 1 < glen ? q1 + 1 : 0, qm = q > 0 ? q - 1 : glen - 1;
                    const float fr = (float) (gn.pos - q);
                    auto cubic = [fr] (float y0, float y1, float y2, float y3)
                    {
                        return ((((0.5f * (y3 - y0) + 1.5f * (y1 - y2)) * fr + (y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3)) * fr + 0.5f * (y2 - y0)) * fr) + y1;
                    };
                    float o = cubic (g0[qm], g0[q], g0[q1], g0[q2]);
                    if (g1) o = 0.5f * (o + cubic (g1[qm], g1[q], g1[q1], g1[q2]));
                    if (grToneOn) { gn.lp += gn.lpc * (o - gn.lp); o = gn.lp; }
                    o *= w;
                    sL += o * gn.gl; sR += o * gn.gr;
                    gn.pos += gn.step;
                    if (grBendOn) gn.step *= gn.bend;
                    if (gn.pos >= (double) glen) gn.pos -= (double) glen * std::floor (gn.pos / (double) glen);
                    else if (gn.pos < 0.0) gn.pos -= (double) glen * std::floor (gn.pos / (double) glen);
                    if (gn.pos >= (double) glen) gn.pos = 0.0;
                    ++gn.age;
                }
                if (lay) { fold (1, sL, sR); sL = sR = 0.0f; }
            }
            if (useAd)
            {
                // Additive: a bank of sine partials, each one twice (left and right, detuned against each other by Fat). Every partial is
                // a rotating point (x, y), which costs two multiplies per sample; levels and pitches are refreshed every 16 samples.
                if (! v.adInit)
                {
                    v.adInit = true; v.adEnv = 1.0f; v.adTick = 0; v.adSt = -1.0; v.adSig = -1.0e9f; v.adAge = 0.0f; v.adLastM = v.adLastF = -9.0f;
                    const bool randomPhase = in.adPhase == 2 || (in.adPhase == 0 && in.adFat > 0.0f);
                    for (int k = 0; k < Instrument::kAdMax; ++k)
                    {
                        v.adDampA[k] = 1.0f; v.adA[k] = 0.0f; v.adDA[k] = 0.0f;
                        for (int c = 0; c < 2; ++c)
                        {
                            v.rng ^= v.rng << 13; v.rng ^= v.rng >> 17; v.rng ^= v.rng << 5;
                            const float ph = randomPhase ? (float) (v.rng & 0xffffff) / 16777216.0f * MathConstants<float>::twoPi : 0.0f;
                            v.adX[c][k] = std::cos (ph); v.adY[c][k] = std::sin (ph);
                            v.adC[c][k] = 1.0f; v.adS[c][k] = 0.0f;
                        }
                        v.rng ^= v.rng << 13; v.rng ^= v.rng >> 17; v.rng ^= v.rng << 5;
                        v.adShPh[k] = (float) (v.rng & 0xffffff) / 16777216.0f * MathConstants<float>::twoPi;
                    }
                }
                if (--v.adTick <= 0)
                {
                    v.adTick = 16;
                    const bool newPitch = stA != v.adSt || adSig != v.adSig;
                    if (newPitch)
                        for (int k = 0; k < adN; ++k)
                            for (int c = 0; c < 2; ++c)
                            {
                                const float w = (float) (MathConstants<double>::twoPi * stA) * adRatio[k] * (c == 0 ? 1.0f + adDet[k] : 1.0f - adDet[k]);
                                v.adC[c][k] = std::cos (w); v.adS[c][k] = std::sin (w);
                            }
                    float bright = in.adBright + in.adBrightEnv * v.adEnv * 0.6f + v.mpeFilt * 0.25f;   // MPE pressure / slide: brighter spectrum
                    if (mmUse[ms::DstAdBright]) bright += mm[ms::DstAdBright] * 0.5f;
                    if (in.adKeyTrack != 0.0f) bright -= in.adKeyTrack * 0.5f * (float) (v.note - 60) / 24.0f;   // high notes darker (as on real instruments)
                    if (in.adVelBright != 0.0f) bright += in.adVelBright * 0.6f * (v.vol - 1.0f);               // soft notes darker
                    float peak = in.adPeak + posMod;
                    float morph = juce::jlimit (0.0f, 1.0f, in.adMorph + in.adMorphEnv * v.adEnv);
                    if (mmUse[ms::DstAdPeak]) peak += mm[ms::DstAdPeak] * 0.5f;
                    if (mmUse[ms::DstAdMorph]) morph = juce::jlimit (0.0f, 1.0f, morph + mm[ms::DstAdMorph] * 0.5f);
                    const float hz = adNeedHz ? (float) (stA * vsr) : 0.0f;
                    v.adEnv *= adBenvCoef;
                    v.adAge += 16.0f / (float) vsr;
                    if (bright != v.adLastB || peak != v.adLastP || morph != v.adLastM || std::abs (hz - v.adLastF) > 0.002f * hz || adSig != v.adSig)
                    {
                        v.adLastM = morph; v.adLastF = hz;
                        in.additiveSpectrum (v.adAmp, bright, peak, morph, adNeedHz ? hz : 261.63f);
                        float sum2 = 0.0f;
                        for (int k = 0; k < adN; ++k) sum2 += v.adAmp[k] * v.adAmp[k];
                        v.adNorm = 0.85f / std::sqrt (juce::jmax (1.0e-6f, sum2));
                        v.adLastB = bright; v.adLastP = peak;
                    }
                    v.adSt = stA; v.adSig = adSig;
                    // partials near half the sample rate would alias: they fade out between 0.42 and 0.47 of it, so a pitch bend or a
                    // vibrato near the top does not switch them on and off with a click
                    const float stf = (float) stA;
                    for (int k = 0; k < adN; ++k)
                    {
                        const float room = (0.47f - adRatio[k] * stf) * 20.0f;
                        float a = room >= 1.0f ? v.adAmp[k] * v.adNorm : room > 0.0f ? v.adAmp[k] * v.adNorm * room : 0.0f;
                        if (adBloomOn) a *= juce::jlimit (0.0f, 1.0f, (v.adAge - adBloomT * (float) k / (float) adN) / adBloomFade);
                        if (adDampOn) { v.adDampA[k] *= adDampMul[k]; a *= v.adDampA[k]; }
                        if (adShimOn)
                        {
                            v.adShPh[k] += adShimInc * (0.35f + 0.65f * (float) ((k * 37) % 17) / 16.0f);
                            if (v.adShPh[k] > MathConstants<float>::twoPi) v.adShPh[k] -= MathConstants<float>::twoPi;
                            a *= 1.0f - in.adShimmer * (0.5f + 0.5f * std::sin (v.adShPh[k]));
                        }
                        v.adDA[k] = (a - v.adA[k]) * (1.0f / 16.0f);
                        for (int c = 0; c < 2; ++c)   // keep the rotating points on the unit circle
                        {
                            const float m = 1.5f - 0.5f * (v.adX[c][k] * v.adX[c][k] + v.adY[c][k] * v.adY[c][k]);
                            v.adX[c][k] *= m; v.adY[c][k] *= m;
                        }
                    }
                }
                float oL = 0.0f, oR = 0.0f;
                for (int k = 0; k < adN; ++k)
                {
                    const float a = (v.adA[k] += v.adDA[k]);
                    const float x0 = v.adX[0][k], y0 = v.adY[0][k], x1 = v.adX[1][k], y1 = v.adY[1][k];
                    if (adPanOn) { oL += a * adGL[k] * y0; oR += a * adGR[k] * y1; }
                    else { oL += a * y0; oR += a * y1; }
                    v.adX[0][k] = x0 * v.adC[0][k] - y0 * v.adS[0][k]; v.adY[0][k] = x0 * v.adS[0][k] + y0 * v.adC[0][k];
                    v.adX[1][k] = x1 * v.adC[1][k] - y1 * v.adS[1][k]; v.adY[1][k] = x1 * v.adS[1][k] + y1 * v.adC[1][k];
                }
                sL += adWA * oL + adWB * oR; sR += adWA * oR + adWB * oL;
                if (lay) { fold (2, sL, sR); sL = sR = 0.0f; }
            }
            if (useVw)
            {
                // Vowel (0.3.247): a voice through five formant resonators in a row (VowelModel.h). The source is the glottal pulse (the vocal folds), a saw,
                // a narrow buzz or only breath; the breath noise pulses with the air flow. Where the vowel stands (between A and B, or moving) and the
                // resonators are refreshed every 16 samples.
                if (! v.vwInit)
                {
                    v.vwInit = true; v.vwTick = 0; v.vwPh = 0.0; v.vwAge = 0.0; v.vwStepPh = 1.0f; v.vwVibPh = 0.0f; v.vwHp = 0.0f; v.vwMot = 0.0f;
                    v.vwFrom[0] = v.vwTo[0] = in.vwX; v.vwFrom[1] = v.vwTo[1] = in.vwY; v.vwFrom[2] = v.vwTo[2] = in.vwRound;
                    for (auto& side : v.vwR) for (auto& f : side) { f[0] = 1.0f; f[1] = f[2] = f[3] = f[4] = 0.0f; }
                    v.vwLp = 0.0f;
                }
                if (--v.vwTick <= 0)
                {
                    v.vwTick = 16;
                    const float dt = 16.0f / (float) vsr, rate = juce::jlimit (0.05f, 20.0f, in.vwRate);
                    v.vwAge += dt;
                    float pl[3];
                    if (in.vwMotion == 3)   // talk: a new vowel at every step; the way there takes a third of the step
                    {
                        v.vwStepPh += dt * rate;
                        if (v.vwStepPh >= 1.0f)
                        {
                            v.vwStepPh -= std::floor (v.vwStepPh);
                            for (int c = 0; c < 3; ++c) v.vwFrom[c] = v.vwNow[c] >= 0.0f ? v.vwNow[c] : v.vwTo[c];
                            const auto& nv = vowel::named();
                            v.rng ^= v.rng << 13; v.rng ^= v.rng >> 17; v.rng ^= v.rng << 5;
                            const auto& p = nv[(size_t) (v.rng % (unsigned) nv.size())];
                            v.vwTo[0] = p.x; v.vwTo[1] = p.y; v.vwTo[2] = p.round;
                        }
                        const float u = juce::jmin (1.0f, v.vwStepPh * 3.0f), s = u * u * (3.0f - 2.0f * u);
                        for (int c = 0; c < 3; ++c) pl[c] = v.vwFrom[c] + (v.vwTo[c] - v.vwFrom[c]) * s;
                    }
                    else
                    {
                        float m = juce::jlimit (0.0f, 1.0f, in.vwMorph);
                        if (in.vwMotion == 1) { const float u = juce::jmin (1.0f, (float) v.vwAge * rate); m += (1.0f - m) * u * u * (3.0f - 2.0f * u); }   // sweep: from Morph to B once
                        else if (in.vwMotion == 2)   // cycle: between Morph and B and back
                        {
                            v.vwMot += dt * rate; v.vwMot -= std::floor (v.vwMot);
                            m += (1.0f - m) * (0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * v.vwMot));
                        }
                        m += posMod;
                        if (mmUse[ms::DstAdMorph]) m += mm[ms::DstAdMorph] * 0.5f;
                        m = juce::jlimit (0.0f, 1.0f, m);
                        pl[0] = in.vwX + (in.vwXB - in.vwX) * m; pl[1] = in.vwY + (in.vwYB - in.vwY) * m; pl[2] = in.vwRound + (in.vwRoundB - in.vwRound) * m;
                    }
                    for (int c = 0; c < 3; ++c) v.vwNow[c] = pl[c];
                    auto fo = vowel::at (pl[0], pl[1], pl[2], in.vwShift + v.mpeFilt * 3.0f, in.vwReso);   // (MPE pressure / slide: a smaller throat)
                    vowel::shape (fo, { in.vwLip, in.vwJaw, in.vwTip, in.vwPalate, in.vwThroat, in.vwNasal });   // the mouth (0.3.254)
                    if (in.vwNasal > 0.0f)   // the nose: each resonance and its notch; the level between what the pair takes from the highs and adds below
                    {
                        const float mul = std::exp2 (juce::jlimit (-24.0f, 24.0f, in.vwShift) / 12.0f);
                        float ratio = 1.0f;
                        for (int k = 0; k < 2; ++k)
                        {
                            vowel::Reso po, ze; po.set (vowel::nosePole (k) * mul, vowel::noseBw (k), vsr); ze.set (vowel::noseZero (k, in.vwNasal) * mul, vowel::noseBw (k), vsr);
                            float* a = v.vwR[1][k]; a[0] = po.a; a[1] = po.b; a[2] = po.c;
                            float* z = v.vwR[1][2 + k]; z[0] = 1.0f / ze.a; z[1] = -ze.b / ze.a; z[2] = -ze.c / ze.a;
                            ratio *= ze.a / po.a;
                        }
                        v.vwNoseG = std::pow (ratio, 0.12f);
                    }
                    if (in.vwTeeth > 0.0f) { vowel::Reso rz; rz.set (juce::jmin (6200.0f, 0.4f * (float) vsr), 2600.0f, vsr); float* a = v.vwR[1][4]; a[0] = rz.a; a[1] = rz.b; a[2] = rz.c; }
                    for (int k = 0; k < vowel::kFormants; ++k)
                    {
                        vowel::Reso rz; rz.set (fo.f[k], fo.bw[k], vsr);
                        v.vwR[0][k][0] = rz.a; v.vwR[0][k][1] = rz.b; v.vwR[0][k][2] = rz.c;
                    }
                    // the level: narrow formants ring louder (measured: about bandwidth ^ -0.41), and a note above the first formant loses the boost of
                    // the resonators below it: what the row of resonators does to the fundamental is measured and made up for (up to x8)
                    float g = 0.43f * std::exp2 (0.41f * (1.6f - 3.2f * juce::jlimit (0.0f, 1.0f, in.vwReso)));
                    const double w0 = MathConstants<double>::twoPi * juce::jlimit (1.0e-6, 0.45, st);
                    double h = 1.0;
                    for (int k = 0; k < vowel::kFormants; ++k)
                    {
                        const double a = v.vwR[0][k][0], b = v.vwR[0][k][1], c = v.vwR[0][k][2];
                        const double re = 1.0 - b * std::cos (w0) - c * std::cos (2.0 * w0), im = b * std::sin (w0) + c * std::sin (2.0 * w0);
                        h *= std::abs (a) / juce::jmax (1.0e-9, std::sqrt (re * re + im * im));
                    }
                    if (h < 1.0) g *= (float) juce::jmin (8.0, std::pow (1.0 / juce::jmax (1.0e-6, h), 0.7));
                    v.vwGain = g;
                }
                double stp = st;
                if (in.vwVib > 0.0f)   // vibrato that comes in a little after the start of the note
                {
                    v.vwVibPh += (float) (juce::jlimit (0.5f, 12.0f, in.vwVibRate) / vsr); if (v.vwVibPh >= 1.0f) v.vwVibPh -= 1.0f;
                    const float on = juce::jlimit (0.0f, 1.0f, ((float) v.vwAge - 0.15f) * 2.0f);
                    stp *= std::exp2 ((double) (in.vwVib * on * std::sin (MathConstants<float>::twoPi * v.vwVibPh)) / 12.0);
                }
                stp = juce::jlimit (1.0e-7, 0.45, stp);
                v.vwPh += stp; if (v.vwPh >= 1.0) v.vwPh -= std::floor (v.vwPh);
                auto blep = [stp] (double t)   // the band limit of a step at phase 0 (polyBLEP)
                {
                    if (t < stp) { const double x = t / stp; return (float) (x + x - x * x - 1.0); }
                    if (t > 1.0 - stp) { const double x = (t - 1.0) / stp; return (float) (x * x + x + x + 1.0); }
                    return 0.0f;
                };
                float flow = 0.0f, src = 0.0f;
                switch (in.vwSource)
                {
                    case 1: src = (float) (2.0 * v.vwPh - 1.0) - blep (v.vwPh); flow = (float) v.vwPh; src *= 0.8f; break;   // saw
                    case 2:   // buzz: a narrow pulse
                    {
                        const double w = 0.12;
                        double t2 = v.vwPh - w; if (t2 < 0.0) t2 += 1.0;
                        src = (v.vwPh < w ? 1.0f : 0.0f) - (float) w + 0.5f * blep (v.vwPh) - 0.5f * blep (t2);
                        flow = v.vwPh < w ? 1.0f : 0.0f; src *= 1.6f;
                        break;
                    }
                    case 3: flow = 1.0f; break;   // whisper: only breath
                    default:   // the voice: the glottal pulse, its sharp closing band-limited
                    {
                        const float open = 0.8f - 0.5f * juce::jlimit (0.0f, 1.0f, in.vwTension);
                        src = vowel::glottal (v.vwPh, open, flow);
                        double tc = v.vwPh - (double) open; if (tc < 0.0) tc += 1.0;
                        src += 0.25f * MathConstants<float>::pi * blep (tc);
                        src *= 0.75f;
                        break;
                    }
                }
                v.rng ^= v.rng << 13; v.rng ^= v.rng >> 17; v.rng ^= v.rng << 5;
                const float nz = (float) (v.rng & 0xffffff) / 8388608.0f - 1.0f;
                v.vwNz += 0.6f * (nz - v.vwNz);   // (breath is a little darker than white noise)
                const float br = in.vwSource == 3 ? 2.2f : juce::jlimit (0.0f, 1.0f, in.vwBreath) * 0.55f;
                float x = src + v.vwNz * br * (0.3f + 0.7f * flow);
                for (int k = 0; k < vowel::kFormants; ++k)
                {
                    float* f = v.vwR[0][k];
                    const float y = f[0] * x + f[1] * f[3] + f[2] * f[4];
                    f[4] = f[3]; f[3] = y; x = y;
                }
                if (in.vwNasal > 0.0f)
                {
                    for (int k = 0; k < 2; ++k) { float* f = v.vwR[1][k]; const float y = f[0] * x + f[1] * f[3] + f[2] * f[4]; f[4] = f[3]; f[3] = y; x = y; }
                    for (int k = 2; k < 4; ++k) { float* f = v.vwR[1][k]; const float y = f[0] * x + f[1] * f[3] + f[2] * f[4]; f[4] = f[3]; f[3] = x; x = y; }
                    x *= v.vwNoseG;
                }
                x *= v.vwGain;
                v.vwHp += 0.0015f * (x - v.vwHp);   // (no slow drift away from zero)
                float o = x - v.vwHp;
                if (in.vwTeeth > 0.0f)   // the air that hisses between the teeth: it does not go through the throat
                {
                    float* f = v.vwR[1][4];
                    const float y = f[0] * (nz - v.vwNz) + f[1] * f[3] + f[2] * f[4];
                    f[4] = f[3]; f[3] = y;
                    o += y * juce::jmin (1.0f, in.vwTeeth) * 0.30f * (0.4f + 0.6f * flow);
                }
                if (in.vwLip < 0.0f)   // lips that close: the sound stays behind them
                {
                    { const float w = MathConstants<float>::twoPi * 750.0f / (float) vsr; v.vwLp += w / (1.0f + w) * (o - v.vwLp); }
                    const float k = 0.85f * juce::jmin (1.0f, -in.vwLip);
                    o = o * (1.0f - k) + v.vwLp * 1.2f * k;
                }
                sL += o; sR += o;
            }
            if (useSmp)
            {
                // Sample layer: the instrument's own sample at the pitch of the note (the root note plays it as recorded); it plays once or loops
                if (! v.smpDone)
                {
                    const bool pts = in.loopEnd > in.loopStart && in.loopStart >= 0 && in.loopEnd <= len;
                    const double ls = pts ? (double) in.loopStart : 0.0, le = pts ? (double) in.loopEnd : (double) len;
                    const bool loopOn = in.lySmpLoop != 0 && le - ls > 2.0;
                    if (loopOn && v.smpPos >= le) { v.smpPos -= (le - ls) * std::floor ((v.smpPos - ls) / (le - ls)); v.smpWrapped = true; }
                    const int ip = (int) v.smpPos;
                    int ip1 = ip + 1;
                    if (loopOn && ip1 >= (int) le) ip1 = (int) ls + (ip1 - (int) le);   // (the last frame of the loop is interpolated towards its first: no click at the seam)
                    if (ip < 0 || ip1 >= len) v.smpDone = true;
                    else
                    {
                        const float fr = (float) (v.smpPos - (double) ip);
                        float a, b;
                        if (hqv)
                        {
                            hq::SincRead rdr;
                            rdr.set (v.smpPos, stS * smpK);
                            auto read = [&] (const float* s) { return loopOn ? rdr.atLoop (s, len, (int) ls, (int) le, false, v.smpWrapped) : rdr.at (s, len); };
                            a = read (s0); b = s1 != nullptr ? read (s1) : a;
                        }
                        else
                        {
                            a = s0[ip] + (s0[ip1] - s0[ip]) * fr;
                            b = s1 != nullptr ? s1[ip] + (s1[ip1] - s1[ip]) * fr : a;
                        }
                        fold (4, a, b);
                        v.smpPos += stS * smpK;
                    }
                }
            }
            if (useWt || useOsc)
            {
                float oL = 0.0f, oR = 0.0f;   // (the oscillator layer, when the wavetable layer sounds too)
                double fmOff = 0.0;
                if (fmOn)
                {
                    v.phFm += st * (double) in.fmRatio;
                    v.phFm -= std::floor (v.phFm);
                    float fmScale = 1.0f;
                    if (in.fmEnv != 0.0f) { const float e = std::abs (in.fmEnv); fmScale = 1.0f - e + e * (in.fmEnv > 0.0f ? v.fenv : 1.0f - v.fenv); }
                    if (fmMod != 0.0f) fmScale = juce::jmax (0.0f, fmScale * (1.0f + fmMod));
                    float fmIdx = fmIndex;
                    if (mmUse[ms::DstFm]) { const float a = juce::jlimit (0.0f, 1.0f, in.fmAmount + mm[ms::DstFm] * 0.5f); fmIdx = a * a * 1.5f; }
                    fmOff = (double) (fmIdx * fmScale) * std::sin (MathConstants<double>::twoPi * v.phFm) + fbK * (double) v.fbPrev;
                    if (b2aOn) fmOff += (double) fmB2AIdx * (double) v.o2Prev;   // (the last sample of oscillator 2: one sample late, so no loop)
                }
                // wavetable: the two frames around the position, from the octave copy that has no harmonics above Nyquist at this pitch
                const float* wA = nullptr; const float* wB = nullptr; float wFr = 0.0f;
                const float* wC = nullptr; const float* wD = nullptr; float wFrB = 0.0f, wPosN = 0.0f, wMixB = in.wtMixB;   // layer B; the position 0..1; its mix
                int lv = 0;
                if (useWt)
                {
                    if (mmWarp)   // the warp amount from the matrix: warp 1 is rebuilt every 8 samples
                    {
                        if ((v.mmCount++ & 7) == 0)
                        {
                            wk1 = warpConsts (in.wtWarpMode, juce::jlimit (0.0f, 1.0f, in.wtWarp + mm[ms::DstWtWarp]));
                            warpSyncAll = (wk1.mode == 2 ? wk1.sync : 1.0) * (wk2.mode == 2 ? wk2.sync : 1.0);
                        }
                    }
                    const float mmWt = mmUse[ms::DstWtPos] ? mm[ms::DstWtPos] * 0.5f : 0.0f;
                    wPosN = juce::jlimit (0.0f, 1.0f, in.wtPos + in.wtEnv * v.wenv + posMod + wtPosOff + v.mpeFilt * 0.1f + mmWt);
                    v.wPos = wPosN;
                    const float wp = wPosN * (float) (SynthTables::kFrames - 1);
                    const float mmWtB = mmPosB ? mm[ms::DstWtPosB] * 0.5f : 0.0f;
                    const float wpB = wtLayerB ? juce::jlimit (0.0f, 1.0f, in.wtPosB + in.wtEnv * v.wenv + posMod + wtPosOff + v.mpeFilt * 0.1f + mmWt + mmWtB) * (float) (SynthTables::kFrames - 1) : 0.0f;
                    if (mmMixB || lfoMixB) wMixB = juce::jlimit (0.0f, 1.0f, in.wtMixB + mixBMod + (mmMixB ? mm[ms::DstWtMixB] : 0.0f));   // (an untouched mix stays exactly what was set)
                    v.wenv *= wenvCoef;
                    const int f0 = juce::jmin (SynthTables::kFrames - 2, (int) wp);
                    wFr = wp - (float) f0;
                    for (double hh = stW * warpSyncAll * (SynthTables::kSize * 0.75); hh > 1.0 && lv < SynthTables::kLevels - 1; hh *= 0.5) ++lv;
                    wA = tabs.frameFor (wtU, wtT, lv, f0); wB = tabs.frameFor (wtU, wtT, lv, f0 + 1);
                    if (in.wtStep != 0) { if (wFr >= 0.5f) wA = wB; wFr = 0.0f; }   // stepped: the nearest frame, no blend
                    if (wtLayerB)
                    {
                        const int fb = juce::jmin (SynthTables::kFrames - 2, (int) wpB);
                        wFrB = wpB - (float) fb;
                        wC = tabs.frameFor (wtU, wtTB, lv, fb); wD = tabs.frameFor (wtU, wtTB, lv, fb + 1);
                        if (in.wtStep != 0) { if (wFrB >= 0.5f) wC = wD; wFrB = 0.0f; }
                    }
                }
                const bool scatter = syn && ! lay && in.uniScatter > 0.0f;
                if (scatter)
                {
                    auto rnd = [&v] { v.rng ^= v.rng << 13; v.rng ^= v.rng >> 17; v.rng ^= v.rng << 5; return (float) (v.rng & 0xffffff) / 16777216.0f; };
                    if (! v.scInit)
                    {
                        v.scInit = true; v.scTick = 0; v.scAge = 0.0;
                        for (int k = 0; k < nUni; ++k)
                        {
                            // the voices share the cluster evenly (one in every slice of it, in a shuffled order), each with its own moment to set off
                            const float slot = ((float) ((k * 7) % nUni) + rnd()) / (float) nUni;
                            v.scFrom[k] = in.uniScatterAt + (slot * 2.0f - 1.0f) * in.uniScatter;
                            v.scWait[k] = 0.24f + 0.2f * rnd();
                            v.scRate[k] = 0.12f + 0.55f * rnd(); v.scPh[k] = rnd();
                            (k == 0 ? v.phase : v.uph[k]) = (double) rnd();
                        }
                    }
                    if (v.scTick-- <= 0)   // the pitches of now, every 32 samples
                    {
                        v.scTick = 31;
                        const double t = v.scAge / juce::jmax (0.5, (double) in.uniGather);
                        for (int k = 0; k < nUni; ++k)
                        {
                            const double x = juce::jlimit (0.0, 1.0, (t - v.scWait[k]) / (1.0 - v.scWait[k]));
                            const double g = x * x * x * (x * (x * 6.0 - 15.0) + 10.0);   // slow away, quick in the middle, a soft landing
                            const double wob = 0.45 * in.uniScatter * std::sin (MathConstants<double>::twoPi * (v.scPh[k] + v.scRate[k] * v.scAge));
                            const double semis = (1.0 - g) * (v.scFrom[k] + wob) + g * 12.0 * std::log2 (uniMul[k]);
                            v.scMul[k] = (float) std::exp2 (semis / 12.0);
                            int up = 0; for (double h = v.scMul[k]; h > 1.01 && up < 15; h *= 0.5) ++up;
                            v.scLv[k] = up;
                        }
                    }
                    v.scAge += 1.0 / vsr;
                }
                for (int k = 0; k < nUni; ++k)
                {
                  if (useWt || (useOsc && ! lay))   // the wavetable (or, with the Classic engine, the waveform) with the unison voices
                  {
                    const double dt = scatter ? juce::jmin (0.45, stW * (double) v.scMul[k]) : nUni > 1 ? stW * uniMul[k] : stW;
                    double& ph = k == 0 ? v.phase : v.uph[k];
                    ph += dt;
                    if (ph >= 1.0) ph -= 1.0;
                    double p = ph;
                    if (fmOn) { p += fmOff; p -= std::floor (p); }
                    float o;
                    if (useWt)
                    {
                        float win = 1.0f, bS = 0.0f;
                        const int lvUp = scatter ? v.scLv[k] : uniLv[k];
                        const ptrdiff_t up = lvUp > 0 ? (ptrdiff_t) juce::jmin (lvUp, SynthTables::kLevels - 1 - lv) * wtLvStride : 0;   // a stacked voice: a higher octave copy
                        if (warpUsesB)   // layer B as a modulator: its value at the unwarped phase
                        {
                            const double xb = p * SynthTables::kSize;
                            const int qb = juce::jlimit (0, SynthTables::kSize - 1, (int) xb);
                            const float fb2 = (float) (xb - qb);
                            const float* mC = wC + up; const float* mD = wD + up;
                            const float ma = mC[qb] + (mC[qb + 1] - mC[qb]) * fb2, mb = mD[qb] + (mD[qb + 1] - mD[qb]) * fb2;
                            bS = ma + (mb - ma) * wFrB;
                        }
                        if (! warpNew)
                            switch (warpMode)
                            {
                                case 1: p = p / (p + (1.0 - p) * warpBend); break;                                              // bend: the cycle leans to one side
                                case 2: win = (float) juce::jmin (1.0, (1.0 - p) * 24.0); p *= warpSync; p -= std::floor (p); break; // sync: restarts a faster cycle
                                case 3: p = p < warpSq ? p / warpSq * 0.5 : 0.5 + (p - warpSq) / (1.0 - warpSq) * 0.5; break;   // squeeze: first half shorter
                                case 4: p = std::floor (p * warpSteps) / warpSteps; break;                                      // quantise: stepped, lo-fi
                                case 5: p = (1.0 - std::abs (2.0 * p - 1.0)) * warpMirror; break;                               // mirror: forwards then backwards through the first part
                                case 6: p += warpFb * (double) v.wfb[k]; p -= std::floor (p); break;                            // feedback: the voice bends its own phase
                                default: break;
                            }
                        else
                        {
                            p = warpPhase (wk1, p, win, v.wfb[k], bS);
                            if (warp2On) p = warpPhase (wk2, p, win, v.wfb[k], bS);
                        }
                        const double x = p * SynthTables::kSize;
                        const int q = juce::jlimit (0, SynthTables::kSize - 1, (int) x);
                        const float fr = (float) (x - q);
                        const float* kA = wA + up; const float* kB = wB + up; float kFr = wFr;
                        if (wtSpreadOn)   // this unison voice reads a little before or after the position
                        {
                            const float wk = juce::jlimit (0.0f, 1.0f, wPosN + ((float) k / (float) (nUni - 1) - 0.5f) * in.wtSpread * 0.5f) * (float) (SynthTables::kFrames - 1);
                            const int fk = juce::jmin (SynthTables::kFrames - 2, (int) wk);
                            kFr = wk - (float) fk; kA = tabs.frameFor (wtU, wtT, lv, fk) + up; kB = tabs.frameFor (wtU, wtT, lv, fk + 1) + up;
                            if (in.wtStep != 0) { if (kFr >= 0.5f) kA = kB; kFr = 0.0f; }
                        }
                        const float a = kA[q] + (kA[q + 1] - kA[q]) * fr, b = kB[q] + (kB[q + 1] - kB[q]) * fr;
                        o = (a + (b - a) * kFr) * win;
                        if (wtMixBOn)
                        {
                            const float* mC = wC + up; const float* mD = wD + up;
                            const float a2 = mC[q] + (mC[q + 1] - mC[q]) * fr, b2 = mD[q] + (mD[q + 1] - mD[q]) * fr;
                            o += wMixB * ((a2 + (b2 - a2) * wFrB) * win - o);
                        }
                        if (warpUsesB)   // layer B on the level: AM keeps the sound and adds movement, RM replaces it with the product
                        {
                            if (wk1.mode == 12) o *= 1.0f + (float) wk1.amt * bS; else if (wk1.mode == 13) o += (float) wk1.amt * (o * bS - o);
                            if (wk2.mode == 12) o *= 1.0f + (float) wk2.amt * bS; else if (wk2.mode == 13) o += (float) wk2.amt * (o * bS - o);
                        }
                        if (wtFoldOn) o += wtFoldMix * (std::sin (o * wtFoldGain) - o);
                        if (wk1.mode == 6 || wk2.mode == 6) v.wfb[k] = o;
                    }
                    else o = oscSample (in.wave, p, dt, pw, v.rng) * (in.wave == Instrument::Noise ? nzG : 1.0f);
                    sL += o * uniL[k] * MathConstants<float>::sqrt2 * uniNorm;
                    sR += o * uniR[k] * MathConstants<float>::sqrt2 * uniNorm;
                  }
                  if (lay && useOsc)   // the oscillator layer next to the wavetable layer: the waveform of oscillator 1, its own unison phases
                  {
                    const double dt = nUni > 1 ? stO * uniMul[k] : stO;
                    double& ph = k == 0 ? v.oph : v.ouph[k];
                    ph += dt;
                    if (ph >= 1.0) ph -= 1.0;
                    double p = ph;
                    if (fmOn) { p += fmOff; p -= std::floor (p); }
                    const float o = oscSample (in.wave, p, dt, pw, v.rng) * (in.wave == Instrument::Noise ? nzG : 1.0f);
                    oL += o * uniL[k] * MathConstants<float>::sqrt2 * uniNorm;
                    oR += o * uniR[k] * MathConstants<float>::sqrt2 * uniNorm;
                  }
                }
                if (lay)
                {
                    if (useWt) { fold (0, sL, sR); sL = sR = 0.0f; }
                    if (useOsc) fold (3, oL, oR);
                }
            }
            if (fbK > 0.0) v.fbPrev = lay ? 0.5f * (b1L + b2L + bdL + b1R + b2R + bdR) : 0.5f * (sL + sR);
            if (a2bOn) v.o1Prev = lay ? 0.5f * (b1L + b2L + bdL + b1R + b2R + bdR) : 0.5f * (sL + sR);
            float extra = 0.0f, ringF = 1.0f;
            float mix2e = in.mix2, subE = in.subLevel, noiseE = in.noiseLevel;   // (the levels of oscillator 2, sub and noise, with the matrix on top)
            if (mmUse[ms::DstOsc2]) mix2e = juce::jmax (0.0f, mix2e + mm[ms::DstOsc2] * 0.5f);
            if (mmUse[ms::DstSub]) subE = juce::jmax (0.0f, subE + mm[ms::DstSub] * 0.5f);
            if (mmUse[ms::DstNoise]) noiseE = juce::jmax (0.0f, noiseE + mm[ms::DstNoise] * 0.5f);
            if (mix2e > 0.0f || b2aOn)   // (with FM from oscillator 2 it runs when it is silent too: it is the modulator then)
            {
                if (in.osc2Mode == 2)   // hard sync: oscillator 2 starts over every time the cycle of the note does
                {
                    v.phSyncM += st;
                    if (v.phSyncM >= 1.0) { v.phSyncM -= 1.0; v.ph2 = v.phSyncM * ratio2; v.ph2 -= std::floor (v.ph2); }
                }
                v.ph2 += st * ratio2;
                if (v.ph2 >= 1.0) v.ph2 -= 1.0;
                double p2 = v.ph2;
                if (a2bOn) { p2 += (double) fmA2BIdx * (double) v.o1Prev; p2 -= std::floor (p2); }
                const float o2 = oscSample (in.wave2, p2, st * ratio2, pw, v.rng) * (in.wave2 == Instrument::Noise ? nzG : 1.0f);
                if (b2aOn) v.o2Prev = o2;
                if (mix2e <= 0.0f) { /* modulator only: nothing is added to the mix */ }
                else if (in.osc2Mode == 1)   // ring modulation: the voice times oscillator 2
                {
                    if (lay) ringF = 1.0f + mix2e * (o2 - 1.0f);   // (the same factor on every layer: the buses are scaled below)
                    else { sL += mix2e * (sL * o2 - sL); sR += mix2e * (sR * o2 - sR); }
                }
                else extra += mix2e * o2;
            }
            if (subE > 0.0f)
            {
                v.phSub += st * (in.subOct == 2 ? 0.25 : 0.5);
                if (v.phSub >= 1.0) v.phSub -= 1.0;
                extra += subE * (in.subWave == 0 ? (float) std::sin (MathConstants<double>::twoPi * v.phSub) : oscSample (in.subWave, v.phSub, st * 0.5, 0.5, v.rng) * (in.subWave == Instrument::Noise ? nzG : 1.0f));
            }
            if (noiseE > 0.0f)
            {
                float w = v.nzHeld;
                if (v.nzLeft > 0) --v.nzLeft;
                else
                {
                    w = oscSample (Instrument::Noise, 0.0, 0.0, 0.5, v.rng);
                    if (in.noiseColor == 1) { v.nz0 = 0.99886f * v.nz0 + w * 0.0555179f; v.nz1 = 0.99332f * v.nz1 + w * 0.0750759f; v.nz2 = 0.96900f * v.nz2 + w * 0.1538520f; w = (v.nz0 + v.nz1 + v.nz2 + w * 0.1848f) * 0.9f; }
                    else if (in.noiseColor == 2) { v.nz0 = (v.nz0 + 0.02f * w) / 1.02f; w = juce::jlimit (-1.0f, 1.0f, v.nz0 * 8.0f); }
                    else if (in.noiseColor == 3) { const float x = w; w = (x - v.nzPrev) * 0.7f; v.nzPrev = x; }
                    v.nzHeld = w; v.nzLeft = osNow - 1;
                }
                extra += noiseE * w;
            }
            if (lay)
            {
                // the layers are on three buses: into filter 1 (here in sL / sR), into filter 2 and straight to the output. Oscillator 2 (ring), sub and noise join
                // the bus their route says; the ring factor and the level normaliser are the same for every bus.
                const float kk = ringF * extraNorm, ex = extra * extraNorm;
                b1L *= kk; b1R *= kk; b2L *= kk; b2R *= kk; bdL *= kk; bdR *= kk;
                if (ex != 0.0f)
                {
                    if (in.lyExtraRoute == 0 || in.lyExtraRoute == 2) { b1L += ex; b1R += ex; }
                    if (in.lyExtraRoute == 1 || in.lyExtraRoute == 2) { b2L += ex; b2R += ex; }
                    if (in.lyExtraRoute == 3) { bdL += ex; bdR += ex; }
                }
                sL = b1L; sR = b1R;
            }
            else
            {
                sL = (sL + extra) * extraNorm;
                sR = (sR + extra) * extraNorm;
            }

            if (filt)
            {
                if ((v.fcount++ & 7) == 0)
                {
                    const float oct = in.fltEnv * 6.0f * v.fenv + (lfoOn && in.lfoTarget == Instrument::LfoFilter ? lfo * lfoD * 3.0f : 0.0f)
                                    + in.fltKey * (float) (v.note - 60) / 12.0f;
                    float octAll = oct;
                    if (in.fltVel != 0.0f) octAll += in.fltVel * 3.0f * (v.vol - 1.0f);
                    if (lfo2On && in.lfo2Target == 2) octAll += lfo2 * lfo2D * 3.0f;
                    octAll += v.mpeFilt;   // MPE pressure / slide
                    if (mmUse[ms::DstCut1]) octAll += mm[ms::DstCut1] * 4.0f;
                    const float fc = juce::jlimit (20.0f, fcMax, in.cutoff * std::exp2 (octAll));
                    v.wCut = fc;
                    const float rs = juce::jlimit (0.0f, 1.0f, in.reso + resoMod);
                    const float push = 1.0f + 2.0f * in.fltDrive;   // (the filter drive also drives the filter circuit itself)
                    if (ladder) v.cLk.setK (fc, (float) vsr, juce::jmin (3.98f, 4.0f * rs), 4, 0.75f, 0.1f * push);   // (the edge of self-oscillation is 4: the classic voice stays just below it)
                    else v.cKa.setK (fc, (float) vsr, 2.0f - 1.95f * rs, 0.12f * push);
                }
                float* ch[2] = { &sL, &sR };
                const float sc = ! ladder && (in.filtType == Instrument::BandPass || in.filtType == Instrument::Notch) ? v.cKa.k
                               : in.filtType == Instrument::Morph ? 1.0f + mBp * (v.cKa.k - 1.0f) : 1.0f;   // the level inside the filter (see va::SvfS)
                auto stage = [&] (float x, va::SvfS& f) -> float   // one state-variable stage (12 dB per octave)
                {
                    float lp, bp, hp;
                    f.run (v.cKa, x, lp, bp, hp, sc);
                    return in.filtType == Instrument::LowPass ? lp : in.filtType == Instrument::HighPass ? hp
                         : in.filtType == Instrument::Notch ? x - bp
                         : in.filtType == Instrument::Peak ? lp - hp
                         : in.filtType == Instrument::Morph ? mLp * lp + mBp * bp + mHp * hp : bp;
                };
                for (int c = 0; c < 2; ++c)
                {
                    float x = *ch[c];
                    if (fdOn) x = hqv ? v.shF[c].tanh ((double) x * fdG) * fdN : std::tanh (x * fdG) * fdN;
                    if (ladder) x = v.cLad[c].process (v.cLk, x);
                    else
                    {
                        x = stage (x, v.cA[c]);
                        if (slope24) x = stage (x, v.cB[c]);
                    }
                    *ch[c] = x;
                }
            }
            if (lay)   // filter 2 and the straight bus: serial = filter 2 hears filter 1 as well as its own layers; parallel = it only hears its own, and the outputs add
            {
                float x2L = b2L, x2R = b2R;
                if (in.f2Mode == 0) { x2L += sL; x2R += sR; }
                if (f2On)
                {
                    if ((v.f2count++ & 7) == 0)
                    {
                        float octAll = in.f2Env * 6.0f * v.fenv + in.f2Key * (float) (v.note - 60) / 12.0f + v.mpeFilt;
                        if (lfoOn && in.lfoTarget == Instrument::LfoFilter) octAll += lfo * lfoD * 3.0f;
                        if (lfo2On && in.lfo2Target == 2) octAll += lfo2 * lfo2D * 3.0f;
                        if (mmUse[ms::DstCut2]) octAll += mm[ms::DstCut2] * 4.0f;
                        const float fc = juce::jlimit (20.0f, fcMax, in.f2Cut * std::exp2 (octAll));
                        v.cK2.setK (fc, (float) vsr, 2.0f - 1.95f * juce::jlimit (0.0f, 1.0f, in.f2Reso + (mmUse[ms::DstReso2] ? mm[ms::DstReso2] * 0.5f : 0.0f)), 0.12f);
                    }
                    float* ch2[2] = { &x2L, &x2R };
                    const bool band2 = in.f2Type == 3 || in.f2Type == 4;
                    for (int c = 0; c < 2; ++c)
                    {
                        const float x = *ch2[c];
                        float lp, bp, hp;
                        v.c2[c].run (v.cK2, x, lp, bp, hp, band2 ? v.cK2.k : 1.0f);
                        *ch2[c] = in.f2Type == 1 ? lp : in.f2Type == 2 ? hp : in.f2Type == 3 ? bp : x - bp;   // low-pass, high-pass, band-pass, notch
                    }
                }
                if (in.f2Mode == 0) { sL = x2L + bdL; sR = x2R + bdR; }
                else { sL += x2L + bdL; sR += x2R + bdR; }
            }
            if (in.drive > 0.0f || driveMod != 0.0f)
            {
                float dg = driveGain, dn = driveNorm;
                if (driveMod != 0.0f) { dg = 1.0f + juce::jlimit (0.0f, 1.0f, in.drive + driveMod) * 9.0f; dn = 1.0f / std::tanh (dg); }
                if (hqv)   // the same four curves without the tones that fold back (0.3.264)
                {
                    float* ch[2] = { &sL, &sR };
                    const float b = std::tanh (0.35f);
                    for (int c = 0; c < 2; ++c)
                    {
                        const double x = (double) *ch[c] * dg;
                        *ch[c] = in.driveMode == 0 ? v.shD[c].tanh (x) * dn : in.driveMode == 1 ? v.shD[c].clip (x) : in.driveMode == 2 ? v.shD[c].fold (x * 1.2) : (v.shD[c].tanh (x + 0.35) - b) * dn;
                    }
                }
                else if (in.driveMode == 0) { sL = std::tanh (sL * dg) * dn; sR = std::tanh (sR * dg) * dn; }
                else if (in.driveMode == 1) { sL = juce::jlimit (-1.0f, 1.0f, sL * dg); sR = juce::jlimit (-1.0f, 1.0f, sR * dg); }   // hard clip
                else if (in.driveMode == 2) { sL = std::sin (sL * dg * 1.2f); sR = std::sin (sR * dg * 1.2f); }                       // wavefold
                else { const float b = std::tanh (0.35f); sL = (std::tanh (sL * dg + 0.35f) - b) * dn; sR = (std::tanh (sR * dg + 0.35f) - b) * dn; }   // tube: asymmetric
            }
            if (crushOn)   // lo-fi: hold every Nth sample (downsampling) and round to fewer bits
            {
                if (v.crCount-- <= 0)
                {
                    v.crCount = crushHold - 1;
                    v.crL = crushQ > 0.0f ? std::round (sL * crushQ) / crushQ : sL;
                    v.crR = crushQ > 0.0f ? std::round (sR * crushQ) / crushQ : sR;
                }
                sL = v.crL; sR = v.crR;
            }
            if (lfo2On && in.lfo2Target == 4)   // auto-pan
            {
                const float pan = lfo2 * lfo2D;
                sL *= 1.0f - juce::jmax (0.0f, pan);
                sR *= 1.0f + juce::jmin (0.0f, pan);
            }
            if (panMod != 0.0f) { sL *= 1.0f - juce::jmax (0.0f, panMod); sR *= 1.0f + juce::jmin (0.0f, panMod); }
            if (tiltOn)   // tone tilt: the part below ~700 Hz and the part above it get opposite gains
            {
                v.tl[0] += tiltA * (sL - v.tl[0]); v.tl[1] += tiltA * (sR - v.tl[1]);
                sL = v.tl[0] * tiltLo + (sL - v.tl[0]) * tiltHi;
                sR = v.tl[1] * tiltLo + (sR - v.tl[1]) * tiltHi;
            }
            if (widthOn) { const float m = 0.5f * (sL + sR), sd = 0.5f * (sL - sR) * in.width; sL = m + sd; sR = m - sd; }
            if (warmOn)   // warmth: a slightly lopsided saturation, blended in (its harmonics make a thin sound audible on small speakers)
            {
                const float wl = ((hqv ? v.shW[0].tanh (warmG * sL + warmB) : std::tanh (warmG * sL + warmB)) - warmTb) * warmNorm, wr = ((hqv ? v.shW[1].tanh (warmG * sR + warmB) : std::tanh (warmG * sR + warmB)) - warmTb) * warmNorm;
                sL += warmMix * (wl - sL); sR += warmMix * (wr - sR);
            }
            if (bodyOn)   // body: the part below ~180 Hz is added once more, the whole is brought back a little
            {
                v.fbLp[0] += bodyA * (sL - v.fbLp[0]); v.fbLp[1] += bodyA * (sR - v.fbLp[1]);
                sL = (sL + bodyK * v.fbLp[0]) * bodyMk; sR = (sR + bodyK * v.fbLp[1]) * bodyMk;
            }
            if (chorOn)   // the ensemble chorus of the analog engine: the mono sum goes into a delay line, three moving taps come back out over left and right
            {
                auto& S = v.vs;
                if (--S.ctl <= 0)
                {
                    S.ctl = va::kCtl;
                    static const double crate[3] = { 0.47, 0.61, 0.19 };
                    for (int j = 0; j < 3; ++j) { S.cph[j] += crate[j] * va::kCtl / vsr; S.cph[j] -= std::floor (S.cph[j]); }
                    const float depth = 0.35f + 0.65f * chMix;
                    const float t0 = (11.0f + 2.6f * depth * (float) std::sin (6.283185307179586 * S.cph[0])) * chMsToSmp;
                    const float t1 = (9.5f - 2.6f * depth * (float) std::sin (6.283185307179586 * S.cph[1])) * chMsToSmp;
                    const float t2 = (14.0f + 1.6f * depth * (float) std::sin (6.283185307179586 * S.cph[2])) * chMsToSmp;
                    const float lim = (float) (va::kDlyLen - 4);
                    const float cdT[3] = { juce::jlimit (4.0f, lim, t0), juce::jlimit (4.0f, lim, t1), juce::jlimit (4.0f, lim, t2) };
                    for (int j = 0; j < 3; ++j) { if (S.cd[j] == 0.0f) S.cd[j] = cdT[j]; S.cdInc[j] = (cdT[j] - S.cd[j]) / (float) va::kCtl; }
                }
                chDly[S.dW] = 0.5f * (sL + sR);
                float tap[3];
                for (int j = 0; j < 3; ++j)
                {
                    S.cd[j] += S.cdInc[j];
                    const int di = (int) S.cd[j];
                    const float fr = S.cd[j] - (float) di;
                    const float c0 = chDly[(S.dW - di) & (va::kDlyLen - 1)], c1 = chDly[(S.dW - di - 1) & (va::kDlyLen - 1)];
                    tap[j] = c0 + (c1 - c0) * fr;
                }
                S.dW = (S.dW + 1) & (va::kDlyLen - 1);
                sL = sL * chDry + chWet * (0.62f * tap[0] + 0.38f * tap[2]);
                sR = sR * chDry + chWet * (0.62f * tap[1] + 0.38f * tap[2]);
            }
        }
        else
        {
            if (v.endPos > 0.0 && v.pos >= v.endPos && v.stage < 3) beginRelease (v, true);
            const bool looping = lpE > lpS && (v.stage < 3 || in.loopInRel);   // (0.3.214: the loop can keep going after the note; otherwise the sample plays on to its end)
            if (! looping && v.loopDir < 0) v.loopDir = 1;                     // (let go while it read backwards: on to the end, forwards)
            if (looping)
            {
                const double L = (double) (lpE - lpS);
                if (v.pos >= lpE) v.wrapped = true;
                if (lMode == 0) { if (v.pos >= lpE) v.pos -= L * std::floor ((v.pos - lpS) / L); }
                else if (v.loopDir > 0 && v.pos >= lpE) { v.pos = juce::jmax ((double) lpS, (double) lpE - 1.0 - std::fmod (v.pos - lpE, L)); v.loopDir = -1; }   // the end: turn round
                else if (v.loopDir < 0 && v.pos <= lpS)
                {
                    if (lMode == 1) { v.pos = juce::jmin ((double) lpE - 1.0, lpS + std::fmod (lpS - v.pos, L)); v.loopDir = 1; }   // ping-pong: forwards again
                    else v.pos = juce::jmax ((double) lpS, (double) lpE - 1.0 - std::fmod (lpS - v.pos, L));                         // backward: from the end again
                }
            }
            const double bp = v.pos * sc;
            const int ip = (int) bp;
            // (0.3.216: a loop that ends at the last frame of the sample plays that frame too and goes on; before, the note stopped there)
            if (ip < 0 || ip >= blen || (ip + 1 >= blen && ! looping))   // (ip < 0, 0.3.262: a damaged loop or slice must not read before the sample)
            {
                if (v.retrigTicks > 0 && v.gate)   // a retrigger (E9x, Rxy) is going: a short sample that has played out waits silently for the next hit of the row
                {
                    if (v.cutLeft > 0 && --v.cutLeft == 0) beginRelease (v, false);
                    continue;
                }
                v.active = false; return;
            }
            if (grains)
            {
                // Pitch without speed: the read position moves at the original speed while four overlapping grains (a Hann window each, a quarter
                // grain apart) read the sample at the pitched rate. The phase of a grain is its offset from the play position.
                // - Whenever a grain starts again (its window is at zero) it is moved, within a few ms, to where its signal continues what the other
                //   three are playing best (normalised cross-correlation of the next ~14 ms, SOLA): without that the grains comb against each
                //   other and the sound turns metallic. The reads are cubic.
                // - Hits (onsets found in the sample) are kept: grains never read ahead of the next hit (no pre-echo), and when the play position
                //   reaches a hit it is played straight from the sample for ~22 ms (pitched, no grains), then the grains are re-seeded to carry
                //   on from exactly there, so attacks stay sharp and nothing is smeared or doubled.
                constexpr int NG = 4;
                static const std::array<float, 1026> hann = [] { std::array<float, 1026> a {}; for (int k = 0; k < 1026; ++k) a[(size_t) k] = (float) (0.5 - 0.5 * std::cos (MathConstants<double>::twoPi * k / 1024.0)); return a; }();
                const double base = srRatio, ratio = stepNow / base, stp = stepNow * mScale;
                const double G = juce::jmax (0.012 * srcRate, juce::jmin (grainLen, 0.05 * srcRate));
                const double delta = (1.0 - ratio) * base * mScale;
                auto at = [&] (int q) -> float { return b1 ? 0.5f * (b0[q] + b1[q]) : b0[q]; };
                auto win = [&] (double u) -> float { u -= std::floor (u); const double f = u * 1024.0; const int k = (int) f; const float fr = (float) (f - k); return hann[(size_t) k] + (hann[(size_t) k + 1] - hann[(size_t) k]) * fr; };
                auto rd = [&] (double hp) -> float
                {
                    if (hp < 1.0 || hp + 2.0 >= (double) blen) return 0.0f;
                    const int q = (int) hp; const float fr = (float) (hp - q);
                    const float y0 = at (q - 1), y1 = at (q), y2 = at (q + 1), y3 = at (q + 2);
                    return y1 + 0.5f * fr * (y2 - y0 + fr * (2.0f * y0 - 5.0f * y1 + 4.0f * y2 - y3 + fr * (3.0f * (y1 - y2) + y3 - y0)));   // Catmull-Rom
                };
                // lines up the grains in `mask` with the others (see above)
                auto align = [&] (int mask)
                {
                    const double uN = (v.tau + G * 0.5) / G;
                    const int R = juce::jmax (8, juce::jmin ((int) (0.006 * srcRate), (int) (G * 0.125))), stride = 2;
                    const int Nn = juce::jlimit (16, 700, (int) (0.014 * srcRate / stride));
                    for (int g = 0; g < NG; ++g)
                    {
                        if (! (mask & (1 << g))) continue;
                        float ref[700];
                        for (int j = 0; j < Nn; ++j) ref[j] = 0.0f;
                        for (int o = 0; o < NG; ++o)
                        {
                            if (o == g) continue;
                            double uo = uN + (double) o / NG; uo -= std::floor (uo);
                            const double hpo = bp - (uo * G - G * 0.5) + v.kAdj[o];
                            for (int j = 0; j < Nn; ++j)
                            {
                                const double i2 = (double) (j * stride);
                                const int a = (int) (hpo + stp * i2);
                                if (a < 0 || a >= blen) continue;
                                ref[j] += win (uo + delta / G * i2) * at (a);
                            }
                        }
                        double ug = uN + (double) g / NG; ug -= std::floor (ug);
                        const double hpNew = bp - (ug * G - G * 0.5);
                        auto corr = [&] (int adj) -> double
                        {
                            double num = 0.0, e1 = 0.0;
                            for (int j = 0; j < Nn; ++j)
                            {
                                const int c = (int) (hpNew + adj + stp * (double) (j * stride));
                                if (c < 0 || c >= blen) return -2.0;
                                const double y = at (c);
                                num += (double) ref[j] * y; e1 += y * y;
                            }
                            return num / std::sqrt (e1 + 1.0e-9) - 1.0e-4 * std::abs (adj) / R;
                        };
                        int best = 0; double bv = corr (0);
                        for (int a = -R; a <= R; a += 2) { const double c = corr (a); if (c > bv) { bv = c; best = a; } }
                        for (int a = best - 1; a <= best + 1; ++a) { const double c = corr (a); if (c > bv) { bv = c; best = a; } }
                        v.kAdj[g] = (double) best;
                    }
                };
                // hits: the next one (grains do not read past it) and whether the play position has just reached one
                const int burstA = juce::jmax (32, (int) (0.022 * vsr)), burstX = juce::jmax (16, (int) (0.004 * vsr)), burstF = juce::jmax (8, (int) (0.0008 * vsr));
                double nextT = 1.0e18;
                if (! gKeepNoTransient && in.onsets != nullptr && ! in.onsets->empty())
                {
                    const auto& ons = *in.onsets; const int n = (int) ons.size();
                    int idx = v.onIdx; bool fire = false;
                    if (idx < 0)
                    {
                        idx = (int) (std::upper_bound (ons.begin(), ons.end(), (int) v.pos) - ons.begin());
                        fire = idx > 0 && v.pos - (double) ons[(size_t) idx - 1] < 0.003 * srcRate;   // the note starts on a hit
                    }
                    else
                    {
                        while (idx > 0 && (double) ons[(size_t) idx - 1] > v.pos) --idx;
                        while (idx < n && (double) ons[(size_t) idx] <= v.pos) { fire = true; ++idx; }
                    }
                    v.onIdx = idx;
                    if (fire && v.burst <= 0) { v.burst = burstA + burstX; v.bPos = bp; }
                    if (idx < n) nextT = (double) ons[(size_t) idx] * sc;
                }
                // the new sound: both channels, read with the band-limited kernel
                auto rdHq = [&] (double hp, float& a, float& b)
                {
                    if (hp < 1.0 || hp + 2.0 >= (double) blen) { a = b = 0.0f; return; }
                    hq::SincRead rdr;
                    rdr.set (hp, stp);
                    a = rdr.at (b0, blen); b = b1 != nullptr ? rdr.at (b1, blen) : a;
                };
                float gs = 0.0f, gsR = 0.0f;
                const bool solo = v.burst > burstX && (burstA + burstX - v.burst) >= burstF;   // only the straight play-through is heard
                const double u0 = (v.tau + G * 0.5) / G;
                if (! solo)
                {
                    float acc = 0.0f, accR = 0.0f, ws = 0.0f; bool gated = false;
                    for (int k = 0; k < NG; ++k)
                    {
                        double u = u0 + (double) k / NG; u -= std::floor (u);
                        const double hp = bp - (u * G - G * 0.5) + v.kAdj[k];
                        if (hp >= nextT) { gated = true; continue; }   // would play the next hit early
                        const float w = win (u);
                        if (hqv) { float a, b; rdHq (hp, a, b); acc += w * a; accR += w * b; }
                        else acc += w * rd (hp);
                        ws += w;
                    }
                    gs = gated ? acc / juce::jmax (ws, 0.4f) : acc * (2.0f / (float) NG);
                    gsR = gated ? accR / juce::jmax (ws, 0.4f) : accR * (2.0f / (float) NG);
                }
                s = gs; sSide = gsR;
                const double u1 = u0 + delta / G;
                int restartMask = 0;
                for (int k = 0; k < NG; ++k) if (std::floor (u1 + (double) k / NG) != std::floor (u0 + (double) k / NG)) restartMask |= 1 << k;
                v.tau = (u1 - std::floor (u1)) * G - G * 0.5;
                if (restartMask != 0) align (restartMask);
                if (v.burst > 0)
                {
                    const int total = burstA + burstX, el = total - v.burst;
                    float f = el < burstF ? (float) el / (float) burstF : 1.0f;
                    if (v.burst <= burstX) f = juce::jmin (f, (float) v.burst / (float) burstX);
                    if (hqv) { float a, b; rdHq (v.bPos, a, b); s = a * f + gs * (1.0f - f); sSide = b * f + gsR * (1.0f - f); }
                    else s = rd (v.bPos) * f + gs * (1.0f - f);
                    v.bPos += stp;
                    if (--v.burst == burstX)   // the cross-fade back to the grains begins: they carry on from exactly where the straight read is
                    {
                        const double bpNext = (v.pos + base * adv) * sc;
                        v.tau = juce::jlimit (-G * 0.5 + 1.0, G * 0.5 - 1.0, bpNext - v.bPos);
                        v.kAdj[0] = v.kAdj[1] = v.kAdj[2] = v.kAdj[3] = 0.0;
                        align (0b1110);
                    }
                }
                v.pos += base * adv;
            }
            else if (hqv)
            {
                hq::SincRead rdr;
                rdr.set (bp, stepNow * mScale);
                const bool xf = xfN > 0.0 && looping;
                const int la = (int) std::lround ((double) lpS * sc), lb = juce::jmin (blen, (int) std::lround ((double) lpE * sc));
                auto read = [&] (const float* d) { return looping && ! xf ? rdr.atLoop (d, blen, la, lb, lMode == 1 || (lMode == 2 && v.loopDir > 0), v.wrapped) : rdr.at (d, blen); };
                s = read (b0);
                if (b1 != nullptr) sSide = read (b1);
                if (xf && v.pos > (double) lpE - xfN)   // the crossfade of the loop (see below)
                {
                    const double bq = (v.pos - (double) (lpE - lpS)) * sc;
                    if (bq >= 0.0 && bq + 1.0 < (double) blen)
                    {
                        const double g = juce::jlimit (0.0, 1.0, (v.pos - ((double) lpE - xfN)) / xfN) * MathConstants<double>::halfPi;
                        const float ga = (float) std::cos (g), gb = (float) std::sin (g);
                        rdr.set (bq, stepNow * mScale);
                        s = s * ga + rdr.at (b0, blen) * gb;
                        if (b1 != nullptr) sSide = sSide * ga + rdr.at (b1, blen) * gb;
                    }
                }
                v.pos += stepNow * adv * (double) v.loopDir;
            }
            else
            {
                const float f = (float) (bp - ip);
                const int ip1 = ip + 1 < blen ? ip + 1 : (lMode == 0 ? juce::jlimit (0, blen - 1, (int) ((double) lpS * sc)) : ip);   // (the last frame of a loop that ends at the end: the next one is its start)
                s = b0[ip] + (b0[ip1] - b0[ip]) * f;
                if (stereoZone) { sSide = b1[ip] + (b1[ip1] - b1[ip]) * f; }
                else if (b1) s = 0.5f * (s + b1[ip] + (b1[ip1] - b1[ip]) * f);
                if (xfN > 0.0 && looping && v.pos > (double) lpE - xfN)   // the crossfade: the last part of the loop fades into what lies just before its start
                {
                    const double bq = (v.pos - (double) (lpE - lpS)) * sc;
                    const int iq = (int) bq;
                    if (iq >= 0 && iq + 1 < blen)
                    {
                        const float fq = (float) (bq - iq);
                        const double g = juce::jlimit (0.0, 1.0, (v.pos - ((double) lpE - xfN)) / xfN) * MathConstants<double>::halfPi;
                        const float ga = (float) std::cos (g), gb = (float) std::sin (g);
                        float t = b0[iq] + (b0[iq + 1] - b0[iq]) * fq;
                        if (stereoZone) { const float tS = b1[iq] + (b1[iq + 1] - b1[iq]) * fq; sSide = sSide * ga + tS * gb; }
                        else if (b1) t = 0.5f * (t + b1[iq] + (b1[iq + 1] - b1[iq]) * fq);
                        s = s * ga + t * gb;
                    }
                }
                v.pos += stepNow * adv * (double) v.loopDir;
            }
            if (in.sliceFade > 0.0f && ! in.slices.empty())   // (0.3.217) the slice fade: in from where the slice starts, out before its end
            {
                const double fN = juce::jmax (1.0, (double) in.sliceFade * 0.001 * in.sampleRate);
                double fg = (v.pos - v.startPos) / fN;
                if (v.endPos > 0.0) fg = juce::jmin (fg, (v.endPos - v.pos) / fN);
                const float fgf = (float) juce::jlimit (0.0, 1.0, fg);
                s *= fgf; sSide *= fgf;
            }
            sL = sR = s;
            if (stereoZone) sR = sSide;
        }

        if (v.fxAmpS != v.fxAmp) { v.fxAmpS += (v.fxAmp - v.fxAmpS) * (0.02f / (float) osNow); if (std::abs (v.fxAmp - v.fxAmpS) < 1.0e-4f) v.fxAmpS = v.fxAmp; }   // (volume commands move per tick: smoothed, no clicks)
        if (v.mpeGlide)   // (the pressure of a held Hall-effect key, 0.3.269: there in some 10 ms)
        {
            const float k = juce::jmin (1.0f, 250.0f / (float) (sr * osNow));
            v.mpeAmp += (v.mpeAmpTo - v.mpeAmp) * k; v.mpeFilt += (v.mpeFiltTo - v.mpeFilt) * k;
            if (std::abs (v.mpeAmpTo - v.mpeAmp) < 1.0e-4f && std::abs (v.mpeFiltTo - v.mpeFilt) < 1.0e-4f) { v.mpeAmp = v.mpeAmpTo; v.mpeFilt = v.mpeFiltTo; v.mpeGlide = false; }
        }
        const float amp = envOutput (in, v.stage, v.level, v.relRaw, v.relOut, v.relFast) * vVel * in.gain * zGain * ampMod * v.mpeAmp * v.fxAmpS;
        l[i] += sL * amp * v.gl;
        r[i] += sR * amp * v.gr;
        if (mmFollow)   // the follower source: how loud this voice is (a quick rise, a slower fall)
        {
            const float lv = juce::jmax (std::abs (sL), std::abs (sR)) * amp;
            v.mfollow += (lv - v.mfollow) * (lv > v.mfollow ? follUp : follDn);
        }

        if (v.cutLeft > 0 && --v.cutLeft == 0)
            beginRelease (v, song.trackerFx != 0 && ! v.cutSoft);   // (the cut of a module does not wait for the release)
    }
}

#include "AnalogEngine.inc"
#include "DrumEngine.inc"

//==============================================================================
// Plug-in hosting
void Engine::prepareAllPlugins()
{
    for (int i = 0; i < kMaxInstruments; ++i) if (instPlugin[i]) preparePlugin (*instPlugin[i], false, wantsOuts (i));
    for (int s = 0; s < kNumFxSlots; ++s)
    {
        for (int t = 0; t < kMaxTracks; ++t) if (fxPlugin[t][s]) preparePlugin (*fxPlugin[t][s], song.tracks[t].fx[s].side >= 0, false);
        if (masterPlugin[s]) preparePlugin (*masterPlugin[s], song.masterFx[s].side >= 0, false);
        for (int r = 0; r < kMaxRacks; ++r) if (rackPlugin[r][s]) preparePlugin (*rackPlugin[r][s], song.racks[r].fx[s].side >= 0, false);
    }
}

// A stereo delay of a fixed number of samples (a new number starts it again)
void Engine::LineDelay::run (float* l, float* r, int n, int wait)
{
    if (wait <= 0) { size = 0; return; }
    if (size != wait) { for (auto& b : buf) b.assign ((size_t) wait, 0.0f); pos = 0; size = wait; }
    float* a = buf[0].data(); float* b = buf[1].data();
    for (int i = 0; i < n; ++i)
    {
        std::swap (a[pos], l[i]); std::swap (b[pos], r[i]);
        if (++pos >= wait) pos = 0;
    }
}

// side: the plug-in gets a side chain on its second input. multi: its extra outputs stay on (they go to the tracks after its own).
void Engine::preparePlugin (juce::AudioPluginInstance& p, bool side, bool multi)
{
    p.setPlayHead (&transportPlayHead); // tempo / position for synced plug-ins
    p.releaseResources();
    auto layout = p.getBusesLayout();
    for (auto& b : layout.inputBuses) b = juce::AudioChannelSet::stereo();
    // Only the main output is used: the extra outputs of a multi-output plug-in (Battery, Kontakt...) are switched off,
    // so the plug-in mixes everything to its main output and needs no more channels than we hand it.
    for (int i = 0; i < layout.outputBuses.size(); ++i)
        layout.outputBuses.getReference (i) = i == 0 || (multi && i <= kExtraOuts) ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled();
    for (int i = 1; i < layout.inputBuses.size(); ++i) layout.inputBuses.getReference (i) = side && i == 1 ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled();   // side chains
    if (side && layout.inputBuses.size() > 1 && ! p.checkBusesLayoutSupported (layout))   // (some have a mono side chain)
    {
        auto mono = layout; mono.inputBuses.getReference (1) = juce::AudioChannelSet::mono();
        if (p.checkBusesLayoutSupported (mono)) layout = mono;
    }
    if (! p.setBusesLayout (layout))   // not accepted as a whole: switch the extra buses off one by one, keep what the plug-in allows
    {
        for (int i = 1; i < p.getBusCount (false); ++i) if (auto* b = p.getBus (false, i)) b->enable (multi && i <= kExtraOuts);
        for (int i = 1; i < p.getBusCount (true); ++i)  if (auto* b = p.getBus (true, i))  b->enable (side && i == 1);
    }
    p.setRateAndBufferSizeDetails (sr, maxBlock);
    p.prepareToPlay (sr, maxBlock);
    juce::Logger::writeToLog ("  plug-in " + p.getName() + " runs with " + juce::String (p.getTotalNumInputChannels()) + " input and " + juce::String (p.getTotalNumOutputChannels())
                              + " output channels (" + juce::String (p.getBusCount (false)) + " output buses)");
}

void Engine::setInstrumentPlugin (int inst, std::unique_ptr<juce::AudioPluginInstance> p)
{
    if (inst < 0 || inst >= kMaxInstruments) return;
    if (p) preparePlugin (*p, false, wantsOuts (inst));
    std::unique_ptr<juce::AudioPluginInstance> old;
    {
        const juce::ScopedLock sl (song.lock);
        old = std::move (instPlugin[inst]);
        instPlugin[inst] = std::move (p);
        mpeSent[inst] = false;
        instMidi[(size_t) inst].clear();
        for (auto& pn : pluginNote) if (pn.inst == inst) pn.inst = -1;
        for (auto& pn : previewNotes) if (pn.inst == inst) pn = PreviewNote {};
    }
}

bool Engine::wantsOuts (int inst) const { return inst >= 0 && inst < (int) song.instruments.size() && song.instruments[(size_t) inst].multiOut; }

// The inputs or outputs of a loaded plug-in changed (a side chain was chosen, the extra outputs were switched on or off): it starts again with them.
void Engine::rebusInstrument (int inst)
{
    if (auto* p = getInstrumentPlugin (inst)) { const juce::ScopedLock sl (song.lock); const juce::ScopedLock pl (p->getCallbackLock()); preparePlugin (*p, false, wantsOuts (inst)); }
}
void Engine::rebusFx (int track, int slot)
{
    if (auto* p = getFxPlugin (track, slot))
    {
        const juce::ScopedLock sl (song.lock); const juce::ScopedLock pl (p->getCallbackLock());
        const auto* fx = song.fxSlot (track, slot);
        preparePlugin (*p, fx != nullptr && fx->side >= 0, false);
    }
}

void Engine::removeInstrumentSlot (int inst)
{
    if (inst < 0 || inst >= kMaxInstruments) return;
    std::unique_ptr<juce::AudioPluginInstance> old;
    {
        const juce::ScopedLock sl (song.lock);
        old = std::move (instPlugin[inst]);
        for (int i = inst; i < kMaxInstruments - 1; ++i) { instPlugin[i] = std::move (instPlugin[i + 1]); instMidi[(size_t) i] = std::move (instMidi[(size_t) i + 1]); }
        instPlugin[kMaxInstruments - 1].reset();
        instMidi[(size_t) kMaxInstruments - 1].clear();
        for (auto& v : voices) v.active = false;
        for (auto& pn : pluginNote) pn.inst = -1;
        for (auto& pn : previewNotes) pn = PreviewNote {};
        for (auto& i : lastInst) i = -1;
        for (auto& g : glideStep) g = 0.0;
        hwPanic();
        hwReset();
    }
}

// A lane was inserted at `at` (delta +1) or removed (delta -1): move the hosted track effects along, drop every live note.
void Engine::shiftTracks (int at, int delta)
{
    const juce::ScopedLock sl (song.lock);
    if (delta == 1)
    {
        for (int t = kMaxTracks - 1; t > at; --t)
            for (int s = 0; s < kNumFxSlots; ++s) std::swap (fxPlugin[t][s], fxPlugin[t - 1][s]);
        // A note column added while notes sound (0.3.182: a chord recorded on the keys or a MIDI keyboard, also while the song plays): the
        // sounding notes move with their tracks instead of being cut (before, every voice stopped and a held plug-in note never got its note-off).
        for (auto& v : voices) if (v.active && v.track >= at) { if (v.track + 1 < kMaxTracks) ++v.track; else v.active = false; }
        for (auto& pn : previewNotes) if (pn.track >= at) pn.track = juce::jmin (kMaxTracks - 1, pn.track + 1);
        for (int t = kMaxTracks - 1; t > at; --t)
        {
            pluginNote[t] = pluginNote[t - 1]; lastInst[t] = lastInst[t - 1]; glideStep[t] = glideStep[t - 1]; nfxHold[t] = nfxHold[t - 1];
            lastGL[t] = lastGL[t - 1]; lastGR[t] = lastGR[t - 1]; lastRouteGain[t] = lastRouteGain[t - 1];
        }
        if (at >= 0 && at < kMaxTracks)
        {
            pluginNote[at] = PluginNote {}; lastInst[at] = -1; glideStep[at] = 0.0; nfxHold[at] = NfxHold {};
            lastGL[at] = lastGR[at] = lastRouteGain[at] = -1.0f;
        }
        return;
    }
    if (delta > 0)
        for (int t = kMaxTracks - 1; t > at; --t)
            for (int s = 0; s < kNumFxSlots; ++s) std::swap (fxPlugin[t][s], fxPlugin[t - 1][s]);
    else
    {
        for (int t = at; t < kMaxTracks - 1; ++t)
            for (int s = 0; s < kNumFxSlots; ++s) std::swap (fxPlugin[t][s], fxPlugin[t + 1][s]);
        for (int s = 0; s < kNumFxSlots; ++s) fxPlugin[kMaxTracks - 1][s].reset();
    }
    for (auto& v : voices) v.active = false;
    for (auto& pn : pluginNote) pn.inst = -1;
    for (auto& pn : previewNotes) pn = PreviewNote {};
    for (auto& i : lastInst) i = -1;
        for (auto& g : glideStep) g = 0.0;
    for (auto& h : nfxHold) h.on = false;
    for (int t = 0; t < kMaxTracks; ++t) lastGL[t] = lastGR[t] = lastRouteGain[t] = -1.0f;
    for (auto& m : instMidi) m.clear();
}

void Engine::remapTracks (const TrackRemap& r, std::vector<std::unique_ptr<juce::AudioPluginInstance>>& gone)
{
    for (int t = 0; t < kMaxTracks; ++t) if (r.place (t) == TrackRemap::kLost) releaseTrack (t, true);   // (a plug-in or a hardware synth gets its note-off)
    auto turn = [&r] (auto& arr, auto empty)   // an array with one value per track
    {
        auto old = std::make_unique<std::array<std::decay_t<decltype (arr[0])>, kMaxTracks>>();
        for (int t = 0; t < kMaxTracks; ++t) (*old)[(size_t) t] = std::move (arr[t]);
        for (int t = 0; t < kMaxTracks; ++t) { const int f = r.source (t); if (f >= 0 && r.place (f) == t) arr[t] = std::move ((*old)[(size_t) f]); else arr[t] = empty(); }
    };
    auto turnAtomic = [&r] (auto& arr, auto empty)
    {
        std::array<decltype (empty), kMaxTracks> old;
        for (int t = 0; t < kMaxTracks; ++t) old[(size_t) t] = arr[(size_t) t].load();
        for (int t = 0; t < kMaxTracks; ++t) { const int f = r.source (t); arr[(size_t) t].store (f >= 0 && r.place (f) == t ? old[(size_t) f] : empty); }
    };
    {   // the hosted effects
        std::vector<std::unique_ptr<juce::AudioPluginInstance>> old ((size_t) (kMaxTracks * kNumFxSlots));
        for (int t = 0; t < kMaxTracks; ++t) for (int s = 0; s < kNumFxSlots; ++s) old[(size_t) (t * kNumFxSlots + s)] = std::move (fxPlugin[t][s]);
        for (int t = 0; t < kMaxTracks; ++t) if (const int to = r.place (t); to != TrackRemap::kLost) for (int s = 0; s < kNumFxSlots; ++s) fxPlugin[to][s] = std::move (old[(size_t) (t * kNumFxSlots + s)]);
        for (auto& p : old) if (p != nullptr) gone.push_back (std::move (p));
    }
    for (auto& v : voices) if (v.active) { const int to = r.place (v.track); if (to == TrackRemap::kLost) v.active = false; else v.track = to; }
    for (auto& c : clipVoice) if (c.on) { const int to = r.place (c.clip.track), ld = r.place (c.lane); if (to == TrackRemap::kLost || ld == TrackRemap::kLost) c.on = false; else { c.lane = ld; c.clip.track = to; } }
    for (auto& pn : previewNotes) if (pn.track >= 0) { const int to = r.place (pn.track); if (to == TrackRemap::kLost) pn = PreviewNote {}; else pn.track = to; }
    turn (pluginNote, [] { return PluginNote {}; }); turn (hwNote, [] { return HwHeld {}; });
    for (auto& h : hwNote) if (h.track >= 0) h.track = juce::jmax (0, r.place (h.track));
    for (auto& h : hwPrev) if (h.track >= 0) h.track = juce::jmax (0, r.place (h.track));
    for (auto& s : hws->st) if (s.track >= 0) s.track = juce::jmax (-1, r.place (s.track));
    for (auto& t : instTrack) t = juce::jmax (0, r.place (t));
    turn (lastInst, [] { return -1; }); turn (glideStep, [] { return 0.0; }); turn (nfxHold, [] { return NfxHold {}; }); turn (mem, [] { return fxc::ChanMem {}; }); turn (lanePan, [] { return 0.0f; });
    turn (ledOn, [] { return false; }); turn (loopRow, [] { return 0; }); turn (loopCnt, [] { return 0; }); turn (sessPass, [] { return 0; }); turn (lastFired, [] { return false; });
    turn (noteFrom, [] { return NoteFrom {}; });
    turnAtomic (sessPlay, -1); turnAtomic (sessQueued, -2); turnAtomic (sessRow, 0); turnAtomic (frozenUse, false);
    // the sound processors of a place belong to the track that was there: they start clean for the one that is there now
    for (int t = 0; t < kMaxTracks; ++t)
    {
        const int f = r.source (t);
        if (f == t) continue;
        lastGL[t] = lastGR[t] = lastRouteGain[t] = -1.0f;
        eqState[t] = TrackEqState {}; tdcX[t][0] = tdcX[t][1] = tdcY[t][0] = tdcY[t][1] = 0.0;
        std::fill (&ledZ[t][0][0], &ledZ[t][0][0] + 4, 0.0);
        for (auto& p : fxProc[t]) p.setType (0);
        for (auto& b : pdcBuf[t]) std::fill (b.begin(), b.end(), 0.0f);
        for (auto& z : fzv[t]) z.on = false;
        for (int k : { t, kSynFxRouted + t }) if (k < (int) std::size (synFx) && synFx[k] != nullptr) { for (auto& p : synFx[k]->proc) p.setType (0); synFx[k]->in = false; synFx[k]->on = false; synFx[k]->inst = -1; synFx[k]->quiet = 0; }
    }
    clipsDirty = true;
}

void Engine::setFxPlugin (int track, int slot, std::unique_ptr<juce::AudioPluginInstance> p)
{
    auto* dstp = plugSlot (track, slot);
    if (dstp == nullptr) return;
    if (p) { const auto* sl = song.fxSlot (track, slot); preparePlugin (*p, sl != nullptr && sl->side >= 0, false); }
    std::unique_ptr<juce::AudioPluginInstance> old;
    {
        const juce::ScopedLock sl (song.lock);
        old = std::move (*dstp);
        *dstp = std::move (p);
    }
}

void Engine::moveFxPlugin (int fromTrack, int fromSlot, int toTrack, int toSlot)
{
    auto* a = plugSlot (fromTrack, fromSlot);
    auto* b = plugSlot (toTrack, toSlot);
    if (a == nullptr || b == nullptr || a == b) return;
    std::unique_ptr<juce::AudioPluginInstance> old;
    {
        const juce::ScopedLock sl (song.lock);
        old = std::move (*b);   // (nothing: the slot was free)
        *b = std::move (*a);
    }
}

juce::AudioPluginInstance* Engine::getInstrumentPlugin (int inst) const
{
    return inst >= 0 && inst < kMaxInstruments ? instPlugin[inst].get() : nullptr;
}

juce::AudioPluginInstance* Engine::getFxPlugin (int track, int slot) const
{
    auto* p = plugSlot (track, slot);
    return p != nullptr ? p->get() : nullptr;
}

std::unique_ptr<juce::AudioPluginInstance>* Engine::plugSlot (int track, int slot) const
{
    auto* self = const_cast<Engine*> (this);
    if (slot < 0 || slot >= kNumFxSlots || track >= kMaxTracks) return nullptr;
    if (track >= 0) return &self->fxPlugin[track][slot];
    if (track == -1) return &self->masterPlugin[slot];
    if (isRackAddr (track) && rackIndex (track) < kMaxRacks) return &self->rackPlugin[rackIndex (track)][slot];
    return nullptr;
}

void Engine::clearPlugins (std::vector<std::unique_ptr<juce::AudioPluginInstance>>* removed)
{
    std::vector<std::unique_ptr<juce::AudioPluginInstance>> local;
    auto& out = removed != nullptr ? *removed : local;
    const juce::ScopedLock sl (song.lock);
    for (auto& p : instPlugin) if (p) out.push_back (std::move (p));
    for (auto& t : fxPlugin) for (auto& p : t) if (p) out.push_back (std::move (p));
    for (auto& p : masterPlugin) if (p) out.push_back (std::move (p));
    for (auto& r : rackPlugin) for (auto& p : r) if (p) out.push_back (std::move (p));
    for (auto& m : instMidi) m.clear();
    for (auto& pn : pluginNote) pn.inst = -1;
    for (auto& pn : previewNotes) pn = PreviewNote {};
}

void Engine::swapPlugins (Engine& other)
{
    const juce::ScopedLock sl (song.lock);
    for (int i = 0; i < kMaxInstruments; ++i) std::swap (instPlugin[i], other.instPlugin[i]);
    for (int t = 0; t < kMaxTracks; ++t)
        for (int s = 0; s < kNumFxSlots; ++s) std::swap (fxPlugin[t][s], other.fxPlugin[t][s]);
    for (int s = 0; s < kNumFxSlots; ++s) std::swap (masterPlugin[s], other.masterPlugin[s]);
    for (int r = 0; r < kMaxRacks; ++r)
        for (int s = 0; s < kNumFxSlots; ++s) std::swap (rackPlugin[r][s], other.rackPlugin[r][s]);
    for (auto* e : { this, &other })
    {
        for (auto& m : e->instMidi) m.clear();
        for (auto& pn : e->pluginNote) pn.inst = -1;
        for (auto& pn : e->previewNotes) pn = PreviewNote {};
        e->prepareAllPlugins();
    }
}

juce::AudioProcessorParameter* Engine::findPluginParam (int track, int param) const
{
    if (param < kPluginParamBase) return nullptr;
    const int rel = param - kPluginParamBase, unit = rel / kPluginParamStride, idx = rel % kPluginParamStride;
    juce::AudioPluginInstance* p = nullptr;
    if (track == kInstrumentTrack) p = getInstrumentPlugin (unit);
    else if (track < kMaxTracks) p = getFxPlugin (track, unit);
    if (p == nullptr) return nullptr;
    const auto& ps = p->getParameters();
    return idx < ps.size() ? ps.getUnchecked (idx) : nullptr;
}

void Engine::applyPluginParam (int track, int param, float norm)
{
    if (track >= song.numTracks) return;
    if (auto* ap = findPluginParam (track, param))
        if (std::abs (ap->getValue() - norm) > 1.0e-4f) ap->setValue (norm);
}

void Engine::startPluginNote (int t, int inst, int note, float vol)
{
    if (inst >= kMaxInstruments) return;
    const int chan = (song.leaderOf (t) % 16) + 1;
    const int vel = juce::jlimit (1, 127, (int) std::lround (vol * 127.0f));
    instMidi[(size_t) inst].addEvent (juce::MidiMessage::noteOn (chan, note, (juce::uint8) vel), 0);
    pluginNote[t] = { inst, note, chan };
    instTrack[inst] = t;
}

void Engine::startPluginPreview (int t, int inst, int note, float vol)
{
    if (inst >= kMaxInstruments || instPlugin[inst] == nullptr) return;
    const int chan = mpeOut.channel >= 1 && mpeOut.channel <= 16 ? mpeOut.channel : (song.leaderOf (t) % 16) + 1;
    const int vel = juce::jlimit (1, 127, (int) std::lround (vol * 127.0f));
    if (mpeOut.channel > 0 && ! mpeSent[inst])   // an MPE controller plays this plug-in: announce the zone first (many MPE plug-ins wait for it)
    {
        mpeSent[inst] = true;
        const auto zone = mpeOut.upper ? juce::MPEMessages::setUpperZone (mpeOut.members, mpeOut.bendRange, mpeOut.masterRange)
                                       : juce::MPEMessages::setLowerZone (mpeOut.members, mpeOut.bendRange, mpeOut.masterRange);
        instMidi[(size_t) inst].addEvents (zone, 0, -1, 0);
    }
    PreviewNote* slot = nullptr;
    for (auto& pn : previewNotes) if (pn.inst < 0) { slot = &pn; break; }
    if (slot == nullptr) // all slots busy: recycle the first one
    {
        slot = &previewNotes[0];
        instMidi[(size_t) slot->inst].addEvent (juce::MidiMessage::noteOff (slot->chan, slot->note), 0);
    }
    instMidi[(size_t) inst].addEvent (juce::MidiMessage::noteOn (chan, note, (juce::uint8) vel), 0);
    *slot = { t, inst, note, chan };
    instTrack[inst] = t;
}

// Runs one plug-in over n samples. Instruments add their output to l/r, effects process l/r in place.
void Engine::runPlugin (juce::AudioPluginInstance& p, float* l, float* r, int n, juce::MidiBuffer& midi, bool effect, const float* sideL, const float* sideR, int extraFrom)
{
    juce::ScopedNoDenormals nd;
    // Hosts must hold the plug-in's callback lock while processing: preset loads / re-prepares run on the UI thread under it.
    // Never wait for it on the audio thread; a busy plug-in just misses this block (effects pass their input through).
    const juce::ScopedTryLock pluginLock (p.getCallbackLock());
    if (! pluginLock.isLocked()) return;
    // The plug-in must get a buffer for every channel it has: with fewer it writes outside our memory (this crashed the app
    // with Battery 4 and its 48 outputs). A plug-in with more channels than we have is left silent.
    const int chans = juce::jmax (2, p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
    if (chans > pluginBuf.getNumChannels())
    {
        if (pluginFaults.load() == 0) { p.getName().copyToUTF8 (pluginFaultName, sizeof (pluginFaultName)); ++pluginFaults; }
        return;
    }
    for (int c = 0; c < chans; ++c) pluginBuf.clear (c, 0, n);
    if (effect)
    {
        std::copy_n (l, n, pluginBuf.getWritePointer (0));
        std::copy_n (r, n, pluginBuf.getWritePointer (1));
        if (sideL != nullptr && p.getBusCount (true) > 1)   // the side chain is the second input
            if (auto* b = p.getBus (true, 1); b != nullptr && b->isEnabled())
            {
                const int c0 = p.getChannelIndexInProcessBlockBuffer (true, 1, 0);
                if (b->getNumberOfChannels() > 1 && c0 + 1 < chans) { std::copy_n (sideL, n, pluginBuf.getWritePointer (c0)); std::copy_n (sideR, n, pluginBuf.getWritePointer (c0 + 1)); }
                else if (b->getNumberOfChannels() == 1 && c0 < chans) { float* d = pluginBuf.getWritePointer (c0); for (int i = 0; i < n; ++i) d[i] = 0.5f * (sideL[i] + sideR[i]); }
            }
    }
    const float* oL = pluginBuf.getReadPointer (0);
    const float* oR = pluginBuf.getReadPointer (p.getTotalNumOutputChannels() > 1 ? 1 : 0);
    // Slices of at most maxBlock samples: the plug-in was prepared for that size and a device may hand us more.
    for (int done = 0; done < n;)
    {
        const int len = juce::jmin (n - done, maxBlock);
        float* ptrs[kPluginChans] {};
        for (int c = 0; c < chans; ++c) ptrs[c] = pluginBuf.getWritePointer (c) + done;
        juce::AudioBuffer<float> view (ptrs, chans, len);
        // A plug-in that throws an error here would end the whole app: catch it, this block of the plug-in is silent
        // (an effect passes its input through) and it gets another chance on the next block.
        try
        {
            if (done == 0) p.processBlock (view, midi);
            else { juce::MidiBuffer none; p.processBlock (view, none); }
        }
        catch (...)
        {
            p.getName().copyToUTF8 (pluginFaultName, sizeof (pluginFaultName));
            ++pluginFaults;
            return;
        }
        done += len;
    }
    if (effect)
    {
        std::copy_n (oL, n, l);
        std::copy_n (oR, n, r);
    }
    else
        for (int i = 0; i < n; ++i) { l[i] += oL[i]; r[i] += oR[i]; }
    if (effect || extraFrom == -1) return;
    // the extra outputs (0.3.264): each to the next track after the plug-in's own (its mixer channel); when there are no more tracks, or the plug-in plays straight into the master, they join the main output
    int lane = extraFrom;
    auto add = [&] (int c, int nc)
    {
        if (lane >= 0) do ++lane; while (lane < song.numTracks && song.tracks[lane].joined);
        const bool own = lane >= 0 && lane < song.numTracks;
        const float* a = pluginBuf.getReadPointer (c); const float* b = nc > 1 ? pluginBuf.getReadPointer (c + 1) : a;
        float* dl = own ? trk[lane][0].data() : l; float* dr = own ? trk[lane][1].data() : r;
        for (int i = 0; i < n; ++i) { dl[i] += a[i]; dr[i] += b[i]; }
        if (own) { hasInput[lane] = true; extraLat[lane] = juce::jmax (extraLat[lane], p.getLatencySamples()); }
    };
    if (p.getBusCount (false) > 1)
    {
        for (int b = 1; b < p.getBusCount (false); ++b)
            if (auto* bus = p.getBus (false, b); bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() > 0)
                add (p.getChannelIndexInProcessBlockBuffer (false, b, 0), bus->getNumberOfChannels());
    }
    else for (int c = 2; c < juce::jmin (p.getTotalNumOutputChannels(), 2 + 2 * kExtraOuts); c += 2) add (c, p.getTotalNumOutputChannels() - c);   // (VST2: plain channels)
}

//==============================================================================  ext.Hardware: MIDI out
// The wall-clock time (hi-res ms) at which a message of this instrument must leave now: inside the audio block that is the time the audio of
// this point is heard (block time + the output latency of the audio device) plus the timing offset of the instrument; on the screen thread it is now.
double Engine::hwWall (const Instrument& in) const
{
    const double base = hwInBlock ? hwChunkWall + outputLatencyMs.load() : juce::Time::getMillisecondCounterHiRes();
    return base + (double) in.hwTime;
}

void Engine::hwReset()
{
    for (auto& n : hwNote) n = HwHeld {};
    for (auto& p : hwPrev) p = HwHeld {};
    for (auto& s : hws->st) s = HwInstState {};
    for (auto& rs : hws->rs) for (auto& r : rs) r = HwRouteState {};
}

void Engine::hwRelease (const HwHeld& h)
{
    if (hw == nullptr || h.inst < 0 || h.inst >= (int) song.instruments.size()) return;
    const auto& in = song.instruments[(size_t) h.inst];
    hw->noteOff (in.hwPort, h.chan, h.sent, hwWall (in));
}

void Engine::startHardwareNote (int t, int ii, int note, float vol, char fx, int fxVal, bool preview)
{
    if (hw == nullptr || ii < 0 || ii >= kMaxInstruments || ii >= (int) song.instruments.size()) return;
    const auto& in = song.instruments[(size_t) ii];
    if (in.hwPort.isEmpty()) return;
    auto rnd = [this] { trigRng = trigRng * 1664525u + 1013904223u; return (float) ((trigRng >> 8) & 0xffff) / 65536.0f; };
    const int chan = in.hwChanMode == 1 ? (song.leaderOf (t) % 16) + 1 : juce::jlimit (1, 16, in.hwChan);
    const int n = juce::jlimit (0, 127, note + in.hwTranspose);
    float v = in.hwVelMode == 1 ? (float) in.hwVelFixed : vol * 127.0f * in.hwVelScale;
    if (in.hwHumanVel > 0.0f) v += (rnd() - 0.5f) * 2.0f * in.hwHumanVel * 30.0f;
    const int vel = juce::jlimit (1, 127, (int) std::lround (v));
    double base = hwWall (in);
    if (in.hwHumanTime > 0.0f) base += (double) rnd() * in.hwHumanTime;
    const double spr = samplesPerRow(), rowMs = spr / sr * 1000.0;
    const double tickMs = juce::jmax (1, (int) (spr / ticksNow())) / sr * 1000.0;
    if (fx == 'D') base += tickMs * fxVal;

    if (in.hwProgram >= 0 || in.hwBank >= 0)   // bank / program: sent before the first note and whenever they changed
    {
        const int key = ((in.hwBank + 1) * 129 + (in.hwProgram + 1)) * 3 + 1;
        if (hws->st[ii].sentKey[chan - 1] != key)
        {
            hws->st[ii].sentKey[chan - 1] = key;
            if (in.hwBank >= 0) { hw->cc (in.hwPort, chan, 0, in.hwBank >> 7, base - 0.3); hw->cc (in.hwPort, chan, 32, in.hwBank & 127, base - 0.3); }
            if (in.hwProgram >= 0) hw->send (in.hwPort, 0xC0 | (chan - 1), in.hwProgram, 0, 2, base - 0.2);
        }
    }
    if (fx == 'P') hw->cc (in.hwPort, chan, 10, juce::jlimit (0, 127, fxVal / 2), base - 0.1);   // the pan command goes out as CC 10
    hw->noteOn (in.hwPort, chan, n, vel, base);

    double offAt = -1.0;                                              // when the note ends by itself (ms after its start)
    if (fx == 'C') offAt = spr * fxVal / 256.0 / sr * 1000.0;         // cut
    if (in.hwGateRows > 0) { const double g = in.hwGateRows * rowMs; offAt = offAt < 0.0 ? g : juce::jmin (offAt, g); }
    if (fx == 'R' && fxVal > 0)                                       // retrigger: off + on every N ticks until the end of the row
    {
        const double step = tickMs * fxVal, lim = offAt >= 0.0 ? offAt : rowMs;
        for (double tt = step; tt < lim - 0.5; tt += step) { hw->noteOff (in.hwPort, chan, n, base + tt - 0.5); hw->noteOn (in.hwPort, chan, n, vel, base + tt); }
    }
    if (offAt >= 0.0) hw->noteOff (in.hwPort, chan, n, base + offAt);
    else if (preview)
    {
        HwHeld* slot = nullptr;
        for (auto& p : hwPrev) if (p.inst < 0) { slot = &p; break; }
        if (slot == nullptr) { slot = &hwPrev[0]; hwRelease (*slot); }
        *slot = { t, ii, note, n, chan };
    }
    else if (t >= 0 && t < kMaxTracks) hwNote[t] = { t, ii, note, n, chan };

    auto& st = hws->st[ii];
    st.lastVel = vel; st.lastKey = note; st.noteWall = base; st.track = song.leaderOf (t);
    for (int k = 0; k < (int) in.hwRoutes.size() && k < kMaxHwRoutes; ++k)
        if (in.hwRoutes[(size_t) k].retrig) hws->rs[ii][k].phase = 0.0;
}

// Sustain off + all notes off on every channel the hardware instruments use, MIDI stop for the ports that get the clock.
void Engine::hwPanic()
{
    if (hw == nullptr) return;
    std::vector<std::pair<juce::String, int>> done;
    for (int ii = 0; ii < (int) song.instruments.size() && ii < kMaxInstruments; ++ii)
    {
        const auto& in = song.instruments[(size_t) ii];
        if (in.type != Instrument::Hardware || in.hwPort.isEmpty()) continue;
        const double w = hwWall (in);
        const int c0 = in.hwChanMode == 1 ? 1 : in.hwChan, c1 = in.hwChanMode == 1 ? 16 : in.hwChan;
        for (int c = c0; c <= c1; ++c)
        {
            bool seen = false;
            for (auto& d : done) seen = seen || (d.first == in.hwPort && d.second == c);
            if (seen) continue;
            done.push_back ({ in.hwPort, c });
            hw->cc (in.hwPort, c, 64, 0, w + 0.5);
            hw->cc (in.hwPort, c, 123, 0, w + 1.0);
        }
    }
    hwTransport (0xFC);
}

// MIDI start (0xFA) / continue (0xFB) / stop (0xFC) to every port that gets the clock
void Engine::hwTransport (int status)
{
    if (hw == nullptr) return;
    std::vector<juce::String> done;
    for (int ii = 0; ii < (int) song.instruments.size() && ii < kMaxInstruments; ++ii)
    {
        const auto& in = song.instruments[(size_t) ii];
        if (in.type != Instrument::Hardware || ! in.hwClock || in.hwPort.isEmpty() || done.end() != std::find (done.begin(), done.end(), in.hwPort)) continue;
        done.push_back (in.hwPort);
        hw->send (in.hwPort, status, 0, 0, 1, hwWall (in) + 0.5);
    }
}

// 24 clock ticks per quarter note, each at its exact place inside the chunk
void Engine::hwClockTicks (int n)
{
    if (hw == nullptr || ! playing.load()) return;
    const double ppq1 = ppqPos + (double) n / sr * bpmNow() / 60.0;
    const Instrument* clocked[8]; int nc = 0;
    for (int ii = 0; ii < (int) song.instruments.size() && ii < kMaxInstruments && nc < 8; ++ii)
    {
        const auto& in = song.instruments[(size_t) ii];
        if (in.type != Instrument::Hardware || ! in.hwClock || in.hwPort.isEmpty()) continue;
        bool dup = false;
        for (int k = 0; k < nc; ++k) dup = dup || clocked[k]->hwPort == in.hwPort;
        if (! dup) clocked[nc++] = &in;
    }
    if (nc == 0) { hwNextTick = (juce::int64) std::ceil (ppq1 * 24.0 - 1.0e-9); return; }
    while ((double) hwNextTick / 24.0 < ppq1)
    {
        const double fr = juce::jlimit (0.0, 1.0, ((double) hwNextTick / 24.0 - ppqPos) / juce::jmax (1.0e-9, ppq1 - ppqPos));
        const double w = hwChunkWall + outputLatencyMs.load() + fr * (double) n * 1000.0 / sr;
        for (int k = 0; k < nc; ++k) hw->send (clocked[k]->hwPort, 0xF8, 0, 0, 1, w + (double) clocked[k]->hwTime);
        ++hwNextTick;
    }
}

static float hwLfoWave (int shape, double ph, float sh)
{
    const double f = ph - std::floor (ph);
    switch (shape)
    {
        case 0: return 0.5f + 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * f);
        case 1: return 1.0f - (float) std::abs (2.0 * f - 1.0);
        case 2: return 1.0f - (float) f;
        case 3: return f < 0.5 ? 1.0f : 0.0f;
        default: return sh;
    }
}

// The controller matrix of every hardware instrument, once per chunk: works out each route's value and sends it when it changed.
void Engine::hwRoutes (int n)
{
    if (hw == nullptr) return;
    hwSamples += n;
    const double dt = (double) n / sr;
    bool prev = false;
    for (auto& p : hwPrev) prev = prev || p.inst >= 0;
    const bool live = playing.load() || prev;
    const int nt = song.numTracks;
    for (int ii = 0; ii < (int) song.instruments.size() && ii < kMaxInstruments; ++ii)
    {
        const auto& in = song.instruments[(size_t) ii];
        if (in.type != Instrument::Hardware || in.hwPort.isEmpty()) continue;
        const int nr = juce::jmin ((int) in.hwRoutes.size(), kMaxHwRoutes);
        const double wall = hwChunkWall + outputLatencyMs.load() + (double) in.hwTime;
        const int ch = juce::jlimit (1, 16, in.hwChan);
        for (int k = 0; k < nr; ++k)
        {
            const auto& r = in.hwRoutes[(size_t) k];
            auto& st = hws->rs[ii][k];
            if (! r.enabled || (r.src != HwSrcFixed && ! live)) continue;
            float u = 0.5f;
            const int si = juce::jlimit (0, juce::jmax (0, nt - 1), r.srcIdx);
            switch (r.src)
            {
                case HwSrcLfo:
                {
                    const double old = st.phase;
                    st.phase += r.beats > 0.0f ? dt * tempoNow() / 60.0 / (double) r.beats : dt * (double) juce::jmax (0.001f, r.rate);
                    if (std::floor (st.phase) != std::floor (old))
                    {
                        unsigned h = (unsigned) (juce::int64) std::floor (st.phase) * 2654435761u + (unsigned) (ii * 977 + k * 131) + 12345u;
                        h ^= h >> 13; h *= 1274126177u; h ^= h >> 16;
                        st.sh = (float) (h & 0xffff) / 65535.0f;
                    }
                    u = hwLfoWave (r.shape, st.phase, st.sh);
                    break;
                }
                case HwSrcSongLfo:
                {
                    const auto& l = song.lfos[juce::jlimit (0, kNumLfos - 1, r.srcIdx)];
                    const double ph = ppqPos / juce::jmax (0.01f, l.beats);
                    unsigned h = (unsigned) (juce::int64) std::floor (ph) * 2654435761u + 12345u;
                    h ^= h >> 13; h *= 1274126177u; h ^= h >> 16;
                    u = hwLfoWave (l.shape, ph, (float) (h & 0xffff) / 65535.0f);
                    break;
                }
                case HwSrcTrackLevel: u = juce::jlimit (0.0f, 1.0f, getTrackLevel (si)); break;
                case HwSrcTrackVol: u = juce::jlimit (0.0f, 1.0f, valueToNorm (volumeDef(), effVol[si])); break;
                case HwSrcTrackPan: u = juce::jlimit (0.0f, 1.0f, (effPan[si] + 1.0f) * 0.5f); break;
                case HwSrcVelocity: u = (float) hws->st[ii].lastVel / 127.0f; break;
                case HwSrcKey: u = (float) hws->st[ii].lastKey / 127.0f; break;
                case HwSrcNoteEnv:
                {
                    const double age = (hwChunkWall - hws->st[ii].noteWall) / 1000.0;
                    u = age < 0.0 ? 1.0f : (float) std::exp (-age * 1.0986 / (double) juce::jmax (0.02f, r.envTime));
                    break;
                }
                case HwSrcSong:
                    if (! song.order.empty() && ! song.patterns.empty())
                    {
                        const auto& pt = patRef (patternAt());
                        u = (float) juce::jlimit (0.0, 1.0, ((double) orderPos + (double) curRow / (double) juce::jmax (1, pt.numRows)) / (double) song.order.size());
                    }
                    break;
                case HwSrcPattern:
                    if (! song.order.empty() && ! song.patterns.empty())
                        u = (float) juce::jlimit (0.0, 1.0, (double) curRow / (double) juce::jmax (1, patRef (patternAt()).numRows));
                    break;
                default: break;
            }
            float v = r.src == HwSrcFixed ? r.centre : r.centre + r.depth * (u - 0.5f) * 127.0f;
            v = juce::jlimit (0.0f, 127.0f, juce::jlimit (juce::jmin (r.lo, r.hi), juce::jmax (r.lo, r.hi), v));
            if (r.smooth > 0.0f && st.cur >= 0.0f) st.cur += (v - st.cur) * (1.0f - (float) std::exp (-dt / (0.02 + (double) r.smooth * 0.6)));
            else st.cur = v;
            hws->shown[ii][k] = st.cur / 127.0f;
            const int iv = r.target == HwTargetBend ? juce::jlimit (0, 16383, 8192 + (int) std::lround ((st.cur - 64.0f) / 63.5f * 8191.0f))
                                                    : juce::jlimit (0, 127, (int) std::lround (st.cur));
            if (iv == st.last) continue;
            if (st.last >= 0 && hwSamples - st.lastSample < (juce::int64) (0.004 * sr)) continue;   // at most one message per route every 4 ms
            st.last = iv; st.lastSample = hwSamples;
            if (r.target == HwTargetBend) hw->send (in.hwPort, 0xE0 | (ch - 1), iv & 127, (iv >> 7) & 127, 3, wall);
            else if (r.target == HwTargetPressure) hw->send (in.hwPort, 0xD0 | (ch - 1), iv, 0, 2, wall);
            else hw->cc (in.hwPort, ch, r.cc, iv, wall);
        }
    }
}

// Probability and conditions of a note (see Cell::prob / Cell::cond).
bool Engine::passesTrigger (const Cell& c, int t)
{
    if (c.prob >= 100 && c.cond == 0) { lastFired[t] = true; return true; }
    bool ok = true;
    switch (c.cond)
    {
        case 1: case 2: ok = passCount % 2 == c.cond - 1; break;
        case 3: case 4: case 5: ok = passCount % 3 == c.cond - 3; break;
        case 6: case 7: case 8: case 9: ok = passCount % 4 == c.cond - 6; break;
        case 10: ok = passCount == 0; break;
        case 11: ok = passCount > 0; break;
        case 12: ok = lastFired[t]; break;
        case 13: ok = ! lastFired[t]; break;
        default: break;
    }
    if (ok && c.prob < 100)
    {
        trigRng = trigRng * 1664525u + 1013904223u;
        ok = (float) ((trigRng >> 8) & 0xffff) * (100.0f / 65536.0f) < (float) c.prob;
    }
    lastFired[t] = ok;
    return ok;
}

// The commands that belong to the song and not to one note: speed / tempo (F), global volume (G, H), the filter (E0x) and, when the song
// is being played (jumps), the jump (B), the pattern break (D), the pattern loop (E6x) and the pattern delay (EEx). The jumps wait for the end of the row.
void Engine::scanRow (const Pattern& p, int rw, bool jumps)
{
    gvRowFrom = gvRowTo = gvol;
    const bool anyOff = p.off.any();
    const bool plain = jumps && ! loopPattern.load();   // (with "loop pattern" on the pattern stays: no jumps out of it)
    for (int t = 0; t < song.numTracks; ++t)
    {
        const int ld = song.leaderOf (t);
        if (anyOff && p.off[(size_t) ld]) continue;
        const auto& nf = song.tracks[ld].nfx;
        const int srow = nf.loopRows > 0 && nf.loopRows < p.numRows ? rw % nf.loopRows : rw;
        const auto& c = p.at (srow, t);
        if (c.fx == 0) continue;
        const int v = c.fxVal, x = (v >> 4) & 15, y = v & 15;
        switch (c.fx)
        {
            case 'B': if (plain) jumpOrder = v; break;
            case 'D': if (plain) breakRow = x * 10 + y; break;
            case 'F':
                if (v >= 1 && v < 0x20) fxTicks = v;
                else if (v >= 0x20) fxTickSec = 2.5 / (double) v;
                break;
            case 'G': gvol = gvRowFrom = gvRowTo = juce::jmin (64, v) / 64.0f; break;
            case 'H':
                gvRowTo = juce::jlimit (0.0f, 1.0f, gvRowFrom + (x != 0 ? (float) x : -(float) y) * (float) juce::jmax (1, ticksNow() - 1) / 64.0f);
                gvol = gvRowTo;
                break;
            case 'E':
                if (x == 0x0) { if (ledOn[ld] != (y == 0)) { ledOn[ld] = y == 0; ledZ[ld][0][0] = ledZ[ld][0][1] = ledZ[ld][1][0] = ledZ[ld][1][1] = 0.0; } }
                else if (x == 0x6 && jumps)
                {
                    if (y == 0) loopRow[t] = rw;
                    else if (loopCnt[t] == 0) { loopCnt[t] = y; loopJump = true; loopTarget = loopRow[t]; }
                    else if (--loopCnt[t] > 0) { loopJump = true; loopTarget = loopRow[t]; }
                }
                else if (x == 0xE && jumps) repeatLeft = juce::jmax (repeatLeft, y);
                break;
            default: break;
        }
    }
}

// The 3.3 kHz low-pass of E0x (the Amiga's power LED filter): a 2-pole Butterworth on one lane.
void Engine::ledFilter (int lane, float* l, float* r, int n)
{
    const double w = 6.283185307179586 * 3275.0 / sr, cw = std::cos (w), alpha = std::sin (w) / (2.0 * 0.70710678);
    const double a0 = 1.0 + alpha;
    const double b0 = (1.0 - cw) * 0.5 / a0, b1 = (1.0 - cw) / a0, b2 = b0, a1 = -2.0 * cw / a0, a2 = (1.0 - alpha) / a0;
    float* ch[2] = { l, r };
    for (int c = 0; c < 2; ++c)
    {
        double z1 = ledZ[lane][c][0], z2 = ledZ[lane][c][1];
        for (int i = 0; i < n; ++i)
        {
            const double x = ch[c][i], y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            ch[c][i] = (float) y;
        }
        ledZ[lane][c][0] = std::abs (z1) < 1.0e-30 ? 0.0 : z1;
        ledZ[lane][c][1] = std::abs (z2) < 1.0e-30 ? 0.0 : z2;
    }
}

void Engine::triggerRow()
{
    if (sessionMode.load()) { triggerSessionRow(); return; }
    if (song.order.empty() || song.patterns.empty()) { playing = false; return; }
    orderPos %= (int) song.order.size();
    if (deckAdv) { deckAdv = false; advanceDecks(); if (! playing.load()) return; }
    if (song.orderB.empty()) deckX = 0.0f;
    const int pi = patternAt();
    const auto& p = patRef (pi);
    if (row >= p.numRows) row = 0;
    const bool decks = decksLive() && ! liveMode.load();
    const auto publish = [&]   // (with decks: the place in deck A for the screens that follow the order list, and the place in both)
    {
        pubOrder = orderPos; pubRow = row;
        if (! decks) return;
        for (int d = 0; d < 2; ++d)
        {
            const int n = juce::jmax (1, song.patterns[(size_t) deckPattern (d, d == 0 ? orderPos : deckPosB)].numRows);
            pubDeckPos[d] = d == 0 ? orderPos : deckPosB; pubDeckRow[d] = decks::sourceRow (row, p.numRows, n, song.deckInTime);
        }
        pubRow = pubDeckRow[0].load(); deckShown = deckX;
    };
    curPat = pi;
    curRow = row;
    curOrder = orderPos;
    if (skipTrigger)   // EEx: the row sounds again, its notes do not start again
    {
        skipTrigger = false;
        gvRowFrom = gvRowTo = gvol;
        publish();
        return;
    }
    const bool songMode = ! liveMode.load();
    scanRow (p, row, songMode);   // before the notes: a speed / tempo command is part of its own row
    if (songMode && deckX <= 0.0f) visit (orderPos, row);

    bool faded[kMaxTracks] {};
    const bool anyOff = p.off.any();
    for (int t = 0; t < song.numTracks; ++t)
    {
        if (anyOff && p.off[(size_t) song.leaderOf (t)]) { if (row == 0 || noteFrom[t].pat == pi) { releaseTrack (t, false); noteFrom[t].pat = -1; nfxHold[t].on = false; } continue; }   // a deactivated clip: silent (what rings on from before is let go)
        triggerTrackRow (t, p, pi, row, true, faded);
    }
    if (clipChase) { clipChase = false; clipsDirty = false; chaseClips(); }
    else if (clipsDirty.exchange (false)) resyncClips();
    for (const auto& k : p.clips)
        if (k.row == row && k.track < song.numTracks && ! p.off[(size_t) song.leaderOf (k.track)]) startClip (k, juce::jlimit (0.0, 0.001, -samplesToRow / sr), pi);   // (a row may begin up to 16 samples late: the clip does not)
    if (pi == kDeckPat)
        for (const auto& k : deckMix[deckCur].clips) if (k.row == row && k.clip.track < song.numTracks) startClip (k.clip, juce::jlimit (0.0, 0.001, -samplesToRow / sr), k.pat);
    publish();
}

// One track's cell of a row: the note, its effects, the note-off. (Shared by the song player and the session player.)
void Engine::triggerTrackRow (int t, const Pattern& p, int pi, int row, bool allowFrozen, bool* faded)
{
    const int ld = song.leaderOf (t);
    const auto& nf = song.tracks[ld].nfx;
    const int srow = nf.loopRows > 0 && nf.loopRows < p.numRows ? row % nf.loopRows : row;   // polyrhythm: this track runs its own shorter loop
    const auto& c = p.at (srow, t);
    wipedNote (t);
    if (c.inst >= 0) lastInst[t] = c.inst;
    const bool frozen = allowFrozen && frozenActive (ld);     // this lane plays slices of its frozen audio instead of its instrument
    auto& hold = nfxHold[t];
    bool started = false;   // a voice was started (or slid to a new note) by this cell: it has taken the cell's command
    if (c.note == kNoteOff)
    {
        if (! frozen) releaseTrack (t, false);  // (a frozen note's release is part of its slice)
        hold.on = false;
        noteFrom[t].pat = -1;
    }
    else if (c.note >= 0 && (! nf.euclidActive() || euclidHit (nf.euclidK, nf.euclidN, nf.euclidRot, srow)) && passesTrigger (c, t))
    {
        int note = c.note;
        noteFrom[t] = { pi, srow, c.note };
        if (! p.chords.empty())
            if (const int mode = song.tracks[ld].chordMode)
                if (const auto* cm = chordAt (p, row)) note = mode == 1 ? snapToChord (note, *cm) : chordBassNear (note, *cm);
        const int ii = c.inst >= 0 ? c.inst : lastInst[t] >= 0 ? lastInst[t] : song.tracks[ld].inst;
        if (tapTrack == ld) trigLog.push_back ({ pi, row, t, note, ii, (juce::int64) tap[0].size() });
        float vol = c.vol >= 0 ? juce::jmin (c.vol, 128) / 128.0f : 1.0f;   // (128 = full: a damaged song's huge value must not make one note thousands of times louder)
        int grooveDelay = 0;   // (0.3.221) the groove of the song on this track: a little later, a little softer
        {
            double late16 = 0.0; float mul = 1.0f;
            if (groove::liveAt (song, ld, srow, late16, mul)) { vol *= mul; grooveDelay = (int) std::lround (late16 * samplesPerRow() * song.lpb / 4.0); }
        }
        const bool plain = ii >= 0 && ii < (int) song.instruments.size()
                           && (song.instruments[(size_t) ii].type == Instrument::Synth || song.instruments[(size_t) ii].type == Instrument::Sampler);   // (plug-ins and hardware play the note as written)
        hold.on = false;
        if (frozen) frozenTrigger (ld, pi, row, t, note, ii, faded[ld]);
        else if ((c.fx == '3' || c.fx == '5') && plain && startPorta (t, note)) { /* tone portamento: the note is where the sounding one slides to */ }
        else if (nf.noteFxActive() && plain)
        {
            releaseTrack (t, true);   // a new note takes over the column, then this row's part of its effects fires
            hold = NfxHold { true, note, ii, (int) c.fxVal, vol, c.fx, 0.0, nfxCounter++ * 2654435761u };
            nfxRun (t, nf, hold);
            started = true;
        }
        else { startVoiceEx (t, ii, note, vol, c.fx, c.fxVal, false, grooveDelay, 0, false); started = true; }
    }
    else if (hold.on && ! frozen) nfxRun (t, nf, hold);   // the note goes on: arpeggio steps, repeats and the tail of a strum

    if (! frozen) rowFx (t, c, started);
}

// The note that this track still holds came from a cell. When that cell was wiped or changed while the song plays, nothing would end the note before the
// next one of the track: let it go.
void Engine::wipedNote (int t)
{
    auto& f = noteFrom[t];
    if (f.pat < 0) return;
    if (f.pat < (int) song.patterns.size() || f.pat == kDeckPat)
        if (const auto& p = patRef (f.pat); f.row < p.numRows && p.at (f.row, t).note == f.note) return;
    f.pat = -1;
    nfxHold[t].on = false;
    releaseTrack (t, false);
}

void Engine::triggerSessionRow()
{
    if (song.patterns.empty()) { playing = false; return; }
    const int nt = song.numTracks, np = (int) song.patterns.size();
    const int lp = juce::jmax (1, song.lpb), q = juce::jlimit (0, 5, song.sessionQuant);
    const juce::int64 gr = sessGlobalRow.load();
    const juce::int64 gridRows = q == 0 ? 1 : q == 1 ? lp : q == 2 ? song.rowsPerBar() : q == 3 ? song.rowsPerBar() * 2 : song.rowsPerBar() * 4;
    const bool onGrid = q != 5 && gr % gridRows == 0;
    if (clipsDirty.exchange (false)) resyncClips();
    for (int ld = 0; ld < nt; ++ld)   // launches and stops that wait for this row
    {
        if (song.tracks[ld].joined) continue;
        const int want = sessQueued[(size_t) ld].load();
        if (want == -2) continue;
        const bool go = q == 5 ? (sessPlay[(size_t) ld].load() < 0 || sessRow[(size_t) ld].load() == 0) : onGrid;   // (end of the clip: when it starts again)
        if (! go) continue;
        sessQueued[(size_t) ld] = -2;
        for (int k = ld; k < nt && (k == ld || song.tracks[k].joined); ++k) { releaseTrack (k, false); nfxHold[k].on = false; }   // what the old clip still holds rings out
        for (auto& c : clipVoice) if (c.lane == ld) endClip (c);
        const bool start = want >= 0 && want < np;
        sessPlay[(size_t) ld] = start ? want : -1;
        sessRow[(size_t) ld] = 0; sessPass[ld] = 0;
        if (sessRecord.load() && sessLog.size() < sessLog.capacity()) sessLog.push_back ({ gr, ld, start ? want : -1 });
    }
    bool faded[kMaxTracks] {};
    const auto savedPass = passCount;
    for (int t = 0; t < nt; ++t)
    {
        const int ld = song.leaderOf (t), pi = sessPlay[(size_t) ld].load();
        if (pi < 0 || pi >= np) continue;
        const auto& p = song.patterns[(size_t) pi];
        if (p.off[(size_t) ld]) { if (noteFrom[t].pat == pi) { releaseTrack (t, false); noteFrom[t].pat = -1; nfxHold[t].on = false; } continue; }   // a deactivated clip
        int r = sessRow[(size_t) ld].load();
        if (r >= p.numRows) { r = 0; sessRow[(size_t) ld] = 0; }
        passCount = sessPass[ld];
        triggerTrackRow (t, p, pi, r, false, faded);
        if (t == ld) for (const auto& k : p.clips) if (k.row == r && k.track < nt && song.leaderOf (k.track) == ld) startClip (k, 0.0, pi);
    }
    passCount = savedPass;
    curPat = -1; curRow = (int) (gr & 0x3fffffff); curOrder = 0;
    pubOrder = 0; pubRow = curRow;
}

void Engine::advanceSession()
{
    const int nt = song.numTracks, np = (int) song.patterns.size();
    for (int ld = 0; ld < nt; ++ld)
    {
        if (song.tracks[ld].joined) continue;
        const int pi = sessPlay[(size_t) ld].load();
        if (pi < 0 || pi >= np) continue;
        int r = sessRow[(size_t) ld].load() + 1;
        if (r >= song.patterns[(size_t) pi].numRows) { r = 0; ++sessPass[ld]; }
        sessRow[(size_t) ld] = r;
    }
    ++sessGlobalRow;
}

// Fires the events of the held note that fall inside this row, then ages the note by one row.
void Engine::nfxRun (int t, const NoteFx& nf, NfxHold& h)
{
    if (! nf.noteFxActive()) { h.on = false; return; }
    nfxScratch.clear();
    nfxEvents (nf, h.note, h.vol, h.age, h.age + 1.0, h.seed, nfxScratch);
    const double spr = samplesPerRow();
    // The cell's effect command: pan (P), delay (D) and sample offset (O) belong to every hit, so the whole figure is panned / late / played from
    // the offset; a cut (C) ends the figure after that time (the arpeggio stops, later repeats and strum notes do not start); the rest (retrigger,
    // slides, the arpeggio command) only make sense for the first hit.
    const double cutOf = fxc::cutRowsOf (h.fx, h.fxVal, ticksNow());
    const bool cut = cutOf >= 0.0;
    const double cutRows = cut ? juce::jmax (1.0e-3, cutOf) : 0.0;
    const bool every = fxc::everyHit (h.fx, h.fxVal);
    for (const auto& e : nfxScratch)
    {
        if (cut && e.at >= cutRows - 1.0e-9) continue;
        const bool first = e.at < 1.0e-9;
        double len = e.len;
        if (cut) len = len > 0.0 ? juce::jmin (len, cutRows - e.at) : cutRows - e.at;
        startVoiceEx (t, h.inst, e.note, e.vol, (every || (first && ! cut)) ? h.fx : (char) 0, (every || (first && ! cut)) ? h.fxVal : 0, false,
                      (int) juce::jmax (0.0, (e.at - h.age) * spr), len > 0.0 ? juce::jmax (1, (int) (len * spr)) : 0, true);
    }
    h.age += 1.0;
    if (h.age >= nfxSpan (nf) + 1.0e-6 || (cut && h.age >= cutRows)) h.on = false;
}

void Engine::advanceRow()
{
    if (sessionMode.load()) { advanceSession(); return; }
    if (liveMode.load())
    {
        const int pi = patternAt();
        bool wrapped = false;
        if (++row >= song.patterns[(size_t) pi].numRows) { row = 0; ++passCount; wrapped = true; clipChase = true; }
        const int q = liveQuant.load(), want = liveQueued.load();
        if (const int d = liveToDeck.load(); d >= 0)   // (0.3.267) from a pad to a deck: the arrangement goes on from where that deck stands
        {
            if (! decksLive()) liveToDeck = -1;
            else if (quantHit (q, wrapped))
            {
                liveToDeck = -1; liveQueued = -1; liveMode = false; clipChase = true; row = 0;
                deckTarget = (float) d; deckX = (float) d; deckHome = d; deckGlide = 0;
                orderPos = juce::jmax (0, deckCue[0].exchange (-1)) % (int) song.order.size();
                deckPosB = juce::jmax (0, deckCue[1].exchange (-1)) % (int) song.orderB.size();
                resetLoops();
                return;
            }
        }
        if (want >= 0 && want < (int) song.patterns.size())
        {
            if (quantHit (q, wrapped))
            {
                liveCur = want; liveQueued = -1; clipChase = true;
                if (row >= song.patterns[(size_t) want].numRows) row = 0;
            }
        }
        return;
    }
    if (decksLive()) { deckAdv = true; return; }   // (worked out when the row begins: until then the automation still reads the mix that plays)
    advanceSong (song.order, orderPos, true);
}

// The next row of an order list: `pos` is the place in it. (deckA: the order list of the song, which has the loop brace of the lane view.)
void Engine::advanceSong (const std::vector<int>& ord, int& pos, bool deckA)
{
    const int pi = juce::jlimit (0, (int) song.patterns.size() - 1, ord[(size_t) pos]);
    if (repeatLeft > 0) { --repeatLeft; skipTrigger = true; return; }   // EEx: the same row again
    if (jumpOrder >= 0 || breakRow >= 0)                                // Bxx / Dxx: on to another order and row
    {
        const int n = (int) ord.size();
        int no = jumpOrder >= 0 ? jumpOrder : pos + 1;
        int nr = breakRow >= 0 ? breakRow : 0;
        jumpOrder = breakRow = -1; loopJump = false;
        resetLoops();
        if (no >= n) { no = 0; if (endOnWrap.load()) songEnding = true; }   // (off the end of the order list: as the end of the song)
        const int np = juce::jlimit (0, (int) song.patterns.size() - 1, ord[(size_t) no]);
        if (nr >= song.patterns[(size_t) np].numRows) nr = 0;
        if (deckA && endOnWrap.load() && visit (no, nr)) songEnding = true;           // back to a row that has played: the song would go round for ever
        clipChase = ! (no == pos + 1 && nr == 0) || clipChase;
        pos = no; row = nr; ++passCount;
        return;
    }
    if (loopJump)                                                       // E6x: back to the start of the loop
    {
        loopJump = false; clipChase = true;
        row = juce::jlimit (0, song.patterns[(size_t) pi].numRows - 1, loopTarget);
        return;
    }
    if (++row >= song.patterns[(size_t) pi].numRows)
    {
        row = 0;
        ++passCount;
        resetLoops();
        if (! loopPattern.load())
        {
            const int lf = loopFrom.load(), lt = loopTo.load();
            if (deckA && lf >= 0 && lt >= lf && pos == lt && lt < (int) ord.size()) { pos = lf; clipChase = true; }   // the loop brace of the lane view
            else
            {
                pos = (pos + 1) % (int) ord.size();
                if (pos == 0 && endOnWrap.load()) songEnding = true; // the row that is sounding now was the last one: let it play out, then stop
                else if (pos == 0) clipChase = true;
            }
        }
        else clipChase = true;
    }
}

#include "DeckPlay.inc"
#include "VoicePlay.inc"

static float evalLane (const AutoLane& l, float pos)
{
    const auto& pts = l.points;
    if (pts.empty()) return -1.0f;
    if (pos <= pts.front().row) return pts.front().value;
    if (pos >= pts.back().row) return pts.back().value;
    for (size_t i = 0; i + 1 < pts.size(); ++i)
        if (pos < pts[i + 1].row)
        {
            const float span = pts[i + 1].row - pts[i].row;
            const float t = span > 0.0f ? (pos - pts[i].row) / span : 0.0f;
            return pts[i].value + (pts[i + 1].value - pts[i].value) * autoCurveShape (t, pts[i].curve);
        }
    return pts.back().value;
}

// Base values from the song, overridden by the envelopes of the pattern that is currently sounding.
void Engine::computeEffective (double rowFrac)
{
    const int nt = song.numTracks;
    for (int t = 0; t < nt; ++t)
    {
        effVol[t] = song.tracks[t].vol;
        effPan[t] = song.tracks[t].pan;
        effMpeOn[t] = 0; effWheel[t] = 0.0f;
        for (int s = 0; s < kNumFxSlots; ++s)
            for (int k = 0; k < kMaxFxParams; ++k) effFx[t][s][k] = song.tracks[t].fx[s].p[k];
    }
    effMasterVol = song.masterVol;
    wheelOn = false;
    effTempo = 0.0f;   // (the song's BPM unless a tempo lane or route on the master says otherwise)
    for (int s = 0; s < kNumFxSlots; ++s)
        for (int k = 0; k < kMaxFxParams; ++k) effMFx[s][k] = song.masterFx[s].p[k];

    auto applyLane = [&] (const AutoLane& lane, float pos)
    {
        const float n = evalLane (lane, pos);
        if (n < 0.0f) return;
        const int param = lane.param;
        if (isSynAutoParam (lane.track, param))   // a knob of the built-in synth (0.3.205): written into the instrument, the voices read it from there
        {
            const auto k = synAutoDecode (param);
            if (k.ok && k.inst < (int) song.instruments.size())
            {
                auto& in = song.instruments[(size_t) k.inst];
                if (in.type != Instrument::Synth) return;
                if (k.layer < 0) { if (! layers::isStack (in)) k.set (in, synAutoValue (k, n)); }
                else if (layers::isStack (in) && layers::used (in, k.layer))   // 0.3.248: a layer of a stack. Its sound is shared with the undo steps (and copies of the
                {                                                              // instrument): the first write makes a copy of its own (once, until the UI shares it again);
                    auto& sp = in.lySnd[(size_t) k.layer];                     // the old one is still held elsewhere, so nothing is freed here.
                    if (sp.use_count() > 1) sp = std::make_shared<Instrument> (*sp);
                    k.set (const_cast<Instrument&> (*sp), synAutoValue (k, n));   // (every slot sound is made by make_shared<Instrument>: not a const object)
                }
            }
            return;
        }
        if (param >= kPluginParamBase) { applyPluginParam (lane.track, param, n); return; }
        if (lane.track >= nt || lane.track < -1) return;
        if (isMpeLane (param))
        {
            if (lane.track < 0) return;
            const int k = mpeLaneKind (param), ct = lane.track + mpeLaneColumn (param);   // the column's own track
            if (ct >= nt) return;
            effMpe[ct][k] = k == 0 ? (n - 0.5f) * 2.0f * kMpeLaneBendRange : k == 1 ? n : (n - 0.5f) * 2.0f;
            effMpeOn[ct] |= (unsigned char) (1 << k);
            return;
        }

        if (param == kWheelLane) { if (lane.track >= 0) { effWheel[song.leaderOf (lane.track)] = n; wheelOn = true; } return; }
        if (param == 0) { (lane.track < 0 ? effMasterVol : effVol[lane.track]) = normToValue (volumeDef(), n); return; }
        if (param == 1 && lane.track >= 0) { effPan[lane.track] = normToValue (panDef(), n); return; }
        if (param == kTempoParam && lane.track == -1) { effTempo = normToValue (tempoDef (song.bpm), n); return; }   // the tempo lane of the master (0.3.183)
        if (! isFxParamId (param)) return;
        const int slot = fxIdSlot (param), k = fxIdIndex (param);
        const auto& fx = lane.track < 0 ? song.masterFx[slot] : song.tracks[lane.track].fx[slot];
        const auto& d = effectDef (fx.type);
        if (k >= d.numParams) return;
        (lane.track < 0 ? effMFx[slot][k] : effFx[lane.track][slot][k]) = normToValue (d.params[k], n);
    };
    if (sessionMode.load() && playing.load())   // the session player: every track follows the lanes of its own clip (master / rack lanes: of every clip that plays)
    {
        for (int ld = 0; ld < nt; ++ld)
        {
            if (song.tracks[ld].joined) continue;
            const int pi = sessPlay[(size_t) ld].load();
            if (pi < 0 || pi >= (int) song.patterns.size() || song.patterns[(size_t) pi].off[(size_t) ld]) continue;
            const float spos = (float) (sessRow[(size_t) ld].load() + rowFrac);
            for (const auto& lane : song.patterns[(size_t) pi].lanes)
                if (lane.track < 0 || lane.track >= nt || song.leaderOf (lane.track) == ld) applyLane (lane, spos);
        }
        sendWheels(); sendPressures(); applyMods();
        return;
    }
    if (! playing.load() || curPat < 0 || (curPat != kDeckPat && curPat >= (int) song.patterns.size())) { sendWheels(); sendPressures(); applyMods(); return; }
    const auto& pat = patRef (curPat);
    const float pos = (float) (curRow + rowFrac);
    for (const auto& lane : pat.lanes) applyLane (lane, pos);
    sendWheels(); sendPressures(); applyMods();
}

// Modulation matrix: track level followers and tempo-synced LFOs move mixer / effect parameters on top of the automation.
void Engine::applyMods()
{
    if (song.mods.empty()) return;
    const int nt = song.numTracks;
    if (modEnv.size() != song.mods.size()) modEnv.assign (song.mods.size(), 0.0f);
    for (size_t i = 0; i < song.mods.size(); ++i)
    {
        const auto& r = song.mods[i];
        if (! r.enabled || r.dstTrack < -1 || r.dstTrack >= nt) continue;
        if (r.srcKind == 0 && r.param == 0) continue; // level -> volume is a sidechain, handled per sample in renderSidechains()
        float m = 0.0f;
        if (r.srcKind == 0)
        {
            if (r.src < 0 || r.src >= nt) continue;
            const float lvl = juce::jmin (1.0f, getTrackLevel (r.src));
            float& e = modEnv[i];
            e = lvl > e ? lvl : lvl + (e - lvl) * (float) std::exp (-modDt / juce::jmax (0.005f, r.release));
            m = e;
        }
        else
        {
            const auto& l = song.lfos[juce::jlimit (0, kNumLfos - 1, r.srcKind - 1)];
            const double ph = ppqPos / juce::jmax (0.01f, l.beats), f = ph - std::floor (ph);
            switch (l.shape)
            {
                case 0: m = 0.5f + 0.5f * (float) std::sin (MathConstants<double>::twoPi * f); break;
                case 1: m = 1.0f - (float) std::abs (2.0 * f - 1.0); break;
                case 2: m = 1.0f - (float) f; break;
                case 3: m = f < 0.5 ? 1.0f : 0.0f; break;
                default:
                {
                    unsigned h = (unsigned) (juce::int64) std::floor (ph) * 2654435761u + 12345u;
                    h ^= h >> 13; h *= 1274126177u; h ^= h >> 16;
                    m = (float) (h & 0xffff) / 65535.0f;
                    break;
                }
            }
        }
        float* dst = nullptr; ParamDef def {};
        if (r.param == 0) { dst = r.dstTrack < 0 ? &effMasterVol : &effVol[r.dstTrack]; def = volumeDef(); }
        else if (r.param == 1 && r.dstTrack >= 0) { dst = &effPan[r.dstTrack]; def = panDef(); }
        else if (r.param == kTempoParam && r.dstTrack == -1)   // the tempo (0.3.183): only while the song plays (stopped, the tempo-synced effects keep the song's BPM)
        {
            if (! playing.load()) continue;
            if (effTempo <= 0.0f) effTempo = song.bpm;
            dst = &effTempo; def = tempoDef (song.bpm);
        }
        else if (isFxParamId (r.param))
        {
            const int slot = fxIdSlot (r.param), k = fxIdIndex (r.param);
            const auto& fx = r.dstTrack < 0 ? song.masterFx[slot] : song.tracks[r.dstTrack].fx[slot];
            if (fx.type <= 0 || fx.type >= kNumEffects) continue;
            const auto& d = effectDef (fx.type);
            if (k >= d.numParams) continue;
            dst = r.dstTrack < 0 ? &effMFx[slot][k] : &effFx[r.dstTrack][slot][k];
            def = d.params[k];
        }
        if (dst == nullptr) continue;
        *dst = normToValue (def, juce::jlimit (0.0f, 1.0f, valueToNorm (def, *dst) + r.amount * m));
    }
}

// Sidechain ducking, sample accurate: the detector listens to the source track's raw (pre-fader) output of this very chunk, so the
// gain reacts without a block of latency, with its own attack and release (and, in pump mode, a fixed-length envelope per hit).
void Engine::renderSidechains (int n)
{
    const int nt = song.numTracks;
    for (int d = 0; d <= nt; ++d) duckActive[d] = false;
    if (song.mods.empty()) return;
    if (modDet.size() != song.mods.size()) { modDet.assign (song.mods.size(), 0.0f); modArm.assign (song.mods.size(), 1); }
    if (modEnv.size() != song.mods.size()) modEnv.assign (song.mods.size(), 0.0f);
    const auto vdef = volumeDef();
    for (size_t i = 0; i < song.mods.size(); ++i)
    {
        const auto& r = song.mods[i];
        if (! r.enabled || r.srcKind != 0 || r.param != 0 || r.dstTrack < -1 || r.dstTrack >= nt || r.src < 0 || r.src >= nt) continue;
        const int lead = song.leaderOf (r.src);
        const float* sl = frzOn[lead] ? frz[lead][0].data() : trk[lead][0].data();   // a frozen source is detected from its frozen audio
        const float* sr2 = frzOn[lead] ? frz[lead][1].data() : trk[lead][1].data();
        const int di = r.dstTrack < 0 ? nt : song.leaderOf (r.dstTrack);
        const float base = r.dstTrack < 0 ? effMasterVol : effVol[di];
        // gain ratio as a function of the envelope (0..1): the volume parameter is moved in its normalised range
        float table[33];
        const float n0 = valueToNorm (vdef, base);
        for (int k = 0; k <= 32; ++k)
            table[k] = base > 1.0e-4f ? normToValue (vdef, juce::jlimit (0.0f, 1.0f, n0 + r.amount * (float) k / 32.0f)) / base : 1.0f;
        if (! duckActive[di]) { if ((int) duckBuf[di].size() < n) duckBuf[di].assign ((size_t) juce::jmax (n, 512), 1.0f); std::fill_n (duckBuf[di].data(), n, 1.0f); duckActive[di] = true; }
        float* out = duckBuf[di].data();
        const float aC = 1.0f - (float) std::exp (-2.3 / (juce::jmax (0.0001, (double) r.attack) * sr));
        const float rC = 1.0f - (float) std::exp (-2.3 / (juce::jmax (0.003, (double) r.release) * sr));
        const float dC = (float) std::exp (-1.0 / (0.004 * sr)); // detector hold: about 4 ms
        float det = modDet[i], e = modEnv[i];
        bool armed = (modArm[i] & 1) != 0;
        bool target = (modArm[i] & 2) != 0; // pump: is the envelope currently being driven up
        for (int s = 0; s < n; ++s)
        {
            const float x = juce::jmax (std::abs (sl[s]), std::abs (sr2[s]));
            det = x > det ? x : det * dC;
            if (r.mode == 1)
            {
                if (armed && det > r.threshold) { armed = false; target = true; }
                else if (! armed && det < r.threshold * 0.5f) armed = true;
                if (target) { e += (1.0f - e) * aC; if (e > 0.97f) target = false; }
                else e += (0.0f - e) * rC;
            }
            else
            {
                const float lvl = juce::jmin (1.0f, det);
                e += (lvl - e) * (lvl > e ? aC : rC);
            }
            const float pos = juce::jlimit (0.0f, 1.0f, e) * 32.0f;
            const int k0 = juce::jmin (31, (int) pos);
            out[s] *= table[k0] + (table[k0 + 1] - table[k0]) * (pos - (float) k0);
        }
        modDet[i] = det; modEnv[i] = e; modArm[i] = (char) ((armed ? 1 : 0) | (target ? 2 : 0));
    }
}

Engine::SynFx& Engine::synFxFor (int t)
{
    if (! synFx[t])
    {
        synFx[t] = std::make_unique<SynFx>();
        for (auto& b : synFx[t]->bus) b.assign (trk[0][0].size(), 0.0f);
        for (auto& p : synFx[t]->proc) { p.prepare (sr); p.setType (0); }
        synFxShown[t].store (synFx[t].get(), std::memory_order_release);
    }
    return *synFx[t];
}

void Engine::renderChunk (float* outL, float* outR, int n, double rowFrac)
{
    const int nt = song.numTracks;
    modDt = (double) n / sr;
    computeEffective (rowFrac);
    if (playing.load() && ! (sessionMode.load() || liveMode.load()) && (gvRowFrom != 1.0f || gvRowTo != 1.0f))   // G / H: the global volume
        effMasterVol *= gvRowFrom + (gvRowTo - gvRowFrom) * (float) rowFrac;
    hwRoutes (n);
    hwClockTicks (n);

    for (int t = 0; t < nt; ++t)
    {
        std::fill_n (trk[t][0].data(), n, 0.0f);
        std::fill_n (trk[t][1].data(), n, 0.0f);
    }
    std::fill (std::begin (hasInput), std::end (hasInput), false);   // lanes something was rendered into in this chunk
    bool rtIn[kMaxTracks] {};       // tracks that sent sound into another channel in this chunk
    auto sendMeter = [&] (int own, const float* l, const float* r, float gL, float gR)
    {
        float* a = rtSum[own][0].data(); float* b = rtSum[own][1].data();
        if (! rtIn[own]) { std::fill_n (a, n, 0.0f); std::fill_n (b, n, 0.0f); rtIn[own] = true; }
        for (int i = 0; i < n; ++i) { a[i] += l[i] * gL; b[i] += r[i] * gR; }
    };
    // the fader of a routed track works on what it sends: 0 dB (the default position) leaves it as it is
    float routeFrom[kMaxTracks], routeTo[kMaxTracks];
    for (int t = 0; t < nt; ++t)
    {
        routeTo[t] = effVol[t] / 0.8f;
        routeFrom[t] = lastRouteGain[t] < 0.0f ? routeTo[t] : lastRouteGain[t];
        lastRouteGain[t] = routeTo[t];
    }
    auto routeFader = [&] (int own, float* l, float* r)
    {
        float g = routeFrom[own]; const float d = (routeTo[own] - g) / (float) n;
        for (int i = 0; i < n; ++i) { g += d; l[i] *= g; r[i] *= g; }
    };
    // a voice of a routed track: on its own first (for its fader and meter), then added to where it goes
    auto renderRouted = [&] (Voice& v, int own, float* dl, float* dr)
    {
        float* tl = lyTmp[0].data(); float* tr = lyTmp[1].data();
        std::fill_n (tl, n, 0.0f); std::fill_n (tr, n, 0.0f);
        renderVoice (v, tl, tr, n);
        routeFader (own, tl, tr);
        for (int i = 0; i < n; ++i) { dl[i] += tl[i]; dr[i] += tr[i]; }
        sendMeter (own, tl, tr, 1.0f, 1.0f);
    };
    {   // the modulation wheel (0.3.266): of the keyboard for the notes that are played live, the lane of the track for the others. Smoothed over some 15 ms.
        const float live = liveWheel.load (std::memory_order_relaxed), k = 1.0f - (float) std::exp (-(double) n / (0.015 * sr));
        for (auto& v : voices)
        {
            if (! v.active) continue;
            const float to = v.preview ? live : wheelOn && v.track < nt ? effWheel[song.leaderOf (v.track)] : 0.0f;
            if (v.wheel == to) continue;
            v.wheel += (to - v.wheel) * k; if (std::abs (to - v.wheel) < 0.001f) v.wheel = to;
        }
    }
    // recorded MPE expression moves the notes the pattern plays (not the ones played live, which follow the controller)
    for (auto& v : voices)
        if (v.active && ! v.preview && v.track < nt)
        {
            const int lt = v.track;   // each note column has its own expression
            const unsigned char on = effMpeOn[lt];
            if (on == 0) continue;
            if (v.inst >= 0 && v.inst < (int) song.instruments.size() && song.instruments[(size_t) v.inst].type == Instrument::Synth && song.instruments[(size_t) v.inst].mpeOff != 0) continue;   // (a synth with MPE off plays the recorded expression as plain notes)
            float filt = 0.0f, amp = 1.0f;
            const auto& cfg = Config::get();
            mpeExpressionFx (cfg.mpePressure, cfg.mpeSlide, (on & 2) ? effMpe[lt][1] : 0.0f, (on & 4) ? effMpe[lt][2] : 0.0f, filt, amp);
            v.mpeBend = std::exp2 ((on & 1) ? (double) effMpe[lt][0] / 12.0 : 0.0);
            v.mpeFilt = filt; v.mpeAmp = amp;
        }
    for (auto& made : synFx)   // the buses of the effects of the synths start empty
        if (made) { std::fill_n (made->bus[0].data(), n, 0.0f); std::fill_n (made->bus[1].data(), n, 0.0f); made->in = false; }
    const int synW = synthWatch.load (std::memory_order_relaxed);
    if (synW >= 0) std::fill_n (synMix.data(), n, 0.0f);
    for (auto& v : voices)
        if (v.active)
        {
            if (v.track >= nt) v.active = false;
            else
            {
                const Instrument* vi = v.inst >= 0 && v.inst < (int) song.instruments.size() ? &song.instruments[(size_t) v.inst] : nullptr;
                // the "Track" box above the instrument: Auto = the lane of the note column that plays it, a track = that lane, Master = the master bus itself
                // (no fader, pan, effects, EQ, sends, mute / solo in between); the note column keeps its own vibrato, glide and expression either way
                const int ot = vi != nullptr ? vi->outTrack : kOutAuto;
                const bool toMaster = ot == kOutMaster;
                const int own = song.leaderOf (juce::jmin (v.track, nt - 1));
                CpuScope cpuS (cpuAcc[own]);   // (0.3.221)
                const int lt = toMaster ? kSynFxMaster : (ot >= 0 ? song.leaderOf (juce::jmin (ot, nt - 1)) : song.mixLane (v.track));
                const bool routed = ! toMaster && ot < 0 && lt != own;
                if (routed)   // the track plays through another mixer channel: its own mute / solo still silence it
                {
                    bool anyS = false; for (int q = 0; q < nt; ++q) anyS |= song.tracks[q].solo;
                    if (song.tracks[own].mute || (anyS && ! song.tracks[own].solo))
                    {
                        std::fill_n (lyTmp[0].data(), n, 0.0f); std::fill_n (lyTmp[1].data(), n, 0.0f);
                        renderVoice (v, lyTmp[0].data(), lyTmp[1].data(), n);   // (it plays on silently: the voice ends when it should)
                        continue;
                    }
                }
                if (! toMaster) hasInput[lt] = true;
                float* const dstL = toMaster ? outL : trk[lt][0].data();
                float* const dstR = toMaster ? outR : trk[lt][1].data();
                if (v.lyIdx >= 0 && vi != nullptr && vi->type == Instrument::Synth)
                {
                    // a voice of a Layers note: it renders on its own, then goes to the lane with the level and balance of its layer; the send says how much of it goes through the effects of the instrument
                    float* tl = lyTmp[0].data(); float* tr = lyTmp[1].data();
                    std::fill_n (tl, n, 0.0f); std::fill_n (tr, n, 0.0f);
                    renderVoice (v, tl, tr, n);
                    float sum2 = 0.0f;
                    for (int k = 0; k < Instrument::kLayers; ++k) if (vi->lyMode[k] != 0 && vi->lySnd[(size_t) k] != nullptr) { const float lv = juce::jlimit (0.0f, 1.0f, vi->lyLevel[k]); sum2 += lv * lv; }
                    const float norm = sum2 > 1.0f ? 1.0f / std::sqrt (sum2) : 1.0f;   // (the levels add up to more than one: the mix is scaled back, so more layers are not much louder)
                    // (the gain of the Layers instrument itself is the master of the mix: the default 0.5 leaves the layers as they are; the loudness of the factory presets is set with it)
                    const float lv = juce::jlimit (0.0f, 1.0f, vi->lyLevel[v.lyIdx]) * norm * 2.0f * vi->gain, pan = juce::jlimit (-1.0f, 1.0f, vi->lyPan[v.lyIdx]);
                    const float gL = lv * (pan > 0.0f ? 1.0f - pan : 1.0f), gR = lv * (pan < 0.0f ? 1.0f + pan : 1.0f);
                    const float send = vi->hasSynFx() ? juce::jlimit (0.0f, 1.0f, vi->lySend[v.lyIdx]) : 0.0f;
                    float* dl = dstL; float* dr = dstR;
                    if (v.inst == synW)   // (the part that goes past the effects; the rest is taken behind the chain)
                    {
                        const float part = 0.5f * (1.0f - send);
                        for (int i = 0; i < n; ++i) synMix[(size_t) i] += (tl[i] * gL + tr[i] * gR) * part;
                    }
                    if (send > 0.0f)
                    {
                        auto& sf = synFxFor (routed ? kSynFxRouted + own : lt);
                        float* wl = sf.bus[0].data(); float* wr = sf.bus[1].data();
                        for (int i = 0; i < n; ++i) { wl[i] += tl[i] * gL * send; wr[i] += tr[i] * gR * send; }
                        sf.in = true;
                        if (v.id >= sf.newest) { sf.newest = v.id; sf.inst = v.inst; }
                    }
                    const float dry = 1.0f - juce::jmax (0.0f, send);
                    if (routed)   // (the part past the effects meets the fader here; the rest behind the chain)
                    {
                        for (int i = 0; i < n; ++i) { tl[i] *= gL * dry; tr[i] *= gR * dry; }
                        routeFader (own, tl, tr);
                        for (int i = 0; i < n; ++i) { dl[i] += tl[i]; dr[i] += tr[i]; }
                        sendMeter (own, tl, tr, 1.0f, 1.0f);
                    }
                    else for (int i = 0; i < n; ++i) { dl[i] += tl[i] * gL * dry; dr[i] += tr[i] * gR * dry; }
                }
                else if (vi != nullptr && vi->type == Instrument::Synth && vi->hasSynFx())   // an instrument with effects: its voices go through the chain of the track
                {
                    auto& sf = synFxFor (routed ? kSynFxRouted + own : lt);
                    renderVoice (v, sf.bus[0].data(), sf.bus[1].data(), n);
                    sf.in = true;
                    if (v.id >= sf.newest) { sf.newest = v.id; sf.inst = v.inst; }
                }
                else if (v.inst == synW)   // the watched instrument: on its own first, so that the picture gets it too
                {
                    float* tl = lyTmp[0].data(); float* tr = lyTmp[1].data();
                    std::fill_n (tl, n, 0.0f); std::fill_n (tr, n, 0.0f);
                    renderVoice (v, tl, tr, n);
                    for (int i = 0; i < n; ++i) synMix[(size_t) i] += 0.5f * (tl[i] + tr[i]);
                    if (routed) routeFader (own, tl, tr);
                    for (int i = 0; i < n; ++i) { dstL[i] += tl[i]; dstR[i] += tr[i]; }
                    if (routed) sendMeter (own, tl, tr, 1.0f, 1.0f);
                }
                else if (routed) renderRouted (v, own, dstL, dstR);
                else renderVoice (v, dstL, dstR, n);
            }
        }
    for (int ti = 0; ti <= 2 * nt; ++ti)   // the chains: run over the bus, add to the lane (after the lanes: the bus of the instruments that play straight into the master, then those of the routed tracks); they run on after the last note until they have rung out
    {
        const int t = ti < nt ? ti : ti == nt ? kSynFxMaster : kSynFxRouted + (ti - nt - 1);
        const int from = t >= kSynFxRouted ? t - kSynFxRouted : -1;   // the routed track whose bus this is
        const int to = from >= 0 ? song.mixLane (from) : t;           // the lane the result joins
        CpuScope cpuS (cpuAcc[ti < nt ? ti : ti == nt ? kMaxTracks : juce::jlimit (0, kMaxTracks - 1, from)]);   // (0.3.221)
        if (synFx[t] && (synFx[t]->in || synFx[t]->on))
        {
            auto& sf = *synFx[t];
            const int chain = sf.inst.load (std::memory_order_relaxed);
            const Instrument* ci = chain >= 0 && chain < (int) song.instruments.size() ? &song.instruments[(size_t) chain] : nullptr;
            float* bl = sf.bus[0].data(); float* br = sf.bus[1].data();
            bool any = false;
            for (int s = 0; s < Instrument::kSynFx; ++s)
            {
                const int ft = ci != nullptr ? juce::jlimit (0, kNumEffects - 1, ci->fxType[s]) : 0;
                sf.proc[s].sync (ft, song.hqSound);
                if (ft != 0 && ci->fxBypass[s] == 0) { sf.proc[s].process (ci->fxP[s], bl, br, n, (float) bpmNow()); any = true; }
            }
            float* tl = to == kSynFxMaster ? outL : trk[to][0].data(); float* tr2 = to == kSynFxMaster ? outR : trk[to][1].data();
            if (synW >= 0 && chain == synW) for (int i = 0; i < n; ++i) synMix[(size_t) i] += 0.5f * (bl[i] + br[i]);
            float peak = 0.0f;   // (before the fader: a fader that is down does not end the chain)
            for (int i = 0; i < n; ++i) peak = juce::jmax (peak, std::abs (bl[i]), std::abs (br[i]));
            if (from >= 0 && to != from) { routeFader (from, bl, br); sendMeter (from, bl, br, 1.0f, 1.0f); }   // (no longer routed: it rings out into its own lane)
            for (int i = 0; i < n; ++i) { tl[i] += bl[i]; tr2[i] += br[i]; }
            if (to != kSynFxMaster) hasInput[to] = true;
            if (sf.in) { sf.on = true; sf.quiet = 0; }
            else if (! any || peak < 1.0e-6f)
            {
                sf.quiet += n;
                bool slow = false;   // Halftime and Stretch give their sound back much later (and their large memory is not made again for every phrase): they get longer
                for (auto& p : sf.proc) slow = slow || p.getType() == kFxHalftime || p.getType() == kFxStretch;
                if (! any || sf.quiet > (int) (sr * (slow ? 35.0 : 0.75))) { sf.on = false; for (auto& p : sf.proc) p.setType (0); }   // rung out (or no effect left): the processors let go of their memory
            }
            else sf.quiet = 0;
        }
    }

    if (synW >= 0)
    {
        unsigned wp = synScopeWrite.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i) synScope[(wp++) & (kSynScope - 1)].store (synMix[(size_t) i], std::memory_order_relaxed);
        synScopeWrite.store (wp, std::memory_order_release);
    }

    if (hwInValid)   // the audio return of ext.Hardware instruments goes into the lane of their track (effects, EQ, fader and sends apply)
        for (int ii = 0; ii < (int) song.instruments.size() && ii < kMaxInstruments; ++ii)
        {
            const auto& in = song.instruments[(size_t) ii];
            if (in.type != Instrument::Hardware || ! in.hwIn) continue;
            int tk = -1;
            for (int t = 0; t < nt && tk < 0; ++t) if (! song.tracks[t].joined && song.tracks[t].inst == ii) tk = t;
            if (tk < 0) tk = hws->st[ii].track;
            if (tk < 0 || tk >= nt) continue;
            const int lt = song.mixLane (tk);
            hasInput[lt] = true;
            const float g = std::pow (10.0f, in.hwInGain / 20.0f);
            const float* a = hwIn[0].data() + hwInOff;
            const float* b = in.hwInMono ? a : hwIn[1].data() + hwInOff;
            float* l = trk[lt][0].data(); float* r = trk[lt][1].data();
            if (const int own = song.leaderOf (tk); lt != own)   // routed: through the fader of its own strip
            {
                float* xl = lyTmp[0].data(); float* xr = lyTmp[1].data();
                for (int i = 0; i < n; ++i) { xl[i] = a[i] * g; xr[i] = b[i] * g; }
                routeFader (own, xl, xr);
                for (int i = 0; i < n; ++i) { l[i] += xl[i]; r[i] += xr[i]; }
                sendMeter (own, xl, xr, 1.0f, 1.0f);
            }
            else for (int i = 0; i < n; ++i) { l[i] += a[i] * g; r[i] += b[i] * g; }
        }

    int instLat[kMaxTracks] {};   // plug-in latency of the instruments that play into each lane
    std::fill (std::begin (extraLat), std::end (extraLat), 0);
    for (int i = 0; i < (int) song.instruments.size() && i < kMaxInstruments; ++i)
    {
        auto& mb = instMidi[(size_t) i];
        auto* pl = instPlugin[i].get();
        if (pl == nullptr || song.instruments[(size_t) i].type != Instrument::Plugin) { mb.clear(); continue; }
        CpuScope cpuS (cpuAcc[song.leaderOf (juce::jlimit (0, nt - 1, instTrack[i]))]);   // (0.3.221)
        const int ot = song.instruments[(size_t) i].outTrack;   // the "Track" box above the plug-in's window
        const bool multi = song.instruments[(size_t) i].multiOut;
        if (ot == kOutMaster)   // straight to the master bus: no lane (fader, pan, effects, EQ, sends, mute / solo) in between
        {
            runPlugin (*pl, outL, outR, n, mb, false, nullptr, nullptr, multi ? -2 : -1);
            mb.clear();
            continue;
        }
        const int tk = ot >= 0 ? song.leaderOf (juce::jlimit (0, nt - 1, ot)) : song.mixLane (juce::jlimit (0, nt - 1, instTrack[i]));
        hasInput[tk] = true;
        if (const int own = song.leaderOf (juce::jlimit (0, nt - 1, instTrack[i])); ot < 0 && tk != own)   // routed: on its own first, for its meter
        {
            float* tl = lyTmp[0].data(); float* tr = lyTmp[1].data();
            std::fill_n (tl, n, 0.0f); std::fill_n (tr, n, 0.0f);
            runPlugin (*pl, tl, tr, n, mb, false, nullptr, nullptr, multi ? own : -1);
            routeFader (own, tl, tr);
            for (int k = 0; k < n; ++k) { trk[tk][0][(size_t) k] += tl[k]; trk[tk][1][(size_t) k] += tr[k]; }
            sendMeter (own, tl, tr, 1.0f, 1.0f);
        }
        else runPlugin (*pl, trk[tk][0].data(), trk[tk][1].data(), n, mb, false, nullptr, nullptr, multi ? tk : -1);
        instLat[tk] += juce::jmax (0, pl->getLatencySamples());
        mb.clear();
    }
    for (int t = 0; t < nt; ++t)   // the meters of the routed tracks fall like the others
    {
        float peakL = 0.0f, peakR = 0.0f;
        if (rtIn[t]) for (int i = 0; i < n; ++i) { peakL = juce::jmax (peakL, std::abs (rtSum[t][0][(size_t) i])); peakR = juce::jmax (peakR, std::abs (rtSum[t][1][(size_t) i])); }
        meterTo (routedLv[t][0], peakL); meterTo (routedLv[t][1], peakR);
    }

    for (int t = 0; t < nt; ++t)   // E0x: the 3.3 kHz filter of a lane
        if (ledOn[t] && ! song.tracks[t].joined && hasInput[t]) ledFilter (t, trk[t][0].data(), trk[t][1].data(), n);

    renderClips (n, routeFader, sendMeter);
    renderFrozen (n);
    renderSidechains (n);

    // the side chains of Compress, Gate and plug-ins (0.3.264): the sound of the tracks they listen to, before their effects and fader
    std::bitset<kMaxTracks> sideUsed;
    auto wants = [&] (const EffectSlot* fx) { for (int s = 0; s < kNumFxSlots; ++s) if (fx[s].side >= 0 && fx[s].side < nt && fx[s].type != 0 && ! fx[s].bypass) sideUsed[(size_t) song.leaderOf (fx[s].side)] = true; };
    for (int t = 0; t < nt; ++t) if (! song.tracks[t].joined) wants (song.tracks[t].fx);
    for (auto& r : song.racks) wants (r.fx);
    wants (song.masterFx);
    if (sideUsed.any())
        for (int t = 0; t < nt; ++t)
            if (sideUsed[(size_t) t])
                for (int c = 0; c < 2; ++c)
                {
                    std::copy_n (trk[t][c].data(), n, sideBuf[t][c].data());
                    if (frzOn[t]) for (int i = 0; i < n; ++i) sideBuf[t][c][(size_t) i] += frz[t][c][(size_t) i];
                }
    auto sideOf = [&] (const EffectSlot& fx, const float*& l, const float*& r)
    {
        l = r = nullptr;
        if (fx.side < 0 || fx.side >= nt) return;
        const int lt = song.leaderOf (fx.side);
        l = sideBuf[lt][0].data(); r = sideBuf[lt][1].data();
    };
    auto runSlot = [&] (EffectProcessor& proc, const EffectSlot& fx, juce::AudioPluginInstance* plug, const float* params, float* l, float* r)
    {
        const int ft = fx.type == kPluginFx ? 0 : fx.type;
        proc.sync (ft, song.hqSound);
        if (fx.bypass) return;
        const float *sl = nullptr, *srr = nullptr;
        sideOf (fx, sl, srr);
        if (fx.type == kPluginFx) { if (plug != nullptr) { juce::MidiBuffer none; runPlugin (*plug, l, r, n, none, true, sl, srr); } }
        else if (ft != 0) { proc.setSide (sl, srr); proc.setImpulse (&fx.impulse); proc.process (params, l, r, n, (float) bpmNow()); }
    };
    // how late a chain is: its plug-ins, Spectral, and with the new sound every built-in effect that looks ahead
    auto chainLate = [&] (const EffectSlot* fx, const std::unique_ptr<juce::AudioPluginInstance>* plugs)
    {
        int lat = 0;
        for (int s = 0; s < kNumFxSlots; ++s)
        {
            if (fx[s].bypass || fx[s].type == 0) continue;
            if (fx[s].type == kPluginFx) { if (plugs[s]) lat += juce::jmax (0, plugs[s]->getLatencySamples()); }
            else lat += EffectProcessor::latencyOf (fx[s].type, sr, song.hqSound);
        }
        return lat;
    };

    bool anySolo = false;
    for (int t = 0; t < nt; ++t) anySolo |= song.tracks[t].solo;
    bool rackUsed[kMaxRacks] {};
    for (int r = 0; r < kMaxRacks; ++r) { std::fill_n (rk[r][0].data(), n, 0.0f); std::fill_n (rk[r][1].data(), n, 0.0f); }

    // plug-in delay compensation: the latency of every lane, and the delay each lane needs to line up with the slowest one
    int pdcComp[kMaxTracks] {}, pdcLongest = 0;
    for (int t = 0; t < nt; ++t)
    {
        int lat = instLat[t] > 0 ? instLat[t] : extraLat[t];
        if (! song.tracks[t].joined)
        {
            lat += chainLate (song.tracks[t].fx, fxPlugin[t]);
            if (const int di = song.tracks[t].inst; song.hqSound && di >= 0 && di < (int) song.instruments.size() && song.instruments[(size_t) di].type == Instrument::Synth)   // the effects inside the synth of the track
                for (int s = 0; s < Instrument::kSynFx; ++s)
                    if (song.instruments[(size_t) di].fxBypass[s] == 0) lat += EffectProcessor::latencyOf (song.instruments[(size_t) di].fxType[s], sr, true);
        }
        pdcLatT[t].store (lat, std::memory_order_relaxed);
        if (! song.tracks[t].joined) pdcLongest = juce::jmax (pdcLongest, lat);
    }
    // With the new sound the racks and the master count too: the dry mix waits for the slowest rack, a faster rack waits as well
    int rackLate[kMaxRacks] {}, rackLongest = 0, late = pdcLongest;
    if (song.hqSound)
    {
        for (int r = 0; r < kMaxRacks; ++r)
        {
            bool used = false;
            for (int t = 0; t < nt && ! used; ++t) used = ! song.tracks[t].joined && song.tracks[t].send[r] > 0.0f;
            if (used) { rackLate[r] = chainLate (song.racks[r].fx, rackPlugin[r]); rackLongest = juce::jmax (rackLongest, rackLate[r]); }
        }
        late += rackLongest + chainLate (song.masterFx, masterPlugin) + (outMode.load (std::memory_order_relaxed) == 0 ? outLim.latency() : 0);
    }
    pdcMaxLat.store (late, std::memory_order_relaxed);
    for (int t = 0; t < nt; ++t) pdcComp[t] = song.tracks[t].joined ? 0 : pdcLongest - pdcLatT[t].load (std::memory_order_relaxed);

    for (int t = 0; t < nt; ++t)
    {
        auto& tr = song.tracks[t];
        if (tr.joined) { levels[t][0] = 0.0f; levels[t][1] = 0.0f; continue; } // extra note column: its audio is already in the leader's buffer
        CpuScope cpuS (cpuAcc[t]);   // (0.3.221)
        float* l = trk[t][0].data();
        float* r = trk[t][1].data();

        // A lane with nothing coming in, no effects and no filter memory left is exact silence: skip its processing (unused lanes,
        // and lanes that have rung out). Only its meter, scope and sends bookkeeping is kept up.
        bool idle = ! hasInput[t] && ! frzOn[t] && tapTrack != t
                    && tdcX[t][0] == 0.0 && tdcX[t][1] == 0.0 && tdcY[t][0] == 0.0 && tdcY[t][1] == 0.0
                    && (! tr.eqOn || eqState[t].silent()) && pdcHold[t] <= 0;
        for (int s = 0; idle && s < kNumFxSlots; ++s) idle = tr.fx[s].type == 0 && fxProc[t][s].getType() == 0;
        if (idle)
        {
            if (! tr.eqOn) eqState[t].reset();
            const bool aud = ! tr.mute && (! anySolo || tr.solo);
            const float an = (effPan[t] + 1.0f) * MathConstants<float>::pi * 0.25f;
            lastGL[t] = aud ? effVol[t] * std::cos (an) * MathConstants<float>::sqrt2 : 0.0f;
            lastGR[t] = aud ? effVol[t] * std::sin (an) * MathConstants<float>::sqrt2 : 0.0f;
            for (int k = 0; k < kMaxRacks; ++k) if (tr.send[k] > 0.0f) rackUsed[k] = true;
            const unsigned w = scopeWrite[t].load (std::memory_order_relaxed);
            for (int i = 0; i < n; ++i) scopeBuf[t][(w + (unsigned) i) & (kScopeLen - 1)] = 0.0f;
            meterTo (levels[t][0], 0.0f); meterTo (levels[t][1], 0.0f);
            scopeWrite[t].store (w + (unsigned) n, std::memory_order_release);
            continue;
        }

        if (tr.dcRemove)
        {
            const double R = 1.0 - 6.283185307179586 * 5.0 / juce::jmax (8000.0, sr);
            float* ch[2] = { l, r };
            for (int c = 0; c < 2; ++c)
            {
                double x1 = tdcX[t][c], y1 = tdcY[t][c];
                for (int i = 0; i < n; ++i) { const double x = ch[c][i]; const double y = x - x1 + R * y1; x1 = x; y1 = y; ch[c][i] = (float) y; }
                if (std::abs (y1) < 1.0e-60) y1 = 0.0;   // rung out (far below what a float sample can hold): the lane may go idle
                tdcX[t][c] = x1; tdcY[t][c] = y1;
            }
        }
        else tdcX[t][0] = tdcX[t][1] = tdcY[t][0] = tdcY[t][1] = 0.0;

        const int eqBefore = tr.eqPos >= 0 && tr.eqPos < kNumFxSlots ? tr.eqPos : kNumFxSlots;   // the EQ plays between two effect slots, or after them
        for (int s = 0; s < kNumFxSlots; ++s)
        {
            if (s == eqBefore && tr.eqOn) eqState[t].process (tr, sr, l, r, n);
            if (tr.fx[s].type == kFxSpectral && ! tr.fx[s].bypass) fxProc[t][s].setNoteHint (laneNoteHz (t));
            runSlot (fxProc[t][s], tr.fx[s], fxPlugin[t][s].get(), effFx[t][s], l, r);
        }

        if (frzOn[t]) for (int i = 0; i < n; ++i) { l[i] += frz[t][0][(size_t) i]; r[i] += frz[t][1][(size_t) i]; } // the frozen slices of this lane
        if (tapTrack == t && playing.load()) { tap[0].insert (tap[0].end(), l, l + n); tap[1].insert (tap[1].end(), r, r + n); }
        else if (tapTrack == t && ! tap[0].empty()) { tap[0].insert (tap[0].end(), l, l + n); tap[1].insert (tap[1].end(), r, r + n); } // ring-out after the song

        if (! tr.eqOn) eqState[t].reset(); else if (eqBefore == kNumFxSlots) eqState[t].process (tr, sr, l, r, n);

        const bool audible = ! tr.mute && (! anySolo || tr.solo);
        const float ang = (effPan[t] + 1.0f) * MathConstants<float>::pi * 0.25f;
        const float tgL = audible ? effVol[t] * std::cos (ang) * MathConstants<float>::sqrt2 : 0.0f;
        const float tgR = audible ? effVol[t] * std::sin (ang) * MathConstants<float>::sqrt2 : 0.0f;
        if (lastGL[t] < 0.0f) { lastGL[t] = tgL; lastGR[t] = tgR; }
        const float dL = (tgL - lastGL[t]) / (float) n, dR = (tgR - lastGR[t]) / (float) n;
        float gl = lastGL[t], gr = lastGR[t], peakL = 0.0f, peakR = 0.0f;
        int sendTo[kMaxRacks], numSends = 0;
        bool toMaster = true;
        for (int k = 0; k < kMaxRacks; ++k)
            if (tr.send[k] > 0.0f) { sendTo[numSends++] = k; rackUsed[k] = true; if (song.racks[k].group) toMaster = false; }
        const float* dk = duckActive[t] ? duckBuf[t].data() : nullptr;
        const unsigned sw = scopeWrite[t].load (std::memory_order_relaxed);
        float* const scope = scopeBuf[t];
        for (int i = 0; i < n; ++i)   // fader + pan (ramped), ducking; the result stays in l / r
        {
            gl += dL; gr += dR;
            float a = l[i] * gl, b = r[i] * gr;
            if (dk != nullptr) { a *= dk[i]; b *= dk[i]; }
            l[i] = a; r[i] = b;
            scope[(sw + (unsigned) i) & (kScopeLen - 1)] = (a + b) * 0.5f;
            peakL = juce::jmax (peakL, std::abs (a)); peakR = juce::jmax (peakR, std::abs (b));
        }
        if (const int comp = pdcComp[t]; comp > 0)   // plug-in delay compensation: this lane is earlier than the slowest one, so it waits
        {
            if (pdcSize[t] != comp) { pdcBuf[t][0].assign ((size_t) comp, 0.0f); pdcBuf[t][1].assign ((size_t) comp, 0.0f); pdcPos[t] = 0; pdcSize[t] = comp; }
            float* dl = pdcBuf[t][0].data(); float* dr = pdcBuf[t][1].data();
            int pp = pdcPos[t];
            for (int i = 0; i < n; ++i)
            {
                const float ol = dl[pp], orr = dr[pp];
                dl[pp] = l[i]; dr[pp] = r[i];
                l[i] = ol; r[i] = orr;
                if (++pp >= comp) pp = 0;
            }
            pdcPos[t] = pp;
            pdcHold[t] = hasInput[t] ? comp + n : juce::jmax (0, pdcHold[t] - n);
        }
        else { pdcSize[t] = 0; pdcHold[t] = 0; }
        if (toMaster) for (int i = 0; i < n; ++i) { outL[i] += l[i]; outR[i] += r[i]; }
        for (int k = 0; k < numSends; ++k)
        {
            const float sd = tr.send[sendTo[k]];
            float* rl = rk[sendTo[k]][0].data();
            float* rr = rk[sendTo[k]][1].data();
            for (int i = 0; i < n; ++i) { rl[i] += l[i] * sd; rr[i] += r[i] * sd; }
        }
        lastGL[t] = tgL; lastGR[t] = tgR;
        meterTo (levels[t][0], peakL); meterTo (levels[t][1], peakR);
        scopeWrite[t].store (sw + (unsigned) n, std::memory_order_release);
    }

    if (song.hqSound) mixDelay.run (outL, outR, n, rackLongest);
    // FX racks: run each assigned chain, add the result to the master bus
    for (int r = 0; r < kMaxRacks; ++r)
    {
        if (! rackUsed[r]) continue;
        auto& rack = song.racks[r];
        float* l = rk[r][0].data();
        float* rr = rk[r][1].data();
        for (int s = 0; s < kNumFxSlots; ++s)
        {
            runSlot (rackProc[r][s], rack.fx[s], rackPlugin[r][s].get(), rack.fx[s].p, l, rr);
        }
        if (song.hqSound) rackDelay[r].run (l, rr, n, rackLongest - rackLate[r]);
        const float g = rack.mute ? 0.0f : rack.level;
        for (int i = 0; i < n; ++i) { outL[i] += l[i] * g; outR[i] += rr[i] * g; }
    }

    for (int s = 0; s < kNumFxSlots; ++s)
    {
        runSlot (masterProc[s], song.masterFx[s], masterPlugin[s].get(), effMFx[s], outL, outR);
    }

    float mpeakL = 0.0f, mpeakR = 0.0f;
    const float* mdk = duckActive[nt] ? duckBuf[nt].data() : nullptr;
    const unsigned msw = masterScopeWrite.load (std::memory_order_relaxed);
    for (int i = 0; i < n; ++i)
    {
        const float mg = mdk != nullptr ? effMasterVol * mdk[i] : effMasterVol;
        outL[i] *= mg; outR[i] *= mg;
        mpeakL = juce::jmax (mpeakL, std::abs (outL[i])); mpeakR = juce::jmax (mpeakR, std::abs (outR[i]));
        const unsigned k = (msw + (unsigned) i) & (kScopeLen - 1);
        masterScopeL[k] = outL[i]; masterScopeR[k] = outR[i];
    }
    masterScopeWrite.store (msw + (unsigned) n, std::memory_order_release);
    meterTo (masterLevel[0], mpeakL); meterTo (masterLevel[1], mpeakR);
}

// Audio clips (0.3.264): a recorded or loaded sound that starts on a row of a pattern and runs on at its own speed. A new clip on a track ends the one before it.
void Engine::startClip (const AudioClip& k, double at, int pat)
{
    const int ld = song.leaderOf (juce::jlimit (0, juce::jmax (0, song.numTracks - 1), k.track));
    bool joined = false;   // this clip goes on where the one before it on the track has just ended (the two halves of a split)
    const double speed = k.bpm > 0.0f ? bpmNow() / k.bpm : 1.0; at *= speed;
    bool straight = false;
    if (k.cross && k.fadeIn > 0.0f && k.src != nullptr && ! k.mute && at < 0.01 && tapTrack != ld)   // (0.3.266) the clip before it goes on underneath, also past its end, while this one comes in
        for (auto& c : clipVoice)
            if (c.on && c.lane == ld && c.fade > 0.9f && c.cross <= 0.0f && (c.at < c.clip.length - c.clip.fadeOut || (c.clip.fadeOut <= 0.0f && c.at < c.clip.length + 20.0 / sr)))
            {
                c.cross = (float) (speed / (k.fadeIn * sr)); c.fade = 0.99999f;
                c.straight = c.clip.src->id == k.src->id && c.clip.bpm == k.bpm && std::abs (c.clip.from + c.at - k.from - at) < 0.002;   // (the same sound going on: its two halves add up to what it was)
                straight = straight || c.straight;
            }
    for (auto& c : clipVoice)
        if (c.cross > 0.0f) continue;
        else if (c.on && c.lane == ld && c.fade >= 1.0f) { if (c.at >= c.clip.length - 2.0 / sr) { c.on = false; joined = true; } else c.fade = 0.9999f; }   // (a short fade out, unless it was at its end)
        else if (c.on && c.lane == ld && c.at >= c.clip.length && c.at < c.clip.length + 20.0 / sr) { c.on = false; joined = true; }
    if (k.src == nullptr || k.mute || at >= k.length || tapTrack == ld || muteClips.load() == ld) return;               // (freezing: the clips of the track go on next to its frozen notes)
    ClipVoice* to = nullptr;
    for (auto& c : clipVoice) if (! c.on) { to = &c; break; }
    if (to == nullptr) { to = &clipVoice[0]; for (auto& c : clipVoice) if (c.fade < to->fade) to = &c; }
    to->cross = 0.0f; to->straight = straight; to->st.on = false;
    to->clip = k; to->lane = ld; to->pat = pat; to->at = at; to->fade = 1.0f; to->in = at > 0.001 || (k.from > 0.0 && ! (k.fadeIn > 0.0f) && ! joined) ? 0.0f : 1.0f; to->on = true;
}

// Playback starts (or jumps) into the middle of the song: the clips that began earlier and still run are picked up where they would be now
// (resync: after an edit while the song plays. A clip that plays already just goes on; one that is new here, or stands somewhere else now, takes the place of what plays.)
void Engine::chaseClips (bool resync)
{
    if (deckX > 0.0f && ! liveMode.load() && ! song.orderB.empty()) { chaseDecks (resync); return; }
    if (! resync) for (auto& c : clipVoice) endClip (c);
    if (song.order.empty()) return;
    bool seen[kMaxTracks] {};
    const double spr = 60.0 / juce::jmax (1.0, tempoNow()) / juce::jmax (1, song.lpb);
    double back = 0.0;   // seconds from row 0 of the slot that is looked at to now
    const bool one = liveMode.load();
    for (int o = one ? 0 : orderPos, first = 1; o >= 0; --o, first = 0)
    {
        const int pi = one ? patternAt() : juce::jlimit (0, (int) song.patterns.size() - 1, song.order[(size_t) o]);
        const auto& p = song.patterns[(size_t) pi];
        if (first != 0) back = row * spr; else back += p.numRows * spr;
        if (back > 3600.0) break;
        for (int pass = 0; pass < (int) p.clips.size(); ++pass)   // the latest clip of every track first
        {
            const AudioClip* best = nullptr; int bl = 0;
            for (const auto& k : p.clips)
            {
                const int ld = song.leaderOf (juce::jlimit (0, juce::jmax (0, song.numTracks - 1), k.track));
                if (! seen[ld] && ! p.off[(size_t) ld] && k.row < p.numRows && (first == 0 || k.row < row) && (best == nullptr || k.row > best->row)) { best = &k; bl = ld; }
            }
            if (best == nullptr) break;
            seen[bl] = true;
            if (resync)
            {
                bool there = false;
                for (const auto& c : clipVoice) if (c.on && c.lane == bl && c.fade >= 1.0f && c.pat == pi && c.clip.row == best->row && c.clip.src == best->src && c.clip.bpm == best->bpm && c.clip.mode == best->mode && std::abs (c.clip.from - best->from) < 1.0e-9) there = true;
                if (there || best->src == nullptr || (back - best->row * spr) * (best->bpm > 0.0f ? bpmNow() / best->bpm : 1.0) >= best->length) continue;
            }
            startClip (*best, back - best->row * spr, pi);
        }
    }
}

void Engine::resyncClips()
{
    for (auto& c : clipVoice)   // what plays and is still in its pattern takes over its new settings; what is gone fades out
    {
        if (! c.on || c.fade < 1.0f) continue;
        const AudioClip* now = nullptr;
        if (c.pat >= 0 && c.pat < (int) song.patterns.size())
            for (const auto& k : song.patterns[(size_t) c.pat].clips)
                if (k.row == c.clip.row && k.src == c.clip.src && k.bpm == c.clip.bpm && k.mode == c.clip.mode && k.track < song.numTracks && song.leaderOf (k.track) == c.lane && std::abs (k.from - c.clip.from) < 1.0e-9) { now = &k; break; }
        if (now == nullptr || now->mute || song.patterns[(size_t) c.pat].off[(size_t) c.lane]) c.fade = 0.9999f;
        else c.clip = *now;
    }
    if (! sessionMode.load()) chaseClips (true);
}

template <class Fader, class Meter>
void Engine::renderClips (int n, Fader& routeFader, Meter& sendMeter)
{
    const float out = (float) (1.0 / (0.006 * sr));
    const double dt = 1.0 / sr;
    for (auto& c : clipVoice)
    {
        if (! c.on) continue;
        const auto& k = c.clip;
        const auto& b = k.src->audio;
        const int len = b.getNumSamples();
        const float* a0 = b.getReadPointer (0); const float* a1 = b.getNumChannels() > 1 ? b.getReadPointer (1) : a0;
        const double speed = k.bpm > 0.0f ? clipTempo() / k.bpm : 1.0, rate = k.src->rate, step = rate / sr * (k.mode == 1 ? speed : 1.0), go = dt * speed;
        if (k.bpm > 0.0f && k.mode != 1 && ! c.st.on && std::abs (speed - 1.0) > 1.0e-5)   // (at its own tempo the sound plays as it is; from the moment the two differ it is stretched)
            c.st.begin (b, rate, sr, k.mode, &k.src->hits (k.mode), (k.from + c.at) * rate);
        const int lane = juce::jlimit (0, juce::jmax (0, song.numTracks - 1), c.lane), to = song.mixLane (lane);
        const bool routed = to != lane;
        float* l = routed ? lyTmp[0].data() : trk[to][0].data(); float* r = routed ? lyTmp[1].data() : trk[to][1].data();
        if (routed) { std::fill_n (l, n, 0.0f); std::fill_n (r, n, 0.0f); }
        hq::SincRead rd;
        for (int i = 0; i < n; ++i)
        {
            if (c.at >= k.length && c.cross <= 0.0f) { if (k.fadeOut > 0.0f) { c.on = false; break; } if (c.fade >= 1.0f) c.fade = 0.99999f; }   // (cut off hard: 6 ms of what follows, fading, unless a clip goes on here)
            const double pos = (k.from + c.at) * rate;
            if (pos >= (double) len) { c.on = false; break; }
            float g = k.gain * (c.cross > 0.0f && ! c.straight ? (float) std::sin (c.fade * MathConstants<float>::halfPi) : c.fade) * c.in;
            if (c.at < k.fadeIn) g *= c.straight && c.cross <= 0.0f ? (float) (c.at / k.fadeIn) : (float) std::sin (c.at / k.fadeIn * MathConstants<double>::halfPi);
            if (const double left = k.length - c.at; k.fadeOut > 0.0f && left < k.fadeOut && c.cross <= 0.0f) g *= (float) std::sin (left / k.fadeOut * MathConstants<double>::halfPi);
            if (c.st.on) { float xl = 0.0f, xr = 0.0f; c.st.next (pos, xl, xr); l[i] += xl * g; r[i] += xr * g; }
            else
            {
                rd.set (std::abs (pos - std::round (pos)) < 1.0e-6 ? std::round (pos) : pos, step);
                const float x = rd.at (a0, len);
                l[i] += x * g; r[i] += (a1 != a0 ? rd.at (a1, len) : x) * g;
            }
            c.at += go;
            if (c.in < 1.0f) c.in = juce::jmin (1.0f, c.in + out);
            if (c.fade < 1.0f && (c.fade -= c.cross > 0.0f ? c.cross : out) <= 0.0f) { c.on = false; break; }
        }
        hasInput[to] = true;
        if (routed)
        {
            routeFader (lane, l, r);
            for (int i = 0; i < n; ++i) { trk[to][0][(size_t) i] += l[i]; trk[to][1][(size_t) i] += r[i]; }
            sendMeter (lane, l, r, 1.0f, 1.0f);
        }
    }
}

// Frozen tracks: a note of a frozen lane plays the slice that was recorded for it. The lookup, best first: the very same note in the same
// pattern cell; the same note (same instrument) anywhere else (moved / copied notes); the nearest pitch of that instrument, repitched.
bool Engine::frozenActive (int ld) const
{
    if (ld < 0 || ld >= kMaxTracks || ! frozenUse[ld].load() || song.tracks[ld].joined) return false;
    const int fi = song.tracks[ld].freezeInst;
    if (fi < 0 || fi >= (int) song.instruments.size()) return false;
    const auto& in = song.instruments[(size_t) fi];
    return in.sample.getNumSamples() > 1 && ! in.slices.empty();
}

void Engine::frozenTrigger (int ld, int pat, int row, int col, int note, int inst, bool& faded)
{
    const auto& in = song.instruments[(size_t) song.tracks[ld].freezeInst];
    int slice = -1;
    double ratio = 1.0;
    for (const auto& m : in.freezeMap)
        if (m.pat == pat && m.row == row && m.col == col && m.note == note && m.inst == inst) { slice = m.slice; break; }
    if (slice < 0)
        for (const auto& m : in.freezeMap)
            if (m.note == note && m.inst == inst) { slice = m.slice; break; }
    if (slice < 0)
    {
        int bestDist = 1000;
        for (const auto& m : in.freezeMap)
            if (m.inst == inst && std::abs (m.note - note) < bestDist) { bestDist = std::abs (m.note - note); slice = m.slice; ratio = std::pow (2.0, (note - m.note) / 12.0); }
    }
    if (slice < 0 || slice >= (int) in.slices.size()) return;
    if (! faded)   // a new row on this lane ends what still sounds from the one before (a few ms fade; in the recorded timing it has just ended anyway)
    {
        for (auto& v : fzv[ld]) if (v.on) v.fading = true;
        faded = true;
    }
    FzVoice* v = nullptr;
    for (auto& x : fzv[ld]) if (! x.on) { v = &x; break; }
    if (v == nullptr)
    {
        v = &fzv[ld][0];
        for (auto& x : fzv[ld]) if (x.id < v->id) v = &x;
    }
    *v = FzVoice {};
    v->on = true;
    v->id = nextVoiceId++;
    v->pos = (double) juce::jmax (0, in.slices[(size_t) slice]);
    v->end = slice + 1 < (int) in.slices.size() ? (double) in.slices[(size_t) slice + 1] : (double) in.sample.getNumSamples();
    v->step = (in.sampleRate > 0.0 ? in.sampleRate : 44100.0) / sr * ratio;
}

void Engine::renderFrozen (int n)
{
    for (auto& f : frzOn) f = false;
    const int nt = song.numTracks;
    for (int t = 0; t < nt; ++t)
    {
        bool any = false;
        for (const auto& v : fzv[t]) any = any || v.on;
        if (! any) continue;
        const int fi = song.tracks[t].freezeInst;
        if (fi < 0 || fi >= (int) song.instruments.size()) { for (auto& v : fzv[t]) v.on = false; continue; }
        const auto& in = song.instruments[(size_t) fi];
        const int len = in.sample.getNumSamples();
        if (len < 2) { for (auto& v : fzv[t]) v.on = false; continue; }
        const float* a = in.sample.getReadPointer (0);
        const float* b = in.sample.getNumChannels() > 1 ? in.sample.getReadPointer (1) : a;
        float* ol = frz[t][0].data();
        float* orr = frz[t][1].data();
        std::fill_n (ol, n, 0.0f);
        std::fill_n (orr, n, 0.0f);
        const float fadeStep = 1.0f / (float) (0.003 * sr);
        for (auto& v : fzv[t])
        {
            if (! v.on) continue;
            for (int i = 0; i < n; ++i)
            {
                if (v.pos < 0.0 || v.pos >= v.end || v.pos + 1.0 >= (double) len) { v.on = false; break; }
                const int k = (int) v.pos;
                const float f = (float) (v.pos - k);
                if (song.hqSound && (f != 0.0f || v.step != 1.0))
                {
                    hq::SincRead rdr; rdr.set (v.pos, v.step);
                    const float x = rdr.at (a, len); ol[i] += x * v.gain; orr[i] += (b != a ? rdr.at (b, len) : x) * v.gain;
                }
                else
                {
                    ol[i] += (a[k] + (a[k + 1] - a[k]) * f) * v.gain;
                    orr[i] += (b[k] + (b[k + 1] - b[k]) * f) * v.gain;
                }
                v.pos += v.step;
                if (v.fading) { v.gain -= fadeStep; if (v.gain <= 0.0f) { v.on = false; break; } }
            }
        }
        frzOn[t] = true;
    }
}

// Copies the grains of the watched instrument for the screen (see GrainSnap). Reads voice state only; the sound is not touched.
void Engine::publishGrains()
{
    const int watch = grainWatch.load (std::memory_order_relaxed);
    if (watch < 0) { if (grainSnap.grains != 0 || grainSnap.voices != 0) { grainSeq.fetch_add (1); grainSnap.grains = grainSnap.voices = 0; grainSeq.fetch_add (1); } return; }
    grainSeq.fetch_add (1);
    int ng = 0, nv = 0;
    for (const auto& v : voices)
    {
        if (! v.active || v.inst != watch || ! v.grInit || v.grSrcLen < 2 || v.delayLeft > 0) continue;
        if (const int ly = watchLayer.load (std::memory_order_relaxed); ly >= 0 && v.lyIdx >= 0 && v.lyIdx != ly) continue;   // (the pictures show one layer)
        const float inv = 1.0f / (float) v.grSrcLen, lev = juce::jlimit (0.0f, 1.0f, v.level);
        if (nv < GrainSnap::kMaxVoices)
        {
            const float b = (float) v.pos * inv;
            float c = b + v.grMod; c -= std::floor (c);
            grainSnap.base[nv] = b; grainSnap.centre[nv] = c; grainSnap.level[nv] = lev; ++nv;
        }
        for (const auto& gn : v.grain)
        {
            if (gn.age >= gn.len || ng >= GrainSnap::kMaxGrains) continue;
            auto& o = grainSnap.g[ng++];
            o.pos = (float) gn.pos * inv; o.phase = (float) gn.age * gn.inv; o.level = lev; o.reverse = gn.step < 0.0;
            const double went = gn.step * gn.age, whole = gn.step * gn.len;   // (a pitch that slides inside the grain: about right)
            double from = gn.pos - went; if (whole < 0.0) from += whole;
            o.from = (float) (from * inv); o.span = (float) (std::abs (whole) * inv);
            const float sum = gn.gl + gn.gr;
            o.pan = sum > 1.0e-6f ? (gn.gr - gn.gl) / sum : 0.0f;
        }
    }
    grainSnap.grains = ng; grainSnap.voices = nv;
    grainSeq.fetch_add (1);
}

// What the voices of the watched synth instrument do, for the live pictures of the synth page. Reads voice state only (and counts its two clocks).
void Engine::publishSynth (int n)
{
    const int watch = synthWatch.load (std::memory_order_relaxed);
    if (watch < 0 && synSnap.voices == 0) return;
    SynthSnap s;
    const Voice* pick[SynthSnap::kVoices] {};
    int nv = 0;
    const float secs = (float) (n / juce::jmax (1.0, sr));
    for (auto& v : voices)
    {
        if (! v.active || watch < 0 || v.inst != watch || v.delayLeft > 0) continue;
        v.wAge += secs;
        if (! v.gate || v.stage >= 3) v.wRel += secs;
        if (v.drPad >= 0 && v.drPad < 12) s.pad[v.drPad] = juce::jmax (s.pad[v.drPad], juce::jlimit (0.0f, 1.0f, v.level));
        if (v.lyIdx >= 0 && v.lyIdx < Instrument::kLayers && v.inst < (int) song.instruments.size()) s.layer[v.lyIdx] = juce::jmax (s.layer[v.lyIdx], juce::jlimit (0.0f, 1.0f, envOutput (soundOf (v), v.stage, v.level, v.relRaw, v.relOut, v.relFast)));
        if (const int ly = watchLayer.load (std::memory_order_relaxed); ly >= 0 && v.lyIdx >= 0 && v.lyIdx != ly) continue;   // (the pictures show one layer; the meters above count them all)
        int at = nv;
        while (at > 0 && pick[at - 1]->id < v.id) --at;   // the newest first
        if (at >= SynthSnap::kVoices) continue;
        for (int k = juce::jmin (nv, SynthSnap::kVoices - 1); k > at; --k) pick[k] = pick[k - 1];
        pick[at] = &v;
        nv = juce::jmin (nv + 1, (int) SynthSnap::kVoices);
    }
    s.voices = nv;
    for (int i = 0; i < nv; ++i)
    {
        const Voice& v = *pick[i];
        s.age[i] = v.wAge; s.rel[i] = ! v.gate || v.stage >= 3 ? v.wRel : -1.0f; s.level[i] = v.inst < (int) song.instruments.size() ? juce::jlimit (0.0f, 1.3f, envOutput (soundOf (v), v.stage, v.level, v.relRaw, v.relOut, v.relFast)) : 0.0f;
    }
    if (nv > 0)
    {
        const Voice& v = *pick[0];
        const bool analog = v.inst >= 0 && v.inst < (int) song.instruments.size() && soundOf (v).engine == 4;
        s.lfo1 = (float) (analog ? v.vs.lfoPh[0] : v.lfoPh); s.lfo2 = (float) (analog ? v.vs.lfoPh[1] : v.lfo2Ph);
        s.cutoff = v.wCut; s.wtPos = v.wPos; s.vw[0] = v.vwNow[0]; s.vw[1] = v.vwNow[1]; s.vw[2] = v.vwNow[2];
    }
    synSeq.fetch_add (1);
    synSnap = s;
    synSeq.fetch_add (1);
}

// Which slices of the watched sampler instrument sound now (voices that have not ended), for the highlight in the sample view.
void Engine::publishSlices()
{
    const int watch = sliceWatch.load (std::memory_order_relaxed);
    juce::uint64 bits[2] = { 0, 0 };
    if (watch >= 0 && watch < (int) song.instruments.size())
    {
        const auto& in = song.instruments[(size_t) watch];
        if (in.type == Instrument::Sampler && ! in.slices.empty())
            for (const auto& v : voices)
            {
                if (! v.active || v.inst != watch || v.delayLeft > 0) continue;
                const int idx = v.note - in.rootNote;
                if (idx >= 0 && idx < 128 && idx < (int) in.slices.size()) bits[idx >> 6] |= (juce::uint64) 1 << (idx & 63);
            }
    }
    sliceLit[0].store (bits[0], std::memory_order_relaxed); sliceLit[1].store (bits[1], std::memory_order_relaxed);
}

// Where the voices of the watched sampler instrument read their sample (v.pos = frames of the original sample), for the play head of the sample view.
void Engine::publishHeads()
{
    const int watch = headWatch.load (std::memory_order_relaxed);
    if (watch < 0) return;
    int n = 0;
    for (const auto& v : voices)
        if (v.active && v.inst == watch && v.delayLeft <= 0 && n < kHeads) heads.p[n++].store (v.pos, std::memory_order_relaxed);
    for (; n < kHeads; ++n) heads.p[n].store (-1.0, std::memory_order_relaxed);
}

void Engine::getNextAudioBlock (const juce::AudioSourceChannelInfo& info)
{
    juce::ScopedNoDenormals noDenormals; // denormal floats in filters / reverb tails are a classic CPU spike -> flush them to zero
    nBeatEvt = 0;
    // Audio input: the player hands the input channels over in the first channels of the buffer, before it is cleared for the output.
    hwInValid = false;
    if (const int nIn = juce::jmin (numInputChannels.load(), info.buffer->getNumChannels()); nIn > 0)
    {
        const int n = info.numSamples;
        for (auto& v : hwIn) if ((int) v.size() < n) v.assign ((size_t) n, 0.0f);
        const float* a = info.buffer->getReadPointer (0, info.startSample);
        const float* b = info.buffer->getReadPointer (nIn > 1 ? 1 : 0, info.startSample);
        float pk = 0.0f;
        for (int i = 0; i < n; ++i) { hwIn[0][(size_t) i] = a[i]; hwIn[1][(size_t) i] = b[i]; pk = juce::jmax (pk, std::abs (a[i]), std::abs (b[i])); }
        inLevel = juce::jmax (pk, inLevel.load() * 0.85f);
        hwInValid = true;
    }
    else inLevel = inLevel.load() * 0.85f;
    info.clearActiveBufferRegion();
    // The UI only holds the song lock for microseconds, so rather than dropping a whole block (an audible click / gap) whenever it
    // happens to be held, wait for it briefly: at most ~35% of this block's duration (max 2 ms).
    bool locked = song.lock.tryEnter();
    if (! locked)
    {
        const double budgetMs = juce::jmin (2.0, 0.35 * 1000.0 * info.numSamples / juce::jmax (8000.0, sr));
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        do
        {
            for (int i = 0; i < 64 && ! locked; ++i) { locked = song.lock.tryEnter(); }
            if (! locked) juce::Thread::yield();
        }
        while (! locked && juce::Time::getMillisecondCounterHiRes() - t0 < budgetMs);
    }
    if (! locked) return;
    struct Unlock { juce::CriticalSection& l; bool& inBlock; ~Unlock() { inBlock = false; l.exit(); } } unlock { song.lock, hwInBlock };
    {   // wall-clock time of this block for the MIDI out: follows the real time slowly, so the jitter of the callback does not reach the MIDI
        const double nowW = juce::Time::getMillisecondCounterHiRes();
        if (! hwWallInit || std::abs (nowW - hwBlockWall) > 40.0) { hwBlockWall = nowW; hwWallInit = true; }
        else hwBlockWall += 0.08 * (nowW - hwBlockWall);
        hwChunkWall = hwBlockWall;
        hwInBlock = true;
    }
    const juce::int64 cpuT0 = juce::Time::getHighResolutionTicks();   // (0.3.221)
    std::fill (std::begin (cpuAcc), std::end (cpuAcc), 0.0);
    hostTransport.bpm.store (bpmNow()); // tempo / position for hosted plug-ins (VST2 time info, VST3 play head)
    hostTransport.looping.store (loopPattern.load());
    hostTransport.sigNum.store (song.sigNum); hostTransport.sigDen.store (song.sigDen);

    const int total = info.numSamples;
    if ((int) mixL.size() < total)
    {
        mixL.assign ((size_t) total, 0.0f);
        mixR.assign ((size_t) total, 0.0f);
        for (auto& t : trk) for (auto& c : t) c.assign ((size_t) total, 0.0f);
        for (auto& t : frz) for (auto& c : t) c.assign ((size_t) total, 0.0f);
        for (auto& t : sideBuf) for (auto& c : t) c.assign ((size_t) total, 0.0f);
    }
    for (auto& r : rk) for (auto& c : r) if ((int) c.size() < total) c.assign ((size_t) total, 0.0f);
    if (pluginBuf.getNumSamples() < total) pluginBuf.setSize (kPluginChans, total, false, true, false);
    std::fill_n (mixL.data(), total, 0.0f);
    std::fill_n (mixR.data(), total, 0.0f);

    playVoice();
    int done = 0;
    while (done < total)
    {
        int chunk = total - done;
        double frac = 0.0;
        const bool count = counting.load();
        if (count && countTo < 1.0)
        {
            if (countLeft <= 0) { const double over = countTo; play (countOrder, countRow); samplesToRow = juce::jmin (0.0, over); playedSamples = (juce::int64) std::llround (-samplesToRow); }   // (the song begins at this sample; when the block did not allow that, it counts from where it should have been)
            else { if (nBeatEvt < kMaxBeatEvt) beatEvt[nBeatEvt++] = { done, countLeft % countPer == 0, true }; --countLeft; countTo += countLen; }
        }
        if (counting.load())
        {
            chunk = juce::jmin (chunk, juce::jmax (16, (int) std::ceil (countTo)));
            if (total - done - chunk < 16) chunk = total - done;
            countTo -= chunk;
        }
        hwChunkWall = hwBlockWall + (double) done * 1000.0 / sr;
        hwInOff = done;
        if (playing.load())
        {
            // The tempo moved inside the row (a tempo lane or LFO on the master, the BPM box): the rest of the row stretches with it, so a
            // tempo curve is followed smoothly and not one row late (0.3.183). A steady tempo gives exactly the old row lengths.
            if (samplesToRow > 0.0 && rowSpr > 0.0)
                if (const double s = samplesPerRow(); s != rowSpr) { samplesToRow *= s / rowSpr; rowSpr = s; }
            if (samplesToRow <= 0.0 && songEnding.load())
            {
                songEnding = false;
                playing = false; // the last row is over: let held notes ring out through their release / the effect tails
                for (int t = 0; t < kMaxTracks; ++t) releaseTrack (t, false);
                hwPanic();
            }
            else if (samplesToRow <= 0.0)
            {
                if (passCount != roundSeen) { roundSeen = passCount; if (loopPattern.load() && roundN.load() < (int) roundAt.size()) { roundAt[(size_t) roundN.load()] = playedSamples.load(); roundN = roundN.load() + 1; } }
                triggerRow();
                if (playing.load())
                {
                    if (const int br = curRow % song.rowsPerBar(); br % song.rowsPerClick() == 0 && nBeatEvt < kMaxBeatEvt)
                        beatEvt[nBeatEvt++] = { done, br == 0 };   // a beat starts with this chunk (the first of every bar is the accent)
                    rowSpr = samplesPerRow();
                    samplesToRow += rowSpr;
                    advanceRow();
                }
            }
            if (playing.load())
            {
                // A row boundary may land a hair inside the block; rather than render a chunk of 1-2 samples (which
                // hosted plug-ins dislike), let the row start a few samples late: the sub-sample error carries over.
                constexpr int kMinChunk = 16;
                chunk = juce::jmin (chunk, juce::jmax (kMinChunk, (int) std::ceil (samplesToRow)));
                if (total - done - chunk < kMinChunk) chunk = total - done;
                frac = juce::jlimit (0.0, 1.0, 1.0 - samplesToRow / samplesPerRow());
            }
        }
        if (voiceLeft > 0) { if (chunk > 80) chunk = 64; moveVoice (chunk); }   // (the live voice slides to its note)
        hostTransport.playing.store (playing.load());
        hostTransport.ppq.store (ppqPos);
        hostTransport.samples.store (transportSamples);
        renderChunk (mixL.data() + done, mixR.data() + done, chunk, frac);
        if (playing.load()) { ppqPos += chunk / sr * bpmNow() / 60.0; transportSamples += chunk; }
        if (playing.load()) { samplesToRow -= chunk; playedSamples += chunk; }
        done += chunk;
    }
    voiceClock += total;

    publishGrains();
    publishSlices();
    publishHeads();
    publishSynth (total);
    hwBlockWall += (double) total * 1000.0 / sr;

    if (playing.load())
    {
        const double spr = samplesPerRow();
        posSeq.fetch_add (1);
        posOrder = pubOrder.load(); posRow = pubRow.load(); posEnding = songEnding.load();
        pubFrac = juce::jlimit (0.0, 1.0, 1.0 - samplesToRow / spr);
        pubRowMs = spr / sr * 1000.0;
        pubBlockMs = juce::Time::getMillisecondCounterHiRes();
        posSeq.fetch_add (1);
    }

    if (dcFilter.load())
    {
        // y[n] = x[n] - x[n-1] + R * y[n-1]: a one-pole high-pass at ~5 Hz, inaudible but it removes a constant offset within a fraction of a second
        const double R = 1.0 - 6.283185307179586 * 5.0 / juce::jmax (8000.0, sr);
        float* chans[2] = { mixL.data(), mixR.data() };
        for (int c = 0; c < 2; ++c)
        {
            double x1 = dcX[c], y1 = dcY[c];
            float* d = chans[c];
            for (int i = 0; i < total; ++i)
            {
                const double x = d[i];
                const double y = x - x1 + R * y1;
                x1 = x; y1 = y;
                d[i] = (float) y;
            }
            dcX[c] = x1; dcY[c] = y1;
        }
    }
    else dcX[0] = dcX[1] = dcY[0] = dcY[1] = 0.0;

    {   // (0.3.221) the shares of the block time: rise fast, fall slowly (a heavy moment stays readable); a block slower than its own sound is a dropout
        const double tps = (double) juce::Time::getHighResolutionTicksPerSecond();
        const double budget = juce::jmax (1.0, (double) total / juce::jmax (8000.0, sr) * tps);
        const double used = (double) (juce::Time::getHighResolutionTicks() - cpuT0);
        double tracks = 0.0;
        for (int t = 0; t < kMaxTracks; ++t) tracks += cpuAcc[t];
        cpuAcc[kMaxTracks] = juce::jmax (0.0, used - tracks);
        auto smooth = [] (std::atomic<float>& a, float now) { const float o = a.load (std::memory_order_relaxed); a.store (now > o ? o + 0.5f * (now - o) : o + 0.04f * (now - o), std::memory_order_relaxed); };
        for (int t = 0; t <= kMaxTracks; ++t) smooth (cpuShare[(size_t) t], (float) (cpuAcc[t] / budget));
        const float blk = (float) (used / budget);
        smooth (cpuBlock, blk);
        cpuPeak.store (juce::jmax (blk, cpuPeak.load (std::memory_order_relaxed) * 0.995f), std::memory_order_relaxed);
        if (blk > 1.0f && total >= 32)
        {
            const int i = dropCount.load();
            dropWhen[(size_t) (i % kDropLog)].store (juce::Time::getMillisecondCounter());
            dropWhere[(size_t) (i % kDropLog)].store (playing.load() ? pubOrder.load() * 1000 + pubRow.load() : -1);
            dropCount.store (i + 1);
        }
    }

    const bool hqOut = song.hqSound;
    const int om = outMode.load (std::memory_order_relaxed);
    if (hqOut && om == 0)   // the new sound: a limiter that leaves everything below its ceiling alone
    {
        if (! limOn) { outLim.reset(); limOn = true; }
        outLim.process (mixL.data(), mixR.data(), total);
    }
    else
    {
        limOn = false;
        if (hqOut && om == 1) for (int i = 0; i < total; ++i) { mixL[(size_t) i] = outSh[0].tanh (mixL[(size_t) i]); mixR[(size_t) i] = outSh[1].tanh (mixR[(size_t) i]); }
    }
    const bool soft = softClip.load() && ! hqOut;
    auto* buf = info.buffer;
    for (int c = 0; c < buf->getNumChannels(); ++c)
    {
        auto* dst = buf->getWritePointer (c, info.startSample);
        const auto* src = (c & 1) ? mixR.data() : mixL.data();
        for (int i = 0; i < total; ++i)
            dst[i] = soft ? std::tanh (src[i]) : juce::jlimit (-1.0f, 1.0f, src[i]);
    }
    if (playing.load() && buf->getNumChannels() > 0)
        loud.process (buf->getReadPointer (0, info.startSample), buf->getReadPointer (buf->getNumChannels() > 1 ? 1 : 0, info.startSample), total);
}
// The lowest note that sounds on a lane now (Hz, in the song's tuning), 0 = none: what Spectral follows when its pitch comes from MIDI (0.3.260)
float Engine::laneNoteHz (int lane) const
{
    int low = -1;
    for (const auto& v : voices)
        if (v.active && v.gate && song.leaderOf (v.track) == lane && (low < 0 || v.note < low)) low = v.note;
    return low < 0 ? 0.0f : (float) (440.0 * std::pow (2.0, (song.tuning.semis (low) - 9.0) / 12.0));
}
} // namespace tk
