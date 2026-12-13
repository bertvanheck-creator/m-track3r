#pragma once
// The style lists of the beat generator: styles sit in groups (categories A-Z) and A-Z inside each group.
// The menu ids stay "index in the style table + 1", so a saved style number keeps meaning the same style.
// StylePicker is the drop-down the dialogs use: type to search, star a style to keep it in a Favourites group at the top.
#include "Config.h"
#include "Look.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <functional>
#include <vector>

namespace tk
{
struct StyleGroup { juce::String category; std::vector<int> items; };

inline std::vector<StyleGroup> groupStyles (int count, const std::function<juce::String (int)>& nameOf, const std::function<juce::String (int)>& categoryOf)
{
    std::vector<StyleGroup> groups;
    for (int i = 0; i < count; ++i)
    {
        juce::String cat = categoryOf (i).trim();
        if (cat.isEmpty()) cat = "Other";
        auto it = std::find_if (groups.begin(), groups.end(), [&] (const StyleGroup& g) { return g.category == cat; });
        if (it == groups.end()) { groups.push_back ({ cat, {} }); it = groups.end() - 1; }
        it->items.push_back (i);
    }
    std::sort (groups.begin(), groups.end(), [] (const StyleGroup& a, const StyleGroup& b) { return a.category.compareIgnoreCase (b.category) < 0; });
    for (auto& g : groups)
        std::stable_sort (g.items.begin(), g.items.end(), [&] (int a, int b) { return nameOf (a).compareIgnoreCase (nameOf (b)) < 0; });
    return groups;
}

// Self-test helper: every style is in exactly one group, the groups are A-Z, the styles inside a group are A-Z and nothing is left without a category.
// Returns "" when all is well, else what is wrong.
inline juce::String checkStyleGroups (const std::vector<StyleGroup>& groups, int count, const std::function<juce::String (int)>& nameOf)
{
    juce::String err;
    std::vector<int> seen ((size_t) count, 0);
    for (size_t gi = 0; gi < groups.size(); ++gi)
    {
        const auto& g = groups[gi];
        if (gi > 0 && groups[gi - 1].category.compareIgnoreCase (g.category) >= 0) err << " categories are not A-Z at '" << g.category << "';";
        if (g.category == "Other") err << " a style has no category;";
        if (g.items.size() < 2) err << " category '" << g.category << "' has one style;";
        for (size_t k = 0; k < g.items.size(); ++k)
        {
            const int i = g.items[k];
            if (i < 0 || i >= count) { err << " bad index;"; continue; }
            ++seen[(size_t) i];
            if (k > 0 && nameOf (g.items[k - 1]).compareIgnoreCase (nameOf (i)) > 0) err << " '" << nameOf (i) << "' is out of order;";
        }
    }
    for (int i = 0; i < count; ++i) if (seen[(size_t) i] != 1) err << " '" << nameOf (i) << "' listed " << seen[(size_t) i] << " times;";
    return err;
}

// Fills a combo box with the groups: a heading per category, the styles under it
inline void fillStyleBox (juce::ComboBox& box, const std::vector<StyleGroup>& groups, const std::function<juce::String (int)>& nameOf)
{
    box.clear (juce::dontSendNotification);
    for (const auto& g : groups)
    {
        box.addSectionHeading (g.category);
        for (int i : g.items) box.addItem (nameOf (i), i + 1);
    }
}

// ---- the list of the picker: a "Favourites" group first (when there are any), then the categories A-Z. `filter` = words that must all be
// part of the style's name or its category (so "trap 808" or "latin" both work); headings without a match are left out.
struct StyleRow { bool heading = false; int id = 0; juce::String text; bool fav = false; };

inline std::vector<StyleRow> buildStyleRows (const std::vector<StyleGroup>& groups, const std::function<juce::String (int)>& nameOf,
                                            const std::function<bool (int)>& isFav, const juce::String& filter)
{
    juce::StringArray terms;
    terms.addTokens (filter.toLowerCase().trim(), " ", "");
    terms.removeEmptyStrings();
    auto matches = [&] (int i, const juce::String& cat)
    {
        if (terms.isEmpty()) return true;
        const auto hay = (nameOf (i) + " " + cat).toLowerCase();
        for (auto& t : terms) if (! hay.contains (t)) return false;
        return true;
    };
    std::vector<StyleRow> out;
    std::vector<int> favs;
    for (const auto& g : groups) for (int i : g.items) if (isFav (i) && matches (i, g.category)) favs.push_back (i);
    std::stable_sort (favs.begin(), favs.end(), [&] (int a, int b) { return nameOf (a).compareIgnoreCase (nameOf (b)) < 0; });
    if (! favs.empty())
    {
        out.push_back ({ true, 0, "Favourites", false });
        for (int i : favs) out.push_back ({ false, i + 1, nameOf (i), true });
    }
    for (const auto& g : groups)
    {
        std::vector<int> m;
        for (int i : g.items) if (matches (i, g.category)) m.push_back (i);
        if (m.empty()) continue;
        out.push_back ({ true, 0, g.category, false });
        for (int i : m) out.push_back ({ false, i + 1, nameOf (i), isFav (i) });
    }
    return out;
}

// A random style: a random category first (so every kind of music is equally likely, not just the biggest category), then a style in it.
inline int randomStyleIndex (const std::vector<StyleGroup>& groups, juce::Random& rnd)
{
    if (groups.empty()) return 0;
    const auto& g = groups[(size_t) rnd.nextInt ((int) groups.size())];
    return g.items.empty() ? 0 : g.items[(size_t) rnd.nextInt ((int) g.items.size())];
}

//==============================================================================
// The popup of the picker: a search box on top, the grouped list below. Enter / click picks, a click on the star keeps a style as a favourite.
class StylePopup : public juce::Component, private juce::ListBoxModel, private juce::Timer
{
public:
    std::function<void (int)> onPick;   // style id (index + 1)
    std::function<void()> onFavChanged;

    StylePopup (const std::vector<StyleGroup>& g, std::function<juce::String (int)> nm, char kindChar, int current)
        : groups (g), nameOf (std::move (nm)), kind (kindChar), currentId (current)
    {
        search.onKey = [this] (const juce::KeyPress& k) { return handleKey (k); };
        search.setTextToShowWhenEmpty ("Type to search (name or category)", Config::get().theme().textDim);
        search.setFont (uiFont (14.0f));
        search.onTextChange = [this] { rebuild (false); };
        addAndMakeVisible (search);
        list.setModel (this);
        list.setRowHeight (24);
        list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (list);
        rebuild (true);
        setSize (340, 440);
        startTimer (40);
    }
    ~StylePopup() override { list.setModel (nullptr); }

    void paint (juce::Graphics& g) override { g.fillAll (Config::get().theme().card); }
    void resized() override
    {
        auto r = getLocalBounds().reduced (6);
        search.setBounds (r.removeFromTop (28));
        r.removeFromTop (4);
        list.setBounds (r);
    }

    // (built-in check) the rows the popup shows for a search text
    int numRows() const { return (int) rows.size(); }
    void testSearch (const juce::String& text) { search.setText (text, juce::dontSendNotification); rebuild (false); }

private:
    struct SearchBox : juce::TextEditor
    {
        std::function<bool (const juce::KeyPress&)> onKey;
        bool keyPressed (const juce::KeyPress& k) override { if (onKey && onKey (k)) return true; return juce::TextEditor::keyPressed (k); }
    };

    void timerCallback() override { stopTimer(); search.grabKeyboardFocus(); }

    bool isFav (int i) const { return Config::get().isFavStyle (kind, nameOf (i)); }

    void rebuild (bool scrollToCurrent)
    {
        rows = buildStyleRows (groups, nameOf, [this] (int i) { return isFav (i); }, search.getText());
        list.updateContent();
        int sel = -1;
        for (int r = 0; r < (int) rows.size() && sel < 0; ++r) if (! rows[(size_t) r].heading && rows[(size_t) r].id == currentId && (scrollToCurrent || search.isEmpty())) sel = r;
        if (sel < 0) sel = firstStyleRow (0, 1);
        if (sel >= 0) { list.selectRow (sel); if (scrollToCurrent) list.scrollToEnsureRowIsOnscreen (sel); }
        list.repaint();
    }

    int firstStyleRow (int from, int dir) const
    {
        for (int r = from; r >= 0 && r < (int) rows.size(); r += dir) if (! rows[(size_t) r].heading) return r;
        return -1;
    }

    bool handleKey (const juce::KeyPress& k)
    {
        if (k == juce::KeyPress::downKey || k == juce::KeyPress::upKey)
        {
            const int dir = k == juce::KeyPress::downKey ? 1 : -1;
            const int r = firstStyleRow (list.getSelectedRow() + dir, dir);
            if (r >= 0) { list.selectRow (r); list.scrollToEnsureRowIsOnscreen (r); }
            return true;
        }
        if (k == juce::KeyPress::returnKey)
        {
            const int r = list.getSelectedRow();
            if (r >= 0 && r < (int) rows.size() && ! rows[(size_t) r].heading) pick (rows[(size_t) r].id);
            return true;
        }
        return false;
    }

    void pick (int id)
    {
        if (onPick) onPick (id);
        if (auto* cob = findParentComponentOfClass<juce::CallOutBox>()) cob->dismiss();
    }

    int getNumRows() override { return (int) rows.size(); }

    void paintListBoxItem (int r, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (r < 0 || r >= (int) rows.size()) return;
        const auto th = Config::get().theme();
        const auto& row = rows[(size_t) r];
        if (row.heading)
        {
            g.setColour (th.textDim);
            g.setFont (uiFont (11.0f, true));
            g.drawText (row.text.toUpperCase(), 10, 4, w - 20, h - 6, juce::Justification::centredLeft);
            g.setColour (th.border);
            g.fillRect (10, h - 1, w - 20, 1);
            return;
        }
        if (selected) { g.setColour (th.accent.withAlpha (0.28f)); g.fillRoundedRectangle (2.0f, 1.0f, (float) w - 4.0f, (float) h - 2.0f, 4.0f); }
        // the star: filled gold = a favourite
        juce::Path star;
        star.addStar ({ 16.0f, (float) h * 0.5f }, 5, 3.4f, 7.4f);
        if (row.fav) { g.setColour (juce::Colour (0xffffc83d)); g.fillPath (star); }
        else { g.setColour (th.textDim.withAlpha (0.55f)); g.strokePath (star, juce::PathStrokeType (1.0f)); }
        g.setColour (row.id == currentId ? th.accent2 : th.text);
        g.setFont (uiFont (13.5f, row.id == currentId));
        g.drawText (row.text, 32, 0, w - 38, h, juce::Justification::centredLeft, true);
    }

    void listBoxItemClicked (int r, const juce::MouseEvent& e) override
    {
        if (r < 0 || r >= (int) rows.size() || rows[(size_t) r].heading) return;
        const auto& row = rows[(size_t) r];
        if (e.x < 30)
        {
            Config::get().setFavStyle (kind, nameOf (row.id - 1), ! row.fav);
            Config::get().save();
            if (onFavChanged) onFavChanged();
            const int keep = list.getSelectedRow();
            const int top = list.getRowContainingPosition (0, 0);
            rebuild (false);
            if (keep >= 0) list.selectRow (juce::jmin (keep, (int) rows.size() - 1));
            list.scrollToEnsureRowIsOnscreen (juce::jmax (0, top));
            return;
        }
        pick (row.id);
    }

    void returnKeyPressed (int) override {}

    const std::vector<StyleGroup>& groups;
    std::function<juce::String (int)> nameOf;
    char kind;
    int currentId;
    std::vector<StyleRow> rows;
    SearchBox search;
    juce::ListBox list;
};

// The drop-down the dialogs use in place of a ComboBox: the same getSelectedId / setSelectedId / onChange, but a click opens the searchable list.
// The Up / Down keys (when it has the focus) step through the styles in the order of the menu.
class StylePicker : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<void()> onChange;

    StylePicker (const std::vector<StyleGroup>& g, std::function<juce::String (int)> nm, char kindChar) : groups (g), nameOf (std::move (nm)), kind (kindChar)
    {
        setWantsKeyboardFocus (true);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTooltip ("Click to search the styles. Click the star of a style to keep it in your favourites.");
    }

    int getSelectedId() const { return selId; }
    void setSelectedId (int id, juce::NotificationType nt = juce::sendNotification)
    {
        if (id == selId) return;
        selId = id;
        repaint();
        if (nt != juce::dontSendNotification && onChange) onChange();
    }
    bool isFavourite() const { return selId > 0 && Config::get().isFavStyle (kind, nameOf (selId - 1)); }
    void toggleFavourite()
    {
        if (selId <= 0) return;
        Config::get().setFavStyle (kind, nameOf (selId - 1), ! isFavourite());
        Config::get().save();
        repaint();
        if (onFavouriteChanged) onFavouriteChanged();
    }
    std::function<void()> onFavouriteChanged;

    // a style the menu lists next to the current one (dir = +1 / -1), wrapping round
    void step (int dir)
    {
        std::vector<int> order;
        for (const auto& g : groups) for (int i : g.items) order.push_back (i + 1);
        if (order.empty()) return;
        auto it = std::find (order.begin(), order.end(), selId);
        int k = it == order.end() ? 0 : (int) (it - order.begin()) + dir;
        k = (k % (int) order.size() + (int) order.size()) % (int) order.size();
        setSelectedId (order[(size_t) k]);
    }

    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (th.field);
        g.fillRoundedRectangle (r, th.retro ? 0.0f : 5.0f);
        g.setColour (hasKeyboardFocus (false) ? th.accent : th.border.interpolatedWith (th.text, 0.25f));
        g.drawRoundedRectangle (r, th.retro ? 0.0f : 5.0f, 1.0f);
        juce::Path star;
        star.addStar ({ 14.0f, r.getCentreY() }, 5, 3.2f, 7.0f);
        if (isFavourite()) { g.setColour (juce::Colour (0xffffc83d)); g.fillPath (star); }
        else { g.setColour (th.textDim.withAlpha (0.5f)); g.strokePath (star, juce::PathStrokeType (1.0f)); }
        g.setColour (th.text);
        g.setFont (uiFont (13.5f));
        g.drawText (selId > 0 ? nameOf (selId - 1) : juce::String ("(choose a style)"), 28, 0, getWidth() - 50, getHeight(), juce::Justification::centredLeft, true);
        juce::Path arrow;
        const float cx = (float) getWidth() - 14.0f, cy = (float) getHeight() * 0.5f;
        arrow.addTriangle (cx - 4.0f, cy - 2.0f, cx + 4.0f, cy - 2.0f, cx, cy + 3.0f);
        g.setColour (th.textDim);
        g.fillPath (arrow);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        grabKeyboardFocus();
        if (e.x < 28) { toggleFavourite(); return; }   // the star on the left keeps the shown style as a favourite
        open();
    }
    // (only when the picker has the focus: scrolling a dialog past it must not change the style by accident)
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (hasKeyboardFocus (false) && w.deltaY != 0.0f) step (w.deltaY > 0 ? -1 : 1);
        else if (auto* p = getParentComponent()) p->mouseWheelMove (e.getEventRelativeTo (p), w);
    }
    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::downKey) { step (1); return true; }
        if (k == juce::KeyPress::upKey) { step (-1); return true; }
        if (k == juce::KeyPress::returnKey || k == juce::KeyPress::spaceKey) { open(); return true; }
        return false;
    }
    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType) override { repaint(); }

    void open()
    {
        auto* pop = new StylePopup (groups, nameOf, kind, selId);
        juce::Component::SafePointer<StylePicker> safe (this);
        pop->onPick = [safe] (int id) { if (safe != nullptr) safe->setSelectedId (id); };
        pop->onFavChanged = [safe] { if (safe != nullptr) { safe->repaint(); if (safe->onFavouriteChanged) safe->onFavouriteChanged(); } };
        juce::CallOutBox::launchAsynchronously (std::unique_ptr<juce::Component> (pop), getScreenBounds(), nullptr);
    }

private:
    const std::vector<StyleGroup>& groups;
    std::function<juce::String (int)> nameOf;
    char kind;
    int selId = 0;
};
}
