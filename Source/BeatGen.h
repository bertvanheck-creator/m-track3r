#pragma once
#include "TrackerGrid.h"
#include "StyleMenu.h"
#include "Audition.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <memory>
#include <random>

namespace tk
{
constexpr int kBeatVoices = 6; // kick, snare, hi-hat, rim, open hat, clap

// How a style ends a phrase
enum BeatFill { FillRoll, FillRock, FillBreak, FillDrop, FillTrap, FillLatin, FillBlast };

// A drum style: the groove written out per drum as sixteenth steps, one bar (16) or two bars (32), "" = silent.
//   X accent   x normal   o soft   g ghost   . rest   ? optional hit (the knobs decide)
// Snare / rim ghosts (g) follow the Ghost notes knob, optional kicks and snares (?) follow Complexity, every open hat
// follows Open hats, optional claps follow Clap layer. The hi-hat line is the groove at medium density.
// The generator keeps this groove and only decorates it, so every style stays recognisable.
struct BeatStyle
{
    const char* name;
    const char* kick; const char* snare; const char* hat; const char* rim; const char* ohat; const char* clap;
    float swing;      // default swing (0..1)
    bool swing8;      // swing moves the off-beat eighth (shuffle, 0.66 = triplets) instead of the off-beat sixteenths
    bool hatBursts;   // trap style hat rolls (sixteenths, triplets, 32nds)
    int fill;         // BeatFill
    int kit;          // index into beatKits()
    int bpm;          // typical tempo
    const char* category = "";   // the style menu groups the styles by this (and lists them A-Z inside each group)
};

inline const std::vector<BeatStyle>& beatStyles()
{
    static const std::vector<BeatStyle> s = {
        { "House (four on the floor)", "X...x...x...x...", "....X..g....X..g", "..X...Xo..X...Xo", ".......?.......?", "..x...x...x...x.", "....X.......X..?",
          0.0f, false, false, FillRoll, 0, 124, "House & techno" },
        { "Boom bap (hip hop)", "X......x.?x.....X..?...x..x..?..", "....X..g.g..X..g....X..g.g..X.g.", "X.o.x.o.X.o.x.o.", "...?..?..?....?.", "..............................x.", "............?...",
          0.25f, false, false, FillDrop, 3, 90, "Hip hop & trap" },
        { "Trap", "X..?...x..?.....X.....?...xx..?.", "........X...............X......?", "X.x.x.x.X.x.x.x.", "............?..?", "..............................x.", "........X.......",
          0.0f, false, true, FillTrap, 1, 140, "Hip hop & trap" },
        { "Breakbeat", "X.?.......xx....X.x.......x..?..", "....X..g.g..X..g....X..g.g....X.", "X.x.X.x.X.x.X.x.", "..............?.", "......x.......x.", "............?...",
          0.0f, false, false, FillBreak, 2, 135, "Bass & breaks" },
        { "Funk", "X..x......x..?..X.?x..?...x.x...", "....X..g.g..X..g.g..X..g.g..X.g.", "XoxoXoxoXoxoXoxo", "...........?..?.", ".......x.......x", "....?.......?...",
          0.3f, false, false, FillBreak, 2, 105, "Funk, soul & disco" },
        { "Rock", "X.......x.?...?.X.....?.x.x.....", "....X.......X...", "X.x.X.x.X.x.X.x.", "", "..............x.", "",
          0.0f, false, false, FillRock, 2, 120, "Rock, punk & metal" },
        { "Dembow (reggaeton)", "X...x...x...x...", "...X..o....X..o.", "X.x.X.x.X.x.X.x.", "......x.......x.", ".......x.......x", "...X..?....X..?.",
          0.0f, false, false, FillLatin, 1, 95, "Latin & Caribbean" },
        { "Lo-fi hip hop", "X.....?...x..?..X......x..x.....", "....X.......X..g", "X.o.x.o.X.o.x.o.", "...?..?.....?...", "..............x.", "....?.......?...",
          0.45f, false, false, FillDrop, 3, 78, "Hip hop & trap" },
        { "Techno", "X...X...X...X...", "....x..g....x..g", "..Xo..Xo..Xo..Xo", "...?..?....?..?.", "..x...x...x...x.", "....X.......X...",
          0.0f, false, false, FillRoll, 4, 135, "House & techno" },
        { "Drum & bass", "X.........x.....X.....?...x..?..", "....X..g.g..X..g", "X.x.X.x.X.x.X.x.", "..............?.", "......x.......x.", "....?.......?...",
          0.0f, false, false, FillBreak, 0, 172, "Bass & breaks" },
        { "Jungle", "X.x.......xx....X.x.......x.....", "....X..g.g..X..g....X..g.g..g.X.", "X.x.X.x.X.x.X.x.", "...?.......?..?.", "......x.......x.", "....?...........",
          0.1f, false, true, FillBreak, 2, 165, "Bass & breaks" },
        { "UK garage (2-step)", "X..?......x..?..X.....?...x..?..", "....X..g....X..g", "x.Xo..Xox.Xo..Xo", "..?...........?.", "......x.......x.", "....X.......X...",
          0.35f, false, false, FillDrop, 0, 132, "Bass & breaks" },
        { "Disco", "X...x...x...x...", "....X.......X...", "xoXoxoXoxoXoxoXo", ".......?.......?", "..x...x...x...x.", "....X..?....X...",
          0.0f, false, false, FillRock, 2, 118, "Funk, soul & disco" },
        { "Reggae (one drop)", "........X.......", "........o.....g.", "o.X.o.Xoo.X.o.Xo", "...?....X..?....", "..............x.", "",
          0.35f, false, false, FillLatin, 2, 75, "Latin & Caribbean" },
        { "Latin (son clave)", "X.....?.x.....?.", "....g.....g.X...", "X.x.X.x.X.x.X.x.", "X..X..X...X.X...", "..............x.", "",
          0.1f, false, false, FillLatin, 2, 130, "Latin & Caribbean" },
        { "Afro house", "X...x...x...x...", ".......g....X..g", "o.Xoo.Xoo.Xoo.Xo", "...x..x...x...x.", "..x.......x.....", "....X..?....X..?",
          0.25f, false, false, FillLatin, 0, 122, "World music" },
        { "Amapiano", "X..?....x.?...?.", "....X.......X...", "XoxoXoxoXoxoXoxo", "...x..x...?x..x.", "..............x.", "....?.......X...",
          0.3f, false, false, FillLatin, 1, 112, "World music" },
        { "Drill", "X......?..x...?.X..?..x...?.....", "........X......g............X...", "X..x..x.X..x..x.", "...?........?...", "..............x.", "........X...................X...",
          0.0f, false, true, FillTrap, 1, 142, "Hip hop & trap" },
        { "Dubstep (half-time)", "X.........?.....X.....?...?..?..", "........X.......", "X...x.o.X...x.o.", "..............?.", "............x...", "........X.......",
          0.0f, false, false, FillTrap, 1, 140, "Bass & breaks" },
        { "Jersey club", "X..?x...x..x..x.", "....X.......X...", "X.x.x.x.X.x.x.x.", "..?............?", "...............x", "....X.......X...",
          0.0f, false, false, FillTrap, 1, 140, "Bass & breaks" },
        { "80s pop / synthwave", "X.......x.?...?.", "....X.......X...", "XoxoXoxoXoxoXoxo", "......?.........", "..............x.", "....X.......X...",
          0.0f, false, false, FillRock, 0, 105, "Pop, synth & electro" },
        { "Metal (double kick)", "X.x.x.x.X.x.x.x.X.x.x.x.X.x.xxxx", "....X.......X...", "X.x.X.x.X.x.X.x.", "", "x...............", "",
          0.0f, false, false, FillBlast, 4, 180, "Rock, punk & metal" },
        { "Punk", "X.x...?.x.x...?.", "....X.......X...", "X.X.X.X.X.X.X.X.", "", "x...............", "",
          0.0f, false, false, FillRock, 2, 170, "Rock, punk & metal" },
        { "Soul / Motown", "X.....?...x.....", "....X.......X..g", "X.x.X.x.X.x.X.x.", ".......?......?.", "..............x.", "....X.......X...",
          0.15f, false, false, FillRock, 2, 110, "Funk, soul & disco" },
        { "Electro", "X..?..x...x..?..", "....X.......X...", "X.xoX.x.X.xoX.xo", "......x.......x.", "..............x.", "....X.......X...",
          0.0f, false, false, FillRoll, 1, 128, "Pop, synth & electro" },
        { "Trance", "X...x...x...x...", "....X.......X...", "..X.o.X...X.o.Xo", "...............?", "..x...x...x...x.", "....X.......X...",
          0.0f, false, false, FillRoll, 0, 138, "Trance & hard dance" },
        { "Ballad", "X.....x...?.....", "....X.......X...", "x.o.x.o.x.o.x.o.", "....?.......?...", "..............x.", "",
          0.0f, false, false, FillRock, 2, 70, "Pop, synth & electro" },
        { "Blues shuffle", "X.......x.?.....", "....X.g.....X.g.", "X.x.X.x.X.x.X.x.", "", "..............x.", "",
          0.66f, true, false, FillRock, 2, 90, "Jazz & blues" },
        { "Neo-soul / Dilla", "X......x..?..?..", "....X.......X..g", "X.o.x.oox.o.x.oo", "...?.....?......", "..............x.", "............?...",
          0.55f, false, false, FillDrop, 3, 88, "Funk, soul & disco" },
        { "Big beat", "X.........x..?..X.x....x..x.....", "....X..g....X..g", "X.x.X.x.X.x.X.x.", "..............?.", "......x.......x.", "....X.......X...",
          0.0f, false, false, FillBreak, 0, 118, "Bass & breaks" },
        { "Blast beat (extreme metal)", "X.x.x.x.X.x.x.x.", ".x.x.x.x.x.x.x.x", "X.x.x.x.X.x.x.x.", "", "x...............", "",
          0.0f, false, false, FillBlast, 4, 200, "Rock, punk & metal" },
        { "Doom / sludge", "X.....x...?.....", "....X.......X...", "X...x...X...x...", "", "x...............", "",
          0.0f, false, false, FillRock, 2, 66, "Rock, punk & metal" },
        { "Industrial / EBM", "X...x.?.x...x.?.", "....X.......X...", "X.x.X.x.X.x.X.x.", "..?.......?.....", "..............x.", "....X.......X...",
          0.0f, false, false, FillRoll, 4, 128, "Trance & hard dance" },
        { "Dub techno", "X...x...x...x...", "............g...", "..x...x...x...x.", "...?...?..?...?.", "......x.......x.", "............?...",
          0.2f, false, false, FillDrop, 0, 118, "House & techno" },
        { "Psytrance", "X...X...X...X...", "....x.......x...", ".oXo.oXo.oXo.oXo", "...............?", "..x...x...x...x.", "....?.......?...",
          0.0f, false, false, FillRoll, 0, 145, "Trance & hard dance" },
        { "Gabber / hardcore", "X...X...X...X.?.", "....X.......X...", "x.X.x.X.x.X.x.X.", "...............?", "..............x.", "....X.......X...",
          0.0f, false, false, FillRoll, 4, 180, "Trance & hard dance" },
        { "Breakcore", "X.x...?...xx.?..X..x..x...x..?.?", "....X..g.gX.g.Xg.g..X.X..g..X.xx", "XoxoXoxoXoxoXoxo", "...?.........?..", "......x.......x.", ".?..X....?..X...",
          0.0f, false, true, FillBlast, 0, 190, "Bass & breaks" },
        { "IDM / glitch", "X....?.?..x..?..X..?...?.?.x...?", "....X.?..g..X.g...g.X....?...X.g", "X.xo..xoX..ox.xo", ".?.?...?...?.?..", ".....x.......x..", "..?......?.....?",
          0.2f, false, true, FillBreak, 3, 140, "Bass & breaks" },
        { "Motorik (krautrock)", "X...x.x.X...x.x.", "....X.......X...", "X.x.X.x.X.x.X.x.", "", "..............x.", "",
          0.0f, false, false, FillRock, 2, 140, "Rock, punk & metal" },
        { "Jazz swing", "o.......o.....?.", "......g...?...g.", "X...X.x.X...X.x.", "....x.......x...", "", "",
          0.66f, true, false, FillRock, 2, 140, "Jazz & blues" },
        { "Bossa nova", "X.....x.X.....x.", "....g.......g...", "x.x.x.x.x.x.x.x.", "X..X..X...X..X..", "", "",
          0.0f, false, false, FillLatin, 2, 130, "Latin & Caribbean" },
        { "Afrobeat", "X..x......x..?..", "....X..g.g..X.g.", "X.xoX.xoX.xoX.xo", "..x..x....x..x..", "......x.......x.", "",
          0.2f, false, false, FillBreak, 2, 110, "World music" },
        { "Footwork / juke", "X..x..x.x..x..x.", "............X...", "..x...x...x...x.", "....?.....?..?..", "..............x.", "....X.......X...",
          0.0f, false, true, FillTrap, 1, 160, "Bass & breaks" },
        { "Hardstyle", "X...X...X...X...", "....x.......x...", "..X...X...X...X.", "...............?", "..x...x...x...x.", "....X.......X...",
          0.0f, false, false, FillRoll, 4, 150, "Trance & hard dance" },
        { "Phonk", "X..?..x...x.....", "....X.......X...", "X.x.X.x.X.x.X.x.", "X..x..x.x..x.x..", "..............x.", "....X.......X...",
          0.0f, false, true, FillTrap, 1, 130, "Hip hop & trap" },
        // ---- 2024-2026 ----
        { "Afrobeats (modern)", "X.....x...x.?...", "....X.......X..g", "xoxoxoxoxoxoxoxo", "x..x..x.x..x..x.", "..............x.", "....?.......?...",
          0.25f, false, false, FillLatin, 1, 102, "World music" },
        { "Baile funk (tamborzao)", "X..x..x..x..x.x.", "....X.......X...", "x.x.x.x.x.x.x.x.", "......x.......x.", "..............x.", "....?.......?...",
          0.0f, false, false, FillLatin, 1, 130, "Latin & Caribbean" },
        { "Hyperpop", "X...X...X..?X.?.", "....X.......X...", "x.x.x.x.x.x.x.xx", "..?...?...?...?.", "..x.......x.....", "....X.......X...",
          0.0f, false, true, FillTrap, 4, 160, "Pop, synth & electro" },
        { "Drift phonk", "X..x...?x.x.....", "........X.......", "x.x.x.x.x.x.x.x.", "X.x..x.x.x..x...", "..............x.", "........X.......",
          0.0f, false, true, FillTrap, 1, 140, "Hip hop & trap" },
        { "Rage", "X..x..x...x..?x.", "........X.......", "x.x.x.x.x.x.x.x.", "..?...?...?...?.", "..............x.", "........X.......",
          0.0f, false, true, FillTrap, 4, 150, "Hip hop & trap" },
        { "Plugg / pluggnb", "X.....?...x...?.", "........X.......", "x.o.x.o.x.o.x.o.", "...?........?...", "......x.........", "........X.......",
          0.15f, false, true, FillDrop, 1, 140, "Hip hop & trap" },
        { "Tech house", "X...x...x...x...", "....?.......?...", "o.xoo.xoo.xoo.xo", "..x..x...x..x...", "..x...x...x...x.", "....X.......X...",
          0.2f, false, false, FillRoll, 0, 126, "House & techno" },
        { "Melodic techno", "X...X...X...X...", "....g.......g...", "xoxoxoxoxoxoxoxo", ".x...x...x...x..", "..x...x...x...x.", "....x.......x...",
          0.0f, false, false, FillRoll, 0, 124, "House & techno" },
        { "Speed garage (4x4)", "X...X...X...X...", "....X..g....X..g", "x.xox.xox.xox.xo", "..?...?...?...?.", "...x.......x....", "....X.......X...",
          0.4f, false, false, FillDrop, 0, 132, "Bass & breaks" },
        { "Hard techno", "X...X...X...X...", "....x.......x...", "xxxxxxxxxxxxxxxx", "...x...x...x...x", "..x...x...x...x.", "....X.......X...",
          0.0f, false, false, FillRoll, 4, 150, "House & techno" },
        { "Liquid drum & bass", "X.........x.?...X........?x.....", "....X..g...gX..g", "x.xox.xox.xox.xo", "..?...?...?...?.", "......x.......x.", "",
          0.25f, false, false, FillBreak, 0, 174, "Bass & breaks" },
        { "Minimal pop (bedroom)", "X.......x.?.....", "....?.......?...", "..x...x...x...x.", "....x.......x...", "", "",
          0.1f, false, false, FillDrop, 1, 105, "Pop, synth & electro" },
        // ---- more old and new styles ----
        { "Rock 'n' roll (50s shuffle)", "X.....x.X.......", "....X.......X...", "X.x.X.x.X.x.X.x.", "", "", "",
          0.66f, true, false, FillRock, 2, 150, "Rock, punk & metal" },
        { "Merseybeat (60s beat)", "X.......X.x.....", "....X.......X...", "X.X.X.X.X.X.X.X.", "..x...x...x...x.", "", "",
          0.0f, false, false, FillRock, 2, 132, "Rock, punk & metal" },
        { "Surf rock", "X.....x.X.....x.", "....X.......X...", "x.x.x.x.x.x.x.x.", "..............x.", "", "",
          0.0f, false, false, FillRock, 2, 160, "Rock, punk & metal" },
        { "Hard rock (driving)", "X.......X.X.....", "....X.......X...", "X.x.x.x.X.x.x.x.", "", "..?...?...?...?.", "",
          0.0f, false, false, FillRock, 2, 125, "Rock, punk & metal" },
        { "Alt rock / grunge", "X.....x.X..x....", "....X.......X...", "x.x.x.x.x.x.x.x.", "", "..?...?...?...?.", "",
          0.0f, false, false, FillRock, 2, 110, "Rock, punk & metal" },
        { "Dance-punk (disco rock)", "X...X...X...X...", "....X.......X...", "X.X.X.X.X.X.X.X.", "..x...x...x...x.", "..x...x...x...x.", "",
          0.0f, false, false, FillRock, 2, 120, "Rock, punk & metal" },
        { "Post-punk", "X.x...x.X.x...x.", "....X.......X...", "x.x.x.x.x.x.x.x.", "...?.......?....", "", "",
          0.0f, false, false, FillRock, 2, 145, "Rock, punk & metal" },
        { "Pop punk", "X.x.....X.x.....", "....X.......X...", "x.x.x.x.x.x.x.x.", "", "..?...?...?...?.", "",
          0.0f, false, false, FillRock, 2, 175, "Rock, punk & metal" },
        { "Skank beat (hardcore punk)", "X...X...X...X...", "..x...x...x...x.", "X.x.X.x.X.x.X.x.", "", "", "",
          0.0f, false, false, FillRock, 2, 190, "Rock, punk & metal" },
        { "Ska (two-tone)", "X.......X.......", "....X.......X...", "..X...X...X...X.", "", "", "",
          0.0f, false, false, FillRock, 2, 150, "Latin & Caribbean" },
        { "Reggae (steppers)", "X...X...X...X...", "", "o.X.o.X.o.X.o.X.", "........x.......", "..?...?...?...?.", "",
          0.3f, false, false, FillLatin, 2, 80, "Latin & Caribbean" },
        { "Samba", "o...X...o...X...", "o.xoo.xoo.xoo.xo", "x.x.x.x.x.x.x.x.", "x..x.x.xx.x.x.x.", "", "",
          0.1f, false, false, FillLatin, 2, 100, "Latin & Caribbean" },
        { "Moombahton", "X...X...X...X...", "...X..x....X..x.", "x.x.x.x.x.x.x.x.", "", "", "",
          0.0f, false, false, FillLatin, 1, 108, "Latin & Caribbean" },
        { "Northern soul (stomper)", "X.x.....X.......", "....X.......X...", "X.X.X.X.X.X.X.X.", "", "", "....X.......X...",
          0.0f, false, false, FillRock, 2, 125, "Funk, soul & disco" },
        { "Funky drummer (breakbeat funk)", "X.x.......x.x...", "....X..g.g..X..g", "XxxxXxxxXxxxXxxx", "", "......?.......?.", "",
          0.15f, false, false, FillBreak, 2, 100, "Funk, soul & disco" },
        { "Boogie (80s funk)", "X..x..x...x..x..", "....X.......X...", "x.xox.xox.xox.xo", "..x.......x.....", "......x.......x.", "....X.......X...",
          0.1f, false, false, FillRoll, 0, 112, "Funk, soul & disco" },
        { "New jack swing", "X..x..x...x.x...", "....X.......X..g", "x.x.x.x.x.x.x.x.", "...?...?...?...?", "", "....X.......X...",
          0.45f, false, false, FillBreak, 0, 100, "Funk, soul & disco" },
        { "Slow jam (R&B 808)", "X.....?...x.?...", "....X.......X...", "x.o.x.o.xooox.o.", "", "", "",
          0.2f, false, false, FillDrop, 1, 68, "Funk, soul & disco" },
        { "Nu-disco", "X...X...X...X...", "", "..X...X...X...X.", "x.x.x.x.x.x.x.x.", "", "....X.......X...",
          0.1f, false, false, FillRoll, 0, 116, "Funk, soul & disco" },
        { "Second line (New Orleans)", "X..x..x.X.......", "....X.x..x..X.xx", "x.x.x.x.x.x.x.x.", "...x..x....x..x.", "", "",
          0.25f, false, false, FillBreak, 2, 100, "Jazz & blues" },
        { "Jazz brushes (ballad)", "o.......o.......", "....g.....?.g...", "o.x.o.x.o.x.o.x.", "....x.......x...", "", "",
          0.66f, true, false, FillRock, 2, 66, "Jazz & blues" },
        { "G-funk", "X..x..?...x.....", "....X.......X...", "x.o.x.o.x.o.x.o.", "......?.......?.", "", "....X.......X...",
          0.3f, false, false, FillDrop, 1, 92, "Hip hop & trap" },
        { "Jazz rap", "X.....x..x.x....", "....X.......X..g", "x.o.x.o.x.o.x.o.", "...?.....?......", "", "",
          0.3f, false, false, FillDrop, 3, 92, "Hip hop & trap" },
        { "Trip hop (Bristol)", "X.....x...x.....", "....X.......X...", "x...x...x...x...", "..?...?....?..?.", ".......?.......?", "",
          0.2f, false, false, FillDrop, 3, 82, "Hip hop & trap" },
        { "Crunk (Dirty South)", "X..x....X.x.....", "....X.......X...", "x.x.x.x.x.x.x.x.", "", "", "....X.......X...",
          0.0f, false, false, FillTrap, 1, 80, "Hip hop & trap" },
        { "UK drill", "X..x..x.....x...", "........X.......", "x.x.x.x.x.x.x.x.", "...?........?...", "", "........X.......",
          0.0f, false, true, FillTrap, 1, 142, "Hip hop & trap" },
        { "Cloud rap", "X.......x.x.....", "........X.......", "x.x.x.x.x.x.x.x.", "", "", "........X.......",
          0.1f, false, true, FillDrop, 1, 140, "Hip hop & trap" },
        { "Deep house", "X...x...x...x...", "....?.......?...", "x.o.x.o.x.o.x.o.", "...x...x...x...x", "..x...x...x...x.", "....X.......X...",
          0.2f, false, false, FillRoll, 0, 122, "House & techno" },
        { "Big room / progressive house", "X...X...X...X...", "....X.......X...", "x.x.x.x.x.x.x.x.", "", "..X...X...X...X.", "....X.......X...",
          0.0f, false, false, FillRoll, 0, 128, "House & techno" },
        { "Tropical house", "X.....x.X.......", "....X.......X...", "x.x.x.x.x.x.x.x.", "..x...x...x...x.", "", "....X.......X...",
          0.1f, false, false, FillDrop, 0, 100, "House & techno" },
        { "Minimal techno", "X...X...X...X...", "", "..x...x...x...x.", ".x...x.x..x...x.", "......x.......x.", "....x.......x...",
          0.1f, false, false, FillDrop, 0, 125, "House & techno" },
        { "Detroit techno", "X...X...X...X...", "", "x.xox.xox.xox.xo", "", "..x...x...x...x.", "....X.......X...",
          0.0f, false, false, FillRoll, 0, 130, "House & techno" },
        { "Berlin techno (rumble)", "X..?X..?X..?X..?", "", "..x...x...x...x.", "...x...x...x...x", "", "....x.......x...",
          0.0f, false, false, FillRoll, 4, 138, "House & techno" },
        { "Eurodance (90s)", "X...X...X...X...", "....X.......X.x.", "x.x.x.x.x.x.x.x.", "", "..x...x...x...x.", "....X.......X...",
          0.0f, false, false, FillRoll, 0, 140, "Pop, synth & electro" },
        { "Italo disco", "X...X...X...X...", "....X.......X...", "x.xxx.xxx.xxx.xx", "...x...x...x...x", "", "",
          0.0f, false, false, FillRoll, 0, 118, "Pop, synth & electro" },
        { "Future bass", "X.....x...x.....", "........X.......", "x.x.x.x.x.x.x.x.", "", "", "........X.......",
          0.0f, false, true, FillTrap, 1, 150, "Bass & breaks" },
        { "Neurofunk", "X.........x.....", "....X.......X...", "x.x.xxx.x.x.xxx.", "...?..?....?..?.", "", "",
          0.0f, false, false, FillBreak, 4, 174, "Bass & breaks" },
    };
    return s;
}

// The styles by category (A-Z), A-Z inside each category: what the style menu shows
inline const std::vector<StyleGroup>& beatStyleGroups()
{
    static const std::vector<StyleGroup> g = groupStyles ((int) beatStyles().size(),
        [] (int i) { return juce::String (beatStyles()[(size_t) i].name); }, [] (int i) { return juce::String (beatStyles()[(size_t) i].category); });
    return g;
}

// Drum kits the generator can use (see genDrum in Song.cpp) and the one each style sounds best with
inline const char* const* beatKits() { static const char* k[] = { "909", "808", "acoustic", "lofi", "hard" }; return k; }
inline const char* styleKit (int style)
{
    return beatKits()[juce::jlimit (0, 4, beatStyles()[(size_t) juce::jlimit (0, (int) beatStyles().size() - 1, style)].kit)];
}

// The style is written for its own typical tempo. When the song runs a power of two faster, the notes are spread over
// that many more rows, so a house beat on a 240 BPM grid still feels like 120 BPM (and so on). 1 = no change.
inline int beatTimeScale (int style, float songBpm)
{
    if (songBpm <= 0.0f) return 1;
    const float sb = (float) beatStyles()[(size_t) juce::jlimit (0, (int) beatStyles().size() - 1, style)].bpm;
    return juce::jlimit (1, 16, 1 << juce::jmax (0, (int) std::lround (std::log2 (songBpm / sb))));
}

struct BeatParams
{
    float bpm = 0.0f;        // song tempo the beat is written for (0 = take the style's tempo as is)
    int style = 0;
    int kit = 0;             // 0 = by style, 1.. = beatKits()[kit - 1]
    int voices = 4;          // sound tracks used: 4 = kick, snare, hat, rim; 5 adds open hat; 6 adds clap
    float density = 0.5f;    // hi-hat grid
    float variety = 0.4f;    // how much bars differ
    float complexity = 0.4f; // syncopated kicks, busier fills
    float swing = 0.0f;      // delays the off-beat sixteenths (or the off-beat eighth in shuffle styles)
    float ghost = 0.5f;      // ghost notes and extra rim hits
    float fills = 0.4f;      // how often a bar ends in a fill
    float humanize = 0.35f;  // velocity and timing looseness
    float accent = 0.5f;     // dynamic range between strong and weak hits
    float rolls = 0.15f;     // hi-hat rolls
    float openHats = 0.6f;   // open hat hits (5+ tracks)
    float claps = 0.6f;      // clap layer (6 tracks)
    float breaks = 0.15f;    // bars where the kick drops out before a phrase ends
    unsigned seed = 1;
};

// Writes kick, snare, hi-hat, rim (+ open hat, clap with 5/6 voices) into the given lanes (replacing what was there).
inline void generateBeat (Pattern& p, const std::array<int, kBeatVoices>& lanes, const std::array<int, kBeatVoices>& inst, int lpb, int ticks, const BeatParams& bp)
{
    std::mt19937 rng (bp.seed);
    auto rnd = [&] { return std::uniform_real_distribution<float> (0.0f, 1.0f) (rng); };
    auto chance = [&] (float pr) { return rnd() < pr; };
    const auto& st = beatStyles()[(size_t) juce::jlimit (0, (int) beatStyles().size() - 1, bp.style)];
    const float c = bp.complexity, v = bp.variety, d = bp.density, gh = bp.ghost;
    const int nv = juce::jlimit (4, kBeatVoices, bp.voices);
    lpb = juce::jmax (1, lpb);
    ticks = juce::jmax (1, ticks);
    const int scale = beatTimeScale (bp.style, bp.bpm);
    const double stepRows = scale * lpb / 4.0;                 // rows one sixteenth step of the style occupies
    const int bar = (int) std::lround (16 * stepRows);
    auto row = [&] (int b, int step) { return b * bar + (int) std::lround (step * stepRows); };
    enum { K, S, H, R, O, C };

    for (int vi = 0; vi < nv; ++vi)
        for (int r = 0; r < p.numRows; ++r) p.at (r, lanes[(size_t) vi]) = Cell();

    // swing in ticks (may span rows): the off-beat sixteenths move up to half a step, the off-beat eighth of a shuffle up to a whole step
    const int swingTicks = bp.swing > 0.04f ? juce::jmax (1, (int) std::lround (bp.swing * ticks * stepRows * (st.swing8 ? 1.0 : 0.5))) : 0;
    const int maxLate = juce::jmax (1, (int) std::lround (ticks * stepRows / 3.0));
    // The feel: every step of every drum has its own small, fixed push in loudness and timing, so the groove repeats from bar to bar
    // the way a drummer's does (a new random push on every hit sounds sloppy instead).
    std::array<std::array<int, 16>, kBeatVoices> feelVel {}, feelLate {};
    for (size_t vi = 0; vi < (size_t) kBeatVoices; ++vi)
        for (size_t s = 0; s < 16; ++s)
        {
            feelVel[vi][s] = (int) std::lround ((rnd() - 0.5f) * 16.0f * bp.humanize);
            if (ticks >= 3 && st.bpm < 150 && bp.humanize > 0.3f && vi != (size_t) K && chance ((bp.humanize - 0.3f) * 0.7f)) feelLate[vi][s] = 1 + (int) (rnd() * (float) maxLate);
        }
    if (ticks >= 3 && st.bpm < 125 && bp.humanize > 0.2f && ! st.swing8)   // slow and mid-tempo grooves lay the backbeat back a little
        for (size_t s : { (size_t) 4, (size_t) 12 })
            feelLate[S][s] = feelLate[C][s] = juce::jmax (1, (int) std::lround ((bp.humanize - 0.1f) * 0.6f * (float) maxLate));
    auto write = [&] (int voice, int r, int delay, int vel) -> Cell*
    {
        r += delay / ticks; delay %= ticks;                     // a delay longer than a row moves the note to a later row
        if (r < 0 || r >= p.numRows) return nullptr;
        auto& cell = p.at (r, lanes[(size_t) voice]);
        cell = Cell();
        cell.note = 60;
        cell.inst = inst[(size_t) voice];
        cell.vol = juce::jlimit (16, 128, vel);
        if (delay > 0) fxc::setDelay (cell, delay);
        return &cell;
    };
    // a hit on a sixteenth step; loose = it swings and may be played a little late
    auto put = [&] (int voice, int b, int step, int vel, bool loose = true) -> Cell*
    {
        if (voice >= nv || step < 0 || step > 15) return nullptr;
        int delay = 0;
        if (loose && swingTicks > 0 && (st.swing8 ? step % 4 == 2 : step % 2 == 1)) delay = swingTicks;
        else if (loose) delay = feelLate[(size_t) voice][(size_t) step];
        return write (voice, row (b, step), delay, vel + feelVel[(size_t) voice][(size_t) step]);
    };
    // a hit between the steps (triplets, 32nds): placed with a note delay
    auto putAt = [&] (int voice, int b, double pos, int vel)
    {
        if (voice >= nv || pos < 0.0 || pos >= 16.0) return;
        const int t = (int) std::lround (pos * stepRows * ticks);
        write (voice, b * bar + t / ticks, t % ticks, vel);
    };
    // loose velocities, and the accent knob stretches the gap between strong and weak hits
    auto human = [&] (int vel) { return 80 + (int) std::lround ((float) (vel - 80) * (0.3f + 1.4f * bp.accent)) + (int) std::lround ((rnd() - 0.5f) * 10.0f * bp.humanize); };
    auto level = [] (char ch, int acc, int nrm, int soft, int ghost) { return ch == 'X' ? acc : ch == 'x' ? nrm : ch == 'o' ? soft : ghost; };

    const char* const src[kBeatVoices] = { st.kick, st.snare, st.hat, st.rim, st.ohat, st.clap };
    bool twoBars = false;
    for (auto* s : src) twoBars = twoBars || std::strlen (s) > 16;

    // Two versions of the groove (A, B) with the optional hits decided; the song picks between them, so it repeats instead of drifting.
    struct Var { std::array<std::array<char, 32>, kBeatVoices> hit; std::vector<std::pair<int, int>> burst; };
    auto makeVar = [&] (const Var* from)
    {
        Var out;
        for (int vi = 0; vi < kBeatVoices; ++vi)
        {
            const int len = (int) std::strlen (src[vi]);
            for (int i = 0; i < 32; ++i)
            {
                char& dst = out.hit[(size_t) vi][(size_t) i];
                if (len <= 16 && i >= 16) { dst = out.hit[(size_t) vi][(size_t) (i - 16)]; continue; }   // a one-bar line repeats exactly
                const char ch = len > 0 ? src[vi][i % len] : '.';
                const bool optional = vi != H && ch != '.' && (ch == '?' || ch == 'g' || vi == O);
                if (! optional) { dst = ch == '?' ? '.' : ch; continue; }
                float pr = 0.0f, flip = 0.0f;
                switch (vi)
                {
                    case K: pr = c < 0.02f ? 0.0f : 0.1f + 0.5f * c; flip = 0.15f + 0.35f * v; break;
                    case S: pr = ch == 'g' ? (gh < 0.02f ? 0.0f : 0.1f + 0.75f * gh * (0.5f + d)) : (c < 0.02f ? 0.0f : 0.1f + 0.5f * c); flip = 0.15f + 0.35f * v; break;
                    case R: pr = gh < 0.02f ? 0.0f : 0.1f + 0.6f * gh; flip = 0.15f + 0.3f * v; break;
                    case O: pr = bp.openHats < 0.02f ? 0.0f : 0.1f + 0.9f * bp.openHats; flip = 0.1f + 0.3f * v; break;
                    default: pr = bp.claps < 0.02f ? 0.0f : 0.1f + 0.7f * bp.claps * (0.4f + c); flip = 0.1f + 0.3f * v; break;
                }
                if (vi == K) { const int sl = (int) std::strlen (src[S]); if (sl > 0 && src[S][i % sl] == 'X') pr = 0.0f; }   // no extra kick under a snare accent
                const char on = ch == '?' ? (vi == R ? 'o' : 'x') : ch;
                bool present;
                if (from == nullptr) present = chance (pr);
                else { present = from->hit[(size_t) vi][(size_t) i] != '.'; if (chance (flip)) present = ! present; }
                dst = present && pr > 0.0f ? on : '.';
            }
        }
        if (from != nullptr) { out.burst = from->burst; return out; }
        // hat rolls: on the off-beats before beat 3 and before the bar line, trap styles also inside the bar
        const float rollP = juce::jlimit (0.0f, 0.95f, (st.hatBursts ? 0.15f + 0.7f * c : 0.0f) + 0.6f * bp.rolls);
        for (int s : { 6, 14, 2, 10 })
        {
            if (! chance ((s == 6 || s == 14) ? rollP : (st.hatBursts ? rollP * 0.35f : 0.0f))) continue;
            int kind = 0;                                        // 0 = sixteenths, 1 = triplets, 2 = 32nds
            if (st.hatBursts)
            {
                const float r = rnd();
                if (r > 0.7f && (stepRows >= 2.0 || (ticks % 2 == 0 && s < 14))) kind = 2;
                else if (r > 0.4f && ticks >= 3) kind = 1;
            }
            out.burst.push_back ({ s, kind });
        }
        return out;
    };
    const Var A = makeVar (nullptr);
    const Var B = makeVar (&A);

    // hi-hat groove by density: sparse keeps the strong hits, dense fills the gaps with quiet sixteenths
    std::array<char, 32> hat {};
    {
        const auto& h = A.hit[H];
        bool hasSoft = false, hasAcc = false, hasNrm = false, eighths = false;
        for (int i = 0; i < 32; ++i)
        {
            hasSoft = hasSoft || h[(size_t) i] == 'o' || h[(size_t) i] == 'g';
            hasAcc = hasAcc || h[(size_t) i] == 'X';
            hasNrm = hasNrm || h[(size_t) i] == 'x';
            eighths = eighths || (h[(size_t) i] != '.' && i % 4 != 0);
        }
        for (int i = 0; i < 32; ++i)
        {
            char ch = h[(size_t) i];
            if (d < 0.25f)
            {
                if (hasSoft) { if (ch == 'o' || ch == 'g') ch = '.'; }
                else if (hasAcc && hasNrm && ch == 'x') ch = '.';
            }
            else if (d > 0.7f && ch == '.')
            {
                if (! eighths) { if (i % 4 == 2) ch = 'o'; }           // quarters become eighths
                else if (! st.swing8) ch = 'g';                        // everything else becomes sixteenths
            }
            hat[(size_t) i] = ch;
        }
    }
    bool hatFlat = true;   // the style writes all its hats at one level
    { char first = 0; for (const char* q = st.hat; *q != 0; ++q) if (*q != '.') { if (first == 0) first = *q; else if (*q != first) hatFlat = false; } }

    // fills: what kick, snare and rim play in the second half of the bar (a short fill uses the last beat only)
    struct FillT { const char* k[4]; const char* s[4]; const char* r[4]; };   // two plain and two busy versions of each
    static const FillT fillTab[] = {
        /* roll  */ { { "........", "x.......", "x...x...", "x...x..." }, { "o.o.x.xX", "....xxxX", "ooooxxxX", "xx.xx.xX" }, { "........", "........", "........", "........" } },
        /* rock  */ { { "......x.", "x...x...", "...x..x.", "x..x..x." }, { "..x.XX.X", "..xx..XX", "x.xxXX.X", ".xx.xXXX" }, { "........", "........", "........", "........" } },
        /* break */ { { ".x...x..", "x....x..", "x..x.x..", "x.x..x.." }, { "..g.x.gX", "..x..gxX", ".gx.xgxX", ".g.xg.xX" }, { "........", "........", "......x.", "...x...." } },
        /* drop  */ { { "x.......", "x.....x.", "x..x....", "x...x..." }, { "......gX", ".......X", "....x.gX", "..g...xX" }, { "........", "........", "........", "........" } },
        /* trap  */ { { "x.....x.", "x...x...", "x..x..x.", "x.x...x." }, { "....x.xX", "......xX", "x.x.xxxX", "..x.x.xX" }, { "........", "........", "........", "........" } },
        /* latin */ { { "........", "x.......", "x.......", "x...x..." }, { ".......X", "......xX", "...x..xX", "..x...xX" }, { "x.xx.x.x", "x..x..x.", "xxx.xx.x", "x.xx.xx." } },
        /* blast */ { { "xxxxxxxx", "xxxxxxxx", "xxxxxxxx", "xxxxxxxx" }, { "x.x.xxxX", "xxxx.xxX", "xxxxxxxX", "xxxxxxXX" }, { "........", "........", "........", "........" } },
    };
    const int ft = juce::jlimit (0, (int) FillBlast, st.fill);
    const bool ramped = ft == FillRoll || ft == FillTrap || ft == FillBlast;

    const int numBars = (p.numRows + bar - 1) / bar;
    const int unitLen = twoBars ? 2 : 1;
    const auto phraseEnd = [&] (int b) { return b > 0 && (b % 4 == 3 || (numBars < 4 && b == numBars - 1)); };   // a short pattern still gets its fill
    bool useB = false, afterFill = false;
    const bool bAlso = chance (0.6f * v);
    int fillAlt = chance (0.5f) ? 1 : 0;
    for (int b = 0; b < numBars; ++b)
    {
        if (b % unitLen == 0) { const int u = (b / unitLen) % 4; useB = v > 0.05f && (u == 3 || (u == 1 && bAlso)); }   // A A A B, or A B A B
        const Var& bb = useB ? B : A;
        const int o = (b % 2) * 16;
        const bool brk = phraseEnd (b) && bp.breaks > 0.02f && chance (0.1f + 0.7f * bp.breaks);
        const bool fill = brk || (phraseEnd (b) && bp.fills > 0.05f && (b % 8 == 7 || b % 4 != 3 || chance (0.2f + 0.8f * bp.fills)));
        const int fillFrom = ((b % 8 == 7 && bp.fills > 0.5f) || brk) ? 8 : 12; // a longer fill every eighth bar when fills are frequent
        const bool crash = afterFill && nv > O;                  // an open hat marks the bar after a fill
        auto isOpen = [&] (int s) { return nv > O && ((s == 0 && crash) || (bb.hit[O][(size_t) (o + s)] != '.' && ! (fill && s >= fillFrom + 2))); };

        for (int s = 0; s < 16; ++s)
        {
            const bool inFill = fill && s >= fillFrom;
            const size_t i = (size_t) (o + s);
            // kick (a break bar loses it before the fill)
            if (const char ch = bb.hit[K][i]; ch != '.' && ! inFill && ! (brk && s > 0)) put (K, b, s, human (level (ch, 122, 108 - (s % 4 ? 8 : 0), 92, 74) + (s == 0 && afterFill ? 6 : 0) - (s < 15 && ch != 'X' && bb.hit[K][i + 1] != '.' ? 14 : 0)));   // the first of two quick kicks is the softer one
            // snare, rim, clap
            if (const char ch = bb.hit[S][i]; ch != '.' && ! inFill) put (S, b, s, human (level (ch, 116, 104, 86, 44 + (int) (rnd() * 14))));
            if (const char ch = bb.hit[R][i]; ch != '.' && ! inFill) put (R, b, s, human (level (ch, 100, 90, 72, 54)));
            if (const char ch = bb.hit[C][i]; ch != '.' && ! inFill) put (C, b, s, human (level (ch, 108, 98, 80, 60)));
            // open hat (it replaces the closed hat on that step)
            if (s == 0 && crash) put (O, b, 0, human (116), false);
            else if (isOpen (s)) put (O, b, s, human (level (bb.hit[O][i], 104, 92, 78, 64)));
            // closed hat
            if (isOpen (s)) continue;
            if (inFill && ft == FillTrap) { put (H, b, s, human (60 + (s - fillFrom) * 40 / juce::jmax (1, 15 - fillFrom)), false); continue; }   // the hats roll into the bar line
            if (inFill && (ft == FillDrop || (b % 8 == 7 && s >= fillFrom + 2))) continue;
            const char ch = hat[i];
            if (ch == '.') continue;
            if ((ch == 'o' || ch == 'g') && chance (0.18f * v)) continue;   // variety thins out the weak hats
            put (H, b, s, human (s == 0 && afterFill && nv <= O ? 118 : level (ch, 104, 82, 62, 48) + (hatFlat ? (s % 4 == 0 ? 8 : s % 2 == 0 ? 0 : -8) : 0)));   // a hat line written at one level still gets the pulse of the bar
        }

        // hi-hat rolls
        for (const auto& br : bb.burst)
        {
            const int s = br.first;
            if ((fill && s + 1 >= fillFrom) || isOpen (s) || isOpen (s + 1) || chance (0.25f * v)) continue;
            if (br.second == 1)
                for (int k = 0; k < 3; ++k) putAt (H, b, s + k * 2.0 / 3.0, human (62 + k * 13));
            else if (br.second == 2 && stepRows >= 2.0)
                for (int k = 0; k < 4; ++k) putAt (H, b, s + k * 0.5, human (58 + k * 11));
            else if (br.second == 2)
            {
                // 32nds on a sixteenth grid: retrigger the hat every half row, the next hat ends the roll
                for (int k = 0; k < 2; ++k)
                    if (auto* cell = put (H, b, s + k, human (64 + k * 14), false)) fxc::setRetrigger (*cell, ticks / 2);
                put (H, b, s + 2, human (96), false);
            }
            else { put (H, b, s, human (66)); put (H, b, s + 1, human (84), false); }
        }

        if (fill)
        {
            const int span = juce::jmax (1, 15 - fillFrom);
            if (st.swing8 && ticks >= 3)
            {
                // shuffle styles fill in triplets
                const int n = (16 - fillFrom) / 4 * 3;
                for (int k = 0; k < n; ++k)
                    putAt (k % 3 == 1 && c > 0.5f ? R : S, b, fillFrom + k * 4.0 / 3.0, human (70 + 46 * k / juce::jmax (1, n - 1)));
            }
            else
            {
                const auto& t = fillTab[ft];
                const int busy = (chance (juce::jlimit (0.0f, 1.0f, (c - 0.15f) * 1.4f)) ? 2 : 0) + fillAlt;
                fillAlt ^= 1;                                   // the next fill is the other version
                for (int s = fillFrom; s < 16; ++s)
                {
                    const float ramp = ramped ? 0.62f + 0.38f * (float) (s - fillFrom) / (float) span : 1.0f;
                    if (const char ch = t.k[busy][s - 8]; ch != '.' && ! brk) put (K, b, s, human (level (ch, 118, 106, 90, 74)), ! ramped);
                    if (const char ch = t.s[busy][s - 8]; ch != '.')
                    {
                        put (S, b, s, human ((int) std::lround (ramp * (float) level (ch, 122, 106, 88, 50))), ! ramped);
                        if (ch == 'X' && nv > C && c > 0.3f) put (C, b, s, human (104), ! ramped);
                    }
                    if (const char ch = t.r[busy][s - 8]; ch != '.') put (R, b, s, human (level (ch, 104, 92, 76, 56)), ! ramped);
                }
            }
        }
        afterFill = fill;
    }
}

// Re-roll with some drums kept: the drums in lockMask (bit 0 kick, 1 snare, 2 hats and open hat, 3 rim and clap) are written from lockSeed
// (what was written before), the others from bp.seed. Everything else is the same call as generateBeat, so a kept drum is exactly the old one.
inline void generateBeatLocked (Pattern& p, const std::array<int, kBeatVoices>& lanes, const std::array<int, kBeatVoices>& inst, int lpb, int ticks,
                                const BeatParams& bp, unsigned lockMask, unsigned lockSeed)
{
    if ((lockMask & 15u) == 0) { generateBeat (p, lanes, inst, lpb, ticks, bp); return; }
    Pattern keep = p;
    BeatParams old = bp;
    old.seed = lockSeed;
    generateBeat (keep, lanes, inst, lpb, ticks, old);
    generateBeat (p, lanes, inst, lpb, ticks, bp);
    static const int groupOf[kBeatVoices] = { 0, 1, 2, 3, 2, 3 };
    for (int v = 0; v < juce::jlimit (4, kBeatVoices, bp.voices); ++v)
        if (((lockMask >> groupOf[v]) & 1u) != 0)
            for (int r = 0; r < p.numRows; ++r) p.at (r, lanes[(size_t) v]) = keep.at (r, lanes[(size_t) v]);
}

// The drum instruments of a kit (the user's own samples where they set them, else the built-in sounds); cached, since synthesising a drum takes a moment.
inline Instrument beatKitInstrument (int voice, const juce::String& kit)
{
    static const char* kinds[kBeatVoices] = { "kick", "snare", "hat", "rim", "ohat", "clap" };
    static const char* names[kBeatVoices] = { "Kick", "Snare", "Hihat", "Rim", "Open hat", "Clap" };
    static const float gains[kBeatVoices] = { 0.9f, 0.85f, 0.55f, 0.7f, 0.55f, 0.75f };
    static std::map<juce::String, Instrument> cache;
    int kitIdx = 0;
    for (int i = 0; i < 5; ++i) if (kit == beatKits()[i]) kitIdx = i;
    const auto own = Config::get().beatSamples[kitIdx][juce::jlimit (0, kBeatVoices - 1, voice)];
    const juce::String src = own.isNotEmpty() && juce::File (own).existsAsFile() ? own
                                                                               : "builtin:" + juce::String (kinds[voice]) + (kit == "909" ? juce::String() : ":" + kit);
    auto it = cache.find (src);
    if (it == cache.end())
    {
        if (cache.size() > 64) cache.clear();
        Instrument in;
        in.name = names[voice];
        in.gain = src == own ? 0.8f : gains[voice];
        if (! in.loadSource (src)) in.loadSource ("builtin:" + juce::String (kinds[voice]));
        it = cache.emplace (src, std::move (in)).first;
    }
    return it->second;
}

// A song of its own for hearing a beat: `bars` bars of the pattern, the drums on their own tracks. (Nothing of the user's song is touched.)
inline std::unique_ptr<Song> makeBeatAuditionSong (const BeatParams& bp, const juce::String& kit, int songLpb, int songTicks, int bars = 4,
                                                    unsigned lockMask = 0, unsigned lockSeed = 1)
{
    auto s = std::make_unique<Song>();
    s->initEmpty();
    s->instruments.clear();
    const int nv = juce::jlimit (4, kBeatVoices, bp.voices);
    s->bpm = bp.bpm > 0.0f ? bp.bpm : (float) beatStyles()[(size_t) juce::jlimit (0, (int) beatStyles().size() - 1, bp.style)].bpm;
    s->lpb = juce::jmax (1, songLpb);
    s->ticks = juce::jmax (1, songTicks);
    s->numTracks = nv;
    std::array<int, kBeatVoices> lanes {}, inst {};
    for (int v = 0; v < nv; ++v)
    {
        s->instruments.push_back (beatKitInstrument (v, kit));
        s->tracks[v].inst = v;
        lanes[(size_t) v] = v; inst[(size_t) v] = v;
    }
    const int scale = beatTimeScale (bp.style, s->bpm);
    const int bar = (int) std::lround (16 * scale * s->lpb / 4.0);
    s->patterns[0] = Pattern (juce::jmax (16, bars * bar));
    generateBeatLocked (s->patterns[0], lanes, inst, s->lpb, s->ticks, bp, lockMask, lockSeed);
    return s;
}

//==============================================================================
// Settings page of the beat generator: the user's own sample for each drum of each kit. Kept in the config (not in the song);
// a drum without a sample keeps the built-in synthesised sound. Used the next time a beat is generated with that kit.
class BeatKitSetup : public juce::Component
{
public:
    std::function<void (const juce::String&, std::function<void (const juce::File&)>)> pickSample; // opens the sample browser
    std::function<void()> onDone;

    BeatKitSetup()
    {
        const auto th = Config::get().theme();
        auto lbl = [&] (juce::Label& l, const juce::String& t, float size)
        {
            l.setText (t, juce::dontSendNotification);
            l.setColour (juce::Label::textColourId, th.text);
            l.setFont (uiFont (size));
            addAndMakeVisible (l);
        };
        lbl (titleL, "Drum kit samples", 16.0f); titleL.setFont (uiFont (16.0f, true));
        lbl (hintL, "Choose your own sample for each drum of a kit. A drum without one keeps the built-in sound. "
                    "Your samples are used the next time you generate a beat with that kit, and are remembered for every song.", 12.0f);
        hintL.setMinimumHorizontalScale (1.0f);
        lbl (kitL, "Drum kit", 13.0f);
        static const char* kitNames[5] = { "909 (electronic)", "808 (deep, boomy)", "Acoustic", "Lo-fi (dusty)", "Hard (distorted)" };
        for (int i = 0; i < 5; ++i) kitBox.addItem (kitNames[i], i + 1);
        kitBox.setSelectedId (1, juce::dontSendNotification);
        kitBox.onChange = [this] { refresh(); };
        addAndMakeVisible (kitBox);
        static const char* voiceNames[kBeatVoices] = { "Kick", "Snare", "Hihat", "Rim", "Open hat", "Clap" };
        for (int v = 0; v < kBeatVoices; ++v)
        {
            auto& r = rows[(size_t) v];
            lbl (r.name, voiceNames[v], 13.0f);
            lbl (r.file, {}, 13.0f);
            r.choose.setButtonText ("Choose...");
            r.choose.onClick = [this, v]
            {
                if (! pickSample) return;
                const int kit = kitIndex();
                juce::Component::SafePointer<BeatKitSetup> safe (this);
                pickSample (juce::String ("Sample for ") + voiceNames[v], [safe, kit, v] (const juce::File& f)
                {
                    if (! f.existsAsFile()) return;
                    Config::get().beatSamples[kit][v] = f.getFullPathName();
                    Config::get().save();
                    if (safe != nullptr) safe->refresh();
                });
            };
            addAndMakeVisible (r.choose);
            r.clear.setButtonText ("Built-in");
            r.clear.setTooltip ("Go back to the built-in sound for this drum");
            r.clear.onClick = [this, v] { Config::get().beatSamples[kitIndex()][v].clear(); Config::get().save(); refresh(); };
            addAndMakeVisible (r.clear);
        }
        resetBtn.setButtonText ("Reset this kit");
        resetBtn.setTooltip ("All drums of this kit go back to the built-in sounds");
        resetBtn.onClick = [this] { for (auto& s : Config::get().beatSamples[kitIndex()]) s.clear(); Config::get().save(); refresh(); };
        addAndMakeVisible (resetBtn);
        doneBtn.setButtonText ("Done");
        doneBtn.onClick = [this] { if (onDone) onDone(); };
        addAndMakeVisible (doneBtn);
        refresh();
    }

    int kitIndex() const { return juce::jlimit (0, 4, kitBox.getSelectedId() - 1); }
    void setKit (int k) { kitBox.setSelectedId (juce::jlimit (0, 4, k) + 1, juce::dontSendNotification); refresh(); }

    void refresh()
    {
        const auto th = Config::get().theme();
        const int kit = kitIndex();
        bool any = false;
        for (int v = 0; v < kBeatVoices; ++v)
        {
            auto& r = rows[(size_t) v];
            const auto& path = Config::get().beatSamples[kit][v];
            const bool own = path.isNotEmpty();
            const bool missing = own && ! juce::File (path).existsAsFile();
            any = any || own;
            r.file.setText (! own ? juce::String ("Built-in sound") : juce::File (path).getFileName() + (missing ? "  (file not found, built-in sound is used)" : ""), juce::dontSendNotification);
            r.file.setColour (juce::Label::textColourId, own ? th.text : th.text.withAlpha (0.55f));
            r.file.setTooltip (own ? path : juce::String());
            r.clear.setEnabled (own);
        }
        resetBtn.setEnabled (any);
    }

    void paint (juce::Graphics& g) override { g.fillAll (Config::get().theme().card); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16);
        titleL.setBounds (r.removeFromTop (26));
        r.removeFromTop (4);
        hintL.setBounds (r.removeFromTop (38));
        r.removeFromTop (10);
        auto top = r.removeFromTop (28);
        kitL.setBounds (top.removeFromLeft (92)); kitBox.setBounds (top.removeFromLeft (260));
        r.removeFromTop (14);
        for (auto& row : rows)
        {
            auto a = r.removeFromTop (30);
            row.name.setBounds (a.removeFromLeft (92));
            row.clear.setBounds (a.removeFromRight (84).reduced (0, 2));
            a.removeFromRight (8);
            row.choose.setBounds (a.removeFromRight (96).reduced (0, 2));
            a.removeFromRight (10);
            row.file.setBounds (a);
            r.removeFromTop (6);
        }
        auto b = r.removeFromBottom (30);
        doneBtn.setBounds (b.removeFromRight (90));
        resetBtn.setBounds (b.removeFromLeft (130));
    }

private:
    struct Row { juce::Label name, file; juce::TextButton choose, clear; };
    juce::Label titleL, hintL, kitL;
    juce::ComboBox kitBox;
    std::array<Row, kBeatVoices> rows;
    juce::TextButton resetBtn, doneBtn;
};

//==============================================================================
class BeatDialog : public juce::Component, private juce::Timer
{
public:
    // Called before generating: make sure there are `voices` drum tracks starting at the cursor track, with the drum
    // instruments assigned; returns the lanes and the instrument numbers.
    std::function<bool (std::array<int, kBeatVoices>&, std::array<int, kBeatVoices>&, int, const juce::String&)> prepare;
    std::function<void (int)> setTempo; // sets the song tempo (bpm)
    void devRun (int kitId) { kitBox.setSelectedId (kitId, juce::dontSendNotification); generate (true); showKitSetup(); } // dev: generate with a kit, then open the sample settings
    void devHideSetup() { kitSetup.setVisible (false); }
    // Opens the sample browser inside the given component (the kit sample settings)
    std::function<void (const juce::String&, std::function<void (const juce::File&)>, juce::Component*)> pickSample;
    // Audition: the part is rendered into a buffer (Audition.h) and the owner loops it on the live output. rate = the output's sample rate.
    std::function<void (std::shared_ptr<const juce::AudioBuffer<float>>)> playAudition;
    std::function<void()> stopAudition;
    std::function<double()> auditionRate;
    std::function<bool()> auditionActive;

    BeatDialog (Song& s, TrackerGrid& g) : song (s), grid (g), styleBox (beatStyleGroups(), [] (int i) { return juce::String (beatStyles()[(size_t) i].name); }, 'b')
    {
        auto addLbl = [this] (juce::Label& l, const juce::String& t)
        {
            l.setText (t, juce::dontSendNotification);
            l.setColour (juce::Label::textColourId, Config::get().theme().text);
            addAndMakeVisible (l);
        };
        const auto& m = last();
        addLbl (styleL, "Style");
        styleBox.setSelectedId (m.style + 1, juce::dontSendNotification);
        styleBox.onChange = [this]
        {
            const auto& st = beatStyles()[(size_t) (styleBox.getSelectedId() - 1)];
            sliders[3].s.setValue (st.swing, juce::dontSendNotification);
            updateInfo();
        };
        addAndMakeVisible (styleBox);

        addLbl (kitL, "Drum kit");
        kitBox.addItem ("Auto (suits the style)", 1);
        kitBox.addItem ("909 (electronic)", 2);
        kitBox.addItem ("808 (deep, boomy)", 3);
        kitBox.addItem ("Acoustic", 4);
        kitBox.addItem ("Lo-fi (dusty)", 5);
        kitBox.addItem ("Hard (distorted)", 6);
        kitBox.setSelectedId (m.kit + 1, juce::dontSendNotification);
        addAndMakeVisible (kitBox);
        kitSetupBtn.setButtonText ("Kit samples...");
        kitSetupBtn.setTooltip ("Use your own drum samples for the kits");
        kitSetupBtn.onClick = [this] { showKitSetup(); };
        addAndMakeVisible (kitSetupBtn);
        kitSetup.pickSample = [this] (const juce::String& title, std::function<void (const juce::File&)> done) { if (pickSample) pickSample (title, std::move (done), this); };
        kitSetup.onDone = [this] { kitSetup.setVisible (false); };
        addChildComponent (kitSetup);

        addLbl (tracksL, "Sound tracks");
        tracksBox.addItem ("4: Kick, Snare, Hihat, Rim", 4);
        tracksBox.addItem ("5: + Open hat", 5);
        tracksBox.addItem ("6: + Open hat, Clap", 6);
        tracksBox.setSelectedId (m.voices, juce::dontSendNotification);
        tracksBox.onChange = [this] { updateInfo(); };
        addAndMakeVisible (tracksBox);

        struct Def { const char* name; float BeatParams::*field; };
        static const Def defs[kNumSliders] = {
            { "Density", &BeatParams::density }, { "Variety", &BeatParams::variety }, { "Complexity", &BeatParams::complexity },
            { "Swing", &BeatParams::swing }, { "Ghost notes", &BeatParams::ghost }, { "Fills", &BeatParams::fills },
            { "Humanize", &BeatParams::humanize }, { "Accent", &BeatParams::accent }, { "Hat rolls", &BeatParams::rolls },
            { "Open hats", &BeatParams::openHats }, { "Clap layer", &BeatParams::claps }, { "Breaks", &BeatParams::breaks } };
        for (int i = 0; i < kNumSliders; ++i)
        {
            auto& r = sliders[(size_t) i];
            r.field = defs[i].field;
            addLbl (r.l, defs[i].name);
            r.s.setSliderStyle (juce::Slider::LinearHorizontal);
            r.s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 44, 22);
            r.s.setRange (0.0, 1.0, 0.01);
            r.s.setValue (m.*(defs[i].field), juce::dontSendNotification);
            addAndMakeVisible (r.s);
        }
        keepSeed.setButtonText ("Keep seed (same beat, new settings)");
        addAndMakeVisible (keepSeed);
        tempoToggle.setButtonText ("Set tempo to the style's");
        tempoToggle.onClick = [this] { updateInfo(); };
        addAndMakeVisible (tempoToggle);
        addAndMakeVisible (infoL);
        infoL.setColour (juce::Label::textColourId, Config::get().theme().text);
        infoL.setFont (uiFont (11.0f));
        updateInfo();
        randBtn.setButtonText ("Randomize");
        randBtn.onClick = [this] { randomize(); };
        addAndMakeVisible (randBtn);
        genBtn.setButtonText ("Generate");
        genBtn.setTooltip ("Write the beat into the pattern. After you have listened to a beat with Audition, this writes that very beat.");
        genBtn.onClick = [this] { generate(); };
        addAndMakeVisible (genBtn);
        closeBtn.setButtonText ("Close");
        closeBtn.onClick = [this] { stopHearing(); if (auto* dw = findParentComponentOfClass<juce::DialogWindow>()) dw->setVisible (false); };
        addAndMakeVisible (closeBtn);
        auditionBtn.setButtonText ("Audition");
        auditionBtn.setTooltip ("Hear the beat as a loop without writing anything. Click again to stop.");
        auditionBtn.onClick = [this] { audition(); };
        addAndMakeVisible (auditionBtn);
        surpriseBtn.setButtonText ("Surprise me");
        surpriseBtn.setTooltip ("A random style from a random category, at its own tempo, with its own feel: you hear it right away (nothing is written until you press Generate).");
        surpriseBtn.onClick = [this] { surprise(); };
        addAndMakeVisible (surpriseBtn);
        addLbl (lockL, "Re-roll keeps");
        static const char* lockNames[4] = { "Kick", "Snare", "Hats", "Rim + clap" };
        for (int i = 0; i < 4; ++i)
        {
            auto& b = lockBtn[(size_t) i];
            b.setButtonText (lockNames[i]);
            b.setTooltip ("Generate / Audition again with new random choices, but keep this drum exactly as it is now");
            b.onClick = [this] { lockChanged(); };
            addAndMakeVisible (b);
        }
        startTimerHz (4);
        setSize (660, 560);   // (tall enough for the sample browser, which opens inside this dialog)
    }

    ~BeatDialog() override { stopTimer(); stopHearing(); }
    void timerCallback() override { if (auditionActive) auditionBtn.setButtonText (auditionActive() ? "Stop" : "Audition"); }
    void visibilityChanged() override { if (! isShowing()) stopHearing(); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16);
        auto top = r.removeFromTop (28);
        auto left = top.removeFromLeft (top.getWidth() / 2 - 8);
        top.removeFromLeft (16);
        styleL.setBounds (left.removeFromLeft (60)); styleBox.setBounds (left);
        kitL.setBounds (top.removeFromLeft (92)); kitBox.setBounds (top);
        kitSetup.setBounds (getLocalBounds());
        r.removeFromTop (6);
        auto top2 = r.removeFromTop (28);
        kitSetupBtn.setBounds (top2.removeFromRight (130));
        tracksL.setBounds (top2.removeFromLeft (92)); tracksBox.setBounds (top2.removeFromLeft (top2.getWidth() / 2 + 40));
        r.removeFromTop (10);
        const int colW = r.getWidth() / 2 - 8;
        for (int i = 0; i < kNumSliders; ++i)
        {
            const int col = i / 6, rw = i % 6;
            juce::Rectangle<int> a (r.getX() + col * (colW + 16), r.getY() + rw * 34, colW, 28);
            sliders[(size_t) i].l.setBounds (a.removeFromLeft (92));
            sliders[(size_t) i].s.setBounds (a);
        }
        r.removeFromTop (6 * 34 + 4);
        auto opts = r.removeFromTop (24);
        keepSeed.setBounds (opts.removeFromLeft (opts.getWidth() / 2));
        tempoToggle.setBounds (opts);
        r.removeFromTop (4);
        auto lk = r.removeFromTop (26);
        lockL.setBounds (lk.removeFromLeft (100));
        for (auto& lb : lockBtn) lb.setBounds (lk.removeFromLeft (lb.getButtonText().length() > 6 ? 112 : 84));
        r.removeFromTop (6);
        infoL.setBounds (r.removeFromTop (34));
        auto b = r.removeFromBottom (30);
        closeBtn.setBounds (b.removeFromRight (90));
        b.removeFromRight (8);
        genBtn.setBounds (b.removeFromRight (110));
        b.removeFromRight (8);
        randBtn.setBounds (b.removeFromRight (110));
        auditionBtn.setBounds (b.removeFromLeft (100));
        b.removeFromLeft (8);
        surpriseBtn.setBounds (b.removeFromLeft (120));
    }

    void paint (juce::Graphics& g) override { g.fillAll (Config::get().theme().card); }

private:
    static constexpr int kNumSliders = 12;
    struct SliderRow { juce::Label l; juce::Slider s; float BeatParams::*field = nullptr; };

    static BeatParams& last() { static BeatParams m; return m; }

    // The kit sample settings cover the dialog; they open on the kit that is selected (for "Auto": the kit of the style).
    void showKitSetup()
    {
        const int k = kitBox.getSelectedId() - 1;
        kitSetup.setKit (k > 0 ? k - 1 : beatStyles()[(size_t) juce::jmax (0, styleBox.getSelectedId() - 1)].kit);
        kitSetup.setVisible (true);
        kitSetup.toFront (false);
    }

    void updateInfo()
    {
        const int n = tracksBox.getSelectedId();
        const auto& st = beatStyles()[(size_t) juce::jmax (0, styleBox.getSelectedId() - 1)];
        const float bpm = tempoToggle.getToggleState() ? (float) st.bpm : song.bpm;
        const int sc = beatTimeScale (styleBox.getSelectedId() - 1, bpm);
        infoL.setText ("Fills " + juce::String (n) + " tracks from the cursor track: Kick, Snare, Hihat, Rim" + (n > 4 ? ", Open hat" : "") + (n > 5 ? ", Clap" : "")
                           + " (created if needed). Typical tempo: " + juce::String (st.bpm) + " BPM."
                           + (sc > 1 ? " Song is " + juce::String (bpm, 0) + " BPM, so the notes are spread to feel like " + juce::String (bpm / (float) sc, 0) + " BPM." : juce::String()),
                       juce::dontSendNotification);
    }

    void randomize()
    {
        juce::Random& r = juce::Random::getSystemRandom();
        for (int i = 0; i < kNumSliders; ++i)
        {
            if (i == 3) continue; // swing follows the style
            sliders[(size_t) i].s.setValue (0.1 + 0.8 * r.nextDouble(), juce::dontSendNotification);
        }
        generate (true);
    }

    unsigned lockMask() const { unsigned k = 0; for (int i = 0; i < 4; ++i) if (lockBtn[(size_t) i].getToggleState()) k |= 1u << i; return k; }

    // everything that decides what comes out except the seed (a beat that was heard is written again only while none of this changed)
    juce::String paramKey (const BeatParams& m) const
    {
        juce::String k;
        k << m.style << ',' << m.voices << ',' << m.kit << ',' << (int) lockMask() << ',' << (int) lockSeed << ',' << (tempoToggle.getToggleState() ? 1 : 0);
        for (auto& r : sliders) k << ',' << juce::String (m.*(r.field), 3);
        return k;
    }

    // reads the controls into last() and chooses the seed. forWrite: what was heard last is written, if nothing changed since.
    void gather (bool newSeed, bool forWrite)
    {
        auto& m = last();
        m.style = styleBox.getSelectedId() - 1;
        m.voices = tracksBox.getSelectedId();
        m.kit = kitBox.getSelectedId() - 1;
        for (auto& r : sliders) m.*(r.field) = (float) r.s.getValue();
        m.bpm = tempoToggle.getToggleState() ? (float) beatStyles()[(size_t) m.style].bpm : song.bpm;
        if (forWrite && heardValid && heardKey == paramKey (m)) m.seed = heardSeed;
        else if (newSeed || ! keepSeed.getToggleState()) m.seed = (unsigned) juce::Random::getSystemRandom().nextInt();
    }

    juce::String kitName (const BeatParams& m) const { return m.kit > 0 ? juce::String (beatKits()[m.kit - 1]) : juce::String (styleKit (m.style)); }

    void generate (bool newSeed = false)
    {
        gather (newSeed, true);
        auto& m = last();
        std::array<int, kBeatVoices> lanes {}, inst {};
        if (! prepare || ! prepare (lanes, inst, m.voices, kitName (m))) return;
        if (tempoToggle.getToggleState() && setTempo) setTempo (beatStyles()[(size_t) m.style].bpm);
        const int lpb = juce::jmax (1, song.lpb), ticks = juce::jmax (1, song.ticks);
        const auto params = m;
        const unsigned lm = lockMask(), ls = lockSeed;
        grid.edit ([=] (Pattern& p) { generateBeatLocked (p, lanes, inst, lpb, ticks, params, lm, ls); });
        heardValid = false;
    }

    // Audition: four bars of the beat, rendered in a song of its own and looped by the live output; nothing is written. A second click stops.
    void audition (bool forceNewSeed = false)
    {
        if (! forceNewSeed && auditionActive && auditionActive()) { stopHearing(); return; }
        if (! playAudition) return;
        gather (forceNewSeed, false);
        auto& m = last();
        const auto tmp = makeBeatAuditionSong (m, kitName (m), song.lpb, song.ticks, 4, lockMask(), lockSeed);
        const double rate = auditionRate ? auditionRate() : 44100.0;
        playAudition (renderLoop (*tmp, rate));
        heardValid = true; heardSeed = m.seed; heardKey = paramKey (m);
        auditionBtn.setButtonText ("Stop");
    }

    void stopHearing()
    {
        if (stopAudition) stopAudition();
        auditionBtn.setButtonText ("Audition");
    }

    // a random style from a random category at its own tempo and feel, heard at once
    void surprise()
    {
        auto& r = juce::Random::getSystemRandom();
        const int idx = randomStyleIndex (beatStyleGroups(), r);
        styleBox.setSelectedId (idx + 1, juce::dontSendNotification);
        kitBox.setSelectedId (1, juce::dontSendNotification);
        for (int i = 0; i < kNumSliders; ++i)
            sliders[(size_t) i].s.setValue (i == 3 ? (double) beatStyles()[(size_t) idx].swing : 0.2 + 0.6 * r.nextDouble(), juce::dontSendNotification);
        tempoToggle.setToggleState (true, juce::dontSendNotification);
        for (auto& lb : lockBtn) lb.setToggleState (false, juce::dontSendNotification);
        lockedBefore = 0;
        updateInfo();
        audition (true);
    }

    void lockChanged()
    {
        const unsigned lm = lockMask();
        if (lm != 0 && lockedBefore == 0) lockSeed = last().seed;   // what is there now is what stays
        lockedBefore = lm;
    }

    Song& song;
    TrackerGrid& grid;
    juce::Label styleL, tracksL, kitL, infoL, lockL;
    StylePicker styleBox;
    juce::ComboBox tracksBox, kitBox;
    std::array<SliderRow, kNumSliders> sliders;
    juce::ToggleButton keepSeed, tempoToggle;
    std::array<juce::ToggleButton, 4> lockBtn;
    juce::TextButton genBtn, closeBtn, randBtn, kitSetupBtn, auditionBtn, surpriseBtn;
    unsigned lockSeed = 1, lockedBefore = 0, heardSeed = 0;
    bool heardValid = false;
    juce::String heardKey;
    BeatKitSetup kitSetup;
};
} // namespace tk
