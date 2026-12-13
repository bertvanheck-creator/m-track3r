#pragma once
// MPE (MIDI Polyphonic Expression) input: follows the zones a controller announces (or the ones chosen in Configuration > MIDI), keeps the
// state of every channel (one note per member channel: its pitch bend, pressure and slide) and tells the application what happened.
// No sound is made here. The engine applies the values; see MainComponent::onMidiMessage and Engine::previewExpression.
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>

namespace tk
{
struct MpeSettings
{
    int mode = 1;            // 0 off (plain MIDI), 1 auto (follow the controller's MPE Configuration Message), 2 lower zone (master 1, notes 2-16), 3 upper zone (master 16, notes 1-15)
    int bendRange = 48;      // semitones of pitch bend per note (default of the MPE specification; a controller can announce another one)
    int masterRange = 2;     // semitones of the master channel bend (and of the pitch wheel of an ordinary keyboard)
};

// What pressure (0..1) and slide movement (-1..1) do to the sound: a filter offset in octaves and a volume factor, as chosen in
// Configuration > MIDI (pressure: 0 none, 1 volume, 2 filter; slide: 0 none, 1 filter, 2 volume). Live input and playback share this.
inline void mpeExpressionFx (int pressureMode, int slideMode, float pressure, float slideMove, float& filt, float& amp)
{
    filt = 0.0f; amp = 1.0f;
    if (pressureMode == 1) amp *= 1.0f + 1.0f * pressure;
    else if (pressureMode == 2) filt += 3.0f * pressure;
    if (slideMode == 1) filt += 4.0f * slideMove;
    else if (slideMode == 2) amp *= juce::jlimit (0.15f, 2.0f, 1.0f + 0.9f * slideMove);
}

class MpeTracker
{
public:
    struct Chan
    {
        int note = -1;                 // sounding note, -1 = none
        float bend = 0.0f;             // -1 .. +1 (of the range)
        float pressure = 0.0f;         // 0 .. 1
        float slide = -1.0f;           // CC 74, 0 .. 1; -1 = not seen yet
        float slide0 = -1.0f;          // slide when the note began: the movement is measured from there
        int range = -1;                // pitch bend range announced for this channel by RPN 0 (-1 = the setting)
    };
    struct Event
    {
        enum Kind { None, NoteOn, NoteOff, Expression } kind = None;
        int channel = 1, note = 0, velocity = 0;
        bool master = false;           // Expression: it came on a master channel (it concerns every note of the zone / the whole keyboard)
    };

    // Reads one message. The state is updated; the result says what to do (nothing for messages that are not of interest).
    Event feed (const juce::MidiMessage& m, const MpeSettings& s)
    {
        Event e;
        const int c = m.getChannel();
        if (c < 1 || c > 16) return e;
        if (m.isController())
        {
            const int cc = m.getControllerNumber(), val = m.getControllerValue();
            if (handleRpn (c, cc, val, s)) return e;
            if (cc == 74 && memberChannel (c, s))
            {
                auto& ch = chan[(size_t) c];
                ch.slide = (float) val / 127.0f;
                if (ch.slide0 < 0.0f) ch.slide0 = ch.slide;
                e.kind = Event::Expression; e.channel = c; return e;
            }
            return e;
        }
        if (m.isNoteOn() || m.isNoteOff())
        {
            e.channel = c; e.note = m.getNoteNumber(); e.velocity = m.getVelocity();
            auto& ch = chan[(size_t) c];
            if (m.isNoteOn())
            {
                if (memberChannel (c, s)) ch.slide0 = ch.slide;   // bend / pressure sent just before the note stay (they initialise it); slide is measured from here
                ch.note = e.note;
                e.kind = Event::NoteOn;
            }
            else
            {
                if (ch.note == e.note) ch.note = -1;
                e.kind = Event::NoteOff;
            }
            return e;
        }
        if (m.isPitchWheel())
        {
            const float v = juce::jlimit (-1.0f, 1.0f, (float) (m.getPitchWheelValue() - 8192) / 8192.0f);
            if (memberChannel (c, s)) { chan[(size_t) c].bend = v; e.kind = Event::Expression; e.channel = c; return e; }
            if (masterChannel (c, s) || ! active (s)) { masterBend = v; e.kind = Event::Expression; e.channel = c; e.master = true; return e; }
            return e;
        }
        if (m.isChannelPressure() && memberChannel (c, s))
        {
            chan[(size_t) c].pressure = (float) m.getChannelPressureValue() / 127.0f;
            e.kind = Event::Expression; e.channel = c; return e;
        }
        if (m.isAftertouch() && memberChannel (c, s) && chan[(size_t) c].note == m.getNoteNumber())   // polyphonic key pressure: some controllers use it instead
        {
            chan[(size_t) c].pressure = (float) m.getAfterTouchValue() / 127.0f;
            e.kind = Event::Expression; e.channel = c; return e;
        }
        return e;
    }

    // True when MPE zones are in force (forced by the setting, or announced by the controller in mode "auto").
    bool active (const MpeSettings& s) const
    {
        if (s.mode == 0) return false;
        if (s.mode == 2 || s.mode == 3) return true;
        return lowerMembers > 0 || upperMembers > 0;
    }
    bool memberChannel (int c, const MpeSettings& s) const
    {
        if (s.mode == 0) return false;
        const int lo = s.mode == 2 ? 15 : s.mode == 3 ? 0 : lowerMembers, up = s.mode == 3 ? 15 : s.mode == 2 ? 0 : upperMembers;
        return (c >= 2 && c <= 1 + lo) || (c <= 15 && c >= 16 - up);
    }
    bool masterChannel (int c, const MpeSettings& s) const
    {
        if (s.mode == 0) return false;
        const int lo = s.mode == 2 ? 15 : s.mode == 3 ? 0 : lowerMembers, up = s.mode == 3 ? 15 : s.mode == 2 ? 0 : upperMembers;
        return (c == 1 && lo > 0) || (c == 16 && up > 0);
    }
    // Total bend of the note sounding on channel c, in semitones: its own bend (over the member range) plus the master bend.
    // masterOverride > 0: the range of the pitch wheel in semitones, instead of the one of the configuration (the Play page of a synth instrument)
    float bendSemis (int c, const MpeSettings& s, int masterOverride = 0, bool perNote = true) const
    {
        const auto& ch = chan[(size_t) c];
        float semis = masterBend * (float) (masterOverride > 0 ? masterOverride : masterRangeFor (s));
        if (perNote && memberChannel (c, s)) semis += ch.bend * (float) (ch.range > 0 ? ch.range : s.bendRange);
        return semis;
    }
    float slideMove (int c) const { const auto& ch = chan[(size_t) c]; return ch.slide < 0.0f || ch.slide0 < 0.0f ? 0.0f : ch.slide - ch.slide0; }
    const Chan& channel (int c) const { return chan[(size_t) juce::jlimit (1, 16, c)]; }

    void reset()
    {
        chan = {}; lowerMembers = upperMembers = 0; masterBend = 0.0f; masterRange = -1;
        for (auto& r : rpn) r = { 127, 127 };
    }
    int lowerZoneMembers() const { return lowerMembers; }
    int upperZoneMembers() const { return upperMembers; }

private:
    int masterRangeFor (const MpeSettings& s) const { return masterRange > 0 ? masterRange : s.masterRange; }

    // RPN 6 on a master channel (the MPE Configuration Message) sets a zone; RPN 0 (pitch bend sensitivity) sets a range.
    bool handleRpn (int c, int cc, int val, const MpeSettings& s)
    {
        auto& r = rpn[(size_t) c - 1];
        if (cc == 101) { r.first = val; return true; }
        if (cc == 100) { r.second = val; return true; }
        if (cc == 6 && r.first == 0)
        {
            if (r.second == 6)        // MPE zone: members of the zone whose master is this channel
            {
                if (s.mode == 1)
                {
                    if (c == 1) lowerMembers = juce::jlimit (0, 15, val);
                    else if (c == 16) upperMembers = juce::jlimit (0, 15, val);
                    if (lowerMembers + upperMembers > 15) { if (c == 1) upperMembers = 15 - lowerMembers; else lowerMembers = 15 - upperMembers; }
                }
                return true;
            }
            if (r.second == 0)        // pitch bend sensitivity, semitones
            {
                if (masterChannel (c, s) || ! active (s)) masterRange = juce::jmax (1, val);
                else if (memberChannel (c, s)) chan[(size_t) c].range = juce::jmax (1, val);
                return true;
            }
        }
        return cc == 38 && r.first == 0 && (r.second == 0 || r.second == 6);   // data entry LSB (cents): not used
    }

    std::array<Chan, 17> chan {};                       // index 1 .. 16
    std::array<std::pair<int, int>, 16> rpn = [] { std::array<std::pair<int, int>, 16> a; for (auto& p : a) p = { 127, 127 }; return a; }();
    int lowerMembers = 0, upperMembers = 0, masterRange = -1;
    float masterBend = 0.0f;
};
}
