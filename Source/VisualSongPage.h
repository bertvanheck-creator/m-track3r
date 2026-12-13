#pragma once
#include "VisualPages.h"

// Page 3 of the Visual synth window (0.3.225): the picture follows the song. A look per section of the song, the transition into each section,
// the Energy macro per section, and the pattern command Vxx.
namespace tk
{
// A menu of looks: the one in the rack now, the built-in presets, the user's own; `pick` gets the look and its name (an empty name: none)
inline void visLookMenu (VisualDirector& d, juce::Component* near, bool withNone, std::function<void (const VisualSettings&, const juce::String&)> pick)
{
    juce::PopupMenu m, built, mine;
    m.addItem (1, "The look in the rack now");
    for (int i = 0; i < kNumVisPresets; ++i) built.addItem (100 + i, visPresetName (i));
    m.addSubMenu ("Built-in presets", built);
    const auto& user = VisUserPresets::get().all();
    for (int i = 0; i < (int) user.size(); ++i) mine.addItem (1000 + i, user[(size_t) i].name);
    m.addSubMenu ("My presets", mine, ! user.empty());
    if (withNone) { m.addSeparator(); m.addItem (2, "None (the free look of the rack)"); }
    auto opts = juce::PopupMenu::Options();
    if (near != nullptr) opts = opts.withTargetComponent (near);
    m.showMenuAsync (opts, [&d, pick] (int r)
    {
        if (r <= 0) return;
        const auto keep = visact::read (d.getSong());
        if (r == 1) pick (keep, "Rack look");
        else if (r == 2) pick (keep, {});
        else if (r >= 100 && r < 100 + kNumVisPresets) pick (visPreset (r - 100, keep), visPresetName (r - 100));
        else if (r >= 1000)
        {
            const auto& u = VisUserPresets::get().all();
            if (r - 1000 < (int) u.size()) { auto s = u[(size_t) (r - 1000)].look; s.set (vpQuality, keep.get (vpQuality)); pick (s, u[(size_t) (r - 1000)].name); }
        }
    });
}

// The time line: the sections, their looks, the order list and the Energy macro
class VisTimeline : public juce::Component, private juce::ChangeListener
{
public:
    explicit VisTimeline (VisualDirector& d) : director (d) { VisThumbs::get().addChangeListener (this); }
    ~VisTimeline() override { VisThumbs::get().removeChangeListener (this); }
    std::function<void (int)> onSelect;      // a section (block) was clicked
    int selected = 1;
    static constexpr int kLabelW = 110, kRuler = 22, kSect = 36, kVisual = 74, kOrder = 24, kEnergy = 78, kGap = 8;
    static int wantedHeight() { return 10 + kRuler + kSect + kGap + kVisual + kGap + kOrder + kGap + kEnergy + 10; }

    void paint (juce::Graphics& g) override
    {
        const auto t = visui::th();
        const auto& map = director.getMap();
        const auto rig = director.getRig();
        rowsY();
        g.setFont (uiFont (12.0f));
        g.setColour (t.textDim);
        g.drawText ("Song sections", 12, ySect, kLabelW - 14, kSect, juce::Justification::centredLeft);
        g.drawText ("Visual", 12, yVis, kLabelW - 14, kVisual, juce::Justification::centredLeft);
        g.drawText ("Order", 12, yOrder, kLabelW - 14, kOrder, juce::Justification::centredLeft);
        g.drawText ("Energy macro", 12, yEnergy, kLabelW - 14, kEnergy, juce::Justification::centredLeft);
        if (map.blocks.empty() || map.total <= 0.0)
        {
            g.drawText ("The song has no order list yet.", kLabelW, ySect, getWidth() - kLabelW, kSect, juce::Justification::centredLeft);
            return;
        }
        // the ruler: bar numbers
        const double bars = map.total / 4.0;
        const int every = bars <= 24 ? 2 : bars <= 64 ? 8 : bars <= 160 ? 16 : 32;
        g.setFont (uiFont (10.5f));
        for (int b = 0; b <= (int) bars; b += every)
        {
            const float x = xOf (b * 4.0);
            g.setColour (t.textDim);
            g.drawText (juce::String (b + 1), juce::roundToInt (x) - 20, 10, 40, kRuler - 4, juce::Justification::centred);
        }
        // the sections, their looks and the energy
        juce::Path energy;
        for (int k = 0; k < (int) map.blocks.size(); ++k)
        {
            const auto& bl = map.blocks[(size_t) k];
            const float x0 = xOf (bl.start), x1 = xOf (bl.start + bl.beats);
            const auto sr = juce::Rectangle<float> (x0 + 1.5f, (float) ySect, juce::jmax (2.0f, x1 - x0 - 3.0f), (float) kSect);
            const bool sel = k == selected;
            g.setColour (sel ? t.accent.withAlpha (0.16f) : t.raised);
            sqFill (g, sr, 5.0f);
            g.setColour (sel ? t.accent : t.border);
            sqDraw (g, sr.reduced (0.5f), 5.0f);
            g.setColour (t.text);
            g.setFont (uiFont (12.5f, true));
            const auto barsText = juce::String (juce::roundToInt (bl.beats / 4.0)) + " bars";
            const float nameW = visui::textWidth (uiFont (12.5f, true), bl.name);
            g.drawText (bl.name, sr.reduced (8.0f, 0.0f), juce::Justification::centredLeft, true);
            if (sr.getWidth() > nameW + 70.0f) { g.setColour (t.textDim); g.setFont (uiFont (11.0f)); g.drawText (barsText, sr.reduced (8.0f, 0.0f).withTrimmedLeft (nameW + 6.0f), juce::Justification::centredLeft, true); }

            const auto* sl = rig.sectionLook (bl.name);
            const auto vr = juce::Rectangle<float> (x0 + 1.5f, (float) yVis, juce::jmax (2.0f, x1 - x0 - 3.0f), (float) kVisual);
            if (sl != nullptr) visDrawThumb (g, VisThumbs::get().of (sl->look), vr, 5.0f);
            else { g.setColour (t.field); sqFill (g, vr, 5.0f); }
            g.setColour (sl != nullptr ? juce::Colours::white : t.textDim);
            g.setFont (uiFont (11.5f, sl != nullptr));
            juce::String label = sl != nullptr ? (sl->lookName.isNotEmpty() ? sl->lookName : juce::String ("Own look")) : juce::String ("free look");
            if (sl != nullptr) { g.setColour (juce::Colours::black.withAlpha (0.55f)); g.drawText (label, vr.reduced (7.0f, 5.0f).translated (1.0f, 1.0f), juce::Justification::bottomLeft, true); g.setColour (juce::Colours::white); }
            g.drawText (label, vr.reduced (7.0f, 5.0f), juce::Justification::bottomLeft, true);
            if (sel) { g.setColour (t.accent); sqDraw (g, vr.reduced (0.5f), 5.0f, 1.6f); }
            // what else the section does: more looks, wandering, a build-up, a hit
            if (sl != nullptr)
            {
                juce::StringArray more;
                if (! sl->variants.empty()) more.add (juce::String ((int) sl->variants.size() + 1) + " looks");
                if (sl->evolve > 0.001f) more.add ("evolves");
                if (sl->build > 0) more.add ("build-up");
                if (sl->drop > 0) more.add ("drop");
                if (! more.isEmpty())
                {
                    g.setFont (uiFont (10.5f, true));
                    const auto text = more.joinIntoString (visDot());
                    const auto tag = juce::Rectangle<float> (vr.getX() + 4.0f, vr.getY() + 4.0f, juce::jmin (vr.getWidth() - 8.0f, visui::textWidth (uiFont (10.5f, true), text) + 12.0f), 16.0f);
                    g.setColour (juce::Colours::black.withAlpha (0.6f)); sqFill (g, tag, 4.0f);
                    g.setColour (juce::Colours::white); g.drawText (text, tag.reduced (4.0f, 0.0f), juce::Justification::centredLeft, true);
                }
            }

            // the energy of this section (flat), with the ramp of the transition into the next
            const float e = sl != nullptr ? sl->energy : rig.macros[0].value;
            const float ey = (float) yEnergy + 6.0f + (1.0f - e) * (kEnergy - 12.0f);
            if (k == 0) energy.startNewSubPath (x0, ey); else energy.lineTo (x0, ey);
            float endX = x1;
            if (k + 1 < (int) map.blocks.size())
            {
                const auto* sn = rig.sectionLook (map.blocks[(size_t) k + 1].name);
                const double len = visLengthBeats (sn != nullptr ? sn->length : 1);
                if (sn == nullptr || sn->early) endX = xOf (map.blocks[(size_t) k + 1].start - len);
            }
            energy.lineTo (juce::jmax (x0, endX), ey);
        }
        energy.lineTo (xOf (map.total), energy.getCurrentPosition().y);
        {
            juce::Path fill (energy);
            fill.lineTo (xOf (map.total), (float) (yEnergy + kEnergy));
            fill.lineTo (xOf (0.0), (float) (yEnergy + kEnergy));
            fill.closeSubPath();
            g.setColour (t.accent.withAlpha (0.12f));
            g.fillPath (fill);
            g.setColour (t.accent);
            g.strokePath (energy, juce::PathStrokeType (1.8f));
        }
        // the joins: a diamond where one section goes into the next
        for (int k = 1; k < (int) map.blocks.size(); ++k)
        {
            const auto* sn = rig.sectionLook (map.blocks[(size_t) k].name);
            const float x = xOf (map.blocks[(size_t) k].start), y = (float) yVis + kVisual * 0.5f;
            juce::Path d; d.addRectangle (-8.0f, -8.0f, 16.0f, 16.0f);
            d.applyTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::pi / 4.0f).translated (x, y));
            g.setColour (k == selected ? t.accent : t.panel);
            g.fillPath (d);
            g.setColour (sn != nullptr && sn->transition == 0 ? t.textDim : t.text.withAlpha (0.8f));
            g.strokePath (d, juce::PathStrokeType (1.3f));
        }
        // the order list
        g.setFont (uiFont (10.5f));
        for (int i = 0; i < (int) map.orderStart.size(); ++i)
        {
            const float x0 = xOf (map.orderStart[(size_t) i]), x1 = xOf (map.orderStart[(size_t) i] + map.orderBeats[(size_t) i]);
            const auto r = juce::Rectangle<float> (x0 + 1.0f, (float) yOrder, juce::jmax (1.0f, x1 - x0 - 2.0f), (float) kOrder);
            g.setColour (t.field); sqFill (g, r, 3.0f);
            g.setColour (t.border); sqDraw (g, r.reduced (0.5f), 3.0f);
            if (r.getWidth() > 18.0f) { g.setColour (t.textDim); g.drawText (juce::String (orderPattern (i)).paddedLeft ('0', 2), r, juce::Justification::centred); }
        }
        // where the song is
        if (director.getEngine().isPlaying())
        {
            const float x = xOf (director.getBrain().beatNow());
            g.setColour (juce::Colours::white);
            g.fillRect (x - 1.0f, (float) ySect - 4.0f, 2.0f, (float) (yEnergy + kEnergy - ySect + 8));
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto& map = director.getMap();
        if (map.blocks.empty()) return;
        rowsY();
        const int k = blockAtX ((float) e.x);
        if (k < 0) return;
        if (e.y >= yEnergy) { dragEnergy = k; setEnergy (k, e.y); return; }
        selected = k;
        repaint();
        if (onSelect) onSelect (k);
        if (e.y >= yVis && e.y < yVis + kVisual)
        {
            const auto name = map.blocks[(size_t) k].name;
            visLookMenu (director, nullptr, true, [this, name] (const VisualSettings& look, const juce::String& lookName)
            {
                visact::editRig (director.getSong(), [&] (VisualRig& r)
                {
                    if (lookName.isEmpty()) { r.sections.erase (std::remove_if (r.sections.begin(), r.sections.end(), [&] (const VisSectionLook& s) { return s.section == name; }), r.sections.end()); return; }
                    auto* s = r.sectionLook (name);
                    if (s == nullptr) { r.sections.push_back ({}); s = &r.sections.back(); s->section = name; s->energy = r.macros[0].value; }
                    s->look = look; s->lookName = lookName == "Rack look" ? juce::String() : lookName;
                });
                repaint();
            });
        }
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (dragEnergy >= 0) setEnergy (dragEnergy, e.y); }
    void mouseUp (const juce::MouseEvent&) override { dragEnergy = -1; }

private:
    void rowsY() { ySect = 10 + kRuler; yVis = ySect + kSect + kGap; yOrder = yVis + kVisual + kGap; yEnergy = yOrder + kOrder + kGap; }
    float xOf (double beat) const
    {
        const auto& map = director.getMap();
        const float w = (float) (getWidth() - kLabelW - 12);
        return (float) kLabelW + (float) (beat / juce::jmax (1.0, map.total)) * w;
    }
    int blockAtX (float x) const
    {
        const auto& map = director.getMap();
        for (int k = 0; k < (int) map.blocks.size(); ++k)
            if (x >= xOf (map.blocks[(size_t) k].start) && x < xOf (map.blocks[(size_t) k].start + map.blocks[(size_t) k].beats)) return k;
        return -1;
    }
    int orderPattern (int i) const { auto& s = director.getSong(); const juce::ScopedLock sl (s.lock); return i < (int) s.order.size() ? s.order[(size_t) i] : 0; }
    void setEnergy (int k, int y)
    {
        const float e = juce::jlimit (0.0f, 1.0f, 1.0f - (float) (y - yEnergy - 6) / (float) (kEnergy - 12));
        const auto name = director.getMap().blocks[(size_t) k].name;
        visact::editRig (director.getSong(), [&] (VisualRig& r)
        {
            auto* s = r.sectionLook (name);
            if (s == nullptr) { r.sections.push_back ({}); s = &r.sections.back(); s->section = name; s->look = director.getSong().visual; }
            s->energy = e;
        });
        repaint();
    }
    void changeListenerCallback (juce::ChangeBroadcaster*) override { repaint(); }
    VisualDirector& director;
    int ySect = 0, yVis = 0, yOrder = 0, yEnergy = 0, dragEnergy = -1;
};

// The automation of the song: curves that move a setting or a macro as the song goes on (in the place of the time line)
class VisAutomation : public juce::Component
{
public:
    explicit VisAutomation (VisualDirector& d) : director (d)
    {
        lane.setTextWhenNothingSelected ("No curve yet");
        lane.setWantsKeyboardFocus (false);
        lane.onChange = [this] { selected = lane.getSelectedId() - 1; repaint(); };
        add.setButtonText ("+ Curve...");
        add.setTooltip ("A new curve over the song for a setting or a macro");
        add.onClick = [this] { addMenu(); };
        remove.setButtonText ("Remove");
        remove.setTooltip ("Remove this curve");
        remove.onClick = [this]
        {
            visact::editRig (director.getSong(), [this] (VisualRig& r) { if (selected >= 0 && selected < (int) r.lanes.size()) r.lanes.erase (r.lanes.begin() + selected); });
            selected = juce::jmax (0, selected - 1);
            sync();
        };
        for (juce::Component* c : { (juce::Component*) &lane, (juce::Component*) &add, (juce::Component*) &remove }) addAndMakeVisible (*c);
    }
    static juce::String targetName (const VisualRig& rig, int target)
    {
        if (target >= kVisLaneMacro) return "Macro: " + rig.macros[(size_t) juce::jlimit (0, kVisMacros - 1, target - kVisLaneMacro)].name;
        const auto& p = visParams()[(size_t) target];
        return juce::String (p.group) + visDot() + p.name;
    }
    void sync()
    {
        const auto rig = visact::readRig (director.getSong());
        juce::StringArray names;
        for (auto& l : rig.lanes) names.add (targetName (rig, l.target));
        if (names != shownNames)
        {
            shownNames = names;
            lane.clear (juce::dontSendNotification);
            lane.addItemList (names, 1);
        }
        selected = names.isEmpty() ? -1 : juce::jlimit (0, names.size() - 1, selected);
        lane.setSelectedId (selected + 1, juce::dontSendNotification);
        remove.setEnabled (selected >= 0);
        repaint();
    }
    // (used by the manual's pictures and the tests)
    void select (int i) { selected = i; sync(); }
    juce::Rectangle<float> graph() const { return { 12.0f, 66.0f, (float) getWidth() - 24.0f, (float) getHeight() - 80.0f }; }

    void paint (juce::Graphics& g) override
    {
        const auto t = visui::th();
        const auto& map = director.getMap();
        const auto rig = visact::readRig (director.getSong());
        const auto a = graph();
        g.setFont (uiFont (12.0f));
        g.setColour (t.textDim);
        g.drawText (selected < 0 ? "Add a curve, then click in the graph to set points."
                                 : "Click: a new point. Drag it. Right-click: remove it. Ctrl: between the beats.",
                    remove.getRight() + 14, 10, getWidth() - remove.getRight() - 26, 28, juce::Justification::centredLeft, true);
        g.setColour (t.field);
        sqFill (g, a, 6.0f);
        if (map.blocks.empty() || map.total <= 0.0) return;
        for (int k = 0; k < (int) map.blocks.size(); ++k)
        {
            const auto& bl = map.blocks[(size_t) k];
            const float x0 = xOf (bl.start), x1 = xOf (bl.start + bl.beats);
            if (k > 0) { g.setColour (t.border); g.fillRect (x0, a.getY() - 18.0f, 1.0f, a.getHeight() + 18.0f); }
            g.setColour (t.textDim);
            g.setFont (uiFont (11.0f));
            g.drawText (bl.name, juce::Rectangle<float> (x0 + 4.0f, a.getY() - 18.0f, juce::jmax (0.0f, x1 - x0 - 8.0f), 16.0f), juce::Justification::centredLeft, true);
        }
        g.setColour (t.border.withAlpha (0.6f));
        g.fillRect (a.getX(), a.getCentreY(), a.getWidth(), 1.0f);
        for (int i = 0; i < (int) rig.lanes.size(); ++i)
            if (i != selected) draw (g, rig.lanes[(size_t) i], t.textDim.withAlpha (0.35f), false);
        if (selected >= 0 && selected < (int) rig.lanes.size()) draw (g, rig.lanes[(size_t) selected], t.accent, true);
        if (director.getEngine().isPlaying())
        {
            g.setColour (juce::Colours::white);
            g.fillRect (xOf (director.getBrain().beatNow()) - 1.0f, a.getY(), 2.0f, a.getHeight());
        }
    }
    void resized() override
    {
        lane.setBounds (12, 11, juce::jmin (260, getWidth() / 3), 26);
        add.setBounds (lane.getRight() + 8, 11, 100, 26);
        remove.setBounds (add.getRight() + 8, 11, 80, 26);
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        drag = -1;
        const auto rig = visact::readRig (director.getSong());
        if (selected < 0 || selected >= (int) rig.lanes.size() || ! graph().expanded (6.0f).contains (e.position)) return;
        const auto& l = rig.lanes[(size_t) selected];
        int hit = -1;
        for (int i = 0; i < (int) l.points.size(); ++i)
            if (juce::Point<float> (xOf (l.points[(size_t) i].beat), yOf (l.points[(size_t) i].value)).getDistanceFrom (e.position) < 9.0f) hit = i;
        if (e.mods.isPopupMenu())
        {
            if (hit >= 0) edit ([hit] (VisLane& x) { if (hit < (int) x.points.size()) x.points.erase (x.points.begin() + hit); });
            return;
        }
        if (hit < 0)
        {
            if ((int) l.points.size() >= kVisMaxLanePoints) return;
            const VisPoint p { beatAt (e.position.x, e.mods.isCtrlDown()), valueAt (e.position.y) };
            edit ([p, &hit] (VisLane& x)
            {
                auto it = std::upper_bound (x.points.begin(), x.points.end(), p, [] (const VisPoint& a, const VisPoint& b) { return a.beat < b.beat; });
                hit = (int) (x.points.insert (it, p) - x.points.begin());
            });
        }
        drag = hit;
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (drag < 0) return;
        const double beat = beatAt (e.position.x, e.mods.isCtrlDown());
        const float value = valueAt (e.position.y);
        edit ([this, beat, value] (VisLane& x)
        {
            if (drag >= (int) x.points.size()) return;
            const double lo = drag > 0 ? x.points[(size_t) drag - 1].beat : 0.0;   // (a point does not pass its neighbours)
            const double hi = drag + 1 < (int) x.points.size() ? x.points[(size_t) drag + 1].beat : director.getMap().total;
            x.points[(size_t) drag] = { juce::jlimit (lo, juce::jmax (lo, hi), beat), value };
        });
    }
    void mouseUp (const juce::MouseEvent&) override { drag = -1; }

private:
    float xOf (double beat) const { const auto a = graph(); return a.getX() + (float) (beat / juce::jmax (1.0, director.getMap().total)) * a.getWidth(); }
    float yOf (float v) const { const auto a = graph(); return a.getBottom() - 6.0f - v * (a.getHeight() - 12.0f); }
    double beatAt (float x, bool free) const
    {
        const auto a = graph();
        const double total = director.getMap().total, beat = juce::jlimit (0.0, total, (double) (x - a.getX()) / a.getWidth() * total);
        return free ? beat : std::round (beat);
    }
    float valueAt (float y) const { const auto a = graph(); return juce::jlimit (0.0f, 1.0f, (a.getBottom() - 6.0f - y) / (a.getHeight() - 12.0f)); }
    void draw (juce::Graphics& g, const VisLane& l, juce::Colour c, bool points) const
    {
        if (l.points.empty()) return;
        juce::Path p;
        p.startNewSubPath (xOf (0.0), yOf (l.points.front().value));
        for (auto& q : l.points) p.lineTo (xOf (q.beat), yOf (q.value));
        p.lineTo (xOf (director.getMap().total), yOf (l.points.back().value));
        g.setColour (c);
        g.strokePath (p, juce::PathStrokeType (1.8f));
        if (points) for (auto& q : l.points) g.fillEllipse (xOf (q.beat) - 4.0f, yOf (q.value) - 4.0f, 8.0f, 8.0f);
    }
    void edit (std::function<void (VisLane&)> fn)
    {
        visact::editRig (director.getSong(), [&] (VisualRig& r) { if (selected >= 0 && selected < (int) r.lanes.size()) fn (r.lanes[(size_t) selected]); });
        repaint();
    }
    void addMenu()
    {
        const auto rig = visact::readRig (director.getSong());
        juce::PopupMenu m, macros;
        for (int i = 0; i < kVisMacros; ++i) macros.addItem (1 + kVisLaneMacro + i, rig.macros[(size_t) i].name);
        m.addSubMenu ("A macro", macros);
        juce::String group;
        juce::PopupMenu sub;
        for (int i = 0; i <= kNumVisParams; ++i)
        {
            const bool end = i == kNumVisParams;
            if (! end && ! visModulatable (i)) continue;
            if (end || group != visParams()[(size_t) i].group)
            {
                if (group.isNotEmpty()) m.addSubMenu (group, sub);
                sub = {};
                if (end) break;
                group = visParams()[(size_t) i].group;
            }
            sub.addItem (1 + i, visParamName (i, visact::read (director.getSong())));
        }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&add), [sp = juce::Component::SafePointer<VisAutomation> (this)] (int r)
        {
            if (sp == nullptr || r <= 0) return;
            sp->addCurve (r - 1);
        });
    }
public:
    // A flat line where the setting is now, so nothing moves until a point is dragged
    void addCurve (int target)
    {
        visact::editRig (director.getSong(), [&] (VisualRig& g)
        {
            if ((int) g.lanes.size() >= kVisMaxLanes || ! visLaneTargetOk (target)) return;
            VisLane l;
            l.target = target;
            float v = 0.5f;
            if (target >= kVisLaneMacro) v = g.macros[(size_t) (target - kVisLaneMacro)].value;
            else { const auto& p = visParams()[(size_t) target]; v = (director.getSong().visual.get (target) - p.lo) / juce::jmax (1.0e-6f, p.hi - p.lo); }
            l.points.push_back ({ 0.0, juce::jlimit (0.0f, 1.0f, v) });
            g.lanes.push_back (l);
            selected = (int) g.lanes.size() - 1;
        });
        sync();
    }
private:
    VisualDirector& director;
    juce::ComboBox lane;
    juce::TextButton add, remove;
    juce::StringArray shownNames;
    int selected = 0, drag = -1;
};

// What happens at the chosen section (the way into it, its variations, build-up and drop) and what counts for the whole song
class VisTransitionBox : public juce::Component, private juce::ChangeListener
{
public:
    enum Tab { TransitionTab = 0, VariationTab, BuildTab, SongTab };

    explicit VisTransitionBox (VisualDirector& d) : director (d)
    {
        tabs.setItems ({ "Transition", "Variation", "Build & drop", "Whole song" });
        tabs.onChange = [this] (int i) { showTab (i); };
        addAndMakeVisible (tabs);

        // ---- the way into the section
        type.setItems (visTransitionNames());
        length.setItems (visLengthNames());
        curve.setItems (juce::StringArray::fromTokens (TK_VIS_CURVES, "|", ""));
        starts.setItems ({ "before the section, lands on its first beat", "on the first beat" });
        for (auto* c : { &type, &length, &curve, &starts }) c->wraps = true;
        type.onChange = [this] (int v) { edit ([v] (VisSectionLook& s) { s.transition = v; }); };
        length.onChange = [this] (int v) { edit ([v] (VisSectionLook& s) { s.length = v; }); };
        curve.onChange = [this] (int v) { edit ([v] (VisSectionLook& s) { s.curve = v; }); };
        starts.onChange = [this] (int v) { edit ([v] (VisSectionLook& s) { s.early = v == 0; }); };
        look.setButtonText ("Choose a look...");
        look.setTooltip ("The look this section shows (a preset, one of your own, or the look in the rack now)");
        look.onClick = [this]
        {
            visLookMenu (director, &look, true, [this] (const VisualSettings& l, const juce::String& n)
            {
                const auto name = sectionName();
                visact::editRig (director.getSong(), [&] (VisualRig& r)
                {
                    if (n.isEmpty()) { r.sections.erase (std::remove_if (r.sections.begin(), r.sections.end(), [&] (const VisSectionLook& s) { return s.section == name; }), r.sections.end()); return; }
                    auto* s = r.sectionLook (name);
                    if (s == nullptr) { r.sections.push_back ({}); s = &r.sections.back(); s->section = name; s->energy = r.macros[0].value; }
                    s->look = l; s->lookName = n == "Rack look" ? juce::String() : n;
                });
                sync();
            });
        };

        // ---- the variations
        addLook.setButtonText ("Add a look...");
        addLook.setTooltip ("Another look for this section: the looks take turns");
        addLook.onClick = [this]
        {
            visLookMenu (director, &addLook, false, [this] (const VisualSettings& l, const juce::String& n)
            {
                edit ([&] (VisSectionLook& s) { if ((int) s.variants.size() < kVisMaxVariants) s.variants.push_back ({ n, l }); });
                sync();
            });
        };
        makeLooks.setButtonText ("Make 3 variations");
        makeLooks.setTooltip ("Three changed copies of the section's look (press again for others)");
        makeLooks.onClick = [this] { makeVariations(); };
        noLooks.setButtonText ("Remove all");
        noLooks.onClick = [this] { edit ([] (VisSectionLook& s) { s.variants.clear(); }); sync(); };
        every.setItems (juce::StringArray::fromTokens (TK_VIS_VAR_EVERY, "|", ""));
        every.onChange = [this] (int v) { edit ([v] (VisSectionLook& s) { s.varEvery = v; }); };
        percentSlider (evolve);
        evolve.setTooltip ("The settings drift slowly by themselves while the section plays");
        evolve.onValueChange = [this] { const float v = (float) evolve.getValue() / 100.0f; edit ([v] (VisSectionLook& s) { s.evolve = v; }); };

        // ---- build-up and drop
        build.setItems (juce::StringArray::fromTokens (TK_VIS_BUILD, "|", ""));
        drop.setItems (juce::StringArray::fromTokens (TK_VIS_DROPS, "|", ""));
        build.wraps = drop.wraps = true;
        build.onChange = [this] (int v) { edit ([v] (VisSectionLook& s) { s.build = v; }); };
        drop.onChange = [this] (int v) { edit ([v] (VisSectionLook& s) { s.drop = v; }); };

        // ---- the whole song
        combo (autoType, TK_VIS_TRANSITIONS, [] (VisualRig& r, int v) { r.autoTransition = v; });
        combo (autoLength, TK_VIS_LENGTHS, [] (VisualRig& r, int v) { r.autoLength = v; });
        combo (autoCurve, TK_VIS_CURVES, [] (VisualRig& r, int v) { r.autoCurve = v; });
        combo (vType, TK_VIS_TRANSITIONS, [] (VisualRig& r, int v) { r.vTransition = v; });
        combo (vLength, TK_VIS_LENGTHS, [] (VisualRig& r, int v) { r.vLength = v; });
        combo (vCurve, TK_VIS_CURVES, [] (VisualRig& r, int v) { r.vCurve = v; });
        combo (soft, TK_VIS_SOFT, [] (VisualRig& r, int v) { r.soft = v; });
        combo (onBreak, TK_VIS_ON_BREAK, [] (VisualRig& r, int v) { r.onBreak = v; });
        combo (onReturn, TK_VIS_ON_RETURN, [] (VisualRig& r, int v) { r.onReturn = v; });
        combo (onFill, TK_VIS_ON_FILL, [] (VisualRig& r, int v) { r.onFill = v; });
        autoType.setTooltip ("\"Change scene\" of the rack goes to the next scene with this transition");
        vType.setTooltip ("The pattern command Vxx switches to preset xx on its row (V00 - V22 the built-in presets, V80 and up your own)");
        soft.setTooltip ("A changed scene, palette, filter or other list setting fades in over this time instead of jumping");
        percentSlider (freeEvolve);
        freeEvolve.setTooltip ("The look of the rack drifts slowly by itself (the sections have their own, on Variation)");
        freeEvolve.onValueChange = [this] { const float v = (float) freeEvolve.getValue() / 100.0f; visact::editRig (director.getSong(), [v] (VisualRig& r) { r.evolve = v; }); };

        follow.setButtonText ("Follow the song");
        follow.setTooltip ("The picture changes with the sections of the song (the mode at the top left)");
        follow.onClick = [this] { visact::editRig (director.getSong(), [] (VisualRig& r) { r.mode = 1; }); sync(); };

        for (juce::Component* c : all()) { c->setWantsKeyboardFocus (false); addChildComponent (*c); }
        VisThumbs::get().addChangeListener (this);
    }
    ~VisTransitionBox() override { VisThumbs::get().removeChangeListener (this); }

    void setBlock (int k) { block = k; sync(); }
    void showTab (int t) { tab = juce::jlimit (0, 3, t); tabs.setSelected (tab); sync(); }
    void makeVariations()
    {
        auto& rnd = juce::Random::getSystemRandom();
        edit ([&] (VisSectionLook& s)
        {
            s.variants.clear();
            for (int i = 0; i < kVisMaxVariants; ++i) s.variants.push_back ({ "Variation " + juce::String (i + 1), visMutate (rnd, s.look, 0.45f + 0.2f * (float) i) });
        });
        sync();
    }
    void sync()
    {
        const auto rig = visact::readRig (director.getSong());
        const auto* s = rig.sectionLook (sectionName());
        const VisSectionLook none;
        const auto& now = s != nullptr ? *s : none;
        type.setSelected (now.transition);
        length.setSelected (now.length);
        curve.setSelected (now.curve);
        starts.setSelected (now.early ? 0 : 1);
        every.setSelected (now.varEvery);
        if (! evolve.isMouseButtonDown()) evolve.setValue (now.evolve * 100.0, juce::dontSendNotification);
        build.setSelected (now.build);
        drop.setSelected (now.drop);
        auto pick = [] (juce::ComboBox& b, int v) { b.setSelectedId (v + 1, juce::dontSendNotification); };
        pick (autoType, rig.autoTransition); pick (autoLength, rig.autoLength); pick (autoCurve, rig.autoCurve);
        pick (vType, rig.vTransition); pick (vLength, rig.vLength); pick (vCurve, rig.vCurve);
        pick (soft, rig.soft); pick (onBreak, rig.onBreak); pick (onReturn, rig.onReturn); pick (onFill, rig.onFill);
        if (! freeEvolve.isMouseButtonDown()) freeEvolve.setValue (rig.evolve * 100.0, juce::dontSendNotification);

        const bool join = block > 0;
        for (juce::Component* c : { (juce::Component*) &type, (juce::Component*) &length, (juce::Component*) &curve, (juce::Component*) &starts, (juce::Component*) &build, (juce::Component*) &drop }) c->setEnabled (join);
        addLook.setEnabled ((int) now.variants.size() < kVisMaxVariants);
        noLooks.setEnabled (! now.variants.empty());
        for (juce::Component* c : all()) c->setVisible (tabOf (c) == tab);
        follow.setVisible (rig.mode != 1 && tab != SongTab);
        resized();
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        const auto t = visui::th();
        visui::box (g, getLocalBounds());
        const auto& map = director.getMap();
        const auto rig = visact::readRig (director.getSong());
        const auto* s = rig.sectionLook (sectionName());
        auto label = [&] (const juce::String& text, const juce::Component& beside)
        {
            g.setColour (t.textDim);
            g.setFont (uiFont (12.5f));
            g.drawText (text, 20, beside.getY(), kLabel - 24, 26, juce::Justification::centredLeft, true);
        };
        g.setColour (t.text);
        g.setFont (uiFont (13.0f, true));
        juce::String what = "Choose a section in the time line below";
        if (tab == SongTab) what = "For the whole song";
        else if (block >= 0 && block < (int) map.blocks.size())
        {
            const auto& bl = map.blocks[(size_t) block];
            const juce::String bar = "  (bar " + juce::String (juce::roundToInt (bl.start / 4.0) + 1) + ")";
            if (tab == VariationTab) what = bl.name + bar;
            else what = block == 0 ? bl.name + " (the start: nothing comes before it)" : map.blocks[(size_t) block - 1].name + "  >  " + bl.name + bar;
        }
        g.drawText (what, 20, 50, getWidth() - 40, 20, juce::Justification::centredLeft, true);

        if (tab == TransitionTab)
        {
            label ("Type", type); label ("Length", length); label ("Moves", curve); label ("Starts", starts); label ("Look", look);
            g.setColour (t.text);
            g.drawText (s == nullptr ? juce::String ("the free look of the rack") : (s->lookName.isNotEmpty() ? s->lookName : juce::String ("its own look")),
                        look.getRight() + 12, look.getY(), getWidth() - look.getRight() - 30, 28, juce::Justification::centredLeft, true);
        }
        else if (tab == VariationTab)
        {
            const int n = 1 + (s != nullptr ? (int) s->variants.size() : 0);
            for (int i = 0; i <= kVisMaxVariants; ++i)
            {
                const auto r = thumb (i);
                if (s != nullptr && i < n) visDrawThumb (g, VisThumbs::get().of (i == 0 ? s->look : s->variants[(size_t) i - 1].look), r.toFloat(), 5.0f);
                else { g.setColour (t.field); sqFill (g, r.toFloat(), 5.0f); }
                g.setColour (t.textDim);
                g.setFont (uiFont (11.0f));
                juce::String name;
                if (i == 0) name = s == nullptr ? "free look" : "the section's look";
                else if (i < n) name = s->variants[(size_t) i - 1].name + " (click: remove)";
                g.drawText (name, r.getX(), r.getBottom() + 3, r.getWidth(), 14, juce::Justification::centredLeft, true);
            }
            label ("Change every", every); label ("Evolve", evolve);
        }
        else if (tab == BuildTab)
        {
            label ("Build-up", build); label ("First beat", drop);
            g.setColour (t.textDim);
            g.setFont (uiFont (12.0f));
            g.drawFittedText ("The build-up zooms in, speeds up and starts to glow in the bars before this section; the first beat can hit with a flash, a punch or a burst. "
                              "Both work in \"Follow the song\" while the song plays.", 20, drop.getBottom() + 14, getWidth() - 40, 54, juce::Justification::topLeft, 3);
        }
        else
        {
            label ("Change scene", autoType); label ("Command Vxx", vType); label ("Changes fade over", soft); label ("Free look evolves", freeEvolve);
            label ("Kick drops out", onBreak); label ("Kick comes back", onReturn); label ("A fill", onFill);
        }
        if (follow.isVisible())
        {
            g.setColour (t.accent);
            g.setFont (uiFont (12.5f));
            g.drawText ("The picture follows these looks only in the mode", 20, getHeight() - 36, getWidth() - 200, 26, juce::Justification::centredLeft, true);
        }
    }
    void resized() override
    {
        tabs.setBounds (16, 12, getWidth() - 32, 28);
        const int w = juce::jmax (100, getWidth() - kLabel - 20);
        auto chips = [w] (VisChips& c, int& y) { const int h = c.wraps ? c.heightFor (w) : 26; c.setBounds (kLabel, y, w, h); y += h + 8; };
        int y = 78;
        chips (type, y); chips (length, y); chips (curve, y); chips (starts, y);
        look.setBounds (kLabel, y, 140, 28);

        const int bw = juce::jmin (150, (getWidth() - 56) / 3);
        const int ty = thumb (0).getBottom() + 24;
        addLook.setBounds (20, ty, bw, 28); makeLooks.setBounds (28 + bw, ty, bw, 28); noLooks.setBounds (36 + bw * 2, ty, bw, 28);
        y = ty + 40;
        every.setBounds (kLabel, y, w, 26); y += 36;
        evolve.setBounds (kLabel, y + 1, juce::jmin (320, w), 24);

        y = 78;
        chips (build, y); chips (drop, y);

        y = 78;
        const int third = juce::jmax (60, (w - 16) / 3);
        autoType.setBounds (kLabel, y, third, 26); autoLength.setBounds (kLabel + third + 8, y, third, 26); autoCurve.setBounds (kLabel + 2 * third + 16, y, third, 26); y += 32;
        vType.setBounds (kLabel, y, third, 26); vLength.setBounds (kLabel + third + 8, y, third, 26); vCurve.setBounds (kLabel + 2 * third + 16, y, third, 26); y += 32;
        soft.setBounds (kLabel, y, third, 26); y += 32;
        freeEvolve.setBounds (kLabel, y + 1, juce::jmin (320, w), 24); y += 32;
        for (auto* b : { &onBreak, &onReturn, &onFill }) { b->setBounds (kLabel, y, juce::jmin (w, third + 40), 26); y += 32; }

        follow.setBounds (getWidth() - 166, getHeight() - 36, 150, 26);
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (tab != VariationTab) return;
        for (int i = 1; i <= kVisMaxVariants; ++i)
            if (thumb (i).contains (e.getPosition()))
            {
                const auto rig = visact::readRig (director.getSong());
                const auto* s = rig.sectionLook (sectionName());
                if (s != nullptr && i <= (int) s->variants.size()) { edit ([i] (VisSectionLook& x) { x.variants.erase (x.variants.begin() + (i - 1)); }); sync(); }
                return;
            }
    }

private:
    static constexpr int kLabel = 136;
    juce::Rectangle<int> thumb (int i) const
    {
        const int w = juce::jmax (40, juce::jmin (150, (getWidth() - 40 - 3 * 10) / 4));
        return { 20 + i * (w + 10), 78, w, w * 9 / 16 };
    }
    std::vector<juce::Component*> all()
    {
        return { &type, &length, &curve, &starts, &look, &addLook, &makeLooks, &noLooks, &every, &evolve, &build, &drop,
                 &autoType, &autoLength, &autoCurve, &vType, &vLength, &vCurve, &soft, &freeEvolve, &onBreak, &onReturn, &onFill, &follow };
    }
    int tabOf (const juce::Component* c) const
    {
        for (const juce::Component* x : { (const juce::Component*) &type, (const juce::Component*) &length, (const juce::Component*) &curve, (const juce::Component*) &starts, (const juce::Component*) &look }) if (c == x) return TransitionTab;
        for (const juce::Component* x : { (const juce::Component*) &addLook, (const juce::Component*) &makeLooks, (const juce::Component*) &noLooks, (const juce::Component*) &every, (const juce::Component*) &evolve }) if (c == x) return VariationTab;
        if (c == &build || c == &drop) return BuildTab;
        return SongTab;
    }
    static void percentSlider (juce::Slider& s)
    {
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setRange (0.0, 100.0, 1.0);
        s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 20);
        s.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v)) + " %"; };
        s.updateText();
    }
    void combo (juce::ComboBox& b, const char* items, void (*set) (VisualRig&, int))
    {
        b.addItemList (juce::StringArray::fromTokens (items, "|", ""), 1);
        b.onChange = [this, &b, set] { const int v = b.getSelectedId() - 1; if (v >= 0) visact::editRig (director.getSong(), [set, v] (VisualRig& r) { set (r, v); }); };
    }
    juce::String sectionName() const { const auto& m = director.getMap(); return block >= 0 && block < (int) m.blocks.size() ? m.blocks[(size_t) block].name : juce::String(); }
    void edit (std::function<void (VisSectionLook&)> fn)
    {
        const auto name = sectionName();
        if (name.isEmpty()) return;
        visact::editRig (director.getSong(), [&] (VisualRig& r)
        {
            auto* s = r.sectionLook (name);
            if (s == nullptr) { r.sections.push_back ({}); s = &r.sections.back(); s->section = name; s->look = director.getSong().visual; s->energy = r.macros[0].value; }
            fn (*s);
        });
        repaint();
    }
    void changeListenerCallback (juce::ChangeBroadcaster*) override { repaint(); }

    VisualDirector& director;
    int block = 1, tab = 0;
    VisChips tabs, type, length, curve, starts, every, build, drop;
    juce::TextButton look, addLook, makeLooks, noLooks, follow;
    juce::ComboBox autoType, autoLength, autoCurve, vType, vLength, vCurve, soft, onBreak, onReturn, onFill;
    juce::Slider evolve, freeEvolve;
};

class VisSongPage : public VisPage
{
public:
    explicit VisSongPage (VisualDirector& d) : VisPage (d), box (d), timeline (d), automation (d)
    {
        views.setItems ({ "Sections", "Automation" });
        views.onChange = [this] (int v) { showView (v); };
        addAndMakeVisible (views);
        addAndMakeVisible (box);
        addAndMakeVisible (timeline);
        addChildComponent (automation);
        timeline.onSelect = [this] (int k) { box.setBlock (k); };
        box.setBlock (1);
    }
    // (also for the manual's pictures)
    void showView (int v)
    {
        views.setSelected (v);
        timeline.setVisible (v == 0);
        automation.setVisible (v == 1);
        if (v == 1) automation.sync();
        repaint();
    }
    VisTransitionBox& getBox() { return box; }
    VisAutomation& getAutomation() { return automation; }
    juce::Rectangle<int> previewArea() const override { return preview; }
    void shownNow() override { director.rebuildMap(); box.sync(); automation.sync(); }
    void tick() override
    {
        if (++slow % 15 == 0) { box.sync(); if (automation.isVisible() && ! automation.isMouseButtonDown (true)) automation.sync(); }
        timeline.repaint();
        automation.repaint();
    }
    void paint (juce::Graphics& g) override
    {
        VisPage::paint (g);
        visui::box (g, timeline.getBounds());
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        auto bottom = r.removeFromBottom (VisTimeline::wantedHeight());
        timeline.setBounds (bottom);
        automation.setBounds (bottom);
        r.removeFromBottom (6);
        views.setBounds (r.removeFromBottom (26));
        r.removeFromBottom (8);
        const int pw = juce::jmin (r.getWidth() * 46 / 100, r.getHeight() * 16 / 9);
        preview = r.removeFromLeft (pw).withHeight (juce::jmin (r.getHeight(), pw * 9 / 16));
        r.removeFromLeft (14);
        box.setBounds (r);
    }
private:
    VisTransitionBox box;
    VisTimeline timeline;
    VisAutomation automation;
    VisChips views;
    juce::Rectangle<int> preview;
    int slow = 0;
};
} // namespace tk
