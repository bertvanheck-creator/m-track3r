#pragma once
#include "Song.h"
#include <cmath>

// The effect column: FastTracker 2 / MadTracker commands (0.3.116).
//
//   0xy arpeggio          1xx slide up          2xx slide down        3xx tone portamento   4xy vibrato
//   5xy tone porta + vol slide                  6xy vibrato + vol slide                     7xy tremolo
//   8xx set panning       9xx sample offset     Axy volume slide      Bxx jump to order     Cxx set volume
//   Dxx pattern break     Exy extended          Fxx speed / tempo     Gxx global volume     Hxy global volume slide
//   Kxx key off           Lxx envelope position Pxy panning slide     Qxx cut after xx/256 of a row (M-Track3r)
//   Rxy retrigger + volume slide                Txy tremor            X1x / X2x extra fine slide up / down
//   E0x filter  E1x/E2x fine slide  E3x glissando  E4x vibrato wave  E5x fine-tune  E6x pattern loop  E7x tremolo wave
//   E8x (not used)  E9x retrigger  EAx/EBx fine volume  ECx note cut  EDx note delay  EEx pattern delay  EFx (not used)
namespace tk
{
namespace fxc
{
inline int sub (int v) { return (v >> 4) & 15; }
inline int low (int v) { return v & 15; }
inline bool isExt (const Cell& c, int s) { return c.fx == 'E' && sub (c.fxVal) == s; }
inline void setExt (Cell& c, int s, int x) { c.fx = 'E'; c.fxVal = ((s & 15) << 4) | (x & 15); }
inline void setDelay (Cell& c, int ticks) { setExt (c, 0xD, juce::jlimit (0, 15, ticks)); }        // EDx
inline void setRetrigger (Cell& c, int ticks) { setExt (c, 0x9, juce::jlimit (1, 15, ticks)); }   // E9x
inline void setFineCut (Cell& c, int of256) { c.fx = 'Q'; c.fxVal = juce::jlimit (1, 255, of256); }   // Qxx: the note ends after xx/256 of the row
inline bool delayOf (const Cell& c, int& ticks) { if (! isExt (c, 0xD)) return false; ticks = low (c.fxVal); return true; }
inline bool hasDelay (const Cell& c) { return isExt (c, 0xD) && low (c.fxVal) > 0; }

// Songs saved before 0.3.116 had their own letters for a few commands (A arpeggio, C cut, D delay, P pan, R retrigger, O offset, U / J slides).
inline void migrateLegacyCell (Cell& c)
{
    const int v = c.fxVal;
    switch (c.fx)
    {
        case 'A': c.fx = '0'; break;
        case 'C': c.fx = 'Q'; break;
        case 'D': setExt (c, 0xD, juce::jmin (15, v)); break;
        case 'R': setExt (c, 0x9, juce::jlimit (1, 15, v)); break;
        case 'P': c.fx = '8'; break;
        case 'O': c.fx = '9'; break;
        case 'U': c.fx = '1'; break;
        case 'J': c.fx = '2'; break;
        default: break;
    }
}

// How the note of a cell is cut: the part of the row after which it is let go (negative: not at all)
inline double cutRowsOf (char fx, int v, int ticks)
{
    if (fx == 'Q') return juce::jmax (1, v) / 256.0;
    if (fx == 'E' && sub (v) == 0xC) return (double) low (v) / (double) juce::jmax (1, ticks);
    return -1.0;
}

// The commands that go with every hit of a note effect figure (arpeggiator, strum, repeats): pan, offset, delay
inline bool everyHit (char fx, int v) { return fx == '8' || fx == '9' || (fx == 'E' && sub (v) == 0xD); }

// The same command in the letters hardware (MIDI) notes understand: P pan, D delay (ticks), C cut (1/256 row), R retrigger (ticks)
inline void toHardware (char& fx, int& v, int ticks)
{
    const int s = sub (v), x = low (v);
    if (fx == '8') fx = 'P';
    else if (fx == 'Q') fx = 'C';
    else if (fx == 'E' && s == 0xD) { fx = 'D'; v = x; }
    else if (fx == 'E' && s == 0xC) { fx = 'C'; v = juce::jlimit (1, 255, x * 256 / juce::jmax (1, ticks)); }
    else if (fx == 'E' && s == 0x9) { fx = 'R'; v = x; }
    else if (fx == 'R' && x > 0) v = x;
    else { fx = 0; v = 0; }   // (what is left is not for a MIDI note: the letters P, C, D, R below mean pan, cut, delay, retrigger only after the conversions above)
}

// What a command remembers from the one before (a parameter of 0 uses the last one), per track
struct ChanMem
{
    int portaUp = 0, portaDown = 0, tonePorta = 0, vibSpeed = 0, vibDepth = 0, tremSpeed = 0, tremDepth = 0;
    int volSlide = 0, panSlide = 0, retrig = 0, tremor = 0, gSlide = 0, fineUp = 0, fineDown = 0, offset = 0;
    int vibWave = 0, tremWave = 0;
    bool gliss = false;
};

// One cell's command, decoded into what the engine does with it
struct NoteCmd
{
    // tick by tick, for the whole row: '0' arpeggio, '1' / '2' slide, '3' tone portamento, '4' vibrato, '5' tone porta + vol slide, '6' vibrato + vol slide,
    // '7' tremolo, 'A' volume slide, 'P' pan slide, 'R' retrigger (with a volume change), 'T' tremor
    char tick = 0;
    int arpA = 0, arpB = 0;
    int speed = 0;                         // 1 / 2 / 3 / 5: slide speed, 1/16 semitone per tick
    int vibSpeed = 0, vibDepth = 0, tremSpeed = 0, tremDepth = 0;
    int volUp = 0, volDown = 0, panRight = 0, panLeft = 0;
    int retrig = 0, retrigVol = 0;
    int tremorOn = 0, tremorOff = 0;
    // once, at the start of the row
    int delay = -1;                        // ED: the note starts this many ticks late
    double cutRows = -1.0;                 // EC / Q: the note is let go after this part of the row
    int keyOff = -1;                       // K: at this tick
    int pan = -1;                          // 8: 0..255
    int offset = -1;                       // 9: x 256 samples
    int volume = -1;                       // C: 0..64
    int fineVol = 0;                       // EA / EB: change in 1/64
    double shift = 0.0;                    // E1 / E2 / X1 / X2: semitones
    int finetune = -99;                    // E5: eighths of a semitone
    int envPos = -1;                       // L: ticks into the envelope
    bool any() const { return tick != 0 || delay >= 0 || cutRows >= 0.0 || keyOff >= 0 || pan >= 0 || offset >= 0 || volume >= 0 || fineVol != 0 || shift != 0.0 || finetune != -99 || envPos >= 0; }
};

inline NoteCmd decode (char fx, int v, ChanMem& m, int ticks)
{
    NoteCmd n;
    const int x = (v >> 4) & 15, y = v & 15;
    auto volSlide = [&]
    {
        if (v != 0) m.volSlide = v;
        const int s = m.volSlide;
        n.volUp = (s >> 4) & 15; n.volDown = s & 15;
        if (n.volUp != 0) n.volDown = 0;
    };
    switch (fx)
    {
        case '0': if (v != 0) { n.tick = '0'; n.arpA = x; n.arpB = y; } break;
        case '1': case '2':
        {
            int& mem = fx == '1' ? m.portaUp : m.portaDown;
            if (v != 0) mem = v;
            if (mem != 0) { n.tick = fx; n.speed = mem; }
            break;
        }
        case '3': if (v != 0) m.tonePorta = v; n.tick = '3'; n.speed = m.tonePorta; break;
        case '4': case '6':
            if (fx == '4') { if (x != 0) m.vibSpeed = x; if (y != 0) m.vibDepth = y; }   // (6 goes on with the vibrato of before)
            n.tick = fx; n.vibSpeed = m.vibSpeed; n.vibDepth = m.vibDepth;
            if (fx == '6') volSlide();
            break;
        case '5': n.tick = '5'; n.speed = m.tonePorta; volSlide(); break;
        case '7':
            if (x != 0) m.tremSpeed = x;
            if (y != 0) m.tremDepth = y;
            n.tick = '7'; n.tremSpeed = m.tremSpeed; n.tremDepth = m.tremDepth;
            break;
        case '8': n.pan = v; break;
        case '9': if (v != 0) m.offset = v; n.offset = m.offset; break;
        case 'A': n.tick = 'A'; volSlide(); break;
        case 'C': n.volume = juce::jmin (64, v); break;
        case 'K': n.keyOff = v; break;
        case 'L': n.envPos = v; break;
        case 'P':
            if (v != 0) m.panSlide = v;
            n.tick = 'P'; n.panRight = (m.panSlide >> 4) & 15; n.panLeft = m.panSlide & 15;
            if (n.panRight != 0) n.panLeft = 0;
            break;
        case 'Q': n.cutRows = juce::jmax (1, v) / 256.0; break;
        case 'R':
        {
            if (v != 0) m.retrig = v;
            const int r = m.retrig;
            n.tick = 'R'; n.retrig = r & 15; n.retrigVol = (r >> 4) & 15;
            break;
        }
        case 'T':
            if (v != 0) m.tremor = v;
            n.tick = 'T'; n.tremorOn = (m.tremor >> 4) & 15; n.tremorOff = m.tremor & 15;
            break;
        case 'X':
            if (x == 1 || x == 2) n.shift = (x == 1 ? 1.0 : -1.0) * y / 64.0;
            break;
        case 'E':
            switch (x)
            {
                case 0x1: case 0x2:
                {
                    int& mem = x == 1 ? m.fineUp : m.fineDown;
                    if (y != 0) mem = y;
                    n.shift = (x == 1 ? 1.0 : -1.0) * mem / 16.0;
                    break;
                }
                case 0x3: m.gliss = y != 0; break;
                case 0x4: m.vibWave = y; break;
                case 0x5: n.finetune = y - 8; break;
                case 0x7: m.tremWave = y; break;
                case 0x9: if (y != 0) { n.tick = 'R'; n.retrig = y; n.retrigVol = 0; } break;
                case 0xA: n.fineVol = y; break;
                case 0xB: n.fineVol = -y; break;
                case 0xC: n.cutRows = (double) y / (double) juce::jmax (1, ticks); break;
                case 0xD: n.delay = y; break;
                default: break;   // E0 (filter), E6 (pattern loop), E8, EE (pattern delay), EF: not note commands
            }
            break;
        default: break;   // B D F G H: the song's business (Engine::scanRow)
    }
    return n;
}

// A short description of a command for the status line / tooltip
inline juce::String describe (char fx, int v)
{
    if (fx == 0) return {};
    const int x = (v >> 4) & 15, y = v & 15;
    auto hex2 = [] (int a) { return juce::String::toHexString (a).toUpperCase().paddedLeft ('0', 2); };
    const juce::String cmd = juce::String::charToString ((juce::juce_wchar) fx) + hex2 (v) + "  ";
    switch (fx)
    {
        case '0': return cmd + (v == 0 ? "Arpeggio (nothing)" : "Arpeggio: +" + juce::String (x) + " and +" + juce::String (y) + " semitones");
        case '1': return cmd + "Slide up " + hex2 (v) + " (1/16 semitone per tick)";
        case '2': return cmd + "Slide down " + hex2 (v) + " (1/16 semitone per tick)";
        case '3': return cmd + "Tone portamento: slide to the note, speed " + hex2 (v);
        case '4': return cmd + "Vibrato: speed " + juce::String (x) + ", depth " + juce::String (y);
        case '5': return cmd + "Tone portamento + volume slide " + (x != 0 ? "up " + juce::String (x) : "down " + juce::String (y));
        case '6': return cmd + "Vibrato + volume slide " + (x != 0 ? "up " + juce::String (x) : "down " + juce::String (y));
        case '7': return cmd + "Tremolo: speed " + juce::String (x) + ", depth " + juce::String (y);
        case '8': return cmd + "Set panning " + juce::String (v) + " (00 left, 80 middle, FF right)";
        case '9': return cmd + "Sample offset " + juce::String (v * 256) + " frames";
        case 'A': return cmd + "Volume slide " + (x != 0 ? "up " + juce::String (x) : "down " + juce::String (y)) + " per tick";
        case 'B': return cmd + "Jump to order " + juce::String (v);
        case 'C': return cmd + "Set volume " + juce::String (v) + " of 64";
        case 'D': return cmd + "Pattern break: next order, row " + juce::String (x * 10 + y);
        case 'F': return cmd + (v == 0 ? "Speed / tempo (nothing)" : v < 0x20 ? "Set speed: " + juce::String (v) + " ticks per row" : "Set tempo: " + juce::String (v) + " BPM");
        case 'G': return cmd + "Global volume " + juce::String (v) + " of 64";
        case 'H': return cmd + "Global volume slide " + (x != 0 ? "up " + juce::String (x) : "down " + juce::String (y)) + " per tick";
        case 'K': return cmd + "Key off at tick " + juce::String (v);
        case 'L': return cmd + "Envelope position: tick " + juce::String (v);
        case 'P': return cmd + "Panning slide " + (x != 0 ? "right " + juce::String (x) : "left " + juce::String (y)) + " per tick";
        case 'Q': return cmd + "Cut after " + juce::String (v) + "/256 of the row";
        case 'R': return cmd + "Retrigger every " + juce::String (y) + " ticks, volume change " + juce::String::toHexString (x).toUpperCase();
        case 'T': return cmd + "Tremor: " + juce::String (x + 1) + " ticks on, " + juce::String (y + 1) + " off";
        case 'X': return cmd + (x == 1 ? "Extra fine slide up " + juce::String (y) : x == 2 ? "Extra fine slide down " + juce::String (y) : "Extra fine slide (X1x up, X2x down)");
        case 'E':
            switch (x)
            {
                case 0x0: return cmd + (y == 0 ? "Filter on (low-pass, 3.3 kHz)" : "Filter off");
                case 0x1: return cmd + "Fine slide up " + juce::String (y);
                case 0x2: return cmd + "Fine slide down " + juce::String (y);
                case 0x3: return cmd + "Glissando control: " + juce::String (y != 0 ? "slides in semitones" : "smooth slides");
                case 0x4: return cmd + "Vibrato waveform " + juce::String (y & 3) + " (0 sine, 1 ramp, 2 square)";
                case 0x5: return cmd + "Fine-tune " + juce::String (y - 8) + "/8 semitone (8 = none)";
                case 0x6: return cmd + (y == 0 ? "Pattern loop: start of the loop" : "Pattern loop: repeat " + juce::String (y) + " times");
                case 0x7: return cmd + "Tremolo waveform " + juce::String (y & 3) + " (0 sine, 1 ramp, 2 square)";
                case 0x8: return cmd + "(not used)";
                case 0x9: return cmd + "Retrigger every " + juce::String (y) + " ticks";
                case 0xA: return cmd + "Fine volume up " + juce::String (y);
                case 0xB: return cmd + "Fine volume down " + juce::String (y);
                case 0xC: return cmd + "Note cut at tick " + juce::String (y);
                case 0xD: return cmd + "Note delay " + juce::String (y) + " ticks";
                case 0xE: return cmd + "Pattern delay: the row plays " + juce::String (y) + " more times";
                default: return cmd + "(not used)";
            }
        default: return cmd + "(unknown command)";
    }
}
} // namespace fxc
using fxc::NoteCmd;
} // namespace tk
