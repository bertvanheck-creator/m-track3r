#pragma once
#include "FxUi.h"
#include "Panels.h"
#include "SynthAuto.h"
#include <algorithm>

namespace tk
{
// Built-in parameters come from describeParam; hosted plug-in parameters are normalised 0..1 and named by the plug-in.
// a readable name of a key of the synth tables ("cut" -> "Cutoff", "bendRange" -> "Bend range")
inline juce::String synAutoName (const SynAutoKey& k)
{
    static const std::map<juce::String, juce::String> va {
        { "wave", "Osc 1 wave" }, { "pw", "Osc 1 pulse width" }, { "oct", "Osc 1 octave" }, { "semi1", "Osc 1 semi" }, { "fine1", "Osc 1 fine" }, { "lvl1", "Osc 1 level" },
        { "wave2", "Osc 2 wave" }, { "semi2", "Osc 2 semi" }, { "fine2", "Osc 2 fine" }, { "mix2", "Osc 2 mix" }, { "pw2", "Osc 2 pulse width" }, { "o2m", "Osc 2 mode" }, { "pe2", "Osc 2 pitch env" },
        { "fm", "FM amount" }, { "fmenv", "FM envelope" }, { "sub", "Sub level" }, { "subw", "Sub wave" }, { "subo", "Sub octave" }, { "noise", "Noise level" }, { "nc", "Noise colour" },
        { "uv", "Unison voices" }, { "ud", "Unison detune" }, { "us", "Unison spread" }, { "ust", "Unison stack" },
        { "flt", "Filter type" }, { "cut", "Filter cutoff" }, { "res", "Filter resonance" }, { "fenv", "Filter env amount" }, { "fatk", "Filter attack" }, { "fdec", "Filter decay" },
        { "fsus", "Filter sustain" }, { "frel", "Filter release" }, { "fkey", "Filter key track" }, { "fvel", "Filter velocity" }, { "fdrv", "Filter drive" },
        { "f2", "Filter 2 type" }, { "f2m", "Filter 2 mode" }, { "f2o", "Filter 2 offset" }, { "r2", "Filter 2 resonance" } };
    static const std::map<juce::String, juce::String> vw {
        { "vwX", "Vowel A front / back" }, { "vwY", "Vowel A open" }, { "vwRound", "Vowel A round" }, { "vwXB", "Vowel B front / back" }, { "vwYB", "Vowel B open" },
        { "vwRoundB", "Vowel B round" }, { "vwMorph", "Vowel morph" }, { "vwMotion", "Vowel movement" }, { "vwRate", "Vowel speed" }, { "vwShift", "Formant shift" },
        { "vwReso", "Formant resonance" }, { "vwBreath", "Breath" }, { "vwTension", "Tension" }, { "vwSource", "Voice source" }, { "vwVib", "Vibrato" }, { "vwVibRate", "Vibrato rate" },
        { "vwLip", "Mouth: lips open" }, { "vwJaw", "Mouth: jaw" }, { "vwTip", "Mouth: tongue tip" }, { "vwTeeth", "Mouth: teeth (hiss)" }, { "vwPalate", "Mouth: palate" },
        { "vwNasal", "Mouth: nose" }, { "vwThroat", "Mouth: throat" } };
    if (k.va) { const auto it = va.find (k.name); if (it != va.end()) return it->second; }
    else { const auto it = vw.find (k.name); if (it != vw.end()) return it->second; }
    juce::String out;
    for (auto c : k.name)
    {
        if (juce::CharacterFunctions::isUpperCase (c) && out.isNotEmpty()) out << " ";
        out << juce::String::charToString (out.isEmpty() ? juce::CharacterFunctions::toUpperCase (c) : juce::CharacterFunctions::toLowerCase (c));
    }
    return out;
}

inline bool describeAny (Song& s, Engine& e, int track, int param, ParamDef& pd, juce::String& label)
{
    if (isSynAutoParam (track, param))
    {
        const auto k = synAutoDecode (param);
        if (! k.ok || k.inst >= (int) s.instruments.size()) return false;
        pd = k.def; pd.name = "Synth";
        const auto& in = s.instruments[(size_t) k.inst];
        label = in.name + " - " + (k.layer >= 0 ? "Layer " + juce::String (layers::isStack (in) && layers::used (in, k.layer) ? layers::ordinal (in, k.layer) : k.layer + 1) + " " + layers::modelName (layers::sound (in, k.layer).engine) + " - " : juce::String()) + synAutoName (k);
        return true;
    }
    if (param < kPluginParamBase) return describeParam (s, track, param, pd, label);
    auto* ap = e.findPluginParam (track, param);
    if (ap == nullptr) return false;
    pd = ParamDef { "Plug-in", 0.0f, 1.0f, 0.0f, 0.0f, "" };
    const int unit = (param - kPluginParamBase) / kPluginParamStride;
    const juce::String owner = track == kInstrumentTrack
        ? (unit < (int) s.instruments.size() ? s.instruments[(size_t) unit].name : juce::String ("Instrument"))
        : "Fx" + juce::String (unit + 1) + " " + slotRef (s, track, unit).plugin.name;
    label = owner + " - " + ap->getName (40);
    return true;
}

inline juce::String fmtParam (Engine& e, int track, int param, const ParamDef& pd, float norm)
{
    if (param < kPluginParamBase) return valueText (pd, normToValue (pd, norm));
    if (isSynAutoParam (track, param)) { const auto k = synAutoDecode (param); return k.ok ? valueText (pd, synAutoValue (k, norm)) : juce::String(); }
    if (auto* ap = e.findPluginParam (track, param))
    {
        const auto unit = ap->getLabel();
        return ap->getText (norm, 24) + (unit.isNotEmpty() ? " " + unit : juce::String());
    }
    return {};
}

// Breakpoint editor for one parameter of the current pattern.
// Click empty space: add a point. Drag: move. Double-click or right-click a point: delete. Shift: no row snapping.
class EnvelopeCanvas : public juce::Component, private juce::Timer
{
public:
    EnvelopeCanvas (Song& s, TrackerGrid& g, Engine& e) : song (s), grid (g), engine (e) { startTimerHz (60); }

    int track = 0, param = 0;
    bool hasTarget = false;
    std::function<void()> onChanged;

    AutoLane* findLane()
    {
        auto* p = grid.pat();
        if (p == nullptr || ! hasTarget) return nullptr;
        for (auto& l : p->lanes)
            if (l.track == track && l.param == param) return &l;
        return nullptr;
    }

    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        g.setColour (th.patBg);
        tk::sqFill (g, getLocalBounds().toFloat(), 10.0f);
        auto* p = grid.pat();
        if (p == nullptr) return;
        const auto area = plot();

        // time grid: one line per row group
        g.setFont (11.0f);
        for (int r = 0; r <= p->numRows; ++r)
        {
            if (! song.isBeatRow (r)) continue;
            const float x = xOf (r, *p);
            const bool bar = song.isBarRow (r);
            g.setColour (bar ? th.patDim.brighter (0.4f) : th.patDim);
            g.drawVerticalLine ((int) x, area.getY(), area.getBottom());
            if (bar)
            {
                g.setColour (th.rowNumDim);
                g.drawText (juce::String (r), (int) x + 2, area.getBottom() + 2, 40, 14, juce::Justification::centredLeft);
            }
        }
        for (int i = 0; i <= 4; ++i)
        {
            const float y = area.getBottom() - area.getHeight() * i / 4.0f;
            g.setColour (th.patDim);
            g.drawHorizontalLine ((int) y, (float) area.getX(), (float) area.getRight());
        }

        ParamDef pd {};
        juce::String label;
        const bool valid = hasTarget && describeAny (song, engine, track, param, pd, label);
        if (! valid)
        {
            g.setColour (th.rowNumDim);
            g.setFont (14.0f);
            g.drawText ("Select a parameter on the left to edit its envelope", getLocalBounds(), juce::Justification::centred);
            return;
        }

        drawNotesBehind (g, th, *p, area);

        // value axis labels
        g.setColour (th.rowNumDim);
        g.setFont (11.0f);
        for (int i = 0; i <= 4; ++i)
        {
            const float y = area.getBottom() - area.getHeight() * i / 4.0f;
            g.drawText (fmtParam (engine, track, param, pd, i / 4.0f), 2, (int) y - 7, area.getX() - 6, 14, juce::Justification::centredRight);
        }

        if (auto* lane = findLane())
        {
            juce::Path path;
            const auto& pts = lane->points;
            if (! pts.empty())
            {
                path.startNewSubPath ((float) area.getX(), yOf (pts.front().value));
                for (size_t i = 0; i < pts.size(); ++i)
                {
                    const auto& pt = pts[i];
                    if (i > 0 && pts[i - 1].curve != 0.0f)
                    {
                        const auto& a = pts[i - 1];
                        for (int sub = 1; sub < 128; ++sub)
                        {
                            const float t = (float) sub / 128.0f;
                            path.lineTo (xOf (a.row + (pt.row - a.row) * t, *p), yOf (a.value + (pt.value - a.value) * autoCurveShape (t, a.curve)));
                        }
                    }
                    path.lineTo (xOf (pt.row, *p), yOf (pt.value));
                }
                path.lineTo ((float) area.getRight(), yOf (pts.back().value));
                juce::Path fill (path);
                fill.lineTo ((float) area.getRight(), (float) area.getBottom());
                fill.lineTo ((float) area.getX(), (float) area.getBottom());
                fill.closeSubPath();
                g.setGradientFill (juce::ColourGradient (th.accent.withAlpha (0.35f), 0, (float) area.getY(),
                                                         th.accent.withAlpha (0.0f), 0, (float) area.getBottom(), false));
                g.fillPath (fill);
                g.setColour (th.accent2.withAlpha (0.16f));   // a soft glow under the line
                g.strokePath (path, juce::PathStrokeType (8.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.setGradientFill (juce::ColourGradient (th.accent2, (float) area.getX(), 0.0f, th.accent2.interpolatedWith (th.accent, 0.6f), (float) area.getRight(), 0.0f, false));
                g.strokePath (path, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                for (size_t i = 0; i < pts.size(); ++i)
                {
                    const float x = xOf (pts[i].row, *p), y = yOf (pts[i].value);
                    const bool act = (int) i == dragIndex;
                    g.setColour (th.accent2.withAlpha (0.25f));
                    if (act) g.fillEllipse (x - 11, y - 11, 22, 22);
                    g.setColour (th.patBg);
                    g.fillEllipse (x - 6, y - 6, 12, 12);
                    g.setColour (act ? juce::Colours::white : th.accent2);
                    g.drawEllipse (x - 6, y - 6, 12, 12, 2.2f);
                }
            }
        }
        else
        {
            g.setColour (th.rowNumDim);
            g.setFont (13.0f);
            g.drawText ("No envelope yet - click to add the first point", area, juce::Justification::centred);
        }

        // the moving play line (smooth, on top of the curve)
        if (const float pr = playRowPos(); pr >= 0.0f)
        {
            const float x = xOf (pr, *p);
            g.setColour (th.accent.withAlpha (0.25f)); g.fillRect (x - 3.0f, (float) area.getY(), 6.0f, (float) area.getHeight());
            g.setColour (th.accent.brighter (0.3f)); g.fillRect (x - 1.0f, (float) area.getY(), 2.0f, (float) area.getHeight());
        }
        else if (engine.isPlaying())
        {
            g.setColour (th.accent2); g.setFont (uiFont (11.5f, true));
            g.drawText ("playing pattern slot " + juce::String (engine.getOrderPos()) + " (this one is slot " + juce::String (grid.orderIndex) + ")",
                        area.getRight() - 300, area.getY() + 4, 294, 14, juce::Justification::centredRight);
        }

        if (hoverValid)
        {
            g.setColour (th.text);
            g.setFont (uiFont (12.5f, true));
            g.drawText (label + ":  " + fmtParam (engine, track, param, pd, hoverNorm) + "   row " + juce::String (hoverRow, 2),
                        area.getX() + 6, area.getY() + 4, 420, 16, juce::Justification::centredLeft);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override { updateHover (e); }
    void mouseExit (const juce::MouseEvent&) override { hoverValid = false; repaint(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        auto* p = grid.pat();
        ParamDef pd {};
        juce::String label;
        if (p == nullptr || ! hasTarget || ! describeAny (song, engine, track, param, pd, label)) return;

        const int hit = hitPoint (e.x, e.y);
        // Ctrl + drag on the line bends the segment (double-click straightens it again)
        if (e.mods.isCtrlDown() && ! e.mods.isRightButtonDown() && hit < 0)
        {
            auto* cl = findLane();
            if (cl != nullptr && cl->points.size() >= 2)
            {
                const float pos = rowAt (e.x, *p, false);
                for (size_t i = 0; i + 1 < cl->points.size(); ++i)
                {
                    const auto& a = cl->points[i];
                    const auto& b = cl->points[i + 1];
                    if (pos < a.row || pos > b.row || b.row <= a.row) continue;
                    const float t = (pos - a.row) / (b.row - a.row);
                    const float vAt = a.value + (b.value - a.value) * autoCurveShape (t, a.curve);
                    if (std::abs (yOf (vAt) - (float) e.y) > 16.0f) break;
                    if (e.getNumberOfClicks() >= 2)
                    {
                        { const juce::ScopedLock sl (song.lock); cl->points[i].curve = 0.0f; }
                        if (onChanged) onChanged();
                        repaint();
                        return;
                    }
                    curveSeg = (int) i; curveT = t; dragIndex = -1;
                    return;
                }
            }
            return;
        }
        if (e.mods.isRightButtonDown() || e.getNumberOfClicks() >= 2)
        {
            if (hit >= 0) removePoint (hit);
            return;
        }
        if (hit >= 0) { dragIndex = hit; repaint(); return; }

        // add a point
        const float row = rowAt (e.x, *p, ! e.mods.isShiftDown());
        const float val = normAt (e.y);
        {
            const juce::ScopedLock sl (song.lock);
            auto* lane = findLane();
            if (lane == nullptr)
            {
                p->lanes.push_back ({ track, param, {} });
                lane = &p->lanes.back();
            }
            auto it = std::find_if (lane->points.begin(), lane->points.end(), [row] (const AutoPoint& q) { return q.row > row; });
            dragIndex = (int) (it - lane->points.begin());
            lane->points.insert (it, { row, val });
        }
        if (onChanged) onChanged();
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        auto* p = grid.pat();
        auto* lane = findLane();
        if (p != nullptr && lane != nullptr && curveSeg >= 0)
        {
            if (curveSeg + 1 < (int) lane->points.size())
            {
                auto& a = lane->points[(size_t) curveSeg];
                const auto& b = lane->points[(size_t) curveSeg + 1];
                if (std::abs (b.value - a.value) > 0.001f)
                {
                    const float frac = (normAt (e.y) - a.value) / (b.value - a.value);
                    const juce::ScopedLock sl (song.lock);
                    a.curve = autoCurveFromDrag (curveT, frac);
                }
            }
            updateHover (e);
            if (onChanged) onChanged();
            repaint();
            return;
        }
        if (p == nullptr || lane == nullptr || dragIndex < 0 || dragIndex >= (int) lane->points.size()) return;
        float row = rowAt (e.x, *p, ! e.mods.isShiftDown());
        const float lo = dragIndex > 0 ? lane->points[(size_t) dragIndex - 1].row : 0.0f;
        const float hi = dragIndex + 1 < (int) lane->points.size() ? lane->points[(size_t) dragIndex + 1].row : (float) p->numRows;
        row = juce::jlimit (lo, hi, row);
        {
            const juce::ScopedLock sl (song.lock);
            lane->points[(size_t) dragIndex].row = row;
            lane->points[(size_t) dragIndex].value = normAt (e.y);
        }
        updateHover (e);
    }

    void mouseUp (const juce::MouseEvent&) override { dragIndex = -1; curveSeg = -1; repaint(); }

private:
    juce::Rectangle<int> plot() const { return getLocalBounds().withTrimmedLeft (74).withTrimmedBottom (20).withTrimmedTop (8).withTrimmedRight (10); }
    float xOf (float row, const Pattern& p) const { const auto a = plot(); return a.getX() + a.getWidth() * row / (float) juce::jmax (1, p.numRows); }
    float yOf (float n) const { const auto a = plot(); return a.getBottom() - a.getHeight() * juce::jlimit (0.0f, 1.0f, n); }
    float normAt (int y) const { const auto a = plot(); return juce::jlimit (0.0f, 1.0f, (a.getBottom() - y) / (float) a.getHeight()); }
    float rowAt (int x, const Pattern& p, bool snap) const
    {
        const auto a = plot();
        float r = juce::jlimit (0.0f, (float) p.numRows, (x - a.getX()) / (float) a.getWidth() * p.numRows);
        if (snap) r = std::round (r * 4.0f) / 4.0f;
        return r;
    }

    int hitPoint (int x, int y)
    {
        auto* p = grid.pat();
        auto* lane = findLane();
        if (p == nullptr || lane == nullptr) return -1;
        for (size_t i = 0; i < lane->points.size(); ++i)
            if (std::abs (xOf (lane->points[i].row, *p) - x) <= 7 && std::abs (yOf (lane->points[i].value) - y) <= 7)
                return (int) i;
        return -1;
    }

    void removePoint (int i)
    {
        auto* p = grid.pat();
        auto* lane = findLane();
        if (p == nullptr || lane == nullptr) return;
        {
            const juce::ScopedLock sl (song.lock);
            lane->points.erase (lane->points.begin() + i);
            if (lane->points.empty())
                p->lanes.erase (std::remove_if (p->lanes.begin(), p->lanes.end(), [&] (const AutoLane& l) { return l.track == track && l.param == param; }), p->lanes.end());
        }
        dragIndex = -1;
        if (onChanged) onChanged();
        repaint();
    }

    void updateHover (const juce::MouseEvent& e)
    {
        if (auto* p = grid.pat())
        {
            hoverValid = plot().contains (e.getPosition());
            hoverNorm = normAt (e.y);
            hoverRow = rowAt (e.x, *p, ! e.mods.isShiftDown());
        }
        repaint();
    }

    // exact position inside the shown pattern, with the part of the row already played (so the line glides instead of stepping)
    float playRowPos() const
    {
        if (! engine.isPlaying() || engine.getOrderPos() != grid.orderIndex) return -1.0f;
        Engine::PlayPos pp;
        if (engine.readPlayPos (pp) && pp.order == grid.orderIndex)
        {
            const double el = (juce::Time::getMillisecondCounterHiRes() - pp.ms) / juce::jmax (1.0, pp.rowMs);
            return (float) ((double) pp.row + juce::jlimit (0.0, 0.999, pp.frac + juce::jmax (0.0, el)));
        }
        return (float) engine.getRow();
    }

    // the notes of the shown pattern as a small piano roll behind the curve: left to right = rows, up = higher pitch
    void drawNotesBehind (juce::Graphics& g, const Theme& th, const Pattern& p, juce::Rectangle<int> area)
    {
        std::vector<int> cols;
        for (int t = 0; t < song.numTracks; ++t)
        {
            if (song.tracks[t].joined) continue;
            bool use = track < 0 && track != kInstrumentTrack;   // master: everything
            if (track == kInstrumentTrack) use = song.tracks[t].inst == (param - kPluginParamBase) / kPluginParamStride;
            else if (track >= 0) use = t == song.leaderOf (track);
            if (use) for (int k = 0; k < song.columnsOf (t); ++k) cols.push_back (t + k);
        }
        int lo = 127, hi = 0;
        for (int c : cols) for (int r = 0; r < p.numRows; ++r) { const int n = p.at (r, c).note; if (n >= 0) { lo = juce::jmin (lo, n); hi = juce::jmax (hi, n); } }
        if (lo > hi) return;
        const int span = juce::jmax (12, hi - lo + 3);
        const int base = lo - (span - (hi - lo + 1)) / 2;
        const float nh = (float) area.getHeight() / (float) span;
        // faint octave lines at every C
        g.setColour (th.patDim.withAlpha (0.5f));
        for (int n = base; n < base + span; ++n)
            if (n % 12 == 0) g.fillRect ((float) area.getX(), (float) area.getBottom() - (float) (n - base) * nh, (float) area.getWidth(), 1.0f);
        g.setColour (th.accent2.withAlpha (0.38f));
        for (int c : cols)
        {
            int start = -1, pitch = 0;
            auto close = [&] (int endRow)
            {
                if (start < 0) return;
                const float x0 = xOf ((float) start, p), x1 = xOf ((float) endRow, p);
                const float y = (float) area.getBottom() - (float) (pitch - base + 1) * nh;
                g.fillRect (x0, y + 0.5f, juce::jmax (2.0f, x1 - x0 - 1.0f), juce::jmax (2.0f, nh - 1.0f));
                start = -1;
            };
            for (int r = 0; r < p.numRows; ++r)
            {
                const int n = p.at (r, c).note;
                if (n >= 0) { close (r); start = r; pitch = n; }
                else if (n == kNoteOff) close (r);
            }
            close (p.numRows);
        }
    }

    void timerCallback() override { if (engine.isPlaying()) repaint(); }

    Song& song;
    TrackerGrid& grid;
    Engine& engine;
    int dragIndex = -1;
    int curveSeg = -1; float curveT = 0.5f; // ctrl-drag curving of a segment
    bool hoverValid = false;
    float hoverNorm = 0.0f, hoverRow = 0.0f;
};

class AutomationView : public juce::Component, private juce::ListBoxModel
{
public:
    AutomationView (Song& s, TrackerGrid& g, Engine& e) : song (s), grid (g), engine (e), canvas (s, g, e)
    {
        filterEd.setTextToShowWhenEmpty ("Filter parameters...", Config::get().theme().textDim);
        filterEd.onTextChange = [this] { rebuildParams(); };
        addAndMakeVisible (filterEd);
        learnBtn.setButtonText ("Learn");
        learnBtn.setClickingTogglesState (true);
        learnBtn.setTooltip ("Then touch a control in a plug-in window to automate that parameter");
        addAndMakeVisible (learnBtn);
        targetCombo.onChange = [this] { rebuildParams(); };
        targetCombo.setTitle ("What the curve moves");
        addAndMakeVisible (targetCombo);
        paramList.setModel (this);
        paramList.setRowHeight (26);
        addAndMakeVisible (paramList);
        addAndMakeVisible (canvas);
        clearBtn.setButtonText ("Delete envelope");
        clearBtn.onClick = [this] { deleteLane(); };
        addAndMakeVisible (clearBtn);
        canvas.onChanged = [this] { paramList.repaint(); };
        help.setText ("Envelopes run over the rows of the pattern they belong to and override the mixer value while that pattern plays.",
                      juce::dontSendNotification);
        help.setFont (juce::Font (juce::FontOptions (12.0f)));
        help.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (help);
        refresh();
    }

    // (envelopes of notes that are gone, however they were deleted, are cleaned up whenever this view looks at the pattern)
    void pruneShown() { if (auto* p = grid.pat()) { const juce::ScopedLock sl (song.lock); pruneMpeLanes (song, *p); } }
    void patternChanged() { pruneShown(); paramList.repaint(); canvas.repaint(); }
    bool isLearning() const { return learnBtn.getToggleState(); }
    void stopLearning() { learnBtn.setToggleState (false, juce::dontSendNotification); }

    // Rebuild the target list (track count / names / effect types may have changed)
    void refresh()
    {
        pruneShown();
        const int keep = wantId > 0 ? std::exchange (wantId, 0) : targetCombo.getSelectedId();
        targetCombo.clear (juce::dontSendNotification);
        targetCombo.addItem ("Master", 1);
        for (int t = 0; t < song.numTracks; ++t)
            if (! song.tracks[t].joined)
                targetCombo.addItem (trackName (t) + (song.tracks[t].name == trackName (t) ? "" : "  " + song.tracks[t].name), t + 2);
        for (int i = 0; i < (int) song.instruments.size(); ++i)
            if (engine.getInstrumentPlugin (i) != nullptr || (song.instruments[(size_t) i].type == Instrument::Synth && ! layers::isStack (song.instruments[(size_t) i])))
                targetCombo.addItem ("Instrument: " + song.instruments[(size_t) i].name, song.numTracks + 2 + i);
        targetCombo.setSelectedId (keep > 0 && targetCombo.indexOfItemId (keep) >= 0 ? keep : 1, juce::dontSendNotification);
        rebuildParams();
    }

    // Used by the mixer's "A" buttons: jump to a parameter and make sure it has an envelope.
    void tracksMoved (const TrackRemap& r)
    {
        const int id = targetCombo.getSelectedId(), t = id - 2;   // (1 = master, then the tracks, then the instruments)
        if (t >= 0) { const int to = t < r.oldN ? r.place (t) : t - r.oldN + r.newN; wantId = to == TrackRemap::kLost ? 1 : to + 2; }
        if (canvas.track >= 0) { const int to = r.place (canvas.track); if (to == TrackRemap::kLost) { canvas.track = -1; canvas.hasTarget = false; } else canvas.track = to; }
        refresh();
    }
    void showParam (int track, int param, float initNorm = -1.0f)
    {
        auto* p = grid.pat();
        ParamDef pd {};
        juce::String label;
        if (p == nullptr || ! describeAny (song, engine, track, param, pd, label)) return;
        targetCombo.setSelectedId (track == kInstrumentTrack ? song.numTracks + 2 + (param - kPluginParamBase) / kPluginParamStride : track + 2,
                                   juce::dontSendNotification);
        rebuildParams();
        bool exists = false;
        for (auto& l : p->lanes) exists |= (l.track == track && l.param == param);
        if (! exists)
        {
            float n = 0.0f;
            if (isSynAutoParam (track, param)) n = initNorm >= 0.0f ? initNorm : 0.5f;
            else if (param >= kPluginParamBase)
            {
                if (auto* ap = engine.findPluginParam (track, param)) n = ap->getValue();
            }
            else
            {
                float cur = 0.0f;
                if (param == 0) cur = track < 0 ? song.masterVol : song.tracks[track].vol;
                else if (param == 1) cur = song.tracks[track].pan;
                else
                {
                    if (isFxParamId (param)) cur = (track < 0 ? song.masterFx[fxIdSlot (param)] : song.tracks[track].fx[fxIdSlot (param)]).p[fxIdIndex (param)];
                }
                n = valueToNorm (pd, cur);
            }
            const juce::ScopedLock sl (song.lock);
            p->lanes.push_back ({ track, param, { { 0.0f, n }, { (float) p->numRows, n } } });
        }
        select (track, param);
    }

    void paint (juce::Graphics& g) override { g.fillAll (Config::get().theme().card); }

    void resized() override
    {
        auto r = getLocalBounds();
        auto left = r.removeFromLeft (240).reduced (10);
        targetCombo.setBounds (left.removeFromTop (24));
        left.removeFromTop (4);
        filterEd.setBounds (left.removeFromTop (24));
        left.removeFromTop (4);
        auto bottom = left.removeFromBottom (112);
        learnBtn.setBounds (bottom.removeFromTop (26));
        bottom.removeFromTop (4);
        clearBtn.setBounds (bottom.removeFromTop (26));
        help.setBounds (bottom.withTrimmedTop (4));
        paramList.setBounds (left);
        canvas.setBounds (r.reduced (8));
    }

private:
    struct Entry { int track, param; juce::String label; };

    int getNumRows() override { return (int) entries.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (row >= (int) entries.size()) return;
        const auto th = Config::get().theme();
        if (selected) { g.setColour (th.accent); tk::sqFill (g, 2.0f, 1.0f, (float) w - 4, (float) h - 2, 6.0f); }
        const bool has = hasLane (entries[(size_t) row]);
        g.setColour (selected ? th.accentText : th.text);
        g.setFont (juce::Font (juce::FontOptions (13.0f, has ? juce::Font::bold : juce::Font::plain)));
        g.drawText ((has ? juce::String::fromUTF8 ("\xe2\x97\x8f ") : juce::String ("   ")) + entries[(size_t) row].label, 6, 0, w - 8, h, juce::Justification::centredLeft, true);
    }

    void selectedRowsChanged (int row) override
    {
        if (updating || row < 0 || row >= (int) entries.size()) return;
        canvas.track = entries[(size_t) row].track;
        canvas.param = entries[(size_t) row].param;
        canvas.hasTarget = true;
        canvas.repaint();
    }

    int currentTrack() const { const int id = targetCombo.getSelectedId(); return id > song.numTracks + 1 ? kInstrumentTrack : id - 2; }

    bool hasLane (const Entry& e)
    {
        if (auto* p = grid.pat())
            for (auto& l : p->lanes)
                if (l.track == e.track && l.param == e.param && ! l.points.empty()) return true;
        return false;
    }

    void rebuildParams()
    {
        entries.clear();
        const int t = currentTrack();
        const auto q = filterEd.getText().trim();
        auto consider = [&] (int tr, int param)
        {
            ParamDef pd {};
            juce::String label;
            if (describeAny (song, engine, tr, param, pd, label) && (q.isEmpty() || label.containsIgnoreCase (q)))
                entries.push_back ({ tr, param, label });
        };
        auto addPlugin = [&] (juce::AudioPluginInstance* pl, int tr, int unit)
        {
            if (pl == nullptr) return;
            const auto& ps = pl->getParameters();
            for (int i = 0; i < ps.size() && i < kPluginParamStride; ++i)
                if (ps.getUnchecked (i)->isAutomatable()) consider (tr, pluginParamId (unit, i));
        };
        if (t == kInstrumentTrack)
        {
            const int inst = targetCombo.getSelectedId() - (song.numTracks + 2);
            addPlugin (engine.getInstrumentPlugin (inst), t, inst);
            if (inst >= 0 && inst < (int) song.instruments.size() && song.instruments[(size_t) inst].type == Instrument::Synth)
            {
                const auto& in = song.instruments[(size_t) inst];
                auto addKeys = [&] (int engine, int layer)   // (the keys of the shown model; the others only appear once a lane exists)
                {
                    const bool va = engine == 4;
                    const int n = va ? (int) vaKeys().size() : (int) synKeys().size();
                    for (int k = 0; k < n; ++k) consider (t, synAutoParamId (inst, va, k, layer));
                };
                if (! layers::isStack (in)) addKeys (in.engine, -1);
                else for (int l = 0; l < layers::kMax; ++l) if (layers::used (in, l)) addKeys (layers::sound (in, l).engine, l);   // 0.3.248: every layer of a stack
            }
        }
        else
        {
            for (int param = 0; param < 2 + kNumFxSlots * kMaxFxParams; ++param) { consider (t, param); if (param == 1) consider (t, kWheelLane); }
            for (int slot = 0; slot < kNumFxSlots; ++slot) addPlugin (engine.getFxPlugin (t, slot), t, slot);
            if (t >= 0) for (int col = 0; col < song.columnsOf (t); ++col) for (int kind = 0; kind < 3; ++kind) consider (t, mpeLaneParam (col, kind));   // recorded MPE expression
        }
        updating = true;
        paramList.updateContent();
        paramList.deselectAllRows();
        updating = false;
        canvas.hasTarget = false;
        canvas.repaint();
        paramList.repaint();
    }

    void select (int track, int param)
    {
        for (size_t i = 0; i < entries.size(); ++i)
            if (entries[i].track == track && entries[i].param == param)
            {
                paramList.selectRow ((int) i);
                break;
            }
        canvas.track = track; canvas.param = param; canvas.hasTarget = true;
        canvas.repaint();
        paramList.repaint();
    }

    void deleteLane()
    {
        auto* p = grid.pat();
        if (p == nullptr || ! canvas.hasTarget) return;
        {
            const juce::ScopedLock sl (song.lock);
            p->lanes.erase (std::remove_if (p->lanes.begin(), p->lanes.end(),
                                            [&] (const AutoLane& l) { return l.track == canvas.track && l.param == canvas.param; }),
                            p->lanes.end());
        }
        canvas.repaint();
        paramList.repaint();
    }

    Song& song;
    TrackerGrid& grid;
    Engine& engine;
    juce::TextEditor filterEd;
    juce::TextButton learnBtn;
    juce::ComboBox targetCombo;
    juce::ListBox paramList;
    EnvelopeCanvas canvas;
    juce::TextButton clearBtn;
    juce::Label help;
    std::vector<Entry> entries;
    bool updating = false;
    int wantId = 0;
};
} // namespace tk
