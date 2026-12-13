#pragma once
// Help > About M-Track3r and licences (0.3.252): the program's name and version, and the licences and trademark lines of the third-party
// software inside it. The text is assets/THIRD_PARTY_NOTICES.txt (made by tools/make_notices.py), built into the exe; the installer
// also puts the same file next to the program.
#include <juce_gui_basics/juce_gui_basics.h>
#include "Config.h"
#include "NoticesData.h"

namespace tk
{
inline juce::String thirdPartyNotices()
{
    return juce::String::createStringFromData (NoticesData::THIRD_PARTY_NOTICES_txt, NoticesData::THIRD_PARTY_NOTICES_txtSize).replace ("\r\n", "\n");
}

struct AboutPanel : juce::Component
{
    AboutPanel()
    {
        const auto& th = Config::get().theme();
        text.setMultiLine (true, false);
        text.setReadOnly (true);
        text.setScrollbarsShown (true);
        text.setCaretVisible (false);
        text.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::plain)));
        text.setColour (juce::TextEditor::backgroundColourId, th.field);
        text.setColour (juce::TextEditor::textColourId, th.text);
        text.setColour (juce::TextEditor::outlineColourId, th.border);
        text.setColour (juce::TextEditor::focusedOutlineColourId, th.border);
        text.setColour (juce::TextEditor::highlightColourId, th.selection.withAlpha (0.5f));
        text.setText (thirdPartyNotices(), false);
        text.setCaretPosition (0);
        addAndMakeVisible (text);

        copy.onClick = [this] { juce::SystemClipboard::copyTextToClipboard (text.getText()); copy.setButtonText ("Copied"); };
        close.onClick = [this] { if (auto* w = findParentComponentOfClass<juce::DialogWindow>()) w->exitModalState (0); };
        addAndMakeVisible (copy);
        addAndMakeVisible (close);
        setSize (760, 620);
    }

    void paint (juce::Graphics& g) override
    {
        const auto& th = Config::get().theme();
        g.fillAll (th.card);
        auto head = getLocalBounds().removeFromTop (headH).reduced (20, 14).toFloat();

        // "M-Track3r" with the 3 in the accent colour (as on the splash)
        g.setFont (juce::Font (juce::FontOptions (uiFamily(), 34.0f, juce::Font::bold)).withExtraKerningFactor (-0.015f));
        const auto font = g.getCurrentFont();
        float x = head.getX();
        const char* parts[3] = { "M-Track", "3", "r" };
        for (int i = 0; i < 3; ++i)
        {
            const float w = juce::GlyphArrangement::getStringWidth (font, parts[i]);
            g.setColour (i == 1 ? th.accent : th.text);
            g.drawText (parts[i], juce::Rectangle<float> (x, head.getY(), w + 40.0f, 40.0f), juce::Justification::centredLeft, false);
            x += w;
        }
        g.setColour (th.textDim);
        g.setFont (juce::FontOptions (15.0f));
        g.drawText ("version " + juce::JUCEApplication::getInstance()->getApplicationVersion(), juce::Rectangle<float> (x + 14.0f, head.getY() + 9.0f, 300.0f, 26.0f),
                    juce::Justification::centredLeft, false);
        g.setColour (th.text);
        g.drawText ("Third-party software, licences and trademarks", juce::Rectangle<float> (head.getX(), head.getY() + 46.0f, head.getWidth(), 22.0f),
                    juce::Justification::centredLeft, false);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (20, 0);
        r.removeFromTop (headH);
        auto buttons = r.removeFromBottom (56).withSizeKeepingCentre (r.getWidth(), 30);
        close.setBounds (buttons.removeFromRight (100));
        buttons.removeFromRight (10);
        copy.setBounds (buttons.removeFromRight (130));
        text.setBounds (r);
    }

    juce::TextEditor text;
    juce::TextButton copy { "Copy all" }, close { "Close" };
    static constexpr int headH = 100;
};
} // namespace tk
