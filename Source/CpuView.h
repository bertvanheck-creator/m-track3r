#pragma once
#include "Engine.h"
#include "Look.h"
#include "TrackColour.h"

// Performance (0.3.221, Window > Performance...): what the audio costs, track by track, measured in the audio thread (Engine::trackCpu); the heaviest
// tracks; a freeze offered for heavy tracks that have not changed for a while; and the dropouts (blocks the audio card got too late).
namespace tk
{
class CpuPanel : public juce::Component, private juce::Timer
{
public:
    static constexpr double kStableSec = 600.0;   // a heavy track that has not changed for 10 minutes is offered for freezing
    static constexpr float kHeavy = 0.04f;        // ... when it takes at least 4 % of the block

    CpuPanel (Song& s, Engine& e) : song (s), engine (e)
    {
        freezeBtn.setToggleState (true, juce::dontSendNotification);   // (drawn lit: the main button)
        freezeBtn.onClick = [this] { if (onFreeze && ! offer.empty()) { auto v = offer; onFreeze (v); } };
        addChildComponent (freezeBtn);
        notNowBtn.setButtonText ("Not now");
        notNowBtn.onClick = [this] { for (int t : offer) dismissed[t] = juce::Time::getMillisecondCounter(); refresh(); };
        addChildComponent (notNowBtn);
        bufferBtn.setButtonText ("Audio settings...");
        bufferBtn.setTooltip ("A bigger buffer gives the computer more time for every block (the sound comes a little later when you play live)");
        bufferBtn.onClick = [this] { if (onAudioSettings) onAudioSettings(); };
        addChildComponent (bufferBtn);
        setSize (560, 660);
        refresh();
        startTimerHz (5);
    }

    std::function<juce::String()> deviceText;          // "buffer 128 · 48 kHz"
    std::function<double (int)> stableSeconds;         // how long a track (leader) has been the same (its notes, effects, automation); < 0 unknown
    std::function<juce::String (int)> trackDesc;       // instrument and effects of a track, for the list
    std::function<void (std::vector<int>)> onFreeze;
    std::function<void()> onAudioSettings;

    const std::vector<int>& offered() const { return offer; }   // (tests)
    int testDrops() const { return (int) drops.size(); }
    void refresh()
    {
        // the heaviest tracks (leaders), and the master as one more line
        rows.clear();
        int num = 0;
        for (int t = 0; t < song.numTracks; ++t)
        {
            if (song.tracks[t].joined) continue;
            ++num;
            const float c = engine.trackCpu (t);
            rows.push_back ({ t, num, c });
        }
        float tracks = 0.0f;
        for (const auto& r : rows) tracks += r.cpu;
        tracksSum = tracks;
        rows.push_back ({ -1, 0, engine.trackCpu (kMaxTracks) });
        std::stable_sort (rows.begin(), rows.end(), [] (const Row& a, const Row& b) { return a.cpu > b.cpu; });
        if (rows.size() > 5) rows.resize (5);
        // a freeze to offer: at most two heavy tracks that have not changed for a while and are not frozen yet
        offer.clear();
        offerShare = 0.0f;
        minStable = 1.0e9;
        const auto now = juce::Time::getMillisecondCounter();
        for (const auto& r : rows)
        {
            if (r.track < 0 || r.cpu < kHeavy || (int) offer.size() >= 2) continue;
            const auto& tr = song.tracks[r.track];
            if (tr.freezeInst >= 0 || tr.inst < 0) continue;
            if (auto it = dismissed.find (r.track); it != dismissed.end() && now - it->second < 30u * 60u * 1000u) continue;
            const double st = stableSeconds ? stableSeconds (r.track) : -1.0;
            if (st < kStableSec) continue;
            offer.push_back (r.track);
            offerShare += r.cpu;
            minStable = juce::jmin (minStable, st);
        }
        juce::String names;
        for (size_t i = 0; i < offer.size(); ++i) names << (i == 0 ? "" : " and ") << label (offer[i]);
        freezeBtn.setButtonText (offer.size() > 1 ? "Freeze both" : "Freeze it");
        offerTitle = "Freeze " + names;
        freezeBtn.setVisible (! offer.empty());
        notNowBtn.setVisible (! offer.empty());
        // dropouts in the last five minutes
        drops.clear();
        const int n = engine.dropoutCount();
        for (int i = juce::jmax (0, n - Engine::kDropLog); i < n; ++i)
        {
            juce::uint32 when = 0; int where = -1;
            engine.dropoutAt (i, when, where);
            if (now - when <= 5u * 60u * 1000u) drops.push_back (where);
        }
        bufferBtn.setVisible (! drops.empty());
        resized();
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        g.fillAll (th.card);
        auto r = getLocalBounds().reduced (22, 18);
        g.setColour (th.text); g.setFont (uiFont (19.0f, true));
        g.drawText ("Performance", r.getX(), r.getY(), 260, 26, juce::Justification::centredLeft);
        if (deviceText)
        {
            const auto dt = deviceText();
            g.setFont (uiFont (11.0f, true));
            const int w = (int) std::ceil (juce::GlyphArrangement::getStringWidth (uiFont (11.0f, true), dt)) + 16;
            auto pill = juce::Rectangle<float> ((float) (r.getRight() - w), (float) r.getY() + 3.0f, (float) w, 20.0f);
            g.setColour (th.border.brighter (0.3f)); g.drawRoundedRectangle (pill.reduced (0.5f), 5.0f, 1.0f);
            g.setColour (th.textDim); g.drawText (dt, pill.toNearestInt(), juce::Justification::centred);
        }
        g.setColour (th.textDim); g.setFont (uiFont (12.0f));
        g.drawText (engine.isPlaying() || engine.blockCpu() > 0.02f ? "What every track costs, measured in the audio thread."
                                                                   : "Press Play: the numbers are measured while the song plays.",
                    r.getX(), r.getY() + 28, r.getWidth(), 16, juce::Justification::centredLeft);

        // the ring: the share of the block time the whole block took
        // (the shares are smoothed one by one: their sum and the block can drift apart a little; the ring shows the larger, so the parts never add up to more than the whole)
        const float blk = juce::jmax (engine.blockCpu(), tracksSum + engine.trackCpu (kMaxTracks)), pk = juce::jmax (engine.blockCpuPeak(), blk);
        const auto ring = juce::Rectangle<float> ((float) r.getX(), (float) r.getY() + 58.0f, 130.0f, 130.0f);
        {
            const float a0 = -juce::MathConstants<float>::pi * 0.75f, span = juce::MathConstants<float>::pi * 1.5f;   // (from 7:30 round to 4:30)
            juce::Path bg; bg.addCentredArc (ring.getCentreX(), ring.getCentreY(), 52.0f, 52.0f, 0.0f, a0, a0 + span, true);
            g.setColour (th.border.brighter (0.3f)); g.strokePath (bg, juce::PathStrokeType (10.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            juce::Path fg; fg.addCentredArc (ring.getCentreX(), ring.getCentreY(), 52.0f, 52.0f, 0.0f, a0, a0 + span * juce::jlimit (0.0f, 1.0f, blk), true);
            g.setColour (blk >= 0.8f ? th.danger : th.accent);
            if (blk > 0.005f) g.strokePath (fg, juce::PathStrokeType (10.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (th.text); g.setFont (uiFont (26.0f, true));
            g.drawText (pct (blk), ring.withTrimmedBottom (14.0f).toNearestInt(), juce::Justification::centred);
            g.setColour (th.textDim); g.setFont (uiFont (11.0f));
            g.drawText ("of the block time", ring.withTrimmedTop (68.0f).withHeight (16.0f).toNearestInt(), juce::Justification::centred);
        }
        // the bars next to it
        struct Bar { const char* name; float v; bool warn; };
        const Bar bars[] = { { "Tracks", tracksSum, false }, { "Master and the rest", engine.trackCpu (kMaxTracks), false }, { "Peak (last seconds)", pk, pk >= 0.9f }, { "Spare", juce::jmax (0.0f, 1.0f - blk), blk >= 0.8f } };
        int by = (int) ring.getY() + 8;
        for (const auto& b : bars)
        {
            const int x0 = (int) ring.getRight() + 26, w = r.getRight() - x0;
            g.setColour (th.textDim); g.setFont (uiFont (13.0f));
            g.drawText (b.name, x0, by, 150, 24, juce::Justification::centredLeft);
            auto tr = juce::Rectangle<float> ((float) x0 + 150.0f, (float) by + 10.0f, (float) w - 210.0f, 4.0f);
            g.setColour (th.border.brighter (0.3f)); g.fillRoundedRectangle (tr, 2.0f);
            g.setColour (b.warn ? th.danger : th.accent); g.fillRoundedRectangle (tr.withWidth (tr.getWidth() * juce::jlimit (0.0f, 1.0f, b.v)), 2.0f);
            g.setColour (b.warn ? th.danger : th.text); g.setFont (uiFont (13.0f, true));
            g.drawText (pct (b.v), r.getRight() - 56, by, 56, 24, juce::Justification::centredRight);
            by += 29;
        }

        // the heaviest
        int y = (int) ring.getBottom() + 18;
        g.setColour (th.textDim); g.setFont (uiFont (10.5f, true));
        g.drawText ("HEAVIEST", r.getX(), y, 200, 14, juce::Justification::centredLeft);
        y += 20;
        for (size_t i = 0; i < rows.size(); ++i)
        {
            const auto& row = rows[i];
            auto lr = juce::Rectangle<int> (r.getX(), y, r.getWidth(), 40);
            if (i == 0 && row.cpu >= kHeavy)
            {
                g.setColour (th.accent.withAlpha (0.14f)); tk::sqFill (g, lr.toFloat(), 8.0f);
                g.setColour (th.accent); g.fillRoundedRectangle ((float) lr.getX(), (float) lr.getY() + 6.0f, 3.0f, 28.0f, 1.5f);
            }
            g.setColour (row.track >= 0 ? trackHue (row.num - 1) : th.border.brighter (0.4f));
            g.fillEllipse ((float) lr.getX() + 14.0f, (float) lr.getCentreY() - 4.0f, 8.0f, 8.0f);
            g.setColour (th.text); g.setFont (uiFont (13.0f, true));
            const juce::String nm = row.track >= 0 ? label (row.track) : juce::String ("Master and the rest");
            const int nw = (int) std::ceil (juce::GlyphArrangement::getStringWidth (uiFont (13.0f, true), nm)) + 12;
            g.drawText (nm, lr.getX() + 32, lr.getY(), nw, 40, juce::Justification::centredLeft);
            g.setColour (th.textDim); g.setFont (uiFont (12.0f));
            const juce::String d = row.track >= 0 ? (trackDesc ? trackDesc (row.track) : juce::String()) : juce::String ("master effects, frozen tracks, the rest of the block");
            g.drawText (d, lr.getX() + 32 + nw, lr.getY(), lr.getWidth() - nw - 110, 40, juce::Justification::centredLeft, true);
            g.setColour (row.cpu >= 0.12f ? th.danger : th.text); g.setFont (uiFont (13.0f, true));
            g.drawText (pct (row.cpu), lr.getRight() - 70, lr.getY(), 58, 40, juce::Justification::centredRight);
            y += 44;
        }

        // the freeze that is offered
        if (! offer.empty())
        {
            g.setColour (th.accent.withAlpha (0.10f)); tk::sqFill (g, offerR.toFloat(), 10.0f);
            g.setColour (th.accent.withAlpha (0.5f)); tk::sqDraw (g, offerR.toFloat().reduced (0.5f), 10.0f, 1.0f);
            g.setColour (th.text); g.setFont (uiFont (14.0f, true));
            g.drawText (offerTitle, offerR.getX() + 16, offerR.getY() + 12, offerR.getWidth() - 32, 18, juce::Justification::centredLeft, true);
            g.setColour (th.textDim); g.setFont (uiFont (12.0f));
            g.drawFittedText ((offer.size() > 1 ? "They have" : "It has") + juce::String (" not changed for ") + juce::String ((int) (minStable / 60.0)) + " minutes. Freezing frees about "
                                  + pct (offerShare) + "; " + (offer.size() > 1 ? "they" : "it") + " can be unfrozen any time from the track menu.",
                              offerR.getX() + 16, offerR.getY() + 34, offerR.getWidth() - 32, 34, juce::Justification::topLeft, 2);
        }
        else
        {
            g.setColour (th.textDim); g.setFont (uiFont (12.0f));
            g.drawFittedText ("A track that takes " + pct (kHeavy) + " or more and has not changed for " + juce::String ((int) (kStableSec / 60.0))
                                  + " minutes is offered here for freezing: its sound is rendered once and played back, which costs almost nothing.",
                              offerR.getX(), offerR.getY() + 6, offerR.getWidth(), 40, juce::Justification::topLeft, 3);
        }
        // dropouts
        g.setFont (uiFont (12.0f));
        g.setColour (drops.empty() ? th.textDim : th.danger);
        juce::String dt;
        if (drops.empty()) dt = "No dropouts in the last 5 minutes.";
        else
        {
            dt << (int) drops.size() << (drops.size() == 1 ? " dropout" : " dropouts") << " in the last 5 minutes";
            juce::StringArray at;
            for (int w : drops) if (w >= 0 && at.size() < 3) at.add ("order " + juce::String (w / 1000).paddedLeft ('0', 2) + " row " + juce::String (w % 1000).paddedLeft ('0', 2));
            if (! at.isEmpty()) dt << " (at " << at.joinIntoString (", ") << ")";
            dt << ".";
        }
        g.drawText (dt, r.getX(), dropY, r.getWidth() - (drops.empty() ? 0 : 150), 30, juce::Justification::centredLeft, true);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (22, 18);
        const int listBottom = r.getY() + 58 + 130 + 18 + 20 + (int) rows.size() * 44;
        offerR = { r.getX(), listBottom + 10, r.getWidth(), offer.empty() ? 50 : 118 };
        freezeBtn.setBounds (offerR.getX() + 16, offerR.getBottom() - 44, 120, 30);
        notNowBtn.setBounds (freezeBtn.getRight() + 8, freezeBtn.getY(), 90, 30);
        dropY = offerR.getBottom() + 12;
        bufferBtn.setBounds (r.getRight() - 140, dropY, 140, 30);
    }

private:
    struct Row { int track; int num; float cpu; };
    static juce::String pct (float v) { const int p = juce::roundToInt (v * 100.0f); return (v > 0.0005f && p == 0 ? juce::String ("<1") : juce::String (p)) + " %"; }
    juce::String label (int t) const
    {
        int num = 0;
        for (int k = 0; k <= t && k < song.numTracks; ++k) num += song.tracks[k].joined ? 0 : 1;
        return juce::String (num).paddedLeft ('0', 2) + " " + song.tracks[t].name;
    }
    void timerCallback() override { refresh(); }

    Song& song;
    Engine& engine;
    std::vector<Row> rows;
    float tracksSum = 0.0f, offerShare = 0.0f;
    double minStable = 0.0;
    std::vector<int> offer, drops;
    std::map<int, juce::uint32> dismissed;
    juce::String offerTitle;
    juce::TextButton freezeBtn, notNowBtn, bufferBtn;
    juce::Rectangle<int> offerR;
    int dropY = 0;
};
} // namespace tk
