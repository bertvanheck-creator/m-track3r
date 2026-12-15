#pragma once
#include "GrooveCore.h"
#include "Look.h"
#include "TrackColour.h"

// The window of the groove pool (0.3.221, Pattern > Groove pool...): the grooves of the song and the built-in ones on the left, the steps of the
// selected one in the middle (drag a bar to change it), and on the right the tracks it plays on, Live and Bake.
namespace tk
{
// The steps of a groove: the timing bars from the middle line (up = later), the accent bars at the bottom. Dragging in the upper part sets the
// timing of a step, in the lower part its accent.
class GrooveEditor : public juce::Component
{
public:
    std::function<GrooveDef*()> groove;     // the groove shown (null: none)
    std::function<double()> msPerStep;      // a sixteenth at the song tempo, for the numbers
    std::function<void()> onEdit;           // a bar was changed (under the song lock by the caller)

    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        auto* gd = groove ? groove() : nullptr;
        const auto area = getLocalBounds().toFloat();
        g.setColour (th.field);
        tk::sqFill (g, area, 8.0f);
        if (gd == nullptr || gd->steps() == 0)
        {
            g.setColour (th.textDim); g.setFont (uiFont (13.0f));
            g.drawText ("Pick a groove on the left, or take one from a pattern or a drum loop with Extract", getLocalBounds(), juce::Justification::centred);
            return;
        }
        const int n = gd->steps();
        const auto plot = plotArea();
        const float cw = plot.getWidth() / (float) n, mid = midY(), accTop = accentTop(), accBot = plot.getBottom();
        const float ms = msPerStep ? (float) msPerStep() : 0.0f;
        for (int i = 0; i <= n; ++i)
        {
            g.setColour (i % 4 == 0 ? th.border.brighter (0.25f) : th.border);
            g.fillRect (plot.getX() + i * cw, plot.getY(), 1.0f, plot.getHeight());
        }
        g.setColour (th.border.brighter (0.35f));
        g.fillRect (plot.getX(), mid, plot.getWidth(), 1.0f);
        for (int i = 0; i < n; ++i)
        {
            const float x = plot.getX() + i * cw;
            const float sh = gd->shift[(size_t) i];
            const float h = sh / 0.5f * (mid - plot.getY() - 18.0f);
            g.setColour (th.accent);
            if (std::abs (h) < 2.0f) g.fillRect (x + cw * 0.3f, mid - 1.0f, cw * 0.4f, 2.0f);
            else g.fillRect (x + cw * 0.3f, h > 0 ? mid - h : mid, cw * 0.4f, std::abs (h));
            const juce::String t = ms > 0.0f ? (sh > 0.0005f ? "+" : "") + juce::String (juce::roundToInt (sh * ms)) : juce::String (sh, 2);
            g.setColour (th.text); g.setFont (uiFont (cw >= 34.0f ? 11.0f : 9.5f, true));
            const float ty = h >= 0 ? mid - h - 15.0f : mid - h + 3.0f;
            g.drawText (t, juce::Rectangle<float> (x, ty, cw, 12.0f).toNearestInt(), juce::Justification::centred);
            const float ah = gd->accent[(size_t) i] * (accBot - accTop);
            g.setColour (th.accent.withAlpha (0.42f));   // (one accent colour: the accents are the same hue, quieter)
            g.fillRect (x + cw * 0.22f, accBot - ah, cw * 0.56f, ah);
            g.setColour (th.textDim); g.setFont (uiFont (10.5f));
            g.drawText (juce::String (i + 1), juce::Rectangle<float> (x, accBot + 4.0f, cw, 14.0f).toNearestInt(), juce::Justification::centred);
        }
        g.setColour (th.textDim); g.setFont (uiFont (10.5f));
        g.drawText ("timing in ms:  later up, earlier down", juce::Rectangle<float> (plot.getX(), 2.0f, plot.getWidth() - 4.0f, 14.0f).toNearestInt(), juce::Justification::centredRight);
        g.drawText ("accent", juce::Rectangle<float> (plot.getX(), accTop - 16.0f, plot.getWidth() - 4.0f, 14.0f).toNearestInt(), juce::Justification::centredRight);
    }

    void mouseDown (const juce::MouseEvent& e) override { dragPart = e.position.y < (midY() + accentTop()) * 0.5f ? 0 : 1; edit (e); }
    void mouseDrag (const juce::MouseEvent& e) override { edit (e); }
    void mouseDoubleClick (const juce::MouseEvent& e) override   // back to the grid / full
    {
        auto* gd = groove ? groove() : nullptr;
        const int i = stepAt (e.position.x);
        if (gd == nullptr || i < 0) return;
        if (dragPart == 0) gd->shift[(size_t) i] = 0.0f; else gd->accent[(size_t) i] = 1.0f;
        if (onEdit) onEdit();
        repaint();
    }

private:
    juce::Rectangle<float> plotArea() const { return getLocalBounds().toFloat().reduced (10.0f, 18.0f).withTrimmedBottom (4.0f); }
    float midY() const { const auto p = plotArea(); return p.getY() + p.getHeight() * 0.46f; }
    float accentTop() const { const auto p = plotArea(); return midY() + (p.getBottom() - midY()) * 0.28f; }
    int stepAt (float x) const
    {
        auto* gd = groove ? groove() : nullptr;
        if (gd == nullptr || gd->steps() == 0) return -1;
        const auto p = plotArea();
        return juce::jlimit (0, gd->steps() - 1, (int) ((x - p.getX()) / (p.getWidth() / gd->steps())));
    }
    void edit (const juce::MouseEvent& e)
    {
        auto* gd = groove ? groove() : nullptr;
        const int i = stepAt (e.position.x);
        if (gd == nullptr || i < 0) return;
        const auto p = plotArea();
        if (dragPart == 0)
        {
            const float span = midY() - p.getY() - 18.0f;
            gd->shift[(size_t) i] = juce::jlimit (-0.5f, 0.5f, (midY() - e.position.y) / span * 0.5f);
        }
        else gd->accent[(size_t) i] = juce::jlimit (0.05f, 1.0f, (p.getBottom() - e.position.y) / (p.getBottom() - accentTop()));
        if (onEdit) onEdit();
        repaint();
    }
    int dragPart = 0;
};

// The list on the left: the grooves of the song, then the built-in ones (picking one of those puts a copy in the song)
class GroovePoolList : public juce::Component
{
public:
    struct Entry { juce::String name, sub; int steps = 0; int songIdx = -1, builtIdx = -1; };
    std::vector<Entry> entries;
    int selected = -1;   // index into entries
    std::function<void (const Entry&)> onPick;
    std::function<void (const Entry&, juce::Point<int>)> onMenu;

    static constexpr int kRowH = 44, kHeadH = 26;

    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        int y = 0;
        bool builtHead = false;
        for (int i = 0; i < (int) entries.size(); ++i)
        {
            const auto& e = entries[(size_t) i];
            if (e.builtIdx >= 0 && ! builtHead)
            {
                builtHead = true;
                g.setColour (th.textDim); g.setFont (uiFont (10.5f, true));
                g.drawText ("BUILT IN", 12, y + 8, getWidth() - 24, 14, juce::Justification::centredLeft);
                y += kHeadH;
            }
            auto r = juce::Rectangle<int> (0, y, getWidth(), kRowH);
            if (i == selected)
            {
                g.setColour (th.accent.withAlpha (0.16f));
                tk::sqFill (g, r.toFloat(), 8.0f);
                g.setColour (th.accent);
                g.fillRoundedRectangle ((float) r.getX(), (float) r.getY() + 6.0f, 3.0f, (float) r.getHeight() - 12.0f, 1.5f);
            }
            g.setColour (th.text); g.setFont (uiFont (13.0f, i == selected));
            g.drawText (e.name, r.withTrimmedLeft (14).withTrimmedRight (60).withHeight (26).translated (0, 3), juce::Justification::centredLeft, true);
            g.setColour (th.textDim); g.setFont (uiFont (11.0f));
            g.drawText (e.sub, r.withTrimmedLeft (14).withTrimmedRight (60).withTrimmedTop (22).withHeight (16), juce::Justification::centredLeft, true);
            g.drawText (juce::String (e.steps) + " steps", r.withTrimmedRight (12), juce::Justification::centredRight);
            y += kRowH;
        }
    }
    int heightNeeded() const
    {
        int h = 0; bool b = false;
        for (const auto& e : entries) { if (e.builtIdx >= 0 && ! b) { b = true; h += kHeadH; } h += kRowH; }
        return h;
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = entryAt (e.y);
        if (i < 0) return;
        if (e.mods.isPopupMenu()) { if (onMenu) onMenu (entries[(size_t) i], e.getScreenPosition()); return; }
        if (onPick) onPick (entries[(size_t) i]);
    }

private:
    int entryAt (int py) const
    {
        int y = 0; bool b = false;
        for (int i = 0; i < (int) entries.size(); ++i)
        {
            if (entries[(size_t) i].builtIdx >= 0 && ! b) { b = true; y += kHeadH; }
            if (py >= y && py < y + kRowH) return i;
            y += kRowH;
        }
        return -1;
    }
};

// The tracks the groove plays on: a chip per track (its number, colour and name), click to switch
class GrooveTrackChips : public juce::Component
{
public:
    explicit GrooveTrackChips (Song& s) : song (s) {}
    std::function<void()> onChange;

    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        layout();
        for (const auto& c : chips)
        {
            const bool on = song.tracks[c.track].grooveOn;
            auto r = c.r.toFloat().reduced (0.5f);
            g.setColour (on ? th.accent.withAlpha (0.18f) : th.panel);
            g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
            g.setColour (on ? th.accent : th.border.brighter (0.3f));
            g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);
            g.setColour (trackHue (c.num - 1));
            g.fillEllipse (r.getX() + 11.0f, r.getCentreY() - 4.0f, 8.0f, 8.0f);
            g.setColour (on ? th.text : th.textDim); g.setFont (uiFont (12.0f, true));
            g.drawText (c.label, c.r.withTrimmedLeft (26).withTrimmedRight (8), juce::Justification::centredLeft, true);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        layout();
        for (const auto& c : chips)
            if (c.r.contains (e.getPosition()))
            {
                { const juce::ScopedLock sl (song.lock); song.tracks[c.track].grooveOn = ! song.tracks[c.track].grooveOn; }
                repaint();
                if (onChange) onChange();
                return;
            }
    }
    int heightFor (int w) { layout (w); return chips.empty() ? 30 : chips.back().r.getBottom(); }
    juce::Rectangle<int> filmChip (int track) { layout(); for (const auto& c : chips) if (c.track == track) return c.r; return {}; }   // dev (TechnoFilm.inc)

private:
    struct Chip { int track = 0, num = 0; juce::String label; juce::Rectangle<int> r; };
    void layout (int width = -1)
    {
        if (width < 0) width = getWidth();
        chips.clear();
        const auto f = uiFont (12.0f, true);
        int x = 0, y = 0, num = 0;
        for (int t = 0; t < song.numTracks; ++t)
        {
            if (song.tracks[t].joined) continue;
            ++num;
            Chip c; c.track = t; c.num = num;
            c.label = juce::String (num) + " " + song.tracks[t].name;
            const int w = juce::jmin (width, 34 + (int) std::ceil (juce::GlyphArrangement::getStringWidth (f, c.label)));
            if (x > 0 && x + w > width) { x = 0; y += 38; }
            c.r = { x, y, w, 30 };
            x += w + 6;
            chips.push_back (c);
        }
    }
    Song& song;
    std::vector<Chip> chips;
};

class GrooveDialog : public juce::Component, private juce::Timer
{
public:
    GrooveDialog (Song& s) : song (s), chips (s)
    {
        built = groove::builtIns();
        title.setFont (uiFont (19.0f, true));
        addAndMakeVisible (title);
        sub.setFont (uiFont (12.0f));
        addAndMakeVisible (sub);
        list.onPick = [this] (const GroovePoolList::Entry& e) { pick (e); };
        list.onMenu = [this] (const GroovePoolList::Entry& e, juce::Point<int> at) { entryMenu (e, at); };
        listView.setViewedComponent (&list, false);
        listView.setScrollBarsShown (true, false);
        addAndMakeVisible (listView);
        extractBtn.setButtonText ("Extract...");
        extractBtn.setTooltip ("Take a groove from the selection in the pattern, or from the hits of a drum loop (a sampler instrument)");
        extractBtn.onClick = [this] { extractMenu(); };
        addAndMakeVisible (extractBtn);
        editor.groove = [this] () -> GrooveDef* { return song.grooveSel >= 0 && song.grooveSel < (int) song.grooves.size() ? &song.grooves[(size_t) song.grooveSel] : nullptr; };
        editor.msPerStep = [this] { return 60000.0 / juce::jmax (1.0f, song.bpm) / 4.0; };
        editor.onEdit = [this] { changed(); };
        addAndMakeVisible (editor);
        for (auto* sl : { &amountS, &timingS, &accentS })
        {
            sl->setSliderStyle (juce::Slider::LinearHorizontal);
            sl->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            sl->setRange (0.0, 100.0, 1.0);
            addAndMakeVisible (*sl);
        }
        amountS.setTooltip ("How much of the groove is used (timing and accent together)");
        timingS.setTooltip ("How far the notes move in time");
        accentS.setTooltip ("How much softer the weak steps get");
        amountS.onValueChange = [this] { set ([&] { song.grooveAmount = (float) amountS.getValue() / 100.0f; }); };
        timingS.onValueChange = [this] { set ([&] { song.grooveTiming = (float) timingS.getValue() / 100.0f; }); };
        accentS.onValueChange = [this] { set ([&] { song.grooveAccent = (float) accentS.getValue() / 100.0f; }); };
        chips.onChange = [this] { changed(); };
        addAndMakeVisible (chips);
        liveBtn.setButtonText ("Live (while playing)");
        liveBtn.setTooltip ("The notes stay on the grid in the pattern; the engine moves them as they play (synths and samplers in time; plug-ins get the accent)");
        liveBtn.onClick = [this] { set ([&] { song.grooveLive = liveBtn.getToggleState(); }); };
        addAndMakeVisible (liveBtn);
        bakeBtn.setButtonText ("Bake into the pattern");
        bakeBtn.setTooltip ("Write the groove into the notes of the pattern on the screen: the timing as note delays (EDx), the accent as volumes. Ctrl+Z takes it back.");
        bakeBtn.setToggleState (true, juce::dontSendNotification);   // (drawn lit: the main button)
        bakeBtn.onClick = [this] { if (onBake) onBake(); };
        addAndMakeVisible (bakeBtn);
        offBtn.setButtonText ("No groove");
        offBtn.setTooltip ("Play every track straight again (the grooves stay in the pool)");
        offBtn.onClick = [this] { set ([&] { song.grooveSel = -1; }); refreshList(); };
        addAndMakeVisible (offBtn);
        refreshAll();
        setSize (1180, 660);
        startTimerHz (4);
    }

    std::function<bool (GrooveDef&, juce::String&)> fromSelection;    // the selection in the pattern (false + why: none)
    std::function<juce::StringArray()> samplerNames;                 // the sampler instruments that have a sample ("" = not one)
    std::function<bool (int, GrooveDef&, juce::String&)> fromSampler; // instrument index
    std::function<void()> onBake;
    std::function<void (const juce::String&)> status;

    void refreshAll()
    {
        amountS.setValue (song.grooveAmount * 100.0, juce::dontSendNotification);
        timingS.setValue (song.grooveTiming * 100.0, juce::dontSendNotification);
        accentS.setValue (song.grooveAccent * 100.0, juce::dontSendNotification);
        liveBtn.setToggleState (song.grooveLive, juce::dontSendNotification);
        refreshList();
        chips.repaint();
    }
    void testPickBuiltIn (int k) { for (const auto& e : list.entries) if (e.builtIdx == k) { pick (e); return; } }   // (tests and pictures)
    void testAdd (const GrooveDef& gd) { add (gd); }

    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        g.fillAll (th.window);
        for (auto r : { leftR, midR, rightR })
        {
            g.setColour (th.card); tk::sqFill (g, r.toFloat(), 10.0f);
            g.setColour (th.border); tk::sqDraw (g, r.toFloat().reduced (0.5f), 10.0f, 1.0f);
        }
        g.setColour (th.textDim); g.setFont (uiFont (10.5f, true));
        g.drawText ("GROOVE POOL", leftR.getX() + 18, leftR.getY() + 18, 200, 16, juce::Justification::centredLeft);
        g.drawText ("APPLY TO", rightR.getX() + 18, rightR.getY() + 18, 200, 16, juce::Justification::centredLeft);
        g.setFont (uiFont (13.0f));
        for (auto* sl : { &amountS, &timingS, &accentS })
        {
            g.setColour (th.textDim);
            g.drawText (sl == &amountS ? "Amount" : sl == &timingS ? "Timing" : "Accent", midR.getX() + 22, sl->getY(), 100, sl->getHeight(), juce::Justification::centredLeft);
            g.setColour (th.text); g.setFont (uiFont (13.0f, true));
            g.drawText (juce::String (juce::roundToInt (sl->getValue())) + " %", sl->getRight() + 8, sl->getY(), 60, sl->getHeight(), juce::Justification::centredRight);
            g.setFont (uiFont (13.0f));
        }
        g.setColour (th.textDim); g.setFont (uiFont (11.5f));
        g.drawFittedText ("Extract from a selection in the pattern or from a drum loop. The grooves of the song are saved with it. Right-click one to rename or remove it.",
                          leftR.getX() + 18, leftR.getBottom() - 70, leftR.getWidth() - 36, 56, juce::Justification::topLeft, 4);
        g.drawFittedText (liveNote(), rightR.getX() + 18, liveBtn.getBottom() + 4, rightR.getWidth() - 36, 70, juce::Justification::topLeft, 5);
        g.drawFittedText ("Bake writes it into the pattern on the screen: the timing as note delays (EDx), the accent as volumes. The live groove of those tracks is then switched off.",
                          rightR.getX() + 18, bakeBtn.getY() - 66, rightR.getWidth() - 36, 60, juce::Justification::bottomLeft, 4);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        leftR = r.removeFromLeft (320); r.removeFromLeft (12);
        rightR = r.removeFromRight (300); r.removeFromRight (12);
        midR = r;
        extractBtn.setBounds (leftR.getRight() - 18 - 96, leftR.getY() + 12, 96, 28);
        listView.setBounds (leftR.getX() + 10, leftR.getY() + 50, leftR.getWidth() - 20, leftR.getHeight() - 130);
        list.setSize (listView.getWidth() - (listView.getVerticalScrollBar().isVisible() ? 10 : 0), juce::jmax (listView.getHeight(), list.heightNeeded()));
        auto m = midR.reduced (22, 16);
        auto top = m.removeFromTop (30);
        offBtn.setBounds (top.removeFromRight (110).withSizeKeepingCentre (110, 28));
        title.setBounds (top.removeFromLeft (juce::jmin (360, top.getWidth() / 2)));
        sub.setBounds (top);
        m.removeFromTop (10);
        auto sliders = m.removeFromBottom (3 * 34);
        m.removeFromBottom (12);
        editor.setBounds (m);
        for (auto* sl : { &amountS, &timingS, &accentS })
            sl->setBounds (sliders.removeFromTop (34).withTrimmedLeft (110).withTrimmedRight (70));
        auto rr = rightR.reduced (18);
        rr.removeFromTop (30);
        chips.setBounds (rr.getX(), rr.getY(), rr.getWidth(), chips.heightFor (rr.getWidth()));
        liveBtn.setBounds (rr.getX(), chips.getBottom() + 18, rr.getWidth(), 28);
        bakeBtn.setBounds (rr.getX(), rr.getBottom() - 34, rr.getWidth(), 34);
    }

private:
    juce::String liveNote() const
    {
        return song.grooveLive ? "Live: the notes stay on the grid; the engine moves synth and sampler notes as they play (plug-in notes get the accent). An early step makes the whole groove a little later."
                               : "Off: nothing moves while playing. Use Bake to write the groove into the pattern.";
    }
    template <typename F> void set (F&& f) { { const juce::ScopedLock sl (song.lock); f(); } changed(); }
    void changed() { editor.repaint(); chips.repaint(); repaint(); refreshTitle(); }
    void timerCallback() override
    {
        if (shownTracks != song.numTracks) { shownTracks = song.numTracks; resized(); chips.repaint(); }
    }
    void refreshTitle()
    {
        if (song.grooveSel >= 0 && song.grooveSel < (int) song.grooves.size())
        {
            const auto& gd = song.grooves[(size_t) song.grooveSel];
            title.setText (gd.name, juce::dontSendNotification);
            sub.setText ("drag a bar to change a step, double-click to reset it", juce::dontSendNotification);
        }
        else
        {
            title.setText ("No groove", juce::dontSendNotification);
            sub.setText ("every track plays straight", juce::dontSendNotification);
        }
    }
    void refreshList()
    {
        list.entries.clear();
        list.selected = -1;
        for (int i = 0; i < (int) song.grooves.size(); ++i)
        {
            const auto& gd = song.grooves[(size_t) i];
            GroovePoolList::Entry e; e.name = gd.name; e.sub = gd.source; e.steps = gd.steps(); e.songIdx = i;
            if (i == song.grooveSel) list.selected = (int) list.entries.size();
            list.entries.push_back (e);
        }
        for (int k = 0; k < (int) built.size(); ++k)
        {
            bool inSong = false;
            for (const auto& gd : song.grooves) inSong |= gd.name == built[(size_t) k].name;
            if (inSong) continue;
            GroovePoolList::Entry e; e.name = built[(size_t) k].name; e.sub = "built in"; e.steps = built[(size_t) k].steps(); e.builtIdx = k;
            list.entries.push_back (e);
        }
        resized();
        list.repaint();
        refreshTitle();
    }
    void add (const GrooveDef& gd)
    {
        { const juce::ScopedLock sl (song.lock); song.grooves.push_back (gd); song.grooveSel = (int) song.grooves.size() - 1; }
        refreshList(); changed();
    }
    void pick (const GroovePoolList::Entry& entry)
    {
        const auto e = entry;   // (a copy: refreshList rebuilds the entries the reference points into)
        int idx = e.songIdx;
        if (e.builtIdx >= 0)    // a built-in groove: the song's copy of it when it has one already, else a new copy
        {
            const auto& b = built[(size_t) e.builtIdx];
            for (int i = 0; i < (int) song.grooves.size() && idx < 0; ++i)
                if (song.grooves[(size_t) i].name == b.name && song.grooves[(size_t) i].shift == b.shift && song.grooves[(size_t) i].accent == b.accent) idx = i;
            if (idx < 0) add (b);
        }
        if (idx >= 0) { set ([&] { song.grooveSel = idx; }); refreshList(); }
        if (status) status ("Groove: " + e.name + " (on " + juce::String (tracksOn()) + " tracks)");
    }
    int tracksOn() const { int n = 0; for (int t = 0; t < song.numTracks; ++t) n += (! song.tracks[t].joined && song.tracks[t].grooveOn) ? 1 : 0; return n; }
    void entryMenu (const GroovePoolList::Entry& e, juce::Point<int>)
    {
        if (e.songIdx < 0) return;
        juce::PopupMenu m;
        m.addItem (1, "Rename...");
        m.addItem (2, "Duplicate");
        m.addItem (3, "Remove from the song");
        juce::Component::SafePointer<GrooveDialog> sp (this);
        const int idx = e.songIdx;
        m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [sp, idx] (int r)
        {
            if (sp == nullptr || r == 0 || idx >= (int) sp->song.grooves.size()) return;
            if (r == 1) sp->rename (idx);
            if (r == 2) { auto copy = sp->song.grooves[(size_t) idx]; copy.name << " (copy)"; sp->add (copy); }
            if (r == 3)
            {
                { const juce::ScopedLock sl (sp->song.lock);
                  sp->song.grooves.erase (sp->song.grooves.begin() + idx);
                  if (sp->song.grooveSel == idx) sp->song.grooveSel = -1; else if (sp->song.grooveSel > idx) --sp->song.grooveSel; }
                sp->refreshList(); sp->changed();
            }
        });
    }
    void rename (int idx)
    {
        auto* aw = new juce::AlertWindow ("Rename groove", {}, juce::MessageBoxIconType::NoIcon, this);
        aw->addTextEditor ("name", song.grooves[(size_t) idx].name);
        aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<GrooveDialog> sp (this);
        aw->enterModalState (true, juce::ModalCallbackFunction::create ([sp, aw, idx] (int r)
        {
            if (sp == nullptr || r != 1 || idx >= (int) sp->song.grooves.size()) return;
            const auto t = aw->getTextEditorContents ("name").trim();
            if (t.isNotEmpty()) { const juce::ScopedLock sl (sp->song.lock); sp->song.grooves[(size_t) idx].name = t; }
            sp->refreshList();
        }), true);
    }
    void extractMenu()
    {
        juce::PopupMenu m;
        m.addItem (1, "From the selection in the pattern");
        juce::PopupMenu smp;
        const auto names = samplerNames ? samplerNames() : juce::StringArray();
        for (int i = 0; i < names.size(); ++i) if (names[i].isNotEmpty()) smp.addItem (100 + i, names[i]);
        m.addSubMenu ("From a drum loop (sampler instrument)", smp, smp.getNumItems() > 0);
        juce::Component::SafePointer<GrooveDialog> sp (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&extractBtn), [sp, names] (int r)
        {
            if (sp == nullptr || r == 0) return;
            GrooveDef gd; juce::String why;
            bool ok = false;
            if (r == 1 && sp->fromSelection) { ok = sp->fromSelection (gd, why); gd.name = "From the pattern"; }
            if (r >= 100 && sp->fromSampler) { ok = sp->fromSampler (r - 100, gd, why); gd.name = names[r - 100].fromFirstOccurrenceOf (" ", false, false).trim(); }
            if (! ok) { if (sp->status) sp->status ("No groove: " + why); return; }
            sp->add (gd);
            if (sp->status) sp->status ("Groove taken " + gd.source + ": " + juce::String (gd.steps()) + " steps");
        });
    }

    Song& song;
    std::vector<GrooveDef> built;
    juce::Label title, sub;
    GroovePoolList list;
    juce::Viewport listView;
    juce::TextButton extractBtn, bakeBtn, offBtn;
    GrooveEditor editor;
    juce::Slider amountS, timingS, accentS;
    GrooveTrackChips chips;
    juce::ToggleButton liveBtn;
    juce::Rectangle<int> leftR, midR, rightR;
    int shownTracks = -1;
};
} // namespace tk
