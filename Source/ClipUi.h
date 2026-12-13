#pragma once
#include "Song.h"
#include "Config.h"

namespace tk
{
// Clip colours (0.3.82): shared by the lane view and the session view. A pattern has a palette index (Pattern::colour); without one the colour
// comes from the pattern number, as before.
constexpr int kNumClipColours = 12;
inline juce::Colour clipPaletteColour (int idx)
{
    static const juce::uint32 pal[kNumClipColours] = { 0xffe8606b, 0xfff08c4b, 0xfff2b84b, 0xffa6d24f, 0xff3ddc84, 0xff3cc4c4,
                                                       0xff5bc0f0, 0xff5b8def, 0xffb07cf0, 0xffe56fb3, 0xffb59a7a, 0xff9aa3b2 };
    return juce::Colour (pal[juce::jlimit (0, kNumClipColours - 1, idx)]);
}
inline juce::Colour clipColour (const Pattern& p, int patternIndex, const Theme& th)
{
    if (p.colour >= 0 && p.colour < kNumClipColours) return clipPaletteColour (p.colour).withMultipliedSaturation (th.dark ? 0.75f : 0.9f).withMultipliedBrightness (th.dark ? 0.8f : 0.95f);
    return juce::Colour::fromHSV ((float) ((patternIndex * 47) % 360) / 360.0f, th.dark ? 0.45f : 0.35f, th.dark ? 0.55f : 0.80f, 1.0f);
}
// A sub-menu "Colour" with an automatic entry and the twelve colours: ids baseId (automatic) .. baseId + 12.
inline juce::PopupMenu clipColourMenu (int baseId, int current)
{
    juce::PopupMenu m;
    m.addItem (baseId, "Automatic", true, current < 0);
    for (int c = 0; c < kNumClipColours; ++c) m.addColouredItem (baseId + 1 + c, "Colour " + juce::String (c + 1), clipPaletteColour (c), true, current == c);
    return m;
}
}
