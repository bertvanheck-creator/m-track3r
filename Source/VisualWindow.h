#pragma once
#include "VisualLive.h"
#include "VisualExport.h"

// The windows of the Visual synth: the settings window (0.3.223: five pages - the rack with its macros, modulation, the song, the presets, live - with one
// picture that moves to where the page wants it) and the full screen, a window of its own that shows only the picture, on any screen.
namespace tk
{
namespace visact
{
// Into the live mode: decks that were never used start with the look of the rack (A) and the first pad (B)
inline void goLive (VisualDirector& d)
{
    auto& song = d.getSong();
    const juce::ScopedLock sl (song.lock);
    auto& r = song.visualRig;
    if (r.live.nameA.isEmpty() && r.live.nameB.isEmpty() && r.live.deckA == VisualSettings {} && r.live.deckB == VisualSettings {})
    {
        r.live.deckA = song.visual;
        r.live.nameA = "Rack look";
        for (int i = 0; i < kNumVisPresets; ++i) if (visPreset (i, song.visual) == song.visual) r.live.nameA = visPresetName (i);
        bool found = false;
        r.live.deckB = visLookByName (r.live.pads[0], song.visual, &found);
        r.live.nameB = found ? r.live.pads[0] : juce::String();
        r.live.fader = 0.0f;
    }
    r.mode = 2;
}
} // namespace visact

//==============================================================================
// The full screen: a window without a frame that covers one screen and shows only the picture
class VisualStage : public juce::Component, private juce::Timer
{
public:
    VisualStage (VisualDirector& d) : director (d), view (d)
    {
        setName ("M-Track3r Visuals");
        setOpaque (true);
        setWantsKeyboardFocus (true);
        view.hideIdleCursor = true;
        view.onDoubleClick = [this] { close(); };
        addAndMakeVisible (view);
        view.setWantsKeyboardFocus (false);
        view.setMouseClickGrabsKeyboardFocus (false);
        hint.setJustificationType (juce::Justification::centred);
        hint.setColour (juce::Label::backgroundColourId, juce::Colours::black.withAlpha (0.65f));
        hint.setColour (juce::Label::textColourId, juce::Colours::white);
        hint.setFont (uiFont (14.0f));
        hint.setInterceptsMouseClicks (false, false);
        view.addAndMakeVisible (hint);
        if (live()) say ("Live: Esc or double-click leaves     Q-I, A-K: pads     Space: fade     hold 1-0, -, =: effects", 6000);
        else say ("Esc or double-click: leave     Left / Right: scene     P: preset     R: random     F: random filters     X: filters off     Up / Down: speed     Enter: play / stop", 7000);
    }
    ~VisualStage() override { director.setHolds (0, 0); }

    std::function<void()> onClose, onTogglePlay;
    int screen = 0;

    void showOn (const juce::Rectangle<int>& area)
    {
        setBounds (area);
        addToDesktop (juce::ComponentPeer::windowAppearsOnTaskbar);
        setBounds (area);
        setVisible (true);
        toFront (true);
        grabKeyboardFocus();
    }
    VisualView& getView() { return view; }

    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
    void resized() override
    {
        view.setBounds (getLocalBounds());
        const int w = juce::jmin (getWidth() - 40, 1040);
        hint.setBounds ((getWidth() - w) / 2, getHeight() - 74, w, 34);
    }
    void userTriedToCloseWindow() override { close(); }
    void mouseDoubleClick (const juce::MouseEvent&) override { close(); }

    bool keyStateChanged (bool) override { if (live()) director.setHolds (0, VisLivePage::keyHolds()); return false; }
    bool keyPressed (const juce::KeyPress& k) override
    {
        auto& song = director.getSong();
        const int code = k.getKeyCode();
        if (code == juce::KeyPress::escapeKey || code == juce::KeyPress::F11Key) { close(); return true; }
        if (k.getModifiers().isCommandDown() || k.getModifiers().isAltDown()) return false;
        if (code == juce::KeyPress::returnKey) { if (onTogglePlay) onTogglePlay(); return true; }
        if (live()) return VisLivePage::liveKey (director, k);
        if (code == juce::KeyPress::rightKey || code == juce::KeyPress::spaceKey) { visact::stepScene (song, 1); sayScene(); return true; }
        if (code == juce::KeyPress::leftKey) { visact::stepScene (song, -1); sayScene(); return true; }
        if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey)
        {
            visact::nudge (song, vpSpeed, code == juce::KeyPress::upKey ? 0.1f : -0.1f);
            say ("Speed " + juce::String (visact::read (song).get (vpSpeed), 2), 1500);
            return true;
        }
        const auto c = juce::CharacterFunctions::toUpperCase (k.getTextCharacter());
        if (c == 'R') { director.remember(); visact::random (song); say ("Random look", 1500); return true; }
        if (c == 'F') { director.remember(); visact::randomFilters (song); say (visact::filterNames (visact::read (song)), 2000); return true; }
        if (c == 'X') { director.remember(); visact::apply (song, visNoFilters (visact::read (song))); say ("Filters off", 1500); return true; }
        if (c == 'P') { nextPreset = (nextPreset + 1) % kNumVisPresets; visact::fadeTo (director, visPreset (nextPreset), 1, 2.0); say (visPresetName (nextPreset), 2000); return true; }
        return false;
    }

private:
    bool live() const { return visact::readRig (director.getSong()).mode == 2; }
    void sayScene() { say (juce::StringArray::fromTokens (visParams()[vpScene].choices, "|", "")[visact::read (director.getSong()).choice (vpScene)], 1500); }
    void say (const juce::String& text, int ms) { hint.setText (text, juce::dontSendNotification); hint.setVisible (true); view.repaint(); startTimer (ms); }
    void timerCallback() override { stopTimer(); hint.setVisible (false); view.repaint(); }
    void close()
    {
        // (not from inside its own event: the owner deletes the window)
        juce::Component::SafePointer<VisualStage> me (this);
        juce::MessageManager::callAsync ([me] { if (me != nullptr && me->onClose) me->onClose(); });
    }

    VisualDirector& director;
    VisualView view;
    juce::Label hint;
    int nextPreset = 0;
};

//==============================================================================
class VisualPanel : public juce::Component, public juce::DragAndDropContainer, private juce::Timer
{
public:
    enum Page { RackPage = 0, ModPage, SongPage, PresetsPage, LivePage };

    VisualPanel (VisualDirector& d, VisMidiMap& m) : director (d), midi (m), view (d), rack (d), mod (d), songPage (d), browser (d), live (d, m)
    {
        for (auto* p : pages()) addChildComponent (*p);
        addAndMakeVisible (view);
        view.onDoubleClick = [this] { if (onFullScreen) onFullScreen (screen()); };
        // dragging on the picture turns the first scene's own settings: across the first, up the second (with Shift the third and fourth)
        dragNote.setJustificationType (juce::Justification::centred);
        dragNote.setColour (juce::Label::backgroundColourId, juce::Colours::black.withAlpha (0.65f));
        dragNote.setColour (juce::Label::textColourId, juce::Colours::white);
        dragNote.setFont (uiFont (13.0f));
        dragNote.setInterceptsMouseClicks (false, false);
        view.addChildComponent (dragNote);
        view.onPress = [this] (const juce::MouseEvent& e)
        {
            dragging = page != LivePage && page != PresetsPage && e.mods.isLeftButtonDown() && e.getNumberOfClicks() == 1;
            if (! dragging) return;
            dragPair = e.mods.isShiftDown() ? 2 : 0;
            const auto s = visact::read (director.getSong());
            dragFrom = { s.get (vpKnobA1 + dragPair), s.get (vpKnobA2 + dragPair) };
        };
        view.onDrag = [this] (const juce::MouseEvent& e)
        {
            if (! dragging || e.getDistanceFromDragStart() < 3) return;
            const float dx = (float) e.getDistanceFromDragStartX() / (float) juce::jmax (40, view.getWidth());
            const float dy = -(float) e.getDistanceFromDragStartY() / (float) juce::jmax (40, view.getHeight());
            auto& song = director.getSong();
            juce::String note;
            {
                const juce::ScopedLock sl (song.lock);
                song.visual.set (vpKnobA1 + dragPair, dragFrom.x + dx);
                song.visual.set (vpKnobA2 + dragPair, dragFrom.y + dy);
                const int scene = song.visual.choice (vpScene);
                note = juce::String (visSceneKnobName (scene, dragPair)) + " " + juce::String (song.visual.get (vpKnobA1 + dragPair), 2) + "      "
                     + visSceneKnobName (scene, dragPair + 1) + " " + juce::String (song.visual.get (vpKnobA2 + dragPair), 2);
            }
            dragNote.setText (note, juce::dontSendNotification);
            noteUntil = 0;
            const int w = juce::jmin (view.getWidth() - 16, 380);
            dragNote.setBounds ((view.getWidth() - w) / 2, view.getHeight() - 40, w, 26);
            dragNote.setVisible (true);
        };
        view.onMouseUp = [this] (const juce::MouseEvent&) { if (dragging) { dragNote.setVisible (false); noteUntil = 0; } dragging = false; };

        modes.setItems (juce::StringArray::fromTokens (TK_VIS_MODES, "|", ""));
        modes.onChange = [this] (int m) { setMode (m); };
        addAndMakeVisible (modes);
        tabs.setItems ({ "Rack", "Modulation", "Song", "Presets", "Live" });
        tabs.onChange = [this] (int p) { showPage (p); };
        addAndMakeVisible (tabs);

        fillPresets();
        presets.setTextWhenNothingSelected ("Choose a preset...");
        presets.setWantsKeyboardFocus (false);
        presets.onChange = [this]
        {
            const int id = presets.getSelectedId();
            if (id <= 0) return;
            const auto keep = visact::read (director.getSong());
            VisualSettings look;
            if (id <= kNumVisPresets) look = visPreset (id - 1, keep);
            else if (auto& u = VisUserPresets::get().all(); id - 1000 >= 0 && id - 1000 < (int) u.size()) look = u[(size_t) (id - 1000)].look;
            else return;
            visact::fadeTo (director, look, 1, 2.0);
            presetSettings = visact::read (director.getSong());
            rack.getControls().sync();
        };
        addAndMakeVisible (presets);
        randomBtn.setButtonText ("Random");
        randomBtn.setTooltip ("Make up a new look (press again until you like one)");
        randomBtn.onClick = [this] { auto& r = juce::Random::getSystemRandom(); visact::fadeTo (director, visRandom (r, visact::read (director.getSong())), 1, 1.0); presets.setSelectedId (0, juce::dontSendNotification); };
        mutateBtn.setButtonText ("Mutate");
        mutateBtn.setTooltip ("The same look, a little changed (the Presets page shows six at once)");
        mutateBtn.onClick = [this] { auto& r = juce::Random::getSystemRandom(); visact::fadeTo (director, visMutate (r, visact::read (director.getSong()), 0.3f), 1, 1.0); presets.setSelectedId (0, juce::dontSendNotification); };
        resetBtn.setButtonText ("Reset");
        resetBtn.setTooltip ("The scene as it was made, in the middle of the picture: every setting, layer, filter, macro and route back to normal, and nothing left of earlier movement. "
                             "Right-click: only centre the scene, or the start picture");
        resetBtn.onClick = [this] { reset(); };
        resetBtn.onMenu = [this]
        {
            juce::Component::SafePointer<VisualPanel> sp (this);
            juce::PopupMenu m;
            m.addItem (1, "Reset the scene");
            m.addItem (2, "Only centre the scene (and stop it turning and sliding)");
            m.addItem (3, "Back to the start picture (" + juce::String (visPresetName (0)) + ")");
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&resetBtn), [sp] (int r)
            {
                if (sp == nullptr || r <= 0) return;
                if (r == 1) sp->reset();
                else if (r == 2) { sp->director.centreScene(); sp->changedLook(); sp->say ("In the middle, upright and standing still", 1800); }
                else { sp->director.resetScene (0); visact::apply (sp->director.getSong(), visPreset (0, visact::read (sp->director.getSong()))); sp->changedLook(); }
            });
        };
        undoBtn.setButtonText ("Undo");
        undoBtn.setTooltip ("Back to the look from before the last Reset, preset, Random, Mutate or morph (up to 40 steps)");
        undoBtn.onClick = [this] { if (director.stepBack()) changedLook(); undoBtn.setEnabled (director.canStepBack()); };
        fullBtn.setButtonText ("Full screen");
        fullBtn.setTooltip ("Show only the picture, in a window of its own that covers the chosen screen (Esc leaves). Double-clicking the picture does the same");
        fullBtn.onClick = [this] { if (onFullScreen) onFullScreen (screen()); };
        exportBtn.setButtonText ("Export video...");
        exportBtn.setTooltip ("The song with its visuals as an MP4 file (YouTube, Shorts / Reels / TikTok, square, 4K)");
        exportBtn.onClick = [this] { if (onExport) onExport(); };
        learnBtn.setButtonText ("MIDI learn");
        learnBtn.setClickingTogglesState (true);
        learnBtn.setTooltip ("Click a pad, an effect, the crossfader or TAP, then move a knob or press a key on a MIDI controller. Click again to stop");
        learnBtn.onClick = [this] { midi.learning = learnBtn.getToggleState(); midi.target.clear(); midi.said.clear(); live.repaint(); };
        exitBtn.setButtonText ("Exit live");
        exitBtn.onClick = [this] { setMode (0); };
        for (juce::TextButton* b : { &randomBtn, &mutateBtn, &undoBtn, (juce::TextButton*) &resetBtn, &fullBtn, &exportBtn, &learnBtn, &exitBtn }) { b->setWantsKeyboardFocus (false); addAndMakeVisible (*b); }
        screens.setTooltip ("The screen the full screen goes to");
        screens.setWantsKeyboardFocus (false);
        addAndMakeVisible (screens);
        fillScreens();
        const int mode = visact::readRig (director.getSong()).mode;
        modes.setSelected (mode);
        showPage (mode == 2 ? LivePage : mode == 1 ? SongPage : RackPage);
        setSize (1360, 820);
        startTimerHz (15);
    }
    ~VisualPanel() override { director.live.previewOn = false; director.live.drawB = false; }

    std::function<void (int)> onFullScreen;   // the number of the screen
    std::function<void()> onExport;
    std::function<int()> liveScreen;           // the screen the full screen is on (1..), 0: none
    VisualView& getView() { return view; }
    VisualControls& getControls() { return rack.getControls(); }
    VisRackPage& getRack() { return rack; }
    VisSongPage& getSongPage() { return songPage; }
    int getPage() const { return page; }
    int screen() const { return juce::jmax (0, screens.getSelectedId() - 1); }

    void showPage (int p)
    {
        page = juce::jlimit (0, 4, p);
        tabs.setSelected (page);
        for (int i = 0; i < 5; ++i) pages()[(size_t) i]->setVisible (i == page);
        pages()[(size_t) page]->shownNow();
        resized();
        if (page == LivePage) live.grabKeyboardFocus();
    }
    void setMode (int m)
    {
        if (m == 2) visact::goLive (director);
        else visact::editRig (director.getSong(), [m] (VisualRig& r) { r.mode = m; });
        modes.setSelected (m);
        if (m == 2) showPage (LivePage);
        else if (m == 1 && page != SongPage) showPage (SongPage);
        else if (m == 0 && page == LivePage) showPage (RackPage);
        if (m != 2) { midi.learning = false; learnBtn.setToggleState (false, juce::dontSendNotification); }
        resized();
    }

    // "Reset": the scene that is on, as it was made and in the middle
    void reset()
    {
        director.resetScene();
        changedLook();
        const int m = mode(), curves = director.curvesOn();
        if (m == 1) say ("The look of the rack is reset. The parts of the song keep their own looks (Song page)", 4500);
        else if (curves > 0) say ("Reset. " + juce::String (curves) + (curves == 1 ? " curve" : " curves") + " of the Song page can still move the picture while the song plays", 4500);
        else say ("Reset: " + visui::choiceName (vpScene, visact::read (director.getSong()).choice (vpScene)), 1500);
    }
    // A line over the picture for a moment
    void say (const juce::String& text, int ms)
    {
        dragNote.setText (text, juce::dontSendNotification);
        const int w = juce::jmin (view.getWidth() - 16, juce::roundToInt (visui::textWidth (dragNote.getFont(), text)) + 30);
        dragNote.setBounds ((view.getWidth() - w) / 2, view.getHeight() - 40, w, 26);
        dragNote.setVisible (true);
        noteUntil = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
    }
    juce::TextButton& getResetButton() { return resetBtn; }

    // The screens of this computer. The first time the one the window is not on is chosen, when there is one.
    void fillScreens()
    {
        const auto& all = juce::Desktop::getInstance().getDisplays().displays;
        juce::StringArray names;
        for (int i = 0; i < all.size(); ++i)
        {
            const auto r = (all.getReference (i).totalArea.toDouble() * all.getReference (i).scale).toNearestInt();
            names.add (juce::String (i + 1) + (all.getReference (i).isMain ? " (main)" : "") + "   " + juce::String (r.getWidth()) + " x " + juce::String (r.getHeight()));
        }
        if (names == screenNames) return;
        const bool first = screenNames.isEmpty();
        const int keep = screens.getSelectedId();
        screenNames = names;
        screens.clear (juce::dontSendNotification);
        screens.addItemList (names, 1);
        int pick = keep > 0 && keep <= names.size() ? keep : 1;
        if (first) for (int i = 0; i < all.size(); ++i) if (! all.getReference (i).isMain) { pick = i + 1; break; }
        screens.setSelectedId (pick, juce::dontSendNotification);
    }

    void paint (juce::Graphics& g) override
    {
        const auto t = visui::th();
        g.fillAll (t.window);
        g.setColour (t.card);
        g.fillRect (0, 0, getWidth(), kTop);
        g.setColour (t.border);
        g.fillRect (0, kTop, getWidth(), 1);
        g.setColour (t.text);
        g.setFont (uiFont (17.0f, true));
        g.drawText (mode() == 2 ? "Visuals" + visDot() + "Live" : juce::String ("Visuals"), 16, 0, 140, kTop, juce::Justification::centredLeft);
        // where the song is, when the picture follows it; the badge of the live mode
        if (! status.isEmpty())
        {
            g.setColour (t.textDim);
            g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::plain));
            g.drawText (status, statusR, juce::Justification::centredRight, true);
        }
        if (badgeR.getWidth() > 0)
        {
            g.setColour (t.danger);
            sqFill (g, badgeR.toFloat(), 5.0f);
            g.setColour (juce::Colours::white);
            g.setFont (uiFont (11.5f, true).withExtraKerningFactor (0.06f));
            g.drawText (badge, badgeR, juce::Justification::centred);
        }
    }
    void resized() override
    {
        const bool liveMode = mode() == 2;
        auto top = juce::Rectangle<int> (0, 0, getWidth(), kTop).reduced (12, 9);
        top.removeFromLeft (liveMode ? 136 : 96);
        modes.setBounds (top.removeFromLeft (modes.wantedWidth()));
        fullBtn.setBounds (top.removeFromRight (110)); top.removeFromRight (8);
        screens.setBounds (top.removeFromRight (190)); top.removeFromRight (8);
        exportBtn.setBounds (top.removeFromRight (124)); top.removeFromRight (8);
        exitBtn.setVisible (liveMode); learnBtn.setVisible (liveMode);
        if (liveMode) { exitBtn.setBounds (top.removeFromRight (90)); top.removeFromRight (8); learnBtn.setBounds (top.removeFromRight (100)); top.removeFromRight (8); }
        badgeR = {};
        if (liveMode && liveScreen && liveScreen() > 0)
        {
            badge = "LIVE ON SCREEN " + juce::String (liveScreen());
            top.removeFromLeft (14);
            badgeR = top.removeFromLeft (juce::roundToInt (visui::textWidth (uiFont (11.5f, true).withExtraKerningFactor (0.06f), badge)) + 22).reduced (0, 3);
        }
        statusR = top.reduced (12, 0);

        auto bar = juce::Rectangle<int> (0, kTop + 1, getWidth(), kTabs).reduced (14, 8);
        tabs.setBounds (bar.removeFromLeft (tabs.wantedWidth()));
        const bool lookTools = page == RackPage || page == ModPage;
        for (juce::Component* c : { (juce::Component*) &presets, (juce::Component*) &randomBtn, (juce::Component*) &mutateBtn, (juce::Component*) &undoBtn, (juce::Component*) &resetBtn }) c->setVisible (lookTools);
        undoBtn.setBounds (bar.removeFromRight (60)); bar.removeFromRight (6);
        resetBtn.setBounds (bar.removeFromRight (66)); bar.removeFromRight (6);
        mutateBtn.setBounds (bar.removeFromRight (78)); bar.removeFromRight (6);
        randomBtn.setBounds (bar.removeFromRight (82)); bar.removeFromRight (10);
        presets.setBounds (bar.removeFromRight (juce::jmin (240, juce::jmax (120, bar.getWidth() - 20))));

        const auto area = getLocalBounds().withTrimmedTop (kTop + 1 + kTabs);
        for (auto* p : pages()) p->setBounds (area);
        placeView();
    }
    bool keyPressed (const juce::KeyPress& k) override { return page == LivePage && live.pageKey (k); }

private:
    static constexpr int kTop = 52, kTabs = 46;
    void changedLook() { rack.getControls().sync(); presets.setSelectedId (0, juce::dontSendNotification); undoBtn.setEnabled (director.canStepBack()); }
    std::array<VisPage*, 5> pages() { return { &rack, &mod, &songPage, &browser, &live }; }
    int mode() const { return visact::readRig (director.getSong()).mode; }
    void placeView()
    {
        auto* p = pages()[(size_t) page];
        auto a = p->previewArea().translated (p->getX(), p->getY());
        // (whole multiples of 4: on a screen scaled to 125 % or 175 % a part pixel at the edge of the picture would stay unpainted, a thin white line)
        const int x = (a.getX() + 3) / 4 * 4, y = (a.getY() + 3) / 4 * 4;
        view.setBounds (x, y, juce::jmax (8, (a.getRight() - x) / 4 * 4), juce::jmax (8, (a.getBottom() - y) / 4 * 4));
        view.setShow (p->previewShow());
        if (auto* lp = dynamic_cast<VisLivePage*> (p)) { juce::ignoreUnused (lp); }
        // the tiles are given in the coordinates of the view: the page's tile rectangles, moved by where the view really is
        if (page == LivePage)
        {
            const auto off = juce::Point<int> (x - a.getX(), y - a.getY());
            live.placeTiles (view);
            juce::ignoreUnused (off);
        }
        view.toFront (false);
    }
    void fillPresets()
    {
        presets.clear (juce::dontSendNotification);
        for (int i = 0; i < kNumVisPresets; ++i) presets.addItem (visPresetName (i), i + 1);
        const auto& user = VisUserPresets::get().all();
        if (! user.empty())
        {
            presets.addSectionHeading ("My presets");
            for (int i = 0; i < (int) user.size(); ++i) presets.addItem (user[(size_t) i].name, 1000 + i);
        }
        userCount = (int) user.size();
    }
    void timerCallback() override
    {
        if (! isShowing()) return;
        pages()[(size_t) page]->tick();
        if (noteUntil != 0 && juce::Time::getMillisecondCounter() > noteUntil) { noteUntil = 0; dragNote.setVisible (false); }
        undoBtn.setEnabled (director.canStepBack());
        VisThumbs::get().pump (view);
        fillScreens();
        if ((int) VisUserPresets::get().all().size() != userCount) fillPresets();
        if (presets.getSelectedId() > 0 && visact::read (director.getSong()) != presetSettings) presets.setSelectedId (0, juce::dontSendNotification);
        const int m = mode();
        if (m != modes.getSelected()) { modes.setSelected (m); resized(); }
        // the status line
        juce::String s;
        const auto& map = director.getMap();
        if (director.getEngine().isPlaying())
        {
            Engine::PlayPos pp;
            if (director.getEngine().readPlayPos (pp))
            {
                const int b = director.getBrain().block();
                s = "order " + juce::String (pp.order).paddedLeft ('0', 2) + visDot() + "row " + juce::String (pp.row).paddedLeft ('0', 2);
                if (b >= 0 && b < (int) map.blocks.size()) s << visDot() << map.blocks[(size_t) b].name;
                juce::String v;
                if (director.getBrain().commandLook (v)) s << visDot() + "V: " << v;
            }
        }
        const bool badgeNow = m == 2 && liveScreen && liveScreen() > 0;
        if (s != status || badgeNow != (badgeR.getWidth() > 0)) { status = s; resized(); repaint (0, 0, getWidth(), kTop); }
    }

    VisualDirector& director;
    VisMidiMap& midi;
    VisualView view;
    VisRackPage rack;
    VisModPage mod;
    VisSongPage songPage;
    VisBrowserPage browser;
    VisLivePage live;
    VisChips modes, tabs;
    juce::ComboBox presets, screens;
    struct MenuButton : juce::TextButton   // (a right-click opens its menu)
    {
        std::function<void()> onMenu;
        void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu()) { if (onMenu) onMenu(); return; } juce::TextButton::mouseDown (e); }
        void mouseUp (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) juce::TextButton::mouseUp (e); }
    };
    MenuButton resetBtn;
    juce::TextButton undoBtn, randomBtn, mutateBtn, fullBtn, exportBtn, learnBtn, exitBtn;
    juce::StringArray screenNames;
    VisualSettings presetSettings;
    juce::String status, badge;
    juce::Rectangle<int> statusR, badgeR;
    int page = 0, userCount = 0;
    juce::Label dragNote;
    juce::Point<float> dragFrom;
    int dragPair = 0;
    bool dragging = false;
    juce::uint32 noteUntil = 0;
};

//==============================================================================
class VisualWindow : public juce::DocumentWindow
{
public:
    VisualWindow (VisualDirector& d, VisMidiMap& m, std::function<bool (const juce::KeyPress&)> onKey)
        : juce::DocumentWindow ("Visual synth (master output)", Config::get().theme().window,
                                juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton | juce::DocumentWindow::maximiseButton),
          keyFn (std::move (onKey))
    {
        auto* p = new VisualPanel (d, m);
        panel = p;
        setUsingNativeTitleBar (true);
        setContentOwned (p, true);
        setResizable (true, false);
        setResizeLimits (1100, 640, 16384, 16384);
        addKeyListener (&floatwin::keys());
        const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
        const auto area = display != nullptr ? display->userArea : juce::Rectangle<int> (0, 0, 1280, 800);
        centreWithSize (juce::jmin (1500, area.getWidth() - 40), juce::jmin (900, area.getHeight() - 40));
    }
    VisualPanel& getPanel() { return *panel; }
    std::function<void()> onClosed;
    void closeButtonPressed() override { if (isFullScreen()) setFullScreen (false); setVisible (false); if (onClosed) onClosed(); }
    bool keyPressed (const juce::KeyPress& k) override { return (panel != nullptr && panel->keyPressed (k)) || (keyFn != nullptr && keyFn (k)); }

private:
    std::function<bool (const juce::KeyPress&)> keyFn;
    VisualPanel* panel = nullptr;
};

//==============================================================================
// What the main window holds: the shared director, the windows, and the MIDI controller of the live mode
class VisualSynth
{
public:
    VisualSynth (Song& s, Engine& e, std::function<bool (const juce::KeyPress&)> onKey, std::function<void()> onTogglePlay)
        : director (s, e), keyFn (std::move (onKey)), playFn (std::move (onTogglePlay)) {}
    ~VisualSynth() { VisCamera::get().stop(); }

    void showWindow (bool front = true)   // (front false: shown without taking the focus, the pictures for the manual)
    {
        if (window == nullptr)
        {
            window = std::make_unique<VisualWindow> (director, midi, keyFn);
            window->getPanel().onFullScreen = [this] (int screen) { showFullScreen (screen); };
            window->getPanel().onExport = [this] { showExport(); };
            window->onClosed = [this] { stopCameraIfUnseen(); };
            window->getPanel().liveScreen = [this] { return stage != nullptr ? stage->screen + 1 : 0; };
        }
        window->setVisible (true);
        if (window->isMinimised()) window->setMinimised (false);
        if (front) window->toFront (true);
        window->getPanel().getControls().sync (true);
    }
    void showFullScreen (int screen)
    {
        const auto& all = juce::Desktop::getInstance().getDisplays().displays;
        if (all.isEmpty()) return;
        stage = std::make_unique<VisualStage> (director);
        stage->onClose = [this] { closeFullScreen(); };
        stage->onTogglePlay = playFn;
        stage->screen = juce::jlimit (0, all.size() - 1, screen);
        stage->showOn (all.getReference (stage->screen).totalArea);
        if (window != nullptr) window->getPanel().resized();
    }
    void closeFullScreen() { stage.reset(); stopCameraIfUnseen(); if (window != nullptr && window->isVisible()) { window->getPanel().resized(); window->toFront (true); } }
    void showExport (bool front = true)
    {
        if (exporter == nullptr)
        {
            exporter = std::make_unique<VisualExportWindow> (director, renderAudio);
            exporter->playMonitor = playMonitor;
            exporter->cameraDone = [this] { stopCameraIfUnseen(); };
        }
        exporter->setVisible (true);
        if (front) exporter->toFront (true);
    }

    // A message from a MIDI controller (message thread): learned in the live mode, or what it was taught
    void handleMidi (const juce::MidiMessage& m)
    {
        const auto key = VisMidiMap::keyOf (m);
        if (key.isEmpty()) return;
        const bool on = m.isController() ? m.getControllerValue() >= 64 : m.isNoteOn();
        if (midi.learning)
        {
            if (midi.target.isNotEmpty() && (m.isController() || m.isNoteOn()))
            {
                midi.set (key, midi.target);
                midi.said = VisMidiMap::targetName (midi.target) + " learned";
                midi.target.clear();
            }
            return;
        }
        const auto map = midi.load();
        const auto it = map.find (key);
        if (it == map.end()) return;
        const auto& t = it->second;
        const int i = t.fromFirstOccurrenceOf (":", false, false).getIntValue();
        const float v = m.isController() ? m.getControllerValue() / 127.0f : (m.isNoteOn() ? 1.0f : 0.0f);
        auto& song = director.getSong();
        if (t == "fader") visact::editRig (song, [v] (VisualRig& r) { r.live.fader = v; });
        else if (t.startsWith ("macro:") && m.isController()) visact::editRig (song, [i, v] (VisualRig& r) { if (i >= 0 && i < kVisMacros) r.macros[(size_t) i].value = v; });
        else if (t.startsWith ("hold:") && i >= 0 && i < kVisHolds)
        {
            auto bits = director.getHolds (2);
            bits = on ? (bits | (1u << i)) : (bits & ~(1u << i));
            director.setHolds (2, bits);
        }
        else if (! on) return;
        else if (t == "tap") director.tap();
        else if (t == "fade") director.fade();
        else if (t.startsWith ("pad:")) director.loadPad (i);
    }

    VisualWindow* getWindow() { return window.get(); }
    VisualStage* getStage() { return stage.get(); }
    VisualDirector& getDirector() { return director; }
    VisMidiMap& getMidi() { return midi; }
    VisualExportWindow* getExport() { return exporter.get(); }
    VisRenderAudioFn renderAudio;             // (set by the main window: the song rendered offline for a video)
    VisMonitorFn playMonitor;                 // (set by the main window: that sound played aloud, for a take with the camera)

private:
    // The camera is off when no visual window shows it and no take is running
    void stopCameraIfUnseen()
    {
        if (stage == nullptr && (window == nullptr || ! window->isVisible()) && (exporter == nullptr || ! exporter->isRunning())) VisCamera::get().stop();
    }
    VisualDirector director;                  // (first: the windows draw from it until they are gone)
    VisMidiMap midi;
    std::function<bool (const juce::KeyPress&)> keyFn;
    std::function<void()> playFn;
    std::unique_ptr<VisualWindow> window;
    std::unique_ptr<VisualStage> stage;
    std::unique_ptr<VisualExportWindow> exporter;
};
} // namespace tk
