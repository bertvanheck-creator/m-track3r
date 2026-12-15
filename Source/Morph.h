#pragma once
#include "Song.h"

namespace tk
{
// Pattern morphing: every cell position gets a fixed random threshold, so at amount x a cell shows pattern B when its threshold
// is below x and pattern A otherwise. Going from 0 to 1 therefore turns A into B cell by cell and never flips a cell back, which
// makes a chain of morphs a smooth transition (breakdowns, build-ups). The length is interpolated too.
inline float morphThreshold (unsigned seed, int r, int t)
{
    unsigned h = seed * 2654435761u + (unsigned) r * 40503u + (unsigned) t * 9973u;
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; h *= 3266489917u; h ^= h >> 16;
    return (float) (h & 0xffffff) / 16777216.0f;
}

inline Pattern morphPatterns (const Pattern& a, const Pattern& b, float amount, unsigned seed)
{
    const int rows = juce::jlimit (1, 512, juce::roundToInt (a.numRows + (b.numRows - a.numRows) * amount));
    Pattern out (rows);
    out.name = juce::String (juce::roundToInt (amount * 100.0f)) + "% " + a.name + " > " + b.name;
    for (int r = 0; r < rows; ++r)
    {
        const int ra = juce::jmin (a.numRows - 1, r * a.numRows / rows), rb = juce::jmin (b.numRows - 1, r * b.numRows / rows);
        for (int t = 0; t < kMaxTracks; ++t)
            out.at (r, t) = morphThreshold (seed, r, t) < amount ? b.at (rb, t) : a.at (ra, t);
    }
    out.lanes = amount < 0.5f ? a.lanes : b.lanes;
    return out;
}

class MorphDialog : public juce::Component
{
public:
    // create: the new patterns (in order from A towards B); insert tells whether they go into the order list after the current slot
    std::function<void (std::vector<Pattern>, bool insert)> onCreate;

    MorphDialog (Song& s, int currentPattern) : song (s)
    {
        auto fill = [this] (juce::ComboBox& cb)
        {
            for (int i = 0; i < (int) song.patterns.size(); ++i)
                cb.addItem (juce::String::formatted ("%02d  ", i) + (song.patterns[(size_t) i].name.isEmpty() ? "Pattern " + juce::String (i) : song.patterns[(size_t) i].name), i + 1);
        };
        fill (fromBox); fill (toBox);
        fromBox.setSelectedId (currentPattern + 1, juce::dontSendNotification);
        toBox.setSelectedId (juce::jmin ((int) song.patterns.size(), currentPattern + 2), juce::dontSendNotification);
        for (auto* c : { &fromBox, &toBox }) addAndMakeVisible (c);
        for (auto* l : { &fromLbl, &toLbl, &stepsLbl, &seedLbl, &infoLbl })
        {
            addAndMakeVisible (l);
        }
        fromLbl.setText ("From pattern (A):", juce::dontSendNotification);
        toLbl.setText ("To pattern (B):", juce::dontSendNotification);
        stepsLbl.setText ("Steps:", juce::dontSendNotification);
        seedLbl.setText ("Seed:", juce::dontSendNotification);
        infoLbl.setText ("Creates new patterns between A and B: with 3 steps you get 25 %, 50 % and 75 % of the way. A cell that has turned into B never goes back, so the chain plays as a smooth transition.", juce::dontSendNotification);
        infoLbl.setJustificationType (juce::Justification::topLeft);
        steps.setSliderStyle (juce::Slider::IncDecButtons);
        steps.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 40, 22);
        steps.setRange (1, 8, 1); steps.setValue (3, juce::dontSendNotification);
        seed.setSliderStyle (juce::Slider::IncDecButtons);
        seed.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 60, 22);
        seed.setRange (1, 9999, 1); seed.setValue (7, juce::dontSendNotification);
        addAndMakeVisible (steps); addAndMakeVisible (seed);
        insertToggle.setToggleState (true, juce::dontSendNotification);
        addAndMakeVisible (insertToggle);
        createBtn.onClick = [this]
        {
            const int a = fromBox.getSelectedId() - 1, b = toBox.getSelectedId() - 1;
            if (a < 0 || b < 0 || a >= (int) song.patterns.size() || b >= (int) song.patterns.size() || ! onCreate) return;
            std::vector<Pattern> out;
            const int n = (int) steps.getValue();
            for (int i = 1; i <= n; ++i)
                out.push_back (morphPatterns (song.patterns[(size_t) a], song.patterns[(size_t) b], (float) i / (float) (n + 1), (unsigned) seed.getValue()));
            onCreate (std::move (out), insertToggle.getToggleState());
        };
        addAndMakeVisible (createBtn);
        setSize (440, 310);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        auto row = [&] (juce::Label& l, juce::Component& c, int w = -1)
        {
            auto line = r.removeFromTop (26);
            l.setBounds (line.removeFromLeft (130));
            c.setBounds (w > 0 ? line.removeFromLeft (w) : line);
            r.removeFromTop (8);
        };
        row (fromLbl, fromBox); row (toLbl, toBox); row (stepsLbl, steps, 110); row (seedLbl, seed, 130);
        insertToggle.setBounds (r.removeFromTop (24)); r.removeFromTop (6);
        createBtn.setBounds (r.removeFromBottom (28).removeFromRight (150));
        infoLbl.setBounds (r);
    }

private:
    Song& song;
    juce::ComboBox fromBox, toBox;
    juce::Label fromLbl, toLbl, stepsLbl, seedLbl, infoLbl;
    juce::Slider steps, seed;
    juce::ToggleButton insertToggle { "Insert the new patterns into the order list after the current slot" };
    juce::TextButton createBtn { "Create morph patterns" };
};
}
