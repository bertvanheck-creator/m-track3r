#pragma once
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <juce_graphics/juce_graphics.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <mutex>
#include <vector>
#include <array>
#include <bitset>
#include <string>
#include <cmath>
#include <memory>
#include "NoteFx.h"
#include "ModSys.h"
#include "VisualSettings.h"
#include "VisualRig.h"
#include "DrumPad.h"

namespace tk
{
constexpr int kMaxTracks = 128;
constexpr int kNone = -1;
constexpr int kNoteOff = -2;

// One tracker cell. fx is an ASCII command letter (0 = none), value is always 2 hex digits:
//   P xx  pan (00 left, 80 centre, FF right)
//   C xx  cut the note after xx/256 of a row
//   D xx  delay the note by xx ticks (see Song::ticks)
//   R xx  retrigger the note every xx ticks
//   O xx  sample offset (xx * 256 frames)
//   A xy  arpeggio: note, +x, +y semitones, one step per tick
//   U xx  slide pitch up xx/16 semitones per tick
//   J xx  slide pitch down xx/16 semitones per tick
// The tuning of the song (0.3.78): how a note NUMBER becomes a pitch. Standard = 12 equal steps to the octave (every note is a semitone). A microtonal
// tuning has another number of steps to the period (24 = quarter tones, 19, 31 ...), or a list of steps in cents (just intonation, maqam, slendro, a Scala
// .scl file), and may have a period other than the octave (Bohlen-Pierce). The note number is a STEP of that tuning; note `ref` (60) is always middle C.
struct Tuning
{
    static constexpr int kMaxSteps = 72;
    int steps = 12;            // steps to one period
    double period = 1200.0;    // cents of one period
    bool custom = false;       // true: list[] holds the cents of every step above the start of the period (list[0] = 0); false: equal steps
    double list[kMaxSteps] = {};
    int ref = 60;
    std::string label = "12 equal steps (standard)";

    bool standard() const { return ! custom && steps == 12 && period == 1200.0; }
    int periodOf (int note) const { const int d = note - ref; return d >= 0 ? d / steps : -((-d + steps - 1) / steps); }   // floor division
    int stepOf (int note) const { return note - ref - periodOf (note) * steps; }                                          // 0..steps-1
    double cents (int note) const   // cents above middle C
    {
        const int idx = stepOf (note);
        return (double) periodOf (note) * period + (custom ? list[idx] : (double) idx * period / (double) steps);
    }
    double semis (int note) const { return standard() ? (double) (note - ref) : cents (note) / 100.0; }   // 12-tone semitones above middle C
    // the step nearest to a pitch given in cents above middle C (may lie outside 0..127)
    int nearestStep (double c) const
    {
        const int k0 = (int) std::floor (c / period);
        int best = ref; double bestErr = 1.0e18;
        for (int k = k0 - 1; k <= k0 + 1; ++k)
            for (int i = 0; i < steps; ++i)
            {
                const int n = ref + k * steps + i;
                const double e = std::abs (cents (n) - c);
                if (e < bestErr) { bestErr = e; best = n; }
            }
        return best;
    }
};

struct Cell
{
    int note = kNone;
    int inst = kNone;
    int vol = kNone; // 0..128 (128 = full)
    char fx = 0;
    int fxVal = 0;
    // Conditional triggers (notes only): the chance (0..100 %) that the note plays, and a condition on the loop pass / previous note
    int prob = 100;
    int cond = 0;

    bool isEmpty() const { return note == kNone && inst == kNone && vol == kNone && fx == 0; }
};

// Trigger conditions of a cell (Cell::cond). "n:m" plays on pass n of every m passes through the patterns.
constexpr int kNumConds = 14;
inline const char* condName (int c)
{
    static const char* n[kNumConds] = { "Always", "1:2", "2:2", "1:3", "2:3", "3:3", "1:4", "2:4", "3:4", "4:4",
                                        "First pass only", "Not on the first pass", "If the previous note played", "If the previous note was skipped" };
    return n[c < 0 || c >= kNumConds ? 0 : c];
}

constexpr int kNumFxSlots = 8;
constexpr int kMaxFxParams = 32;   // (12 until 0.3.260: Spectral has 27)
// The number of an effect parameter in automation lanes and modulation routes. The first six of every slot keep the numbers they had when an effect had
// at most six (so old songs stay right); 6 .. 11 follow after all of those (as when an effect had at most twelve), and 12 .. 31 after those again.
constexpr int kFxBaseParams = 6, kFxMidParams = 12;
inline int fxParamId (int slot, int n)
{
    if (n < kFxBaseParams) return 2 + slot * kFxBaseParams + n;
    if (n < kFxMidParams) return 2 + kNumFxSlots * kFxBaseParams + slot * (kFxMidParams - kFxBaseParams) + (n - kFxBaseParams);
    return 2 + kNumFxSlots * kFxMidParams + slot * (kMaxFxParams - kFxMidParams) + (n - kFxMidParams);
}
inline bool isFxParamId (int p) { return p >= 2 && p < 2 + kNumFxSlots * kMaxFxParams; }
inline int fxIdSlot (int p)
{
    const int b = 2 + kNumFxSlots * kFxBaseParams, c = 2 + kNumFxSlots * kFxMidParams;
    return p < b ? (p - 2) / kFxBaseParams : p < c ? (p - b) / (kFxMidParams - kFxBaseParams) : (p - c) / (kMaxFxParams - kFxMidParams);
}
inline int fxIdIndex (int p)
{
    const int b = 2 + kNumFxSlots * kFxBaseParams, c = 2 + kNumFxSlots * kFxMidParams;
    return p < b ? (p - 2) % kFxBaseParams : p < c ? kFxBaseParams + (p - b) % (kFxMidParams - kFxBaseParams) : kFxMidParams + (p - c) % (kMaxFxParams - kFxMidParams);
}
constexpr int kPluginFx = 100;    // EffectSlot::type of a hosted plug-in (built-in effects are 1..kNumEffects-1)
constexpr int kMaxInstruments = 256;

// Automation targets inside hosted plug-ins:
//   param = kPluginParamBase + unit * kPluginParamStride + parameter index
// where unit is the effect slot (lane track >= -1) or the instrument index (lane track == kInstrumentTrack).
constexpr int kPluginParamBase = 1000;
constexpr int kPluginParamStride = 10000;
constexpr int kInstrumentTrack = -2;

// Recorded MPE expression (per track, below the effect parameters and the plug-in range): the lane value is normalised 0..1 and means
// bend = (v - 0.5) * 2 * kMpeLaneBend semitones, pressure = v, slide = (v - 0.5) * 2 (movement away from the note-on position, -1..1).
constexpr int kMpeLaneBend = 900, kMpeLanePressure = 901, kMpeLaneSlide = 902;
constexpr float kMpeLaneBendRange = 48.0f;
// One set of three lanes per note column of the track (a chord recorded in several columns keeps every finger apart): param = 900 + 3 * column + kind.
constexpr int kMpeLaneCols = 8;
inline bool isMpeLane (int param) { return param >= kMpeLaneBend && param < kMpeLaneBend + 3 * kMpeLaneCols; }
inline int mpeLaneParam (int column, int kind) { return kMpeLaneBend + 3 * column + kind; }   // kind 0 bend, 1 pressure, 2 slide
inline int mpeLaneKind (int param) { return (param - kMpeLaneBend) % 3; }
inline int mpeLaneColumn (int param) { return (param - kMpeLaneBend) / 3; }
// 0.3.266: the modulation wheel of a track as a lane (0..1): vibrato in the synths and the samplers (or what the matrix of a synth does with it), CC 1 for plug-ins and hardware
constexpr int kWheelLane = 930;
// What a control of a MIDI controller moves (see MidiLearn.h for track / param)
struct MidiBind { int chan = 1, num = 0; bool note = false; int track = 0, param = 0; };
constexpr int kMaxMidiBinds = 256;
inline int pluginParamId (int unit, int index) { return kPluginParamBase + unit * kPluginParamStride + index; }

// FX racks: shared effect chains that tracks can be assigned to (see Track::send). A rack is addressed like a
// mixer strip by a "track" number <= kRackBase: rackAddr (r) = kRackBase - r (-1 stays the master bus).
constexpr int kMaxRacks = 8;
constexpr int kRackBase = -10;
inline int rackAddr (int rack) { return kRackBase - rack; }
inline bool isRackAddr (int track) { return track <= kRackBase; }
inline int rackIndex (int track) { return kRackBase - track; }

// Where an instrument's audio goes (Instrument::outTrack).
constexpr int kOutAuto = -1;     // the track that plays the note
constexpr int kOutMaster = -2;   // the master bus, past every track strip

// Paths that a song file, an imported module or a co-op peer names (0.3.262). A path on another computer of the network (\\server\share\...)
// is not opened by itself: only looking at such a path makes Windows log in to that computer with the user's account, which hands it a hash
// of the user's password. A network path is only used when it is on the same server as the song file that was opened (a song kept on a NAS
// with its samples next to it keeps working). The server of the file being opened is set with TrustedShare while it is read.
inline bool isNetworkPath (const juce::String& p)
{
    const auto t = p.trim();
    return t.startsWith ("\\\\") || t.startsWith ("//");
}
inline juce::String networkServer (const juce::String& p)   // "\\server\" (lower case) of a network path, "" for any other
{
    if (! isNetworkPath (p)) return {};
    const auto host = p.trim().replaceCharacter ('/', '\\').substring (2).upToFirstOccurrenceOf ("\\", false, false).toLowerCase();
    if (host.isEmpty() || host == "." || host == "?") return {};   // (\\.\ and \\?\ device paths are no server)
    return "\\\\" + host + "\\";
}
inline juce::String& trustedNetworkServer() { thread_local juce::String s; return s; }   // (per thread: a song read elsewhere trusts nothing)
struct TrustedShare
{
    explicit TrustedShare (const juce::File& opened) : old (trustedNetworkServer()) { trustedNetworkServer() = networkServer (opened.getFullPathName()); }
    ~TrustedShare() { trustedNetworkServer() = old; }
    juce::String old;
};
inline bool pathMayBeOpened (const juce::String& p)
{
    if (! isNetworkPath (p)) return true;
    const auto& t = trustedNetworkServer();
    return t.isNotEmpty() && networkServer (p) == t;
}

// A hosted VST3 plug-in: its PluginDescription (as XML), display name and last saved state.
struct PluginRef
{
    juce::String desc, name;
    juce::MemoryBlock state;
    // Co-op: the plug-in was named by another player. desc then holds only its identity (no file path), so it can never be loaded
    // from here; it is matched against the plug-ins installed on this machine (see MainComponent::resolveLocalPlugin).
    bool remote = false;
    bool stateDirty = false;   // a peer sent a newer state: apply it to the loaded plug-in
    bool isSet() const { return desc.isNotEmpty(); }
    bool canLoad() const { return desc.isNotEmpty() && ! remote; }
};

// Format ("VST3" / "VST2" / "CLAP") and file of a hosted plug-in, read from its saved description.
inline juce::String pluginFormatName (const PluginRef& r)
{
    const auto f = r.desc.fromFirstOccurrenceOf ("format=\"", false, false).upToFirstOccurrenceOf ("\"", false, false);
    return f == "VST" ? juce::String ("VST2") : f;
}
inline juce::String pluginFilePath (const PluginRef& r)
{
    return r.desc.fromFirstOccurrenceOf ("file=\"", false, false).upToFirstOccurrenceOf ("\"", false, false);
}
inline juce::String pluginDescAttr (const PluginRef& r, const char* attr)
{
    return r.desc.fromFirstOccurrenceOf (juce::String (" ") + attr + "=\"", false, false).upToFirstOccurrenceOf ("\"", false, false);
}

// What makes a plug-in "the same" on two machines: format, unique id and name/maker (never the file path).
inline juce::String pluginIdent (const PluginRef& r)
{
    return pluginFormatName (r) + "|" + pluginDescAttr (r, "uid") + "|" + r.name.toLowerCase() + "|" + pluginDescAttr (r, "manufacturer").toLowerCase();
}

// The identity-only description that is sent to the other players (no file path, no machine specific data).
inline juce::String pluginSyncDesc (const PluginRef& r)
{
    juce::XmlElement e ("PLUGIN");
    e.setAttribute ("name", r.name);
    e.setAttribute ("format", pluginDescAttr (r, "format"));
    e.setAttribute ("uid", pluginDescAttr (r, "uid"));
    e.setAttribute ("manufacturer", pluginDescAttr (r, "manufacturer"));
    e.setAttribute ("version", pluginDescAttr (r, "version"));
    return e.toString (juce::XmlElement::TextFormat().singleLine().withoutHeader());
}

// One insert effect. Parameter values are real units (Hz, ms, ...), see Effects.h for the definitions.
// An impulse response the user loaded for a Convolver (0.3.264). It travels inside the song; no path is kept, so a song never opens a file for it.
struct ImpulseFile
{
    juce::String name;
    double rate = 44100.0;
    juce::AudioBuffer<float> audio;
    juce::int64 id = 1;                  // what the sound is (never 0)
    juce::String flac;                   // the sound as the song file keeps it
    static std::shared_ptr<const ImpulseFile> make (const juce::String& name, juce::AudioBuffer<float> audio, double rate);   // null when there is nothing in it
    static std::shared_ptr<const ImpulseFile> fromVar (const juce::var&);
    static std::shared_ptr<const ImpulseFile> readVar (const juce::var&);
    juce::var toVar() const;
};
using ImpulseRef = std::shared_ptr<const ImpulseFile>;

struct EffectSlot
{
    int type = 0; // 0 = empty, kPluginFx = hosted plug-in (see plugin)
    bool bypass = false;
    float p[kMaxFxParams] {};
    PluginRef plugin;
    ImpulseRef impulse;       // Convolver: the user's own impulse response
    int side = -1;            // the side chain (0.3.264): the track a Compress, a Gate or a plug-in with a side-chain input listens to (-1: none)
};

// Automation: a breakpoint envelope over the rows of one pattern for one mixer/effect parameter.
// track -1 = master. param 0 = volume, 1 = pan (tracks only), fxParamId (slot, n) = effect parameter n.
// Point values are normalised 0..1 across the parameter's range.
// curve bends the segment towards the next point: 0 = straight, > 0 = slow start, < 0 = fast start
struct AutoPoint { float row = 0.0f; float value = 0.0f; float curve = 0.0f; };
inline float autoCurveShape (float t, float c) { return c == 0.0f ? t : std::pow (t, std::pow (4.0f, c)); }
// The curve that makes a segment pass through frac (0..1 of the way from the first to the second value) at position t (0..1)
inline float autoCurveFromDrag (float t, float frac)
{
    t = juce::jlimit (0.03f, 0.97f, t);
    frac = juce::jlimit (0.02f, 0.98f, frac);
    return juce::jlimit (-1.0f, 1.0f, std::log (std::log (frac) / std::log (t)) / std::log (4.0f));
}
struct AutoLane
{
    int track = 0;
    int param = 0;
    std::vector<AutoPoint> points; // kept sorted by row
};

// Modulation matrix (see ModMatrix.h): a source moves a mixer / effect parameter. srcKind 0 = the level of track src, 1..4 = LFO 1..4.
// dstTrack -1 = master; param as in AutoLane (0 volume, 1 pan, fxParamId (slot, n) effect parameter). amount is in the
// parameter's normalised range (-1..1), release is how long a track level source takes to fall back (seconds).
constexpr int kNumLfos = 4;
struct ModRoute
{
    int srcKind = 0, src = 0, dstTrack = 0, param = 0;
    float amount = -0.7f, release = 0.15f;
    bool enabled = true;
    // Sidechain detector (volume routes from a track level): attack / release are the times to reach / fall 90 %.
    // mode 1 = "pump": every hit of the source fires a fixed-shape envelope (independent of how long the source rings out), 0 = follow the level.
    float attack = 0.002f;
    int mode = 1;
    float threshold = 0.06f; // pump trigger level (raw source signal, 0..1)
};
struct ModLfo { int shape = 0; float beats = 4.0f; }; // shape: sine, triangle, ramp down, square, random (sample & hold)

struct Rack
{
    juce::String name;
    bool group = false;   // false: tracks send a copy (aux); true: assigned tracks go only through the rack (group bus)
    bool mute = false;
    float level = 1.0f;   // return level
    EffectSlot fx[kNumFxSlots];
};

// Chord track: one mark per chord change in a pattern (see Chords.h). type indexes chordTypes(); bass < 0 = the root.
struct ChordMark { int row = 0; int root = 0; int type = 0; int bass = -1; };

// A piece of recorded or loaded sound on a track (0.3.264). It belongs to a pattern, as notes do: it starts on a row of it and plays on at its own speed, also
// past the end of the pattern. The sound is shared by every copy of the clip and kept once in the song file.
struct ClipAudio
{
    juce::String name;
    double rate = 44100.0;
    juce::AudioBuffer<float> audio;
    juce::int64 id = 1;                  // what the sound is (never 0)
    juce::String flac;                   // the sound as the song file keeps it (made when it is first saved)
    std::vector<float> peaks;            // the loudest sample of every 256 frames, for the pictures
    static std::shared_ptr<const ClipAudio> make (const juce::String& name, juce::AudioBuffer<float> audio, double rate);   // null when there is nothing in it
    double seconds() const { return rate > 0.0 ? audio.getNumSamples() / rate : 0.0; }
    // (0.3.266) where the hits are (frames), for a clip that follows the tempo; mode as AudioClip::mode. Looked up once, when it is first asked for: the message thread
    // asks when a clip starts to follow and when a song is loaded, so the audio thread finds it ready.
    const std::vector<int>& hits (int mode) const;
private:
    mutable std::once_flag hitOnce[3]; mutable std::vector<int> hitList[3];
};
struct ClipTake { std::shared_ptr<const ClipAudio> src; double lead = 0.0; };   // (0.3.266) one of the recordings of a place; lead: the second of the sound where that place begins
struct AudioClip
{
    int track = 0, row = 0;              // the track (its leader) and the row it starts on
    double from = 0.0, length = 0.0;     // the part of the sound that plays (seconds)
    float gain = 1.0f, fadeIn = 0.003f, fadeOut = 0.01f;   // fades in seconds
    bool mute = false;
    // (0.3.266) The tempo of the sound: above 0 the clip follows the tempo of the song (it keeps its length in rows; from, length and the fades stay seconds of the
    // sound itself). 0: it runs at its own speed. mode as Instrument::syncMode: 0 stretched, 1 faster / slower (the pitch moves with it), 2 stretched tonal, 3 drums.
    float bpm = 0.0f; int mode = 0;
    bool cross = false;                  // its fade in is a crossfade with the clip that plays before it on the track
    std::shared_ptr<const ClipAudio> src;
    std::shared_ptr<const std::vector<ClipTake>> takes; int take = 0;   // the recordings to choose from (null: only this one); take: the one that plays (its sound is src)
    int numTakes() const { return takes == nullptr ? 1 : (int) takes->size(); }
    // Another take in the same place. secPerRow: how much of the sound goes into a row (a take that begins too late starts the clip some rows later).
    bool useTake (int i, double secPerRow)
    {
        if (takes == nullptr || i < 0 || i >= (int) takes->size() || take < 0 || take >= (int) takes->size() || (*takes)[(size_t) i].src == nullptr) return false;
        const auto& t = (*takes)[(size_t) i];
        const double off = from - (*takes)[(size_t) take].lead, had = src == nullptr ? length : src->seconds() - from, left = t.src->seconds();
        double at = t.lead + off, n = length;
        int later = 0; while (at < 0.0 && secPerRow > 0.0) { at += secPerRow; n -= secPerRow; ++later; }
        if (at >= left - 0.01 || n < 0.01) return false;
        if (length >= had - 0.001) n = left - at;   // (it ran to the end of its sound: so does this one)
        row += later; from = at; length = n; src = t.src; take = i;
        return true;
    }
    template <class Fn> void eachSound (Fn fn) const { if (src != nullptr) fn (src); if (takes != nullptr) for (const auto& t : *takes) if (t.src != nullptr && t.src != src) fn (t.src); }
    bool same (const AudioClip& o) const
    {
        if (bpm != o.bpm || mode != o.mode || cross != o.cross || take != o.take || numTakes() != o.numTakes()) return false;
        if (takes != o.takes && takes != nullptr && o.takes != nullptr) for (size_t i = 0; i < takes->size(); ++i) if ((*takes)[i].lead != (*o.takes)[i].lead || ((*takes)[i].src == nullptr ? 0 : (*takes)[i].src->id) != ((*o.takes)[i].src == nullptr ? 0 : (*o.takes)[i].src->id)) return false;
        return track == o.track && row == o.row && from == o.from && length == o.length && gain == o.gain && fadeIn == o.fadeIn && fadeOut == o.fadeOut && mute == o.mute
            && (src == nullptr ? 0 : src->id) == (o.src == nullptr ? 0 : o.src->id);
    }
};

inline juce::uint64 clipHash (const AudioClip& k)
{
    juce::uint64 h = 0xA0D10C11Full;
    auto mix = [&h] (juce::uint64 v) { h = (h ^ v) * 1099511628211ull; h ^= h >> 31; };
    mix ((juce::uint64) (k.track * 1024 + k.row)); mix (k.src == nullptr ? 0 : (juce::uint64) k.src->id);
    for (double v : { k.from, k.length, (double) k.gain, (double) k.fadeIn, (double) k.fadeOut }) mix ((juce::uint64) (juce::int64) std::llround (v * 1.0e6));
    mix (k.mute ? 2 : 1);
    if (k.bpm > 0.0f) mix (0xB0000000ull + (juce::uint64) std::llround (k.bpm * 1000.0) * 4 + (juce::uint64) k.mode);
    if (k.cross) mix (0xC0055);
    if (k.takes != nullptr) { mix (0x7A4E00ull + (juce::uint64) k.take); for (const auto& t : *k.takes) { mix (t.src == nullptr ? 0 : (juce::uint64) t.src->id); mix ((juce::uint64) (juce::int64) std::llround (t.lead * 1.0e6)); } }
    return h;
}

struct Pattern
{
    int numRows = 64;
    juce::String name;
    juce::String section;     // the song part this pattern belongs to ("Verse"); slots in a row with the same section form one band in the lane view
    int sectionColour = -1;   // palette index of the section band (-1: from the name)
    int colour = -1;          // palette index of the clips of this pattern in the lane and session views (-1: from the pattern number)
    std::bitset<kMaxTracks> off;   // deactivated clips: the track (leader) is silent in this pattern, wherever the pattern is played from
    std::vector<Cell> cells;
    std::vector<AutoLane> lanes;
    std::vector<ChordMark> chords; // sorted by row
    std::vector<AudioClip> clips;  // the sounds that start in this pattern

    explicit Pattern (int rows = 64) { resize (rows); }
    void resize (int rows)
    {
        numRows = rows;
        cells.resize ((size_t) rows * kMaxTracks);
    }
    Cell& at (int row, int track) { return cells[(size_t) row * kMaxTracks + (size_t) track]; }
    const Cell& at (int row, int track) const { return cells[(size_t) row * kMaxTracks + (size_t) track]; }
};

// One automation point of a recorded lane (MPE expression). A lane is only created when the value leaves its neutral value; an existing lane
// keeps following. Points closer than 1/8 row replace each other, tiny changes are skipped, and whatever lies just ahead is overwritten.
inline void putLanePoint (Pattern& p, int track, int param, float row, float value, float neutral)
{
    AutoLane* lane = nullptr;
    for (auto& l : p.lanes) if (l.track == track && l.param == param) { lane = &l; break; }
    if (lane == nullptr)
    {
        if (std::abs (value - neutral) < 0.002f) return;
        p.lanes.push_back ({ track, param, {} });
        lane = &p.lanes.back();
        AutoPoint a {}; a.row = 0.0f; a.value = neutral;           // before the first recorded movement the lane stays neutral
        lane->points.push_back (a);
        if (row > 0.1f) { a.row = row - 0.05f; lane->points.push_back (a); }
    }
    auto& pts = lane->points;
    row = juce::jlimit (0.0f, (float) p.numRows, row);
    for (size_t i = 0; i < pts.size();)
        if (pts[i].row >= row && pts[i].row < row + 0.5f) pts.erase (pts.begin() + (long) i); else ++i;
    size_t at = 0;
    while (at < pts.size() && pts[at].row < row) ++at;
    if (at > 0)
    {
        auto& prev = pts[at - 1];
        const bool same = std::abs (prev.value - value) < 0.002f;
        if (same && at >= 2 && std::abs (pts[at - 2].value - value) < 0.002f) { prev.row = row; return; }   // a steady value: the plateau just grows
        if (! same && at >= 2 && row - prev.row < 0.125f) { prev.value = value; return; }
        if (! same && row - prev.row > 0.25f)                    // a change after a quiet stretch is a step, not a ramp over the whole gap
        {
            AutoPoint hold {}; hold.row = row - 0.02f; hold.value = prev.value;
            pts.insert (pts.begin() + (long) at, hold);
            ++at;
        }
    }
    AutoPoint ap {}; ap.row = row; ap.value = value;
    pts.insert (pts.begin() + (long) at, ap);
}

// A wavetable the user imported: 16 frames of 2048 samples (`src`, kept so the song can save it) and the band-limited copies per
// octave the engine reads (`mip`, built by SynthTables::buildUser).
struct UserWavetable { juce::String name; std::vector<float> src, mip; };

// ext.Hardware controller matrix: one route sends a MIDI controller (or pitch bend / aftertouch) to the instrument's port, its value moving with a source.
// value = centre + depth x (source - 0.5) x 127, kept between lo and hi. kMaxHwRoutes routes per instrument.
constexpr int kMaxHwRoutes = 16;
enum { HwTargetCc = 0, HwTargetBend = 1, HwTargetPressure = 2 };
enum { HwSrcFixed, HwSrcLfo, HwSrcSongLfo, HwSrcTrackLevel, HwSrcTrackVol, HwSrcTrackPan, HwSrcVelocity, HwSrcKey, HwSrcNoteEnv, HwSrcSong, HwSrcPattern, HwNumSrc };
struct HwRoute
{
    bool enabled = true;
    int target = HwTargetCc, cc = 74;       // what is sent; cc = the controller number for HwTargetCc
    int src = HwSrcLfo, srcIdx = 0;         // where the value comes from; srcIdx = the track (track sources) or the song LFO 0..3
    int shape = 0;                          // own LFO: sine, triangle, ramp down, square, random (sample & hold)
    float rate = 0.5f, beats = 0.0f;        // own LFO: speed in Hz, or (beats > 0) one cycle in that many beats, locked to the tempo
    float envTime = 0.5f;                   // note envelope: seconds to fall to a third after the note starts
    float centre = 64.0f, depth = 0.5f;     // the middle value 0..127, how far the source moves it (-1..1)
    float lo = 0.0f, hi = 127.0f;           // the value is kept in this range
    float smooth = 0.0f;                    // 0..1 slews the value (no steps)
    bool retrig = false;                    // the own LFO / envelope restarts on every note
};

// One zone of a multisampled instrument (an SFZ file or a SoundFont preset): a sample for a range of keys and velocities.
struct SampleZone
{
    juce::AudioBuffer<float> sample;
    double sampleRate = 44100.0;
    int root = 60, keyLo = 0, keyHi = 127, velLo = 1, velHi = 127;
    int loopStart = 0, loopEnd = 0;       // frames; loopEnd <= loopStart = no loop
    float gain = 1.0f, tuneCents = 0.0f;
    juce::String name;
    bool stereo = false;                  // plays its two channels apart (rendered zones of an imported song)
};

struct Instrument
{
    enum Type { Synth, Sampler, Plugin, Hardware };
    enum Wave { Sine, Triangle, Saw, Square, Noise };
    enum FilterType { FilterOff, LowPass, HighPass, BandPass, Notch, Peak, Morph };   // Peak: a boost at the cutoff; Morph: sweeps low-pass - band-pass - high-pass (fltMorph)
    enum LfoTarget { LfoPitch, LfoFilter, LfoAmp, LfoPulse, LfoPos, LfoReso, LfoPan, LfoDrive, LfoMixB };   // LfoPos: wavetable / grain position; LfoMixB (0.3.127): the mix of wavetable layer B (a table that evolves into another)

    juce::String name = "Synth";
    Type type = Synth;
    Wave wave = Saw;
    float attack = 0.005f, decay = 0.15f, sustain = 0.7f, release = 0.15f; // seconds / level
    // The bend of the three slopes of the amplifier envelope (0.3.164), -1 .. 1: above 0 a slope bulges upward, below 0 it sags; 0 = the engine's own slope
    float envCurveA = 0.0f, envCurveD = 0.0f, envCurveR = 0.0f;
    static float envBendK (float curve) { return std::exp2 (-3.0f * curve); }
    static float envBend (float x, float curve)   // x: how far a slope is (0..1 of its height): the same ends, another way between them (never steeper than 8 times)
    {
        if (curve == 0.0f) return x;
        x = juce::jlimit (0.0f, 1.0f, x);
        return x / (x + (1.0f - x) * envBendK (curve));
    }
    float gain = 0.5f;

    // Synth voice (type == Synth); the defaults sound like the plain single oscillator
    float pulseW = 0.5f;                                   // square pulse width
    int octave = 0;                                        // transpose in octaves
    Wave wave2 = Saw; float mix2 = 0.0f, semi2 = 0.0f, fine2 = 0.0f; // second oscillator: level, semitones, cents
    float subLevel = 0.0f, noiseLevel = 0.0f, drive = 0.0f;
    int uniVoices = 1; float uniDetune = 12.0f, uniSpread = 0.5f;  // unison: voices, detune cents, stereo spread
    FilterType filtType = FilterOff; float cutoff = 8000.0f, reso = 0.2f, fltEnv = 0.0f, fltDecay = 0.3f, fltKey = 0.0f;
    int lfoShape = 0; LfoTarget lfoTarget = LfoPitch; float lfoRate = 5.0f, lfoDepth = 0.0f; // shape: sine, triangle, square, random
    float pitchEnv = 0.0f, pitchTime = 0.1f;               // pitch envelope: start offset in semitones, decay time

    // Advanced synth (behind the Advanced button of the synth editor). The defaults leave the classic voice exactly as it was.
    int engine = 0;                                        // what oscillator 1 is: 0 classic waveform, 1 wavetable, 2 granular
    int wtTable = 0, wtWarpMode = 0;                       // wavetable: table (SynthTables), warp: off, bend, sync, squeeze, quantise
    float wtPos = 0.0f, wtEnv = 0.0f, wtEnvTime = 0.5f, wtWarp = 0.0f; // position in the table 0..1, envelope amount / decay time on it, warp amount
    int grSource = 1, grShape = 0;                         // granular: 0 = the loaded sample (`sample`), 1.. = built-in texture; grain window shape
    float grPos = 0.2f, grSize = 80.0f, grDensity = 25.0f; // where in the source 0..1, grain length ms, grains per second
    float grSpray = 0.1f, grPitch = 0.0f, grSpread = 0.6f; // random position 0..1, random pitch in semitones, random pan
    float grScan = 0.0f, grReverse = 0.0f;                 // how fast the position travels (1 = original speed), chance of a reversed grain
    // More granular (0.2.96); the defaults leave the grain cloud exactly as it was.
    float grTune = 0.0f, grKey = 1.0f;                     // grain transpose in semitones; how much the pitch follows the note (0 = every key plays the source pitch)
    int grHarmMode = 0; float grHarm = 0.0f;               // harmony: chance that a grain jumps to an interval of the set (octaves, fifths, major, minor)
    float grSizeJit = 0.0f, grTimeJit = 0.0f, grAmpJit = 0.0f; // random grain length (shorter), random grain timing, random grain level
    int grScanMode = 0; float grRange = 1.0f;              // travel: loop, ping-pong, once; the part of the source (from Position) the travel stays in
    float grPosEnv = 0.0f, grPosEnvTime = 0.5f;            // position sweep at the start of a note: amount and decay time
    int grSync = 0;                                        // density from the song tempo: off, 1/4, 1/8, 1/16, 1/32, 1/64 notes
    // Granular, third round (0.3.10); the defaults leave the grain controls as they were.
    int grLayers = 1; float grDetune = 12.0f;              // every grain is started this many times, the copies detuned (cents) and spread
    float grBend = 0.0f;                                   // pitch sweep inside every grain: -1 falls an octave, +1 rises an octave
    float grTone = 1.0f, grToneJit = 0.0f;                 // low-pass on every grain (1 = open) and how much it differs from grain to grain
    float grWander = 0.0f, grWanderRate = 1.0f;            // the position drifts at random: how far, how fast (Hz)
    // More wavetable (0.2.97); the defaults leave the wavetable voice exactly as it was.
    int wtTableB = 0; float wtPosB = 0.0f, wtMixB = 0.0f;  // layer B: a second table read at its own position, mixed in
    float wtSpread = 0.0f;                                 // every unison voice reads a slightly different position (0..1)
    int wtStep = 0;                                        // 0 = frames blend smoothly, 1 = stepped (the classic digital wavetable sound)
    float wtFold = 0.0f;                                   // wavefolder after the table 0..1
    float wtVel = 0.0f, wtKey = 0.0f, wtRand = 0.0f;       // position from the note volume, from the key, random per note
    // More wavetable (0.3.31); the defaults leave the wavetable voice as it was.
    int wtWarpMode2 = 0; float wtWarp2 = 0.0f;             // a second warp, applied after the first
    float wtPhase = 0.0f, wtPhaseRand = 0.0f;              // where in the cycle a note starts 0..1, and how much of that is random per note / unison voice
    int uniStack = 0;                                      // unison stack: 0 off, 1 every other voice an octave up, 2 octave + fifth, 3 every other voice an octave down, 4 an open chord (Classic and Wavetable)
    // Scatter (0.3.195, Classic and Wavetable): every unison voice starts at a random pitch of its own, wavers there and glides into its note. uniScatter: how far apart
    // (+- semitones, 0 = off), uniScatterAt: where that cluster sits (semitones above the note), uniGather: seconds until every voice has arrived.
    float uniScatter = 0.0f, uniScatterAt = 0.0f, uniGather = 8.0f;
    std::shared_ptr<const UserWavetable> wtUser;           // the imported wavetable (table number SynthTables::kTables), or null
    // Additive engine (engine 3): up to 64 sine partials, each one twice (left / right, detuned by Fat).
    int adPartials = 32, adShape = 0;                      // number of partials; spectrum: smooth, organ, comb, random
    float adBright = 0.6f, adOddEven = 0.0f, adStretch = 0.0f; // slope of the spectrum; -1 only odd .. +1 only even; inharmonic stretch -1..1
    float adFat = 0.3f;                                    // detune between the left and right copy of every partial
    float adPeak = 0.3f, adPeakAmt = 0.0f;                 // a resonant bump in the spectrum: where (0..1 of the partials) and how strong
    float adDamp = 0.0f;                                   // high partials die away faster while the note sounds (plucked / struck)
    float adShimmer = 0.0f, adShimRate = 1.0f;             // every partial slowly swells and fades on its own: amount, speed
    float adBrightEnv = 0.0f, adBrightTime = 0.5f;         // brightness sweep at the start of a note: amount -1..1, decay time

    // More additive (0.3.29); the defaults leave the additive voice as it was.
    int adShapeB = 0; float adMorph = 0.0f;                // a second spectrum and how far the sound has moved to it (0 = only the first, 1 = only B)
    float adMorphEnv = 0.0f;                               // the morph is swept at the start of a note (uses the time of the brightness sweep)
    int adPeakMode = 0;                                    // the bump: 0 = at a partial number (moves with the note), 1 = at a fixed frequency (a formant)
    float adKeyTrack = 0.0f, adVelBright = 0.0f;           // brightness: lower for high notes; higher for loud notes
    float adBloom = 0.0f;                                  // the partials enter one after another, from the fundamental up (0 = all at once)
    float adWidth = 0.6f, adPanSpread = 0.0f;              // stereo: how far the left and right copies stand apart; odd / even partials to the left / right
    int adPhase = 0;                                       // start phase of the partials: 0 = auto (random when Fat is on), 1 = aligned (punchy), 2 = random (soft)

    // Vowel engine (engine 7, 0.3.247): a voice through five formant resonators; the place of the tongue on the IPA vowel chart chooses them (see VowelModel.h).
    float vwX = 0.5f, vwY = 1.0f, vwRound = 0.0f;          // vowel A: 0 front .. 1 back, 0 close .. 1 open, lips 0 spread .. 1 rounded (default: "ah")
    float vwXB = 1.0f, vwYB = 0.0f, vwRoundB = 1.0f;       // vowel B (default: "oo")
    float vwMorph = 0.0f;                                  // how far the sound stands towards B (Manual), or how far the motion reaches
    int vwMotion = 0;                                      // 0 manual, 1 sweep A -> B once per note, 2 cycle A <-> B, 3 talk (a new vowel between A and B at every step)
    float vwRate = 1.0f;                                   // speed of the motion, Hz (a sweep takes 1 / rate seconds)
    float vwShift = 0.0f;                                  // all formants up / down, semitones (a smaller / larger throat)
    float vwReso = 0.5f;                                   // formants wide and soft (0) .. narrow and ringing (1)
    float vwBreath = 0.15f;                                // breath noise with the voice
    float vwTension = 0.5f;                                // vocal folds lax / breathy (0) .. pressed / bright (1)
    int vwSource = 0;                                      // 0 voice (glottal pulse), 1 saw, 2 buzz (narrow pulse), 3 whisper (only breath)
    float vwLip = 0.0f, vwJaw = 0.0f;                      // the mouth (0.3.254): lips -1 nearly closed .. 1 wide, jaw -1 clenched .. 1 dropped (0 = as the vowel has them)
    float vwTip = 0.0f, vwTeeth = 0.0f;                    // the tip of the tongue 0 flat .. 1 curled up ("r"), hiss through the teeth 0 .. 1 ("s")
    float vwPalate = 0.0f, vwNasal = 0.0f, vwThroat = 0.0f; // the palate -1 flat .. 1 arched, the nose 0 closed .. 1 open, the throat -1 squeezed .. 1 wide
    float vwVib = 0.0f, vwVibRate = 5.5f;                  // vibrato depth (1 = +-1 semitone) that comes in after the start of a note, its speed Hz
    // the drum synth (engine 8, 0.3.271): a kit of twelve pads, every one a drum voice of its own (DrumPad.h). The note in the octave picks the pad (C = pad 1);
    // melodic: every note plays pad dkPad at the pitch of the note (an 808 bass line, a tuned tom)
    std::array<DrumPad, 12> dPads {};
    int dkMode = 0;                                        // 0 kit, 1 melodic
    int dkPad = 0;                                         // the pad of the melodic mode

    static constexpr int kAdMax = 128;
    static constexpr int kAdShapes = 13;                   // smooth, organ, comb, random, square, triangle, vowel A E I O U, bell, drawn
    static constexpr int kAdDrawn = 12;
    // The drawn spectrum (shape "Drawn"): the level of every partial, 0..1
    struct AdDrawn { float v[kAdMax]; AdDrawn() { for (int k = 0; k < kAdMax; ++k) v[k] = 1.0f / (float) (k + 1); } };
    AdDrawn adDrawn;

    // One spectrum shape: the level of partial k (h = k + 1) relative to the even fall-off; f = the partial's frequency in Hz
    float additiveShape (int shape, int k, float rnd, float f) const
    {
        static const float organ[16] = { 1.0f, 0.9f, 0.7f, 0.8f, 0.0f, 0.6f, 0.0f, 0.7f, 0.0f, 0.3f, 0.0f, 0.4f, 0.0f, 0.0f, 0.0f, 0.3f };
        static const float vowel[5][3] = { { 730.0f, 1090.0f, 2440.0f }, { 530.0f, 1840.0f, 2480.0f }, { 270.0f, 2290.0f, 3010.0f }, { 570.0f, 840.0f, 2410.0f }, { 300.0f, 870.0f, 2240.0f } };
        switch (shape)
        {
            case 1: return k < 16 ? organ[k] : 0.0f;                                  // organ: drawbar harmonics only
            case 2: return (k % 3) == 0 ? 1.0f : 0.15f;                               // comb: every third partial
            case 3: return k == 0 ? 1.0f : rnd;                                       // random: a fixed uneven spectrum
            case 4: return (k & 1) == 0 ? 1.0f : 0.0f;                                // square: odd harmonics only
            case 5: return (k & 1) == 0 ? 1.0f / (float) (k + 1) : 0.0f;              // triangle: odd harmonics, falling off twice as fast
            case 6: case 7: case 8: case 9: case 10:                                  // vowels: three formants at fixed frequencies
            {
                const float* fm = vowel[shape - 6];
                static const float wgt[3] = { 1.0f, 0.6f, 0.35f };
                float g = 0.03f;
                for (int i = 0; i < 3; ++i) { const float d = (f - fm[i]) / (0.12f * fm[i] + 60.0f); g += wgt[i] * std::exp (-d * d); }
                return g * (float) (k + 1);                                           // (the formants decide the level, not the fall-off)
            }
            case 11: { int t = 0, s = 0; while (s < k) s += ++t + 1; return s == k ? 1.0f : 0.05f; }   // bell: partials 1, 3, 6, 10, 15 ... stand out
            case 12: return adDrawn.v[k] * (float) (k + 1);                           // drawn: exactly what was drawn (at Bright 0.6)
            default: return 1.0f;
        }
    }

    // Level of every partial (index 0 = fundamental) before damping and shimmer; `bright`, `peak` and `morph` are passed in because the
    // engine moves them (envelope, LFO); `noteHz` is the pitch of the note (the vowels and the formant bump sit at fixed frequencies).
    // Returns the number of partials. Used by the engine and by the picture on the synth page.
    int additiveSpectrum (float* amp, float bright, float peak, float morph = -1.0f, float noteHz = 261.63f) const
    {
        const int n = juce::jlimit (1, (int) kAdMax, adPartials);
        const float slope = 2.5f - 2.5f * juce::jlimit (0.0f, 1.0f, bright);
        const float pk = juce::jlimit (0.0f, 1.0f, peak);
        const float hc = 1.0f + pk * (float) (n - 1), pw = 1.0f + 0.15f * hc;
        const float fc = 200.0f * std::pow (30.0f, pk), fw = 0.18f * fc + 40.0f;     // formant mode: 200 Hz .. 6 kHz
        const float m = juce::jlimit (0.0f, 1.0f, morph < 0.0f ? adMorph : morph);
        const double str = 1.0 + (double) juce::jlimit (-1.0f, 1.0f, adStretch) * 0.12;
        unsigned rng = 0x2545f491u;
        for (int k = 0; k < n; ++k)
        {
            const float h = (float) (k + 1);
            float a = std::pow (h, -slope);
            if (k > 0)
            {
                if ((k & 1) != 0) { if (adOddEven < 0.0f) a *= 1.0f + juce::jmax (-1.0f, adOddEven); }   // even harmonics (2, 4, ...)
                else if (adOddEven > 0.0f) a *= 1.0f - juce::jmin (1.0f, adOddEven);                      // odd harmonics (3, 5, ...)
            }
            rng = rng * 1664525u + 1013904223u;
            const float rnd = (float) (rng >> 8) / 16777216.0f;
            const float f = noteHz * (adStretch == 0.0f ? h : (float) std::pow ((double) h, str));
            if (m <= 0.0f) { if (adShape != 0) a *= additiveShape (adShape, k, rnd, f); }
            else a *= (1.0f - m) * additiveShape (adShape, k, rnd, f) + m * additiveShape (adShapeB, k, rnd, f);
            if (adPeakAmt > 0.0f)
            {
                const float d = adPeakMode == 1 ? (f - fc) / fw : (h - hc) / pw;
                a *= 1.0f + adPeakAmt * 8.0f * std::exp (-d * d);
            }
            amp[k] = a;
        }
        return n;
    }
    float fmAmount = 0.0f, fmRatio = 2.0f;                 // FM: a sine at ratio x the note bends the phase of oscillator 1
    int lfo2Shape = 0, lfo2Target = 0;                     // second LFO; target: position (wavetable / grains), pitch, filter, amp, pan
    float lfo2Rate = 0.5f, lfo2Depth = 0.0f;
    float glide = 0.0f, drift = 0.0f;                      // portamento time in seconds, slow random pitch wander 0..1
    float crush = 0.0f, crushRate = 0.0f;                  // lo-fi: bit depth reduction 0..1, sample-rate reduction 0..1

    // More synth (0.3.48), for every engine; the defaults leave the voice exactly as it was.
    int osc2Mode = 0;                                      // oscillator 2 is: 0 mixed in, 1 ring-modulated with the voice, 2 hard-synced to the note's own cycle
    int semi1 = 0; float fine1 = 0.0f;                     // oscillator 1 (any engine): transpose in semitones, fine tune in cents
    int subWave = 0, subOct = 1;                           // sub oscillator: waveform (as Wave), octaves below the note (1 or 2)
    int noiseColor = 0;                                    // noise: 0 white, 1 pink, 2 brown, 3 blue
    int driveMode = 0;                                     // drive: 0 soft (tanh), 1 hard clip, 2 wavefold, 3 tube (asymmetric)
    int fltSlope = 0;                                      // filter: 0 = 12 dB per octave, 1 = 24 dB (two stages)
    float fltDrive = 0.0f, fltVel = 0.0f, fltMorph = 0.0f; // saturation in front of the filter; cutoff from the note volume (-1..1); the Morph position 0..1
    float ampVel = 1.0f;                                   // how much the note volume sets the loudness (1 = fully, 0 = every note equally loud)
    float envKey = 0.0f;                                   // envelope times shorter for high notes, longer for low notes (-1..1, 1 = an octave up halves the times)
    float lfoFade = 0.0f;                                  // both LFOs fade in over this many seconds after the note starts
    float width = 1.0f, tilt = 0.0f;                       // stereo width 0 (mono) .. 2; tone tilt -1 (darker) .. 1 (brighter)
    float detuneRand = 0.0f;                               // every note is tuned a random amount off, up to this many cents
    float fmEnv = 0.0f, fmFeedback = 0.0f;                 // FM amount sweep at the note start (-1..1, uses the filter's Env time); oscillator 1 feeding back into its own phase

    // Fatten (0.3.118), for the Classic, Wavetable, Granular and Additive engines (the ensemble chorus is `vaChorus` below, which these engines
    // now use too); the defaults leave the voice exactly as it was.
    float fatBody = 0.0f;                                  // weight: a low shelf (about +5 dB below 180 Hz) at the end of the voice
    float fatWarm = 0.0f;                                  // warmth: a gentle saturation at the end of the voice (harmonics that stay audible on small speakers)

    // Analog engine (engine 4, 0.3.72): a virtual-analog voice in the spirit of the Yamaha AN1x (band-limited oscillators with sync / FM / ring,
    // a nonlinear ladder filter and a second filter, analogue envelopes, two LFOs, drift and part tolerances, an ensemble chorus). It uses the
    // fields above where they mean the same (waves, octave / semi / fine, pulse width, mix2, osc2Mode, sub, noise, unison, cutoff, reso, fltEnv =
    // depth, fltDecay, fltKey, fltVel, fltDrive, both LFOs, pitchEnv, glide, fmAmount, drive, ampVel, envKey, lfoFade, width, tilt, detuneRand);
    // these are the ones that are new. The defaults leave every other engine exactly as it was.
    float lvl1 = 1.0f;                                     // oscillator 1 level
    float pulseW2 = 0.5f;                                  // oscillator 2 pulse width
    float pitchEnv2 = 0.0f;                                // the pitch envelope on oscillator 2 only (semitones): hard sync sweeps
    int vaFilt = 0;                                        // filter 1: 0 low-pass 24 dB (ladder), 1 low-pass 18, 2 low-pass 12, 3 high-pass, 4 band-pass, 5 notch, 6 off
    int vaFilt2 = 0, vaFilt2Mode = 0;                      // filter 2: 0 off, 1 low-pass 12, 2 high-pass 12, 3 band-pass; 0 = after filter 1 (serial), 1 = beside it (parallel)
    float vaFilt2Off = 0.0f, vaReso2 = 0.2f;               // filter 2: cutoff in octaves from filter 1; resonance
    float fltAtk = 0.0f, fltSus = 0.0f, fltRel = 0.3f;     // filter envelope: attack time, sustain level, release time (the decay is fltDecay, the depth fltEnv)
    float vaDrift = 0.0f, vaTol = 0.0f;                    // analogue: slow drift of the pitch of every oscillator; small part-to-part differences from note to note
    int vaFree = 0;                                        // oscillators: 0 start at the same phase every note, 1 free-running (every note starts somewhere else)
    float vaChorus = 0.0f;                                 // ensemble chorus inside every voice (every engine since 0.3.118)

    // Layers engine (engine 5, 0.3.124): up to five sources sound together, each with its own level, balance and tuning, and each sent to filter 1,
    // filter 2, both or straight to the output. The sources use the controls of the engines they come from (the wavetable controls for the wavetable
    // layer, the grain controls for the granular layer, ...); oscillator 2, sub and noise stay in the voice as they are on every engine. The defaults
    // leave the other engines exactly as they were (only engine 5 reads any of this).
    //
    // Layers 3 (0.3.192, LayerModel.h): five slots, each holding a complete sound of its own (`lySnd`, empty = the slot is free). Every layer can be any synth model
    // (engine 0 - 4), the same one more than once, and plays as a complete voice with its own filter, envelope and amp. Only the mix lives here: on / off, level,
    // balance, tuning and the send to the effects of this instrument. lyVer: 1 = a song of 0.3.124 - 0.3.127 whose layered instrument still holds one flat sound,
    // 2 = 0.3.128 - 0.3.191, whose layers were the remembered sounds of the engine tabs (`engStash`); the loader turns both into the five slots and sets lyVer to 3.
    // lyExtraRoute, lySmpLoop and f2* belong to the first model.
    static constexpr int kLayers = 5;
    // the engine that layer number k had up to 0.3.191 (and still has in the layered factory presets): 0 wavetable, 1 granular, 2 additive, 3 classic, 4 analog VA
    static int layerEngine (int k) { static const int e[kLayers] = { 1, 2, 3, 0, 4 }; return e[k < 0 ? 0 : k > kLayers - 1 ? kLayers - 1 : k]; }
    std::array<std::shared_ptr<const Instrument>, kLayers> lySnd;
    int lyVer = 3;
    float lySend[kLayers] { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };   // per layer: how much goes through the effects of this instrument (1 = all of it, as the effects of any synth; 0 = past them)
    int lyMode[kLayers] { 1, 0, 0, 0, 0 };                 // per layer: 0 off, anything else on (Layers 1: 1 filter 1, 2 filter 2, 3 both filters, 4 no filter)
    float lyLevel[kLayers] { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };   // level 0..1 (when the levels add up to more than one the mix is scaled back: layers never get much louder)
    float lyPan[kLayers] { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }; // balance -1 (left) .. 1 (right)
    float lyTune[kLayers] { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };   // tuning of the layer in semitones (-24..24, cents as decimals)
    int lyExtraRoute = 0;                                  // where oscillator 2, sub and noise go: 0 filter 1, 1 filter 2, 2 both, 3 no filter
    int lySmpLoop = 0;                                     // sample layer: 0 plays once, 1 loops (the loop points of the sample, or the whole sample)
    int f2Type = 0, f2Mode = 0;                            // filter 2: 0 off, 1 low-pass, 2 high-pass, 3 band-pass, 4 notch; 0 after filter 1 (serial), 1 beside it (parallel)
    float f2Cut = 2000.0f, f2Reso = 0.2f, f2Env = 0.0f, f2Key = 0.0f;   // filter 2: cutoff, resonance, how far the filter envelope moves it (-1..1), key follow 0..1

    // Modulation (0.3.125, see ModSys.h): a matrix of rows "source x amount (x via) -> destination", three free ADSR envelopes, three free LFOs (LFO 3-5, with
    // drawn curves and tempo sync) and four macros. Every row starts empty and an empty matrix leaves the sound exactly as it was (the engines 0-3 and 5 read it).
    static constexpr int kMods = modsys::kRows, kMEnv = modsys::kEnvs, kMLfo = modsys::kLfos, kMacros = modsys::kMacros, kCurvePts = modsys::kCurve;
    int mmSrc[kMods] {}, mmDst[kMods] {}, mmVia[kMods] {};   // per row: source (modsys::Src), destination (modsys::Dst), the source that scales the amount (0 = none)
    float mmAmt[kMods] {};                                  // per row: amount -1..1 (what 1.0 does depends on the destination)
    float meA[kMEnv] { 0.005f, 0.005f, 0.005f }, meD[kMEnv] { 0.5f, 0.5f, 0.5f }, meS[kMEnv] { 0.0f, 0.0f, 0.0f }, meR[kMEnv] { 0.3f, 0.3f, 0.3f };   // free envelopes: attack, decay, sustain, release
    int mlShape[kMLfo] {}, mlSync[kMLfo] {}, mlMode[kMLfo] {};   // free LFOs: shape (modsys::LfoShape), 0 = Hz / 1..8 = beats per cycle, 0 loops / 1 plays one cycle and holds
    float mlRate[kMLfo] { 2.0f, 2.0f, 2.0f }, mlPhase[kMLfo] {}, mlFade[kMLfo] {};   // rate in Hz, start phase 0..1, fade-in time in seconds
    std::array<std::array<float, modsys::kCurve>, kMLfo> mlCurve = modsys::defaultCurves();   // the drawn curves (-1..1), used by the shape "Drawn"
    float macro[kMacros] {};                                // macros 0..1

    // Effects inside the synth (0.3.126): up to four of the effects of the mixer (Effects.h: filter, delay, reverb, chorus, distortion, compressor, halftime, limiter)
    // in a row behind the voices of this instrument, with the values in real units like a mixer slot. Empty (type 0) = nothing, and nothing is processed then.
    // The chain runs per track: the voices of an instrument with effects on a track go through the chain of the instrument that played last on that track.
    static constexpr int kSynFx = 4;
    int fxType[kSynFx] {};                                  // per slot: 0 empty, else the type of Effects.h (1 .. kNumEffects - 1)
    float fxP[kSynFx][kMaxFxParams] {};                     // per slot: the parameter values (real units)
    int fxBypass[kSynFx] {};                                // per slot: 1 = skipped
    bool hasSynFx() const { for (int k = 0; k < kSynFx; ++k) if (fxType[k] != 0 && fxBypass[k] == 0) return true; return false; }

    // Play (0.3.126): how the notes are taken. playMode 0 = poly (as always), 1 = mono (a new note cuts the notes of this instrument that still sound, on any track),
    // 2 = legato (like mono, and a note that starts while another is held does not start over: it continues the voice, with the glide). playVoices: at most this many
    // voices of the instrument sound together (0 = no limit; the oldest goes first). glideMode 0 = every note glides from the last note of its track, 1 = only legato
    // notes (the previous note is still held). bendRange: semitones of the pitch wheel for this instrument (0 = the setting of Configuration > MIDI).
    int overs = 0;   // synth: oversampling of the voices - 0 off, 1 = 2x, 2 = 4x (0.3.156)
    int playMode = 0, playVoices = 0, glideMode = 0;
    float bendRange = 0.0f;
    int mpeOff = 0;   // synth: 1 = ignore the MPE expression of a controller (per-note bend, pressure, slide; the plain pitch wheel still works) (0.3.197)

    // FM between the two oscillators (0.3.126): oscillator 2 bends the phase of oscillator 1 (B > A) and oscillator 1 the phase of oscillator 2 (A > B).
    // The tuning and the waveform of oscillator 2 are the ones of the OSC 2 group; with B > A oscillator 2 can stay at Mix 0 and only modulate.
    float fmB2A = 0.0f, fmA2B = 0.0f;

    // The sounds of the other synth models (0.3.127): when you choose another model the sound of the one you leave is kept here (index = engine, without the sample, which
    // stays with the instrument) and comes back when you choose it again (a layer remembers its own). Only the editor reads and writes it; the engine never does. Saved
    // with the song (only the models that were left), never inside a snapshot of this list itself.
    std::array<std::shared_ptr<const Instrument>, 9> engStash;   // (index = engine; 6 is unused: the removed physical engine; 8: the drum synth)

    // ext.Hardware (type == Hardware): the notes go out of a MIDI port to a synth, drum machine or keyboard outside the computer
    juce::String hwPort;                                   // name of the MIDI out port
    int hwChan = 1, hwChanMode = 0;                        // channel 1..16; 0 = fixed, 1 = the channel follows the track (track 1 = channel 1 ...)
    int hwBank = -1, hwProgram = -1;                       // sent before a note when changed (bank 0..16383); -1 = leave the device alone
    int hwTranspose = 0;                                   // semitones
    int hwVelMode = 0, hwVelFixed = 100;                   // 0 = velocity from the note volume, 1 = always hwVelFixed
    float hwVelScale = 1.0f;                               // scales the velocity
    float hwTime = 0.0f;                                   // timing offset in ms (negative = earlier: the hardware's sound comes back through an audio input)
    float hwHumanVel = 0.0f, hwHumanTime = 0.0f;           // random velocity 0..1, random delay in ms
    int hwGateRows = 0;                                    // 0 = a note lasts until the next note / off; N = note off after N rows (drum machines)
    bool hwClock = false;                                  // send MIDI start / stop / clock to the port
    std::vector<HwRoute> hwRoutes;                         // the controller matrix
    bool hwIn = false, hwInMono = false;                   // the audio return of the hardware (an audio input of the computer) is mixed into the track that plays this instrument
    float hwInGain = 0.0f;                                 // dB

    juce::AudioBuffer<float> sample;
    std::shared_ptr<const std::vector<SampleZone>> zones;   // multisample (SFZ / SoundFont): when set, the note picks a zone by key and velocity and `sample` is not used
    int zonesPreset = 0;                                    // the preset of a SoundFont
    juce::String zonesSource;                               // the file the zones were loaded from (the zones are saved in the song as well)
    double sampleRate = 44100.0;
    int rootNote = 60;
    bool sampleEdited = false;   // the audio was changed after it was loaded from `source`: it is saved inside the song instead of being reloaded from the file
    juce::String source; // "builtin:kick" or a file path; empty for synths and for imported samples (those are embedded in the song)
    float grainMs = 30.0f;          // keep-length grain size (10..200 ms; the grains are aligned, so 20-50 ms is plenty: longer ones are used at 50 ms)
    juce::String owner;             // co-op: the player who added this instrument (kept in the song, so a later session still shows it)
    bool frozen = false;            // this sampler holds the frozen audio of a track (see Track::freezeInst); the track plays its notes from it
    // Frozen track: `slices` cuts the sample into one piece per note (a chord = one piece). freezeMap says which note of which pattern cell
    // is which slice, so every note of the track plays the slice that was recorded for it (moved / copied notes keep their sound).
    struct FreezeNote { int pat = 0, row = 0, col = 0, note = 0, inst = 0, slice = 0; };
    std::vector<FreezeNote> freezeMap;
    bool keepLength = false;        // sampler: pitch changes do not change the playing speed (granular pitch shifting)
    // Tempo (sampler): the tempo of the loop in the sample (detected or typed; 0 = unknown). With bpmSync on it plays at the song's tempo:
    // syncMode 0 = time-stretched (pitch unchanged; the stretched copy `synced` is rendered from the untouched original), 1 = speed (pitch follows),
    // 2 = stretched for tonal material (long frames), 3 = stretched for drums (short frames).
    float sampleBpm = 0.0f;
    bool bpmSync = false;
    int syncMode = 0;
    std::shared_ptr<juce::AudioBuffer<float>> synced;   // derived data, never saved: the original sample stretched by 1 / syncedRatio
    double syncedRatio = 0.0;                           // the speed factor `synced` was rendered for (0 = none)
    juce::uint64 syncedKey = 0;                         // what it was rendered from (see TempoSync)
    std::shared_ptr<const std::vector<int>> onsets;     // derived: where the hits of the sample start (frames, 0 first); keep length plays them untouched
    juce::uint64 onsetsKey = 0;
    int loopStart = 0, loopEnd = 0; // sample frames; loopEnd <= loopStart means no loop
    int loopMode = 0;               // (0.3.214) 0 forward, 1 ping-pong, 2 backward (with Keep length the loop always runs forward)
    float loopXfade = 0.0f;         // (0.3.214) ms of crossfade over the seam of a forward loop (0 = a plain jump)
    bool loopInRel = false;         // (0.3.214) the loop keeps going after the note; false: the sample plays on to its end, as before
    // The Envelope screen of the sampler (0.3.216); the defaults play exactly as before
    int smpStart = 0;               // frames: where a note starts to read (the offset command 9xx still jumps to its own place)
    float smpVelStart = 0.0f;       // ms: a softer note starts later, up to this much at the softest (skips the attack)
    float smpFine = 0.0f;           // cents of fine tuning (-100 .. 100)
    float smpVelVol = 1.0f;         // how much the velocity sets the loudness (1 = fully, 0 = every note equally loud)
    int smpMono = 0;                // 1: a new note of this sampler cuts the notes of it that still sound (on any track)
    // Where a note of this sampler stands between left and right, and a slow vibrato of its own (0.3.267; an imported module uses them). Off by default.
    int smpPanOn = 0;               // 1: every note starts at smpPan (with Song::trackerFx a note without it stays where the last pan command of its track put it)
    float smpPan = 0.0f;            // -1 .. 1
    float smpVibDepth = 0.0f, smpVibRate = 5.0f, smpVibRise = 0.0f;   // cents, Hz, the seconds it takes to reach its depth
    int chokeGroup = 0;             // 1 .. 4: a note cuts every sounding note of the samplers in the same group (an open hi-hat stops at the closed one)
    std::vector<int> slices;        // slice mode (sampler): start frame of every slice; key rootNote + i plays slice i at its original pitch
    int sliceRunOn = 0;             // (0.3.217) 1: a slice plays on past its end into the rest of the sample (until the note ends); 0: it stops where the next slice begins
    float sliceFade = 0.0f;         // (0.3.217) ms: every slice fades in at its start and out before its end (no clicks at the cuts)
    PluginRef plugin;    // type == Plugin
    // Sampler / Synth / Plugin: the lane the audio of the instrument goes into (its fader, pan, effects, EQ and sends): kOutAuto = the track that plays the note (plug-ins: that
    // played it last; as before 0.3.131), kOutMaster = straight to the master bus, 0.. = that track (the "Track" box above the window of the instrument)
    int outTrack = kOutAuto;
    bool multiOut = false;   // (0.3.264) a plug-in with several outputs: each extra stereo output plays into the next track after its own

    bool loadSource (const juce::String& src);
    // Speed factor that makes this sample's tempo the song's: song / sample, exactly (a higher sample BPM = slower playback, a lower one = faster).
    static double tempoRatio (double sampleBpm, double songBpm)
    {
        if (sampleBpm < 20.0 || songBpm < 20.0) return 1.0;
        return juce::jlimit (0.1, 8.0, songBpm / sampleBpm);
    }

    // Sampler: cuts frames [a, e) out of the sample and returns them as a new sampler instrument with the same settings
    // (type stays Synth and the sample empty when there is nothing to cut). Loop and slices that pointed into the old audio are
    // moved / dropped so they still fit. (Call with the song locked.)
    Instrument cutRange (int a, int e)
    {
        Instrument out;
        const int len = sample.getNumSamples(), nc = sample.getNumChannels();
        a = juce::jlimit (0, len, a); e = juce::jlimit (a, len, e);
        const int n = e - a;
        if (type != Sampler || frozen || n < 2) return out;
        out = *this;
        out.owner.clear(); out.freezeMap.clear();
        out.slices.clear(); out.loopStart = out.loopEnd = 0;
        out.source = {}; out.sampleEdited = true;
        out.sampleBpm = 0.0f; out.bpmSync = false; out.synced.reset(); out.syncedRatio = 0.0; out.syncedKey = 0;
        out.sample.setSize (nc, n);
        juce::AudioBuffer<float> rest (nc, len - n);
        for (int c = 0; c < nc; ++c)
        {
            out.sample.copyFrom (c, 0, sample, c, a, n);
            rest.copyFrom (c, 0, sample, c, 0, a);
            rest.copyFrom (c, a, sample, c, e, len - e);
        }
        sample = std::move (rest);
        sampleEdited = true;
        auto moved = [a, e, n] (int x) { return x <= a ? x : x >= e ? x - n : a; };
        loopStart = moved (loopStart); loopEnd = moved (loopEnd);
        if (loopEnd <= loopStart) loopStart = loopEnd = 0;
        std::vector<int> ns;
        for (int x : slices) { const int m = moved (x); if (m < len - n && (ns.empty() || m > ns.back())) ns.push_back (m); }
        slices = std::move (ns);
        return out;
    }

    // Sampler -> granular synth: the instrument's own sample becomes the grain source (mono, at most 30 seconds, kept inside the song).
    // The grains start at the beginning and travel through the sample at its original speed, so it first sounds close to the sample.
    // The name, volume, envelope and every note written for the instrument stay. (Call with the song locked.)
    bool toGranular()
    {
        if (type != Sampler || frozen || sample.getNumSamples() < 64) return false;
        const int n = juce::jmin (sample.getNumSamples(), (int) (sampleRate * 30.0)), nc = sample.getNumChannels();
        juce::AudioBuffer<float> mono (1, n);
        mono.copyFrom (0, 0, sample, 0, 0, n);
        if (nc > 1) { mono.addFrom (0, 0, sample, 1, 0, n); mono.applyGain (0.5f); }
        sample = mono;
        type = Synth;
        engine = 2; grSource = 0;
        grPos = 0.0f; grScan = 1.0f; grSpray = 0.02f;
        source = {}; sampleEdited = false;
        loopStart = loopEnd = 0;
        slices.clear();
        keepLength = false;
        bpmSync = false; synced.reset(); syncedRatio = 0.0; syncedKey = 0;
        return true;
    }
};

struct Track
{
    juce::String name;
    float vol = 0.8f;
    float pan = 0.0f;
    bool mute = false, solo = false;
    bool eqOn = false;     // basic 3-band EQ (low shelf, peak, high shelf), before the fader
    int eqPos = -1;        // the effect slot the EQ comes before (0 = the first); -1 = after all effects
    float eqGain[3] { 0.0f, 0.0f, 0.0f };           // dB
    float eqFreq[3] { 120.0f, 1000.0f, 6000.0f };   // Hz
    float eqQ = 0.9f;                                // width of the mid band
    bool dcRemove = false; // remove DC offset from this track (5 Hz high-pass, before the effects)
    int inst = -1; // instrument assigned to this track (-1 = whichever is selected)
    float send[kMaxRacks] {}; // amount sent to each FX rack (0 = not assigned); post fader
    int chordMode = 0;   // follow the chord track while playing: 0 off, 1 notes snap to the nearest chord tone, 2 notes become the chord root / bass
    bool grooveOn = false;   // (0.3.221) the groove of the song (Song::grooveSel) plays on this track
    NoteFx nfx;          // note effects (arpeggiator, strum, chord stack, repeat, ratchet, Euclid gate, own loop length): see NoteFx.h. Set on the lane's first column.
    int mixOut = -1;     // play through the mixer channel (strip) of this track instead of its own (-1 = its own): the audio passes this track's own fader (0 dB leaves it as it is) and joins that strip before its effects and fader
    bool joined = false; // extra note column (polyphony): shares the strip, instrument and effects of the lane before it
    // Freeze: the track's sound (instrument + effects, before EQ / fader) rendered over the whole song into the sampler instrument
    // freezeInst. Players who do not own the plug-ins hear that audio instead of the notes. freezeHash = what the track looked like then.
    int freezeInst = -1;
    juce::uint64 freezeHash = 0;
    EffectSlot fx[kNumFxSlots];
};

// A groove (0.3.221): the feel of a part, step by step on a grid of sixteenths. shift = how late (+) or early (-) the step is, in parts of a sixteenth
// (-0.5 .. 0.5); accent = how loud it is (0..1, the loudest step is 1). It repeats every shift.size() steps.
struct GrooveDef
{
    juce::String name, source;   // source: "built in", "from a pattern", "from audio", ...
    std::vector<float> shift, accent;
    int steps() const { return (int) shift.size(); }
};

// Session view (0.3.82): a scene is a row of clips, one per track (leader). A clip is the notes of that track in a pattern, so it is the same thing
// as a block of the lane view: clip[t] = the pattern whose track t plays when the clip is launched (-1 = no clip).
constexpr int kMaxScenes = 128;
struct Scene
{
    juce::String name;
    std::array<int, kMaxTracks> clip;
    Scene() { clip.fill (-1); }
};

struct Song
{
    juce::String title = "Untitled";
    juce::String notes;                 // free-form notepad, saved in the song file
    Tuning tuning;                      // microtonal tuning of the note numbers (standard = semitones)
    int scaleRoot = 0, scaleType = -1;  // the key of the song as shown in the piano roll: root 0..11 (C..B), index into melodyScales() (-1 = no scale)
    float bpm = 125.0f;
    int lpb = 4;
    int ticks = 6;
    int sigNum = 4, sigDen = 4;         // time signature (0.3.264): beats in a bar and the kind of note a beat is
    // The sound of 0.3.264: samples in stereo and band-limited, saturation without aliasing, a limiter on the output, the new Reverb, delay compensation of the
    // built-in effects. Off in songs from before it (and in a song that does not say): they sound as they did. New songs have it on.
    bool hqSound = false;
    // How the effect column works in detail (0.3.267). 0: as in every song before. 1: as in FastTracker 2 and ProTracker, 2: as in Impulse Tracker: the speed of vibrato and
    // tremolo counts in 1/64 of a cycle per tick, a volume in a cell without a note changes the note that sounds, a track remembers its pan, a cut is short. Imports set it.
    int trackerFx = 0;
    // What the pressure lanes of the patterns do for plug-ins and hardware (0.3.269): 0 nothing (every song before), 1 aftertouch of the channel, 2 of the note. Set when pressure is recorded on one.
    int pressOut = 0;
    int numTracks = 16;
    float masterVol = 0.8f;
    VisualSettings visual;              // the Visual synth: the picture made from the master output
    VisualRig visualRig;                // its macros, routes, looks per section, text and live decks (0.3.223)
    std::vector<Pattern> patterns;
    std::vector<int> order;
    // Decks (0.3.267): a second arrangement to cross over to while the song plays (Decks.h, Engine::deckFade). The order list is deck A, orderB is deck B. No deck B: nothing
    // of this is saved and the song plays as ever. An export plays deck A.
    std::vector<int> orderB;
    int xfadeBars = 4;                  // the bars a transition takes
    int deckSeed = 7;                   // which cells change first
    bool deckInTime = false;            // two patterns of different lengths: false = both are stretched to the length in between, true = each keeps its own rows and the shorter one repeats
    std::vector<Scene> scenes;          // the session view's rows (empty until the session view is first opened)
    int sessionQuant = 2;               // launch quantisation: 0 none (next row), 1 beat, 2 bar, 3 two bars, 4 four bars, 5 end of the clip
    std::vector<Instrument> instruments;
    Track tracks[kMaxTracks];
    EffectSlot masterFx[kNumFxSlots];
    Rack racks[kMaxRacks];
    std::vector<ModRoute> mods;
    std::vector<MidiBind> midiMap;   // 0.3.266: the learned MIDI controls (not sent to the others in a co-op session)
    ModLfo lfos[kNumLfos];
    // Groove pool (0.3.221): the grooves kept with the song; the selected one is laid over the tracks that have grooveOn
    std::vector<GrooveDef> grooves;
    int grooveSel = -1;                 // the groove that plays (-1: none)
    float grooveAmount = 0.7f, grooveTiming = 1.0f, grooveAccent = 0.5f;   // 0..1
    bool grooveLive = true;             // false: the groove is only used to bake (nothing moves while playing)

    // Guards every field above. The audio thread only ever try-locks it.
    juce::CriticalSection lock;

    Song() { resetTrackNames(); resetRacks(); }

    // Bars and beats: `lpb` rows are a quarter note. The beat marks start again with every bar (7/8: 4 + 3 eighths).
    int rowsPerBar() const { return juce::jmax (1, juce::roundToInt ((double) juce::jmax (1, lpb) * 4.0 * sigNum / juce::jmax (1, sigDen))); }
    bool isBarRow (int row) const { return row % rowsPerBar() == 0; }
    bool isBeatRow (int row) const { return (row % rowsPerBar()) % juce::jmax (1, lpb) == 0; }
    int rowsPerClick() const { return juce::jmax (1, sigDen >= 8 ? juce::roundToInt (lpb * 4.0 / sigDen) : lpb); }   // the metronome: eighths in 6/8 or 7/8
    double secondsPerRow() const { return 60.0 / (juce::jmax (1.0, (double) bpm) * juce::jmax (1, lpb)); }
    double secondsPerRow (const AudioClip& k) const { return k.bpm > 0.0f ? 60.0 / ((double) k.bpm * juce::jmax (1, lpb)) : secondsPerRow(); }   // how much of the sound of a clip goes into a row

    // Note columns: a lane with joined == true belongs to the nearest earlier lane that is not joined (its "leader").
    int leaderOf (int lane) const
    {
        while (lane > 0 && tracks[lane].joined) --lane;
        return lane;
    }
    // The lane whose strip (effects, EQ, fader, pan, sends) a lane plays through: its own, or the one chosen in mixOut (one step: a strip that is itself routed elsewhere is not followed)
    int mixLane (int lane) const
    {
        const int l = leaderOf (lane);
        const int m = tracks[l].mixOut;
        return m >= 0 && m < numTracks && m != l ? leaderOf (m) : l;
    }
    int numLeaders() const { int n = 0; for (int t = 0; t < numTracks; ++t) n += tracks[t].joined ? 0 : 1; return n; }
    int columnsOf (int leader) const { int n = 1; for (int t = leader + 1; t < numTracks && tracks[t].joined; ++t) ++n; return n; }
    // Session view helpers
    bool laneHasNotes (const Pattern& p, int leader) const   // does the track (with its extra columns) have anything in this pattern?
    {
        for (int t = leader; t < numTracks && (t == leader || tracks[t].joined); ++t)
            for (int r = 0; r < p.numRows; ++r) if (! p.at (r, t).isEmpty()) return true;
        return false;
    }
    void scenesFromArrangement()   // one scene per different pattern of the order list (the first appearance), a clip wherever the pattern has notes
    {
        scenes.clear();
        for (int pi : order)
        {
            if (pi < 0 || pi >= (int) patterns.size() || (int) scenes.size() >= kMaxScenes) continue;
            bool have = false;
            for (auto& s : scenes) for (int c : s.clip) have = have || c == pi;
            if (have) continue;
            Scene s; s.name = patterns[(size_t) pi].name;
            for (int t = 0; t < numTracks; ++t) if (! tracks[t].joined && laneHasNotes (patterns[(size_t) pi], t)) s.clip[(size_t) t] = pi;
            scenes.push_back (std::move (s));
        }
        if (scenes.empty()) scenes.emplace_back();
    }
    void sessionColumnInserted (int at)   // a note column was put in at lane `at`: every later lane moves one place on
    {
        for (auto& p : patterns) for (auto& k : p.clips) if (k.track >= at) ++k.track;   // (0.3.264: the audio clips and the side chains too)
        eachSlot ([at] (EffectSlot& f) { if (f.side >= at) f.side = juce::jmin (kMaxTracks - 1, f.side + 1); });
        for (auto& s : scenes) { for (int t = kMaxTracks - 1; t > at; --t) s.clip[(size_t) t] = s.clip[(size_t) t - 1]; s.clip[(size_t) at] = -1; }
        for (auto& p : patterns) { for (int t = kMaxTracks - 1; t > at; --t) p.off[(size_t) t] = p.off[(size_t) t - 1]; p.off[(size_t) at] = false; }
    }
    void sessionColumnRemoved (int at)    // the column at lane `at` is gone: every later lane moves one place back
    {
        for (auto& p : patterns)
        {
            p.clips.erase (std::remove_if (p.clips.begin(), p.clips.end(), [at] (const AudioClip& k) { return k.track == at; }), p.clips.end());
            for (auto& k : p.clips) if (k.track > at) --k.track;
        }
        eachSlot ([at] (EffectSlot& f) { if (f.side == at) f.side = -1; else if (f.side > at) --f.side; });
        for (auto& s : scenes) { for (int t = at; t < kMaxTracks - 1; ++t) s.clip[(size_t) t] = s.clip[(size_t) t + 1]; s.clip[kMaxTracks - 1] = -1; }
        for (auto& p : patterns) { for (int t = at; t < kMaxTracks - 1; ++t) p.off[(size_t) t] = p.off[(size_t) t + 1]; p.off[kMaxTracks - 1] = false; }
    }
    bool insertColumn (int leader);   // adds a note column after the last column of this track
    bool removeColumn (int leader);   // removes the last extra column (its notes are lost)
    // Effects (0.3.132): the insert chain at an address (-1 master, >= 0 a track, a rack address; nullptr when there is none) and moving an effect to the first free slot of
    // the chain of another track (or the master, -1): its settings, its automation lanes (in every pattern) and its modulation routes go with it. Returns the slot it has
    // in the new chain, or -1 when nothing moved (that chain is full, or the address is no chain a effect can move to). The instance of a hosted plug-in moves with
    // Engine::moveFxPlugin; call both with `lock` held.
    EffectSlot* fxChain (int addr);
    template <class Fn> void eachSlot (Fn fn)   // every effect slot of the tracks, the racks and the master
    {
        for (int k = 0; k < kNumFxSlots; ++k)
        {
            for (auto& t : tracks) fn (t.fx[k]);
            for (auto& r : racks) fn (r.fx[k]);
            fn (masterFx[k]);
        }
    }
    EffectSlot* fxSlot (int addr, int slot) { auto* c = slot >= 0 && slot < kNumFxSlots ? fxChain (addr) : nullptr; return c != nullptr ? c + slot : nullptr; }
    int moveEffect (int fromAddr, int slot, int toAddr);
    void resetTrackNames();
    void resetRacks();
    void initDemo();
    void initFunkDemo();
    void initHalfPastTwoDemo();
    void initElectroDemo();
    void initTrapDemo();       // "Glass Crown" (0.3.185)
    void initDeepHouseDemo();  // "Low Tide" (0.3.185)
    void initNeuroDemo();      // "Ferrofluid", neurofunk (0.3.237; replaced the trip hop demo of 0.3.236)
    void initVictoryDemo();    // "Bitcrushed Victory", a chip anthem with a Visual synth show (0.3.259)
    void initEmpty();
    juce::var toVar (bool withPcm = true) const;   // (withPcm false: without the audio of recorded / edited samples, see embedsPcm)
    // Does a saved song carry the audio of this instrument (a recorded, generated or edited sample)? Otherwise the file only names its source.
    static bool embedsPcm (const Instrument&, bool embedFileSamples = false);
    static juce::String toFlac (const juce::AudioBuffer<float>&, double rate, int bits, float& scale);   // base64; the sound is divided by `scale` when it is louder than full scale
    static bool fromFlac (const juce::String& base64, juce::AudioBuffer<float>& out, double maxSeconds = 1200.0);
    juce::var clipAudioToVar() const;                 // the sounds of all clips (see ClipAudio)
    static std::vector<std::shared_ptr<const ClipAudio>> clipAudioFromVar (const juce::var& list, double maxSeconds = 3600.0);   // reads them: patternFromVar finds them while the result is kept
    static juce::var clipSoundToVar (const ClipAudio&);
    static void addPcm (juce::DynamicObject& instrumentVar, const Instrument&);   // the audio part of instrumentToVar (pcm, pcmCh, rate)
    // Zones that no file holds (rendered by an import) are saved in the song itself, as FLAC. zonesId tells two sets of zones apart.
    static bool embedsZones (const Instrument& i) { return i.zones != nullptr && ! i.zones->empty() && i.zonesSource.isEmpty(); }
    static juce::int64 zonesId (const std::vector<SampleZone>&);
    static void addZones (juce::DynamicObject& instrumentVar, const Instrument&);
    // The whole song for a file, holding the song lock only for the small part: the audio of recorded / edited samples is added after the lock is let go.
    // Message thread only (the sample buffers are only replaced there, so they cannot change meanwhile). The audio thread waits at most 2 ms for the lock.
    juce::var toVarForFile();
    juce::int64 fingerprint();   // the same, hashed: tells whether the song changed (the sample audio is hashed straight from memory)
    // Components of the song (used by the co-op sync): settings without patterns / instruments, one pattern, one instrument.
    juce::var metaToVar() const;
    static juce::var patternToVar (const Pattern&);
    // embedFileSamples: also embed the audio of samples loaded from a file (co-op: the peer cannot read our file paths)
    static juce::var instrumentToVar (const Instrument&, bool withPcm, bool embedFileSamples = false);
    static Pattern patternFromVar (const juce::var&);
    static Instrument instrumentFromVar (const juce::var&, bool convertLayers = true);   // (convertLayers false: a remembered sound of another tab is not turned into the new Layers kind here, its instrument does that)
    void applyMeta (const juce::var&); // title, tempo, tracks, effects, racks, order list, modulation (call after the patterns are in place)
    bool fromVar (const juce::var&);
};

juce::String noteName (int note);
juce::String noteName (int note, const Tuning& t);   // in a microtonal tuning: the step in the period and the period (e.g. "134")
juce::String trackName (int index);
// MPE envelopes only live where their note lives: every point that lies outside the notes of its column (a note spans its row up to the next
// note, or through the row of its note-off) is removed, a lane with nothing recorded left goes away, and neutral points keep the gaps flat.
// Run after every edit of a pattern, so deleting a note (however it was deleted) takes its MPE automation with it. Other lanes are never touched.
inline void pruneMpeLanes (const Song& song, Pattern& p)
{
    for (size_t li = p.lanes.size(); li-- > 0;)
    {
        auto& l = p.lanes[li];
        if (! isMpeLane (l.param) || l.track < 0) continue;
        const int t = l.track + mpeLaneColumn (l.param);
        if (t >= song.numTracks || song.leaderOf (t) != l.track) continue;
        std::vector<std::pair<float, float>> cov;
        for (int r = 0; r < p.numRows; ++r)
        {
            if (p.at (r, t).note < 0) continue;
            int e = r + 1;
            while (e < p.numRows && p.at (e, t).note == kNone) ++e;
            const bool off = e < p.numRows && p.at (e, t).note == kNoteOff;
            cov.push_back ({ (float) r - 0.12f, (float) e + (off ? 1.0f : 0.0f) });
        }
        auto covered = [&] (float row) { for (auto& c : cov) if (row >= c.first && row < c.second) return true; return false; };
        auto& pts = l.points;
        for (size_t i = pts.size(); i-- > 0;) if (! covered (pts[i].row)) pts.erase (pts.begin() + (long) i);
        const float neutral = mpeLaneKind (l.param) == 1 ? 0.0f : 0.5f;
        bool allNeutral = true;
        for (auto& pt : pts) allNeutral &= std::abs (pt.value - neutral) < 0.002f;
        if (cov.empty() || pts.empty() || allNeutral) { p.lanes.erase (p.lanes.begin() + (long) li); continue; }
        auto put = [&] (float row)
        {
            size_t at = 0; while (at < pts.size() && pts[at].row < row) ++at;
            AutoPoint a {}; a.row = row; a.value = neutral; pts.insert (pts.begin() + (long) at, a);
        };
        for (auto& c : cov)
        {
            const float note = c.first + 0.12f, anchor = note - 0.05f;
            bool near = false;
            for (auto& pt : pts) near |= pt.row >= note - 0.12f && pt.row < note;
            if (! near && note > 0.1f) put (anchor);
        }
        if (pts.front().row > 0.0f) put (0.0f);
    }
}
} // namespace tk
