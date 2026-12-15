#pragma once
#include "Effects.h"
#include "ClipStretch.h"
#include "TrackEq.h"
#include "TrackEdit.h"
#include "SynthTables.h"
#include "Loudness.h"
#include "HardwareMidi.h"
#include "AnalogSynth.h"
#include "DrumSynth.h"
#include "Oversample.h"
#include "FxCmd.h"
#include "Decks.h"
#include "VoiceEvents.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>

namespace tk
{
// Sample-accurate pattern sequencer + voice renderer + per-track mixer/FX.
// All song access happens under song.lock; the audio thread only try-locks it.
inline bool gKeepNoTransient = false;   // tests only: switch the hit preservation of keep length off

class Engine : public juce::AudioSource
{
public:
    explicit Engine (Song& s) : song (s) { SynthTables::get(); vaDly.assign (voices.size() * (size_t) va::kDlyLen, 0.0f); sessReset(); }   // builds the wavetables here, not on the audio thread

    void prepareToPlay (int samplesPerBlock, double sampleRate) override;
    void releaseResources() override {}
    void getNextAudioBlock (const juce::AudioSourceChannelInfo&) override;

    void play (int fromOrder, int fromRow);
    void clipsEdited() { clipsDirty = true; }   // audio clips were added, moved, changed or wiped: what plays now follows at the next row
    void stop();
    // Live mode (performance grid): plays one pattern in a loop; liveQueued switches to another pattern at the quantise point.
    void playLive (int pattern);
    bool isLive() const { return liveMode.load() || sessionMode.load(); }   // (the screen does not follow a song position in either: the session view has its own)
    int getLivePattern() const { return liveCur.load(); }
    int getLiveQueued() const { return liveQueued.load(); }
    std::atomic<bool> liveMode { false };
    std::atomic<int> liveCur { 0 }, liveQueued { -1 }, liveQuant { 3 }; // quantise: 0 row, 1 beat, 2 bar, 3 end of the pattern

    // Decks (0.3.267): while the song plays, deck B (Song::orderB) can take over from the order list (deck A), or back, at a bar line. Both decks have their own place in their own
    // list. deckFade (to, bars): 0 = all A, 1 = all B; bars: how many bars of mix the way there takes (0 = jump at the next bar line; the fader dragged by hand does that).
    // Only the engine that plays for the user does this (setLive); an export plays deck A.
    void deckFade (float to, int bars);
    float getDeckTarget() const { return deckTarget.load(); }
    float getDeckNow() const { return deckShown.load(); }               // what plays: 0 = A .. 1 = B
    int getDeckPos (int deck) const { return pubDeckPos[deck & 1].load(); }   // the slot of that deck's list that plays (or would play)
    int getDeckRow (int deck) const { return pubDeckRow[deck & 1].load(); }   // and the row of its pattern
    void cueDeck (int deck, int slot);                                  // the slot that deck goes on from: when its pattern ends, or when it comes in
    int getDeckCue (int deck) const { return deckCue[(size_t) (deck & 1)].load(); }
    void forgetCues() { deckCue[0] = deckCue[1] = -1; }
    void playDeck (int deck);                                           // from the performance grid: to that deck (from a pad: at the quantise point; stopped: start there)
    void swapDecks();                                                   // the two arrangements change places, what you hear goes on
    void prepareDecks();                                                // message thread, many times a second: makes the mixes the next bar line can need
    bool decksLive() const { return liveEngine && ! song.orderB.empty(); }
    int testDeckMisses() const { return deckMisses; }                   // (tests) bar lines that found no mix ready

    // Session mode (0.3.82): every track plays a clip of its own (the notes of one track in a pattern), launched on its own and looping on its own
    // length, as in the session view. A launch waits for the quantise point (Song::sessionQuant); the first launch starts the transport.
    // getClipPlaying: the pattern playing on the track (-1 nothing); getClipQueued: -2 nothing waiting, -1 a stop is waiting, else the pattern.
    std::atomic<bool> sessionMode { false };
    void playSession();
    void launchClip (int leader, int pattern);
    void stopClip (int leader);
    void launchScene (int scene);
    void stopAllClips();
    int getClipPlaying (int leader) const { return leader >= 0 && leader < kMaxTracks ? sessPlay[(size_t) leader].load() : -1; }
    int getClipQueued (int leader) const { return leader >= 0 && leader < kMaxTracks ? sessQueued[(size_t) leader].load() : -2; }
    int getClipRow (int leader) const { return leader >= 0 && leader < kMaxTracks ? sessRow[(size_t) leader].load() : 0; }
    juce::int64 getSessionRow() const { return sessGlobalRow.load(); }
    juce::int64 getSessionEndRow() const { return sessEndRow.load(); }   // the row the last session run stopped on
    // The performance can be recorded: every clip start / stop is logged with the row (counted from the start of the transport) it happened on.
    struct SessEvt { juce::int64 row = 0; int leader = 0, pat = -1; };
    std::atomic<bool> sessRecord { false };
    std::vector<SessEvt> sessLog;   // (filled on the audio thread while the song lock is held; read it after stopping)
    // The loop brace of the lane view: while playing the song, slots loopFrom..loopTo (order list positions) repeat. -1 = no loop.
    std::atomic<int> loopFrom { -1 }, loopTo { -1 };
    bool isPlaying() const { return playing.load(); }
    // (0.3.266) The metronome counts `bars` bars in the tempo of that place, then the song starts there - to the sample. Nothing of the song moves or sounds before.
    void playCounted (int order, int row, int bars);
    bool isCounting() const { return counting.load(); }
    std::atomic<int> muteClips { -1 };   // a track that is being recorded: its own audio clips keep quiet
    std::vector<juce::int64> roundStarts() const { std::vector<juce::int64> v; for (int i = 0; i < roundN.load(); ++i) v.push_back (roundAt[(size_t) i]); return v; }   // where (samples played) the repeating pattern began again
    // A plug-in that threw an error while making sound: counted here (the app used to crash), the name of the last one kept.
    std::atomic<int> pluginFaults { 0 };
    int pdcLatency() const { return pdcMaxLat.load(); }              // samples the song is late at the output because of plug-in latencies
    int trackLatency (int t) const { return t >= 0 && t < kMaxTracks ? pdcLatT[t].load() : 0; }   // plug-in latency of one lane, in samples
    char pluginFaultName[96] {};
    LoudnessMeter loud;   // master output loudness (LUFS), measured while playing
    int getOrderPos() const { return pubOrder.load(); }
    int getRow() const { return pubRow.load(); }
    // Exact play position for smooth scrolling: the row being played, how far into it the audio was at the end of the last audio block,
    // and when that was (hi-res ms). The screen extrapolates from here; nothing is estimated from timing.
    struct PlayPos { int order = 0, row = 0; double frac = 0.0, ms = 0.0, rowMs = 500.0; bool ending = false; };
    bool readPlayPos (PlayPos& pp) const
    {
        for (int tries = 0; tries < 8; ++tries) // seqlock: the audio thread writes all fields of one snapshot between two counter bumps
        {
            const auto s1 = posSeq.load();
            if (s1 & 1u) continue;
            pp.order = posOrder.load(); pp.row = posRow.load(); pp.frac = pubFrac.load(); pp.ms = pubBlockMs.load(); pp.rowMs = pubRowMs.load(); pp.ending = posEnding.load();
            if (s1 == posSeq.load())
            {
                if (filmClock && pp.ms > 0.0) pp.ms = juce::Time::getMillisecondCounterHiRes();
                return pp.ms > 0.0;
            }
        }
        return false;
    }
    bool filmClock = false;   // dev (PromoFilm.inc): the pictures are not painted in real time, the position is the one of the last block
    double getPlayedSeconds() const { return playedSamples.load() / sr; }
    juce::int64 getVoicesStarted() const { return voicesStarted; }   // (tests) how many voices the song has started since the Engine was made
    double liveTempo() const { return tempoNow(); }   // the tempo as it plays: the song's BPM, moved by a tempo lane / modulation on the master (0.3.183)
    double liveSamplesPerRow() const { return samplesPerRow(); }   // (tests)
    int testPreviewInst (int note) const   // (tests) the instrument of a sounding keyboard note, or -1
    {
        const juce::ScopedLock sl (song.lock);
        for (auto& v : voices) if (v.active && v.preview && v.gate && v.note == note) return v.inst;
        return -1;
    }
    juce::int64 getPlayedSamples() const { return playedSamples.load(); }   // exact length of what has played (stops counting when the song ends)

    // Live (keyboard) notes are polyphonic: every key gets its own voice / MIDI note, released by (track, note).
    void previewNote (int track, int inst, int note, float vol = 1.0f);
    void previewOff (int track, int note);
    void previewPad (int track, int inst, int pad, float vol = 1.0f);   // the drum synth (0.3.271): one pad as it is built, whatever the notes of the kit play
    void previewAllOff();
    // Live expression of a sounding keyboard note (MPE: per-note pitch bend, pressure, slide; or the pitch wheel): pitch in semitones, filter offset in
    // octaves (synth instruments), volume factor. Plug-in instruments get the raw MIDI instead (previewMidi / previewMidiAll).
    void previewExpression (int track, int note, double bendSemis, float filterOct, float ampMul);
    // The pressure of a held computer key (0.3.269, KeyPressure.h): filter offset and volume factor, reached in some 10 ms, for the built-in instruments; plug-ins and hardware get `pressure`
    // (0 .. 1) as aftertouch: out 1 = of the channel (the key that is pushed deepest), 2 = of the note itself, 0 = nothing.
    void previewPressure (int track, int note, float filterOct, float ampMul, float pressure, int out);
    int previewBendRange (int track, int note);
    bool previewMpeOff (int track, int note);   // the synth that plays this held keyboard note has MPE switched off
    void previewMidi (int track, int note, const juce::MidiMessage&);   // to the plug-in playing that live note
    void previewMidiAll (const juce::MidiMessage&);                      // to every plug-in with a live note (master channel messages)
    // The live voice (0.3.267, VoicePlay.inc): the tracker on the audio input sends what it heard, the next block plays it, and says where the song was. Nobody waits.
    bool voiceSend (const VoiceCmd& c) { return voiceIn.push (c); }      // the audio thread (one at a time)
    bool voiceHeard (VoiceMark& m) { return voiceOut.pop (m); }          // the message thread
    std::atomic<int> voiceLate { 0 };                                    // samples between what the sound card plays and what it hears back
    // Tests: the note that sounds on a track: its level (0 .. 64) and how far its pitch has moved from its key (semitones, without vibrato and arpeggio)
    struct TestNote { bool on = false; int note = 0; double vol = 0.0, shift = 0.0, pan = 0.0; };
    TestNote testNote (int t) { if (auto* v = trackVoice (t)) return { true, v->note, (double) v->vcur, 12.0 * std::log2 (v->pitchMul), (double) v->pan }; return {}; }
    float testVoiceBend() const { return voiceBend; }
    struct TestPress { bool on = false; float amp = 1.0f, filt = 0.0f, vol = 0.0f; };   // (0.3.269) where the pressure of a live note is going
    TestPress testPressure (int track, int note) const { for (auto& v : voices) if (v.active && v.preview && v.gate && v.track == track && v.note == note) return { true, v.mpeAmpTo, v.mpeFiltTo, v.vol }; return {}; }
    // 0.3.266: the modulation wheel (0..1) of the notes that are played live, and any controller / channel pressure (status 0xB0 / 0xD0) for the plug-in or the hardware instrument
    // that plays on the track and for the ones that sound live
    void setLiveWheel (float v) { liveWheel = juce::jlimit (0.0f, 1.0f, v); }
    void liveController (int track, int inst, int status, int num, int value);
    float testWheel (int track) const { return effWheel[track]; }
    // The next live notes of plug-in instruments go out on this MIDI channel (1-16; 0 = the track's own channel). With an MPE zone the plug-in is told about
    // the zone (MPE Configuration Message) before its first note.
    struct MpeOut { int channel = 0; bool upper = false; int members = 15, bendRange = 48, masterRange = 2; } mpeOut;

    // Hosted plug-ins. Setters take ownership; instances are prepared here and may be replaced while running.
    // track -1 addresses the master bus, rackAddr (r) an FX rack.
    void setInstrumentPlugin (int inst, std::unique_ptr<juce::AudioPluginInstance> p);
    void removeInstrumentSlot (int inst);  // the instrument list lost entry `inst`: hosted plug-ins of the later ones move down, live notes stop
    void shiftTracks (int at, int delta); // keeps hosted track effects with their track when a note column is added / removed
    // 0.3.266: the tracks were put in another order (TrackEdit.h; call under song.lock, after the song): notes, plug-ins and the session clips go with their track and the
    // song plays on. The plug-ins of the tracks that went are handed back: destroy them outside the lock.
    void remapTracks (const TrackRemap&, std::vector<std::unique_ptr<juce::AudioPluginInstance>>& gone);
    void setFxPlugin (int track, int slot, std::unique_ptr<juce::AudioPluginInstance> p);
    void moveFxPlugin (int fromTrack, int fromSlot, int toTrack, int toSlot);   // the instance of a hosted effect goes with its effect (Song::moveEffect); call with song.lock held
    juce::AudioPluginInstance* getInstrumentPlugin (int inst) const;
    juce::AudioPluginInstance* getFxPlugin (int track, int slot) const;
    void clearPlugins (std::vector<std::unique_ptr<juce::AudioPluginInstance>>* removed = nullptr);
    void swapPlugins (Engine& other); // hands every hosted plug-in to the other engine (offline export)
    double getSampleRate() const { return sr; }

    // ext.Hardware instruments: MIDI out to real devices. The live engine gets the output (offline renders do not send anything).
    void setHardware (HardwareMidi* h) { hw = h; }
    std::atomic<double> outputLatencyMs { 0.0 };   // output latency of the audio device: MIDI is held back this long so it lines up with the audio
    float getHwValue (int inst, int route) const { return inst >= 0 && inst < kMaxInstruments && route >= 0 && route < kMaxHwRoutes ? hws->shown[inst][route].load() : 0.0f; }
    void hwPanic();   // sustain off + all notes off on every hardware channel, MIDI stop to the clocked ports
    std::atomic<int> numInputChannels { 0 };   // active input channels of the audio device (told by the main window); input 1 / 2 feed ext.Hardware instruments
    float getInputLevel() const { return inLevel.load(); }
    // The plug-in parameter a lane addresses (see kPluginParamBase), or nullptr when the plug-in is not loaded.
    juce::AudioProcessorParameter* findPluginParam (int track, int param) const;

    // Freeze: a track with frozenUse set does not play its instrument. Every note of the track plays its own slice of the frozen audio
    // (sampler instrument Track::freezeInst, see Instrument::freezeMap) in stereo, added after the track's effects and before its EQ / fader,
    // which is where it was recorded.
    void setFrozenUse (int track, bool on) { if (track >= 0 && track < kMaxTracks) frozenUse[track].store (on); }
    bool getFrozenUse (int track) const { return track >= 0 && track < kMaxTracks && frozenUse[track].load(); }
    void copyFrozenFrom (const Engine& o) { for (int t = 0; t < kMaxTracks; ++t) frozenUse[t].store (o.frozenUse[t].load()); }
    // Offline freeze render (not for the live engine): while playing, the signal of lane tapTrack at that point is appended to tap, and
    // every note that starts on that lane is logged with the position in tap where it starts.
    struct FrozenTrig { int pat = 0, row = 0, col = 0, note = 0, inst = 0; juce::int64 frame = 0; };
    int tapTrack = -1;
    std::vector<float> tap[2];
    std::vector<FrozenTrig> trigLog;

    // Live picture of the granular engine for the sample page: every sounding grain of the watched instrument and, per voice, where the
    // play position is (base: Position + Scan travel; centre: with the LFO modulation added). All positions are 0..1 of the grain source.
    struct GrainView { float pos = 0.0f, phase = 0.0f, pan = 0.0f, level = 0.0f; bool reverse = false; float from = 0.0f, span = 0.0f; };   // from, span: the part of the source the grain reads (0.3.257)
    struct GrainSnap
    {
        static constexpr int kMaxGrains = 256, kMaxVoices = 16;
        int grains = 0, voices = 0;
        GrainView g[kMaxGrains];
        float base[kMaxVoices] {}, centre[kMaxVoices] {}, level[kMaxVoices] {};
    };
    // Sample view: which slices of the watched instrument sound right now (bit i of sliceLit[i / 64] = slice i), set by the screen.
    std::atomic<int> sliceWatch { -1 };
    std::atomic<juce::uint64> sliceLit[2] { { 0 }, { 0 } };
    // Sample view play heads: where the voices of the watched sampler instrument read their sample right now (frames of the original sample,
    // -1 = slot unused), refreshed once per audio block while headWatch >= 0 (set by the screen; -1 = nothing is collected).
    static constexpr int kHeads = 8;
    struct HeadSlots { std::atomic<double> p[kHeads]; HeadSlots() { for (auto& a : p) a.store (-1.0); } };
    std::atomic<int> headWatch { -1 };
    HeadSlots heads;
    int readHeads (double* out) const   // the positions of the sounding voices (0..kHeads of them)
    {
        int n = 0;
        for (int i = 0; i < kHeads; ++i) { const double v = heads.p[i].load (std::memory_order_relaxed); if (v >= 0.0) out[n++] = v; }
        return n;
    }
    // Live pictures of the synth page (0.3.163): what the voices of the watched instrument do right now, and the sound it makes
    // (its voices, with its effects when it has some, before the track, as one channel). Only collected while synthWatch >= 0.
    struct SynthSnap
    {
        static constexpr int kVoices = 8;
        int voices = 0;                                    // sounding voices, the newest first
        float age[kVoices] {}, rel[kVoices] {}, level[kVoices] {};   // seconds since the note began; seconds since it was let go (-1: still held); envelope level
        float lfo1 = 0.0f, lfo2 = 0.0f;                    // newest voice: where the LFOs are in their cycle (0..1)
        float cutoff = 0.0f;                               // newest voice: the frequency its filter works at now (0: no filter)
        float wtPos = -1.0f;                               // newest voice: the place in the wavetable (-1: no wavetable)
        float vw[3] { -1.0f, -1.0f, -1.0f };                // newest voice of the vowel engine: where the vowel stands now (front / back, open, rounding; -1: no vowel)
        float layer[Instrument::kLayers] {};               // Layers: the loudest voice of every layer
        float pad[12] {};                                  // the drum synth (0.3.271): how loud every pad sounds now
    };
    std::atomic<int> synthWatch { -1 };
    std::atomic<int> watchLayer { -1 };   // a layered synth: the layer the pictures show (-1: all)
    bool readSynth (SynthSnap& out) const
    {
        for (int tries = 0; tries < 8; ++tries)   // seqlock, as readPlayPos
        {
            const auto s1 = synSeq.load();
            if (s1 & 1u) continue;
            out = synSnap;
            if (s1 == synSeq.load()) return true;
        }
        out = SynthSnap();
        return false;
    }
    static constexpr int kSynScope = 4096;
    unsigned synthScopeCount() const { return synScopeWrite.load (std::memory_order_acquire); }
    void copySynthScope (float* dst, int n) const   // the newest n samples (n <= kSynScope), the newest last
    {
        const unsigned wp = synScopeWrite.load (std::memory_order_acquire);
        for (int i = 0; i < n; ++i) dst[i] = synScope[(wp - (unsigned) n + (unsigned) i) & (kSynScope - 1)].load (std::memory_order_relaxed);
    }
    std::atomic<int> grainWatch { -1 };   // instrument the screen wants the picture of (-1: none, nothing is collected)
    bool readGrains (GrainSnap& out) const
    {
        for (int tries = 0; tries < 8; ++tries)   // seqlock, as readPlayPos
        {
            const auto s1 = grainSeq.load();
            if (s1 & 1u) continue;
            out.grains = juce::jlimit (0, (int) GrainSnap::kMaxGrains, grainSnap.grains); out.voices = juce::jlimit (0, (int) GrainSnap::kMaxVoices, grainSnap.voices);
            for (int i = 0; i < out.grains; ++i) out.g[i] = grainSnap.g[i];
            for (int i = 0; i < out.voices; ++i) { out.base[i] = grainSnap.base[i]; out.centre[i] = grainSnap.centre[i]; out.level[i] = grainSnap.level[i]; }
            if (s1 == grainSeq.load()) return true;
        }
        out.grains = out.voices = 0;
        return false;
    }

    // (the meters: left and right apart, channel 0 / 1; without a channel the louder of the two)
    float getTrackLevel (int t, int ch) const { return levels[(size_t) t][ch & 1].load(); }
    // 0.3.221: what the audio costs. trackCpu: the share of the block time a track (leader) took - its voices, instrument plug-ins, the effect chain
    // of its instruments and its lane (effects, EQ, fader); t = kMaxTracks: the master and everything else. blockCpu: the whole block. 1.0 = all of it.
    float trackCpu (int t) const { return t >= 0 && t <= kMaxTracks ? cpuShare[(size_t) t].load (std::memory_order_relaxed) : 0.0f; }
    float blockCpu() const { return cpuBlock.load (std::memory_order_relaxed); }
    float blockCpuPeak() const { return cpuPeak.load (std::memory_order_relaxed); }
    // Dropouts: blocks that took longer than the sound they made (the audio card got them too late). The last kDropLog: when (ms, Time::getMillisecondCounter)
    // and where in the song (order * 1000 + row, -1 = stopped).
    static constexpr int kDropLog = 16;
    int dropoutCount() const { return dropCount.load(); }
    void dropoutAt (int i, juce::uint32& whenMs, int& where) const { whenMs = dropWhen[(size_t) (i % kDropLog)].load(); where = dropWhere[(size_t) (i % kDropLog)].load(); }
    void testCpu (int t, float share) { if (t >= 0 && t <= kMaxTracks) cpuShare[(size_t) t] = share; }   // (tests and pictures)
    void testDropout (int where) { const int i = dropCount.load(); dropWhen[(size_t) (i % kDropLog)] = juce::Time::getMillisecondCounter(); dropWhere[(size_t) (i % kDropLog)] = where; dropCount = i + 1; }
    float getTrackLevel (int t) const { return juce::jmax (getTrackLevel (t, 0), getTrackLevel (t, 1)); }
    // what a track that plays through another mixer channel sends into it (peak, behind its own fader, before that channel's effects and fader); 0 for the others
    float getRoutedLevel (int t, int ch) const { return routedLv[(size_t) t][ch & 1].load(); }
    float getRoutedLevel (int t) const { return juce::jmax (getRoutedLevel (t, 0), getRoutedLevel (t, 1)); }
    // Recent output of a track (post fader), newest sample last, for the oscilloscope in the track headers.
    static constexpr int kScopeLen = 2048;
    void copyScope (int t, float* dst, int n) const
    {
        const unsigned wp = scopeWrite[t].load (std::memory_order_acquire);
        for (int i = 0; i < n; ++i) dst[i] = scopeBuf[t][(wp - (unsigned) n + (unsigned) i) & (kScopeLen - 1)];
    }
    void copyMasterScope (float* dst, int n) const // mono mix of the master output
    {
        const unsigned wp = masterScopeWrite.load (std::memory_order_acquire);
        for (int i = 0; i < n; ++i) { const unsigned k = (wp - (unsigned) n + (unsigned) i) & (kScopeLen - 1); dst[i] = (masterScopeL[k] + masterScopeR[k]) * 0.5f; }
    }
    void copyMasterScopeLR (float* l, float* r, int n) const
    {
        const unsigned wp = masterScopeWrite.load (std::memory_order_acquire);
        for (int i = 0; i < n; ++i) { const unsigned k = (wp - (unsigned) n + (unsigned) i) & (kScopeLen - 1); l[i] = masterScopeL[k]; r[i] = masterScopeR[k]; }
    }
    float getMasterLevel (int ch) const { return masterLevel[ch & 1].load(); }
    float getMasterLevel() const { return juce::jmax (getMasterLevel (0), getMasterLevel (1)); }

    // Where the beats of the block just rendered start (offset in the block, and whether it is the first beat of a bar). Only positions: the engine
    // never makes the metronome sound. The live output (Metronome.h) reads them right after getNextAudioBlock and adds the click to the device
    // buffer, so nothing that renders through an Engine of its own (export, bounce, freeze) can contain a click.
    struct BeatEvt { int at = 0; bool accent = false, count = false; };   // count: of a count-in, heard also when the metronome is off
    static constexpr int kMaxBeatEvt = 64;
    BeatEvt beatEvt[kMaxBeatEvt];
    int nBeatEvt = 0;

    std::atomic<bool> loopPattern { false };
    std::atomic<bool> endOnWrap { true }; // stop (instead of looping) after the last row of the last pattern; the last row plays out first
    std::atomic<bool> songEnding { false }; // the last row is sounding, playback stops when it is over
    std::atomic<bool> softClip { false };
    std::atomic<int> outMode { 0 };       // the last stage of songs with the new sound (0.3.264): 0 a true-peak limiter, 1 soft clipping, 2 hard clipping
    float limiterReduction() const { return outLim.reduction.load (std::memory_order_relaxed); }   // dB the output limiter takes off now
    void setLive (bool b)                 // this engine plays for the user now (it does not render a file): long calculations go to another thread
    {
        liveEngine = b;
        for (auto& t : fxProc) for (auto& p : t) p.setLive (b);
        for (auto& p : masterProc) p.setLive (b);
        for (auto& r : rackProc) for (auto& p : r) p.setLive (b);
    }
    void rebusInstrument (int inst);      // its extra outputs were switched on or off
    void rebusFx (int track, int slot);   // its side chain was chosen or taken away
    juce::int64 samplesPlayed() const { return playedSamples.load(); }
    static constexpr int kExtraOuts = 15;
    std::atomic<bool> dcFilter { true }; // master output: remove any DC offset (5 Hz high-pass), e.g. from synths, plug-ins or off-centre samples

    // what the panel of a Halftime effect draws (track -1 = master, or the address of an FX rack)
    const HalfScope* halfScope (int addr, int slot) const
    {
        if (slot < 0 || slot >= kNumFxSlots) return nullptr;
        if (isRackAddr (addr)) return rackProc[juce::jlimit (0, kMaxRacks - 1, rackIndex (addr))][slot].halfScope();
        if (addr < 0) return masterProc[slot].halfScope();
        return addr < kMaxTracks ? fxProc[addr][slot].halfScope() : nullptr;
    }
    // what an effect inside a synth hears and does (the first lane on which the chain of that instrument is running; null when it is not)
    const FxScope* synthFxScope (int inst, int slot) const { const auto* p = synFxRunning (inst, slot); return p != nullptr ? p->fxScope() : nullptr; }
    const HalfScope* synthHalfScope (int inst, int slot) const { const auto* p = synFxRunning (inst, slot); return p != nullptr ? p->halfScope() : nullptr; }
    // ... and of the panels of the other effects
    const FxScope* fxScope (int addr, int slot) const
    {
        if (slot < 0 || slot >= kNumFxSlots) return nullptr;
        if (isRackAddr (addr)) return rackProc[juce::jlimit (0, kMaxRacks - 1, rackIndex (addr))][slot].fxScope();
        if (addr < 0) return masterProc[slot].fxScope();
        return addr < kMaxTracks ? fxProc[addr][slot].fxScope() : nullptr;
    }

private:
    GrainSnap grainSnap;
    std::atomic<unsigned> grainSeq { 0 };
    void publishGrains();
    void publishSlices();
    void publishHeads();
    void publishSynth (int n);
    SynthSnap synSnap;
    std::atomic<unsigned> synSeq { 0 }, synScopeWrite { 0 };
    std::atomic<float> synScope[kSynScope] {};
    std::vector<float> synMix;   // the sound of the watched instrument in the chunk that is being rendered
    double dcX[2] = { 0.0, 0.0 }, dcY[2] = { 0.0, 0.0 }; // DC blocker state per channel
    TrackEqState eqState[kMaxTracks];
    double tdcX[kMaxTracks][2] {}, tdcY[kMaxTracks][2] {}; // per-track DC blocker state
    struct Voice
    {
        bool active = false, gate = true, preview = false;
        int track = 0, inst = 0, note = 60, stage = 0;
        int zone = -1;                              // multisample: the zone of the instrument this voice plays
        juce::uint64 id = 0;
        double phase = 0.0, pos = 0.0, step = 0.0, tau = 0.0;   // tau: grain offset of the keep-length pitch shifter (source frames)
        float level = 0.0f, relStep = 0.0f, vol = 1.0f, gl = 1.0f, gr = 1.0f;
        float relRaw = 0.0f, relOut = 0.0f;   // the envelope where the release began: as counted, and as heard (with the bends)
        int cutLeft = -1, delayLeft = 0;
        // tick effects (FastTracker commands, see FxCmd.h): the command of the row the voice is in, and what it moves
        int tickLen = 0, tickLeft = 0, tickIdx = 0, retrigTicks = 0;
        NoteCmd tc;                              // the command of this row
        hq::Shaper shF[2], shD[2], shW[2];       // (0.3.264) the filter drive, the drive and the warmth of the new sound
        bool wrapped = false, smpWrapped = false;   // the loop of the sample has gone round
        double fxMul = 1.0;                      // pitch factor of the vibrato / glissando (changes every tick)
        double portaTarget = 0.0;                // tone portamento: the pitch it slides to (octaves from the note, as the pitch factor)
        bool portaOn = false;
        float vcur = 64.0f, vbase = 64.0f;       // channel volume now / at the start of the note (0..64)
        float fxAmp = 1.0f, fxAmpS = 1.0f;       // the gain of vcur / vbase (+ tremolo / tremor) and the smoothed value that is played
        float pan = 0.0f;                        // -1..1
        int vibPos = 0, tremPos = 0;
        double pitchMul = 1.0, slideRate = 1.0, arpMul = 1.0, startPos = 0.0, endPos = 0.0; // endPos > 0: slice end
        int loopDir = 1;                         // (0.3.214) a ping-pong or backward loop: -1 while it reads the loop backwards
        // modulation (0.3.125): the free envelopes (level, stage 0 attack .. 3 release), the free LFOs (phase, the last two random values, fade-in, finished), the output follower, the random value of the note
    bool mmInit = false; int mmCount = 0;
    float menv[3] {}; int mest[3] {};
    double mlPh[3] {}; float mlPrev[3] {}, mlHold[3] {}, mlFade[3] {}; bool mlDone[3] {};
    float mfollow = 0.0f, mrand = 0.0f;
    float mmKey[16] {};   // 0.3.258: per row of the matrix that moves a setting by its key: what the row adds now (source x amount; read by renderVoice)
    bool mmKeyRnd = false;   // (the analog engine: the random value of the note is drawn)
    float o1Prev = 0.0f, o2Prev = 0.0f;   // FM between the oscillators (0.3.126): the last output of oscillator 1 and 2
    bool cutSoft = false;                    // the cut that waits is a key off (Kxx): the note ends with its release
    double svPh = 0.0, svT = 0.0;            // the vibrato of the sampler (0.3.267): its phase, the seconds since the note began
    float wheel = 0.0f; double whPh = 0.0;   // the modulation wheel (0.3.266): its smoothed value, the phase of its vibrato
    bool mpeGlide = false; float mpeFiltTo = 0.0f, mpeAmpTo = 1.0f;   // (0.3.269: the pressure of a Hall-effect key moves the two below smoothly)
    double mpeBend = 1.0; float mpeFilt = 0.0f, mpeAmp = 1.0f;   // live expression (MPE controller, pitch wheel): pitch factor, filter offset in octaves, volume factor
        // synth state
        double uph[16] {}, ph2 = 0.0, phSub = 0.0, lfoPh = 0.0;
        // scatter (0.3.195): per unison voice where it starts (semitones above the note), when it begins to move (fraction of the gather time), its wavering, and the pitch factor / table level of now
        bool scInit = false; int scTick = 0; double scAge = 0.0;
        float scFrom[16] {}, scWait[16] {}, scRate[16] {}, scPh[16] {}, scMul[16] {};
        int scLv[16] {};
        float ic1[2] {}, ic2[2] {}, fa1 = 0.0f, fa2 = 0.0f, fa3 = 0.0f, fk = 1.0f, fenv = 1.0f, penv = 1.0f, lfoHold = 0.0f;
        unsigned rng = 22222u;
        int fcount = 0;
        // advanced engines (wavetable, granular, FM, LFO 2, glide, drift, lo-fi)
        static constexpr int kGrains = 64;
        struct Grain { double pos = 0.0, step = 0.0, bend = 1.0; int age = 0, len = 0; float inv = 0.0f, gl = 0.0f, gr = 0.0f, lp = 0.0f, lpc = 1.0f; };   // bend: pitch slide per sample; lp / lpc: tone filter
        Grain grain[kGrains];
        double phFm = 0.0, lfo2Ph = 0.0, glideLog = 0.0, grAcc = 1.0;
        float wenv = 1.0f, lfo2Hold = 0.0f, drift = 0.0f, driftTo = 0.0f, crL = 0.0f, crR = 0.0f;
        int driftCount = 0, crCount = 0;
        bool grInit = false;
        double grOff = 0.0, grDir = 1.0;   // travel inside the range (frames from Position), its direction (ping-pong)
        float grEnv = 1.0f;                // position envelope, falls from 1 to 0
        float grWan = 0.0f, grWanTo = 0.0f; int grWanCount = 0;   // wander: the drifting position offset and its next target
        float wtRnd = 2.0f, wfb[16] {}; bool wtPhInit = false;     // wavetable: random position of this note (2 = not drawn yet), feedback warp memory per unison voice
        // additive engine: per partial and channel a rotating point (x, y) with its step (c, s); levels glide to their target
        bool adInit = false;
        int adTick = 0;
        double adSt = -1.0;
        float adEnv = 1.0f, adSig = 0.0f, adNorm = 1.0f, adLastB = -9.0f, adLastP = -9.0f, adLastM = -9.0f, adLastF = -9.0f, adAge = 0.0f;
        float adX[2][Instrument::kAdMax], adY[2][Instrument::kAdMax], adC[2][Instrument::kAdMax], adS[2][Instrument::kAdMax];
        float adA[Instrument::kAdMax], adDA[Instrument::kAdMax], adDampA[Instrument::kAdMax], adShPh[Instrument::kAdMax], adAmp[Instrument::kAdMax];
        // vowel engine (0.3.247): the glottal cycle, the five formant resonators per side, the motion between vowel A and B
        bool vwInit = false;
        int vwTick = 0;
        double vwPh = 0.0, vwAge = 0.0;
        float vwR[2][5][5] {};          // [side][formant] a, b, c, y1, y2
        float vwMot = 0.0f, vwFrom[3] {}, vwTo[3] {}, vwStepPh = 1.0f, vwVibPh = 0.0f, vwHp = 0.0f, vwNz = 0.0f, vwGain = 1.0f, vwLp = 0.0f, vwNoseG = 1.0f;   // (vwR[1]: the nose (two resonances, two notches) and the hiss of the teeth, 0.3.254)
        float vwNow[3] { -1.0f, -1.0f, -1.0f };   // the place (x, y, rounding) the formants were set for: for the screen
        // more synth (0.3.48)
        float nz0 = 0.0f, nz1 = 0.0f, nz2 = 0.0f, nzPrev = 0.0f;   // coloured noise
        double phSyncM = 0.0;                                      // oscillator 2 hard sync: the master cycle
        float lfoFadeLvl = 0.0f, fbPrev = 0.0f;                    // LFO fade-in level; FM feedback memory
        float ic1b[2] {}, ic2b[2] {}, tl[2] {};                    // second filter stage (24 dB); tone tilt
        float fbLp[2] {};                                          // fatten: the low-pass of the body shelf
        bool fatInit = false;                                      // fatten: the chorus delay line of this note was cleared (engines 0-3 borrow the analog chorus state `vs` and its delay line)
        float grMod = 0.0f;    // last position modulation (fraction of the source), for the screen
        float wAge = 0.0f, wRel = 0.0f, wCut = 0.0f, wPos = -1.0f;   // for the live pictures of the synth page: seconds sounding / released, filter frequency, wavetable position
        int grSrcLen = 0;      // length of the grain source this voice reads
        int onIdx = -1, burst = 0;   // keep length: index of the next hit of the sample; samples left of the untouched play-through of a hit
        double bPos = 0.0;           // ... and where in the (buffer) sample it reads
        double kAdj[4] { 0.0, 0.0, 0.0, 0.0 };   // keep length: the offset (source frames) that lines up each of the four grains with the others
        // layers engine (engine 5, 0.3.124): the oscillator layer's own phases (the wavetable layer keeps `phase` / `uph`), the sample layer's play position, filter 2
        double oph = 0.0, ouph[16] {}, smpPos = 0.0;
        bool smpDone = false;
        float f2ic1[2] {}, f2ic2[2] {}, f2a1 = 0.0f, f2a2 = 0.0f, f2a3 = 0.0f, f2k = 1.0f;   // (unused since 0.3.263)
        // the filters of the classic voice (engines 0-3, 5-7) since 0.3.263: the saturating models of the analog engine (AnalogSynth.h)
        va::LadderK cLk; va::SvfK cKa, cK2;
        va::LadderS cLad[2]; va::SvfS cA[2], cB[2], c2[2];
        int f2count = 0;
        va::VaState vs;                          // analog engine (engine 4): everything the voice remembers
        ovs::Half dec[2][2];                     // oversampling: the filters that bring the voice back down ([4x -> 2x, 2x -> 1x][left, right])
        int osTail = 0;                          // ... and, after the voice has ended, the samples its filters still need to run out
        int nzLeft = 0; float nzHeld = 0.0f;     // ... noise keeps the colour it has without oversampling: a new value once per ordinary sample
        int drPad = -1; float drSemis = 0.0f; drum::Hit dr;   // the drum synth (0.3.271): the pad this voice plays (-1: not a drum), its pitch, the hit
        bool relFast = false;                    // the release was asked to be quick (a new note on the track, a cut): a short linear fade instead of the instrument's release
        // Layers (0.3.128): a note of a Layers instrument starts one voice per layer that is on. Each plays the remembered sound of its engine tab (lyIdx = the layer, -1 = an ordinary voice),
        // the voices of one note share `id` and `grp` (the id of the first one); the first is the leader (the lane commands find it), the others are followers (fol) that get the same commands.
        int lyIdx = -1;
        bool fol = false;
        juce::uint64 grp = 0;
        double lyMul = 1.0;                      // the tuning of the layer (a pitch factor)
    };

    // Tempo: the song's, until an F command changes it (F01..F1F ticks per row, F20..FF the length of a tick: 2.5 / BPM seconds, as in FastTracker 2)
    int ticksNow() const { return fxTicks > 0 ? fxTicks : juce::jmax (1, song.ticks); }
    // The song's tempo as it plays: the BPM of the song bar, moved by a tempo lane / modulation route on the master (0.3.183)
    double tempoNow() const { const float t = effTempo; return t > 0.0f ? (double) t : (double) song.bpm; }
    double samplesPerRow() const
    {
        if (fxTicks == 0 && fxTickSec <= 0.0) return sr * 60.0 / (tempoNow() * song.lpb);
        const double tickSec = fxTickSec > 0.0 ? fxTickSec : 60.0 / (tempoNow() * song.lpb * juce::jmax (1, song.ticks));
        return sr * tickSec * ticksNow();
    }
    double bpmNow() const { return fxTicks == 0 && fxTickSec <= 0.0 ? tempoNow() : 60.0 * sr / (samplesPerRow() * juce::jmax (1, song.lpb)); }
    double clipTempo() const { return playing.load() && rowSpr > 0.0 && rowSpr != samplesPerRow() ? 60.0 * sr / (rowSpr * juce::jmax (1, song.lpb)) : bpmNow(); }   // the tempo the current stretch of the row is counted with (a clip has to move exactly as the rows do)
    float effTempo = 0.0f;     // tempo from the master's tempo lane / modulation (0: none, the song's BPM); set by computeEffective
    double rowSpr = 0.0;       // the row length (samples) the rest of the current row was counted with (a tempo change inside the row rescales it)
    int tickLenNow() const { return juce::jmax (1, (int) (samplesPerRow() / ticksNow())); }
    int fxTicks = 0;           // F: ticks per row (0: the song's)
    double fxTickSec = 0.0;    // F: seconds per tick (0: the song's)
    // FastTracker-style effects
    fxc::ChanMem mem[kMaxTracks];
    float lanePan[kMaxTracks] {};         // Song::trackerFx: where the last pan command put a track (by its first note column)
    bool ledOn[kMaxTracks] {};                       // E0x: the lane's 3.3 kHz low-pass
    double ledZ[kMaxTracks][2][2] {};
    float gvol = 1.0f, gvRowFrom = 1.0f, gvRowTo = 1.0f;   // G / H: global volume now, and its ramp over the row that is sounding
    int repeatLeft = 0;                              // EEx: how many more times the row plays
    bool skipTrigger = false;                        // the row is a repeat: its notes do not start again
    int jumpOrder = -1, breakRow = -1;               // Bxx / Dxx waiting for the end of the row
    bool loopJump = false; int loopTarget = 0;       // E6x
    int loopRow[kMaxTracks] {}, loopCnt[kMaxTracks] {};
    std::vector<juce::uint64> visited;               // rows played since the start (a jump back to one of them ends the song instead of looping for ever)
    std::vector<int> visitBase, visitRows;
    void resetFx (bool rebuildVisited);
    void scanRow (const Pattern&, int row, bool jumps);
    void rowFx (int track, const Cell&, bool started);
    Voice* trackVoice (int track);
    bool startPorta (int track, int note);
    void applyCmd (Voice&, const NoteCmd&, int tickLen, bool fresh);
    void setVoicePan (Voice&, float pan);
    int fxWaveStep (const Voice&) const;
    void vibStep (Voice&);
    void tremStep (Voice&);
    void portaTick (Voice&);
    void resetLoops() { for (int t = 0; t < kMaxTracks; ++t) loopRow[t] = loopCnt[t] = 0; }
    bool visit (int order, int row);   // marks the row as played, tells whether it was already
    void ledFilter (int lane, float* l, float* r, int n);
    // session mode state (the screen reads it, the audio thread writes it)
    std::array<std::atomic<int>, kMaxTracks> sessPlay, sessQueued, sessRow;
    std::atomic<juce::int64> sessGlobalRow { 0 }, sessEndRow { 0 };
    int sessPass[kMaxTracks] {};
    void sessReset() { for (size_t i = 0; i < (size_t) kMaxTracks; ++i) { sessPlay[i] = -1; sessQueued[i] = -2; sessRow[i] = 0; sessPass[i] = 0; } sessGlobalRow = 0; }
    void triggerSessionRow();
    void advanceSession();
    void triggerTrackRow (int t, const Pattern& p, int pi, int row, bool allowFrozen, bool* faded);
    void triggerRow();
    int patternAt() const;
    bool passesTrigger (const Cell&, int track);
    void advanceRow();
    void advanceSong (const std::vector<int>& ord, int& pos, bool deckA);
    bool quantHit (int q, bool wrapped) const   // is the row that comes now a place where a queued pattern or deck may take over? (q: 0 row, 1 beat, 2 bar, 3 end of the pattern)
    { return q == 0 || (q == 1 && row % juce::jmax (1, song.lpb) == 0) || (q == 2 && song.isBarRow (row)) || (q >= 3 && wrapped); }
    // --- decks
    static constexpr int kDeckPat = 0x7fff0000;   // the number of "the mix that plays" where a pattern number is kept
    bool liveEngine = false;
    std::atomic<float> deckTarget { 0.0f }, deckShown { 0.0f };
    std::atomic<int> deckGlide { 0 }, liveToDeck { -1 };
    std::array<std::atomic<int>, 2> deckCue { { { -1 }, { -1 } } };
    std::atomic<int> pubDeckPos[2] { { 0 }, { 0 } }, pubDeckRow[2] { { 0 }, { 0 } };
    DeckMix deckMix[4];                 // the one that plays (deckCur: nobody writes it while it does, but for an edit under the lock) and the ones the next bar line may need
    int deckCur = -1, deckPosB = 0, deckHome = 0, deckMisses = 0, deckAge = 0;
    float deckX = 0.0f, deckWant = 0.0f;
    bool deckAdv = false, deckLate = false;   // deckAdv: the next row still has to be worked out; deckLate: a mix was not ready at the bar line, the next rows look again
    const Pattern& patRef (int pi) const { return pi == kDeckPat ? deckMix[deckCur < 0 ? 0 : deckCur].pat : song.patterns[(size_t) pi]; }
    bool mixing() const { return deckX > 0.0f && deckX < 1.0f; }
    float deckNext (float x) const;     // where the fader stands after the next bar line
    int deckNextPos (int deck) const;   // where a deck stands after the pattern that plays
    int deckPattern (int deck, int pos) const
    {
        const auto& o = deck == 0 ? song.order : song.orderB;
        return o.empty() ? 0 : juce::jlimit (0, (int) song.patterns.size() - 1, o[(size_t) (pos % (int) o.size())]);
    }
    void advanceDecks();
    void deckChanged (int oldPat);
    void chaseDecks (bool resync);
    void deckReset();
    void startVoice (int track, int inst, int note, float vol, char fx, int fxVal, bool preview = false)
    { startVoiceEx (track, inst, note, vol, fx, fxVal, preview, 0, 0, false); }
    // delaySamples: start that much later; cutSamples > 0: let go of the note that long after it starts; keep: do not release what the track plays now
    void startVoiceEx (int track, int inst, int note, float vol, char fx, int fxVal, bool preview, int delaySamples, int cutSamples, bool keep);
    // Note effects (NoteFx.h): the note that a column is holding and how long ago it started. Every row fires the events that fall inside it.
    struct NfxHold { bool on = false; int note = 0, inst = -1, fxVal = 0; float vol = 1.0f; char fx = 0; double age = 0.0; unsigned seed = 0; };
    NfxHold nfxHold[kMaxTracks];
    juce::int64 voicesStarted = 0;
    std::vector<NfxEvent> nfxScratch;
    unsigned nfxCounter = 1;
    void nfxRun (int track, const NoteFx& nf, NfxHold& h);
    void releaseTrack (int track, bool fast);
    void beginRelease (Voice&, bool fast);
    void renderVoice (Voice&, float* l, float* r, int n);       // adds one voice to l / r (oversampled when its instrument asks for it)
    void renderVoicePart (Voice&, float* l, float* r, int n);   // (renderVoice without the settings the matrix moves by their key, 0.3.258)
    void renderVoiceRaw (Voice&, float* l, float* r, int n);    // ... at the rate it is rendered at (sr * osNow)
    static constexpr int kOsBlock = 1024;
    int osNow = 1;                                              // the oversampling of the voice that is rendering (1 everywhere else)
    float osBuf[2][kOsBlock * 4] {};
    void renderAnalog (Voice&, const Instrument&, float* l, float* r, int n);   // engine 4 (AnalogEngine.inc)
    void renderDrum (Voice&, const Instrument&, float* l, float* r, int n);     // engine 8, the drum synth (DrumEngine.inc)
    bool drumRings (const Voice&) const;   // a hit of the drum synth that a note off or a new note on its track does not stop
    int auditionPad = -1;                  // (previewPad: the pad the next preview voice plays)
    // The instrument whose settings a voice plays: its own, or (a Layers voice) the remembered sound of the engine tab of its layer.
    const Instrument& soundOf (const Voice& v) const;
    template <class F> void forGroup (Voice& v, F&& f)   // v and the other voices of its Layers note
    {
        f (v);
        if (v.lyIdx >= 0) for (auto& x : voices) if (&x != &v && x.active && x.fol && x.grp == v.grp) f (x);
    }
    std::vector<float> lyTmp[2];   // a Layers voice renders here first (its level, balance and effect send are applied when it is added to the lane)
    std::vector<float> vaDly;   // the chorus delay line of every voice (kDlyLen samples each), allocated once
    void renderChunk (float* outL, float* outR, int n, double rowFrac);
    void onTick (Voice&);
    void computeEffective (double rowFrac);
    void applyMods();
    void renderSidechains (int n);
    void applyPluginParam (int track, int param, float norm);
    void preparePlugin (juce::AudioPluginInstance&, bool side, bool multi);
    void startPluginNote (int track, int inst, int note, float vol);
    void releasePreviewPlugins (int track, int note, bool anyNote);
    void previewOffLocked (int track, int note);
    void startPluginPreview (int track, int inst, int note, float vol);
    // extraFrom: where the extra outputs go (-1: they are off, -2: into the main output, else the track whose followers get them)
    void runPlugin (juce::AudioPluginInstance&, float* l, float* r, int n, juce::MidiBuffer& midi, bool effect, const float* sideL = nullptr, const float* sideR = nullptr, int extraFrom = -1);
    bool wantsOuts (int inst) const;
    void prepareAllPlugins();

    // ext.Hardware
    HardwareMidi* hw = nullptr;
    struct HwHeld { int track = -1, inst = -1, note = 0, sent = 0, chan = 1, press = 0, pressOut = 0; double pressAt = 0.0; };   // sent: the MIDI note (transposed); press: its aftertouch
    HwHeld hwNote[kMaxTracks];
    std::array<HwHeld, 32> hwPrev;
    struct HwInstState { int track = -1; int sentKey[16]; int lastVel = 100, lastKey = 60; double noteWall = -1.0e9; HwInstState() { for (auto& k : sentKey) k = -1; } };
    struct HwRouteState { double phase = 0.0; float cur = -1.0f, sh = 0.5f; int last = -1; juce::int64 lastSample = -1000000000; };
    struct HwState { HwInstState st[kMaxInstruments]; HwRouteState rs[kMaxInstruments][kMaxHwRoutes]; std::atomic<float> shown[kMaxInstruments][kMaxHwRoutes] {}; };
    std::unique_ptr<HwState> hws = std::make_unique<HwState>();   // (on the heap: an Engine can live on the stack of an offline render)
    std::vector<float> hwIn[2];                    // this block of audio input
    bool hwInValid = false;
    int hwInOff = 0;                               // where the chunk being rendered starts inside the block
    std::atomic<float> inLevel { 0.0f };
    juce::int64 hwSamples = 0, hwNextTick = 0;
    double hwBlockWall = 0.0, hwChunkWall = 0.0;
    bool hwInBlock = false, hwWallInit = false;
    double hwWall (const Instrument&) const;
    void startHardwareNote (int track, int inst, int note, float vol, char fx, int fxVal, bool preview);
    void hwRelease (const HwHeld&);
    void hwRoutes (int n);
    void hwClockTicks (int n);
    void hwTransport (int status);
    void hwReset();

    Song& song;
    double sr = 44100.0;
    std::atomic<bool> playing { false };
    std::atomic<int> pubOrder { 0 }, pubRow { 0 };
    std::atomic<unsigned> posSeq { 0 };
    std::atomic<bool> posEnding { false };
    std::atomic<int> posOrder { 0 }, posRow { 0 };
    std::atomic<double> pubFrac { 0.0 }, pubBlockMs { 0.0 }, pubRowMs { 500.0 };
    std::atomic<juce::int64> playedSamples { 0 };
    std::atomic<bool> counting { false }; int countOrder = 0, countRow = 0, countLeft = 0, countPer = 4; double countTo = 0.0, countLen = 0.0;
    std::array<juce::int64, 256> roundAt {}; std::atomic<int> roundN { 0 }; juce::int64 roundSeen = 0;
    std::atomic<float> levels[kMaxTracks][2] {};
    // 0.3.221: the time each track took in this block (audio thread; high-resolution ticks), then the shares the UI reads
    struct CpuScope
    {
        explicit CpuScope (double& a) : acc (a), t0 (juce::Time::getHighResolutionTicks()) {}
        ~CpuScope() { acc += (double) (juce::Time::getHighResolutionTicks() - t0); }
        double& acc; juce::int64 t0;
    };
    double cpuAcc[kMaxTracks + 1] {};
    std::atomic<float> cpuShare[kMaxTracks + 1] {};
    std::atomic<float> cpuBlock { 0.0f }, cpuPeak { 0.0f };
    std::atomic<int> dropCount { 0 };
    std::atomic<juce::uint32> dropWhen[kDropLog] {};
    std::atomic<int> dropWhere[kDropLog] {};
    std::atomic<float> routedLv[kMaxTracks][2] {};
    static void meterTo (std::atomic<float>& m, float peak) { m = juce::jmax (peak, m.load() * 0.9f); }   // a new peak, or the old one falling
    std::vector<float> rtSum[kMaxTracks][2];   // the sound of a routed track on its own, only to measure it (the sound itself goes straight into its channel)
    std::atomic<float> masterLevel[2] {};

    int orderPos = 0, row = 0;
    double samplesToRow = 0.0;
    double ppqPos = 0.0;          // transport position told to hosted plug-ins (quarter notes)
    juce::int64 transportSamples = 0;
    int lastInst[kMaxTracks] {};
    double glideStep[kMaxTracks] {};      // pitch of the last synth note of every track (glide starts there)
    juce::int64 passCount = 0;            // patterns played since play() (for conditional triggers)
    bool lastFired[kMaxTracks] {};        // did the previous conditional note of the track play
    unsigned trigRng = 0x9e3779b9u;
    juce::uint64 nextVoiceId = 1;
    float laneNoteHz (int lane) const;
    std::array<Voice, 192> voices;   // (a note of a Layers instrument takes one voice per layer)
    std::vector<float> trk[kMaxTracks][2];
    // Plug-in delay compensation (0.3.148): a hosted plug-in that reports a latency (a lookahead limiter, a linear-phase EQ) delays its track; every other track is delayed by
    // the difference, so everything stays together. pdcLat = the latency of the lane (instrument plug-in + effect plug-ins that are on), pdcMax = the longest of all: the whole
    // song is that much later at the output (an export drops that lead, see pdcLatency()).
    std::vector<float> pdcBuf[kMaxTracks][2];
    int pdcPos[kMaxTracks] {}, pdcHold[kMaxTracks] {}, pdcSize[kMaxTracks] {};
    std::atomic<int> pdcLatT[kMaxTracks] {};
    std::atomic<int> pdcMaxLat { 0 };
    // 0.3.264
    struct LineDelay { std::vector<float> buf[2]; int size = 0, pos = 0; void run (float* l, float* r, int n, int wait); };
    LineDelay mixDelay, rackDelay[kMaxRacks];
    hq::TruePeakLimiter outLim; bool limOn = false;
    hq::Shaper outSh[2];
    std::vector<float> sideBuf[kMaxTracks][2];   // what the side chains listen to: the tracks before their effects
    int extraLat[kMaxTracks] {};                 // the latency of the plug-in whose extra output plays into a lane
    struct ClipVoice { AudioClip clip; bool on = false; int lane = 0; double at = 0.0; float fade = 1.0f, in = 1.0f; int pat = -1;
        float cross = 0.0f; bool straight = false; ClipStretch st; };   // cross: above 0 it fades out under the next clip, this much per sample; straight: a crossfade of a sound with itself
    void resyncClips();           // (0.3.266) the clips were edited while the song plays: what sounds follows
    struct NoteFrom { int pat = -1, row = 0, note = 0; };   // (0.3.266) the cell that started the note of a track: when it is wiped the note is let go
    NoteFrom noteFrom[kMaxTracks];
    void wipedNote (int t);
    std::array<ClipVoice, 64> clipVoice;
    bool clipChase = false;
    std::atomic<bool> clipsDirty { false };
    void startClip (const AudioClip&, double at, int pat);
    void endClip (ClipVoice& c) const { if (! c.on) return; if (c.cross > 0.0f) c.cross = juce::jmax (c.cross, (float) (1.0 / (0.006 * sr))); else if (c.fade >= 1.0f) c.fade = 0.9999f; }   // a short fade out
    void chaseClips (bool resync = false);
    template <class Fader, class Meter> void renderClips (int n, Fader& routeFader, Meter& sendMeter);
    bool hasInput[kMaxTracks] {};                // lanes something was rendered into in this chunk
    // The effects inside the synth (0.3.126): the voices of an instrument that has effects go into a bus of their track, the chain of the instrument that played
    // last on the track runs over the bus, and the result joins the lane. Made when a track first needs it; it ends again once it has rung out.
    struct SynFx
    {
        EffectProcessor proc[Instrument::kSynFx];
        std::vector<float> bus[2];
        bool in = false;                    // voices went into the bus in this chunk
        std::atomic<bool> on { false };     // the chain is running
        std::atomic<int> inst { -1 };       // the instrument whose chain it is
        int quiet = 0;                      // the samples of silence since the last input
        juce::uint64 newest = 0;            // the id of the newest voice that went in
    };
    static constexpr int kSynFxMaster = kMaxTracks;   // (the extra bus: the instruments whose Track box says Master)
    static constexpr int kSynFxRouted = kMaxTracks + 1;   // (and from here one for every track that plays through another channel: its fader sits behind its chain)
    std::unique_ptr<SynFx> synFx[2 * kMaxTracks + 1];   // (made on the audio thread when first needed, then kept: the panels read them)
    std::atomic<SynFx*> synFxShown[2 * kMaxTracks + 1] {};
    SynFx& synFxFor (int t);
    const EffectProcessor* synFxRunning (int inst, int slot) const
    {
        if (slot < 0 || slot >= Instrument::kSynFx) return nullptr;
        for (const auto& shown : synFxShown)
            if (const SynFx* sf = shown.load (std::memory_order_acquire))
                if (sf->on.load (std::memory_order_relaxed) && sf->inst.load (std::memory_order_relaxed) == inst) return &sf->proc[slot];
        return nullptr;
    }
    float scopeBuf[kMaxTracks][kScopeLen] {};
    std::atomic<unsigned> scopeWrite[kMaxTracks] {};
    float masterScopeL[kScopeLen] {}, masterScopeR[kScopeLen] {};
    std::atomic<unsigned> masterScopeWrite { 0 };
    EffectProcessor fxProc[kMaxTracks][kNumFxSlots];
    EffectProcessor masterProc[kNumFxSlots];
    EffectProcessor rackProc[kMaxRacks][kNumFxSlots];
    std::vector<float> rk[kMaxRacks][2]; // FX rack input buses
    int curPat = -1, curRow = 0, curOrder = 0;
    std::atomic<bool> frozenUse[kMaxTracks] {};
    bool frzOn[kMaxTracks] {};
    struct FzVoice { bool on = false, fading = false; double pos = 0.0, end = 0.0, step = 1.0; float gain = 1.0f; juce::uint64 id = 0; };
    static constexpr int kFzVoices = 6;
    FzVoice fzv[kMaxTracks][kFzVoices];
    std::vector<float> frz[kMaxTracks][2];   // this chunk's frozen audio of a track
    bool frozenActive (int leader) const;
    void frozenTrigger (int leader, int pat, int row, int col, int note, int inst, bool& faded);
    void renderFrozen (int n);
    float effMpe[kMaxTracks][3] {};      // recorded MPE expression of the sounding pattern per track: bend (st), pressure, slide (-1..1)
    std::atomic<float> liveWheel { 0.0f };
    float effWheel[kMaxTracks] {}; bool wheelOn = false;   // the Mod wheel lanes of now (by the first lane of the track)
    int wheelSent[kMaxTracks] {};                         // what the plug-in / hardware of the track got last (CC 1)
    std::vector<std::array<int, 3>> pedalsDown;           // plug-ins (instrument, channel, controller) that were told a pedal is down: they hear it when it comes up
    void sendWheels();
    // The recorded pressure of a song that says so (Song::pressOut), for the plug-ins and the hardware: what every note column was told last
    struct PressTold { int inst = -1, note = 0, chan = 1, val = 0, out = 0; };
    PressTold pressTold[kMaxTracks]; bool pressSent = false;
    void sendPressures();
    void sendPressure (int inst, int chan, int note, int val, int out);
    template <typename Held> void pressLive (Held& notes, typename Held::value_type& n, int val, int out, int key);
    unsigned char effMpeOn[kMaxTracks] {};   // which of them have a lane (bit 0 bend, 1 pressure, 2 slide)
    float effVol[kMaxTracks] {}, effPan[kMaxTracks] {}, lastGL[kMaxTracks] {}, lastGR[kMaxTracks] {};
    float lastRouteGain[kMaxTracks] {};   // the fader of a routed track at the end of the last chunk (it is ramped like the others); -1 = none yet
    float effFx[kMaxTracks][kNumFxSlots][kMaxFxParams] {};
    std::vector<float> modEnv; // follower state per modulation route
    std::vector<float> modDet; // sidechain detector (peak hold) per route
    std::vector<char> modArm;  // pump trigger re-armed
    std::vector<float> duckBuf[kMaxTracks + 1]; // per-sample sidechain gain ratio of a destination (index numTracks = master)
    bool duckActive[kMaxTracks + 1] {};
    double modDt = 0.0;        // seconds in the chunk being rendered
    float effMasterVol = 1.0f, effMFx[kNumFxSlots][kMaxFxParams] {};
    std::vector<float> mixL, mixR;

    // plug-in hosting
    struct PluginNote { int inst = -1, note = 0, chan = 1; };
    int maxBlock = 2048;
    std::unique_ptr<juce::AudioPluginInstance> instPlugin[kMaxInstruments];
    std::unique_ptr<juce::AudioPluginInstance> fxPlugin[kMaxTracks][kNumFxSlots];
    std::unique_ptr<juce::AudioPluginInstance> masterPlugin[kNumFxSlots];
    std::unique_ptr<juce::AudioPluginInstance> rackPlugin[kMaxRacks][kNumFxSlots];
    std::unique_ptr<juce::AudioPluginInstance>* plugSlot (int track, int slot) const; // track: >= 0 track, -1 master, rackAddr (r) rack
    std::vector<juce::MidiBuffer> instMidi = std::vector<juce::MidiBuffer> (kMaxInstruments);
    int instTrack[kMaxInstruments] {};
    PluginNote pluginNote[kMaxTracks];
    struct PreviewNote { int track = -1, inst = -1, note = 0, chan = 1, press = 0, pressOut = 0; };
    std::array<PreviewNote, 64> previewNotes;
    VoiceQueue<VoiceCmd, 256> voiceIn; VoiceQueue<VoiceMark, 1024> voiceOut;   // the live voice (VoicePlay.inc): the note that sounds now, and where its pitch goes
    int voiceTrack = -1, voiceLast = 0, voiceNote = 0, voiceInst = -1, voiceId = 0, voiceLeft = 0, voiceWheel = 8192, voiceDrum[3] = { -1, -1, -1 };
    float voiceBend = 0.0f, voiceTo = 0.0f, voiceAmp = 1.0f, voiceAmpTo = 1.0f;
    juce::int64 voiceClock = 0;
    void playVoice(); void moveVoice (int n); void bendVoice(); void wheelForVoice(); void endVoice();
    bool mpeSent[kMaxInstruments] {};   // this plug-in was told about the MPE zone
    static constexpr int kPluginChans = 128;   // most channels a plug-in may have (after its extra outputs are switched off)
    juce::AudioBuffer<float> pluginBuf { kPluginChans, 2048 };
};

// Cuts a recorded lane into one slice per note start. Notes that start together (a chord) share one slice; a note that was already
// recorded (the same pattern cell on a later pass through the song) adds no audio. The slices are stored back to back, so playing them
// one after the other in song order gives the recorded audio again.
struct FreezeSlices
{
    juce::AudioBuffer<float> sample;
    std::vector<int> slices;
    std::vector<Instrument::FreezeNote> map;
};
inline FreezeSlices buildFreezeSlices (const std::vector<float>& L, const std::vector<float>& R, const std::vector<Engine::FrozenTrig>& trig)
{
    FreezeSlices out;
    const juce::int64 len = (juce::int64) juce::jmin (L.size(), R.size());
    std::vector<float> oL, oR;
    auto has = [&out] (const Engine::FrozenTrig& t)
    {
        for (const auto& m : out.map) if (m.pat == t.pat && m.row == t.row && m.col == t.col && m.note == t.note && m.inst == t.inst) return true;
        return false;
    };
    for (size_t i = 0; i < trig.size();)
    {
        size_t j = i;
        while (j < trig.size() && trig[j].frame == trig[i].frame) ++j;
        const juce::int64 a = juce::jlimit<juce::int64> (0, len, trig[i].frame);
        const juce::int64 b = j < trig.size() ? juce::jlimit<juce::int64> (a, len, trig[j].frame) : len;
        bool anyNew = false;
        for (size_t k = i; k < j; ++k) anyNew = anyNew || ! has (trig[k]);
        if (anyNew && b > a)
        {
            const int idx = (int) out.slices.size();
            out.slices.push_back ((int) oL.size());
            oL.insert (oL.end(), L.begin() + (std::ptrdiff_t) a, L.begin() + (std::ptrdiff_t) b);
            oR.insert (oR.end(), R.begin() + (std::ptrdiff_t) a, R.begin() + (std::ptrdiff_t) b);
            for (size_t k = i; k < j; ++k)
                if (! has (trig[k])) out.map.push_back ({ trig[k].pat, trig[k].row, trig[k].col, trig[k].note, trig[k].inst, idx });
        }
        i = j;
    }
    out.sample.setSize (2, (int) oL.size());
    if (! oL.empty()) { out.sample.copyFrom (0, 0, oL.data(), (int) oL.size()); out.sample.copyFrom (1, 0, oR.data(), (int) oR.size()); }
    return out;
}
} // namespace tk
