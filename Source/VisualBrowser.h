#pragma once
#include "VisualSongPage.h"

// Page 4 of the Visual synth window (0.3.226): the presets as thumbnails, by mood and kind, with favourites, the user's own presets and a search;
// variations of the look (Mutate) and a morph from one look to another.
namespace tk
{
// One look in the browser
struct VisBrowserItem { juce::String name; VisualSettings look; bool user = false; int builtin = -1; };

class VisPresetGrid : public juce::Component, private juce::ChangeListener
{
public:
    VisPresetGrid() { VisThumbs::get().addChangeListener (this); }
    ~VisPresetGrid() override { VisThumbs::get().removeChangeListener (this); }
    std::function<void (const VisBrowserItem*)> onHover;    // null: the mouse left
    std::function<void (const VisBrowserItem&)> onPick;
    std::function<void (const VisBrowserItem&)> onMenu;
    juce::String current;                                    // the name of the look that is on

    void setItems (std::vector<VisBrowserItem> v) { items = std::move (v); setSize (getWidth(), wantedHeight (getWidth())); repaint(); }
    int wantedHeight (int w) const { const int cols = columns (w); const int rows = ((int) items.size() + cols - 1) / juce::jmax (1, cols); return rows * (cellH (w) + 14) + 4; }
    void paint (juce::Graphics& g) override
    {
        const auto t = visui::th();
        for (int i = 0; i < (int) items.size(); ++i)
        {
            const auto& it = items[(size_t) i];
            const auto r = cell (i);
            const auto pic = r.withHeight (r.getHeight() - 24).toFloat();
            visDrawThumb (g, VisThumbs::get().of (it.look), pic, 6.0f);
            if (it.name == current || i == hover) { g.setColour (it.name == current ? t.accent : t.text.withAlpha (0.5f)); sqDraw (g, pic.reduced (0.5f), 6.0f, it.name == current ? 2.0f : 1.0f); }
            g.setColour (t.text);
            g.setFont (uiFont (12.5f, true));
            g.drawText (it.name, r.getX(), r.getBottom() - 22, r.getWidth() - 22, 20, juce::Justification::centredLeft, true);
            const bool fav = Config::get().isFavStyle ('v', it.name);
            drawStar (g, star (i), fav ? t.accent : t.textDim.withAlpha (0.45f), fav);
        }
        if (items.empty())
        {
            g.setColour (t.textDim);
            g.setFont (uiFont (13.0f));
            g.drawText ("Nothing here.", getLocalBounds().withHeight (60), juce::Justification::centred);
        }
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        const int h = at (e.getPosition());
        if (h == hover) return;
        hover = h; repaint();
        if (onHover) onHover (h >= 0 ? &items[(size_t) h] : nullptr);
    }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); if (onHover) onHover (nullptr); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = at (e.getPosition());
        if (i < 0) return;
        if (e.mods.isPopupMenu()) { if (onMenu) onMenu (items[(size_t) i]); return; }
        if (star (i).expanded (4.0f).contains (e.position))
        {
            auto& c = Config::get();
            c.setFavStyle ('v', items[(size_t) i].name, ! c.isFavStyle ('v', items[(size_t) i].name));
            c.save();
            repaint();
            if (onFavourite) onFavourite();
            return;
        }
        if (onPick) onPick (items[(size_t) i]);
    }
    std::function<void()> onFavourite;

private:
    static int columns (int w) { return juce::jlimit (2, 6, w / 210); }
    static int cellW (int w) { const int c = columns (w); return (w - (c - 1) * 14) / c; }
    static int cellH (int w) { return cellW (w) * 9 / 16 + 24; }
    juce::Rectangle<int> cell (int i) const { const int c = columns (getWidth()), w = cellW (getWidth()), h = cellH (getWidth()); return { (i % c) * (w + 14), 4 + (i / c) * (h + 14), w, h }; }
    juce::Rectangle<float> star (int i) const { const auto r = cell (i); return { (float) r.getRight() - 16.0f, (float) r.getBottom() - 18.0f, 13.0f, 13.0f }; }
    static void drawStar (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, bool fill)
    {
        juce::Path p;
        p.addStar (r.getCentre(), 5, r.getWidth() * 0.22f, r.getWidth() * 0.5f, -juce::MathConstants<float>::halfPi * 0.0f);
        g.setColour (c);
        if (fill) g.fillPath (p); else g.strokePath (p, juce::PathStrokeType (1.1f));
    }
    int at (juce::Point<int> p) const { for (int i = 0; i < (int) items.size(); ++i) if (cell (i).contains (p)) return i; return -1; }
    void changeListenerCallback (juce::ChangeBroadcaster*) override { repaint(); }
    std::vector<VisBrowserItem> items;
    int hover = -1;
};

// The categories on the left
class VisCategoryList : public juce::Component
{
public:
    std::function<void (int)> onSelect;
    int selected = 0;
    // 0 all, 1 favourites, 2 my presets, 3.. the moods, then the kinds
    static juce::StringArray names()
    {
        juce::StringArray n { "All", "Favourites", "My presets" };
        n.addArray (juce::StringArray::fromTokens (TK_VIS_MOODS, "|", ""));
        n.addArray (juce::StringArray::fromTokens (TK_VIS_KINDS, "|", ""));
        return n;
    }
    static int numMoods() { return juce::StringArray::fromTokens (TK_VIS_MOODS, "|", "").size(); }
    void setCounts (std::vector<int> c) { counts = std::move (c); repaint(); }
    void paint (juce::Graphics& g) override
    {
        const auto t = visui::th();
        const auto n = names();
        rows.clear();
        int y = 6;
        for (int i = 0; i < n.size(); ++i)
        {
            if (i == 3) { visui::caption (g, "Mood", { 12, y + 8, getWidth() - 24, 18 }); y += 30; }
            if (i == 3 + numMoods()) { visui::caption (g, "Kind", { 12, y + 8, getWidth() - 24, 18 }); y += 30; }
            const auto r = juce::Rectangle<int> (6, y, getWidth() - 12, 30);
            rows.push_back (r);
            if (i == selected) { g.setColour (t.accent.withAlpha (0.16f)); sqFill (g, r.toFloat(), 6.0f); }
            g.setColour (i == selected ? t.text : t.text.withAlpha (0.85f));
            g.setFont (uiFont (12.5f, i == selected));
            g.drawText (n[i], r.reduced (10, 0), juce::Justification::centredLeft, true);
            g.setColour (t.textDim);
            g.setFont (uiFont (11.5f));
            if (i < (int) counts.size()) g.drawText (juce::String (counts[(size_t) i]), r.reduced (10, 0), juce::Justification::centredRight);
            y += 32;
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < (int) rows.size(); ++i)
            if (rows[(size_t) i].contains (e.getPosition())) { selected = i; repaint(); if (onSelect) onSelect (i); return; }
    }
private:
    std::vector<int> counts;
    std::vector<juce::Rectangle<int>> rows;
};

// Six variations of the look, and the A <-> B morph
class VisVariations : public juce::Component, private juce::ChangeListener
{
public:
    explicit VisVariations (VisualDirector& d) : director (d)
    {
        VisThumbs::get().addChangeListener (this);
        far.setSliderStyle (juce::Slider::LinearHorizontal);
        far.setRange (0.05, 1.0, 0.01);
        far.setValue (0.3, juce::dontSendNotification);
        far.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        far.setTooltip ("How far the variations may go from the look: a little (left) or a lot (right)");
        far.onDragEnd = [this] { mutate(); };
        again.setButtonText ("Mutate again");
        again.onClick = [this] { mutate(); };
        keep.setButtonText ("Keep this one");
        keep.setTooltip ("The chosen variation becomes the look (it fades in)");
        keep.onClick = [this] { if (chosen >= 0) { visact::fadeTo (director, variants[(size_t) chosen], 1, 2.0); chosen = -1; base = visact::read (director.getSong()); mutate(); } };
        morph.setSliderStyle (juce::Slider::LinearHorizontal);
        morph.setRange (0.0, 1.0, 0.005);
        morph.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        morph.setTooltip ("Slides every setting from A (the look now) to B, and melts the two pictures into each other");
        morph.onValueChange = [this] { director.setMorph (lookB, (float) morph.getValue()); };
        morph.onDragEnd = [this] { if (morph.getValue() <= 0.001) director.stopMorph(); };
        time.setItems ({ "now", "4 bars", "16 bars" });
        time.setSelected (-1);
        time.onChange = [this] (int i) { director.morphOver (lookB, i == 0 ? 0.0 : i == 1 ? 16.0 : 64.0); };
        pickB.setButtonText ("Choose B...");
        pickB.onClick = [this] { visLookMenu (director, &pickB, false, [this] (const VisualSettings& l, const juce::String& n) { setB (l, n); }); };
        for (juce::Component* c : { (juce::Component*) &far, (juce::Component*) &again, (juce::Component*) &keep, (juce::Component*) &morph, (juce::Component*) &time, (juce::Component*) &pickB })
            addAndMakeVisible (*c);
        director.onMorphDone = [sp = juce::Component::SafePointer<VisVariations> (this)] { if (sp != nullptr) { sp->morph.setValue (0.0, juce::dontSendNotification); sp->time.setSelected (-1); sp->base = visact::read (sp->director.getSong()); sp->mutate(); } };
        setB (visPreset (27), visPresetName (27));
    }
    ~VisVariations() override { VisThumbs::get().removeChangeListener (this); director.onMorphDone = nullptr; }
    std::function<void (const VisualSettings*)> onPreview;

    void setB (const VisualSettings& l, const juce::String& n) { lookB = l; nameB = n; lookB.set (vpQuality, visact::read (director.getSong()).get (vpQuality)); if (director.live.morphOn) director.setMorph (lookB, (float) morph.getValue()); repaint(); }
    void tick()
    {
        const auto now = visact::read (director.getSong());
        if (! director.live.morphOn && (now != base || variants.empty()) && ! keep.isMouseButtonDown()) { base = now; nameA = {}; for (int i = 0; i < kNumVisPresets; ++i) if (visPreset (i, now) == now) nameA = visPresetName (i); mutate(); }
        if (director.isMorphing() || director.live.morphOn) morph.setValue (director.live.morph, juce::dontSendNotification);
    }
    void mutate()
    {
        auto& r = juce::Random::getSystemRandom();
        variants.clear();
        for (int i = 0; i < 6; ++i) variants.push_back (visMutate (r, base, (float) far.getValue()));
        chosen = -1;
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        const auto t = visui::th();
        visui::caption (g, "Variations", { 0, 0, getWidth(), 18 });
        g.setColour (t.textDim);
        g.setFont (uiFont (12.0f));
        g.drawText ("of " + (nameA.isNotEmpty() ? nameA : juce::String ("the look now")) + ": the same look, slightly changed", 0, 18, getWidth(), 18, juce::Justification::centredLeft, true);
        for (int i = 0; i < (int) variants.size(); ++i)
        {
            const auto r = varCell (i).toFloat();
            visDrawThumb (g, VisThumbs::get().of (variants[(size_t) i]), r, 5.0f);
            if (i == chosen || i == hover) { g.setColour (i == chosen ? t.accent : t.text.withAlpha (0.5f)); sqDraw (g, r.reduced (0.5f), 5.0f, i == chosen ? 2.0f : 1.0f); }
        }
        g.setColour (t.textDim);
        g.drawText ("How far", 0, far.getY(), 70, far.getHeight(), juce::Justification::centredLeft);
        g.drawText (far.getValue() < 0.35 ? "small" : far.getValue() < 0.7 ? "medium" : "large", far.getRight() + 4, far.getY(), 60, far.getHeight(), juce::Justification::centredRight);
        // the morph
        const int y = again.getBottom() + 18;
        g.setColour (t.border); g.fillRect (0, y, getWidth(), 1);
        visui::caption (g, "Morph", { 0, y + 12, getWidth(), 18 });
        const auto a = morphCell (0).toFloat(), b = morphCell (1).toFloat();
        visDrawThumb (g, VisThumbs::get().of (base), a, 5.0f);
        visDrawThumb (g, VisThumbs::get().of (lookB), b, 5.0f);
        g.setColour (t.textDim);
        g.setFont (uiFont (12.0f));
        g.drawText ("A" + visDot() + (nameA.isNotEmpty() ? nameA : juce::String ("the look now")), juce::roundToInt (a.getX()), juce::roundToInt (a.getBottom()) + 2, juce::roundToInt (a.getWidth()), 18, juce::Justification::centredLeft, true);
        g.drawText ("B" + visDot() + nameB, juce::roundToInt (b.getX()), juce::roundToInt (b.getBottom()) + 2, juce::roundToInt (b.getWidth()) - 70, 18, juce::Justification::centredLeft, true);
        g.drawText ("A <> B", 0, morph.getY(), 70, morph.getHeight(), juce::Justification::centredLeft);
        g.drawText (visui::percent ((float) morph.getValue()), morph.getRight() + 4, morph.getY(), 50, morph.getHeight(), juce::Justification::centredRight);
        g.drawText ("Morph time", 0, time.getY(), 90, time.getHeight(), juce::Justification::centredLeft);
        g.drawFittedText ("Morph slides every setting from A to B (colours, motion, shape) and melts the two pictures, so two presets flow into each other instead of cutting.",
                          0, time.getBottom() + 12, getWidth(), 50, juce::Justification::topLeft, 3);
    }
    void resized() override
    {
        const int y0 = 42 + 2 * (varH() + 8) + 4;
        far.setBounds (76, y0, getWidth() - 76 - 66, 22);
        again.setBounds (0, y0 + 32, getWidth() / 2 - 5, 28);
        keep.setBounds (getWidth() / 2 + 5, y0 + 32, getWidth() / 2 - 5, 28);
        const int y = again.getBottom() + 18 + 38;
        pickB.setBounds (getWidth() - 70, morphCell (1).getBottom() + 1, 70, 20);
        morph.setBounds (76, morphCell (0).getBottom() + 28, getWidth() - 76 - 56, 22);
        time.setBounds (96, morph.getBottom() + 10, getWidth() - 96, 26);
        juce::ignoreUnused (y);
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        int h = -1;
        for (int i = 0; i < (int) variants.size(); ++i) if (varCell (i).contains (e.getPosition())) h = i;
        if (h != hover) { hover = h; repaint(); if (onPreview) onPreview (h >= 0 ? &variants[(size_t) h] : (chosen >= 0 ? &variants[(size_t) chosen] : nullptr)); }
    }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); if (onPreview) onPreview (chosen >= 0 ? &variants[(size_t) chosen] : nullptr); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < (int) variants.size(); ++i)
            if (varCell (i).contains (e.getPosition())) { chosen = i; repaint(); if (onPreview) onPreview (&variants[(size_t) i]); return; }
        if (morphCell (1).contains (e.getPosition())) pickB.triggerClick();
    }
private:
    int varH() const { return (getWidth() - 2 * 8) / 3 * 9 / 16; }
    juce::Rectangle<int> varCell (int i) const { const int w = (getWidth() - 2 * 8) / 3; return { (i % 3) * (w + 8), 42 + (i / 3) * (varH() + 8), w, varH() }; }
    juce::Rectangle<int> morphCell (int i) const
    {
        const int top = again.getBottom() + 18 + 36, w = (getWidth() - 10) / 2;
        return { i * (w + 10), top, w, w * 9 / 16 };
    }
    void changeListenerCallback (juce::ChangeBroadcaster*) override { repaint(); }
    VisualDirector& director;
    juce::Slider far, morph;
    juce::TextButton again, keep, pickB;
    VisChips time;
    VisualSettings base, lookB;
    juce::String nameA, nameB;
    std::vector<VisualSettings> variants;
    int chosen = -1, hover = -1;
};

class VisBrowserPage : public VisPage
{
public:
    explicit VisBrowserPage (VisualDirector& d) : VisPage (d), variations (d)
    {
        search.setTextToShowWhenEmpty ("Search presets: \"city\", \"glitch\", \"calm\"...", visui::th().textDim);
        search.setFont (uiFont (13.0f));
        search.onTextChange = [this] { refill(); };
        addAndMakeVisible (search);
        save.setButtonText ("Save as preset...");
        save.setTooltip ("Keep the look as a preset of your own (for every song)");
        save.onClick = [this] { saveAs(); };
        addAndMakeVisible (save);
        categories.onSelect = [this] (int) { refill(); };
        addAndMakeVisible (categories);
        gridScroll.setViewedComponent (&grid, false);
        gridScroll.setScrollBarsShown (true, false);
        addAndMakeVisible (gridScroll);
        addAndMakeVisible (variations);
        grid.onHover = [this] (const VisBrowserItem* it) { preview (it != nullptr ? &it->look : nullptr); };
        grid.onPick = [this] (const VisBrowserItem& it) { visact::fadeTo (director, it.look, 1, 2.0); grid.current = it.name; grid.repaint(); };
        grid.onMenu = [this] (const VisBrowserItem& it) { itemMenu (it); };
        grid.onFavourite = [this] { refill(); };
        variations.onPreview = [this] (const VisualSettings* s) { preview (s); };
        refill();
    }
    ~VisBrowserPage() override { director.live.previewOn = false; }
    juce::Rectangle<int> previewArea() const override { return previewR; }
    VisualView::Show previewShow() const override { return VisualView::DeckB; }
    void shownNow() override { refill(); }
    void tick() override
    {
        variations.tick();
        if (! isShowing()) director.live.previewOn = false;
    }
    void visibilityChanged() override { if (! isVisible()) director.live.previewOn = false; }
    void paint (juce::Graphics& g) override
    {
        VisPage::paint (g);
        visui::box (g, categories.getBounds());
        visui::box (g, rightBox);
        g.setColour (visui::th().textDim);
        g.setFont (uiFont (12.0f));
        g.drawText ("Hover a preset to see it moving on the right; click to fade to it. Right-click: use it as B of the morph, delete one of your own.",
                    gridScroll.getX(), search.getBottom() + 6, gridScroll.getWidth(), 18, juce::Justification::centredLeft, true);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        auto top = r.removeFromTop (30);
        save.setBounds (top.removeFromRight (150));
        search.setBounds (top.removeFromLeft (juce::jmin (420, top.getWidth() / 2)));
        r.removeFromTop (30);
        categories.setBounds (r.removeFromLeft (220));
        r.removeFromLeft (14);
        rightBox = r.removeFromRight (juce::jlimit (300, 380, getWidth() / 4));
        auto inner = rightBox.reduced (16);
        previewR = inner.removeFromTop (inner.getWidth() * 9 / 16);
        inner.removeFromTop (14);
        variations.setBounds (inner);
        r.removeFromRight (14);
        gridScroll.setBounds (r);
        grid.setSize (r.getWidth() - gridScroll.getScrollBarThickness(), grid.wantedHeight (r.getWidth() - gridScroll.getScrollBarThickness()));
    }
private:
    void preview (const VisualSettings* s)
    {
        if (s == nullptr) { director.live.previewOn = false; return; }
        director.live.previewOn = true;
        director.live.preview = *s;
    }
    std::vector<VisBrowserItem> allItems() const
    {
        std::vector<VisBrowserItem> v;
        const auto keep = visact::read (director.getSong());
        for (int i = 0; i < kNumVisPresets; ++i) v.push_back ({ visPresetName (i), visPreset (i, keep), false, i });
        for (auto& u : VisUserPresets::get().all()) { auto s = u.look; s.set (vpQuality, keep.get (vpQuality)); v.push_back ({ u.name, s, true, -1 }); }
        return v;
    }
    static bool inCategory (const VisBrowserItem& it, int c)
    {
        const int moods = VisCategoryList::numMoods();
        if (c == 0) return true;
        if (c == 1) return Config::get().isFavStyle ('v', it.name);
        if (c == 2) return it.user;
        if (it.builtin < 0) return false;
        return c - 3 < moods ? visPresetHas (it.builtin, c - 3, -1) : visPresetHas (it.builtin, -1, c - 3 - moods);
    }
    void refill()
    {
        const auto all = allItems();
        const auto words = juce::StringArray::fromTokens (search.getText().toLowerCase(), " ", "\"");
        const auto cats = VisCategoryList::names();
        std::vector<int> counts ((size_t) cats.size(), 0);
        std::vector<VisBrowserItem> shown;
        for (auto& it : all)
        {
            for (int c = 0; c < cats.size(); ++c) if (inCategory (it, c)) ++counts[(size_t) c];
            if (! inCategory (it, categories.selected)) continue;
            bool match = true;
            juce::String hay = it.name.toLowerCase();
            for (int c = 3; c < cats.size(); ++c) if (inCategory (it, c)) hay << " " << cats[c].toLowerCase();
            for (auto& w : words) if (w.isNotEmpty() && ! hay.contains (w)) match = false;
            if (match) shown.push_back (it);
        }
        categories.setCounts (counts);
        grid.setItems (shown);
        resized();
    }
    void itemMenu (const VisBrowserItem& it)
    {
        juce::PopupMenu m;
        m.addSectionHeader (it.name);
        m.addItem (1, "Use as B of the morph");
        m.addItem (2, "Fade to it");
        if (it.user) m.addItem (3, "Delete this preset");
        m.showMenuAsync (juce::PopupMenu::Options(), [this, it] (int r)
        {
            if (r == 1) variations.setB (it.look, it.name);
            else if (r == 2) visact::fadeTo (director, it.look, 1, 2.0);
            else if (r == 3) { VisUserPresets::get().remove (it.name); refill(); }
        });
    }
    void saveAs()
    {
        auto* w = new juce::AlertWindow ("Save as preset", "A name for the look (it is kept for every song):", juce::MessageBoxIconType::NoIcon, this);
        w->addTextEditor ("name", "My look " + juce::String ((int) VisUserPresets::get().all().size() + 1));
        w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<VisBrowserPage> sp (this);
        w->enterModalState (true, juce::ModalCallbackFunction::create ([sp, w] (int r)
        {
            const auto name = w->getTextEditorContents ("name").trim().substring (0, 40);
            if (sp == nullptr || r != 1 || name.isEmpty()) return;
            VisUserPresets::get().add (name, visact::read (sp->director.getSong()));
            sp->categories.selected = 2;
            sp->refill();
        }), true);
    }
    juce::TextEditor search;
    juce::TextButton save;
    VisCategoryList categories;
    juce::Viewport gridScroll;
    VisPresetGrid grid;
    VisVariations variations;
    juce::Rectangle<int> rightBox, previewR;
};
} // namespace tk
