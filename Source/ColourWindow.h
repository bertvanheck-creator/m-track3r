#pragma once
#include "ColourPick.h"
#include "Look.h"

namespace tk
{
// Set by the main window: opens the Colors window (so the configuration dialog can offer it too).
inline std::function<void()>& openColoursWindow() { static std::function<void()> f; return f; }

// The Colors window: every colour of the current scheme with a swatch to change it and a button to take the scheme's own back.
// The user's colours are kept per scheme, so each scheme can have its own set.
class ColoursPanel : public juce::Component, private juce::Timer
{
public:
    explicit ColoursPanel (std::function<void()> changed) : onChanged (std::move (changed))
    {
        const auto th = Config::get().theme();
        schemeLbl.setText ("Color scheme:", juce::dontSendNotification);
        scheme.addItemList (themeNames(), 1);
        scheme.setText (Config::get().scheme, juce::dontSendNotification);
        scheme.onChange = [this] { Config::get().scheme = scheme.getText(); apply(); };
        resetAll.setButtonText ("Reset all");
        resetAll.setTooltip ("Takes back all your own colors of this scheme");
        resetAll.onClick = [this] { Config::get().clearOwnColours(); Config::get().chordColour = 0; apply(); };
        hint.setText ("Click a color to change it. Your colors are remembered for each scheme separately.", juce::dontSendNotification);
        hint.setFont (uiFont (11.5f));
        for (juce::Component* c : std::initializer_list<juce::Component*> { &schemeLbl, &scheme, &resetAll, &hint, &view }) addAndMakeVisible (c);

        const char* group = "";
        for (const auto& e : colourEntries())
        {
            if (juce::String (group) != e.group)
            {
                group = e.group;
                auto* h = heads.add (new juce::Label());
                h->setText (group, juce::dontSendNotification);
                h->setFont (uiFont (13.5f, true));
                inner.addAndMakeVisible (h);
                order.push_back ({ true, heads.size() - 1 });
            }
            auto* r = rows.add (new Row());
            r->entry = &e;
            r->name.setText (e.label, juce::dontSendNotification);
            r->swatch.colour = [f = e.field] { return Config::get().theme().*f; };
            r->swatch.onClick = [this, r]
            {
                juce::Component::SafePointer<ColoursPanel> sp (this);
                launchColourPicker (r->swatch, Config::get().theme().*(r->entry->field), [sp, key = r->entry->key] (juce::Colour c)
                {
                    Config::get().setOwnColour (key, c);
                    if (sp != nullptr) sp->apply();
                });
            };
            r->swatch.onRightClick = [this, r] { Config::get().clearOwnColour (r->entry->key); apply(); };
            r->reset.setButtonText ("Default");
            r->reset.onClick = [this, r] { Config::get().clearOwnColour (r->entry->key); if (juce::String (r->entry->key) == "chordTint") Config::get().chordColour = 0; apply(); };
            for (juce::Component* c : std::initializer_list<juce::Component*> { &r->name, &r->swatch, &r->reset, &r->hex }) inner.addAndMakeVisible (c);
            r->hex.setFont (monoFont (11.0f));
            order.push_back ({ false, rows.size() - 1 });
        }
        view.setViewedComponent (&inner, false);
        view.setScrollBarsShown (true, false);
        refresh();
        setSize (520, 660);
        startTimer (500);
        juce::ignoreUnused (th);
    }

    void paint (juce::Graphics& g) override { g.fillAll (Config::get().theme().card); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        auto top = r.removeFromTop (28);
        schemeLbl.setBounds (top.removeFromLeft (100));
        scheme.setBounds (top.removeFromLeft (190));
        resetAll.setBounds (top.removeFromRight (100));
        r.removeFromTop (6);
        hint.setBounds (r.removeFromTop (20));
        r.removeFromTop (6);
        view.setBounds (r);
        const int w = r.getWidth() - view.getScrollBarThickness() - 4;
        int y = 0;
        for (auto& o : order)
        {
            if (o.head) { y += y > 0 ? 10 : 0; heads[o.index]->setBounds (0, y, w, 26); y += 30; continue; }
            auto* row = rows[o.index];
            juce::Rectangle<int> a (8, y, w - 8, 26);
            row->reset.setBounds (a.removeFromRight (84));
            a.removeFromRight (8);
            row->hex.setBounds (a.removeFromRight (70));
            a.removeFromRight (6);
            row->swatch.setBounds (a.removeFromRight (90).reduced (0, 1));
            a.removeFromRight (8);
            row->name.setBounds (a);
            y += 30;
        }
        inner.setSize (w, y + 4);
    }

private:
    struct Row { const ColourEntry* entry = nullptr; juce::Label name, hex; ColourSwatch swatch; juce::TextButton reset; };
    struct Item { bool head; int index; };

    void apply()
    {
        Config::get().save();
        if (onChanged) onChanged();
        refresh();
    }

    void refresh()
    {
        const auto th = Config::get().theme();
        if (scheme.getText() != Config::get().scheme) scheme.setText (Config::get().scheme, juce::dontSendNotification);
        for (auto* l : { &schemeLbl, &hint }) l->setColour (juce::Label::textColourId, l == &hint ? th.textDim : th.text);
        for (auto* h : heads) h->setColour (juce::Label::textColourId, th.accent2);
        for (auto* r : rows)
        {
            const bool own = Config::get().hasOwnColour (r->entry->key);
            r->name.setColour (juce::Label::textColourId, th.text);
            r->hex.setColour (juce::Label::textColourId, own ? th.text : th.textDim);
            r->hex.setText ("#" + (th.*(r->entry->field)).toDisplayString (false), juce::dontSendNotification);
            r->reset.setEnabled (own);
            r->swatch.repaint();
        }
        last = Config::get().scheme;
        repaint();
    }

    void timerCallback() override { if (last != Config::get().scheme) refresh(); }   // the scheme was changed somewhere else

    std::function<void()> onChanged;
    juce::Label schemeLbl, hint;
    juce::ComboBox scheme;
    juce::TextButton resetAll;
    juce::Viewport view;
    juce::Component inner;
    juce::OwnedArray<juce::Label> heads;
    juce::OwnedArray<Row> rows;
    std::vector<Item> order;
    juce::String last;
};
} // namespace tk
