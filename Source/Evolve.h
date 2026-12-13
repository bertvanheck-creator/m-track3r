#pragma once
#include "TrackerGrid.h"
#include "Scales.h"
#include "Chords.h"
#include <map>

namespace tk
{
// Small deterministic random generator for the evolve / learn tools.
struct EvRng
{
    unsigned s;
    explicit EvRng (unsigned seed) : s (seed * 2654435761u + 12345u) { next(); next(); }
    unsigned next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return (float) (next() & 0xffffff) / 16777216.0f; }
    int range (int n) { return n <= 1 ? 0 : (int) (next() % (unsigned) n); }
    float gauss() { return uni() + uni() + uni() + uni() - 2.0f; } // roughly normal, sd ~0.58
};

inline int scaleMask (int scale, int root)
{
    int mask = 0;
    for (int n : melodyScales()[(size_t) juce::jlimit (0, (int) melodyScales().size() - 1, scale)].notes) mask |= 1 << ((n + root) % 12);
    return mask;
}

// Nearest note inside the scale mask.
inline int snapToMask (int note, int mask)
{
    if (mask == 0) return note;
    for (int d = 0; d < 12; ++d)
    {
        if (note + d < 128 && (mask >> ((note + d) % 12)) & 1) return note + d;
        if (note - d >= 0 && (mask >> ((note - d) % 12)) & 1) return note - d;
    }
    return note;
}

// Moves a note by a number of scale steps (positive up, negative down).
inline int stepInScale (int note, int steps, int mask)
{
    int n = snapToMask (note, mask);
    const int dir = steps < 0 ? -1 : 1;
    for (int left = std::abs (steps); left > 0; )
    {
        n += dir;
        if (n < 0 || n > 127) return juce::jlimit (0, 127, n);
        if ((mask >> (n % 12)) & 1) --left;
    }
    return n;
}

// Guesses the key of a pattern: returns the scale index (into melodyScales) and the root.
inline void detectKey (const Pattern& p, int numTracks, int& scaleOut, int& rootOut)
{
    float w[12] = {};
    float total = 0.0f;
    for (int r = 0; r < p.numRows; ++r)
        for (int t = 0; t < numTracks; ++t)
        {
            const auto& c = p.at (r, t);
            if (c.note >= 0) { w[c.note % 12] += c.vol >= 0 ? (float) c.vol / 128.0f : 1.0f; total += c.vol >= 0 ? (float) c.vol / 128.0f : 1.0f; }
        }
    scaleOut = 0; rootOut = 0;
    if (total <= 0.0f) return;
    static const int cands[] = { 0, 1, 2, 5, 7, 3, 4 };
    float best = -1e9f;
    for (int sc : cands)
        for (int root = 0; root < 12; ++root)
        {
            const int mask = scaleMask (sc, root);
            float in = 0.0f;
            for (int pc = 0; pc < 12; ++pc) if ((mask >> pc) & 1) in += w[pc];
            const float score = in / total - 0.012f * (float) melodyScales()[(size_t) sc].notes.size() + 0.2f * w[root] / total + (sc == 0 || sc == 1 ? 0.02f : 0.0f);
            if (score > best) { best = score; scaleOut = sc; rootOut = root; }
        }
}

//==============================================================================
// Pattern DNA: random but musical mutations of the notes of a pattern.
struct MutateParams
{
    float amount = 0.3f;
    bool pitch = true, rhythm = true, dynamics = true, chordAware = true;
    int scale = 0, root = 0;
    int t0 = 0, t1 = kMaxTracks - 1;       // lanes that may change
    bool lock = false; int lr0 = 0, lr1 = -1, lt0 = 0, lt1 = -1; // protected cells
    unsigned seed = 1;
};

inline int mutatePattern (Pattern& p, const MutateParams& mp)
{
    EvRng rng (mp.seed);
    const int mask = scaleMask (mp.scale, mp.root);
    const Pattern orig = p;
    int changed = 0;
    auto locked = [&] (int r, int t) { return mp.lock && r >= mp.lr0 && r <= mp.lr1 && t >= mp.lt0 && t <= mp.lt1; };
    auto empty = [&] (int r, int t) { return r >= 0 && r < p.numRows && p.at (r, t).isEmpty() && orig.at (r, t).isEmpty(); };
    const float a = mp.amount;
    for (int r = 0; r < orig.numRows; ++r)
        for (int t = mp.t0; t <= mp.t1; ++t)
        {
            const auto& o = orig.at (r, t);
            if (o.note < 0 || locked (r, t)) continue;
            Cell cell = o;
            bool touched = false;
            // pitch
            if (mp.pitch && rng.uni() < a * 0.7f)
            {
                int steps = 1 + (rng.uni() < 0.25f ? 1 : 0) + (rng.uni() < a * 0.3f ? 1 : 0);
                if (rng.uni() < 0.5f) steps = -steps;
                int n = stepInScale (cell.note, steps, mask);
                if (rng.uni() < a * 0.12f) n += rng.uni() < 0.5f ? 12 : -12;
                if (mp.chordAware) if (const auto* cm = chordAt (p, r)) if (rng.uni() < 0.6f) n = snapToChord (n, *cm);
                n = juce::jlimit (juce::jmax (0, o.note - 14), juce::jmin (119, o.note + 14), n);
                if (n != cell.note) { cell.note = n; touched = true; }
            }
            // dynamics
            if (mp.dynamics && rng.uni() < a * 0.6f)
            {
                const int base = cell.vol < 0 ? 128 : cell.vol;
                const int v = juce::jlimit (24, 128, base + juce::roundToInt (rng.gauss() * a * 50.0f));
                if (std::abs (v - base) >= 6) { cell.vol = v; touched = true; }
            }
            // rhythm: shift, drop or add a ghost note next to it
            int dest = r;
            bool drop = false;
            if (mp.rhythm)
            {
                const float x = rng.uni();
                if (x < a * 0.22f)
                {
                    const int d = rng.uni() < 0.5f ? -1 : 1;
                    if (empty (r + d, t) && ! locked (r + d, t)) { dest = r + d; touched = true; }
                }
                else if (x < a * 0.22f + a * 0.12f) { drop = true; touched = true; }
                else if (x < a * 0.22f + a * 0.12f + a * 0.12f)
                {
                    const int d = rng.uni() < 0.5f ? -1 : 1;
                    if (empty (r + d, t) && ! locked (r + d, t) && r + d != dest)
                    {
                        Cell g = o;
                        g.vol = juce::jlimit (24, 128, (o.vol < 0 ? 128 : o.vol) * 6 / 10);
                        if (rng.uni() < 0.5f) g.note = stepInScale (g.note, rng.uni() < 0.5f ? 1 : -1, mask);
                        p.at (r + d, t) = g; ++changed;
                    }
                }
            }
            if (! touched) continue;
            ++changed;
            if (drop) { p.at (r, t) = Cell {}; continue; }
            if (dest != r) p.at (r, t) = Cell {};
            p.at (dest, t) = cell;
        }
    return changed;
}

//==============================================================================
// Melody learner: an order-1 / order-2 Markov chain over (interval, gap to the next note) tokens of a track.
struct MarkovModel
{
    struct Next { int dp, ioi, len, vol; };
    std::map<int, std::vector<Next>> o1, o2;
    std::vector<Next> all;
    std::vector<int> startNotes;
    std::vector<Next> firstToks;
    int lo = 127, hi = 0, inst = -1, notes = 0, patterns = 0, firstRow = 0;
    int scale = 0, root = 0;

    static int key (const Next& n) { return (juce::jlimit (-60, 60, n.dp) + 64) * 64 + juce::jlimit (1, 63, n.ioi); }
    static int key2 (const Next& a, const Next& b) { return key (a) * 8192 + key (b); }

    void clear() { o1.clear(); o2.clear(); all.clear(); startNotes.clear(); firstToks.clear(); lo = 127; hi = 0; inst = -1; notes = 0; patterns = 0; }
    bool empty() const { return all.empty(); }
    int transitions() const { return (int) all.size(); }
    int distinct() const { return (int) o1.size(); }

    // Learns one lane of a pattern (the notes in row order; the loop wraps around).
    void learn (const Pattern& p, int lane)
    {
        struct Ev { int row, note, vol, inst, off; };
        std::vector<Ev> ev;
        for (int r = 0; r < p.numRows; ++r)
        {
            const auto& c = p.at (r, lane);
            if (c.note >= 0) ev.push_back ({ r, c.note, c.vol, c.inst, 0 });
            else if (c.note == kNoteOff && ! ev.empty() && ev.back().off == 0) ev.back().off = r - ev.back().row;
        }
        if (ev.size() < 2) return;
        ++patterns;
        std::vector<Next> toks;
        for (size_t i = 0; i < ev.size(); ++i)
        {
            const int nxt = i + 1 < ev.size() ? ev[i + 1].row : p.numRows + ev[0].row;
            Next n;
            n.dp = i == 0 ? 0 : ev[i].note - ev[i - 1].note;
            n.ioi = juce::jlimit (1, 63, nxt - ev[i].row);
            n.len = ev[i].off > 0 && ev[i].off < n.ioi ? ev[i].off : 0;
            n.vol = ev[i].vol;
            toks.push_back (n);
            lo = juce::jmin (lo, ev[i].note); hi = juce::jmax (hi, ev[i].note);
            if (ev[i].inst >= 0 && inst < 0) inst = ev[i].inst;
            ++notes;
        }
        startNotes.push_back (ev[0].note);
        firstRow = ev[0].row;
        for (size_t i = 1; i < toks.size(); ++i)
        {
            all.push_back (toks[i]);
            o1[key (toks[i - 1])].push_back (toks[i]);
            if (i >= 2) o2[key2 (toks[i - 2], toks[i - 1])].push_back (toks[i]);
        }
        // the loop wraps: last -> first (with the real interval back to the first note)
        firstToks.push_back (toks[0]);
        Next wrap = toks[0];
        wrap.dp = ev[0].note - ev.back().note;
        all.push_back (wrap);
        o1[key (toks.back())].push_back (wrap);
        if (toks.size() >= 2) o2[key2 (toks[toks.size() - 2], toks.back())].push_back (wrap);
    }

    struct GenParams
    {
        int order = 2;
        float temperature = 0.8f, wildness = 0.1f;
        bool keyLock = false; int scale = 0, rootNote = 0;
        int shift = 0;       // semitones added to the learned register
        unsigned seed = 1;
    };

    // Writes a generated melody into a lane (replacing it). Returns the number of notes.
    int generate (Pattern& p, int lane, int fallbackInst, const GenParams& gp) const
    {
        if (all.empty()) return 0;
        EvRng rng (gp.seed);
        for (int r = 0; r < p.numRows; ++r) p.at (r, lane) = Cell {};
        const int mask = gp.keyLock ? scaleMask (gp.scale, gp.rootNote) : 0;
        const int useInst = inst >= 0 ? inst : fallbackInst;
        const int rlo = lo + gp.shift - 3, rhi = hi + gp.shift + 3;

        auto pick = [&] (const std::vector<Next>& v) -> Next
        {
            // group by token, weight count^(1/T), then pick one of the instances of the token (for len / vol)
            std::map<int, std::vector<const Next*>> groups;
            for (auto& n : v) groups[key (n)].push_back (&n);
            double tot = 0.0;
            const double inv = 1.0 / juce::jmax (0.15, (double) gp.temperature);
            for (auto& g : groups) tot += std::pow ((double) g.second.size(), inv);
            double x = (double) rng.uni() * tot;
            for (auto& g : groups)
            {
                x -= std::pow ((double) g.second.size(), inv);
                if (x <= 0.0) return *g.second[(size_t) rng.range ((int) g.second.size())];
            }
            return v.back();
        };

        int note = startNotes.empty() ? 60 : startNotes[(size_t) rng.range ((int) startNotes.size())];
        note += gp.shift;
        if (mask) note = snapToMask (note, mask);
        Next prev2 { 0, 0, 0, -1 }, prev1 = firstToks.empty() ? all[(size_t) rng.range ((int) all.size())] : firstToks[(size_t) rng.range ((int) firstToks.size())];
        bool havePrev2 = false;
        int row = juce::jlimit (0, p.numRows - 1, firstRow), count = 0;
        Next cur = prev1;
        cur.dp = 0; // first note: the start note
        bool first = true;
        while (row < p.numRows)
        {
            if (! first)
            {
                Next chosen = cur;
                int tryNote = note;
                for (int attempt = 0; attempt < 10; ++attempt)
                {
                    const std::vector<Next>* src = &all;
                    if (rng.uni() >= gp.wildness)
                    {
                        auto i2 = gp.order >= 2 && havePrev2 ? o2.find (key2 (prev2, prev1)) : o2.end();
                        if (i2 != o2.end()) src = &i2->second;
                        else { auto i1 = o1.find (key (prev1)); if (i1 != o1.end()) src = &i1->second; }
                    }
                    chosen = pick (*src);
                    tryNote = note + chosen.dp;
                    const bool inRange = tryNote >= rlo && tryNote <= rhi;
                    const bool inKey = mask == 0 || ((mask >> (tryNote % 12)) & 1);
                    if (inRange && inKey) break;
                    if (attempt == 9)
                    {
                        if (tryNote > rhi) tryNote -= 12; else if (tryNote < rlo) tryNote += 12;
                        if (mask) tryNote = snapToMask (tryNote, mask);
                    }
                }
                cur = chosen; note = juce::jlimit (0, 119, tryNote);
            }
            first = false;
            Cell c;
            c.note = note; c.inst = useInst; c.vol = cur.vol;
            p.at (row, lane) = c; ++count;
            if (cur.len > 0 && row + cur.len < p.numRows && cur.len < cur.ioi) { Cell off; off.note = kNoteOff; p.at (row + cur.len, lane) = off; }
            row += cur.ioi;
            prev2 = prev1; prev1 = cur; havePrev2 = true;
        }
        return count;
    }
};

//==============================================================================
class MutateDialog : public juce::Component
{
public:
    MutateDialog (Song& s, TrackerGrid& g) : song (s), grid (g)
    {
        auto setup = [this] (juce::Label& l, const juce::String& t) { l.setText (t, juce::dontSendNotification); addAndMakeVisible (l); };
        setup (amountL, "Mutation amount:"); setup (scopeL, "Mutate:"); setup (scaleL, "Key / scale:"); setup (infoL, {});
        amount.setSliderStyle (juce::Slider::LinearHorizontal);
        amount.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 20);
        amount.setRange (0.0, 100.0, 1.0); amount.setValue (30.0, juce::dontSendNotification); amount.setTextValueSuffix (" %");
        scopeBox.addItem ("The cursor track (all its columns)", 1);
        scopeBox.addItem ("All tracks", 2);
        scopeBox.setSelectedId (1, juce::dontSendNotification);
        for (int i = 0; i < (int) melodyScales().size(); ++i) scaleBox.addItem (melodyScales()[(size_t) i].name, i + 1);
        scaleBox.setSelectedId (1, juce::dontSendNotification);
        for (int i = 0; i < 12; ++i) rootBox.addItem (pitchClassName (i), i + 1);
        rootBox.setSelectedId (1, juce::dontSendNotification);
        detectBtn.setButtonText ("Detect");
        detectBtn.onClick = [this] { detect(); };
        pitchTgl.setButtonText ("Pitch (move along the scale)"); rhythmTgl.setButtonText ("Rhythm (shift, drop, ghost notes)");
        dynTgl.setButtonText ("Dynamics (volumes)"); chordTgl.setButtonText ("Stay on the chord track's chords");
        lockTgl.setButtonText ("Protect the selected cells (select what you like first)");
        for (auto* t : { &pitchTgl, &rhythmTgl, &dynTgl, &chordTgl, &lockTgl }) { t->setToggleState (true, juce::dontSendNotification); addAndMakeVisible (t); }
        for (auto* c : std::initializer_list<juce::Component*> { &amount, &scopeBox, &scaleBox, &rootBox, &detectBtn, &goBtn })
            addAndMakeVisible (c);
        goBtn.setButtonText ("Mutate");
        goBtn.onClick = [this] { mutate(); };
        infoL.setJustificationType (juce::Justification::topLeft);
        infoL.setText ("Every press makes a new variation of the pattern (Ctrl+Z steps back). Select the cells you like first and tick \"protect\": they stay, everything around them evolves. Start the song looping to listen while you mutate.", juce::dontSendNotification);
        detect();
        setSize (500, 400);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        auto line = [&] (juce::Label& l, juce::Component& c, int lw = 120)
        {
            auto row = r.removeFromTop (26); l.setBounds (row.removeFromLeft (lw)); c.setBounds (row); r.removeFromTop (6);
        };
        line (amountL, amount); line (scopeL, scopeBox);
        {
            auto row = r.removeFromTop (26);
            scaleL.setBounds (row.removeFromLeft (120)); detectBtn.setBounds (row.removeFromRight (70)); row.removeFromRight (6);
            rootBox.setBounds (row.removeFromRight (70)); row.removeFromRight (6); scaleBox.setBounds (row);
            r.removeFromTop (8);
        }
        for (auto* t : { &pitchTgl, &rhythmTgl, &dynTgl, &chordTgl, &lockTgl }) t->setBounds (r.removeFromTop (24));
        r.removeFromTop (6);
        goBtn.setBounds (r.removeFromBottom (32).removeFromRight (160));
        r.removeFromBottom (6);
        infoL.setBounds (r);
    }

private:
    void detect()
    {
        const int pi = song.order.empty() ? 0 : song.order[(size_t) juce::jlimit (0, (int) song.order.size() - 1, grid.orderIndex)];
        int sc, rt;
        detectKey (song.patterns[(size_t) pi], song.numTracks, sc, rt);
        scaleBox.setSelectedId (sc + 1, juce::dontSendNotification); rootBox.setSelectedId (rt + 1, juce::dontSendNotification);
    }

    void mutate()
    {
        MutateParams mp;
        mp.amount = (float) amount.getValue() / 100.0f;
        mp.pitch = pitchTgl.getToggleState(); mp.rhythm = rhythmTgl.getToggleState(); mp.dynamics = dynTgl.getToggleState(); mp.chordAware = chordTgl.getToggleState();
        mp.scale = scaleBox.getSelectedId() - 1; mp.root = rootBox.getSelectedId() - 1;
        if (scopeBox.getSelectedId() == 1)
        {
            const int lead = song.leaderOf (juce::jlimit (0, song.numTracks - 1, grid.cursorTrack));
            mp.t0 = lead; mp.t1 = lead + song.columnsOf (lead) - 1;
        }
        else { mp.t0 = 0; mp.t1 = song.numTracks - 1; }
        int r0, r1, t0, t1;
        if (lockTgl.getToggleState() && grid.getSelection (r0, r1, t0, t1)) { mp.lock = true; mp.lr0 = r0; mp.lr1 = r1; mp.lt0 = t0; mp.lt1 = t1; }
        mp.seed = (unsigned) juce::Random::getSystemRandom().nextInt();
        int changed = 0;
        grid.edit ([&] (Pattern& p) { changed = mutatePattern (p, mp); });
        infoL.setText ("Changed " + juce::String (changed) + " cells" + (mp.lock ? " (selection protected)" : "") + ". Press again for another variation, Ctrl+Z to go back.", juce::dontSendNotification);
    }

    Song& song;
    TrackerGrid& grid;
    juce::Label amountL, scopeL, scaleL, infoL;
    juce::Slider amount;
    juce::ComboBox scopeBox, scaleBox, rootBox;
    juce::TextButton detectBtn, goBtn;
    juce::ToggleButton pitchTgl, rhythmTgl, dynTgl, chordTgl, lockTgl;
};

//==============================================================================
class MarkovDialog : public juce::Component
{
public:
    MarkovDialog (Song& s, TrackerGrid& g) : song (s), grid (g)
    {
        auto setup = [this] (juce::Label& l, const juce::String& t) { l.setText (t, juce::dontSendNotification); addAndMakeVisible (l); };
        setup (srcL, "Learn from:"); setup (orderL, "Memory:"); setup (tempL, "Predictability:"); setup (wildL, "Wildness:"); setup (shiftL, "Register:");
        setup (statL, {}); setup (infoL, {});
        srcBox.addItem ("The cursor track in this pattern", 1);
        srcBox.addItem ("The cursor track in every pattern", 2);
        srcBox.setSelectedId (1, juce::dontSendNotification);
        orderBox.addItem ("Short (previous note)", 1); orderBox.addItem ("Long (previous two notes)", 2);
        orderBox.setSelectedId (2, juce::dontSendNotification);
        for (int i = -2; i <= 2; ++i) shiftBox.addItem (i == 0 ? juce::String ("As learned") : (i > 0 ? "+" : "") + juce::String (i) + (std::abs (i) == 1 ? " octave" : " octaves"), i + 3);
        shiftBox.setSelectedId (3, juce::dontSendNotification);
        for (auto* sl : { &temp, &wild })
        {
            sl->setSliderStyle (juce::Slider::LinearHorizontal);
            sl->setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 20);
            sl->setRange (0.0, 100.0, 1.0);
        }
        temp.setValue (60.0, juce::dontSendNotification); wild.setValue (10.0, juce::dontSendNotification);
        keyTgl.setButtonText ("Keep the notes in the key of the source");
        addTgl.setButtonText ("Add to what it already knows");
        keyTgl.setToggleState (true, juce::dontSendNotification);
        for (auto* c : std::initializer_list<juce::Component*> { &srcBox, &orderBox, &shiftBox, &temp, &wild, &keyTgl, &addTgl, &learnBtn, &genBtn, &forgetBtn })
            addAndMakeVisible (c);
        learnBtn.setButtonText ("Learn"); genBtn.setButtonText ("Generate on the cursor track"); forgetBtn.setButtonText ("Forget");
        learnBtn.onClick = [this] { learn(); };
        genBtn.onClick = [this] { generate(); };
        forgetBtn.onClick = [this] { model.clear(); updateStat(); };
        infoL.setJustificationType (juce::Justification::topLeft);
        infoL.setText ("Put the cursor on a track with a melody you like and press Learn. It learns the intervals and rhythm. Then move to an empty track and press Generate: you get a new melody in the same style. Lower predictability and higher wildness give more surprising results.", juce::dontSendNotification);
        updateStat();
        setSize (500, 440);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        auto line = [&] (juce::Label& l, juce::Component& c)
        {
            auto row = r.removeFromTop (26); l.setBounds (row.removeFromLeft (120)); c.setBounds (row); r.removeFromTop (6);
        };
        line (srcL, srcBox);
        addTgl.setBounds (r.removeFromTop (24));
        learnBtn.setBounds (r.removeFromTop (28).removeFromLeft (110)); r.removeFromTop (6);
        statL.setBounds (r.removeFromTop (22)); r.removeFromTop (10);
        line (orderL, orderBox); line (tempL, temp); line (wildL, wild); line (shiftL, shiftBox);
        keyTgl.setBounds (r.removeFromTop (24)); r.removeFromTop (6);
        auto b = r.removeFromBottom (32);
        genBtn.setBounds (b.removeFromRight (230)); b.removeFromRight (8); forgetBtn.setBounds (b.removeFromRight (80));
        r.removeFromBottom (6);
        infoL.setBounds (r);
    }

private:
    void updateStat()
    {
        statL.setText (model.empty() ? "Nothing learned yet." : "Knows " + juce::String (model.notes) + " notes from " + juce::String (model.patterns) + " pattern(s): "
                                                                  + juce::String (model.distinct()) + " different steps, range " + juce::String (noteName (model.lo)) + " - " + juce::String (noteName (model.hi)) + ".",
                       juce::dontSendNotification);
    }

    void learn()
    {
        if (! addTgl.getToggleState()) model.clear();
        const int lane = juce::jlimit (0, song.numTracks - 1, grid.cursorTrack);
        const int cur = song.order.empty() ? 0 : song.order[(size_t) juce::jlimit (0, (int) song.order.size() - 1, grid.orderIndex)];
        Pattern merged (1);
        if (srcBox.getSelectedId() == 1) model.learn (song.patterns[(size_t) cur], lane);
        else
        {
            std::vector<int> seen;
            for (int pi : song.order) if (std::find (seen.begin(), seen.end(), pi) == seen.end()) { seen.push_back (pi); model.learn (song.patterns[(size_t) pi], lane); }
        }
        // remember the key of what was learned (the pattern the cursor is in)
        detectKey (song.patterns[(size_t) cur], song.numTracks, model.scale, model.root);
        updateStat();
        if (model.empty()) infoL.setText ("There are not enough notes on this track to learn from (at least two).", juce::dontSendNotification);
    }

    void generate()
    {
        if (model.empty()) { infoL.setText ("Press Learn first.", juce::dontSendNotification); return; }
        const int lane = juce::jlimit (0, song.numTracks - 1, grid.cursorTrack);
        MarkovModel::GenParams gp;
        gp.order = orderBox.getSelectedId();
        gp.temperature = 0.25f + (float) (100.0 - temp.getValue()) / 100.0f * 1.5f; // predictability high = low temperature
        gp.wildness = (float) wild.getValue() / 100.0f * 0.6f;
        gp.keyLock = keyTgl.getToggleState(); gp.scale = model.scale; gp.rootNote = model.root;
        gp.shift = (shiftBox.getSelectedId() - 3) * 12;
        gp.seed = (unsigned) juce::Random::getSystemRandom().nextInt();
        int inst = song.tracks[(size_t) song.leaderOf (lane)].inst;
        if (inst < 0 || inst >= (int) song.instruments.size()) inst = juce::jmax (0, grid.currentInst);
        int count = 0;
        grid.edit ([&] (Pattern& p) { count = model.generate (p, lane, inst, gp); });
        infoL.setText ("Generated " + juce::String (count) + " notes on track " + juce::String (lane) + ". Press again for another one, Ctrl+Z to undo.", juce::dontSendNotification);
    }

    Song& song;
    TrackerGrid& grid;
    MarkovModel model;
    juce::Label srcL, orderL, tempL, wildL, shiftL, statL, infoL;
    juce::ComboBox srcBox, orderBox, shiftBox;
    juce::Slider temp, wild;
    juce::ToggleButton keyTgl, addTgl;
    juce::TextButton learnBtn, genBtn, forgetBtn;
};
}
