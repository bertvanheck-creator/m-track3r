#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// 0.3.264: names for screen readers. A slider, a box or a picture button has no words of its own; this gives each of them the words a person sees
// beside it: its own name, else the label to its left (or just above it), else the first words of its tooltip. Names that are set by hand stay.
namespace tk::a11y
{
inline juce::String head (const juce::String& tip)   // "Main volume (double-click: 80 %)" -> "Main volume"
{
    int n = tip.length();
    for (const char* s : { ": ", ". ", " (", "\n", ", " }) { const int i = tip.indexOf (s); if (i > 0) n = juce::jmin (n, i); }
    auto t = tip.substring (0, n).trim().trimCharactersAtEnd (".:");
    return t.length() > 70 ? t.substring (0, 70) : t;
}
inline juce::String besideOf (const juce::Component& c)
{
    const auto* p = c.getParentComponent();
    if (p == nullptr) return {};
    const auto b = c.getBounds();
    juce::String best; int bestD = 90;
    for (auto* k : p->getChildren())
        if (auto* l = dynamic_cast<juce::Label*> (k); l != nullptr && l != &c && l->isVisible() && ! l->isEditable() && l->getText().trim().isNotEmpty() && l->getText().length() < 40)
        {
            const auto r = l->getBounds();
            int d = 1000;
            if (r.getRight() <= b.getX() + 6 && r.getCentreY() >= b.getY() - 4 && r.getCentreY() <= b.getBottom() + 4) d = b.getX() - r.getRight();
            else if (r.getBottom() <= b.getY() + 6 && r.getX() < b.getRight() && r.getRight() > b.getX()) d = 20 + b.getY() - r.getBottom();
            if (d < bestD) { bestD = d; best = l->getText().trim(); }
        }
    return best;
}
inline bool wordy (const juce::String& s) { return s.containsAnyOf ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ") && s.length() > 1; }
inline int nameAll (juce::Component& c, int depth = 0)
{
    int n = 0;
    auto* btn = dynamic_cast<juce::Button*> (&c);
    if (c.getTitle().isEmpty() && (btn != nullptr || dynamic_cast<juce::Slider*> (&c) != nullptr || dynamic_cast<juce::ComboBox*> (&c) != nullptr || dynamic_cast<juce::TextEditor*> (&c) != nullptr))
    {
        auto* tip = dynamic_cast<juce::SettableTooltipClient*> (&c);
        const auto t = tip != nullptr ? tip->getTooltip() : juce::String();
        juce::String s;
        if (btn != nullptr) { if (! wordy (btn->getButtonText())) s = head (t); if (s.isEmpty() && ! wordy (btn->getButtonText())) s = c.getName(); }
        else { if (wordy (c.getName())) s = c.getName(); if (s.isEmpty()) s = besideOf (c); if (s.isEmpty()) s = head (t); }
        if (s.isNotEmpty()) { c.setTitle (s); if (t.isNotEmpty() && t != s) c.setHelpText (t); ++n; }
    }
    if (depth < 24) for (auto* k : c.getChildren()) n += nameAll (*k, depth + 1);
    return n;
}
inline int nameEverything() { int n = 0; auto& d = juce::Desktop::getInstance(); for (int i = 0; i < d.getNumComponents(); ++i) if (auto* c = d.getComponent (i)) if (c->isShowing()) n += nameAll (*c); return n; }

// A view that is drawn as one picture: a screen reader hears its name and, as its value, what is under the cursor
class ReadOut : public juce::AccessibilityHandler
{
public:
    ReadOut (juce::Component& c, std::function<juce::String()> f) : AccessibilityHandler (c, juce::AccessibilityRole::staticText, {}, Interfaces { std::make_unique<Val> (std::move (f)) }) {}
private:
    struct Val : juce::AccessibilityTextValueInterface
    {
        explicit Val (std::function<juce::String()> x) : f (std::move (x)) {}
        bool isReadOnly() const override { return true; }
        juce::String getCurrentValueAsString() const override { return f ? f() : juce::String(); }
        void setValueAsString (const juce::String&) override {}
        std::function<juce::String()> f;
    };
};
}
