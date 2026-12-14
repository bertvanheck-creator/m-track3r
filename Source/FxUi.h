#pragma once
#include "TrackEdit.h"
#include "MidiLearn.h"
#include "Look.h"
#include "Effects.h"
#include "TrackBar.h"
#include "HalftimeUi.h"
#include "FxPanel.h"
#include "FloatWin.h"
#include <functional>

namespace tk
{
inline EffectSlot& slotRef (Song& s, int track, int slot)
{
    if (isRackAddr (track)) return s.racks[juce::jlimit (0, kMaxRacks - 1, rackIndex (track))].fx[slot];
    return track < 0 ? s.masterFx[slot] : s.tracks[track].fx[slot];
}

// "Master", an FX rack's name or the track name
inline juce::String fxOwnerName (const Song& s, int track)
{
    if (isRackAddr (track)) return s.racks[juce::jlimit (0, kMaxRacks - 1, rackIndex (track))].name;
    return track < 0 ? juce::String ("Master") : trackName (track);
}

using AutomateFn = std::function<void (int track, int param)>;

// Hosted plug-in commands from an effect slot (track -1 = master).
enum class PluginAction { Choose, Edit, Clear, Keep };   // Keep: the plug-in is about to go, remember its sound for undo
using PluginFxFn = std::function<void (int track, int slot, PluginAction)>;

// How an effect window moves its effect to the chain of another track (0.3.132; set once by the main window, which also moves the instance of a hosted plug-in and
// tells the other views): (track, slot, toTrack), -1 = master. Returns the slot the effect has now, or -1 when it did not move (that chain is full).
inline std::function<int (int, int, int)>& fxMoveHook() { static std::function<int (int, int, int)> f; return f; }

// Rendering with the settings of a Stretch effect (set once by the main window): (track, slot, source) -> what happened.
// source: 1 = the sound of this chain, current pattern; 2 = the same, whole song; 10 + i = the sample of instrument i.
inline std::function<juce::String (int, int, int)>& fxStretchHook() { static std::function<juce::String (int, int, int)> f; return f; }

// The picture of the sound in a Halftime effect, for its panel (set once by the main window): (track, slot).
inline std::function<const HalfScope* (int, int)>& fxScopeHook() { static std::function<const HalfScope* (int, int)> f; return f; }

// What any other effect hears and does, and the tempo of the song, for its panel (set once by the main window)
inline std::function<const FxScope* (int, int)>& fxLiveHook() { static std::function<const FxScope* (int, int)> f; return f; }

// Opens the editor of a built-in effect as a window that stays open (0.3.159; set once by the main window): (track, slot, the button it was opened from, automate). False: use the pop-up instead.
inline std::function<bool (int, int, juce::Rectangle<int>, AutomateFn)>& fxWindowHook() { static std::function<bool (int, int, juce::Rectangle<int>, AutomateFn)> f; return f; }

// The editor of one effect slot: the panel of its effect (FxPanel.h, DividedTime has its own: HalftimeUi.h). A right-click on a control automates it.
// The Track bar on top (not for an effect of an FX rack) shows the chain the effect is in; another choice moves it there and the editor follows it.
class EffectEditor : public juce::Component
{
public:
    EffectEditor (Song& s, int trackIdx, int slotIdx, AutomateFn automate)
        : song (s), track (trackIdx), slot (slotIdx), onAutomate (std::move (automate))
    {
        const auto& fx = slotRef (song, track, slot);
        type = fx.type;

        title.setFont (uiFont (15.0f, true));
        setTitle();
        addAndMakeVisible (title);
        if (! isRackAddr (track) && fxMoveHook() != nullptr)
        {
            PluginTrackBarSpec bs;
            bs.effect = true;
            bs.tracks = [this] { return trackBarTracks (song); };
            bs.get = [this] { return track < 0 ? kOutMaster : track; };
            bs.set = [this] (int v)
            {
                const int to = v == kOutMaster ? -1 : v;
                if (to == track || fxMoveHook() == nullptr) return;
                const int ns = fxMoveHook() (track, slot, to);
                if (ns >= 0) { track = to; slot = ns; setTitle(); }
            };
            bar = std::make_unique<PluginTrackBar> (std::move (bs));
            addAndMakeVisible (*bar);
        }

        bypass.setButtonText ("Bypass");
        bypass.setToggleState (fx.bypass, juce::dontSendNotification);
        bypass.onClick = [this]
        {
            if (! stillValid()) return;
            { const juce::ScopedLock sl (song.lock); slotRef (song, track, slot).bypass = bypass.getToggleState(); }
            if (onSlotChanged) onSlotChanged();
        };
        addAndMakeVisible (bypass);

        if (fx.type == kFxHalftime)   // a front panel of its own
        {
            half = std::make_unique<HalftimePanel>();
            half->get = [this] (int k) { return slotRef (song, track, slot).p[k]; };
            half->set = [this] (int k, float v) { if (! stillValid()) return; const juce::ScopedLock sl (song.lock); slotRef (song, track, slot).p[k] = v; };
            half->scope = [this] () -> const HalfScope* { return fxScopeHook() != nullptr ? fxScopeHook() (track, slot) : nullptr; };
            if (! isRackAddr (track)) half->automate = [this] (int k) { if (onAutomate) onAutomate (track, fxParamId (slot, k)); };
            half->learnAdd = [this] (juce::PopupMenu& m, int k, int id) { midilearn::add (m, id, track, fxParamId (slot, k), effectDef (type).params[k].name); };
            half->learnPick = [this] (int result, int id, int k) { return midilearn::chosen (result, id, track, fxParamId (slot, k)); };
            addAndMakeVisible (*half);
        }
        if (half == nullptr && fx.type > 0 && fx.type < kNumEffects)
        {
            panel = std::make_unique<FxPanel> (fx.type);
            panel->get = [this] (int k) { return slotRef (song, track, slot).p[k]; };
            panel->set = [this] (int k, float v) { if (! stillValid()) return; const juce::ScopedLock sl (song.lock); slotRef (song, track, slot).p[k] = v; };
            panel->getBypass = [this] { return slotRef (song, track, slot).bypass; };
            panel->setBypass = [this] (bool b)
            {
                if (! stillValid()) return;
                { const juce::ScopedLock sl (song.lock); slotRef (song, track, slot).bypass = b; }
                if (onSlotChanged) onSlotChanged();
            };
            panel->scope = [this] () -> const FxScope* { return fxLiveHook() != nullptr ? fxLiveHook() (track, slot) : nullptr; };
            panel->bpm = [this] { return song.bpm; };
            panel->extraText = [this]() -> juce::String
            {
                const auto& sl = slotRef (song, track, slot);
                if (type == 13) return sl.impulse != nullptr ? sl.impulse->name + juce::String::formatted ("   (%.1f s)", sl.impulse->audio.getNumSamples() / sl.impulse->rate) : juce::String ("Load an impulse response...");
                return sl.side < 0 || sl.side >= song.numTracks ? juce::String ("This track itself") : "Side chain: " + trackName (sl.side) + (song.tracks[sl.side].name != trackName (sl.side) && song.tracks[sl.side].name.isNotEmpty() ? "  -  " + song.tracks[sl.side].name : juce::String());
            };
            panel->impulse = [this] { return slotRef (song, track, slot).impulse; };
            panel->extraClick = [this] { type == 13 ? impulseMenu() : sideMenu(); };
            if (! isRackAddr (track)) panel->automate = [this] (int k) { if (onAutomate) onAutomate (track, fxParamId (slot, k)); };
            panel->learnAdd = [this] (juce::PopupMenu& m, int k, int id) { midilearn::add (m, id, track, fxParamId (slot, k), effectDef (type).params[k].name); };
            panel->learnPick = [this] (int result, int id, int k) { return midilearn::chosen (result, id, track, fxParamId (slot, k)); };
            addAndMakeVisible (*panel);
            panel->refresh();
        }
        if (fx.type == kFxStretch && fxStretchHook() != nullptr)
        {
            const bool rack = isRackAddr (track);
            fillSources();
            source.setTextWhenNothingSelected ("Choose what to stretch");
            if (! rack) source.setSelectedId (1, juce::dontSendNotification);
            render.setButtonText ("Render to sample instrument");
            render.setTooltip ("Stretches the chosen sound in one go with the settings above (Freeze, Catch up and Mix are not used) and adds the result as a new sample instrument.");
            render.onClick = [this]
            {
                if (! stillValid()) return;
                fillSources();
                if (source.getSelectedId() == 0 || fxStretchHook() == nullptr) { status.setText ("Choose what to stretch first.", juce::dontSendNotification); return; }
                status.setText (fxStretchHook() (track, slot, source.getSelectedId()), juce::dontSendNotification);
            };
            status.setFont (uiFont (12.0f));
            status.setMinimumHorizontalScale (0.8f);
            addAndMakeVisible (source);
            addAndMakeVisible (render);
            addAndMakeVisible (status);
            hasRender = true;
        }
        if (panel != nullptr) { title.setVisible (false); bypass.setVisible (false); }   // (the panel has the name and the Active switch)
        for (auto* c : getChildren()) c->setWantsKeyboardFocus (false);
        const int body = half != nullptr ? 52 + HalftimePanel::kH + 4 : panel != nullptr ? 14 + panel->getHeight() + (hasRender ? kRenderH : 0) : 52;
        setSize (half != nullptr || panel != nullptr ? HalftimePanel::kW + 28 : 400, (bar != nullptr ? PluginTrackBar::kHeight : 0) + body + 12);
    }

    // Convolver: the user's own impulse response. Reads the file into the song; false (with a message in `why`) when it is not a sound.
    bool loadImpulse (const juce::File& file, juce::String& why)
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (file));
        if (rd == nullptr || rd->lengthInSamples < 2 || rd->sampleRate < 2000.0) { why = "\"" + file.getFileName() + "\" is not a sound file M-Track3r can read."; return false; }
        juce::AudioBuffer<float> b ((int) juce::jmin (rd->numChannels, 2u), (int) juce::jmin (rd->lengthInSamples, (juce::int64) (rd->sampleRate * 6.0)));
        rd->read (&b, 0, b.getNumSamples(), 0, true, true);
        auto ir = ImpulseFile::make (file.getFileNameWithoutExtension(), std::move (b), rd->sampleRate);
        if (ir == nullptr || ! stillValid()) { why = "There is no sound in \"" + file.getFileName() + "\"."; return false; }
        { const juce::ScopedLock sl (song.lock); auto& s = slotRef (song, track, slot); std::swap (s.impulse, ir); s.p[6] = 1.0f; s.p[1] = 4.0f; }   // (the whole file: the Length makes it shorter)
        if (panel != nullptr) panel->refresh();
        if (onSlotChanged) onSlotChanged();
        return true;
    }

    PluginTrackBar* getTrackBar() const { return bar.get(); }   // (the self-test)
    HalftimePanel* getHalftimePanel() const { return half.get(); }
    FxPanel* getPanel() const { return panel.get(); }
    int testRender (int sourceId) { source.setSelectedId (sourceId, juce::dontSendNotification); if (render.onClick) render.onClick(); return source.getSelectedId(); }
    int getTrack() const { return track; }
    int getSlot() const { return slot; }
    int getType() const { return type; }
    int numSliders() const { return panel != nullptr ? effectDef (type).numParams : 0; }
    float testSliderMax (int k) const { return effectDef (type).params[juce::jlimit (0, kMaxFxParams - 1, k)].max; }
    float testSlider (int k) const { return panel != nullptr ? panel->p (k) : 0.0f; }
    void testSetSlider (int k, float v) { if (panel != nullptr) panel->change (k, v); }
    bool testBypassed() const { return panel != nullptr ? panel->isBypassed() : bypass.getToggleState(); }
    juce::ComboBox& testSources() { return source; }

    // For an editor that stays open (EffectWindow): is the effect it was made for still where it was, ...
    bool stillValid() const { return ! gone && track < song.numTracks && slotRef (song, track, slot).type == type; }
    void dismiss() { gone = true; }
    // ... a note column was added or removed at `at`: the tracks from there on moved (the editor of a removed track is done) ...
    void shiftTracks (int at, int delta)
    {
        if (track < 0 || track < at) return;   // (the master bus and the racks have negative addresses)
        if (delta < 0 && track == at) gone = true;
        else track += delta;
    }
    void tracksMoved (const TrackRemap& r) { if (track < 0) return; const int t = r.place (track); if (t == TrackRemap::kLost) gone = true; else track = t; }
    // ... and show what the slot holds now (undo, the slot menu, co-op, a renamed track, a new instrument). False when the effect is gone.
    bool sync()
    {
        if (! stillValid()) return false;
        const auto& fx = slotRef (song, track, slot);
        bypass.setToggleState (fx.bypass, juce::dontSendNotification);
        setTitle();
        if (bar != nullptr && shownTrack != track) { shownTrack = track; bar->rebuild(); }
        if (hasRender) fillSources();
        return true;
    }
    std::function<void()> onSlotChanged;   // bypass was clicked here: the slot buttons show it

    void resized() override
    {
        auto all = getLocalBounds();
        if (bar != nullptr) bar->setBounds (all.removeFromTop (PluginTrackBar::kHeight));
        if (panel != nullptr)
        {
            auto r = all.reduced (14, 7);
            panel->setTopLeftPosition (r.getX(), r.getY());
            if (hasRender)
            {
                auto bottom = r.withTrimmedTop (panel->getHeight() + 8).withHeight (kRenderH - 8);
                source.setBounds (bottom.removeFromTop (26));
                bottom.removeFromTop (6);
                auto line = bottom.removeFromTop (28);
                render.setBounds (line.removeFromRight (230));
                status.setBounds (line.withTrimmedRight (10));
            }
            return;
        }
        auto r = all.reduced (14, 10);
        auto top = r.removeFromTop (30);
        bypass.setBounds (top.removeFromRight (80));
        title.setBounds (top);
        r.removeFromTop (4);
        if (half != nullptr) half->setBounds (r.removeFromTop (HalftimePanel::kH).withSizeKeepingCentre (HalftimePanel::kW, HalftimePanel::kH));
    }

private:
    // What "Render to sample instrument" can stretch: the sound of this chain and every sample. The choice stays with its instrument when the list changes.
    void fillSources()
    {
        std::vector<std::pair<int, juce::String>> items;
        if (! isRackAddr (track))
        {
            items.push_back ({ 1, track < 0 ? "Whole mix, current pattern" : "This track, current pattern" });
            items.push_back ({ 2, track < 0 ? "Whole mix, whole song" : "This track, whole song" });
        }
        {
            const juce::ScopedLock sl (song.lock);
            for (int i = 0; i < (int) song.instruments.size(); ++i)
            {
                const auto& in = song.instruments[(size_t) i];
                if (in.type == Instrument::Sampler && in.sample.getNumSamples() > 0) items.push_back ({ 10 + i, "Sample of instrument " + juce::String (i) + ": " + in.name });
            }
        }
        bool same = (int) items.size() == source.getNumItems();
        for (int i = 0; same && i < (int) items.size(); ++i) same = source.getItemId (i) == items[(size_t) i].first && source.getItemText (i) == items[(size_t) i].second;
        if (same) return;
        const int was = source.getSelectedId();
        const auto wasName = source.getText().fromFirstOccurrenceOf (": ", false, false);
        source.clear (juce::dontSendNotification);
        for (const auto& it : items) source.addItem (it.second, it.first);
        int pick = 0;
        for (const auto& it : items)
        {
            const bool match = was >= 10 ? it.first >= 10 && it.second.fromFirstOccurrenceOf (": ", false, false) == wasName : it.first == was;
            if (match && (pick == 0 || it.first == was)) pick = it.first;
        }
        if (pick != 0) source.setSelectedId (pick, juce::dontSendNotification);
    }

    void setTitle()
    {
        title.setText (fxOwnerName (song, track) + "  -  Fx" + juce::String (slot + 1) + ": " + effectDef (slotRef (song, track, slot).type).name, juce::dontSendNotification);
    }

    Song& song;
    int track, slot;
    AutomateFn onAutomate;
    juce::Label title;
    juce::ToggleButton bypass;
    void impulseMenu()
    {
        juce::PopupMenu m;
        const bool has = slotRef (song, track, slot).impulse != nullptr;
        m.addItem (1, "Load an impulse response..."); m.addItem (2, "Take it out of the song", has);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (panel.get()).withMousePosition(), [safe = juce::Component::SafePointer<EffectEditor> (this)] (int id)
        {
            if (safe == nullptr || ! safe->stillValid()) return;
            if (id == 2)
            {
                ImpulseRef old;
                { const juce::ScopedLock sl (safe->song.lock); auto& s = slotRef (safe->song, safe->track, safe->slot); std::swap (s.impulse, old); s.p[6] = 0.0f; }
                safe->panel->refresh();
                if (safe->onSlotChanged) safe->onSlotChanged();
            }
            if (id != 1) return;
            safe->chooser = std::make_unique<juce::FileChooser> ("Load an impulse response", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
            safe->chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& fc)
            {
                if (safe == nullptr || fc.getResult() == juce::File()) return;
                juce::String why;
                if (! safe->loadImpulse (fc.getResult(), why)) juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Impulse response", why);
            });
        });
    }
    void sideMenu()
    {
        juce::PopupMenu m;
        const int cur = slotRef (song, track, slot).side;
        m.addItem (1, "This track itself (no side chain)", true, cur < 0);
        m.addSeparator();
        for (const auto& t : trackBarTracks (song)) if (t.first != track) m.addItem (10 + t.first, "Side chain: " + t.second, true, cur == t.first);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (panel.get()).withMousePosition(), [safe = juce::Component::SafePointer<EffectEditor> (this)] (int id)
        {
            if (safe == nullptr || id == 0 || ! safe->stillValid()) return;
            { const juce::ScopedLock sl (safe->song.lock); slotRef (safe->song, safe->track, safe->slot).side = id == 1 ? -1 : id - 10; }
            safe->panel->repaint();
        });
    }

    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<PluginTrackBar> bar;
    std::unique_ptr<HalftimePanel> half;
    std::unique_ptr<FxPanel> panel;
    static constexpr int kRenderH = 110;
    bool hasRender = false;
    int type = 0, shownTrack = -1000;
    bool gone = false;
    juce::ComboBox source;
    juce::TextButton render;
    juce::Label status;
};

// The editor of a built-in effect in a window of its own (0.3.159: Stretch, 0.3.160: every effect): it stays open while you work in the program and above it
// (not above other programs). It follows its slot and closes itself when the effect is no longer there. Keys it does not use go to the main window (play, stop, undo, ...).
class EffectWindow : public juce::DocumentWindow, private juce::Timer
{
public:
    EffectWindow (Song& s, int track, int slot, AutomateFn automate, std::function<void (EffectWindow*)> onClose,
                  std::function<bool (const juce::KeyPress&)> onKey, std::function<void()> onChanged)
        : juce::DocumentWindow ("Effect", Config::get().theme().card, juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton),
          song (s), closeFn (std::move (onClose)), keyFn (std::move (onKey))
    {
        setUsingNativeTitleBar (true);
        editor = new EffectEditor (s, track, slot, std::move (automate));
        editor->onSlotChanged = std::move (onChanged);
        setContentOwned (editor, true);
        tips = std::make_unique<juce::TooltipWindow> (editor, 600);
        floatwin::makeFullScreenAble (*this, true);
        updateName();
        startTimerHz (8);
    }

    // Beside `anchor` (the slot button): right of it when there is room, else left of it, always on the screen. A step aside from a window that is already
    // at that place (`taken`: the top-left corners of the other effect windows), so that every title bar can be reached.
    void showBeside (juce::Rectangle<int> anchor, const std::vector<juce::Point<int>>& taken = {})
    {
        if (const auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (anchor))
        {
            const auto area = d->userArea.withTrimmedTop (34).reduced (4);   // (room for the title bar)
            auto b = getBounds();
            const int right = anchor.getRight() + 14;
            b.setPosition (right + b.getWidth() <= area.getRight() ? right : anchor.getX() - 14 - b.getWidth(), anchor.getCentreY() - b.getHeight() / 2);
            b = b.constrainedWithin (area);
            auto isFree = [&taken] (juce::Point<int> p) { for (const auto& q : taken) if (std::abs (p.x - q.x) < 28 && std::abs (p.y - q.y) < 30) return false; return true; };
            auto place = b;
            for (int i = 1; i <= 40 && ! isFree (place.getPosition()); ++i)   // down and right, or up and left where the screen ends
            {
                const int step = (i + 1) / 2 * 32;
                place = b.translated (i % 2 != 0 ? step : -step, i % 2 != 0 ? step : -step).constrainedWithin (area);
            }
            setBounds (place);
        }
        else centreWithSize (getWidth(), getHeight());
        open();
    }
    // At the place where another effect window was (the slot got another effect).
    void showAt (juce::Point<int> topLeft)
    {
        auto b = getBounds().withPosition (topLeft);
        if (const auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (b)) b = b.constrainedWithin (d->userArea.withTrimmedTop (34).reduced (4));
        setBounds (b);
        open();
    }
    void open()
    {
        setAlwaysOnTop (juce::Process::isForegroundProcess());
        setVisible (true);
        toFront (true);
    }

    EffectEditor& getEditor() { return *editor; }
    bool showsSlot (int track, int slot) const { return editor->stillValid() && editor->getTrack() == track && editor->getSlot() == slot; }
    // Closes soon: the owner removes the window after the current call (this may be called while a key of this window is being handled).
    void dismiss() { editor->dismiss(); setVisible (false); }
    void testTick() { timerCallback(); }

    void closeButtonPressed() override
    {
        setVisible (false);
        if (closeFn) closeFn (this);
    }

    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress (juce::KeyPress::escapeKey)) { closeButtonPressed(); return true; }
        return keyFn != nullptr && keyFn (k);
    }

private:
    void timerCallback() override
    {
        if (! editor->sync()) { stopTimer(); closeButtonPressed(); return; }
        updateName();
        const auto card = Config::get().theme().card;
        if (getBackgroundColour() != card) setBackgroundColour (card);
        const bool front = juce::Process::isForegroundProcess();
        if (isVisible() && ! isMinimised() && front != isAlwaysOnTop()) setAlwaysOnTop (front);
    }

    void updateName()
    {
        const auto n = juce::String (effectDef (editor->getType()).name) + "  -  " + fxOwnerName (song, editor->getTrack()) + " Fx" + juce::String (editor->getSlot() + 1);
        if (n != getName()) setName (n);
    }

    Song& song;
    std::function<void (EffectWindow*)> closeFn;
    std::function<bool (const juce::KeyPress&)> keyFn;
    EffectEditor* editor = nullptr;   // (owned by the window as its content)
    std::unique_ptr<juce::TooltipWindow> tips;   // (the tooltips of the main window do not reach another window)
};

// An effect slot of the mixer: a click opens the menu, a double-click opens the editor (the window of a plug-in, the parameters of a built-in effect).
// The menu of a slot that holds an effect waits a moment to see whether the click is the first of a double-click (an empty slot shows it at once).
class SlotButton : public juce::TextButton, private juce::Timer
{
public:
    std::function<void()> onMenu, onEdit;
    bool holdsEffect = false;

    SlotButton() { onClick = [this] { clicked1(); }; }
    ~SlotButton() override { stopTimer(); }

    bool menuPending() const { return isTimerRunning(); }
    void doubleClicked()
    {
        stopTimer();
        lastDouble = juce::Time::getMillisecondCounter();
        if (onEdit) onEdit();
    }

    void mouseDoubleClick (const juce::MouseEvent&) override { if (holdsEffect) doubleClicked(); }

private:
    void clicked1()
    {
        if (juce::Time::getMillisecondCounter() - lastDouble < 80) return;   // the second click of a double-click (the double-click came first)
        if (! holdsEffect) { if (onMenu) onMenu(); return; }
        startTimer (juce::jmin (260, juce::MouseEvent::getDoubleClickTimeout()));
    }
    void timerCallback() override { stopTimer(); if (onMenu) onMenu(); }

    juce::uint32 lastDouble = 0;
};

// The insert slots of a track (or of the master bus when track == -1).
class FxRack : public juce::Component
{
public:
    FxRack (Song& s, int trackIdx, AutomateFn automate, PluginFxFn plug)
        : song (s), track (trackIdx), onAutomate (std::move (automate)), onPlugin (std::move (plug))
    {
        for (int i = 0; i < kNumFxSlots; ++i)
        {
            buttons[i].onMenu = [this, i] { showMenu (i); };
            buttons[i].onEdit = [this, i] { editSlot (i); };
            buttons[i].setWantsKeyboardFocus (false);
            buttons[i].getProperties().set ("slot", true);
            addAndMakeVisible (buttons[i]);
        }
        refresh();
    }

    void refresh()
    {
        for (int i = 0; i < kNumFxSlots; ++i)
        {
            const auto& fx = slotRef (song, track, i);
            const bool empty = fx.type == 0;
            const juce::String nm = fx.type == kPluginFx ? (fx.plugin.name.isEmpty() ? juce::String ("Plug-in") : fx.plugin.name)
                                                          : juce::String (effectDef (fx.type).name);
            buttons[i].setButtonText (empty ? "-" : nm + (fx.bypass ? " (off)" : ""));
            // (the studio look paints a filled slot in the colours of its effect, as its panel does)
            const auto hues = fxui::accentOf (fx.type);
            auto& props = buttons[i].getProperties();
            if (empty || fx.type == kPluginFx) { props.remove ("fxA"); props.remove ("fxB"); props.remove ("fxC"); }
            else { props.set ("fxA", (juce::int64) hues.a.getARGB()); props.set ("fxB", (juce::int64) hues.b.getARGB()); props.set ("fxC", (juce::int64) hues.c.getARGB()); }
            buttons[i].repaint();
            buttons[i].setToggleState (! empty && ! fx.bypass, juce::dontSendNotification);
            buttons[i].holdsEffect = ! empty;
            buttons[i].setTooltip ("Fx" + juce::String (i + 1) + (empty ? ": click for effect menu" : fx.type == kPluginFx ? ": click for effect menu, double-click opens the plug-in window"
                                                                                                                          : ": click for effect menu, double-click edits the parameters"));
        }
    }

    // Double-click on a slot: the window of the plug-in, the parameters of a built-in effect
    void editSlot (int slot)
    {
        const auto type = slotRef (song, track, slot).type;
        if (type == kPluginFx) { if (onPlugin) onPlugin (track, slot, PluginAction::Edit); }
        else if (type != 0) openEditor (slot);
    }

    // (for the tests: the same as a click / a double-click on the button of a slot)
    void testClick (int slot) { if (buttons[slot].onClick) buttons[slot].onClick(); }
    void testDoubleClick (int slot) { buttons[slot].doubleClicked(); }
    bool testMenuPending (int slot) const { return buttons[slot].menuPending(); }

    // what a choice in the menu of a slot does (100 + type = that effect, 150 = a plug-in, 1 = the editor, 2 = bypass)
    void pick (int slot, int id)
    {
        if (id == 0) return;
        if (id == 150)
        {
            if (onPlugin) onPlugin (track, slot, PluginAction::Choose);
        }
        else if (id >= 100)
        {
            const bool wasPlugin = slotRef (song, track, slot).type == kPluginFx;
            if (wasPlugin && onPlugin) onPlugin (track, slot, PluginAction::Keep);   // (undo brings it back with its sound)
            { const juce::ScopedLock sl (song.lock); resetSlot (slotRef (song, track, slot), id - 100); }
            if (wasPlugin && onPlugin) onPlugin (track, slot, PluginAction::Clear);
            refresh();
            if (id > 100) openEditor (slot);
        }
        else if (id == 1)
        {
            if (slotRef (song, track, slot).type == kPluginFx) { if (onPlugin) onPlugin (track, slot, PluginAction::Edit); }
            else openEditor (slot);
        }
        else if (id == 2)
        {
            { const juce::ScopedLock sl (song.lock); auto& fx = slotRef (song, track, slot); fx.bypass = ! fx.bypass; }
            refresh();
        }
    }

    void resized() override
    {
        auto r = getLocalBounds();
        const int h = r.getHeight() / kNumFxSlots;
        for (int i = 0; i < kNumFxSlots; ++i)
            buttons[i].setBounds (r.removeFromTop (h).reduced (0, 1));
    }

private:
    void showMenu (int slot)
    {
        juce::PopupMenu m;
        const auto& cur = slotRef (song, track, slot);
        for (int t = 0; t < kNumEffects; ++t)
            m.addItem (100 + t, t == 0 ? "(empty)" : effectDef (t).name, true, cur.type == t);
        m.addItem (150, "VST plug-in...", true, cur.type == kPluginFx);
        m.addSeparator();
        m.addItem (1, cur.type == kPluginFx ? "Open plug-in window" : "Edit parameters...", cur.type != 0);
        m.addItem (2, "Bypass", cur.type != 0, cur.bypass);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&buttons[slot]), [this, slot] (int id) { pick (slot, id); });
    }

    void openEditor (int slot)
    {
        // a window that stays open while you work (without a main window, as in a test: a pop-up)
        if (fxWindowHook() != nullptr && fxWindowHook() (track, slot, buttons[slot].getScreenBounds(), onAutomate)) return;
        auto* ed = new EffectEditor (song, track, slot, onAutomate);
        juce::CallOutBox::launchAsynchronously (std::unique_ptr<juce::Component> (ed), buttons[slot].getScreenBounds(), nullptr);
    }

    Song& song;
    int track;
    AutomateFn onAutomate;
    PluginFxFn onPlugin;
    SlotButton buttons[kNumFxSlots];
};
} // namespace tk
