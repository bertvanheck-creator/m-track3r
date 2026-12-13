#pragma once
#include "Config.h"
#include "Look.h"

// The command palette (0.3.221, Ctrl+K): type a few letters, pick with the arrow keys, Enter runs it. It finds every menu command, the shortcut
// commands, the instruments, the places in the order, the tracks and a few settings. Recently used ones come first. It is drawn over the main window.
namespace tk
{
struct PaletteItem
{
    juce::String id;      // for "recently used" (stable between runs)
    juce::String text, sub, key, group;
    bool ticked = false, toggle = false;
    std::function<void()> run;
};

// How well `q` (lower case) matches `t`: -1 = not at all. Every letter of the query must come in order; a run of letters, the start of a word
// and the start of the text count more. `hits` gets the matched character positions (for drawing).
inline int paletteScore (const juce::String& q, const juce::String& t, juce::Array<int>* hits = nullptr)
{
    if (q.isEmpty()) return 1;
    const auto lt = t.toLowerCase();
    if (const int at = lt.indexOf (q); at >= 0)   // the whole query in one piece
    {
        if (hits) for (int i = 0; i < q.length(); ++i) hits->add (at + i);
        const bool wordStart = at == 0 || ! juce::CharacterFunctions::isLetterOrDigit (lt[at - 1]);
        return 1000 - at * 4 + (wordStart ? 300 : 0) + (at == 0 ? 200 : 0) - lt.length();
    }
    int score = 0, pos = 0, run = 0;
    for (int i = 0; i < q.length(); ++i)
    {
        const auto ch = q[i];
        if (ch == ' ') { run = 0; continue; }
        const int found = lt.indexOfChar (pos, ch);
        if (found < 0) return -1;
        const bool wordStart = found == 0 || ! juce::CharacterFunctions::isLetterOrDigit (lt[found - 1]);
        run = found == pos && i > 0 ? run + 1 : 0;
        score += 10 + (wordStart ? 25 : 0) + run * 15 - juce::jmin (20, found - pos);
        if (hits) hits->add (found);
        pos = found + 1;
    }
    return score - lt.length() / 4;
}

class CommandPalette : public juce::Component, private juce::TextEditor::Listener, private juce::KeyListener
{
public:
    static constexpr int kBoxW = 720, kRowH = 40, kHeadH = 26, kMaxRows = 11;
    static inline const char* kGroups[] = { "All", "Commands", "Instruments", "Order", "Tracks", "Settings" };

    std::function<std::vector<PaletteItem>()> gather;   // everything there is to find (asked every time the palette opens)
    std::function<void()> onClosed;

    CommandPalette()
    {
        setWantsKeyboardFocus (false);
        input.setFont (uiFont (18.0f));
        input.setJustification (juce::Justification::centredLeft);
        input.setIndents (0, 0);
        input.setTextToShowWhenEmpty ("Type a command, an instrument, a track, a setting...", Config::get().theme().textDim);
        input.addListener (this);
        input.addKeyListener (this);
        addAndMakeVisible (input);
    }

    void open()
    {
        all = gather ? gather() : std::vector<PaletteItem>();
        recent = juce::StringArray::fromLines (Config::get().paletteRecent);
        recent.removeEmptyStrings();
        group = 0;
        input.setText ({}, juce::dontSendNotification);
        applyTheme();
        filter();
        setVisible (true);
        toFront (false);
        input.grabKeyboardFocus();
    }
    void close()
    {
        if (! isVisible()) return;
        setVisible (false);
        if (onClosed) onClosed();
    }
    bool isOpen() const { return isVisible(); }

    // (tests)
    void testType (const juce::String& s) { input.setText (s, juce::dontSendNotification); filter(); }
    juce::String testFirst() const { return shown.empty() ? juce::String() : all[(size_t) shown[0]].text; }
    int testCount() const { return (int) shown.size(); }
    int testAll() const { return (int) all.size(); }
    void testGroup (int gIdx) { group = gIdx; filter(); }
    bool testRun() { return runSelected(); }

    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        g.fillAll (th.window.withAlpha (0.55f));
        const auto b = box().toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (b.translated (0.0f, 10.0f).expanded (6.0f), 18.0f);
        g.setColour (th.card); g.fillRoundedRectangle (b, 14.0f);
        g.setColour (th.border.brighter (0.25f)); g.drawRoundedRectangle (b.reduced (0.5f), 14.0f, 1.0f);
        // the search icon and the key
        const auto ir = inputRow();
        {
            const float cx = (float) ir.getX() + 28.0f, cy = (float) ir.getCentreY();
            g.setColour (th.textDim);
            g.drawEllipse (cx - 8.0f, cy - 8.0f, 13.0f, 13.0f, 1.8f);
            g.drawLine (cx + 3.0f, cy + 3.0f, cx + 8.0f, cy + 8.0f, 1.8f);
            drawKey (g, "Ctrl K", ir.getRight() - 18, ir.getCentreY(), th, true);
        }
        g.setColour (th.border); g.fillRect (b.getX(), (float) ir.getBottom(), b.getWidth(), 1.0f);
        // the groups
        for (int i = 0; i < (int) std::size (kGroups); ++i)
        {
            const auto r = chipRect (i).toFloat();
            if (i == group) { g.setColour (th.accent); g.fillRoundedRectangle (r, r.getHeight() * 0.5f); }
            else { g.setColour (th.border.brighter (0.3f)); g.drawRoundedRectangle (r.reduced (0.5f), r.getHeight() * 0.5f, 1.0f); }
            g.setColour (i == group ? th.accentText : th.textDim); g.setFont (uiFont (12.0f, true));
            g.drawText (kGroups[i], r.toNearestInt(), juce::Justification::centred);
        }
        // the list
        const auto lr = listArea();
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (lr);
        if (shown.empty())
        {
            g.setColour (th.textDim); g.setFont (uiFont (13.0f));
            g.drawText ("Nothing found", lr.withHeight (60), juce::Justification::centred);
        }
        const auto q = input.getText().trim().toLowerCase();
        for (const auto& line : lines)
        {
            const int y = lr.getY() + line.y - scroll;
            if (y + kRowH < lr.getY() || y > lr.getBottom()) continue;
            if (line.item < 0)
            {
                g.setColour (th.textDim); g.setFont (uiFont (10.5f, true));
                g.drawText (juce::String (line.head).toUpperCase(), lr.getX() + 18, y + 8, 300, 14, juce::Justification::centredLeft);
                continue;
            }
            const auto& it = all[(size_t) shown[(size_t) line.item]];
            auto r = juce::Rectangle<int> (lr.getX(), y, lr.getWidth(), kRowH);
            if (line.item == sel)
            {
                g.setColour (th.accent.withAlpha (0.16f)); g.fillRect (r);
                g.setColour (th.accent); g.fillRoundedRectangle ((float) r.getX(), (float) r.getY() + 6.0f, 3.0f, (float) kRowH - 12.0f, 1.5f);
            }
            // the text, the matched letters in the accent colour
            juce::Array<int> hits;
            paletteScore (q, it.text, &hits);
            juce::AttributedString as;
            const auto f = uiFont (14.0f), fb = uiFont (14.0f, true);
            for (int i = 0; i < it.text.length(); ++i)
                as.append (it.text.substring (i, i + 1), hits.contains (i) ? fb : f, hits.contains (i) ? th.accent : th.text);
            const float tw = juce::jmin ((float) r.getWidth() - 260.0f, juce::GlyphArrangement::getStringWidth (f, it.text) + 8.0f);
            as.setJustification (juce::Justification::centredLeft);
            as.setWordWrap (juce::AttributedString::none);
            as.draw (g, juce::Rectangle<float> ((float) r.getX() + 18.0f, (float) r.getY(), tw + 10.0f, (float) kRowH));
            g.setColour (th.textDim); g.setFont (uiFont (12.0f));
            g.drawText (it.sub, (int) (r.getX() + 18 + tw + 16), r.getY(), r.getRight() - (int) (r.getX() + 18 + tw + 16) - 140, kRowH, juce::Justification::centredLeft, true);
            int kx = r.getRight() - 18;
            if (it.toggle)
            {
                const auto tr = juce::Rectangle<float> ((float) kx - 34.0f, (float) r.getCentreY() - 10.0f, 34.0f, 20.0f);
                g.setColour (it.ticked ? th.accent : th.border.brighter (0.3f)); g.fillRoundedRectangle (tr, 10.0f);
                g.setColour (it.ticked ? th.accentText : th.textDim);
                g.fillEllipse (it.ticked ? tr.getRight() - 17.0f : tr.getX() + 3.0f, tr.getY() + 3.0f, 14.0f, 14.0f);
                kx -= 44;
            }
            else if (it.ticked)
            {
                g.setColour (th.accent); g.setFont (uiFont (12.0f, true));
                g.drawText ("on", kx - 30, r.getY(), 30, kRowH, juce::Justification::centredRight);
                kx -= 40;
            }
            if (it.key.isNotEmpty()) drawKey (g, it.key, kx, r.getCentreY(), th, true);
        }
        // the foot
        g.setColour (th.panel);
        const auto fr = footRow();
        g.fillRect (fr);
        g.setColour (th.border); g.fillRect (fr.getX(), fr.getY(), fr.getWidth(), 1);
        int x = fr.getX() + 18;
        for (auto [k, t] : { std::pair<const char*, const char*> { "Up Down", "choose" }, { "Enter", "run" }, { "Tab", "next group" }, { "Esc", "close" } })
        {
            x = drawKey (g, k, x, fr.getCentreY(), th, false) + 6;
            g.setColour (th.textDim); g.setFont (uiFont (12.0f));
            const int w = (int) std::ceil (juce::GlyphArrangement::getStringWidth (uiFont (12.0f), t));
            g.drawText (t, x, fr.getY(), w + 2, fr.getHeight(), juce::Justification::centredLeft);
            x += w + 18;
        }
        g.drawText ("Recently used come first", fr.withTrimmedRight (18), juce::Justification::centredRight);
    }

    void resized() override
    {
        const auto ir = inputRow();
        input.setBounds (ir.withTrimmedLeft (48).withTrimmedRight (80).reduced (0, 12));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! box().contains (e.getPosition())) { close(); return; }
        for (int i = 0; i < (int) std::size (kGroups); ++i)
            if (chipRect (i).contains (e.getPosition())) { group = i; filter(); input.grabKeyboardFocus(); return; }
        if (const int i = itemAt (e.getPosition()); i >= 0) { sel = i; runSelected(); }
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        if (const int i = itemAt (e.getPosition()); i >= 0 && i != sel) { sel = i; repaint(); }
    }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        scroll = juce::jlimit (0, juce::jmax (0, contentH - listArea().getHeight()), scroll - (int) (w.deltaY * 200.0f));
        repaint();
    }

private:
    struct Line { int y = 0; int item = -1; const char* head = ""; };

    juce::Rectangle<int> box() const
    {
        const int h = 58 + 44 + kMaxRows * kRowH + 40 + 8;
        return { (getWidth() - kBoxW) / 2, juce::jmin (110, juce::jmax (10, (getHeight() - h) / 2)), kBoxW, juce::jmin (h, getHeight() - 20) };
    }
    juce::Rectangle<int> inputRow() const { return box().withHeight (58); }
    juce::Rectangle<int> chipRect (int i) const
    {
        const auto b = box();
        int x = b.getX() + 18;
        for (int k = 0; k < i; ++k) x += chipW (k) + 6;
        return { x, b.getY() + 58 + 10, chipW (i), 26 };
    }
    static int chipW (int i) { return 20 + (int) std::ceil (juce::GlyphArrangement::getStringWidth (uiFont (12.0f, true), kGroups[i])); }
    juce::Rectangle<int> footRow() const { const auto b = box(); return { b.getX() + 1, b.getBottom() - 40, b.getWidth() - 2, 39 }; }
    juce::Rectangle<int> listArea() const { const auto b = box(); return { b.getX(), b.getY() + 58 + 44, b.getWidth(), footRow().getY() - (b.getY() + 58 + 44) }; }

    static int drawKey (juce::Graphics& g, const juce::String& k, int x, int cy, const Theme& th, bool rightAligned)
    {
        const auto f = uiFont (11.0f, true);
        const int w = (int) std::ceil (juce::GlyphArrangement::getStringWidth (f, k)) + 12;
        const int x0 = rightAligned ? x - w : x;
        const auto r = juce::Rectangle<float> ((float) x0, (float) cy - 10.0f, (float) w, 20.0f);
        g.setColour (th.border.brighter (0.35f)); g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);
        g.setColour (th.textDim); g.setFont (f);
        g.drawText (k, r.toNearestInt(), juce::Justification::centred);
        return rightAligned ? x0 : x0 + w;
    }

    void applyTheme()
    {
        const auto th = Config::get().theme();
        input.setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
        input.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        input.setColour (juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
        input.setColour (juce::TextEditor::textColourId, th.text);
        input.setColour (juce::CaretComponent::caretColourId, th.accent);
        input.setTextToShowWhenEmpty ("Type a command, an instrument, a track, a setting...", th.textDim);
    }

    bool inGroup (const PaletteItem& it) const { return group == 0 || it.group == kGroups[group]; }

    void filter()
    {
        const auto q = input.getText().trim().toLowerCase();
        struct Hit { int idx; int score; };
        std::vector<Hit> hits;
        for (int i = 0; i < (int) all.size(); ++i)
        {
            const auto& it = all[(size_t) i];
            if (! inGroup (it)) continue;
            int s = paletteScore (q, it.text);
            if (s < 0 && q.isNotEmpty()) { const int s2 = paletteScore (q, it.sub + " " + it.text); if (s2 >= 0) s = s2 / 3; }
            if (s < 0) continue;
            const int ri = recent.indexOf (it.id);
            if (ri >= 0) s += q.isEmpty() ? 100000 - ri : 150 - ri * 5;
            hits.push_back ({ i, s });
        }
        std::stable_sort (hits.begin(), hits.end(), [] (const Hit& a, const Hit& b) { return a.score > b.score; });
        if (hits.size() > 200) hits.resize (200);
        shown.clear();
        // grouped as in the order of kGroups, the best of each group first; with an empty query the recent ones first as their own group
        lines.clear();
        int y = 0;
        auto addGroup = [&] (const char* head, std::function<bool (const PaletteItem&, int)> want)
        {
            bool any = false;
            for (const auto& h : hits)
            {
                const auto& it = all[(size_t) h.idx];
                if (! want (it, h.idx)) continue;
                if (std::find (shown.begin(), shown.end(), h.idx) != shown.end()) continue;
                if (! any) { lines.push_back ({ y, -1, head }); y += kHeadH; any = true; }
                lines.push_back ({ y, (int) shown.size() });
                shown.push_back (h.idx);
                y += kRowH;
            }
        };
        if (q.isEmpty()) addGroup ("Recently used", [this] (const PaletteItem& it, int) { return recent.contains (it.id); });
        if (q.isNotEmpty() && ! hits.empty() && group == 0)   // the best match leads, whatever its group
        {
            const int best = hits[0].idx;
            addGroup ("Best match", [best] (const PaletteItem&, int idx) { return idx == best; });
        }
        for (int gI = 1; gI < (int) std::size (kGroups); ++gI)
        {
            const juce::String gn (kGroups[gI]);
            addGroup (kGroups[gI], [gn] (const PaletteItem& it, int) { return it.group == gn; });
        }
        contentH = y;
        sel = shown.empty() ? -1 : 0;
        scroll = 0;
        repaint();
    }
    int itemAt (juce::Point<int> p) const
    {
        const auto lr = listArea();
        if (! lr.contains (p)) return -1;
        for (const auto& line : lines)
            if (line.item >= 0 && p.y >= lr.getY() + line.y - scroll && p.y < lr.getY() + line.y - scroll + kRowH) return line.item;
        return -1;
    }
    void keepInView()
    {
        for (const auto& line : lines)
            if (line.item == sel)
            {
                const int h = listArea().getHeight();
                if (line.y - scroll < 0) scroll = juce::jmax (0, line.y - kHeadH);
                if (line.y + kRowH - scroll > h) scroll = line.y + kRowH - h;
            }
        repaint();
    }
    bool runSelected()
    {
        if (sel < 0 || sel >= (int) shown.size()) return false;
        const auto it = all[(size_t) shown[(size_t) sel]];
        recent.removeString (it.id);
        recent.insert (0, it.id);
        while (recent.size() > 20) recent.remove (recent.size() - 1);
        Config::get().paletteRecent = recent.joinIntoString ("\n");
        close();
        if (it.run) juce::MessageManager::callAsync (it.run);   // (after the palette has gone: a command may open a window or a menu)
        return true;
    }
    void textEditorTextChanged (juce::TextEditor&) override { filter(); }
    void textEditorReturnKeyPressed (juce::TextEditor&) override { runSelected(); }
    void textEditorEscapeKeyPressed (juce::TextEditor&) override { close(); }
    void textEditorFocusLost (juce::TextEditor&) override {}
    bool keyPressed (const juce::KeyPress& k, juce::Component*) override
    {
        const int n = (int) shown.size();
        if (k.isKeyCode (juce::KeyPress::downKey)) { if (n > 0) { sel = (sel + 1) % n; keepInView(); } return true; }
        if (k.isKeyCode (juce::KeyPress::upKey)) { if (n > 0) { sel = (sel - 1 + n) % n; keepInView(); } return true; }
        if (k.isKeyCode (juce::KeyPress::pageDownKey)) { if (n > 0) { sel = juce::jmin (n - 1, sel + 8); keepInView(); } return true; }
        if (k.isKeyCode (juce::KeyPress::pageUpKey)) { if (n > 0) { sel = juce::jmax (0, sel - 8); keepInView(); } return true; }
        if (k.isKeyCode (juce::KeyPress::tabKey))
        {
            const int ng = (int) std::size (kGroups);
            group = (group + (k.getModifiers().isShiftDown() ? ng - 1 : 1)) % ng;
            filter();
            return true;
        }
        if (k.isKeyCode (juce::KeyPress::escapeKey)) { close(); return true; }
        return false;
    }

    juce::TextEditor input;
    std::vector<PaletteItem> all;
    std::vector<int> shown;
    std::vector<Line> lines;
    juce::StringArray recent;
    int group = 0, sel = -1, scroll = 0, contentH = 0;
};
} // namespace tk
