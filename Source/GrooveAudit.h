#pragma once
// Developer audit of the beat generator (--audit-grooves FILE): generates every style with plain settings and checks
// what is written against the style's own template.
#include "BeatGen.h"
#include "Harmony.h"
#include <set>

namespace tk
{
inline juce::String auditBeats (int& fails)
{
    juce::String log;
    log << "================ BEAT GENERATOR: " << (int) beatStyles().size() << " styles ================\n";
    const char* vname[kBeatVoices] = { "kick ", "snare", "hat  ", "rim  ", "ohat ", "clap " };
    for (int si = 0; si < (int) beatStyles().size(); ++si)
    {
        const auto& st = beatStyles()[(size_t) si];
        Pattern p (64);
        std::array<int, kBeatVoices> lanes {}, inst {};
        for (int v = 0; v < kBeatVoices; ++v) { lanes[(size_t) v] = v; inst[(size_t) v] = v; }
        BeatParams bp;
        bp.bpm = (float) st.bpm; bp.style = si; bp.voices = 6;
        bp.complexity = bp.ghost = bp.variety = bp.fills = bp.humanize = bp.swing = bp.rolls = bp.breaks = 0.0f;
        bp.openHats = 1.0f; bp.claps = 1.0f; bp.density = 0.5f; bp.accent = 0.5f; bp.seed = 7;
        generateBeat (p, lanes, inst, 4, 6, bp);
        const char* src[kBeatVoices] = { st.kick, st.snare, st.hat, st.rim, st.ohat, st.clap };
        log << "\n" << st.name << "  (" << st.bpm << " BPM, kit " << beatKits()[st.kit] << ", swing " << juce::String (st.swing, 2) << (st.swing8 ? " shuffle" : "") << ")\n";
        int bad = 0;
        for (int v = 0; v < kBeatVoices; ++v)
        {
            juce::String line;
            const size_t len = std::strlen (src[v]);
            for (int bar = 0; bar < 2; ++bar)
            {
                for (int s = 0; s < 16; ++s)
                {
                    const auto& c = p.at (bar * 16 + s, v);
                    char ch = '.';
                    if (c.note >= 0) ch = c.vol >= 108 ? 'X' : c.vol >= 90 ? 'x' : c.vol >= 70 ? 'o' : 'g';
                    line << ch;
                    if (v != 2 && len > 0)   // (the hat line follows the density knob: only the other drums must equal their template)
                    {
                        const char t = src[v][(size_t) (bar * 16 + s) % len];
                        if (t == '?') continue;
                        const bool want = t == 'X' || t == 'x' || t == 'o' || (v == 4 && t != '.' && t != 0);
                        if (want != (c.note >= 0)) ++bad;
                    }
                }
                if (bar == 0) line << " | ";
            }
            log << "  " << vname[v] << " " << line << "\n";
        }
        if (bad > 0) { log << "  FAIL: " << bad << " steps differ from the style's own groove\n"; ++fails; }
        // sanity of the template itself
        for (int v = 0; v < kBeatVoices; ++v)
        {
            const size_t len = std::strlen (src[v]);
            if (len != 0 && len != 16 && len != 32) { log << "  FAIL: " << vname[v] << " line has " << (int) len << " steps (must be 16 or 32)\n"; ++fails; }
        }
        if (std::strlen (st.kick) == 0) { log << "  FAIL: no kick\n"; ++fails; }
    }
    return log;
}

inline juce::String auditNote (int n) { return juce::String (pitchClassName (n)) + juce::String (n / 12 - 1); }

inline juce::String runGrooveAudit (bool verbose)
{
    int fails = 0;
    juce::String log;
    log << auditBeats (fails);
    (void) verbose;
    log << "\nfailures: " << fails << "\n";
    return log;
}
}
