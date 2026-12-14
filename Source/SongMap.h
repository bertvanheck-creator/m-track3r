#pragma once
#include "Evolve.h"

namespace tk
{
// Song map: the whole arrangement on one screen. Every order slot is a block (width = its length in time, colour = its pattern),
// below it the note density per slot and a heat map of which tracks play where. Blocks can be dragged to re-arrange the song,
// and a "boredom detector" points at stretches that repeat unchanged or never build up, with one-click variations.
class SongMap : public juce::Component, private juce::Timer
{
public:
    std::function<void (int)> onJump;      // select an order slot
    std::function<void()> onChanged;       // the order / patterns were changed
    std::function<int()> currentSlot;      // which order slot the pattern editor shows

    SongMap (Song& s, Engine& e) : song (s), engine (e)
    {
        recompute();
        startTimerHz (15);
        setSize (1040, 660);
    }

    void resized() override { layout(); }

    static juce::String patLetter (int i)
    {
        return i < 26 ? juce::String::charToString ((juce::juce_wchar) ('A' + i)) : "P" + juce::String (i);
    }

    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        g.fillAll (th.card);
        if (slots.empty()) return;
        // summary
        g.setColour (th.text);
        g.setFont (uiFont (13.0f, true));
        g.drawText (summaryText(), 12, 6, getWidth() - 24, 20, juce::Justification::centredLeft);

        const int sel = currentSlot ? currentSlot() : -1;
        // ruler
        g.setFont (uiFont (10.0f));
        {
            double bars = 0.0;
            for (size_t i = 0; i < slots.size(); ++i)
            {
                const auto r = rects[i];
                g.setColour (th.textDim);
                g.drawText (juce::String (juce::roundToInt (bars) + 1), r.getX() + 2, rulerY, 40, 14, juce::Justification::left);
                g.setColour (th.grid);
                g.drawVerticalLine (r.getX(), (float) rulerY + 12.0f, (float) heatBottom);
                bars += slots[i].rows / (double) song.rowsPerBar();
            }
        }
        // blocks
        for (size_t i = 0; i < slots.size(); ++i)
        {
            auto r = rects[i].toFloat().reduced (1.0f, 0.0f);
            const auto col = patColour (slots[i].pat, th);
            const bool dragged = dragging && (int) i == dragFrom;
            g.setColour (col.withAlpha (dragged ? 0.35f : 0.85f));
            tk::sqFill (g, r, 7.0f);
            if ((int) i == sel) { g.setColour (th.text); tk::sqDraw (g, r.reduced (1.0f), 7.0f, 2.0f); }
            g.setColour (th.card);
            g.setFont (uiFont (13.0f, true));
            const auto& pn = song.patterns[(size_t) slots[i].pat].name;
            g.drawText (patLetter (slots[i].pat), r.toNearestInt().withTrimmedLeft (7).withHeight (22), juce::Justification::centredLeft);
            if (r.getWidth() > 60)
            {
                g.setFont (uiFont (10.5f));
                g.drawFittedText (pn.isEmpty() ? juce::String ("slot ") + juce::String ((int) i + 1) : pn, r.toNearestInt().withTrimmedLeft (7).withTrimmedRight (4).withTrimmedTop (22), juce::Justification::topLeft, 2);
            }
        }
        // repeat brackets
        for (auto& run : runs)
        {
            if (run.to - run.from < 1) continue;
            const auto a = rects[(size_t) run.from], b = rects[(size_t) run.to];
            g.setColour (run.bad ? th.danger : th.textDim);
            g.fillRect ((float) a.getX() + 2.0f, (float) blockY + blockH + 2.0f, (float) (b.getRight() - a.getX() - 4), 2.0f);
            g.setFont (uiFont (10.0f, true));
            g.drawText ("x" + juce::String (run.to - run.from + 1), a.getX() + 2, blockY + blockH + 5, 40, 12, juce::Justification::left);
        }
        if (dragging)
        {
            g.setColour (th.accent);
            const int x = dropSlot >= (int) rects.size() ? rects.back().getRight() : rects[(size_t) dropSlot].getX();
            g.fillRect (x - 1, blockY - 3, 3, blockH + 6);
        }
        // density
        {
            const auto area = juce::Rectangle<int> (rects.front().getX(), densityY, rects.back().getRight() - rects.front().getX(), densityH);
            g.setColour (th.patBg);
            tk::sqFill (g, area.toFloat().expanded (0, 2), 6.0f);
            juce::Path p;
            p.startNewSubPath ((float) area.getX(), (float) area.getBottom());
            for (size_t i = 0; i < slots.size(); ++i)
            {
                const float y = (float) area.getBottom() - (float) area.getHeight() * 0.92f * slots[i].density;
                p.lineTo ((float) rects[i].getX(), y); p.lineTo ((float) rects[i].getRight(), y);
            }
            p.lineTo ((float) area.getRight(), (float) area.getBottom());
            p.closeSubPath();
            g.setColour (th.accent.withAlpha (0.28f)); g.fillPath (p);
            g.setColour (th.accent); g.strokePath (p, juce::PathStrokeType (1.5f));
            g.setColour (th.textDim); g.setFont (uiFont (10.0f));
            g.drawText ("note density", 6, densityY, labelW - 10, 14, juce::Justification::left);
            for (auto& run : runs)
                if (run.bad && run.to > run.from)
                {
                    g.setColour (th.danger.withAlpha (0.14f));
                    g.fillRect (rects[(size_t) run.from].getX(), densityY, rects[(size_t) run.to].getRight() - rects[(size_t) run.from].getX(), densityH);
                }
        }
        // heat map
        g.setFont (uiFont (10.0f));
        for (size_t t = 0; t < leaders.size(); ++t)
        {
            const int y = heatY + (int) t * heatRowH;
            g.setColour (th.textDim);
            g.drawText (leaderNames[t], 6, y, labelW - 10, heatRowH, juce::Justification::centredLeft);
            for (size_t i = 0; i < slots.size(); ++i)
            {
                const float v = juce::jlimit (0.0f, 1.0f, slots[i].perTrack[t] * 2.5f);
                g.setColour (th.accent2.withAlpha (0.05f + 0.85f * v));
                g.fillRect (juce::Rectangle<float> ((float) rects[i].getX() + 1.0f, (float) y + 1.0f, (float) rects[i].getWidth() - 2.0f, (float) heatRowH - 2.0f));
            }
        }
        // playhead
        if (engine.isPlaying())
        {
            const int op = engine.getOrderPos();
            if (op >= 0 && op < (int) slots.size())
            {
                const float f = (float) engine.getRow() / (float) juce::jmax (1, slots[(size_t) op].rows);
                const float x = (float) rects[(size_t) op].getX() + f * (float) rects[(size_t) op].getWidth();
                g.setColour (th.text);
                g.fillRect (x - 1.0f, (float) rulerY + 12.0f, 2.0f, (float) (heatBottom - rulerY - 12));
            }
        }
        // findings
        g.setColour (th.text);
        g.setFont (uiFont (14.0f, true));
        g.drawText ("Song assistant", 12, findY - 26, 300, 20, juce::Justification::centredLeft);
        g.setFont (uiFont (12.0f));
        if (findings.empty())
        {
            g.setColour (th.textDim);
            g.drawFittedText ("The arrangement looks varied: no long unchanged repeats, a clear build-up and no sudden jumps.", 12, findY, getWidth() - 24, 40, juce::Justification::topLeft, 2);
        }
        for (size_t i = 0; i < findings.size(); ++i)
        {
            const auto r = findRect ((int) i);
            g.setColour (th.panel.withAlpha (0.6f));
            tk::sqFill (g, r.toFloat(), 8.0f);
            g.setColour (findings[i].severity > 1 ? th.danger : th.accent2);
            tk::sqFill (g, r.getX() + 4.0f, r.getY() + 6.0f, 3.0f, r.getHeight() - 12.0f, 1.5f);
            g.setColour (th.text);
            g.drawFittedText (findings[i].text, r.reduced (14, 4).withTrimmedRight (findings[i].action ? 170 : 0), juce::Justification::centredLeft, 3);
        }
        g.setColour (th.textDim);
        g.setFont (uiFont (10.5f));
        g.drawText ("Click a block to open it, drag it to move it, double-click to rename the pattern, right-click for more.", 12, getHeight() - 18, getWidth() - 24, 14, juce::Justification::centredLeft);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = slotAt (e.x, e.y);
        downSlot = i; dragging = false; dragFrom = i;
        if (i < 0) return;
        if (e.mods.isPopupMenu()) { showMenu (i); downSlot = -1; return; }
        if (onJump) onJump (i);
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (downSlot < 0 || e.mods.isPopupMenu()) return;
        if (! dragging && e.getDistanceFromDragStart() > 8) dragging = true;
        if (dragging)
        {
            dropSlot = (int) slots.size();
            for (size_t i = 0; i < rects.size(); ++i) if (e.x < rects[i].getCentreX()) { dropSlot = (int) i; break; }
            repaint();
        }
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (dragging && downSlot >= 0)
        {
            int to = dropSlot > downSlot ? dropSlot - 1 : dropSlot;
            to = juce::jlimit (0, (int) slots.size() - 1, to);
            if (to != downSlot)
            {
                { const juce::ScopedLock sl (song.lock);
                  const int v = song.order[(size_t) downSlot];
                  song.order.erase (song.order.begin() + downSlot);
                  song.order.insert (song.order.begin() + to, v); }
                if (onJump) onJump (to);
                changed();
            }
        }
        dragging = false; downSlot = -1;
        repaint();
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const int i = slotAt (e.x, e.y);
        if (i >= 0) rename (slots[(size_t) i].pat);
    }

private:
    struct Slot { int pat = 0, rows = 64; double sec = 0.0; float density = 0.0f; std::vector<float> perTrack; float rawDensity = 0.0f; };
    struct Run { int from, to; bool bad; };
    struct Finding { juce::String text; int severity = 1; juce::String actionLabel; std::function<void()> action; };

    static constexpr int labelW = 112;
    int rulerY = 34, blockY = 52, blockH = 54, densityY = 128, densityH = 64, heatY = 206, heatRowH = 11, heatBottom = 206, findY = 0;

    juce::Colour patColour (int pat, const Theme& th) const
    {
        return juce::Colour::fromHSV (std::fmod ((float) pat * 0.137f + 0.58f, 1.0f), th.dark ? 0.5f : 0.45f, th.dark ? 0.82f : 0.85f, 1.0f);
    }

    juce::String summaryText() const
    {
        juce::String s = "Structure:  ";
        for (size_t i = 0; i < slots.size();)
        {
            size_t j = i;
            while (j + 1 < slots.size() && slots[j + 1].pat == slots[i].pat) ++j;
            s << patLetter (slots[i].pat);
            if (j > i) s << "x" << juce::String ((int) (j - i) + 1);
            s << "  ";
            i = j + 1;
        }
        double total = 0.0;
        for (auto& sl : slots) total += sl.sec;
        s << "    |    " << juce::String ((int) total / 60) << ":" << juce::String ((int) total % 60).paddedLeft ('0', 2) << " long, " << juce::String ((int) slots.size()) << " slots";
        return s;
    }

    juce::Rectangle<int> findRect (int i) const { return { 12, findY + i * 52, getWidth() - 24, 46 }; }

    int slotAt (int x, int y) const
    {
        if (y < blockY || y > blockY + blockH) return -1;
        for (size_t i = 0; i < rects.size(); ++i) if (rects[i].contains (x, blockY + 2)) return (int) i;
        return -1;
    }

    void timerCallback() override
    {
        if (! isShowing()) return;
        if (++tick % 8 == 0)
        {
            const auto sig = signature();
            if (sig != lastSig) { lastSig = sig; recompute(); repaint(); }
        }
        if (engine.isPlaying()) repaint (rects.empty() ? getLocalBounds() : getLocalBounds().withTop (rulerY).withBottom (heatBottom + 2));
    }

    juce::int64 signature()
    {
        juce::int64 h = 1469598103934665603LL;
        auto mix = [&] (juce::int64 v) { h = (h ^ v) * 1099511628211LL; };
        const juce::ScopedLock sl (song.lock);
        mix (song.order.size()); mix (song.lpb); mix (song.rowsPerBar()); mix ((juce::int64) (song.bpm * 100.0f)); mix (song.numTracks);
        for (int pi : song.order)
        {
            mix (pi);
            const auto& p = song.patterns[(size_t) pi];
            mix (p.numRows); mix ((juce::int64) p.name.hashCode64());
            for (size_t k = 0; k < p.cells.size(); k += 3) mix (p.cells[k].note);
        }
        return h;
    }

    void recompute()
    {
        const juce::ScopedLock sl (song.lock);
        slots.clear(); leaders.clear(); leaderNames.clear();
        const int nt = song.numTracks;
        std::vector<int> lead;
        for (int t = 0; t < nt; ++t) if (! song.tracks[t].joined) lead.push_back (t);
        std::vector<bool> used (lead.size(), false);
        float maxD = 0.0f;
        for (int pi : song.order)
        {
            const auto& p = song.patterns[(size_t) pi];
            Slot s;
            s.pat = pi; s.rows = p.numRows; s.sec = p.numRows * 60.0 / juce::jmax (1.0f, song.bpm) / juce::jmax (1, song.lpb);
            s.perTrack.assign (lead.size(), 0.0f);
            float total = 0.0f;
            for (size_t li = 0; li < lead.size(); ++li)
            {
                const int t0 = lead[li], t1 = t0 + song.columnsOf (t0) - 1;
                int cnt = 0;
                for (int r = 0; r < p.numRows; ++r) for (int t = t0; t <= t1; ++t) if (p.at (r, t).note >= 0) ++cnt;
                s.perTrack[li] = (float) cnt / (float) p.numRows;
                if (cnt > 0) used[li] = true;
                total += (float) cnt;
            }
            s.rawDensity = total / (float) p.numRows;
            maxD = juce::jmax (maxD, s.rawDensity);
            slots.push_back (std::move (s));
        }
        // keep only the tracks that play somewhere
        std::vector<size_t> keep;
        for (size_t li = 0; li < lead.size(); ++li) if (used[li]) keep.push_back (li);
        for (auto& s : slots)
        {
            std::vector<float> pt;
            for (auto li : keep) pt.push_back (s.perTrack[li]);
            s.perTrack = std::move (pt);
            s.density = maxD > 0.0f ? s.rawDensity / maxD : 0.0f;
        }
        for (auto li : keep)
        {
            leaders.push_back (lead[li]);
            const auto& n = song.tracks[lead[li]].name;
            leaderNames.push_back (juce::String (lead[li]) + " " + (n.isNotEmpty() ? n : juce::String ("Track")));
        }
        analyse();
        layout();
    }

    void analyse()
    {
        runs.clear(); findings.clear();
        const int n = (int) slots.size();
        if (n == 0) return;
        for (int i = 0; i < n;)
        {
            int j = i;
            while (j + 1 < n && slots[(size_t) j + 1].pat == slots[(size_t) i].pat) ++j;
            runs.push_back ({ i, j, j - i >= 3 });
            i = j + 1;
        }
        for (auto& run : runs)
            if (run.bad)
            {
                const int cnt = run.to - run.from + 1, from = run.from, to = run.to;
                double sec = 0; for (int k = from; k <= to; ++k) sec += slots[(size_t) k].sec;
                Finding f;
                f.text = "Slots " + juce::String (from + 1) + " - " + juce::String (to + 1) + " play pattern " + patLetter (slots[(size_t) from].pat) + " " + juce::String (cnt) + " times in a row ("
                         + juce::String ((int) sec) + " s) without any change. Listeners lose interest after about 4 repeats.";
                f.actionLabel = "Make variations of the repeats";
                f.action = [this, from, to] { varyRun (from, to); };
                findings.push_back (std::move (f));
            }
        // build-up: where is the densest slot
        if (n >= 4)
        {
            int peak = 0; float lo = 1e9f, hi = 0.0f;
            for (int i = 0; i < n; ++i) { if (slots[(size_t) i].density > slots[(size_t) peak].density) peak = i; lo = juce::jmin (lo, slots[(size_t) i].density); hi = juce::jmax (hi, slots[(size_t) i].density); }
            if (hi > 0.0f && lo > hi * 0.8f)
                findings.push_back ({ "The density hardly changes over the whole song (" + juce::String (juce::roundToInt (lo * 100.0f)) + "% - " + juce::String (juce::roundToInt (hi * 100.0f))
                                      + "% of the maximum): there is no build-up or breakdown. Drop some tracks in one section and bring them back for the chorus.", 1, {}, {} });
            else if (peak < n / 4 && n >= 6)
                findings.push_back ({ "The song peaks early (slot " + juce::String (peak + 1) + " of " + juce::String (n) + ") and then never gets bigger. Save the fullest pattern for later.", 1, {}, {} });
            for (int i = 1; i < n; ++i)
            {
                const float a = slots[(size_t) i - 1].rawDensity, b = slots[(size_t) i].rawDensity;
                if (a > 0.0f && b / a > 3.0f && findings.size() < 6)
                    findings.push_back ({ "Slot " + juce::String (i) + " to " + juce::String (i + 1) + " jumps from sparse to dense (x" + juce::String (b / a, 1) + "). Add a fill, a riser or a bar of silence in between.", 1, {}, {} });
            }
        }
        if (n == 1 || (n == 2 && runs.size() == 1))
            findings.push_back ({ "The song has only one section. Duplicate the pattern as a new pattern, change it, and alternate the two.", 1, {}, {} });
        if (findings.size() > 5) findings.resize (5);
    }

    void layout()
    {
        const int w = getWidth();
        rects.clear();
        if (slots.empty()) return;
        const int x0 = labelW, availW = juce::jmax (100, w - 12 - labelW);
        double totalSec = 0.0;
        for (auto& s : slots) totalSec += s.sec;
        const int minW = 22;
        double pps = availW / juce::jmax (0.001, totalSec);
        std::vector<bool> small (slots.size(), false);
        for (int pass = 0; pass < 3; ++pass)
        {
            double reserve = 0.0, rest = 0.0;
            for (size_t i = 0; i < slots.size(); ++i) { if (slots[i].sec * pps < minW) small[i] = true; if (small[i]) reserve += minW; else rest += slots[i].sec; }
            pps = rest > 0.0 ? (availW - reserve) / rest : pps;
        }
        double x = x0;
        for (size_t i = 0; i < slots.size(); ++i)
        {
            const double bw = small[i] ? minW : slots[i].sec * pps;
            rects.push_back ({ (int) std::round (x), blockY, juce::jmax (4, (int) std::round (x + bw) - (int) std::round (x)), blockH });
            x += bw;
        }
        heatY = densityY + densityH + 14;
        heatRowH = (int) juce::jlimit (9, 14, 190 / juce::jmax (1, (int) leaders.size()));
        heatBottom = heatY + (int) leaders.size() * heatRowH;
        findY = heatBottom + 44;
        buttons.clear();
        for (size_t i = 0; i < findings.size(); ++i)
            if (findings[i].action)
            {
                auto b = std::make_unique<juce::TextButton> (findings[i].actionLabel);
                b->onClick = [this, i] { if (i < findings.size() && findings[i].action) findings[i].action(); };
                const auto r = findRect ((int) i);
                b->setBounds (r.getRight() - 166, r.getY() + 9, 160, 28);
                addAndMakeVisible (*b);
                buttons.push_back (std::move (b));
            }
    }

    void changed()
    {
        if (onChanged) onChanged();
        lastSig = signature();
        recompute();
        repaint();
    }

    int newVariation (int pat, float amount)
    {
        Pattern copy;
        {
            const juce::ScopedLock sl (song.lock);
            copy = song.patterns[(size_t) pat];
        }
        MutateParams mp;
        detectKey (copy, song.numTracks, mp.scale, mp.root);
        mp.amount = amount; mp.dynamics = true; mp.chordAware = true;
        mp.t1 = song.numTracks - 1;
        mp.seed = (unsigned) juce::Random::getSystemRandom().nextInt();
        mutatePattern (copy, mp);
        copy.name = (copy.name.isEmpty() ? patLetter (pat) : copy.name) + " var";
        const juce::ScopedLock sl (song.lock);
        song.patterns.push_back (std::move (copy));
        return (int) song.patterns.size() - 1;
    }

    void varyRun (int from, int to)
    {
        const int base = slots[(size_t) from].pat;
        for (int k = 1; k <= to - from; ++k)
        {
            if (k % 4 == 0) continue; // every fourth repeat stays as the original: the song keeps its anchor
            const int idx = newVariation (base, juce::jmin (0.45f, 0.1f + 0.08f * (float) k));
            const juce::ScopedLock sl (song.lock);
            song.order[(size_t) (from + k)] = idx;
        }
        changed();
    }

    void showMenu (int slot)
    {
        juce::PopupMenu m;
        m.addItem (1, "Duplicate this slot (same pattern)");
        m.addItem (2, "Duplicate as a new pattern");
        m.addItem (3, "New variation of this pattern (mutated copy)");
        m.addItem (4, "Rename pattern...");
        m.addSeparator();
        m.addItem (5, "Remove this slot", song.order.size() > 1);
        m.showMenuAsync (juce::PopupMenu::Options(), [this, slot, sp = juce::Component::SafePointer<SongMap> (this)] (int r)
        {
            if (sp == nullptr || slot >= (int) slots.size()) return;
            const int pat = slots[(size_t) slot].pat;
            switch (r)
            {
                case 1: { const juce::ScopedLock sl (song.lock); song.order.insert (song.order.begin() + slot + 1, pat); } break;
                case 2: { const juce::ScopedLock sl (song.lock); Pattern c = song.patterns[(size_t) pat]; song.patterns.push_back (std::move (c)); song.order.insert (song.order.begin() + slot + 1, (int) song.patterns.size() - 1); } break;
                case 3: { const int idx = newVariation (pat, 0.3f); const juce::ScopedLock sl (song.lock); song.order.insert (song.order.begin() + slot + 1, idx); } break;
                case 4: rename (pat); return;
                case 5: { const juce::ScopedLock sl (song.lock); if (song.order.size() > 1) song.order.erase (song.order.begin() + slot); } break;
                default: return;
            }
            changed();
        });
    }

    void rename (int pat)
    {
        auto* aw = new juce::AlertWindow ("Rename pattern " + patLetter (pat), "Name of the pattern (for example Verse, Chorus, Bridge):", juce::MessageBoxIconType::NoIcon);
        aw->addTextEditor ("name", song.patterns[(size_t) pat].name);
        aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, pat, aw, sp = juce::Component::SafePointer<SongMap> (this)] (int r)
        {
            if (r != 1 || sp == nullptr) return;
            { const juce::ScopedLock sl (song.lock); song.patterns[(size_t) pat].name = aw->getTextEditorContents ("name"); }
            changed();
        }), true);
    }

    Song& song;
    Engine& engine;
    std::vector<Slot> slots;
    std::vector<int> leaders;
    std::vector<juce::String> leaderNames;
    std::vector<juce::Rectangle<int>> rects;
    std::vector<Run> runs;
    std::vector<Finding> findings;
    std::vector<std::unique_ptr<juce::TextButton>> buttons;
    int downSlot = -1, dragFrom = -1, dropSlot = 0, tick = 0;
    bool dragging = false;
    juce::int64 lastSig = 0;
};
}
