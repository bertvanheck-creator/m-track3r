#pragma once
// What the tracker of the live voice (LiveVoice.h) and the engine say to each other (0.3.267). Plain values and a queue that is made beforehand, so neither side waits.
#include "Song.h"
#include <array>
#include <atomic>
#include <cmath>

namespace tk
{
struct VoiceEvent
{
    enum Kind { On, Off, Bend, Hit, Silence };
    Kind kind = Off;
    int id = 0;             // counts the notes
    int note = 60;          // a step of the song's tuning. Off: what the whole note turned out to be. Hit: 0 kick, 1 snare, 2 hi-hat
    float vel = 0.8f;
    float from = 0.0f;      // On: where the pitch starts, in semitones from the note (the note before, when the voice went on without a break)
    float bend = 0.0f;      // On, Bend: where it goes, in semitones from the note that was struck
    float glide = 0.0f;     // seconds to get there
    float amp = 1.0f;
    int behind = 0;         // samples between the moment it was sung and the end of this block
};

struct VoiceFrame { float midi = 0.0f, level = 0.0f; int note = -1; bool voiced = false; };   // for the picture: a frame every 10 ms (beatbox: one per hit, note = the drum)

struct VoiceSetup
{
    int mode = 0;                 // 0 melody, 1 beatbox
    int range = 1;                // 0 low voice, 1 any voice, 2 high voice or whistle
    float sens = 0.5f;            // 0..1
    bool exact = true;            // the notes are exactly in tune; false: the pitch goes where the voice goes (slides, vibrato)
    float glide = 0.035f;         // seconds from one note to the next, when the voice does not stop
    bool followTuning = true;     // a constant flat / sharp offset of the singer is taken out
    bool dynamics = false;        // the volume follows the voice, also during a note
    int octave = 0;
    std::array<float, 120> pitch {};      // what every note of the song sounds like, as a MIDI note with a fraction (60 = middle C)
    std::array<bool, 120> allowed {};

    VoiceSetup() { setTuning (Tuning {}, nullptr, 0); }
    void setTuning (const Tuning& t, const std::vector<int>* scale, int root)   // scale: only the notes of a key (with twelve notes to the octave only)
    {
        for (int n = 0; n < 120; ++n)
        {
            pitch[(size_t) n] = (float) (60.0 + t.semis (n));
            bool in = scale == nullptr || t.steps != 12;
            if (! in) for (int d : *scale) in = in || ((root + d) % 12 + 12) % 12 == n % 12;
            allowed[(size_t) n] = in;
        }
    }
    int nearest (float p) const
    {
        int best = -1; float err = 1.0e9f;
        for (int n = 0; n < 120; ++n) if (allowed[(size_t) n]) if (const float e = std::abs (pitch[(size_t) n] - p); e < err) { err = e; best = n; }
        return best < 0 ? juce::jlimit (0, 119, (int) std::lround (p)) : best;
    }
    bool operator== (const VoiceSetup& o) const
    {
        return mode == o.mode && range == o.range && sens == o.sens && exact == o.exact && glide == o.glide && followTuning == o.followTuning && dynamics == o.dynamics && octave == o.octave
            && pitch == o.pitch && allowed == o.allowed;
    }
};

// A queue for one thread that writes and one that reads, made beforehand
template <typename T, int N> struct VoiceQueue
{
    bool push (const T& v) { const auto s = f.write (1); if (s.blockSize1 + s.blockSize2 < 1) return false; a[(size_t) (s.blockSize1 > 0 ? s.startIndex1 : s.startIndex2)] = v; return true; }
    bool pop (T& v) { const auto s = f.read (1); if (s.blockSize1 + s.blockSize2 < 1) return false; v = a[(size_t) (s.blockSize1 > 0 ? s.startIndex1 : s.startIndex2)]; return true; }
    juce::AbstractFifo f { N }; std::array<T, (size_t) N> a {};
};

struct VoiceCmd { VoiceEvent e; int track = -1, inst = -1; };

// What the engine says about every note it was given: where the song was at that moment
struct VoiceMark
{
    VoiceEvent e; int track = -1, inst = -1;
    bool playing = false, loop = false;
    int order = 0; double row = 0.0, rowSamples = 1.0;       // the row with its fraction
    double back = 0.0;                                        // samples between what was sung and that place (the tracker, the sound card, the plug-ins)
    double played = 0.0, clock = 0.0;                         // samples the song has played; samples the engine has run
    double rate = 44100.0;
};
} // namespace tk
