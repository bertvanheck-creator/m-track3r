#include <map>
#include "MainComponent.h"
#include "Multisample.h"
#include "AudioProbe.h"
#include "FeatureTest.h"
#include "SpectralTest.h"
#include "ToolsTest.h"
#include "ToolsStress.h"
#include "AnalogTest.h"
#include "HqTest.h"
#include "WorkTest.h"
#include "DeckTest.h"
#include "KeyPressTest.h"
#include "VoiceTest.h"
#include "ModuleTest.h"
#include "DrumTest.h"
#include "ClapTest.h"
#include "FilterTest.h"
#include "SessionTest.h"
#include "Bench.h"
#include "Mp3Writer.h"
#include "AboutPanel.h"

namespace tk
{
void packNeuroSamples (const juce::File& dir, int quality);   // (Song.cpp, NeuroDemo.inc)
juce::String testLinuxExport (const juce::File& folder, const juce::String& ffmpeg, const juce::String& lame);   // (VideoEncoder.cpp)
// dev: an example sound for the pictures of the MOD page (0.3.125): envelope 1 opens the filter, envelope 2 sweeps the table, LFO 3 (a drawn curve) moves the pan,
// LFO 1 gives a vibrato that a macro fades in, velocity, key, a macro, the follower and a random value per note each move something
static void fillModExample (Instrument& in)
{
    using namespace modsys;
    in.engine = 1; in.wave = Instrument::Saw; in.filtType = Instrument::LowPass; in.cutoff = 900.0f; in.name = "Mod example";
    in.meA[0] = 0.01f; in.meD[0] = 0.9f; in.meS[0] = 0.2f; in.meR[0] = 0.5f;
    in.meA[1] = 0.45f; in.meD[1] = 1.4f; in.meS[1] = 0.7f; in.meR[1] = 1.1f;
    in.meA[2] = 0.002f; in.meD[2] = 0.25f; in.meS[2] = 0.0f; in.meR[2] = 0.2f;
    in.mlShape[0] = ShDrawn; in.mlSync[0] = 4; in.mlRate[0] = 1.3f;
    for (int i = 0; i < kCurve; ++i) in.mlCurve[0][(size_t) i] = (i % 8 < 4 ? 0.8f - 0.4f * (float) (i % 4) : -0.8f + 0.4f * (float) (i % 4)) * (i > 24 ? 0.5f : 1.0f);
    in.mlShape[1] = ShSmooth; in.mlSync[1] = 3; in.mlRate[1] = 4.0f; in.mlFade[1] = 0.6f;
    in.mlShape[2] = ShSawDown; in.mlMode[2] = 1; in.mlSync[2] = 6; in.mlRate[2] = 0.5f;
    in.macro[0] = 0.5f; in.macro[1] = 0.35f; in.macro[2] = 0.8f;
    auto row = [&in] (int k, int src, int dst, float amt, int via = 0) { in.mmSrc[k] = src; in.mmDst[k] = dst; in.mmAmt[k] = amt; in.mmVia[k] = via; };
    row (0, SrcEnv1, DstCut1, 0.6f);        row (1, SrcEnv2, DstWtPos, 0.5f);       row (2, SrcLfo3, DstPan, 0.4f);        row (3, SrcLfo1, DstPitch, 0.08f, SrcMacro1);
    row (4, SrcVel, DstLevel, 0.3f);        row (5, SrcKey, DstCut1, -0.2f);        row (6, SrcMacro2, DstWtWarp, 0.7f);   row (7, SrcFollow, DstDrive, 0.3f);
    row (8, SrcLfo4, DstReso1, -0.35f);     row (9, SrcRand, DstPitch, 0.02f);      row (10, SrcEnv3, DstFm, 0.45f);       row (11, SrcLfo2, DstCut2, 0.25f, SrcMacro3);
}

// dev: an example chain for the picture of the FX page (0.3.126): a distortion, a chorus, a ping-pong delay and a reverb
static void fillFxExample (Instrument& in)
{
    auto slot = [&in] (int s, int type, std::initializer_list<float> vals)
    {
        in.fxType[s] = type; in.fxBypass[s] = 0;
        const auto& d = effectDef (type);
        for (int k = 0; k < kMaxFxParams; ++k) in.fxP[s][k] = k < d.numParams ? d.params[k].def : 0.0f;
        int k = 0; for (float v : vals) if (k < d.numParams) in.fxP[s][k++] = v;
    };
    slot (0, 5, { 0.6f, 5000.0f });                  // Distort: drive 0.6, tone 5 kHz
    slot (1, 4, { 0.45f, 4.0f, 14.0f, 0.2f, 0.4f });   // Chorus
    slot (2, 2, { 0.75f, 0.45f, 0.3f, 1.0f });       // Delay, ping-pong
    slot (3, 3, { 0.7f, 0.5f, 0.3f, 1.0f });         // Reverb
    in.name = "FX example";
}
// dev: an example for the picture of the PLAY page (0.3.126): legato with a glide, a limit on the voices, a bend range of two semitones
static void fillPlayExample (Instrument& in)
{
    in.playMode = 2; in.glideMode = 1; in.glide = 0.12f; in.playVoices = 4; in.bendRange = 2; in.ampVel = 0.8f; in.envKey = 0.3f; in.detuneRand = 6.0f; in.drift = 0.25f;
    in.name = "Play example";
}

static void noFocusRecursive (juce::Component& c, juce::Component* except)
{
    for (auto* k : c.getChildren())
    {
        if (k == except) continue;
        if (dynamic_cast<juce::Button*> (k) || dynamic_cast<juce::ComboBox*> (k) || dynamic_cast<juce::ListBox*> (k)
            || dynamic_cast<juce::MenuBarComponent*> (k))
            k->setWantsKeyboardFocus (false);
        noFocusRecursive (*k, except);
    }
}

MainComponent::MainComponent()
{
    auto& cfg = Config::get();
    cfg.load();
    instW = splitStartW = cfg.instPanelW;
    laf.apply (cfg.theme());
    juce::LookAndFeel::setDefaultLookAndFeel (&laf);

    grid.octave = cfg.octave; grid.editStep = cfg.editStep; grid.follow = cfg.follow; // last used toolbar settings
    song.initEmpty(); // start with a blank song, or the startup template chosen under File (demos are under File; dev flag --demo / --demo-funk loads one)
    song.hqSound = true;   // (0.3.264: a new song has the new sound; a template says for itself)
    engine.setLive (true);
    applyStartupTemplate();

    menuBar.setModel (this);
    addAndMakeVisible (menuBar);
    addAndMakeVisible (grid);
    addChildComponent (mixer);
    sampleView.onContext = [this] { updateInstrumentWindow(); };   // (the sample / synth editor lives in a floating window, opened by showInstrumentWindow)
    addChildComponent (autoView);
    addChildComponent (laneView);
    addChildComponent (sessionView);
    addAndMakeVisible (orderList);
    addAndMakeVisible (trackMap);
    addAndMakeVisible (info);
    addAndMakeVisible (instList);

    for (juce::Component* b : std::initializer_list<juce::Component*> { &newBtn, &openBtn, &saveBtn, &playBtn, &playPatBtn, &playCurBtn, &stopBtn, &editBtn, &configBtn, &notesBtn,
                     &viewPattern, &viewMixer, &viewAuto, &viewLanes, &viewSession })
        addAndMakeVisible (b);
    for (auto* l : { &octaveLbl, &stepLbl, &statusLbl, &posLbl })
        addAndMakeVisible (l);
    addAndMakeVisible (cpuMeter);
    cpuMeter.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (kjToggle);
    addAndMakeVisible (followToggle);
    addAndMakeVisible (smoothToggle);
    addAndMakeVisible (conToggle);
    for (auto* t : { &kjToggle, &followToggle, &smoothToggle, &conToggle, &loopToggle, &metroToggle }) t->getProperties().set ("labelAbove", true);   // name above the switch, all the same width
    addAndMakeVisible (loopToggle);
    addAndMakeVisible (metroToggle);

    newBtn.onClick = [this] { newSong(); };
    openBtn.onClick = [this] { openSong(); };
    saveBtn.onClick = [this] { saveSong (false); };
    playBtn.onClick = [this] { playSong(); };
    playPatBtn.onClick = [this] { playPattern(); };
    playCurBtn.onClick = [this] { playCursor(); };
    stopBtn.onClick = [this] { stopPlay(); };
    editBtn.setClickingTogglesState (true);
    editBtn.onClick = [this] { grid.setEditMode (editBtn.getToggleState()); };
    configBtn.onClick = [this] { showConfig(); };
    notesBtn.onClick = [this] { showNotes(); };
    notesBtn.setWantsKeyboardFocus (false);
    notesBtn.setTooltip ("Song notes: a notepad that is saved in the song file");
    refreshTooltips();

    auto spin = [this] (juce::Slider& s, juce::Label& l, const char* name, int lo, int hi, int init)
    {
        s.setSliderStyle (juce::Slider::IncDecButtons);
        s.setRange (lo, hi, 1);
        s.setValue (init, juce::dontSendNotification);
        s.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 30, 22);
        s.setIncDecButtonsMode (juce::Slider::incDecButtonsNotDraggable);
        l.setText (name, juce::dontSendNotification);
        addAndMakeVisible (s);
        addAndMakeVisible (l);
    };
    spin (octaveSpin, octaveLbl, "Octave:", 0, 8, grid.octave);
    spin (stepSpin, stepLbl, "Add:", 0, 64, grid.editStep);
    grid.scrollStep = cfg.scrollStep;
    spin (scrollSpin, scrollLbl, "Scroll:", 1, 64, cfg.scrollStep);
    scrollSpin.setTooltip ("How many rows the pattern moves per mouse-wheel notch");
    scrollSpin.onValueChange = [this] { grid.scrollStep = (int) scrollSpin.getValue(); Config::get().scrollStep = grid.scrollStep; Config::get().save(); };
    octaveSpin.onValueChange = [this] { grid.octave = (int) octaveSpin.getValue(); sampleView.baseOctave = grid.octave; Config::get().octave = grid.octave; Config::get().save(); refreshView(); };
    stepSpin.onValueChange = [this] { grid.editStep = (int) stepSpin.getValue(); Config::get().editStep = grid.editStep; Config::get().save(); refreshView(); };
    coop.getCursor = [this]
    {
        const int slot = juce::jlimit (0, juce::jmax (0, (int) song.order.size() - 1), grid.orderIndex);
        return CoopSession::Cursor { song.order.empty() ? 0 : song.order[(size_t) slot], grid.cursorRow, grid.cursorTrack };
    };
    coop.onBeforeJoinLoad = [this] { engine.stop(); };
    coop.onRemoteChange = [this] (bool whole)
    {
        if (whole) { currentFile = juce::File(); refreshAll(); restorePlugins(); }
        else
        {
            refreshStructure();
            instList.refresh (juce::jlimit (0, juce::jmax (0, (int) song.instruments.size() - 1), grid.currentInst));
            if (orderList.isVisible()) orderList.refresh();
            resolveRemotePlugins();
        }
        updateTitle();
    };
    coop.onStatus = [this] { updateTitle(); updateFrozenFlags(); hadPluginEditors = true; };
    // the owner's plug-in sound goes out with the next sync: copy the live state into the song while a plug-in window is open (and once after)
    coop.onBeforeCollect = [this]
    {
        if (plugins.hasOpenEditors()) hadPluginEditors = true;
        const auto now = juce::Time::getMillisecondCounter();
        if (hadPluginEditors && now - lastPluginCapture > 1500)
        {
            capturePluginState();
            lastPluginCapture = now;
            if (! plugins.hasOpenEditors()) hadPluginEditors = false;
        }
    };
    coop.onHostLeft = [this] (const juce::String& msg)
    {
        updateTitle();
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Co-op session ended", msg);
    };
    mainVolLbl.setText ("Volume", juce::dontSendNotification);
    mainVol.setSliderStyle (juce::Slider::LinearHorizontal);
    mainVol.setRange (0.0, 1.5, 0.001);
    mainVol.setSkewFactorFromMidPoint (0.6);
    mainVol.setTextBoxStyle (juce::Slider::TextBoxRight, false, 44, 22);
    mainVol.setDoubleClickReturnValue (true, 0.8);
    mainVol.setWantsKeyboardFocus (false);
    mainVol.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + "%"; };
    mainVol.valueFromTextFunction = [] (const juce::String& t) { return t.getDoubleValue() / 100.0; };
    mainVol.setTooltip ("Main volume (double-click: 80 %)");
    mainVol.setValue (song.masterVol, juce::dontSendNotification);
    mainVol.onValueChange = [this] { { const juce::ScopedLock sl (song.lock); song.masterVol = (float) mainVol.getValue(); } };
    addAndMakeVisible (mainVol); addAndMakeVisible (mainVolLbl);
    kjToggle.setToggleState (cfg.keyjazz, juce::dontSendNotification);
    kjToggle.setTooltip ("Keyjazz: play notes from the keyboard while not editing");
    kjToggle.onClick = [this] { Config::get().keyjazz = kjToggle.getToggleState(); Config::get().save(); };
    followToggle.setToggleState (grid.follow, juce::dontSendNotification);
    followToggle.onClick = [this] { grid.follow = followToggle.getToggleState(); Config::get().follow = grid.follow; Config::get().save(); };
    engine.endOnWrap = ! cfg.loopSong;
    loopToggle.setToggleState (cfg.loopSong, juce::dontSendNotification);
    loopToggle.setTooltip ("Loop song: on = Play starts again at the first pattern after the last one. Off = playback stops at the end of the song.");
    metroToggle.setToggleState (cfg.metronome, juce::dontSendNotification);
    metroToggle.setTooltip ("Metronome: a click on every beat while the song plays (higher on the first beat of a bar). It only goes to the speakers - it is never part of an export, bounce or freeze. Volume: Configuration > Audio.");
    metroToggle.onClick = [this] { Config::get().metronome = metroToggle.getToggleState(); live.on = Config::get().metronome; Config::get().save(); };
    live.on = cfg.metronome; live.volume = cfg.metroVol;
    loopToggle.onClick = [this] { Config::get().loopSong = loopToggle.getToggleState(); engine.endOnWrap = ! Config::get().loopSong; Config::get().save(); };
    grid.smooth = cfg.smoothScroll;
    smoothToggle.setToggleState (cfg.smoothScroll, juce::dontSendNotification);
    smoothToggle.setTooltip ("On = the pattern scrolls smoothly under a fixed bar. Off = the play row jumps from row to row and the active row stays in the middle (MadTracker style).");
    smoothToggle.onClick = [this] { grid.smooth = smoothToggle.getToggleState(); Config::get().smoothScroll = grid.smooth;
        Config::get().centerRow = ! grid.smooth; // smooth on = the pattern glides under a fixed bar; off = MadTracker style: the active row stays in the middle
        Config::get().save(); grid.repaint(); };
    grid.conScroll = cfg.conScroll; grid.softStep = cfg.softStep;
    conToggle.setToggleState (cfg.conScroll, juce::dontSendNotification);
    conToggle.setTooltip ("Continuous scroll. On = while playing, the previous and next pattern flow in above and below the one that plays. Off = only the pattern that plays is shown.");
    conToggle.onClick = [this] { grid.conScroll = conToggle.getToggleState(); Config::get().conScroll = grid.conScroll; Config::get().save(); grid.repaint(); };

    for (auto* b : { &viewPattern, &viewMixer, &viewAuto, &viewLanes, &viewSession })
    {
        b->getProperties().set ("tab", true);
        b->setClickingTogglesState (true);
        b->setRadioGroupId (77);
    }
    viewPattern.setToggleState (true, juce::dontSendNotification);
    viewPattern.onClick = [this] { showView (View::Pattern); };
    viewMixer.onClick = [this] { showView (View::Mixer); };
    viewAuto.onClick = [this] { showView (View::Auto); };
    viewLanes.onClick = [this] { showView (View::Lanes); };
    viewLanes.setTooltip ("Lane view: the whole song from left to right, one lane per track");
    // a click on a block in the lane view moves the pattern editor there; a double-click also opens the piano roll of that track,
    // which always shows the slot the pattern editor is on (the menu can open the pattern editor instead)
    laneView.onJump = [this] (int order, int row, int track, int open)
    {
        // (0.3.266) picking something never moves the music: while the song plays and the pattern editor follows it, the click only selects
        const bool valid = order >= 0 && order < (int) song.order.size(), playing = engine.isPlaying();
        const int wanted = valid ? song.order[(size_t) order] : -1;
        if (open == 1 && playing && grid.follow) followToggle.triggerClick();   // the editor is to stay on that slot
        const bool ties = playing && grid.follow && open != 1;
        if (! ties)
        {
            const bool other = valid && order != grid.orderIndex;
            if (other) grid.orderIndex = order;
            if (auto* p = grid.pat()) grid.cursorRow = juce::jlimit (0, p->numRows - 1, row);
            if (other) refreshStructure();
        }
        grid.cursorTrack = juce::jlimit (0, song.numTracks - 1, track);
        refreshView();
        if (open == 1) showView (View::Pattern);
        else if (open == 2) openPianoRoll (track, ties ? wanted : -1);
    };
    laneView.onPlayFrom = [this] (int order) { if (order >= 0 && order < (int) song.order.size()) orderList.onSelect (order); };
    laneView.onEditInstrument = [this] (int i) { openInstrumentEditor (i); };
    laneView.onEditClip = [this] { editClipSound(); };
    laneView.onPickSound = [this] (std::function<void (const juce::File&)> done) { chooseSample ("Put a sound on the track", done); };
    laneView.onMixChanged = [this] { mixer.refresh(); trackMap.repaint(); grid.repaint(); };
    laneView.onPickAutomation = [this] (int t) { showAutomationMenu (t); };   // which setting a lane shows (shared with the pattern editor)
    laneView.onParamLabel = [this] (int lt, int p) { ParamDef pd {}; juce::String l; return describeAny (song, engine, lt, p, pd, l) ? l : juce::String ("(not available)"); };
    laneView.onAutoChanged = [this] { autoView.patternChanged(); grid.repaint(); };
    laneView.onEdited = [this] { refreshStructure(); if (orderList.isVisible()) orderList.refresh(); trackMap.repaint(); };   // blocks or slots were moved, copied or removed
    viewSession.onClick = [this] { showView (View::Session); };
    // 0.3.220: a view in its own window (the undock button, a right-click on its tab, the Window menu)
    addAndMakeVisible (foldBtn);
    foldBtn.setTooltip ("Fold the order, song and instruments panels away, or bring them back");
    foldBtn.onClick = [this] { foldTop (! Config::get().topHidden); };
    grid.setTitle ("Pattern editor"); mixer.setTitle ("Mixer"); autoView.setTitle ("Automation"); laneView.setTitle ("Lane view"); sessionView.setTitle ("Session view");   // (for screen readers)
    orderList.setTitle ("Order list"); instList.setTitle ("Instruments"); info.setTitle ("Song settings"); trackMap.setTitle ("Track overview");
    playBtn.setTitle ("Play the song"); playPatBtn.setTitle ("Loop the pattern"); playCurBtn.setTitle ("Play from the cursor"); stopBtn.setTitle ("Stop"); editBtn.setTitle ("Edit mode");
    addChildComponent (undockBtn);
    undockBtn.setTooltip ("Open this view in a window of its own (\"Dock in main window\" at the top of that window puts it back)");
    undockBtn.onClick = [this] { undockView (view); };
    tabRightClick.fn = [this] (juce::Component* c) { showTabMenu (c); };
    for (auto* b : { &viewMixer, &viewAuto, &viewLanes, &viewSession }) b->addMouseListener (&tabRightClick, false);
    // 0.3.221: the command palette, drawn over the window
    addChildComponent (palette);
    palette.gather = [this] { return paletteItems(); };
    palette.onClosed = [this] { Config::get().save(); if (view == View::Pattern) grid.grabKeyboardFocus(); };
    viewSession.setTooltip ("Session view: a grid of clips (one column per track, one row per scene) that you launch live, as in Ableton Live");
    sessionView.onMixChanged = [this] { mixer.refresh(); trackMap.repaint(); grid.repaint(); };
    sessionView.onEdited = [this] { refreshStructure(); if (orderList.isVisible()) orderList.refresh(); trackMap.repaint(); laneView.repaint(); };
    sessionView.onOpenClip = [this] (int pat, int track) { openPianoRoll (track, pat); };   // a double-click: the piano roll of that very clip
    sessionView.onOpenPattern = [this] (int pat, int track)   // the pattern editor shows the patterns of the order list
    {
        int slot = -1;
        for (size_t i = 0; i < song.order.size(); ++i) if (song.order[i] == pat) { slot = (int) i; break; }
        if (slot < 0)
        {
            { const juce::ScopedLock sl (song.lock); song.order.push_back (pat); }
            slot = (int) song.order.size() - 1;
            refreshStructure(); if (orderList.isVisible()) orderList.refresh(); trackMap.repaint();
            statusLbl.setText ("This clip's pattern was not in the song: it is now slot " + juce::String (slot) + ", at the end (remove the slot in the lane view if you do not want it to play)", juce::dontSendNotification);
        }
        if (slot != grid.orderIndex) orderList.onSelect (slot);
        grid.cursorRow = 0; grid.cursorTrack = juce::jlimit (0, song.numTracks - 1, track);
        refreshView();
        showView (View::Pattern);
    };
    mixer.onAutomate = [this] (int t, int p) { showView (View::Auto); autoView.showParam (t, p); };
    statusLbl.setJustificationType (juce::Justification::centredRight);
    statusLbl.setColour (juce::Label::textColourId, cfg.theme().textDim);
    statusLbl.setFont (uiFont (12.5f));
    posLbl.setJustificationType (juce::Justification::centred);
    posLbl.setFont (monoFont (15.0f, true));
    posLbl.setColour (juce::Label::textColourId, cfg.theme().accent2);

    grid.onTogglePlay = [this] { togglePlay(); };
    grid.onPlaySong = [this] { playSong(); };
    grid.onPlayPattern = [this] { playPattern(); };
    grid.onPlayCursor = [this] { playCursor(); };
    grid.onStop = [this] { stopPlay(); };
    grid.onCommand = [this] (const juce::String& id) { return runCommand (id); };
    grid.onViewChanged = [this] { refreshView(); };
    grid.onNotice = [this] (const juce::String& t) { statusLbl.setText (t, juce::dontSendNotification); };
    grid.onOrderJump = [this] (int i)
    {
        const int n = (int) song.order.size();
        if (n > 0) orderList.onSelect (juce::jlimit (0, n - 1, i));
    };
    grid.onPatternStep = [this] (int d) { orderCommand (d > 0 ? OrderList::PatNext : OrderList::PatPrev); };
    grid.onInstrumentChanged = [this] (int i) { selectInstrument (i); };
    grid.onStructureChanged = [this] { refreshStructure(); };
    orderList.onRenamed = [this] { refreshStructure(); };
    grid.onZoom = [this] (int dir)
    {
        auto& c = Config::get();
        const float f = dir > 0 ? 1.1f : 1.0f / 1.1f;
        c.rowScale = juce::jlimit (0.7f, 2.5f, c.rowScale * f);
        c.patFont = juce::jlimit (0.7f, 2.5f, c.patFont * f);
        c.save();
        grid.setMetrics (c.rowScale, c.patFont);
        resized(); grid.repaint();
    };
    orderList.onSelect = [this] (int i)
    {
        grid.orderIndex = i;
        grid.cursorRow = 0;
        if (engine.isPlaying()) engine.play (i, 0);
        refreshStructure();
    };
    orderList.onCommand = [this] (OrderList::Cmd c) { orderCommand (c); };
    info.onStructure = [this] { refreshStructure(); };
    info.onTitle = [this] { updateTitle(); };
    instList.onSelect = [this] (int i) { selectInstrument (i); };
    instList.onNew = [this] { menuItemSelected (InstNewSynth, 0); };
    instList.onLoad = [this] { loadSampleDialog(); };
    instList.onRemove = [this] (int i) { removeInstrument (i); };
    instList.onClicked = [this] { if (view != View::Pattern) return false; grid.grabKeyboardFocus(); return true; };
    instList.onOtherKey = [this] (const juce::KeyPress& k) { return playNoteKey (k, true); };   // the computer keyboard plays the selected instrument while the list has the focus
    instList.onRecord = [this] { recordInto (-1, true); };
    sampleView.onRecord = [this] (int i) { recordInto (i, false); };
    sampleView.onAutomate = [this] (int, int param, float norm) { showView (View::Auto); autoView.refresh(); autoView.showParam (kInstrumentTrack, param, norm); };
    sampleView.onStatus = [this] (const juce::String& t) { statusLbl.setText (t, juce::dontSendNotification); };
    sampleView.onSetSongBpm = [this] (float b)
    {
        { const juce::ScopedLock sl (song.lock); song.bpm = juce::jlimit (32.0f, 480.0f, b); }
        info.refresh();
        statusLbl.setText ("Song tempo set to " + juce::String (b, 2) + " BPM", juce::dontSendNotification);
    };
    sampleView.onSlice = [this] (int inst) { showSlicer (inst); };
    // 0.3.217: the buttons of the Slices screen
    sampleView.onSlicesToInstruments = [this] (int inst) { slicesToInstruments (inst); };
    sampleView.onWriteSlices = [this] (int inst, int base, int count)
    {
        grid.writeSliceNotes (inst, base, count, 1);
        statusLbl.setText (juce::String (count) + " slice notes written at the cursor (a note a row)", juce::dontSendNotification);
    };
    sampleView.onMakePattern = [this] (int inst)   // "Make pattern from the break": a new pattern after the current one in the order
    {
        int notes = 0, rows = 0, made = -1; double bpm = song.bpm; bool own = false;
        {
            const juce::ScopedLock sl (song.lock);
            if (inst < 0 || inst >= (int) song.instruments.size()) return;
            const auto& in = song.instruments[(size_t) inst];
            if (in.type != Instrument::Sampler || in.slices.empty()) return;
            if (in.sampleBpm >= 20.0f) { bpm = in.sampleBpm; own = true; }
            Pattern p = slicePattern (in, inst, bpm, song.lpb, song.ticks, song.numTracks, &notes);
            p.name = "Break";
            rows = p.numRows;
            song.patterns.push_back (std::move (p));
            made = (int) song.patterns.size() - 1;
            const int pos = song.order.empty() ? -1 : juce::jlimit (0, (int) song.order.size() - 1, grid.orderIndex);
            song.order.insert (song.order.begin() + (pos + 1), made);
        }
        refreshStructure();
        statusLbl.setText ("Pattern " + juce::String (made).paddedLeft ('0', 2) + " made: " + juce::String (notes) + " slice notes in " + juce::String (rows) + " rows at "
                           + juce::String (bpm, 1) + " BPM" + (own ? " (the tempo of the sample)" : " (the song tempo)") + ", placed after the current pattern in the order",
                           juce::dontSendNotification);
    };
    sampleView.onRenamed = [this] (int inst) { instList.refresh (inst); pluginsChanged(); };   // an analog preset named the instrument
    sampleView.onConverted = [this] (int inst)     // a sampler became a granular synth: the list shows it as a synth now
    {
        instList.refresh (inst);
        sampleView.setInstrument (inst);
        pluginsChanged();
        statusLbl.setText ("Converted " + song.instruments[(size_t) inst].name + " to a granular synth - its sample is the grain source", juce::dontSendNotification);
    };
    // a sound made from sampler `inst` becomes an instrument of its own, with its WAV in the sample folder; says what happened
    auto addPiece = [this] (int inst, Instrument piece, const juce::String& wanted, const juce::String& did) -> juce::String
    {
        if ((int) song.instruments.size() >= kMaxInstruments) return "The instrument list is full.";
        piece.name = wanted;
        for (int n = 2; n < 1000; ++n)                             // "Vox cut", "Vox cut 2", ...
        {
            bool taken = false;
            for (auto& o : song.instruments) taken = taken || o.name == piece.name;
            if (! taken) break;
            piece.name = wanted + " " + juce::String (n);
        }
        piece.owner = coop.getRole() != CoopSession::Role::None ? coop.getMyName() : juce::String();
        auto dir = sampleView.sampleFolder ? sampleView.sampleFolder() : juce::File();
        dir.createDirectory();
        bool saved = false;
        if (dir.isDirectory())
        {
            const auto clean = juce::File::createLegalFileName (piece.name.trim());
            auto f = dir.getChildFile (clean + ".wav");
            for (int n = 2; f.exists() && n < 1000; ++n) f = dir.getChildFile (clean + " " + juce::String (n) + ".wav");   // never overwrite a file
            if (auto fos = std::unique_ptr<juce::FileOutputStream> (f.createOutputStream()))
            {
                juce::WavAudioFormat wav;
                if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (fos.get(), piece.sampleRate, (unsigned) piece.sample.getNumChannels(), 24, {}, 0)))
                {
                    fos.release();
                    saved = w->writeFromAudioSampleBuffer (piece.sample, 0, piece.sample.getNumSamples());
                }
            }
            if (saved) { piece.source = f.getFullPathName(); piece.sampleEdited = false; }
        }
        const auto name = piece.name;
        int idx = -1;
        {
            const juce::ScopedLock sl (song.lock);
            song.instruments.push_back (std::move (piece));
            idx = (int) song.instruments.size() - 1;
        }
        instList.refresh (inst);                                   // stay on the source, so the next piece can be cut right away
        const juce::String said = did + " new instrument " + idxText (idx) + " - " + name + (saved ? juce::String() : " (kept inside the song: could not write the WAV)");
        statusLbl.setText (said, juce::dontSendNotification);
        return said;
    };
    sampleView.onCutToNew = [this, addPiece] (int inst, Instrument piece)   // "Cut to new": the cut-out selection becomes an instrument of its own
    {
        juce::String base;
        { const juce::ScopedLock sl (song.lock); if (inst >= 0 && inst < (int) song.instruments.size()) base = song.instruments[(size_t) inst].name; }
        addPiece (inst, std::move (piece), base + " cut", "Cut the selection to");
    };
    sampleView.onNewPiece = [addPiece] (int inst, Instrument piece, juce::String name) { return addPiece (inst, std::move (piece), name, "Stretched to"); };
    sampleView.onChooseGrain = [this] (int inst)   // the same browser as "Load sample": samples folder, pre-listening
    {
        chooseSample ("Load a sample for the granular engine", [this, inst] (const juce::File& f)
        {
            if (! f.existsAsFile()) return;
            if (sampleView.setGrainSample (inst, f)) rememberDir (Config::get().samplePath, f);
            else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Load sample", "Could not read " + f.getFileName());
        }, &sampleView);   // (the browser covers the floating editor window that asked for it)
    };
    Config::tempSampleDir().createDirectory();
    sampleView.sampleFolder = [] { return Config::tempSampleDir(); };                             // edited / recorded samples go to the temp folder; saving the song copies them next to it
    instList.onDropFile = [this] (const juce::File& f) { loadSampleFile (f); };                   // dropped on the instrument list: new instrument
    sampleView.onDropFile = [this] (const juce::File& f)                                          // dropped on the editor: replace the selected one
    {
        if (grid.currentInst >= 0 && grid.currentInst < (int) song.instruments.size()) replaceSampleFile (grid.currentInst, f);
        else loadSampleFile (f);
    };
    instList.onPlugin = [this] { addPluginInstrument(); };
    instList.fetchPlugins = [this] { return collectPluginRows (song, &engine, pendingPlugins > 0); };   // the "VST" button: every plug-in of the song in a list
    instList.onShowPlugin = [this] (const PluginRow& r)
    {
        const bool loaded = r.instrument ? engine.getInstrumentPlugin (r.inst) != nullptr : engine.getFxPlugin (r.track, r.slot) != nullptr;
        if (! loaded)
        {
            statusLbl.setText (r.name + " is not loaded" + (pendingPlugins > 0 ? " yet" : " - it is not installed on this computer (add its folder in Configuration > General and scan)"), juce::dontSendNotification);
            return;
        }
        if (r.instrument) openInstrumentEditor (r.inst); else fxPluginAction (r.track, r.slot, PluginAction::Edit);
    };
    instList.onGoToTrack = [this] (int t)
    {
        if (t < 0 || t >= song.numTracks) return;
        grid.cursorTrack = t;
        refreshView();
        if (view != View::Pattern) showView (View::Pattern);
        grid.repaint();
    };
    instList.onOpen = [this] (int i) { openInstrumentEditor (i); };
    instList.onContext = [this] (int i) { showInstrumentMenu (i); };
    instList.onReplace = [this] (int i) { showReplaceMenu (i); };
    instList.isLoaded = [this] (int i) { return engine.getInstrumentPlugin (i) != nullptr || pendingPlugins > 0; };
    grid.onTrackMenu = [this] (int t) { showTrackMenu (t); };
    grid.onMixRoute = [this] (int t) { showMixRouteMenu (t); };
    laneView.onRecordClip = [this] (int t, int slot, int r) { recordOntoTrack (t, slot, r); };
    laneView.onMixRoute = [this] (int t) { showMixRouteMenu (t); };
    laneView.onTrackMenu = [this] (int t) { showTrackEditMenu (t); };
    midilearn::hook() = { [this] (int t, int p) { learnMidi (t, p); }, [this] (int t, int p) { forgetMidi (t, p); },
                          [this] (int t, int p) { showView (View::Auto); autoView.showParam (t, p); },
                          [this] (int t, int p) { for (auto& b : song.midiMap) if (b.track == t && b.param == p) return midilearn::controlName (b); return juce::String(); } };
    laneView.onMoveTrack = [this] (int t, int before) { const int at = song.leaderOf (t); const auto from = trackedit::moveTo (song, at, before); editTracks (from, "move track", TrackRemap (from, song.numTracks).place (at)); };
    undoorder::trackOwner() = &trackUndo;
    info.onTrackCount = [this] (int n) { setTrackCount (n); };
    coop.onTrackOp = [this] (const std::vector<int>& from)
    {
        const TrackRemap r (from, song.numTracks);
        if (! r.ok()) return false;
        const auto fresh = beforeTrackEdit (r);
        std::vector<std::unique_ptr<juce::AudioPluginInstance>> gone;
        trackedit::run (song, from, [&] (const TrackRemap& m) { engine.remapTracks (m, gone); });
        afterTrackEdit (r, gone, fresh);
        grid.clearUndo(); laneView.clearUndo(); sessionView.clearUndo(); trackUndo.clear(); trackRedo.clear(); mixUndo.reset (song); undoorder::clear();   // (what was done here before has other tracks under it now)
        if (visuals != nullptr) visuals->getDirector().forgetSteps();
        return true;
    };
    sessionView.onMixRoute = [this] (int t) { showMixRouteMenu (t); };
    grid.onMixChanged = [this] { mixer.refresh(); trackMap.repaint(); repaint(); };   // mute / solo / effect from the right-click menu of the pattern
    grid.onPianoRoll = [this] (int t) { openPianoRoll (t); };
    grid.onEq = [this] (int t) { openTrackEq (t); };
    grid.onPickAutomation = [this] (int t) { showAutomationMenu (t); };
    grid.onParamLabel = [this] (int lt, int p) { ParamDef pd {}; juce::String l; return describeAny (song, engine, lt, p, pd, l) ? l : juce::String ("(not available)"); };
    grid.onParamValueText = [this] (int lt, int p, float n) { ParamDef pd {}; juce::String l; return describeAny (song, engine, lt, p, pd, l) ? l + ":  " + fmtParam (engine, lt, p, pd, n) : juce::String(); };
    grid.onAutomationChanged = [this] { autoView.patternChanged(); };
    grid.onAddColumn = [this] (int t) { addColumn (t); };
    grid.onAddColumnLive = [this] (int t) { addColumn (t, true); };
    grid.onKeyStrike = sampleView.onKeyStrike = [this] (int code) { return Config::get().keyStrike ? keyReader.strike (keySpotOfCode (code)) : -1; };   // (0.3.269)
    grid.onMidiDrop = [this] (const juce::File& f, int t, int r) { dropMidiFile (f, t, grid.orderIndex, r); };
    laneView.onMidiDrop = [this] (const juce::File& f, int t, int slot, int r) { dropMidiFile (f, t, slot, r); };
    grid.onRemoveColumn = [this] (int t) { removeColumn (t); };
    mixer.onPluginFx = [this] (int t, int s, PluginAction a) { fxPluginAction (t, s, a); };
    mixer.onVisuals = [this] { visualSynth().showWindow(); };
    mixUndo.onKeepState = [this] (int t, int s)
    {
        if (auto* p = engine.getFxPlugin (t, s)) { juce::MemoryBlock st; p->getStateInformation (st); const juce::ScopedLock sl (song.lock); slotRef (song, t, s).plugin.state = st; }
    };
    mixUndo.onPluginSlot = [this] (int t, int s)
    {
        if (auto* old = engine.getFxPlugin (t, s)) plugins.closeEditor (old);
        engine.setFxPlugin (t, s, nullptr);
        auto& fx = slotRef (song, t, s);
        if (fx.type == kPluginFx && fx.plugin.isSet())
        {
            resolveLocalPlugin (fx.plugin);
            const auto desc = fx.plugin.desc;
            if (fx.plugin.canLoad()) loadPluginRef (fx.plugin, [this, t, s, desc] (auto p)
            {
                if (t >= song.numTracks && ! isRackAddr (t)) return;
                const auto& now = slotRef (song, t, s);
                if (now.type == kPluginFx && now.plugin.desc == desc) { engine.setFxPlugin (t, s, std::move (p)); pluginsChanged(); }   // (not when it was redone meanwhile)
            });
        }
        pluginsChanged();
    };
    mixUndo.onApplied = [this] { info.refresh(); if (songMapWin != nullptr) songMapWin->repaint(); mixer.refresh(); mixer.repaint(); trackMap.repaint(); grid.repaint(); laneView.repaint(); sessionView.repaint(); };
    fxMoveHook() = [this] (int t, int s, int to) { return moveEffectTo (t, s, to); };   // (the Track bar of the effect editors)
    fxScopeHook() = [this] (int t, int s) { return engine.halfScope (t, s); };
    fxLiveHook() = [this] (int t, int s) { return engine.fxScope (t, s); };
    synFxScopeHook() = [this] (int i, int s) { return engine.synthFxScope (i, s); };
    synHalfScopeHook() = [this] (int i, int s) { return engine.synthHalfScope (i, s); };
    fxWindowHook() = [this] (int t, int s, juce::Rectangle<int> anchor, AutomateFn a) { return openEffectWindow (t, s, anchor, std::move (a)); };
    fxStretchHook() = [this] (int t, int s, int source)
    {
        juce::String msg;
        const int idx = stretchToInstrument (t, s, source, msg);
        if (idx >= 0) { instList.refresh (idx); selectInstrument (idx); statusLbl.setText (msg, juce::dontSendNotification); }
        return msg;
    };
    plugins.onBridgeKey = [this] (juce::AudioProcessor* proc, int code, juce::juce_wchar ch)
    {
        ++bridgeHits;
        int inst = -1;
        for (int i = 0; i < (int) song.instruments.size(); ++i)
            if (engine.getInstrumentPlugin (i) == proc) { inst = i; break; }
        if (inst < 0) { grid.auditionKey (code, ch); return; }   // an effect plug-in: the selected instrument plays (0.3.181; before, nothing)
        const int cur = song.leaderOf (juce::jlimit (0, juce::jmax (0, song.numTracks - 1), grid.cursorTrack));
        if (song.tracks[cur].inst != inst) // move the cursor to a track that plays this instrument, if there is one
            for (int t = 0; t < song.numTracks; ++t)
                if (! song.tracks[t].joined && song.tracks[t].inst == inst) { grid.cursorTrack = t; grid.repaint(); break; }
        grid.bridgeKey (code, ch, inst);
    };
    plugins.onParamTouched = [this] (juce::AudioProcessor* proc, int idx)
    {
        const bool forMidi = midiLearn.on && midiLearn.plugin;
        if (! autoView.isLearning() && ! forMidi) return;
        int track = 0, param = -1;
        for (int i = 0; i < (int) song.instruments.size() && param < 0; ++i)
            if (engine.getInstrumentPlugin (i) == proc) { track = kInstrumentTrack; param = pluginParamId (i, idx); }
        for (int t = -1; t < song.numTracks && param < 0; ++t)
            for (int s = 0; s < kNumFxSlots; ++s)
                if (engine.getFxPlugin (t, s) == proc) { track = t; param = pluginParamId (s, idx); break; }
        if (param < 0) return;
        if (forMidi) { learnMidi (track, param); return; }
        autoView.stopLearning();
        showView (View::Auto);
        autoView.showParam (track, param);
    };

    noFocusRecursive (*this, &grid);
    setWantsKeyboardFocus (false);
    juce::Desktop::getInstance().addFocusChangeListener (this);   // note keys in every window (globalFocusChanged)
    juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (sp != nullptr) if (auto* top = sp->getTopLevelComponent(); top != sp.getComponent()) top->addKeyListener (&sp->anyWindowKeys);   // (the main window: no part of it may have the focus)
    });

    setSize (1360, 900);

    if (auto saved = juce::XmlDocument::parse (cfg.audioState))
        deviceManager.initialise (0, 2, saved.get(), true);
    else
    {
       #if JUCE_WINDOWS
        // ASIO drivers are exclusive, so start on shared Windows audio until the user picks otherwise.
        // Shared Windows audio, in its low-latency mode when the driver offers it, with the smallest buffer it accepts (never below 64).
        bool lowLat = false;
        for (auto* t : deviceManager.getAvailableDeviceTypes()) if (t->getTypeName() == "Windows Audio (Low Latency Mode)") lowLat = true;
        deviceManager.setCurrentAudioDeviceType (lowLat ? "Windows Audio (Low Latency Mode)" : "Windows Audio", true);
       #endif
        deviceManager.initialiseWithDefaultDevices (0, 2);
        if (auto* dev = deviceManager.getCurrentAudioDevice())
        {
            int best = 0;
            for (int b : dev->getAvailableBufferSizes()) if (b >= 64 && (best == 0 || b < best)) best = b;
            auto setup = deviceManager.getAudioDeviceSetup();
            if (best > 0 && best < setup.bufferSize) { setup.bufferSize = best; juce::String e = deviceManager.setAudioDeviceSetup (setup, true); (void) e; }
        }
    }
    engine.setHardware (&hwMidi);
    player.setSource (&live);
    deviceManager.addAudioCallback (&player);
    deviceManager.addAudioCallback (&diag);   // trouble log (silent)
    for (auto& id : cfg.midiInputs)
        deviceManager.setMidiInputDeviceEnabled (id, true);
    deviceManager.addMidiInputDeviceCallback ({}, this);

    refreshAll();
    applyConfig();

    const auto args = juce::JUCEApplicationBase::getCommandLineParameters();
    if (! args.contains ("--")) restoreDocks();   // (0.3.220; not in the dev / test runs)
    if (args.contains ("--test-")) SampleView::sForceClassic = true;
    if (args.contains ("--shot-docks"))   // dev (0.3.220): the Mixer and the Lane view in their own windows, pictures of them and of the main window, then the Lanes docked back with its button
    {
        const juce::File dir (args.fromFirstOccurrenceOf ("--shot-docks", false, false).trim().upToFirstOccurrenceOf (" --", false, false).trim().unquoted());
        dir.createDirectory();
        juce::Component::SafePointer<MainComponent> sp (this);
        auto save = [dir] (juce::Component& c, const juce::String& n)
        {
            auto f = dir.getChildFile (n);
            f.deleteFile();
            juce::FileOutputStream o (f);
            juce::PNGImageFormat png;
            png.writeImageToStream (c.createComponentSnapshot (c.getLocalBounds()), o);
        };
        juce::Timer::callAfterDelay (1500, [sp, dir, save]
        {
            if (sp == nullptr) return;
            sp->showView (View::Mixer);
            sp->undockView (View::Mixer);
            sp->undockView (View::Lanes);
            juce::Timer::callAfterDelay (1500, [sp, dir, save]
            {
                if (sp == nullptr) return;
                if (auto* w = sp->docks[0].get()) save (*w, "dock_mixer.png");
                if (auto* w = sp->docks[2].get()) save (*w, "dock_lanes.png");
                save (*sp, "dock_main.png");
                if (auto* w = sp->docks[2].get()) w->getFrame()->redock.triggerClick();   // (the button: docked back a moment later)
                juce::Timer::callAfterDelay (1000, [sp, dir, save]
                {
                    if (sp == nullptr) return;
                    const bool back = ! sp->isFloating (View::Lanes) && sp->laneView.getParentComponent() == sp.getComponent() && sp->view == View::Lanes && sp->laneView.isShowing();
                    dir.getChildFile ("dock_result.txt").replaceWithText (juce::String ("lanes docked back by its button: ") + (back ? "yes" : "no")
                                                                            + ", mixer still in its own window: " + (sp->isFloating (View::Mixer) ? "yes" : "no") + "\n");
                    save (*sp, "dock_main2.png");
                    sp->redockView (View::Mixer, false);
                    sp->dockChanged = false;
                    juce::JUCEApplication::quit();
                });
            });
        });
    }   // (the self-tests measure the classic synth page)
    if (args.contains ("--shot-221"))   // dev (0.3.221): pictures of the command palette, the groove pool, the performance window and the mixer with its CPU numbers
    {
        const juce::File dir (args.fromFirstOccurrenceOf ("--shot-221", false, false).trim().upToFirstOccurrenceOf (" --", false, false).trim().unquoted());
        dir.createDirectory();
        juce::Component::SafePointer<MainComponent> sp (this);
        auto save = [dir] (juce::Component& c, const juce::String& n)
        {
            auto f = dir.getChildFile (n);
            f.deleteFile();
            juce::FileOutputStream o (f);
            juce::PNGImageFormat png;
            png.writeImageToStream (c.createComponentSnapshot (c.getLocalBounds()), o);
        };
        // (the numbers of the pictures: the engine measures them while the song plays; here they are set, so nothing has to play out loud)
        auto fakeCpu = [] (MainComponent& m)
        {
            const float share[] = { 0.03f, 0.018f, 0.21f, 0.012f, 0.09f, 0.025f, 0.008f, 0.14f };
            int k = 0;
            for (int t = 0; t < m.song.numTracks && k < 8; ++t) if (! m.song.tracks[t].joined) m.engine.testCpu (t, share[k++]);
            m.engine.testCpu (kMaxTracks, 0.06f);
        };
        juce::Timer::callAfterDelay (1800, [sp, save, fakeCpu]
        {
            if (sp == nullptr) return;
            sp->showPalette();
            sp->palette.testType ("mix");
            juce::Timer::callAfterDelay (500, [sp, save, fakeCpu]
            {
                if (sp == nullptr) return;
                save (*sp, "palette.png");
                sp->palette.close();
                for (int t = 0; t < sp->song.numTracks && t < 4; ++t) sp->song.tracks[t].grooveOn = ! sp->song.tracks[t].joined;
                sp->showGroove();
                if (auto* w = sp->grooveWin.get()) if (auto* d = dynamic_cast<GrooveDialog*> (w->getContentComponent())) { d->testPickBuiltIn (3); d->refreshAll(); }
                juce::Timer::callAfterDelay (700, [sp, save, fakeCpu]
                {
                    if (sp == nullptr) return;
                    if (auto* w = sp->grooveWin.get()) save (*w, "groove.png");
                    sp->grooveWin.reset();
                    fakeCpu (*sp);
                    int heavy = -1, k = 0;
                    for (int t = 0; t < sp->song.numTracks; ++t) if (! sp->song.tracks[t].joined && k++ == 2) heavy = t;
                    sp->updateStable();
                    if (heavy >= 0) sp->stableSince[(size_t) heavy] -= 1500.0;   // (as if it had not changed for 25 minutes)
                    sp->engine.testDropout (2 * 1000 + 17);
                    sp->showPerformance();
                    juce::Timer::callAfterDelay (700, [sp, save, fakeCpu]
                    {
                        if (sp == nullptr) return;
                        fakeCpu (*sp);
                        if (auto* w = sp->cpuWin.get())
                        {
                            if (auto* c = dynamic_cast<CpuPanel*> (w->getContentComponent())) c->refresh();
                            save (*w, "performance.png");
                        }
                        sp->cpuWin.reset();
                        sp->showView (View::Mixer);
                        juce::Timer::callAfterDelay (600, [sp, save, fakeCpu]
                        {
                            if (sp == nullptr) return;
                            fakeCpu (*sp);
                            sp->mixer.repaint();
                            save (*sp, "mixer_cpu.png");
                            for (int t = 0; t < kMaxTracks; ++t) sp->song.tracks[t].grooveOn = false;
                            juce::JUCEApplication::quit();
                        });
                    });
                });
            });
        });
    }
    auto argValue = [&] (const juce::String& flag)
    {
        return args.fromFirstOccurrenceOf (flag, false, false).trim().upToFirstOccurrenceOf (" --", false, false).trim().unquoted();
    };
    if (args.contains ("--demo-victory")) loadDemo (7);
    else if (args.contains ("--demo-glitch")) loadDemo (6);
    else if (args.contains ("--demo-trap")) loadDemo (4);
    else if (args.contains ("--demo-deep")) loadDemo (5);
    else if (args.contains ("--demo-electro")) loadDemo (3);
    else if (args.contains ("--demo-half-two")) loadDemo (2);
    else if (args.contains ("--demo-funk")) loadDemo (1);
    else if (args.contains ("--demo")) loadDemo (0);
    if (args.contains ("--probe-phase")) juce::File (argValue ("--dump-out")).replaceWithText (AudioProbe::phase (juce::File (argValue ("--probe-phase")), argValue ("--ph-bpm").getDoubleValue(), argValue ("--ph-t0").getDoubleValue(), argValue ("--pg-from").getDoubleValue(), argValue ("--pg-to").getDoubleValue()));
    if (args.contains ("--shot-library")) // dev: opens the indexed sample library on a folder (--lib-root, temporary cache) and snapshots the window: --shot-library <png>
    {
        static std::unique_ptr<SampleIndex> shotIndex;
        if (args.contains ("--lib-real")) shotIndex = std::make_unique<SampleIndex>();   // the real cache (the user's own library): timing test
        else { shotIndex = std::make_unique<SampleIndex> (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tk_shot_lib.json")); shotIndex->setRoot (juce::File (argValue ("--lib-root"))); }
        juce::Timer::callAfterDelay (1500, [this, args, out = juce::File (argValue ("--shot-library"))]
        {
            Config::get().scheme = "Aurora"; applyConfig();   // (in memory only)
            if (auto* w = getTopLevelComponent()) w->setSize (1500, 900);
            const auto t0 = juce::Time::getMillisecondCounter();
            SampleLibraryBrowser::show (*this, "Load sample", *shotIndex, nullptr, 172.0f, 4, 1, [] (const juce::File&) {}, {});
            out.withFileExtension ("txt").replaceWithText ("open took " + juce::String ((int) (juce::Time::getMillisecondCounter() - t0)) + " ms, entries " + juce::String ((int) shotIndex->snapshot().size()));
            if (args.contains ("--lib-keep")) return;   // dev: leave the library open (watch a long scan for crashes)
            juce::Timer::callAfterDelay (5000, [this, out]
            {
                juce::PNGImageFormat png; juce::FileOutputStream os (out);
                if (os.openedOk()) { os.setPosition (0); os.truncate(); png.writeImageToStream (createComponentSnapshot (getLocalBounds()), os); }
                juce::JUCEApplication::getInstance()->quit();
            });
        });
    }
    if (args.contains ("--shot-main")) // dev: snapshots the main window as it is with the user's own settings: --shot-main <png>
        juce::Timer::callAfterDelay (2500, [this, out = juce::File (argValue ("--shot-main"))]
        {
            juce::PNGImageFormat png; juce::FileOutputStream os (out);
            if (os.openedOk()) { os.setPosition (0); os.truncate(); png.writeImageToStream (createComponentSnapshot (getLocalBounds()), os); }
            juce::JUCEApplication::getInstance()->quit();
        });
    if (args.contains ("--shot-sample-stretch")) // dev: the Stretch window of the sample editor to a png: --shot-sample-stretch <png>
        juce::Timer::callAfterDelay (1500, [this, out = juce::File (argValue ("--shot-sample-stretch"))]
        {
            {
                const juce::ScopedLock sl (song.lock);
                auto& in = song.instruments[0];
                in.type = Instrument::Sampler; in.sample.setSize (1, 22050); in.sampleRate = 44100.0;
                for (int i = 0; i < 22050; ++i) in.sample.setSample (0, i, 0.5f * (float) std::sin (i * 0.06) * (1.0f - i / 22050.0f));
            }
            SampleFxPanel panel (song, engine, 0, 0, 0, [] { return juce::File(); }, "The effect is applied to the whole sample. Select a range first to process only that part.");
            panel.select (samplefx::kStretch);
            juce::PNGImageFormat png; juce::FileOutputStream os (out);
            if (os.openedOk()) { os.setPosition (0); os.truncate(); png.writeImageToStream (panel.createComponentSnapshot (panel.getLocalBounds()), os); }
            os.flush();
            juce::JUCEApplication::getInstance()->quit();
        });
    if (args.contains ("--shot-mixer-fx")) // dev: choose an effect on a mixer slot as its menu does and picture what appears: --shot-mixer-fx <png> [--shot-fx-type n]
        juce::Timer::callAfterDelay (2500, [this, out = juce::File (argValue ("--shot-mixer-fx")), ty = args.contains ("--shot-fx-type") ? argValue ("--shot-fx-type").getIntValue() : kFxStretch]
        {
            showView (View::Mixer);
            mixer.devPick (2, 3, 100 + ty);
            juce::Timer::callAfterDelay (120, [this, out]
            {
                auto write = [] (const juce::File& f, juce::Component& c) { juce::PNGImageFormat png; juce::FileOutputStream os (f); if (os.openedOk()) { os.setPosition (0); os.truncate(); png.writeImageToStream (c.createComponentSnapshot (c.getLocalBounds()), os); } };
                juce::String log;
                auto& desk = juce::Desktop::getInstance();
                for (int i = 0; i < desk.getNumComponents(); ++i)
                {
                    if (auto* box = dynamic_cast<juce::CallOutBox*> (desk.getComponent (i)))
                    {
                        log << "editor box " << box->getScreenBounds().toString() << " showing " << (int) box->isShowing() << "\n";
                        write (out, *box);
                    }
                    if (auto* w = dynamic_cast<EffectWindow*> (desk.getComponent (i)))
                    {
                        log << "editor window '" << w->getName() << "' " << w->getScreenBounds().toString() << " showing " << (int) w->isShowing() << " on top " << (int) w->isAlwaysOnTop() << "\n";
                        write (out, *w);
                    }
                }
                if (auto* d = desk.getDisplays().getDisplayForRect (getScreenBounds())) log << "screen " << d->userArea.toString() << "\n";
                log << "window " << getScreenBounds().toString() << "\n";
                out.withFileExtension ("txt").replaceWithText (log);
                write (out.getSiblingFile (out.getFileNameWithoutExtension() + "-main.png"), *this);
                juce::JUCEApplication::getInstance()->quit();
            });
        });
    if (args.contains ("--window-report")) // dev: opens editor and tool windows and writes where each one is on its screen (can its title bar be reached?): --window-report <txt>
        juce::Timer::callAfterDelay (2500, [this, out = juce::File (argValue ("--window-report"))]
        {
            int syn = 0;
            for (int i = (int) song.instruments.size(); --i >= 0;) if (song.instruments[(size_t) i].type == Instrument::Synth) syn = i;
            selectInstrument (syn); showInstrumentWindow(); showRackWindow(); openPianoRoll (0, 0); showModMatrix(); showAnalyser(); showConfig (0);
            juce::Timer::callAfterDelay (1500, [out]
            {
                juce::String log;
                int bad = 0;
                auto& desk = juce::Desktop::getInstance();
                for (int i = 0; i < desk.getNumComponents(); ++i)
                    if (auto* w = dynamic_cast<juce::TopLevelWindow*> (desk.getComponent (i)))
                    {
                        const auto* d = desk.getDisplays().getDisplayForRect (w->getBounds());
                        if (! w->isVisible() || d == nullptr || w->getPeer() == nullptr) continue;
                        const int title = screenfit::titleBarHeight (*w);
                        const bool full = w->getPeer()->isFullScreen();
                        const bool ok = full || (w->getY() - title >= d->userArea.getY() && screenfit::fitted (w->getBounds(), title, d->userArea) == w->getBounds());   // (Windows keeps the title bar of a maximised window on the screen)
                        bad += ok ? 0 : 1;
                        {
                            juce::PNGImageFormat png;
                            juce::FileOutputStream os (out.getSiblingFile (out.getFileNameWithoutExtension() + "-" + juce::File::createLegalFileName (w->getName()) + ".png"));
                            if (os.openedOk()) { os.setPosition (0); os.truncate(); png.writeImageToStream (w->createComponentSnapshot (w->getLocalBounds()), os); }
                        }
                        log << (ok ? "ok   " : "FAIL ") << w->getName() << " | window " << w->getBounds().toString() << " | title bar " << title << " | screen " << d->userArea.toString() << (full ? " | maximised" : "") << "\n";
                    }
                log << bad << " window(s) out of reach\n";
                out.replaceWithText (log);
                juce::JUCEApplication::getInstance()->quit();
            });
        });
    if (args.contains ("--open-instrument")) // dev: opens the floating sample / synth editor window on instrument N after start (--open-instrument N; --instrument-full: in full screen). Stays open: stop the app.
        juce::Timer::callAfterDelay (2500, [this, n = argValue ("--open-instrument").getIntValue(), full = args.contains ("--instrument-full")]
        {
            selectInstrument (n); showInstrumentWindow();
            if (full && instWin != nullptr) instWin->setFullScreen (true);
        });
    if (args.contains ("--scan-folder")) // dev: scans a folder with the sample indexer (temporary cache) and writes a summary: --scan-folder <dir> --dump-out <txt>
    {
        const auto t0 = juce::Time::getMillisecondCounter();
        SampleIndex idx (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tk_scan_tmp.json"));
        idx.setRoot (juce::File (argValue ("--scan-folder"))); idx.scanBlocking (600000);
        auto v = idx.snapshot();
        juce::String o; o << (int) v.size() << " files in " << (int) (juce::Time::getMillisecondCounter() - t0) << " ms\n";
        std::map<juce::String, int> cnt; for (auto& s : v) cnt[juce::String (s.kind == 0 ? "one-shot " : s.kind == 1 ? "loop " : "long ") + s.type]++;
        for (auto& kv : cnt) o << kv.first << ": " << kv.second << "\n";
        int n = 0; for (auto& s : v) if (n++ < 40) o << juce::File (s.path).getFileName() << " | " << s.kind << " " << s.type << " | key " << SampleAnalysis::keyText (s) << " | bpm " << s.bpm << " | " << s.secs << "s | " << s.style << " | " << s.pack << "\n";
        {   // how often does the audio alone find the key that the file name states?
            SampleAnalysis::ignoreNameKey = true;
            int named = 0, right = 0, rel = 0, none = 0, bassRight = 0;
            for (auto& s : v)
            {
                int r, sc; if (s.kind == 0 || ! SampleAnalysis::keyFromName (juce::File (s.path).getFileNameWithoutExtension(), r, sc) || s.type == "drum loop") continue;
                SampleInfo t; SampleAnalysis::analyse (juce::File (s.path), juce::File (argValue ("--scan-folder")), t);
                ++named; if (t.note == r) ++bassRight; if (t.root < 0) ++none; else if (t.root == r && t.scale == sc) ++right; else if ((sc == 1 && t.scale == 0 && t.root == (r + 3) % 12) || (sc == 0 && t.scale == 1 && t.root == (r + 9) % 12)) ++rel;
            }
            o << "key from audio alone vs name: " << named << " files, " << right << " exact, " << rel << " relative, " << none << " no guess, bass note = named root in " << bassRight << "\n";
            SampleAnalysis::ignoreNameKey = false;
        }
        {   // how often does the audio alone get the loop / one-shot decision that the file and folder names state?
            SampleAnalysis::ignoreKindHint = true;
            int cm[2][3] = {}; int seen = 0;   // [truth: one-shot, loop][guess: one-shot, loop, long]
            juce::String wrong;
            for (auto& s : v)
            {
                if (s.type == "fx") continue;
                const auto rel = juce::File (s.path).getRelativePathFrom (juce::File (argValue ("--scan-folder")));
                juce::StringArray toks; for (auto& f : juce::StringArray::fromTokens (rel.replaceCharacter ('\\', '/'), "/", "")) toks.addArray (SampleAnalysis::tokens (f));
                const int truth = SampleAnalysis::kindHint (toks);
                if (truth < 0 || (++seen % 2) != 0) continue;
                SampleInfo t; SampleAnalysis::analyse (juce::File (s.path), juce::File (argValue ("--scan-folder")), t);
                ++cm[truth][t.kind];
                if (truth != t.kind && wrong.length() < 6000 && (truth == 1 || t.kind == 1)) wrong << (truth ? "LOOP as " : "ONESHOT as ") << t.kind << ": " << rel << " (" << t.secs << "s)\n";
            }
            o << "kind from audio alone vs names: one-shots -> one-shot " << cm[0][0] << ", loop " << cm[0][1] << ", long " << cm[0][2] << "; loops -> one-shot " << cm[1][0] << ", loop " << cm[1][1] << ", long " << cm[1][2] << "\n" << wrong;
            SampleAnalysis::ignoreKindHint = false;
        }
        juce::File (argValue ("--dump-out")).replaceWithText (o);
    }
    if (args.contains ("--probe-peaks")) { juce::String o; for (auto t : juce::StringArray::fromTokens (argValue ("--pp-times"), ",", "")) o << t << "s: " << AudioProbe::peaks (juce::File (argValue ("--probe-peaks")), t.getDoubleValue(), 30.0, 400.0) << "\n"; juce::File (argValue ("--dump-out")).replaceWithText (o); }
    if (args.contains ("--demo-info")) // dev: what the loaded song holds (instruments, sample sums, the instrument of the first cell of every pattern's track 1) -> file
    {
        juce::String log;
        { const juce::ScopedLock sl (song.lock);
          for (size_t i = 0; i < song.instruments.size(); ++i)
          {
              const auto& in = song.instruments[i]; double sum = 0;
              for (int c = 0; c < in.sample.getNumChannels(); ++c) for (int k = 0; k < in.sample.getNumSamples(); ++k) sum += std::abs (in.sample.getSample (c, k));
              log << (int) i << " " << in.name << " type " << (int) in.type << " len " << in.sample.getNumSamples() << " slices " << (int) in.slices.size() << " sum " << juce::String (sum, 1) << "\n";
          }
          for (size_t pi = 0; pi < song.patterns.size(); ++pi)
          {
              log << "pat " << (int) pi << " " << song.patterns[pi].name << ":";
              for (int r : { 0, 1, 16, 32, 48 }) { const auto& c = song.patterns[pi].at (r, 1); log << " r" << r << " n" << c.note << " i" << c.inst; }
              log << "\n";
          } }
        juce::File (argValue ("--demo-info")).replaceWithText (log);
    }
    if (args.contains ("--cut-audio")) juce::File (argValue ("--dump-out")).getChildFile ("cuts.txt").replaceWithText (AudioProbe::cut (juce::File (argValue ("--cut-audio")), juce::File (argValue ("--dump-out")), argValue ("--cuts")));   // dev: --cut-audio <file> --dump-out <dir> --cuts "name:from:to;..."
    if (args.contains ("--probe-harm")) juce::File (argValue ("--dump-out")).replaceWithText (AudioProbe::harmony (juce::File (argValue ("--probe-harm")), argValue ("--ph-bpm").getDoubleValue(), argValue ("--ph-t0").getDoubleValue(), argValue ("--pg-from").getDoubleValue(), argValue ("--pg-to").getDoubleValue()));
    if (args.contains ("--probe-grid")) juce::File (argValue ("--dump-out")).replaceWithText (AudioProbe::grid (juce::File (argValue ("--probe-grid")), argValue ("--pg-from").getDoubleValue(), argValue ("--pg-to").getDoubleValue(), argValue ("--pg-bars").getIntValue()));
    if (args.contains ("--probe-audio")) juce::File (argValue ("--dump-out")).replaceWithText (AudioProbe::run (juce::File (argValue ("--probe-audio"))));   // dev: --probe-audio <file> --dump-out <txt>
    if (args.contains ("--dump-audio")) // dev: decode an audio file (mp3 etc.) to a 16-bit stereo WAV: --dump-audio <in> --dump-out <out.wav>
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (juce::File (argValue ("--dump-audio"))));
        juce::String log;
        if (rd != nullptr)
        {
            juce::AudioBuffer<float> b ((int) juce::jmin<unsigned> (rd->numChannels, 2u), (int) rd->lengthInSamples);
            rd->read (&b, 0, b.getNumSamples(), 0, true, true);
            juce::File out (argValue ("--dump-out")); out.deleteFile();
            if (auto os = out.createOutputStream())
            {
                juce::WavAudioFormat wf;
                std::unique_ptr<juce::AudioFormatWriter> w (wf.createWriterFor (os.get(), rd->sampleRate, (unsigned) b.getNumChannels(), 16, {}, 0));
                if (w != nullptr) { os.release(); w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
            }
            log = "ok rate " + juce::String (rd->sampleRate) + " ch " + juce::String ((int) rd->numChannels) + " len " + juce::String ((juce::int64) rd->lengthInSamples);
        }
        else log = "cannot read";
        juce::File (argValue ("--dump-out")).withFileExtension ("txt").replaceWithText (log);
    }
    if (args.contains ("--bench-paint")) // dev: average time of one paint of the grid / the whole window, written to the given file
    {
        resized();
        grid.setBounds (0, 300, 1300, 560);
        auto timeIt = [] (juce::Component& c, int n)
        {
            const auto b = c.getLocalBounds();
            juce::Image img (juce::Image::ARGB, b.getWidth(), b.getHeight(), true);
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            for (int i = 0; i < n; ++i) { juce::Graphics g (img); c.paintEntireComponent (g, false); }
            return (juce::Time::getMillisecondCounterHiRes() - t0) / n;
        };
        juce::String log;
        const double tg = timeIt (grid, 60), tw = timeIt (*this, 30);
        log << "grid paint ms: " << tg << "\nwindow paint ms: " << tw << "\nrows " << grid.profRows << " auto " << grid.profAuto << " head " << grid.profHead << "\n";
        juce::File (argValue ("--bench-paint")).replaceWithText (log);
        juce::MessageManager::callAsync ([] { juce::JUCEApplication::getInstance()->quit(); });
    }
    if (args.contains ("--test-bridge")) // dev: open the plug-in window of instrument 0 and report how many computer-keyboard notes the window forwarded
    {
        juce::Timer::callAfterDelay (7000, [this] { openInstrumentEditor (0); });
        juce::Timer::callAfterDelay (22000, [this, out = juce::File (argValue ("--test-bridge"))]
        {
            out.replaceWithText ("bridge hits " + juce::String (bridgeHits));
            juce::JUCEApplication::getInstance()->quit();
        });
    }
    if (args.contains ("--shot-chooser")) // dev: the sample / file chooser in every theme, into the given folder
    {
        struct Item { std::unique_ptr<ModernLookAndFeel> lf; std::unique_ptr<juce::WildcardFileFilter> filter; std::unique_ptr<juce::FileBrowserComponent> fb; juce::String name; };
        auto items = std::make_shared<std::vector<Item>>();
        const juce::File dir (argValue ("--shot-chooser")), start (juce::File::getCurrentWorkingDirectory().getChildFile ("songs"));
        dir.createDirectory();
        for (auto& n : themeNames())
        {
            Item it; it.name = n.replace (" ", "");
            it.lf = std::make_unique<ModernLookAndFeel>(); it.lf->apply (themeByName (n));
            it.filter = std::make_unique<juce::WildcardFileFilter> ("*.wav;*.tkr", "*", "");
            it.fb = std::make_unique<juce::FileBrowserComponent> (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, start, it.filter.get(), nullptr);
            it.fb->setLookAndFeel (it.lf.get());
            it.fb->setSize (640, 330);
            items->push_back (std::move (it));
        }
        juce::Timer::callAfterDelay (2500, [items, dir]
        {
            for (auto& it : *items)
            {
                juce::Image img (juce::Image::ARGB, 640, 330, true);
                {
                    juce::Graphics g (img);
                    g.fillAll (it.lf->findColour (juce::AlertWindow::backgroundColourId));
                    g.drawImageAt (it.fb->createComponentSnapshot (it.fb->getLocalBounds(), false, 1.0f), 0, 0);
                }
                juce::PNGImageFormat png;
                juce::FileOutputStream out (dir.getChildFile (it.name + ".png"));
                if (out.openedOk()) { out.setPosition (0); out.truncate(); png.writeImageToStream (img, out); }
                it.fb->setLookAndFeel (nullptr);
            }
            items->clear();
            juce::JUCEApplication::getInstance()->quit();
        });
    }
    if (args.contains ("--shot-plugin-bar")) // dev: the Track bar above a plug-in editor (a stand-in plug-in with its generic editor) to a png: --shot-plugin-bar <png> [--shot-plugin-bar-pick <outTrack>]
    {
        FtFakeSynth fake;
        int stored = args.contains ("--shot-plugin-bar-pick") ? argValue ("--shot-plugin-bar-pick").getIntValue() : 3;
        PluginTrackBarSpec spec;
        spec.tracks = [this] { std::vector<std::pair<int, juce::String>> r; for (int t = 0; t < song.numTracks; ++t) if (! song.tracks[t].joined) r.emplace_back (t, trackName (t)); return r; };
        spec.get = [&stored] { return stored; };
        spec.set = [&stored] (int v) { stored = v; };
        PluginFrame frame (new juce::GenericAudioProcessorEditor (fake), spec);
        frame.setSize (640, 260);
        const auto out = juce::File (argValue ("--shot-plugin-bar"));
        { juce::PNGImageFormat png; juce::FileOutputStream os (out); if (os.openedOk()) { os.setPosition (0); os.truncate(); png.writeImageToStream (frame.createComponentSnapshot (frame.getLocalBounds()), os); } }
        juce::MessageManager::callAsync ([] { juce::JUCEApplication::getInstance()->quit(); });
    }
    if (args.contains ("--shot-fx ")) // dev: the editor of a built-in effect to a png: --shot-fx <png> --shot-fx-type <n>   (the space: --shot-fx-type and --shot-fx-bar are not this)
    {
        const int ty = args.contains ("--shot-fx-type") ? argValue ("--shot-fx-type").getIntValue() : kFxHalftime;
        { const juce::ScopedLock sl (song.lock); resetSlot (song.tracks[2].fx[1], ty); if (ty == kFxHalftime) { auto& f = song.tracks[2].fx[1]; f.p[5] = 0.18f; f.p[6] = 0.3f; f.p[8] = 180.0f; f.p[9] = 6000.0f; } }
        EffectEditor ed (song, 2, 1, [] (int, int) {});
        auto played = std::make_unique<EffectProcessor>();
        if (ty == kFxHalftime && args.contains ("--shot-fx-live") && ed.getHalftimePanel() != nullptr)   // dev: with sound in it (a made-up beat, a loop and a bit)
        {
            played->prepare (44100.0); played->setType (kFxHalftime);
            juce::Random rnd (5);
            std::vector<float> L (256), R (256);
            for (int done = 0; done < 44100 * 3 - 18000; done += 256)
            {
                for (int i = 0; i < 256; ++i)
                {
                    const double b = (done + i) / 22050.0;
                    const float env = (float) juce::jmax (std::exp (-std::fmod (b, 2.0) * 5.0), 0.7 * std::exp (-std::fmod (b + 1.0, 2.0) * 7.0), 0.25 * std::exp (-std::fmod (b, 0.5) * 18.0));
                    L[(size_t) i] = R[(size_t) i] = env * (rnd.nextFloat() * 2.0f - 1.0f) * 0.8f;
                }
                played->process (song.tracks[2].fx[1].p, L.data(), R.data(), 256, 120.0);
            }
            auto* pan = ed.getHalftimePanel();
            pan->scope = [&played] { return played->halfScope(); };
            pan->refresh();
        }
        if (ty == kFxHalftime && args.contains ("--shot-fx-engine") && ed.getHalftimePanel() != nullptr)   // dev: with the sound of the song, played through the engine for a moment (no device)
        {
            engine.prepareToPlay (512, 44100.0);
            { const juce::ScopedLock sl (song.lock); auto& pp = song.patterns[(size_t) song.order[0]]; for (int r = 0; r < pp.numRows; r += 3) { pp.at (r, 2) = Cell{}; pp.at (r, 2).note = 48 + r % 24; pp.at (r, 2).inst = 0; } }
            engine.play (0, 0);
            juce::AudioBuffer<float> buf (2, 512);
            for (int i = 0; i < argValue ("--shot-fx-engine").getIntValue(); ++i) engine.getNextAudioBlock ({ &buf, 0, 512 });
            ed.getHalftimePanel()->refresh();
        }
        juce::PNGImageFormat png; juce::FileOutputStream os { juce::File (argValue ("--shot-fx")) };
        if (os.openedOk()) { os.setPosition (0); os.truncate(); png.writeImageToStream (ed.createComponentSnapshot (ed.getLocalBounds()), os); }
        os.flush();
        juce::MessageManager::callAsync ([] { juce::JUCEApplication::getInstance()->quit(); });
    }
    if (args.contains ("--shot-panels")) // dev: the panel of every effect to pngs in a folder, with its example and with sound running through it: --shot-panels <dir>
    {
        const juce::File dir (argValue ("--shot-panels"));
        dir.createDirectory();
        for (int ty = 1; ty < kNumEffects; ++ty)
        {
            if (ty == kFxHalftime) continue;
            { const juce::ScopedLock sl (song.lock); resetSlot (song.tracks[2].fx[1], ty); auto& f = song.tracks[2].fx[1];
              if (ty == 1) { f.p[1] = 1200.0f; f.p[2] = 3.0f; } if (ty == 2) { f.p[1] = 0.6f; f.p[3] = 0.8f; } if (ty == 8) f.p[0] = 9.0f; }
            EffectEditor ed (song, 2, 1, [] (int, int) {});
            auto* pan = ed.getPanel();
            if (pan == nullptr) continue;
            auto snap = [&] (const juce::String& suffix) { juce::PNGImageFormat png; juce::FileOutputStream os { dir.getChildFile (juce::String (ty).paddedLeft ('0', 2) + "-" + effectDef (ty).name + suffix + ".png") }; if (os.openedOk()) { os.setPosition (0); os.truncate(); png.writeImageToStream (ed.createComponentSnapshot (ed.getLocalBounds()), os); } };
            pan->scope = [] () -> const FxScope* { return nullptr; };
            pan->refresh();
            snap ("");
            auto played = std::make_unique<EffectProcessor>();
            played->prepare (44100.0); played->setType (ty);
            juce::Random rnd (5);
            std::vector<float> L (512), R (512);
            const int total = (int) (44100 * (ty == kFxStretch ? 15.0 : 3.3));
            for (int done = 0; done < total; done += 512)
            {
                for (int i = 0; i < 512; ++i)
                {
                    const double t = (done + i) / 44100.0, kick = std::fmod (t, 0.6667), snare = std::fmod (t + 0.3333, 0.6667), hat = std::fmod (t, 0.1667);
                    const float n = rnd.nextFloat() * 2.0f - 1.0f;
                    L[(size_t) i] = R[(size_t) i] = juce::jlimit (-1.0f, 1.0f, (float) (0.8 * std::exp (-kick * 12.0) * std::sin (6.283185307 * 55.0 * kick) + 0.45 * std::exp (-snare * 18.0) * n + 0.12 * std::exp (-hat * 50.0) * n + 0.15 * std::sin (6.283185307 * 330.0 * t)));
                }
                played->process (song.tracks[2].fx[1].p, L.data(), R.data(), 512, 120.0);
            }
            pan->scope = [&played] { return played->fxScope(); };
            pan->refresh();
            snap ("-live");
        }
        juce::MessageManager::callAsync ([] { juce::JUCEApplication::getInstance()->quit(); });
    }
    if (args.contains ("--shot-fx-bar")) // dev: the Track bar of the editor of a built-in effect (a reverb in Fx2 of track 3, then moved to the master bus) to two pngs: --shot-fx-bar <png> (the second one gets "-moved" before the extension)
    {
        {
            const juce::ScopedLock sl (song.lock);
            resetSlot (song.tracks[2].fx[1], 3);
        }
        EffectEditor ed (song, 2, 1, [] (int, int) {});
        auto snap = [&] (const juce::File& f) { juce::PNGImageFormat png; juce::FileOutputStream os (f); if (os.openedOk()) { os.setPosition (0); os.truncate(); png.writeImageToStream (ed.createComponentSnapshot (ed.getLocalBounds()), os); } };
        const auto out = juce::File (argValue ("--shot-fx-bar"));
        snap (out);
        if (auto* b = ed.getTrackBar()) b->choose (kOutMaster);
        snap (out.getSiblingFile (out.getFileNameWithoutExtension() + "-moved" + out.getFileExtension()));
        juce::MessageManager::callAsync ([] { juce::JUCEApplication::getInstance()->quit(); });
    }
    if (args.contains ("--shot-about")) // dev: render Help > About M-Track3r and licences to a png (and a second one scrolled to the end), then quit
    {
        AboutPanel panel;
        panel.setBounds (0, 0, 760, 620);
        const auto out = juce::File (argValue ("--shot-about"));
        auto save = [] (juce::Component& c, const juce::File& f)
        { juce::PNGImageFormat png; juce::FileOutputStream os (f); if (os.openedOk()) { os.setPosition (0); os.truncate(); png.writeImageToStream (c.createComponentSnapshot (c.getLocalBounds()), os); } };
        save (panel, out);
        panel.text.moveCaretToEnd();
        save (panel, out.getSiblingFile (out.getFileNameWithoutExtension() + "-end" + out.getFileExtension()));
        juce::Logger::writeToLog ("about: " + juce::String (thirdPartyNotices().length()) + " characters of notices");
        juce::MessageManager::callAsync ([] { juce::JUCEApplication::getInstance()->quit(); });
    }
    if (args.contains ("--shot-eq")) // dev: render the track EQ editor to a png and check the filter on a sine wave + the save / load round trip
    {
        {
            const juce::ScopedLock sl (song.lock);
            auto& t = song.tracks[0];
            t.eqOn = true; t.eqGain[0] = 5.0f; t.eqFreq[0] = 90.0f; t.eqGain[1] = -6.0f; t.eqFreq[1] = 800.0f; t.eqGain[2] = 8.0f; t.eqFreq[2] = 7000.0f; t.eqQ = 1.4f;
        }
        TrackEqPanel panel (song, 0);
        panel.setBounds (0, 0, 620, 360);
        panel.resized();
        const auto out = juce::File (argValue ("--shot-eq"));
        { juce::PNGImageFormat png; juce::FileOutputStream os (out); if (os.openedOk()) { os.setPosition (0); os.truncate(); png.writeImageToStream (panel.createComponentSnapshot (panel.getLocalBounds()), os); } }
        juce::String log;
        for (float f : { 60.0f, 90.0f, 800.0f, 1000.0f, 7000.0f, 12000.0f })
        {
            Track tr; tr.eqOn = true; tr.eqGain[1] = 12.0f; tr.eqFreq[1] = 1000.0f; tr.eqQ = 1.0f;
            if (f != 1000.0f) tr = song.tracks[0];
            TrackEqState st;
            std::vector<float> l (44100), r (44100);
            for (int i = 0; i < 44100; ++i) l[(size_t) i] = r[(size_t) i] = 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * f * i / 44100.0);
            st.process (tr, 44100.0, l.data(), r.data(), 44100);
            double a = 0, b = 0; for (int i = 22050; i < 44100; ++i) { a += l[(size_t) i] * l[(size_t) i]; b += 0.25 * std::sin (juce::MathConstants<double>::twoPi * f * i / 44100.0) * std::sin (juce::MathConstants<double>::twoPi * f * i / 44100.0); }
            log << f << " Hz: " << juce::String (10.0 * std::log10 (a / b), 2) << " dB" << (f == 1000.0f ? " (1 kHz with +12 dB peak: want ~+12)" : "") << "\n";
        }
        Song s2; s2.fromVar (song.toVar());
        log << "round trip: on " << (int) s2.tracks[0].eqOn << " gains " << s2.tracks[0].eqGain[0] << "/" << s2.tracks[0].eqGain[1] << "/" << s2.tracks[0].eqGain[2]
            << " freqs " << s2.tracks[0].eqFreq[0] << "/" << s2.tracks[0].eqFreq[1] << "/" << s2.tracks[0].eqFreq[2] << " Q " << s2.tracks[0].eqQ << "\n";
        out.withFileExtension ("txt").replaceWithText (log);
        juce::MessageManager::callAsync ([] { juce::JUCEApplication::getInstance()->quit(); });
    }
    if (args.contains ("--test-stretch")) // dev: stretch a block of rows and dump the notes of track 0 before / after
    {
        auto dump = [this] (int rows) { juce::String t; for (int r = 0; r < rows; ++r) { const auto& c = song.patterns[(size_t) song.order[0]].at (r, 0); t << (c.note >= 0 ? juce::String (c.note) : juce::String (".")) << " "; } return t; };
        { const juce::ScopedLock sl (song.lock); auto& pp = song.patterns[(size_t) song.order[0]]; for (int r = 0; r < pp.numRows; ++r) pp.at (r, 0) = Cell{}; pp.at (0, 0).note = 60; pp.at (2, 0).note = 62; pp.at (4, 0).note = 64; pp.at (7, 0).note = 65; pp.at (9, 0).note = 99; }
        juce::String log = "before: " + dump (20) + "|";
        grid.devSelect (0, 7, 0, 0); grid.devStretch (15);
        log << "stretch 0-7 -> 0-15: " + dump (20) + "|";
        grid.devSelect (0, 15, 0, 0); grid.devStretch (7);
        log << "squeeze 0-15 -> 0-7: " + dump (20) + "|";
        grid.devSelect (0, 7, 0, 0); grid.devMove (5, 1);
        { juce::String t; for (int tr = 0; tr < 2; ++tr) { t << " t" << tr << ":"; for (int r = 0; r < 14; ++r) { const auto& c = song.patterns[(size_t) song.order[0]].at (r, tr); t << (c.note >= 0 ? juce::String (c.note) : juce::String (".")) << " "; } } log << "move 0-7 by +5 rows +1 track:" + t + "|"; }
        juce::File (argValue ("--test-stretch")).replaceWithText (log);
        juce::MessageManager::callAsync ([] { juce::JUCEApplication::getInstance()->quit(); });
    }
    if (args.contains ("--shot-grid")) // dev: render the pattern grid to a png
    {
        grid.setBounds (0, 0, 1300, 640);
        if (args.contains ("--shot-sel")) { grid.devSelect (6, 14, 2, 3); grid.devHandles = true; }
        if (args.contains ("--center")) Config::get().centerRow = true;
        grid.cursorRow = args.contains ("--shot-row") ? argValue ("--shot-row").getIntValue() : 20; grid.cursorTrack = args.contains ("--shot-track") ? argValue ("--shot-track").getIntValue() : 4;
        if (args.contains ("--shot-auto")) grid.setAutomationTarget (4, 4, 3);
        if (args.contains ("--shot-curve")) if (auto* pp = grid.pat()) for (auto& ln : pp->lanes) for (auto& pt : ln.points) pt.curve = 0.8f; // dev: bend every envelope
        if (args.contains ("--shot-scope")) // dev: run the engine for a moment so the track scopes have something to show
        {
            engine.prepareToPlay (512, 44100.0);
            engine.play (0, 0);
            juce::AudioBuffer<float> buf (2, 512);
            for (int i = 0; i < 40; ++i) engine.getNextAudioBlock ({ &buf, 0, 512 });
        }
        if (args.contains ("--shot-scope"))
        {
            trackMap.setBounds (0, 0, 760, 70);
            juce::PNGImageFormat pngm;
            juce::FileOutputStream om (juce::File (argValue ("--shot-grid")).withFileExtension ("map.png"));
            if (om.openedOk()) { om.setPosition (0); om.truncate(); pngm.writeImageToStream (trackMap.createComponentSnapshot (trackMap.getLocalBounds()), om); }
        }
        auto img = grid.createComponentSnapshot (grid.getLocalBounds());
        juce::PNGImageFormat png;
        juce::FileOutputStream out (juce::File (argValue ("--shot-grid")));
        if (out.openedOk()) { out.setPosition (0); out.truncate(); png.writeImageToStream (img, out); }
    }
    if (args.contains ("--shot-rack")) // dev: render the FX rack panel to a png
    {
        RackPanel panel (song, [] (int, int, PluginAction) {});
        panel.setBounds (0, 0, 560, 640);
        panel.resized();
        auto img = panel.createComponentSnapshot (panel.getLocalBounds());
        juce::PNGImageFormat png;
        juce::FileOutputStream out (juce::File (argValue ("--shot-rack")));
        if (out.openedOk()) { out.setPosition (0); out.truncate(); png.writeImageToStream (img, out); }
    }
    if (args.contains ("--master-fx")) { const juce::ScopedLock sl (song.lock); resetSlot (song.masterFx[0], argValue ("--master-fx").getIntValue()); } // dev: put effect N on the master bus
    if (args.contains ("--shot-record")) // dev: render the recording window to a png
    {
        RecordPanel rp (deviceManager);
        juce::PNGImageFormat png;
        juce::FileOutputStream out (juce::File (argValue ("--shot-record")));
        if (out.openedOk()) { out.setPosition (0); out.truncate(); png.writeImageToStream (rp.createComponentSnapshot (rp.getLocalBounds()), out); }
    }
    if (args.contains ("--shot-sample")) // dev: render the sample editor to a png
    {
        if ((args.contains ("--shot-sample-loop") || args.contains ("--shot-sample-marks")) && ! song.instruments.empty()) // dev: a test tone with a loop set, to see the loop markers (--shot-sample-marks: also the play lines and the zoom line)
        {
            auto& in = song.instruments[0];
            in.type = Instrument::Sampler; in.sampleRate = 44100.0; in.sample.setSize (1, 44100);
            for (int i = 0; i < 44100; ++i) in.sample.setSample (0, i, 0.7f * std::sin (i * 0.05f) * (1.0f - i / 44100.0f));
            in.loopStart = 12000; in.loopEnd = 30000;
        }
        if (args.contains ("--shot-sample-stereo") && ! song.instruments.empty())   // dev (0.3.214): a stereo drum loop of one bar at 100 BPM, looped over its second half
        {
            auto& in = song.instruments[0];
            const int n = (int) (44100 * 2.4);
            in.type = Instrument::Sampler; in.sampleRate = 44100.0; in.sample.setSize (2, n); in.sampleBpm = 100.0f; in.name = "Break 01";
            juce::Random rnd (7);
            for (int i = 0; i < n; ++i)
            {
                const double t = i / 44100.0, kb = std::fmod (t, 1.2), sb = std::fmod (t + 0.6, 1.2), hb = std::fmod (t, 0.15);
                const double kick = std::exp (-kb * 14.0) * std::sin (juce::MathConstants<double>::twoPi * (48.0 * kb + 2.2 * (1.0 - std::exp (-kb * 30.0)))) * 0.85;
                const double snare = std::exp (-sb * 22.0) * ((rnd.nextFloat() * 2.0 - 1.0) * 0.45 + 0.25 * std::sin (juce::MathConstants<double>::twoPi * 190.0 * sb));
                const double hat = std::exp (-hb * 70.0) * (rnd.nextFloat() * 2.0 - 1.0) * 0.18;
                in.sample.setSample (0, i, (float) (kick + snare + hat));
                in.sample.setSample (1, i, (float) (kick + snare * 0.8 + hat * 0.55));
            }
            in.loopStart = (int) (44100 * 1.2); in.loopEnd = n;
        }
        if (args.contains ("--shot-sample-switch") && ! song.instruments.empty())   // dev (0.3.214): show instrument 0 as a synth first, then as the sampler it is (the synth page must not stay behind)
        {
            const auto keep = song.instruments[0].type;
            song.instruments[0].type = Instrument::Synth;
            sampleView.setBounds (0, 0, 1500, 900); sampleView.setInstrument (0); sampleView.resized();
            song.instruments[0].type = keep;
        }
        const bool shotGran = args.contains ("--shot-sample-gran");   // dev: the granular engine with all its groups
        if (shotGran && ! song.instruments.empty()) { song.instruments[0].type = Instrument::Synth; song.instruments[0].engine = args.contains ("--shot-sample-eng") ? argValue ("--shot-sample-eng").getIntValue() : 2; }
        if (shotGran && ! song.instruments.empty() && song.instruments[0].engine == 8)   // dev (0.3.271): the drum synth with a kit (--shot-drum-kit N), a pad (--shot-drum-pad N) and a tab (--shot-drum-tab N)
        {
            const int kit = args.contains ("--shot-drum-kit") ? argValue ("--shot-drum-kit").getIntValue() : 0;
            drum::applyKit (song.instruments[0].dPads, kit);
            song.instruments[0].name = juce::String (drum::kits()[(size_t) juce::jlimit (0, (int) drum::kits().size() - 1, kit)].name) + " Kit";
        }
        if (args.contains ("--shot-sample-wt") && ! song.instruments.empty())   // dev (0.3.245): "table,pos,warpMode,warp,fold" for a look at the wavetable picture
        {
            const auto v = juce::StringArray::fromTokens (argValue ("--shot-sample-wt"), ",", "");
            auto& in0 = song.instruments[0];
            const juce::ScopedLock sl (song.lock);
            if (v.size() > 0) in0.wtTable = v[0].getIntValue();
            if (v.size() > 1) in0.wtPos = v[1].getFloatValue();
            if (v.size() > 2) in0.wtWarpMode = v[2].getIntValue();
            if (v.size() > 3) in0.wtWarp = v[3].getFloatValue();
            if (v.size() > 4) in0.wtFold = v[4].getFloatValue();
        }
        if (args.contains ("--shot-sample-layers") && ! song.instruments.empty())   // dev: the layers that are on (bit k = layer k) and, for a look at the routing, a second filter
        {
            auto& in0 = song.instruments[0]; const int m = argValue ("--shot-sample-layers").getIntValue();
            const juce::ScopedLock sl (song.lock);
            in0.type = Instrument::Synth; in0.engine = 5; in0.lyVer = 3; in0.gain = layers::kHostGain;
            for (int k = 0; k < Instrument::kLayers; ++k)
            {
                const bool on = ((m >> k) & 1) != 0;
                in0.lySnd[(size_t) k] = on ? std::make_shared<const Instrument> (layerDefaultSound (Instrument::layerEngine (k))) : nullptr;
                in0.lyMode[k] = on ? 1 : 0; in0.lyLevel[k] = 1.0f - 0.12f * (float) k; in0.lyPan[k] = -0.4f + 0.2f * (float) k; in0.lyTune[k] = k == 3 ? 12.0f : k == 1 ? -0.07f : 0.0f;
            }
        }
        if (shotGran) sampleView.showAdvancedSynth();
        if (shotGran && sampleView.drumShown())
            sampleView.drumPage().testShow (args.contains ("--shot-drum-pad") ? argValue ("--shot-drum-pad").getIntValue() : 0, args.contains ("--shot-drum-tab") ? argValue ("--shot-drum-tab").getIntValue() : 0);
        if (args.contains ("--shot-sample-fx") && ! song.instruments.empty())   // dev (0.3.213): reverb, delay and distortion in the effect slots of instrument 0
        {
            auto& m = song.instruments[0];
            const int types[3] = { 3, 2, 5 };
            for (int sl = 0; sl < 3; ++sl) { m.fxType[sl] = types[sl]; m.fxBypass[sl] = 0; for (int k = 0; k < effectDef (types[sl]).numParams; ++k) m.fxP[sl][k] = effectDef (types[sl]).params[k].def; }
        }
        if (args.contains ("--shot-sample-preset") && ! song.instruments.empty()) { const int k = argValue ("--shot-sample-preset").getIntValue(); if (k < 0) { const auto in0 = vaInit(); for (const auto& key : vaKeys()) key.set (song.instruments[0], key.get (in0)); song.instruments[0].name = in0.name; } else vaApplyPreset (song.instruments[0], k); }   // dev: a factory preset of the analog engine in instrument 0
        if (args.contains ("--shot-scheme")) { Config::get().scheme = argValue ("--shot-scheme").replace ("_", " "); applyConfig(); synfx::refreshSkin(); }   // dev (0.3.247): a colour theme (in memory only)
        if (args.contains ("--shot-sample-skin")) { Config::get().synthSkin = juce::jlimit (0, 5, argValue ("--shot-sample-skin").getIntValue()); applyConfig(); }   // dev: a look of the synth pages (in memory only)
        if (args.contains ("--shot-sample-theme")) { Config::get().scheme = argValue ("--shot-sample-theme"); applyConfig(); }   // dev: another theme (in memory only)
        const bool shotMod = args.contains ("--shot-sample-mod");   // dev: the MOD page of the synth with an example sound
        const int shotPage = args.contains ("--shot-sample-page") ? argValue ("--shot-sample-page").getIntValue() : -1;   // dev: a page of the synth (0 SOUND, 1 MOD, 2 FX with an example chain, 3 PLAY with an example)
        sampleView.setBounds (0, 0, args.contains ("--shot-sample-w") ? argValue ("--shot-sample-w").getIntValue() : 1300, args.contains ("--shot-sample-h") ? argValue ("--shot-sample-h").getIntValue() : shotGran || shotMod || shotPage >= 0 ? (shotGran ? 1100 : 900) : 500);   // (--shot-sample-w, -h: another size)
        { const int si = args.contains ("--shot-sample-i") ? argValue ("--shot-sample-i").getIntValue() : 0;
          if (si < (int) song.instruments.size()) { auto& in = song.instruments[(size_t) si]; if (in.type == Instrument::Synth && in.engine != 4) { in.filtType = Instrument::LowPass; in.uniVoices = 3; in.mix2 = 0.4f; } if (shotMod) { in.type = Instrument::Synth; fillModExample (in); }
                                                  if (shotPage >= 0) { in.type = Instrument::Synth; if (shotPage == 2) fillFxExample (in); else if (shotPage == 3) fillPlayExample (in); }
                                                  if (args.contains ("--shot-sample-fxtype")) { in.fxType[0] = argValue ("--shot-sample-fxtype").getIntValue(); const auto& d = effectDef (in.fxType[0]); for (int k = 0; k < kMaxFxParams; ++k) in.fxP[0][k] = k < d.numParams ? d.params[k].def : 0.0f; } }
          if (args.contains ("--shot-sample-fx4") && si < (int) song.instruments.size())   // dev: the effects of the four slots: a,b,c,d (0 = empty)
          { auto& in = song.instruments[(size_t) si]; const auto list = juce::StringArray::fromTokens (argValue ("--shot-sample-fx4"), ",", "");
            for (int k = 0; k < Instrument::kSynFx; ++k) { in.fxType[k] = juce::jlimit (0, kNumEffects - 1, list[k].getIntValue()); in.fxBypass[k] = 0; const auto& d = effectDef (in.fxType[k]); for (int n = 0; n < kMaxFxParams; ++n) in.fxP[k][n] = n < d.numParams ? d.params[n].def : 0.0f; } }
          sampleView.setInstrument (si); }
        if (shotMod) sampleView.showModPage (true);
        if (shotPage >= 0) sampleView.showSynthPage (shotPage);
        if (args.contains ("--shot-sample-stage")) sampleView.setStage (argValue ("--shot-sample-stage").getIntValue());   // dev: a tab of the card page (the analog engine: 0 Sound, 1 Modulation, 2 Voice, 3 Effects)
        if (args.contains ("--shot-sample-tab")) sampleView.setStageTab (argValue ("--shot-sample-tab").getIntValue());   // dev: a tab inside that stage (0.3.244)
        if (shotPage == 2) sampleView.refreshFxPictures();
        sampleView.resized();
        if (args.contains ("--shot-sample-set") && ! song.instruments.empty())   // dev: "key=value ..." (the keys of the synth presets, plus ca / cd / cr: the envelope bends) in instrument 0
        {
            auto& in = song.instruments[0]; auto list = juce::StringArray::fromTokens (argValue ("--shot-sample-set"), " ", ""); juce::StringArray rest;
            for (const auto& t : list) { const float v = t.fromFirstOccurrenceOf ("=", false, false).getFloatValue(); if (t.startsWith ("ca=")) in.envCurveA = v; else if (t.startsWith ("cd=")) in.envCurveD = v; else if (t.startsWith ("cr=")) in.envCurveR = v; else rest.add (t); }
            synApplyParams (in, rest.joinIntoString (" ").toRawUTF8()); sampleView.setInstrument (0);
        }
        if (args.contains ("--shot-sample-mouth")) sampleView.testMouthHot (argValue ("--shot-sample-mouth").getIntValue(), args.contains ("--shot-sample-mouth-b") ? 1 : -1);   // dev: a part of the mouth under the mouse (0.3.254)
        if (args.contains ("--shot-sample-marks"))   // dev: two notes sound (play lines) and a click marker is set (zoom line); --shot-sample-zoom: zoomed in on the marker first
        {
            auto& wd = sampleView.testWave();
            wd.putMarker (args.contains ("--shot-sample-zoom") ? 20000 : 33000);
            if (args.contains ("--shot-sample-zoom"))
            {
                auto mk = [&wd] (juce::Point<float> pt) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), pt, juce::ModifierKeys(), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &wd, &wd, juce::Time::getCurrentTime(), pt, juce::Time::getCurrentTime(), 1, false); };
                juce::MouseWheelDetails det; det.deltaX = 0.0f; det.deltaY = 0.25f; det.isReversed = false; det.isSmooth = false; det.isInertial = false;
                for (int i = 0; i < 3; ++i) wd.mouseWheelMove (mk ({ 100.0f, 100.0f }), det);   // the mouse is far from the marker
            }
            if (shotGran && ! song.instruments.empty())   // (a synth: a sound in which everything on the screens moves)
            {
                const juce::ScopedLock sl (song.lock);
                auto& in = song.instruments[0];
                in.attack = 0.02f; in.decay = 0.25f; in.sustain = 0.6f; in.filtType = Instrument::LowPass; in.cutoff = 900.0f; in.reso = 0.55f; in.fltEnv = 0.35f; in.fltDecay = 0.8f;
                in.lfoShape = 0; in.lfoTarget = (Instrument::LfoTarget) 1; in.lfoRate = 3.1f; in.lfoDepth = 0.5f; in.lfo2Shape = 1; in.lfo2Target = (decltype (in.lfo2Target)) 0; in.lfo2Rate = 0.7f; in.lfo2Depth = 0.15f; in.wtPos = 0.3f; in.pitchEnv = 7.0f; in.pitchTime = 0.3f;
            }
            if (shotGran) sampleView.setInstrument (0);
            engine.prepareToPlay (512, 44100.0);
            wd.pollNow();   // (starts the watch)
            engine.previewNote (0, 0, 60);
            engine.previewNote (0, 0, 67);
            juce::AudioBuffer<float> buf (2, 512);
            for (int i = 0; i < 30; ++i) engine.getNextAudioBlock ({ &buf, 0, 512 });
            wd.pollNow();
        }
        if (args.contains ("--shot-sample-play"))   // dev: two notes of instrument 0 sound for the given milliseconds before the picture (the live screens)
        {
            auto& wd = sampleView.testWave();
            deviceManager.removeAudioCallback (&player);   // (the engine plays here, not in the sound card's thread)
            engine.prepareToPlay (512, 44100.0);
            wd.pollNow(); sampleView.testPollCards();   // (starts the watch)
            engine.previewNote (0, 0, 48);
            juce::AudioBuffer<float> buf (2, 512);
            const int blocks = juce::jmax (1, (int) (argValue ("--shot-sample-play").getIntValue() * 44.1 / 512.0));
            for (int i = 0; i < blocks; ++i) { engine.getNextAudioBlock ({ &buf, 0, 512 }); if (i == blocks / 3) engine.previewNote (0, 0, 55); }
            wd.pollNow(); wd.pollNow(); sampleView.testPollCards(); sampleView.testPollCards();
        }
        if (args.contains ("--shot-sample-layer")) sampleView.testRack().testClick (LayerRack::Card, argValue ("--shot-sample-layer").getIntValue());   // dev: the chosen layer
        if (args.contains ("--shot-sample-pic")) sampleView.testSetPicHeight (argValue ("--shot-sample-pic").getIntValue());   // dev: drag the picture strip to this height
        if (args.contains ("--shot-sample-rings") && ! song.instruments.empty())   // dev: some modulation on instrument 0 (LFO 1 and 2, the filter envelope, two matrix rows) to look at the rings
        {
            auto& m = song.instruments[0];
            m.lfoDepth = 0.5f; m.lfoTarget = Instrument::LfoFilter; m.lfo2Depth = 0.3f; m.lfo2Target = 0; m.fltEnv = 0.6f;
            m.mmSrc[0] = modsys::SrcLfo3; m.mmDst[0] = modsys::DstReso1; m.mmAmt[0] = 0.5f;
            m.mmSrc[1] = modsys::SrcEnv1; m.mmDst[1] = modsys::DstLevel; m.mmAmt[1] = -0.4f;
        }
        if (args.contains ("--shot-sample-keymod") && ! song.instruments.empty())   // dev (0.3.258): two matrix rows that move analog settings by their key (LFO 1 -> unison spread, LFO 2 -> detune)
        {
            auto& m = song.instruments[0];
            auto vaIdx = [] (const char* k) { const auto& t = vaKeys(); for (size_t i = 0; i < t.size(); ++i) if (juce::String (t[i].key) == k) return (int) i; return 0; };
            m.uniVoices = 4; m.uniSpread = 0.4f; m.uniDetune = 20.0f;
            m.mmSrc[2] = modsys::SrcLfo1; m.mmDst[2] = modsys::kDstVa + vaIdx ("us"); m.mmAmt[2] = 0.6f;
            m.mmSrc[3] = modsys::SrcLfo2; m.mmDst[3] = modsys::kDstVa + vaIdx ("ud"); m.mmAmt[3] = -0.4f;
        }
        if (args.contains ("--shot-sample-loopset") && ! song.instruments.empty())   // dev (0.3.215): "mode,crossfade ms,keep looping[,start,end]" of the loop of instrument 0
        {
            const auto t = juce::StringArray::fromTokens (argValue ("--shot-sample-loopset"), ",", "");
            auto& in = song.instruments[0];
            in.loopMode = juce::jlimit (0, 2, t[0].getIntValue()); in.loopXfade = (float) t[1].getDoubleValue(); in.loopInRel = t[2].getIntValue() != 0;
            if (t.size() >= 5) { in.loopStart = t[3].getIntValue(); in.loopEnd = t[4].getIntValue(); }
            sampleView.setInstrument (0);
        }
        if (args.contains ("--shot-sample-envset") && ! song.instruments.empty())   // dev (0.3.216): "attack,decay,sustain,release[,start ms,soft-note start ms,fine,choke,mono]" of instrument 0
        {
            const auto t = juce::StringArray::fromTokens (argValue ("--shot-sample-envset"), ",", "");
            auto& in = song.instruments[0];
            in.attack = (float) t[0].getDoubleValue(); in.decay = (float) t[1].getDoubleValue(); in.sustain = (float) t[2].getDoubleValue(); in.release = (float) t[3].getDoubleValue();
            if (t.size() >= 5) in.smpStart = (int) (t[4].getDoubleValue() * 0.001 * in.sampleRate);
            if (t.size() >= 6) in.smpVelStart = (float) t[5].getDoubleValue();
            if (t.size() >= 7) in.smpFine = (float) t[6].getDoubleValue();
            if (t.size() >= 8) in.chokeGroup = juce::jlimit (0, 4, t[7].getIntValue());
            if (t.size() >= 9) in.smpMono = t[8].getIntValue() != 0 ? 1 : 0;
            sampleView.setInstrument (0);
        }
        if (args.contains ("--shot-sample-notelen")) sampleView.testEnvView().noteLen = argValue ("--shot-sample-notelen").getDoubleValue();   // dev (0.3.216): how long the note picture holds the note
        if (args.contains ("--shot-sample-findpitch")) sampleView.findPitch();   // dev (0.3.216): Find pitch on the Envelope screen
        if (args.contains ("--shot-sample-slices"))   // dev (0.3.217): "method,option[,sensitivity %,min ms,each,fade ms,lit slice]" on the Slices screen
        {
            const auto t = juce::StringArray::fromTokens (argValue ("--shot-sample-slices"), ",", "");
            sampleView.testSlice (t[0].getIntValue(), t.size() >= 2 ? t[1].getIntValue() : -1, t.size() >= 3 ? (float) t[2].getDoubleValue() : -1.0f, t.size() >= 4 ? t[3].getDoubleValue() : 0.0);
            if (t.size() >= 5) sampleView.testSliceEach (t[4].getIntValue());
            if (t.size() >= 6) sampleView.testSliceFade (t[5].getDoubleValue());
            if (t.size() >= 7) sampleView.testLitSlice (t[6].getIntValue());
        }
        if (args.contains ("--shot-sample-screen")) sampleView.showScreen (argValue ("--shot-sample-screen").getIntValue());   // dev (0.3.215): a screen of the sample page (0 Edit, 1 Loop, 2 Envelope, 3 Slices)
        if (args.contains ("--shot-sample-sel"))   // dev (0.3.214): a selection "a,b" (samples): the selection bar and the status line
        {
            const auto ab = juce::StringArray::fromTokens (argValue ("--shot-sample-sel"), ",", "");
            sampleView.testWave().selectRange (ab[0].getIntValue(), ab[1].getIntValue());
        }
        if (args.contains ("--shot-sample-pop")) sampleView.testOpenPopout (argValue ("--shot-sample-pop").getIntValue());   // dev: the pop-out window of a screen (1 source, 2 filter, 3 envelope, 4 motion, 5 output)
        juce::PNGImageFormat png;
        juce::FileOutputStream out (juce::File (argValue ("--shot-sample")));
        if (out.openedOk()) { out.setPosition (0); out.truncate(); png.writeImageToStream (sampleView.createComponentSnapshot (sampleView.getLocalBounds()), out); }
    }
    if (args.contains ("--shot-inst")) // dev: render the instrument list (mixed kinds) at 760px wide
    {
        while (song.instruments.size() < 14) song.instruments.push_back (song.instruments.empty() ? Instrument() : song.instruments[0]);
        for (size_t i = 0; i < song.instruments.size(); ++i) { song.instruments[i].type = (Instrument::Type) (i % 3); song.instruments[i].name = "Instrument " + juce::String ((int) i); }
        if (args.contains ("--shot-owners")) for (size_t i = 0; i < song.instruments.size(); ++i) song.instruments[i].owner = i < 6 ? "Anna" : i < 10 ? "Ben" : "Carla";
        InstrumentList il (song);
        il.setBounds (0, 0, 760, 330);
        il.refresh (4);
        auto img = il.createComponentSnapshot (il.getLocalBounds());
        juce::PNGImageFormat png;
        juce::FileOutputStream out (juce::File (argValue ("--shot-inst")));
        if (out.openedOk()) { out.setPosition (0); out.truncate(); png.writeImageToStream (img, out); }
    }
    if (args.contains ("--gen-beat")) // dev: beat style index into tracks 0..3 of pattern 0
    {
        BeatParams bp;
        bp.style = argValue ("--gen-beat").getIntValue();
        bp.seed = 5;
        bp.swing = beatStyles()[(size_t) juce::jlimit (0, (int) beatStyles().size() - 1, bp.style)].swing;
        if (args.contains ("--mg-var")) bp.variety = argValue ("--mg-var").getFloatValue();
        if (args.contains ("--mg-cx")) bp.complexity = argValue ("--mg-cx").getFloatValue();
        if (args.contains ("--mg-den")) bp.density = argValue ("--mg-den").getFloatValue();
        if (args.contains ("--mg-rows") && ! song.patterns.empty()) song.patterns[0].resize (argValue ("--mg-rows").getIntValue());
        song.instruments.clear();
        if (args.contains ("--bg-bpm")) bp.bpm = argValue ("--bg-bpm").getFloatValue();
        bp.voices = args.contains ("--bg-voices") ? argValue ("--bg-voices").getIntValue() : 4;
        std::array<int, kBeatVoices> lanes { 0, 1, 2, 3, 4, 5 }, ins {};
        const char* srcs[kBeatVoices] = { "builtin:kick", "builtin:snare", "builtin:hat", "builtin:rim", "builtin:ohat", "builtin:clap" };
        const juce::String devKit = args.contains ("--bg-kit") ? ":" + argValue ("--bg-kit") : juce::String();
        for (int k = 0; k < kBeatVoices; ++k) { Instrument in; in.name = "d" + juce::String (k);
            in.loadSource (juce::String (srcs[k]) + devKit); song.instruments.push_back (std::move (in)); ins[(size_t) k] = k; song.tracks[k].inst = k; }
        if (! song.patterns.empty()) generateBeat (song.patterns[0], lanes, ins, song.lpb, song.ticks, bp);
    }
    if (args.contains ("--test-beatkit")) // dev: own drum samples in the beat generator: 808 kick = a test wav, 808 snare = a missing file; png + txt
    {
        const juce::File png (argValue ("--test-beatkit"));
        juce::Timer::callAfterDelay (800, [this, png]
        {
            const auto wav = png.getSiblingFile ("beatkit_test.wav");
            {
                wav.deleteFile();
                juce::AudioBuffer<float> b (1, 4410);
                for (int i = 0; i < 4410; ++i) b.setSample (0, i, 0.5f * std::sin ((float) i * 0.05f));
                juce::WavAudioFormat wf;
                if (auto os = wav.createOutputStream())
                    if (auto* w = wf.createWriterFor (os.get(), 44100.0, 1, 16, {}, 0)) { os.release(); std::unique_ptr<juce::AudioFormatWriter> wr (w); wr->writeFromAudioSampleBuffer (b, 0, 4410); }
            }
            auto& cfg = Config::get();
            const auto old0 = cfg.beatSamples[1][0], old1 = cfg.beatSamples[1][1];
            cfg.beatSamples[1][0] = wav.getFullPathName(); cfg.beatSamples[1][1] = "C:\\does\\not\\exist\\snare.wav";
            showBeatGenerator();
            juce::String log;
            if (auto* bd = dynamic_cast<BeatDialog*> (beatWin->getContentComponent()))
            {
                bd->devRun (3);   // 808
                bd->devRun (3);   // a second time: the instruments are reused, not added again
                if (png.getFileName().contains ("main")) bd->devHideSetup();
                for (size_t i = 0; i < song.instruments.size(); ++i)
                    log << "inst " << (int) i << ": " << song.instruments[i].name << " | " << song.instruments[i].source << " | " << song.instruments[i].sample.getNumSamples() << " samples\n";
                for (int t = 0; t < 4; ++t) log << "track " << t << " (" << song.tracks[t].name << ") plays inst " << song.tracks[t].inst << "\n";
                juce::PNGImageFormat pf;
                juce::FileOutputStream out (png);
                if (out.openedOk()) { out.setPosition (0); out.truncate(); pf.writeImageToStream (bd->createComponentSnapshot (bd->getLocalBounds()), out); }
            }
            cfg.beatSamples[1][0] = old0; cfg.beatSamples[1][1] = old1;
            png.withFileExtension ("txt").replaceWithText (log);
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        });
    }
    if (args.contains ("--test-poly")) { polyOnReady = juce::File (argValue ("--test-poly")); polyInst = args.contains ("--poly-inst") ? argValue ("--poly-inst").getIntValue() : 4; }
    if (args.contains ("--dump-shortcuts")) // dev: list every command with its key, flag keys that do not parse or are used twice
    {
        juce::String dump;
        std::map<juce::String, juce::String> seen;
        for (auto& e : Shortcuts::get().entries())
        {
            const auto d = Shortcuts::describe (e.key);
            dump << e.id << "|" << d << (e.key.isValid() || e.def.isValid() ? "" : "|unbound") << juce::newLine;
            if (e.key.isValid() && seen.count (d)) dump << "DUPLICATE " << d << " : " << seen[d] << " / " << e.id << juce::newLine;
            seen[d] = e.id;
            if (e.def.isValid() && e.def.getTextDescription().isEmpty()) dump << "BAD " << e.id << juce::newLine;
        }
        juce::File (argValue ("--dump-shortcuts")).replaceWithText (dump);
        juce::MessageManager::callAsync ([] { juce::JUCEApplication::getInstance()->quit(); });
    }
    if (args.contains ("--fx-selftest")) // dev: run built-in effect N over a sine in 512-sample blocks, log the difference
    {
        const int fxType = argValue ("--fx-selftest").getIntValue();
        auto proc = std::make_unique<EffectProcessor>();
        proc->prepare (44100.0);
        proc->setType (fxType);
        EffectSlot slot;
        resetSlot (slot, fxType);
        juce::String log;
        double ppq = 0.0, phase = 0.0, sumDiff = 0.0, sumIn = 0.0;
        hostTransport.playing.store (args.contains ("--fx-playing"));
        std::vector<float> l (512), r (512), dry (512);
        for (int blk = 0; blk < 400; ++blk)
        {
            for (int i = 0; i < 512; ++i) { phase += 220.0 / 44100.0 * (1.0 + 0.5 * std::sin (blk * 0.05)); dry[(size_t) i] = 0.5f * (float) std::sin (6.2831853 * phase); l[(size_t) i] = r[(size_t) i] = dry[(size_t) i]; }
            hostTransport.ppq.store (ppq);
            proc->process (slot.p, l.data(), r.data(), 512, 125.0);
            ppq += 512.0 / 44100.0 * 125.0 / 60.0;
            for (int i = 0; i < 512; ++i) { sumDiff += std::abs (l[(size_t) i] - dry[(size_t) i]); sumIn += std::abs (dry[(size_t) i]); }
            if (blk % 50 == 49) { log << "blk " << blk << " diff/in " << juce::String (sumDiff / sumIn, 3) << juce::newLine; sumDiff = sumIn = 0.0; }
        }
        juce::File ("C:/Users/bertv/Desktop/claude/tracker-daw/fxselftest.txt").replaceWithText (log);
    }
    if (args.contains ("--scan-test")) { scanTestOut = juce::File (argValue ("--scan-test")); plugins.startScan (args.contains ("--scan-all")); }
    if (args.contains ("--song") && juce::File (argValue ("--song")).existsAsFile())
        loadFile (juce::File (argValue ("--song")));
    else   // double-click / "Open with": Windows passes the song as a plain path, e.g.  M-Track3r.exe "C:\songs\x.tkr"
        for (auto tok : juce::StringArray::fromTokens (args, true))
        {
            const juce::File f (tok.unquoted());
            if (! tok.startsWith ("--") && f.existsAsFile() && (f.hasFileExtension ("tkr") || f.hasFileExtension ("xrns") || isModuleFile (f) || f.hasFileExtension ("mt2")))
            {
                loadFile (f);
                break;
            }
        }
    if (args.contains ("--play"))
        playSong();
    if (args.contains ("--save")) saveOnReady = juce::File (argValue ("--save")); // dev: write the song once plug-ins are loaded
    if (args.contains ("--shot-all")) shotAllOut = juce::File (argValue ("--shot-all")); // dev: whole window to a png
    if (args.contains ("--solo-tracks")) // dev: only these tracks sound (for a look at one part of a mix): --solo-tracks 0,1,2
    {
        const juce::ScopedLock sl (song.lock);
        for (const auto& t : juce::StringArray::fromTokens (argValue ("--solo-tracks"), ",", "")) { const int n = t.getIntValue(); if (n >= 0 && n < song.numTracks) song.tracks[n].solo = true; }
    }
    if (args.contains ("--export")) exportOnReady = juce::File (argValue ("--export")); // rendered by the timer once plug-ins are loaded
    if (args.contains ("--export-bits")) Config::get().exportBits = argValue ("--export-bits").getIntValue(); // dev: 16 / 24 / 32 (in memory only)
    if (args.contains ("--export-rate")) Config::get().exportRate = argValue ("--export-rate").getIntValue();
    if (args.contains ("--export-kbps")) Config::get().exportKbps = argValue ("--export-kbps").getIntValue();

    markCleanSoon(); // what the app starts with counts as saved
    if (args.contains ("--bench-engine")) // dev: offline render speed of the engine + cost of the background polls, written to the given file
    {
        const auto out = juce::File (argValue ("--bench-engine"));
        juce::MessageManager::callAsync ([out] { out.replaceWithText (runEngineBench()); juce::JUCEApplication::quit(); });
    }
    if (args.contains ("--audit-grooves")) // dev: generates every beat style and checks it: --audit-grooves <txt> [--verbose]
    {
        const auto out = juce::File (argValue ("--audit-grooves"));
        const bool verbose = args.contains ("--verbose");
        juce::MessageManager::callAsync ([out, verbose] { out.replaceWithText (runGrooveAudit (verbose)); juce::JUCEApplication::quit(); });
    }
    if (args.contains ("--drum-report")) // dev: every sound and kit of the drum synth rendered to WAV files in the given folder, with their measurements (0.3.271)
    {
        const auto dir = juce::File (argValue ("--drum-report"));
        juce::MessageManager::callAsync ([dir] { dir.createDirectory(); dir.getChildFile ("report.txt").replaceWithText (runDrumReport (dir)); juce::JUCEApplication::quit(); });
    }
    if (args.contains ("--drum-gain-gen")) // dev: the pad level of every drum sound for its target loudness (0.3.271)
    {
        const auto out = juce::File (argValue ("--drum-gain-gen"));
        juce::MessageManager::callAsync ([out] { out.replaceWithText (runDrumGainGen()); juce::JUCEApplication::quit(); });
    }
    if (args.contains ("--drum-kits-json")) // dev: every drum kit as a song instrument (JSON), to build songs with from outside (0.3.271)
    {
        const auto out = juce::File (argValue ("--drum-kits-json"));
        juce::MessageManager::callAsync ([out]
        {
            juce::Array<juce::var> list;
            for (int k = 0; k < (int) drum::kits().size(); ++k)
            {
                Instrument in = defaultSynth (8);
                drum::applyKit (in.dPads, k);
                in.name = drum::kits()[(size_t) k].name;
                list.add (Song::instrumentToVar (in, false));
            }
            out.replaceWithText (juce::JSON::toString (juce::var (list)));
            juce::JUCEApplication::quit();
        });
    }
    if (args.contains ("--test-drums")) // dev: self-test of the drum synth (0.3.271), written to the given file
    {
        const auto out = juce::File (argValue ("--test-drums"));
        juce::MessageManager::callAsync ([out] { out.replaceWithText (runDrumTests()); juce::JUCEApplication::quit(); });
    }
    if (args.contains ("--filter-report")) // dev: how the synth filters answer sine probes, resonance, loud inputs and fast sweeps (0.3.263), written to the given file
    {
        const auto out = juce::File (argValue ("--filter-report"));
        juce::MessageManager::callAsync ([out] { out.replaceWithText (runFilterReport()); juce::JUCEApplication::quit(); });
    }
    if (args.contains ("--va-gain-gen")) // dev: writes the loudness gains of the analog presets (AnalogGains.inc)
    {
        const auto out = juce::File (argValue ("--va-gain-gen"));
        juce::MessageManager::callAsync ([out] { out.replaceWithText (runVaGainGen()); juce::JUCEApplication::quit(); });
    }
    if (args.contains ("--syn-gain-gen")) // dev: writes the loudness gains of the factory presets of the other engines (SynthPresetGains.inc)
    {
        const auto out = juce::File (argValue ("--syn-gain-gen"));
        const auto only = args.contains ("--syn-preset") ? argValue ("--syn-preset") : juce::String();
        juce::MessageManager::callAsync ([out, only] { out.replaceWithText (runSynGainGen (only)); juce::JUCEApplication::quit(); });
    }
    if (args.contains ("--syn-render")) // dev: a factory preset of the synth rendered to a WAV file
    {
        const auto out = juce::File (argValue ("--syn-render"));
        const auto name = argValue ("--syn-preset");
        const int note = argValue ("--syn-note").getIntValue();
        const double hold = argValue ("--syn-secs").getDoubleValue();
        juce::MessageManager::callAsync ([out, name, note, hold] { const auto r = runSynRender (out, name, note, hold); out.withFileExtension ("txt").replaceWithText (r); juce::JUCEApplication::quit(); });
    }
    if (args.contains ("--test-analog")) // dev: self-test of the analog engine and its presets, written to the given file
    {
        const auto out = juce::File (argValue ("--test-analog"));
        juce::MessageManager::callAsync ([out] { out.replaceWithText (runAnalogTests() + runFilterTests()); juce::JUCEApplication::quit(); });
    }
    if (args.contains ("--test-visuals")) // dev: the Visual synth: its drawing on this graphics card, its windows and the full screen (report and pictures in the given folder)
    {
        juce::Timer::callAfterDelay (1500, [this, dir = juce::File (argValue ("--test-visuals")), filmArg = argValue ("--vis-film")]
        {
            loadDemo (true);
            auto pump = std::make_shared<VisualPump> (engine);
            auto test = std::make_shared<VisualSelfTest> (dir, [this]() -> VisualSynth& { return visualSynth(); },
                                                          [this, pump] (bool on)
                                                          {
                                                              if (on) { deviceManager.removeAudioCallback (&player); engine.prepareToPlay (490, 44100.0); engine.play (0, 0); pump->startTimerHz (30); }
                                                              else { pump->stopTimer(); engine.stop(); }
                                                          },
                                                          [] { juce::JUCEApplication::getInstance()->quit(); });
            for (auto& t : juce::StringArray::fromTokens (filmArg, ",", "")) if (t.containsOnly ("0123456789") && t.isNotEmpty()) test->film.add (t.getIntValue());
            test->start();
        });
    }
    if (args.contains ("--shot-visuals")) // dev: the Visual synth on the demo song (played without sound): the window, after 5 s also the full screen; quits after 11 s (for pictures of the real windows)
    {
        juce::Timer::callAfterDelay (1500, [this]
        {
            loadDemo (true);
            deviceManager.removeAudioCallback (&player); engine.prepareToPlay (490, 44100.0); engine.play (0, 0);
            auto pump = std::make_shared<VisualPump> (engine);
            pump->startTimerHz (30);
            visualSynth().showWindow();
            juce::Timer::callAfterDelay (5000, [this] { visualSynth().showFullScreen (0); });
            juce::Timer::callAfterDelay (9500, [this, pump] { pump->stopTimer(); engine.stop(); visuals.reset(); juce::JUCEApplication::getInstance()->quit(); });
        });
    }
    if (args.contains ("--shot-knobs")) // dev: the Visual synth window with the Scene A block open, its own settings turned (for a picture of the real window); quits after 10 s
    {
        juce::Timer::callAfterDelay (1500, [this]
        {
            loadDemo (true);
            deviceManager.removeAudioCallback (&player); engine.prepareToPlay (490, 44100.0); engine.play (0, 0);
            auto pump = std::make_shared<VisualPump> (engine);
            pump->startTimerHz (30);
            {
                const juce::ScopedLock sl (song.lock);
                song.visualRig.mode = 0;
                song.visual = visPreset (6, song.visual);
                song.visual.set (vpKnobA1, 0.78f); song.visual.set (vpKnobA2, 0.66f); song.visual.set (vpKnobA4, 0.85f);
            }
            visualSynth().showWindow();
            if (auto* w = visualSynth().getWindow()) w->getPanel().getRack().selectBlock (0);
            juce::Timer::callAfterDelay (8500, [this, pump] { pump->stopTimer(); engine.stop(); visuals.reset(); juce::JUCEApplication::getInstance()->quit(); });
        });
    }
    if (args.contains ("--test-camera-export")) // dev: a live take with a made-up picture in place of the camera (no camera is opened, no sound is heard); --stop-halfway: the take is stopped
    {
        juce::Timer::callAfterDelay (1500, [this, dir = juce::File (argValue ("--test-camera-export"))]
        {
            dir.createDirectory();
            auto plain = [] (juce::Colour c) { juce::Image i (juce::Image::ARGB, 640, 360, true, juce::SoftwareImageType()); juce::Graphics g (i); g.fillAll (c); g.setColour (juce::Colours::white); g.fillEllipse (260, 120, 120, 120); return i; };
            VisCamera::get().setTestImage (plain (juce::Colour (0xffc02020)));
            loadDemo (true);
            muteTakeMonitor = true;
            { const juce::ScopedLock sl (song.lock); song.visual.set (vpScene, (float) kVisCameraScene); song.visual.set (vpTrails, 0.0f); song.visualRig.mode = 0; }
            auto& vs = visualSynth();
            vs.showExport (false);
            auto* ex = vs.getExport();
            if (ex == nullptr) { juce::JUCEApplication::getInstance()->quit(); return; }
            ex->setBounds (juce::Desktop::getInstance().getDisplays().getTotalBounds (true).getRight() + 200, 60, 1240, 760);
            auto st = ex->getSettings();
            st.format = 0; st.fps = 30; st.quality = 0; st.part = 2; st.sound = true; st.text.on = false;
            st.file = dir.getChildFile ("take.mp4");
            ex->setSettings (st);
            auto grab = [ex, dir] (const juce::String& name)
            {
                auto& view = ex->getView();
                auto snap = ex->getContentComponent()->createComponentSnapshot (ex->getContentComponent()->getLocalBounds(), true, 1.0f);
                const auto r = ex->getContentComponent()->getLocalArea (&view, view.getLocalBounds()).toFloat();
                view.grab ([dir, name, snap, r] (juce::Image gl) mutable
                {
                    { juce::Graphics g (snap); g.drawImage (gl, r); }
                    juce::PNGImageFormat png;
                    const auto f = dir.getChildFile (name);
                    f.deleteFile();
                    if (auto out = f.createOutputStream()) png.writeImageToStream (snap, *out);
                });
            };
            const bool stopIt = juce::JUCEApplication::getCommandLineParameterArray().contains ("--stop-halfway");
            juce::Timer::callAfterDelay (1500, [this, ex, dir, plain, grab, stopIt]
            {
                const double t0 = juce::Time::getMillisecondCounterHiRes();
                ex->startExport ([this, dir, t0, stopIt] (bool ok, juce::String say)
                {
                    const double took = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
                    int w = 0, h = 0; std::vector<juce::uint8> first; double sec = 0; bool snd = false; juce::String err;
                    const bool back = ok && VideoEncoder::readBack (dir.getChildFile ("take.mp4"), w, h, first, sec, snd, err);
                    juce::int64 red = 0, green = 0;
                    for (size_t i = 0; i + 3 < first.size(); i += 4) { green += first[i + 1]; red += first[i + 2]; }
                    const bool right = stopIt ? ! ok && say == "Stopped" && ! dir.getChildFile ("take.mp4").existsAsFile()
                                              : back && snd && red > green * 2 && sec > 6.0 && took > sec + 2.5 && ! VisCamera::get().isOn();
                    dir.getChildFile ("take.txt").replaceWithText (juce::String (right ? "OK " : "FAIL ") + say + juce::newLine + "video " + juce::String (sec, 2) + " s, sound " + (snd ? "yes" : "no")
                                                                   + ", took " + juce::String (took, 2) + " s, first frame red " + juce::String (red / juce::jmax (1, w * h)) + " green " + juce::String (green / juce::jmax (1, w * h)) + " " + err);
                    juce::Timer::callAfterDelay (500, [this] { VisCamera::get().setTestImage ({}); visuals.reset(); juce::JUCEApplication::getInstance()->quit(); });
                });
                juce::Timer::callAfterDelay (1800, [grab] { grab ("take_countdown.png"); });
                juce::Timer::callAfterDelay (5500, [plain] { VisCamera::get().setTestImage (plain (juce::Colour (0xff20a040))); });   // (the picture changes during the take)
                juce::Timer::callAfterDelay (7500, [grab, ex, stopIt] { if (stopIt) ex->stopExport(); else grab ("take_recording.png"); });
            });
        });
    }
    if (args.contains ("--shot-victory")) // dev: the "Bitcrushed Victory" demo: the main window, the song page of the Visual synth and its picture in six sections (no sound,
    {                                     // the Visual synth window off the screen): main.png, visual_song.png, vis_N_<section>.png into the folder, then quits
        juce::Timer::callAfterDelay (1500, [this, dir = juce::File (argValue ("--shot-victory"))]
        {
            dir.createDirectory();
            loadDemo (7);
            juce::Timer::callAfterDelay (1200, [this, dir]
            {
                juce::PNGImageFormat png;
                const auto f = dir.getChildFile ("main.png"); f.deleteFile();
                if (auto out = f.createOutputStream()) png.writeImageToStream (createComponentSnapshot (getLocalBounds()), *out);
            });
            deviceManager.removeAudioCallback (&player); engine.prepareToPlay (490, 44100.0); engine.play (0, 0);
            auto pump = std::make_shared<VisualPump> (engine);
            pump->startTimerHz (30);
            auto& vs = visualSynth();
            vs.showWindow (false);
            auto* win = vs.getWindow();
            if (win == nullptr) { juce::JUCEApplication::getInstance()->quit(); return; }
            win->setBounds (juce::Desktop::getInstance().getDisplays().getTotalBounds (true).getRight() + 200, 40, 1500, 900);
            auto save = [dir] (const juce::String& name, juce::Image img)
            {
                juce::PNGImageFormat png;
                const auto f = dir.getChildFile (name); f.deleteFile();
                if (auto out = f.createOutputStream()) png.writeImageToStream (img, *out);
            };
            juce::Timer::callAfterDelay (1500, [w = win]
            {
                w->getPanel().setMode (1); w->getPanel().showPage (2);
                juce::Timer::callAfterDelay (300, [w] { w->getContentComponent()->createComponentSnapshot (w->getContentComponent()->getLocalBounds(), true, 0.25f); });
            });
            juce::Timer::callAfterDelay (8000, [w = win, save]
            {
                auto* c = w->getContentComponent(); auto* view = &w->getPanel().getView();
                auto snap = c->createComponentSnapshot (c->getLocalBounds(), true, 1.0f);
                const auto r = c->getLocalArea (view, view->getLocalBounds()).toFloat();
                view->grab ([save, snap, r] (juce::Image gl) mutable { { juce::Graphics g (snap); g.drawImage (gl, r); } save ("visual_song.png", snap); });
            });
            // the picture in every section and every look that takes turns in it (0.3.260): play from (order, row), look 2.5 seconds later
            static const std::pair<int, int> at0[] = { { 0, 0 }, { 0, 64 }, { 1, 0 }, { 1, 64 }, { 2, 0 }, { 2, 64 }, { 3, 0 }, { 3, 64 }, { 4, 0 }, { 4, 64 }, { 5, 0 }, { 5, 64 },
                                                       { 6, 0 }, { 6, 32 }, { 6, 64 }, { 6, 96 }, { 7, 0 }, { 7, 64 }, { 8, 0 }, { 8, 32 }, { 8, 64 }, { 8, 96 },
                                                       { 9, 0 }, { 9, 64 }, { 10, 0 }, { 10, 64 }, { 11, 0 }, { 12, 40 } };
            const int nShots = (int) std::size (at0);
            for (int i = 0; i < nShots; ++i)
            {
                const int at = 9000 + i * 4000;
                const int o = juce::jmin (at0[i].first, (int) song.order.size() - 1), row = at0[i].second;
                juce::Timer::callAfterDelay (at, [this, o, row] { engine.play (o, row); });
                juce::Timer::callAfterDelay (at + 2500, [this, w = win, save, i, o, row]
                {
                    const auto name = song.patterns[(size_t) song.order[(size_t) o]].name.replaceCharacter (' ', '_') + "_" + juce::String (row);
                    w->getPanel().getView().grab ([save, i, name] (juce::Image gl) { save ("vis_" + juce::String (i).paddedLeft ('0', 2) + "_" + name + ".png", gl); });
                });
            }
            juce::Timer::callAfterDelay (9000 + nShots * 4000 + 500, [this, pump] { pump->stopTimer(); engine.stop(); visuals.reset(); juce::JUCEApplication::getInstance()->quit(); });
        });
    }
    if (args.contains ("--shot-visual-pages")) // dev: the pages of the Visual synth one by one on the demo song (no sound), then the video export (a 4-bar loop into the folder);
    {                                            // the windows stay off the screen and do not take the focus; page_N.png and export.txt go into the folder
        juce::Timer::callAfterDelay (1500, [this, dir = juce::File (argValue ("--shot-visual-pages"))]
        {
            dir.createDirectory();
            loadDemo (true);
            deviceManager.removeAudioCallback (&player); engine.prepareToPlay (490, 44100.0); engine.play (0, 0);
            auto pump = std::make_shared<VisualPump> (engine);
            pump->startTimerHz (30);
            // something to see on every page
            {
                const juce::ScopedLock sl (song.lock);
                auto& r = song.visualRig;
                r.routes.push_back ({ kVisSrcBass, vpZoom, 0.35f, 0.0f, 220.0f, 0 });
                r.routes.push_back ({ kVisSrcHigh, vpGlow, 0.5f, 10.0f, 300.0f, 0 });
                r.routes.push_back ({ kVisSrcBar, vpPalette, 1.0f, 0.0f, 180.0f, 1 });
                r.routes.push_back ({ kVisSrcLfo1, vpHue, 0.25f, 0.0f, 180.0f, 0 });
                const auto map = VisSongMap::build (song);
                const int looks[] = { 3, 9, 14, 21, 5, 11 };
                const int ways[] = { 1, 2, 3, 6, 4, 5 };
                for (int i = 0; i < (int) map.blocks.size() && i < 6; ++i)
                {
                    VisSectionLook sl; sl.section = map.blocks[(size_t) i].name; sl.lookName = visPresetName (looks[i]); sl.look = visPreset (looks[i], song.visual);
                    sl.transition = ways[i]; sl.length = i % 3 + 1; sl.early = i % 2 == 0; sl.energy = 0.3f + 0.12f * (float) i;
                    if (r.sectionLook (sl.section) == nullptr) r.sections.push_back (sl);
                }
                r.text = { true, "Low Tide", "M-Track3r", 0, 2 };
            }
            auto& vs = visualSynth();
            vs.showWindow (false);
            auto* win = vs.getWindow();
            if (win == nullptr) { juce::JUCEApplication::getInstance()->quit(); return; }
            const int offX = juce::Desktop::getInstance().getDisplays().getTotalBounds (true).getRight() + 200;
            win->setBounds (offX, 40, 1500, 900);
            // a picture of the window's content with the OpenGL picture of its view on top
            auto mark = [dir] (int n, juce::Component* c, VisualView* view)
            {
                if (c == nullptr || view == nullptr) return;
                dir.getChildFile ("thumbs.txt").appendText ("page " + juce::String (n) + ": thumbnails waiting " + juce::String (VisThumbs::get().waiting()) + ", ready " + juce::String (VisThumbs::get().ready()) + juce::newLine);
                auto snap = c->createComponentSnapshot (c->getLocalBounds(), true, 1.0f);
                const auto r = c->getLocalArea (view, view->getLocalBounds()).toFloat();
                view->grab ([dir, n, snap, r] (juce::Image gl) mutable
                {
                    { juce::Graphics g (snap); g.drawImage (gl, r); }
                    juce::PNGImageFormat png;
                    const auto f = dir.getChildFile ("page_" + juce::String (n) + ".png");
                    f.deleteFile();
                    if (auto out = f.createOutputStream()) png.writeImageToStream (snap, *out);
                });
            };
            // 0 rack, 1 modulation, 2 song (follow), 3 presets, 4 live, 5 export window, 6 export running
            const int step = 3500;
            const int startAt[] = { 1500, 5000, 8500, 16000 }, liveAt = 23500;   // (the song and preset pages wait for their thumbnails)
            for (int p = 0; p < 4; ++p)
                juce::Timer::callAfterDelay (startAt[p], [this, p, mark]
                {
                    auto* w = visualSynth().getWindow(); if (w == nullptr) return;
                    if (p == 2) w->getPanel().setMode (1);
                    else if (p == 3) w->getPanel().setMode (0);
                    w->getPanel().showPage (p);
                    // (a window off the screen is never painted, so nothing asks for its thumbnails: one picture now does)
                    juce::Timer::callAfterDelay (300, [w] { w->getContentComponent()->createComponentSnapshot (w->getContentComponent()->getLocalBounds(), true, 0.25f); });
                    juce::Timer::callAfterDelay (p >= 2 ? 6500 : 2200, [w, p, mark] { mark (p, w->getContentComponent(), &w->getPanel().getView()); });
                });
            juce::Timer::callAfterDelay (liveAt, [this, mark]
            {
                auto* w = visualSynth().getWindow(); if (w == nullptr) return;
                w->getPanel().setMode (2);
                { const juce::ScopedLock sl (song.lock); song.visualRig.live.fader = 0.35f; }
                juce::Timer::callAfterDelay (300, [w] { w->getContentComponent()->createComponentSnapshot (w->getContentComponent()->getLocalBounds(), true, 0.25f); });
                juce::Timer::callAfterDelay (2200, [w, mark] { mark (4, w->getContentComponent(), &w->getPanel().getView()); });
            });
            // 7 - 11: the other tabs of the song page, the automation, the extra layers and the camera scene (not turned on)
            // 12, 13: the morph, in the rack (also in a small window) and on the presets page
            for (int n = 0; n < 8; ++n)
                juce::Timer::callAfterDelay (liveAt + step * (n + 1) + (n > 5 ? 4000 : 0), [this, mark, n]
                {
                    auto* w = visualSynth().getWindow(); if (w == nullptr) return;
                    auto& panel = w->getPanel();
                    auto& page = panel.getSongPage();
                    if (n < 3) { panel.setMode (1); panel.showPage (2); }
                    if (n == 0) { page.getBox().showTab (1); page.getBox().makeVariations(); }
                    else if (n == 1)
                    {
                        page.showView (1);
                        page.getBox().showTab (3);
                        page.getAutomation().addCurve (vpZoom);
                        const juce::ScopedLock sl (song.lock);
                        auto& l = song.visualRig.lanes.back();
                        l.points = { { 0.0, 0.2f }, { 24.0, 0.25f }, { 32.0, 0.7f }, { 64.0, 0.35f } };
                    }
                    else if (n == 2) { page.showView (0); page.getBox().showTab (2); }
                    else if (n >= 5)
                    {
                        auto& d = visualSynth().getDirector();
                        if (n == 5)
                        {
                            { const juce::ScopedLock sl (song.lock); song.visualRig.routes.clear(); }
                            visact::fadeTo (d, visPreset (6), 1, 0.5);
                            d.setMorphScene (18); d.live.morphBlend = 26; d.setMorph (0.46f);
                        }
                        if (n == 6) w->setBounds (w->getX(), 40, 1116, 720);
                        panel.showPage (n == 7 ? 3 : 0);
                        panel.getRack().selectBlock (vbMorph);
                        if (n == 7) w->setBounds (w->getX(), 40, 1500, 900);
                    }
                    else if (n == 4)
                    {
                        { const juce::ScopedLock sl (song.lock); song.visual.set (vpLayer2, 0.0f); song.visual.set (vpLayer3, 0.0f); song.visual.set (vpScene, (float) kVisCameraScene); }
                        panel.getRack().selectBlock (0);
                    }
                    else
                    {
                        panel.setMode (0); panel.showPage (0);
                        { const juce::ScopedLock sl (song.lock); song.visual.set (vpLayer2, 5.0f); song.visual.set (vpMask2, 1.0f); song.visual.set (vpLayer3, 19.0f); song.visual.set (vpMix3, 0.5f); song.visual.set (vpMask3, 2.0f); }
                        panel.getRack().selectBlock (1);
                    }
                    juce::Timer::callAfterDelay (300, [w] { w->getContentComponent()->createComponentSnapshot (w->getContentComponent()->getLocalBounds(), true, 0.25f); });
                    juce::Timer::callAfterDelay (n == 5 ? 6500 : 2600, [w, n, mark] { mark (7 + n, w->getContentComponent(), &w->getPanel().getView()); });
                });
            juce::Timer::callAfterDelay (liveAt + step * 9 + 4000, [this, mark, dir, pump, offX]
            {
                visualSynth().getDirector().stopMorph();
                if (auto* w = visualSynth().getWindow()) w->getPanel().setMode (0);
                { const juce::ScopedLock sl (song.lock); song.visual.set (vpScene, 0.0f); song.visualRig.mode = 0; }   // (not the camera: that would be a live take)
                visualSynth().showExport (false);
                auto* ex = visualSynth().getExport();
                if (ex == nullptr) return;
                ex->setBounds (offX, 60, 1240, 760);
                auto s = ex->getSettings();
                s.format = 0; s.fps = 30; s.quality = 0; s.part = 2; s.sound = true;
                s.text = { true, "Low Tide", "M-Track3r", 1, 2 };
                s.file = dir.getChildFile ("export_test.mp4");
                ex->setSettings (s);
                juce::Timer::callAfterDelay (2500, [this, ex, mark, dir, pump]
                {
                    mark (5, ex->getContentComponent(), &ex->getView());
                    juce::Timer::callAfterDelay (1500, [this, ex, mark, dir, pump]
                    {
                        const double t0 = juce::Time::getMillisecondCounterHiRes();
                        ex->startExport ([this, dir, pump, t0] (bool ok, juce::String say)
                        {
                            const auto f = dir.getChildFile ("export_test.mp4");
                            int w = 0, h = 0; std::vector<juce::uint8> first; double sec = 0; bool snd = false; juce::String err;
                            const bool back = ok && VideoEncoder::readBack (f, w, h, first, sec, snd, err);
                            dir.getChildFile ("export.txt").replaceWithText (juce::String (ok ? "OK " : "FAIL ") + say + juce::newLine + "read back: " + (back ? "yes" : "no " + err) + " " + juce::String (w) + " x "
                                                                           + juce::String (h) + ", " + juce::String (sec, 2) + " s, sound " + (snd ? "yes" : "no") + ", "
                                                                           + juce::String (f.getSize() / 1024) + " KB, in " + juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, 1) + " s");
                            juce::Timer::callAfterDelay (1500, [this, pump] { pump->stopTimer(); engine.stop(); visuals.reset(); juce::JUCEApplication::getInstance()->quit(); });
                        });
                        juce::Timer::callAfterDelay (1100, [ex, mark] { mark (6, ex->getContentComponent(), &ex->getView()); });
                    });
                });
            });
        });
    }
    if (args.contains ("--test-session")) // dev: self-test of the session view's engine and song side, written to the given file
    {
        const auto out = juce::File (argValue ("--test-session"));
        juce::MessageManager::callAsync ([out] { out.replaceWithText (runSessionTests()); juce::JUCEApplication::quit(); });
    }
    if (args.contains ("--shot-spectral")) // dev: pictures of the Spectral panels while a tone plays through the effect, into the given folder
    {
        const auto out = juce::File (argValue ("--shot-spectral"));
        juce::MessageManager::callAsync ([out] { shotSpectral (out); juce::JUCEApplication::quit(); });
    }
    if (args.contains ("--test-security")) // dev: what a damaged or hostile song file / peer can and cannot make the program do (0.3.262; also part of --test-features)
    {
        const auto out = juce::File (argValue ("--test-security"));
        juce::MessageManager::callAsync ([this, out] { out.replaceWithText (runSecurityTests()); juce::JUCEApplication::quit(); });
    }
    if (args.contains ("--ask-version")) // dev: what the server really answers to Help > Check for a new version, written to a file
    {
        versionCheck = std::make_unique<UpdateCheck>();
        versionCheck->ask ([out = juce::File (argValue ("--ask-version"))] (UpdateCheck::Result r) { out.replaceWithText ("status " + juce::String (r.status) + " reached " + juce::String ((int) r.reached) + " version " + r.version + " page " + r.page + juce::newLine); juce::JUCEApplication::quit(); });
    }
    if (args.contains ("--shot-new")) // dev: the pictures of the manual that came with 0.3.267 only
    {
        juce::Timer::callAfterDelay (1500, [this, dir = juce::File (argValue ("--shot-new"))]
        {
            Config::get().scheme = "Aurora"; Config::get().patternBg = 0; Config::get().chordColour = 0; applyConfig();   // (in memory only)
            loadDemo (2); if (auto* w = getTopLevelComponent()) w->setSize (2048, 1104); setSize (2048, 1073);
            newShots (dir); juce::JUCEApplication::quit();
        });
    }
    if (args.contains ("--shot-work")) // dev: the pictures of the manual that came with 0.3.266 only
    {
        juce::Timer::callAfterDelay (1500, [this, dir = juce::File (argValue ("--shot-work"))]
        {
            Config::get().scheme = "Aurora"; Config::get().patternBg = 0; Config::get().chordColour = 0; applyConfig();   // (in memory only)
            loadDemo (2); if (auto* w = getTopLevelComponent()) w->setSize (2048, 1104); setSize (2048, 1073);
            workShots (dir); juce::JUCEApplication::quit();
        });
    }
    if (args.contains ("--test-work")) // dev: self-test of 0.3.266: the lane view, the tracks, MIDI, clips on the tempo, recording (also part of --test-features)
    {
        const auto out = juce::File (argValue ("--test-work"));
        juce::Timer::callAfterDelay (2000, [this, out] { out.replaceWithText (ftWork() + workTests()); juce::JUCEApplication::quit(); });
    }
    if (args.contains ("--test-keypress")) // dev: self-test of the pressure of a Hall-effect keyboard, without one (0.3.269; also part of --test-features)
    {
        const auto out = juce::File (argValue ("--test-keypress"));
        juce::Timer::callAfterDelay (1500, [this, out] { out.replaceWithText (ftKeyPress() + keyPressureTests()); juce::JUCEApplication::quit(); });
    }
    if (args.contains ("--try-keypress")) // dev: somebody plays the real keyboard (the settings are changed in memory only)
    {
        juce::Timer::callAfterDelay (2000, [this, out = juce::File (argValue ("--try-keypress"))]
        {
            auto& cfg = Config::get(); const int k0 = cfg.keyPress; const bool s0 = cfg.keyStrike, j0 = cfg.keyjazz;
            cfg.keyPress = 1; cfg.keyStrike = true; cfg.keyjazz = true; keyReader.testLog = true; keyReader.testLooks.reserve (400000); loadDemo (2); grid.setEditMode (false); grid.currentInst = 6; grid.cursorTrack = 8; keyReader.start(); keyTick.startTimer (5);
            auto* t = new KeyTry(); auto* w = new juce::DialogWindow ("M-Track3r", cfg.theme().card, false, true); w->setUsingNativeTitleBar (true); w->setContentOwned (t, true); w->centreWithSize (t->getWidth(), t->getHeight());
            w->setAlwaysOnTop (true); w->setVisible (true); w->toFront (true); t->grabKeyboardFocus();
            auto strike = grid.onKeyStrike;
            grid.onKeyStrike = [t, strike] (int code) { const double a = juce::Time::getMillisecondCounterHiRes(); const int v = strike (code); t->struck (code, v, juce::Time::getMillisecondCounterHiRes() - a); return v; };
            t->onKey = [this] (const juce::KeyPress& k) { return grid.auditionKey (k.getKeyCode(), k.getTextCharacter()); };
            struct Watch : juce::Timer { MainComponent& m; KeyTry* t; Watch (MainComponent& o, KeyTry* k) : m (o), t (k) { startTimer (5); } void timerCallback() override { for (auto& h : m.keyTouches) t->pressure (h.code, h.value); } };
            auto watch = std::make_shared<std::unique_ptr<Watch>> (std::make_unique<Watch> (*this, t)); auto ended = std::make_shared<bool> (false);
            auto done = [this, t, w, watch, ended, out, k0, s0, j0, strike]
            {
                if (*ended) return; *ended = true;
                watch->reset(); out.replaceWithText (t->report()); grid.onKeyStrike = strike; keyTick.stopTimer(); keyReader.stop();
                juce::String looks; for (auto& l : keyReader.testLooks) looks << juce::String (l.ms, 2) << " " << l.row << " " << l.col << " " << l.depth << "\n"; out.withFileExtension ("looks").replaceWithText (looks);
                auto& c = Config::get(); c.keyPress = k0; c.keyStrike = s0; c.keyjazz = j0; w->setVisible (false); juce::JUCEApplication::quit();
            };
            t->onDone = done; juce::Timer::callAfterDelay (270000, done);
        });
    }
    if (args.contains ("--shot-keypress")) // dev: the Key pressure page of the configuration, as the manual shows it
    {
        juce::Timer::callAfterDelay (1500, [this, f = juce::File (argValue ("--shot-keypress"))]
        {
            juce::PNGImageFormat png; f.deleteFile(); juce::FileOutputStream os (f); if (os.openedOk()) png.writeImageToStream (keyPressurePicture(), os);
            juce::JUCEApplication::quit();
        });
    }
    if (args.contains ("--test-keyboard")) // dev: the real keyboard, when it is on its cable
    {
        const auto out = juce::File (argValue ("--test-keyboard"));
        juce::MessageManager::callAsync ([out] { keyboardReport (out); juce::JUCEApplication::quit(); });
    }
    if (args.contains ("--test-decks")) // dev: self-test of the two decks (0.3.267; also part of --test-features)
    {
        const auto out = juce::File (argValue ("--test-decks"));
        juce::MessageManager::callAsync ([out] { out.replaceWithText (ftDecks()); juce::JUCEApplication::quit(); });
    }
    if (args.contains ("--test-voice")) // dev: self-test of the live voice (0.3.267; also part of --test-features)
    {
        const auto out = juce::File (argValue ("--test-voice"));
        juce::MessageManager::callAsync ([out] { out.replaceWithText (ftVoice()); juce::JUCEApplication::quit(); });
    }
    if (args.contains ("--test-modules")) // dev: self-test of the import of .mod, .xm and .it (0.3.267; also part of --test-features)
    {
        const auto o = juce::File (argValue ("--test-modules"));
        juce::MessageManager::callAsync ([o] { o.replaceWithText (ftModules()); juce::JUCEApplication::quit(); });
    }
    if (args.contains ("--test-hq")) // dev: self-test of the new sound, audio clips, the meter, side chains and undo (0.3.264; also part of --test-features)
    {
        const auto out = juce::File (argValue ("--test-hq"));
        juce::Timer::callAfterDelay (3000, [this, out]
        {
            auto text = ftHq();
            a11y::nameEverything();   // every control of the main window and the synth page has a name a screen reader can say
            juce::StringArray bare; int all = 0;
            std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
            {
                const bool ctl = dynamic_cast<juce::Button*> (&c) != nullptr || dynamic_cast<juce::Slider*> (&c) != nullptr || dynamic_cast<juce::ComboBox*> (&c) != nullptr;
                if (ctl) { ++all; auto* b = dynamic_cast<juce::Button*> (&c); if (c.getTitle().isEmpty() && (b == nullptr || ! a11y::wordy (b->getButtonText()))) bare.add (juce::String (typeid (c).name()).fromLastOccurrenceOf ("::", false, false) + " in " + (c.getParentComponent() != nullptr ? juce::String (typeid (*c.getParentComponent()).name()).fromLastOccurrenceOf ("::", false, false) : juce::String())); }
                for (auto* k : c.getChildren()) walk (*k);
            };
            a11y::nameAll (*this); a11y::nameAll (sampleView); walk (*this); walk (sampleView);
            text << "hq: names for screen readers: " << (bare.size() * 20 <= all ? "OK" : "FAIL") << " (" << all - bare.size() << " of " << all << " controls have one" << (bare.isEmpty() ? juce::String() : "; without: " + bare.joinIntoString (", ").substring (0, 900)) << ")" << juce::newLine;
            text << "hq: the spoken cursor: " << (grid.spokenCursor().contains ("row ") ? "OK" : "FAIL") << " (" << grid.spokenCursor() << ")" << juce::newLine;
            out.replaceWithText (text); juce::JUCEApplication::quit();
        });
    }
    if (args.contains ("--test-scan-clap")) // dev: the plug-in scan as the program does it, of the CLAP folders only and with a list of its own (0.3.265)
    {
        const auto out = juce::File (argValue ("--test-scan-clap"));
        juce::Timer::callAfterDelay (1000, [out]
        {
            PluginHost::otherListFile() = out.withFileExtension ("xml"); PluginHost::otherListFile().deleteFile();
            static juce::String a = Config::get().vst2Paths, b = Config::get().vst3Paths; Config::get().vst2Paths = Config::get().vst3Paths = {};
            static auto host = std::make_unique<PluginHost>();
            for (auto* kind : { "VST", "VST3", "CLAP" })   // three that were found before: the VSTs stay (no folder is set for them), the CLAP (from a folder that is not set) goes
            { juce::PluginDescription d; d.name = juce::String ("Earlier ") + kind; d.pluginFormatName = kind; d.fileOrIdentifier = juce::String ("D:\\Before\\x.") + kind; d.uniqueId = 5; host->getList().addType (d); }
            host->startScan (juce::JUCEApplication::getCommandLineParameterArray().contains ("--rescan-all"));
            struct Wait : juce::Timer { juce::File out; int n = 0; void timerCallback() override
            {
                if (host->isScanning() && ++n < 900) return;
                stopTimer(); Config::get().vst2Paths = a; Config::get().vst3Paths = b;
                juce::String t = host->getStatus() + "\n";
                for (auto& d : host->getList().getTypes()) t << d.pluginFormatName << " | " << d.name << " | " << d.manufacturerName << " | " << autoPluginCategory (d) << " | " << (d.isInstrument ? "instrument" : "effect") << "\n";
                out.replaceWithText (t); host.reset(); juce::JUCEApplication::quit();
            } };
            static Wait w; w.out = out; w.startTimer (200);
        });
    }
    if (args.contains ("--test-clap")) // dev: self-test of the CLAP host, and of the .clap files named after it (0.3.265; the first part is also in --test-features)
    {
        const auto words = juce::JUCEApplication::getCommandLineParameterArray();
        const auto out = juce::File (words[words.indexOf ("--test-clap") + 1].unquoted());
        juce::StringArray files; for (const auto& a : words) if (a.unquoted().endsWithIgnoreCase (".clap") || a.unquoted().endsWithIgnoreCase (".vst3")) files.add (a.unquoted());   // (a .vst3: the same song test, to compare with)
        juce::Timer::callAfterDelay (1500, [this, out, files] { juce::MessageManager::callAsync ([this, out, files]   // (not from a timer: the test of a window lets messages through, timers too)
        {
            static bool once = false; if (once) return; once = true;
            auto text = ftClap(); out.replaceWithText (text);
            for (const auto& f : files) { if (f.endsWithIgnoreCase (".clap")) text << clapTryFile (juce::File (f)); out.replaceWithText (text + (f == files[files.size() - 1] ? "done\n" : "")); }
            if (files.isEmpty()) { juce::JUCEApplication::quit(); return; }
            // the way a song goes: found in the list by what it is (a path from elsewhere is not used), made by the plug-in host, played by the engine, its sound kept
            const bool vst3 = files[0].endsWithIgnoreCase (".vst3");
            juce::OwnedArray<juce::PluginDescription> found; if (vst3) { juce::VST3PluginFormat fmt; fmt.findAllTypesForFile (found, files[0]); } else { clapfmt::Format fmt; fmt.findAllTypesForFile (found, files[0]); }
            if (found.isEmpty()) { juce::JUCEApplication::quit(); return; }
            PluginRef r; r.name = found[0]->name; r.desc = descToXml (*found[0]).replace (juce::File (files[0]).getParentDirectory().getFullPathName(), "D:\\Elsewhere");
            PluginRef early = r; const bool unknown = ! resolveLocalPlugin (early) || ! plugins.getList().getTypes().isEmpty();
            plugins.getList().addType (*found[0]);   // (in memory only)
            const bool here = resolveLocalPlugin (r) && pluginFormatName (r) == (vst3 ? "VST3" : "CLAP") && pluginFilePath (r).equalsIgnoreCase (files[0]);
            text << "in a song: found by name and id " << (unknown && here ? "ok" : "FAIL") << "\n"; out.replaceWithText (text);
            juce::PluginDescription d; if (auto x = juce::parseXML (r.desc)) d.loadFromXml (*x);
            plugins.createInstance (d, [this, out, text] (std::unique_ptr<juce::AudioPluginInstance> p, const juce::String& err) mutable
            {
                if (p == nullptr) { out.replaceWithText (text + "  not made: " + err + "  FAIL\n"); juce::JUCEApplication::quit(); return; }
                auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 64, 1); s.hqSound = true;
                const bool inst = p->getPluginDescription().isInstrument; const auto name = p->getName();
                if (inst) { Instrument pi; pi.type = Instrument::Plugin; pi.name = name; s.instruments.push_back (pi); s.tracks[0].inst = (int) s.instruments.size() - 1; s.patterns[0].at (0, 0) = { 60, s.tracks[0].inst, kNone, 0, 0 }; }
                else { Instrument a = defaultSynth (0); a.gain = 0.5f; s.instruments.push_back (a); s.tracks[0].inst = (int) s.instruments.size() - 1; s.patterns[0].at (0, 0) = { 60, s.tracks[0].inst, kNone, 0, 0 }; s.tracks[0].fx[0].type = kPluginFx; }
                auto e = std::make_unique<Engine> (s); e->prepareToPlay (512, 44100.0);
                if (inst) e->setInstrumentPlugin (s.tracks[0].inst, std::move (p)); else e->setFxPlugin (0, 0, std::move (p));
                juce::AudioBuffer<float> b (2, 512); float peak = 0; int round = 0, calls = 0;
                for (; round < 6 && peak < 0.001f; ++round)   // (some need a moment before they sound: again, in real time)
                {
                    e->play (0, 0);
                    for (int k = 0; k < 150; ++k) { b.clear(); juce::AudioSourceChannelInfo in (&b, 0, 512); e->getNextAudioBlock (in); peak = juce::jmax (peak, b.getMagnitude (0, 512));
                        if (round > 0) { juce::Thread::sleep (11); if (auto* c = dynamic_cast<clapfmt::Instance*> (inst ? e->getInstrumentPlugin (s.tracks[0].inst) : e->getFxPlugin (0, 0))) { c->houseKeeping(); ++calls; } } }
                    e->stop();
                }
                for (int again = 0; again < 2; ++again)   // the first 0.13 s of a warm plug-in, in real time
                {
                    e->play (0, 0); float f0 = 0;
                    for (int k = 0; k < 150; ++k) { b.clear(); juce::AudioSourceChannelInfo in (&b, 0, 512); e->getNextAudioBlock (in); if (k < 12) f0 = juce::jmax (f0, b.getMagnitude (0, 512)); juce::Thread::sleep (11); }
                    e->stop(); text << "  played again: first 0.13 s " << juce::String (f0, 3) << "\n";
                }
                // an export: switched off and on again at another rate, and rendered at once, faster than real time
                e->prepareToPlay (512, 48000.0); e->play (0, 0); float fast = 0, first = 0;
                for (int k = 0; k < 150; ++k) { b.clear(); juce::AudioSourceChannelInfo in (&b, 0, 512); e->getNextAudioBlock (in); fast = juce::jmax (fast, b.getMagnitude (0, 512)); if (k == 11) first = fast; }
                text << "  sounded in round " << round << "; exported right after: peak " << juce::String (fast, 3) << " (first 0.13 s " << juce::String (first, 3) << ") " << (fast > 0.001f ? "ok" : "FAIL") << "\n";
                e->play (0, 0); float twice = 0; for (int k = 0; k < 12; ++k) { b.clear(); juce::AudioSourceChannelInfo in (&b, 0, 512); e->getNextAudioBlock (in); twice = juce::jmax (twice, b.getMagnitude (0, 512)); }
                text << "  fast once more, without switching off: first 0.13 s " << juce::String (twice, 3) << "\n";
                auto* live = inst ? e->getInstrumentPlugin (s.tracks[0].inst) : e->getFxPlugin (0, 0);
                juce::MemoryBlock st; if (live != nullptr) live->getStateInformation (st);
                text << "  " << name << " played by the engine: peak " << juce::String (peak, 3) << ", state " << (int) st.getSize() << " bytes " << (peak > 0.001f && st.getSize() > 0 ? "ok" : "FAIL") << "\n";
                e.reset(); out.replaceWithText (text + "done\n"); juce::JUCEApplication::quit();
            });
        }); });
    }
    if (args.contains ("--test-spectral")) // dev: self-test of the Spectral effect only (0.3.260; also part of --test-features)
    {
        const auto out = juce::File (argValue ("--test-spectral"));
        juce::MessageManager::callAsync ([out] { out.replaceWithText (ftSpectral()); juce::JUCEApplication::quit(); });
    }
    if (args.contains ("--test-features")) // dev: self-test of triggers / morph / history / slicer / modulation / live mode
    {
        const auto out = juce::File (argValue ("--test-features"));
        juce::MessageManager::callAsync ([this, out]
        {
            auto text = runFeatureTests();
            text << runToolsTests();
            text << runStressTests();
            text << runAnalogTests();
            text << runSessionTests();
            text << runVisualLogicTests();
            loadDemo (true);
            for (int mode = 0; mode < 4; ++mode)
            {
                ResampleOptions ro; ro.wholeSong = mode == 1; ro.onlyTrack = mode == 2; ro.loop = mode == 3; ro.tail = 1.0f;
                juce::String m;
                const int idx = resampleToInstrument (ro, m);
                text << "resample mode " << mode << ": " << m;
                if (idx >= 0)
                {
                    const auto& in = song.instruments[(size_t) idx];
                    text << " | frames " << in.sample.getNumSamples() << " loop " << in.loopStart << "-" << in.loopEnd << " peak " << juce::String (in.sample.getMagnitude (0, in.sample.getNumSamples()), 2);
                }
                text << "\n";
            }
            {   // 0.3.157: Stretch rendered to a sample instrument: the track as it arrives at the effect, the mix, and an existing sample
                juce::StringArray bad;
                int lead = 0; for (int t = 0; t < song.numTracks; ++t) if (song.leaderOf (t) == t && ! song.tracks[t].mute) { lead = t; break; }
                const EffectSlot keep = song.tracks[lead].fx[7], keepM = song.masterFx[7];
                { const juce::ScopedLock sl (song.lock); resetSlot (song.tracks[lead].fx[7], kFxStretch); song.tracks[lead].fx[7].p[0] = 4.0f; resetSlot (song.masterFx[7], kFxStretch); song.masterFx[7].p[0] = 2.0f; }
                const double patSec = song.patterns[(size_t) song.order[0]].numRows * 60.0 / song.bpm / song.lpb;
                auto check = [&] (int track, int source, double factor, const char* what)
                {
                    juce::String m;
                    const int idx = stretchToInstrument (track, 7, source, m);
                    if (idx < 0) { bad.add (juce::String (what) + ": " + m); return -1; }
                    const auto& in = song.instruments[(size_t) idx];
                    const double secs = in.sample.getNumSamples() / in.sampleRate;
                    if (in.type != Instrument::Sampler || secs < factor * patSec * 0.95 || std::abs (in.sample.getMagnitude (0, in.sample.getNumSamples()) - 0.95f) > 0.01f) bad.add (juce::String (what) + ": " + juce::String (secs, 2) + " s");
                    return idx;
                };
                const int a = check (lead, 1, 4.0, "track pattern");
                check (-1, 1, 2.0, "mix pattern");
                if (a >= 0) check (lead, 10 + a, 4.0, "sample of an instrument");   // (its sample is 4 patterns long, stretched 4 times again)
                { const juce::ScopedLock sl (song.lock); for (int k = 0; k < kNumFxSlots; ++k) if (song.tracks[lead].fx[k].bypass && k != 7) bad.add ("a slot stayed bypassed"); if (song.tracks[lead].fx[7].bypass || song.masterFx[7].bypass) bad.add ("the stretch slot stayed bypassed"); song.tracks[lead].fx[7] = keep; song.masterFx[7] = keepM; }
                juce::String m; if (stretchToInstrument (lead, 7, 1, m) >= 0) bad.add ("rendered from a slot without the effect");
                text << "stretch to a sample instrument" << (bad.isEmpty() ? " - ok" : " - " + bad.joinIntoString ("; ") + "  FAIL") << "\n";
            }
            {   // 0.3.160: every built-in effect has such a window
                juce::StringArray bad;
                std::vector<int> leads; for (int t = 0; t < song.numTracks; ++t) if (song.leaderOf (t) == t) leads.push_back (t);
                const int tr = leads[1];
                const EffectSlot keep6 = song.tracks[tr].fx[6], keep7 = song.tracks[tr].fx[7];
                auto shown = [this] { std::vector<EffectWindow*> v; for (auto* w : fxWindows) if (w->isVisible()) v.push_back (w); return v; };
                for (auto* w : fxWindows) w->dismiss();
                { const juce::ScopedLock sl (song.lock); song.tracks[tr].fx[6] = EffectSlot {}; song.tracks[tr].fx[7] = EffectSlot {}; }
                showView (View::Mixer);
                juce::Point<int> place;
                for (int ty = 1; ty < kNumEffects; ++ty)
                {
                    const juce::String name (effectDef (ty).name);
                    mixer.devPick (1, 7, 100 + ty);
                    const auto v = shown();
                    if (v.size() != 1) { bad.add (name + ": " + juce::String ((int) v.size()) + " windows"); continue; }
                    auto* w = v[0];
                    auto& ed = w->getEditor();
                    w->testTick();
                    if (! w->isVisible() || ed.getType() != ty || ! w->getName().startsWith (name)) bad.add (name + ": not its window");
                    if (ty == kFxHalftime ? ed.getHalftimePanel() == nullptr : ed.getPanel() == nullptr || ed.getHalftimePanel() != nullptr) bad.add (name + ": controls missing");
                    if (ty > 1 && (w->getX() != place.x || w->getY() > place.y + 2)) bad.add (name + ": another effect in the slot moved the window");   // (up only, when a taller one needs the room)
                    place = w->getPosition();
                    if (const auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (w->getScreenBounds())) if (! d->userArea.contains (w->getScreenBounds())) bad.add (name + ": off the screen");
                    if (ed.numSliders() > 0)
                    {
                        const float top = ed.testSliderMax (0);
                        { const juce::ScopedLock sl (song.lock); song.tracks[tr].fx[7].p[0] = top; }
                        w->testTick();
                        if (std::abs (ed.testSlider (0) - top) > 0.001f * juce::jmax (1.0f, std::abs (top))) bad.add (name + ": the slider does not follow");
                        const float def = effectDef (ty).params[0].def;
                        ed.testSetSlider (0, def);
                        if (std::abs (song.tracks[tr].fx[7].p[0] - def) > 0.001f * juce::jmax (1.0f, std::abs (def))) bad.add (name + ": the slider does not write");
                    }
                    showView (View::Pattern); showView (View::Mixer); w->testTick();
                    if (! w->isVisible()) bad.add (name + ": closed by working on");
                }
                mixer.devPick (1, 6, 100 + 1);
                {
                    const auto v = shown();
                    if (v.size() != 2) bad.add ("two slots: " + juce::String ((int) v.size()) + " windows");
                    else if (std::abs (v[0]->getX() - v[1]->getX()) < 28 && std::abs (v[0]->getY() - v[1]->getY()) < 30) bad.add ("two windows on top of each other");
                }
                mixer.devPick (1, 6, 100); mixer.devPick (1, 7, 100);   // (empty)
                for (auto* w : shown()) w->testTick();
                if (! shown().empty()) bad.add ("did not close when the slots were emptied");
                {
                    const EffectSlot keepR = song.racks[0].fx[0];
                    FxRack rackSlots (song, rackAddr (0), [] (int, int) {}, {});
                    rackSlots.pick (0, 100 + 3);
                    const auto v = shown();
                    if (v.size() != 1 || v[0]->getEditor().getTrack() != rackAddr (0)) bad.add ("an effect of an FX rack has no window");
                    for (auto* w : v) w->dismiss();
                    const juce::ScopedLock sl (song.lock); song.racks[0].fx[0] = keepR;
                }
                { const juce::ScopedLock sl (song.lock); song.tracks[tr].fx[6] = keep6; song.tracks[tr].fx[7] = keep7; }
                text << "effect editor windows (all " << (kNumEffects - 1) << " effects, one per slot, rack too)" << (bad.isEmpty() ? " - ok" : " - " + bad.joinIntoString ("; ") + "  FAIL") << "\n";
            }
            {   // 0.3.159: the Stretch editor of a mixer slot is a window that stays open and follows its slot
                juce::StringArray bad;
                std::vector<int> leads; for (int t = 0; t < song.numTracks; ++t) if (song.leaderOf (t) == t) leads.push_back (t);
                const int t0 = leads[0], t1 = leads[1];
                std::vector<EffectSlot> keep; for (int t = 0; t < kMaxTracks; ++t) keep.push_back (song.tracks[t].fx[7]);
                { const juce::ScopedLock sl (song.lock); for (int t : leads) song.tracks[t].fx[7] = EffectSlot {}; }
                auto open = [this] { int n = 0; EffectWindow* last = nullptr; for (auto* w : fxWindows) if (w->isVisible()) { ++n; last = w; } return std::make_pair (n, last); };
                showView (View::Mixer);
                mixer.devPick (1, 7, 100 + kFxStretch);
                auto* w = open().second;
                if (open().first != 1 || w == nullptr) bad.add ("choosing Stretch opened no window");
                else
                {
                    auto& ed = w->getEditor();
                    mixer.devPick (1, 7, 1);
                    if (open().first != 1) bad.add ("a second window for the same slot");
                    showView (View::Pattern); showView (View::Mixer);
                    w->testTick();
                    if (! w->isVisible()) bad.add ("closed by working on");
                    { const juce::ScopedLock sl (song.lock); song.tracks[t1].fx[7].p[0] = 17.0f; }
                    w->testTick();
                    if (std::abs (ed.testSlider (0) - 17.0f) > 0.01f) bad.add ("the slider does not follow the slot");
                    ed.testSetSlider (0, 5.0f);
                    if (std::abs (song.tracks[t1].fx[7].p[0] - 5.0f) > 0.01f) bad.add ("the slider does not write the slot");
                    mixer.devPick (1, 7, 2); w->testTick();
                    if (! ed.testBypassed()) bad.add ("bypass from the slot menu is not shown");
                    mixer.devPick (1, 7, 2); w->testTick();
                    const int had = (int) song.instruments.size();
                    ed.testRender (1); w->testTick();
                    if ((int) song.instruments.size() != had + 1 || ! w->isVisible()) bad.add ("rendering from the window");
                    else if (ed.testSources().indexOfItemId (10 + had) < 0 || ed.testSources().getSelectedId() != 1) bad.add ("the new instrument is not listed, or the choice was lost");
                    showView (View::Mixer);
                    const int before = ed.getTrack();
                    addColumn (t0); w->testTick();
                    if (ed.getTrack() != before + 1 || ! w->isVisible()) bad.add ("a note column added before it: the window did not follow");
                    doRemoveColumn (t0); w->testTick();
                    if (ed.getTrack() != before || ! w->isVisible()) bad.add ("a note column removed before it: the window did not follow");
                    if (auto* bar = ed.getTrackBar()) { bar->choose (t0); w->testTick(); if (ed.getTrack() != t0 || ! w->isVisible() || song.tracks[t0].fx[ed.getSlot()].type != kFxStretch) bad.add ("moving it with the Track box"); }
                    else bad.add ("no Track box");
                    engine.stop();
                    const bool used = w->keyPressed (juce::KeyPress (juce::KeyPress::returnKey));   // (play / loop pattern)
                    if (! used || ! engine.isPlaying()) bad.add ("Enter does not play");
                    engine.stop();
                    if (w->keyPressed (juce::KeyPress (juce::KeyPress::deleteKey))) bad.add ("Delete reached the pattern");
                    { const juce::ScopedLock sl (song.lock); resetSlot (song.tracks[ed.getTrack()].fx[ed.getSlot()], kFxStretch + 0); }
                    w->testTick();
                    if (! w->isVisible()) bad.add ("closed although the effect is still there");
                    const int slotT = ed.getTrack(), slotS = ed.getSlot();
                    { const juce::ScopedLock sl (song.lock); song.tracks[slotT].fx[slotS] = EffectSlot {}; }
                    ed.testSetSlider (0, 9.0f);
                    if (song.tracks[slotT].fx[slotS].p[0] == 9.0f) bad.add ("wrote to a slot whose effect is gone");
                    w->testTick();
                    if (w->isVisible()) bad.add ("did not close when the effect was removed");
                    mixer.devPick (1, 7, 100 + kFxStretch);
                    auto* again = open().second;
                    refreshAll();
                    if (again == nullptr || again->isVisible()) bad.add ("still open after the song was replaced");
                }
                { const juce::ScopedLock sl (song.lock); for (int t = 0; t < kMaxTracks; ++t) song.tracks[t].fx[7] = keep[(size_t) t]; }
                for (auto* x : fxWindows) x->dismiss();
                text << "stretch editor window (stays open, follows its slot, track moves, keys, closes)" << (bad.isEmpty() ? " - ok" : " - " + bad.joinIntoString ("; ") + "  FAIL") << "\n";
            }
            text << runNoteKeyTests();
            text << runDockTests();
            text << runPaletteTests();
            text << runChordRecordTests();
            text << runTempoModTests();
            text << runRollSelectTests();
            text << ftDemoSongs();
            text << ftSpectral();
            text << ftDecks();
            text << ftVoice();
            text << ftModules();
            text << ftHq();
            text << ftWork();
            text << ftKeyPress() << keyPressureTests();
            text << ftClap();
            text << runSecurityTests();
            const int pat = song.order[0];
            text << "pattern 0 rows " << song.patterns[(size_t) pat].numRows << " bpm " << song.bpm << " lpb " << song.lpb << " -> expected " << juce::String (song.patterns[(size_t) pat].numRows * 60.0 / song.bpm / song.lpb, 3) << " s\n";
            out.replaceWithText (text);
            juce::JUCEApplication::getInstance()->quit();
        });
    }
    if (args.contains ("--shot-dialogs")) // dev: snapshots of the new dialogs into the given folder
    {
        juce::Timer::callAfterDelay (1500, [this, dir = juce::File (argValue ("--shot-dialogs"))]
        {
            dir.createDirectory();
            auto snap = [&] (juce::Component& c, const char* name)
            {
                c.setLookAndFeel (&laf);
                auto img = c.createComponentSnapshot (c.getLocalBounds());
                juce::PNGImageFormat png;
                juce::FileOutputStream out (dir.getChildFile (juce::String (name) + ".png"));
                if (out.openedOk()) { out.setPosition (0); out.truncate(); png.writeImageToStream (img, out); }
                c.setLookAndFeel (nullptr);
            };
            { ModMatrixPanel p (song); { const juce::ScopedLock sl (song.lock); ModRoute r; r.dstTrack = 6; song.mods.push_back (r); r.srcKind = 1; r.dstTrack = 8; r.amount = 0.5f; song.mods.push_back (r); } p.rebuild(); p.setSize (860, 520); p.resized(); snap (p, "mod"); { const juce::ScopedLock sl (song.lock); song.mods.clear(); } }
            { MorphDialog p (song, 0); snap (p, "morph"); }
            // (no screenshot of the co-op dialog: it shows the user name and network address of this computer)
            { ResampleDialog p; snap (p, "resample"); }
            { MutateDialog p (song, grid); snap (p, "mutate"); }
            { MarkovDialog p (song, grid); snap (p, "learn"); }
            { ChordDialog p (song, grid); snap (p, "chords"); }
            { SliceDialog p (song, 0); snap (p, "slice"); }
            { PerformPanel p (song, engine); p.setSize (760, 520); p.resized(); snap (p, "perform"); }
            { history.reset (song); { const juce::ScopedLock sl (song.lock); song.patterns[0].at (3, 2).note = 50; } for (int i = 0; i < 6; ++i) history.poll (song);
              HistoryPanel p (history); p.setSize (520, 460); p.resized(); snap (p, "history"); }
            snap (sampleView, "sampleview");
            // the dialogs of 0.3.70: the converter (a sung take, a drum loop), note effects
            loadDemo (2); grid.cursorTrack = 0; grid.cursorRow = 0;
            {
                std::vector<FtVoiceNote> seq;
                const int notes[8] = { 60, 62, 64, 67, 65, 64, 62, 60 };
                for (int n : notes) seq.push_back ({ (double) n, 0.4, 0.05 });
                AudioToNotesDialog p (song, grid);
                p.testShow (ftRealVoice (seq, 44100.0, 5, 12.0), 44100.0, "voice take.wav", 0);
                snap (p, "audio_to_notes_melody");
            }
            { AudioToNotesDialog p (song, grid); p.testShow (ftBeatTake (6, 44100.0), 44100.0, "drum loop.wav", 1); snap (p, "audio_to_notes_drums"); }
            {
                const std::vector<FtPolyNote> chords { { 0.3, 1.5, 48 }, { 0.3, 1.5, 60 }, { 0.3, 1.5, 64 }, { 0.3, 1.5, 67 }, { 1.8, 3.0, 45 }, { 1.8, 3.0, 57 }, { 1.8, 3.0, 60 }, { 1.8, 3.0, 64 },
                                                       { 3.3, 4.5, 41 }, { 3.3, 4.5, 53 }, { 3.3, 4.5, 57 }, { 3.3, 4.5, 60 }, { 4.8, 6.0, 43 }, { 4.8, 6.0, 59 }, { 4.8, 6.0, 62 }, { 4.8, 6.0, 67 } };
                AudioToNotesDialog p (song, grid);
                p.testShow (ftPolyTake (chords, 44100.0, 6.6), 44100.0, "piano chords.wav", 2);
                snap (p, "audio_to_notes_chords");
            }
            { NoteFxDialog p (song, grid, 0); snap (p, "note_effects"); }
            {   // the pitch editor of the sample view: a chord take, two notes of the second chord moved
                std::vector<FtVoiceNote> seq;
                const int vn[8] = { 65, 63, 60, 60, 58, 63, 65, 68 };
                for (int n : vn) seq.push_back ({ (double) n, 0.45, 0.05 });
                const auto take = ftRealVoice (seq, 44100.0, 5, 12.0);
                juce::String msg;
                auto found = ped::detect (take, 44100.0, 0.5f, 1, msg);
                for (size_t i = 0; i < found.size(); ++i) { if (i == 3) found[i].dst = found[i].src + 2.0; if (i == 5) found[i].straight = 1.0f; if (i == 6) found[i].dst = found[i].src - 3.0; }
                PitchEditPanel p (song, engine, 0, 0, 0, {});
                p.testShow (found, take.getNumSamples() / 44100.0, msg);
                snap (p, "pitch_edit");
            }
            juce::JUCEApplication::getInstance()->quit();
        });
    }
    if (args.contains ("--pitch-file")) // dev: runs the pitch editor's note finder on a WAV (--pitch-file IN --pitch-out DIR), writes the note list and a png per mode
    {
        juce::Timer::callAfterDelay (1500, [this, in = juce::File (argValue ("--pitch-file")), dir = juce::File (argValue ("--pitch-out"))]
        {
            dir.createDirectory();
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (in));
            if (rd == nullptr) { dir.getChildFile ("error.txt").replaceWithText ("cannot read " + in.getFullPathName()); juce::JUCEApplication::getInstance()->quit(); return; }
            juce::AudioBuffer<float> take ((int) rd->numChannels, (int) rd->lengthInSamples);
            rd->read (&take, 0, (int) rd->lengthInSamples, 0, true, true);
            const double sr = rd->sampleRate;
            juce::String report = in.getFileName() + ": " + juce::String (take.getNumSamples() / sr, 2) + " s, " + juce::String (sr, 0) + " Hz, " + juce::String (take.getNumChannels()) + " ch\n";
            for (int mode = 0; mode < 2; ++mode)
            {
                juce::String msg;
                auto found = ped::detect (take, sr, 0.5f, mode, msg);
                report << "\nmode " << (mode == 0 ? "chords" : "one voice") << ": " << (int) found.size() << " notes  (" << msg << ")\n";
                for (auto& n : found) report << "  " << ped::noteLabel (n.src) << "  " << juce::String (n.t0, 2) << " - " << juce::String (n.t1, 2) << " s\n";
                PitchEditPanel p (song, engine, 0, 0, 0, {});
                p.testShow (found, take.getNumSamples() / sr, msg);
                p.setLookAndFeel (&laf);
                auto img = p.createComponentSnapshot (p.getLocalBounds());
                juce::PNGImageFormat png;
                juce::FileOutputStream out (dir.getChildFile (in.getFileNameWithoutExtension() + (mode == 0 ? "_chords.png" : "_voice.png")));
                if (out.openedOk()) { out.setPosition (0); out.truncate(); png.writeImageToStream (img, out); }
                p.setLookAndFeel (nullptr);
            }
            dir.getChildFile (in.getFileNameWithoutExtension() + ".txt").replaceWithText (report);
            juce::JUCEApplication::getInstance()->quit();
        });
    }
    if (args.contains ("--slice-file")) // dev: runs the vocal slicer on a WAV (--slice-file IN --slice-out PNG [--slice-start SEC --slice-secs SEC --slice-sens 0..1 --slice-plain]) and draws the waveform with the cuts
    {
        juce::Timer::callAfterDelay (1500, [this, in = juce::File (argValue ("--slice-file")), out = juce::File (argValue ("--slice-out")), t0 = argValue ("--slice-start").getDoubleValue(), dur = argValue ("--slice-secs").getDoubleValue(),
                                            sens = args.contains ("--slice-sens") ? argValue ("--slice-sens").getFloatValue() : 0.55f, plain = args.contains ("--slice-plain")]
        {
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (in));
            if (rd == nullptr) { juce::JUCEApplication::getInstance()->quit(); return; }
            const double sr = rd->sampleRate;
            const int a0 = juce::jlimit (0, (int) rd->lengthInSamples - 1, (int) (t0 * sr));
            const int n = juce::jmin ((int) rd->lengthInSamples - a0, dur > 0.0 ? (int) (dur * sr) : (int) rd->lengthInSamples);
            juce::AudioBuffer<float> b ((int) rd->numChannels, n);
            rd->read (&b, 0, n, a0, true, true);
            std::vector<int> kinds;
            const auto cuts = plain ? detectSlices (b, sr, sens, 64) : detectVocalSlices (b, sr, sens, 64, &kinds);
            kinds.resize (cuts.size(), 0);
            const int W = 1800, H = plain ? 360 : 500;
            juce::Image img (juce::Image::RGB, W, H, true, juce::SoftwareImageType());
            juce::Graphics g (img);
            g.fillAll (juce::Colour (0xff10141b));
            std::vector<float> m ((size_t) n, 0.0f);
            for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < n; ++i) m[(size_t) i] += b.getSample (c, i) / (float) b.getNumChannels();
            float pk = 1.0e-6f; for (float v : m) pk = juce::jmax (pk, std::abs (v));
            const int wh = 250;
            for (int x = 0; x < W; ++x)
            {
                const int i0 = (int) ((juce::int64) x * n / W), i1 = juce::jmax (i0 + 1, (int) ((juce::int64) (x + 1) * n / W));
                float lo = 0, hi = 0; for (int i = i0; i < i1 && i < n; ++i) { lo = juce::jmin (lo, m[(size_t) i]); hi = juce::jmax (hi, m[(size_t) i]); }
                g.setColour (juce::Colour (0xff4fb3a0));
                g.drawVerticalLine (x, (float) wh / 2 - hi / pk * (wh / 2 - 6), (float) wh / 2 - lo / pk * (wh / 2 - 6) + 1.0f);
            }
            g.setFont (12.0f);
            static const juce::uint32 kindCol[8] = { 0xffffffff, 0xffe0457b, 0xfff5a623, 0xff9b59ff, 0xff4aa8ff, 0xff7ed957, 0xffffe14a, 0xff00e5ff };   // start, out of silence, consonant, vowel, dip, bright, note, attack
            static const char* kindTag = "S.cvdbna";
            for (size_t k = 0; k < cuts.size(); ++k)
            {
                const int x = (int) ((juce::int64) cuts[k] * W / n);
                g.setColour (juce::Colour (kindCol[juce::jlimit (0, 7, kinds[k])]));
                g.drawVerticalLine (x, 0.0f, (float) H);
                g.drawText (juce::String ((int) k + 1) + juce::String::charToString (kindTag[juce::jlimit (0, 7, kinds[k])]), x + 2, wh + 2 + (int) (k % 5) * 14, 40, 14, juce::Justification::left);
            }
            if (! plain)   // the pitch the slicer followed, per 5 ms frame, under the waveform (one line per semitone)
            {
                const auto vf = analyseVocalFrames (b, sr);
                std::vector<float> v; for (float s : vf.semi) if (s < 1.0e3f) v.push_back (s);
                if (v.size() > 10)
                {
                    std::sort (v.begin(), v.end());
                    const float lo = std::floor (v[(size_t) (v.size() * 0.02)]), hi = std::ceil (v[(size_t) (v.size() * 0.98)]) + 1.0f;
                    const float y0 = 345.0f, y1 = (float) H - 6.0f;
                    g.setColour (juce::Colours::white.withAlpha (0.08f));
                    for (float st = lo; st <= hi; st += 1.0f) g.drawHorizontalLine ((int) (y1 - (st - lo) / (hi - lo) * (y1 - y0)), 0.0f, (float) W);
                    g.setColour (juce::Colour (0xff7ed957));
                    for (int f = 0; f < vf.nf; ++f)
                        if (vf.semi[(size_t) f] < 1.0e3f)
                            g.fillRect ((float) ((juce::int64) (f * vf.hop + vf.win / 2) * W / n), y1 - (juce::jlimit (lo, hi, vf.semi[(size_t) f]) - lo) / (hi - lo) * (y1 - y0), 2.0f, 2.0f);
                    g.setColour (juce::Colours::white.withAlpha (0.5f));
                    g.drawText ("pitch " + juce::String (440.0 * std::pow (2.0, lo / 12.0), 0) + " - " + juce::String (440.0 * std::pow (2.0, hi / 12.0), 0) + " Hz", 4, (int) y0 - 14, 200, 12, juce::Justification::left);
                }
            }
            g.setColour (juce::Colours::white.withAlpha (0.6f));
            for (double t = 0; t < n / sr; t += 1.0) { g.drawVerticalLine ((int) (t * sr * W / n), (float) wh - 8, (float) wh); g.drawText (juce::String (t0 + t, 0) + " s", (int) (t * sr * W / n) + 2, wh - 16, 40, 12, juce::Justification::left); }
            juce::PNGImageFormat png;
            juce::FileOutputStream os (out);
            if (os.openedOk()) { os.setPosition (0); os.truncate(); png.writeImageToStream (img, os); }
            juce::String rep; rep << (int) cuts.size() << " slices in " << juce::String (n / sr, 2) << " s:";
            for (size_t k = 0; k < cuts.size(); ++k) rep << " " << juce::String (t0 + cuts[k] / sr, 2) << (plain ? "" : juce::String::charToString ("S.cvdbna"[juce::jlimit (0, 7, kinds[k])]));
            out.withFileExtension ("txt").replaceWithText (rep);
            juce::JUCEApplication::getInstance()->quit();
        });
    }
    if (args.contains ("--shot-browser")) // dev: the sample browser (own component, sortable by date) on top of the main window, to a png
    {
        juce::Timer::callAfterDelay (1500, [this, file = juce::File (argValue ("--shot-browser"))]
        {
            chooseSample ("Load sample", [] (const juce::File&) {});
            juce::Timer::callAfterDelay (400, [this, file]
            {
                juce::PNGImageFormat png;
                juce::FileOutputStream out (file);
                if (out.openedOk()) { out.setPosition (0); out.truncate(); png.writeImageToStream (createComponentSnapshot (getLocalBounds()), out); }
                juce::JUCEApplication::getInstance()->quit();
            });
        });
    }
    if (args.contains ("--test-lanes-fuzz")) // dev: random block / slot operations on the lane view, with checks after every one (a sane song, an exact undo and redo) and over whole chains
    {
        juce::Timer::callAfterDelay (1500, [this, out = juce::File (argValue ("--test-lanes-fuzz"))]
        {
            loadDemo (2);
            showView (View::Lanes);
            laneView.refresh();
            juce::Random rnd (4242);
            int ops = 0, changed = 0, insane = 0, undoBad = 0, redoBad = 0, chainBad = 0, chains = 0;
            std::map<int, int> perKind, perKindChanged;
            juce::String why;
            auto note = [&why] (const juce::String& t) { if (why.length() < 1500) why << "  " << t << "\n"; };
            auto sane = [this] () -> juce::String
            {
                if (song.order.empty()) return "empty order";
                for (int id : song.order) if (id < 0 || id >= (int) song.patterns.size()) return "the order points at pattern " + juce::String (id) + " of " + juce::String ((int) song.patterns.size());
                for (auto& p : song.patterns) { const auto pr = ftPatternProblems (p, 0); if (pr.isNotEmpty()) return pr; }
                if (grid.orderIndex < 0 || grid.orderIndex >= (int) song.order.size()) return "order index " + juce::String (grid.orderIndex);
                if (auto* p = grid.pat()) if (grid.cursorRow < 0 || grid.cursorRow >= p->numRows) return "cursor row " + juce::String (grid.cursorRow) + " of " + juce::String (p->numRows);
                return {};
            };
            static const char* kindName[] = { "many moved", "many pasted", "many off / nudged", "move block", "move slot", "add slot", "remove slot", "section", "move run", "duplicate run", "delete run", "repeat", "resize", "split", "join", "nudge", "paste", "automation point" };
            for (int chain = 0; chain < 14; ++chain)
            {
                loadDemo (2); showView (View::Lanes); laneView.refresh(); laneView.testClearUndo();
                grid.orderIndex = 0; grid.cursorRow = 0; grid.cursorTrack = 0;
                const auto h0 = ftFullHash (song);
                for (int it = 0; it < 25; ++it)
                {
                    const auto before = ftFullHash (song);
                    const int n = (int) song.order.size();
                    const int si = rnd.nextInt (n), lane = rnd.nextInt (juce::jmax (1, song.numLeaders()));
                    const int a = rnd.nextInt (n), b = juce::jmin (n - 1, a + rnd.nextInt (3));
                    const int kind = rnd.nextInt (18) - 3;
                    const int R = song.patterns[(size_t) song.order[(size_t) si]].numRows;
                    if (auto* cp = grid.pat()) grid.cursorRow = rnd.nextInt (cp->numRows);   // (the cursor may be anywhere, also past a new end)
                    std::vector<LaneView::Blk> some; if (kind < 0) for (int i = 0; i < 5; ++i) some.push_back ({ rnd.nextInt (n), rnd.nextInt (juce::jmax (1, song.numLeaders())) });
                    switch (kind)
                    {
                        case -3: laneView.testSelectMany (some); laneView.moveBlocks (laneView.blocks(), rnd.nextInt (5) - 2, rnd.nextInt (5) - 2, rnd.nextBool()); break;
                        case -2: laneView.testSelectMany (some); laneView.copy(); laneView.testSelect (si, lane); laneView.paste(); break;
                        case -1: laneView.testSelectMany (some); if (rnd.nextBool()) laneView.toggleBlocksOff(); else laneView.nudgeBlocks (rnd.nextInt (20) - 10); break;
                        case 0:  laneView.testMoveBlock (si, lane, rnd.nextInt (n), rnd.nextInt (juce::jmax (1, song.numLeaders())), rnd.nextBool()); break;
                        case 1:  laneView.testMoveSlot (si, rnd.nextInt (n + 1), rnd.nextBool()); break;
                        case 2:  laneView.testAddSlot (si, rnd.nextInt (4)); break;
                        case 3:  laneView.testRemoveSlot (si); break;
                        case 4:  laneView.testSetSection (a, b, rnd.nextBool() ? "Verse" : "Chorus"); break;
                        case 5:  laneView.testMoveRun (a, b, rnd.nextBool() ? 1 : -1); break;
                        case 6:  laneView.testDuplicateRun (a, b); break;
                        case 7:  laneView.testDeleteRun (a, b); break;
                        case 8:  laneView.testRepeat (si, lane, rnd.nextInt (n)); break;
                        case 9:  laneView.testResizeSlot (si, 1 + rnd.nextInt (600)); break;
                        case 10: laneView.testSplitSlot (si, rnd.nextInt (R + 2) - 1); break;
                        case 11: laneView.testJoinSlot (si); break;
                        case 12: laneView.testNudge (si, lane, rnd.nextInt (200) - 100); break;
                        case 13: laneView.testSelect (si, lane); laneView.copy(); laneView.testSelect (rnd.nextInt (n), rnd.nextInt (juce::jmax (1, song.numLeaders()))); laneView.paste(); break;
                        default: laneView.testAddAutoPoint (si, lane, (float) rnd.nextInt (R), rnd.nextFloat()); break;
                    }
                    ++ops; ++perKind[kind];
                    const auto after = ftFullHash (song);
                    if (after != before) { ++changed; ++perKindChanged[kind]; }
                    const auto prob = sane();
                    if (prob.isNotEmpty()) { ++insane; note ("chain " + juce::String (chain) + " step " + juce::String (it) + " " + kindName[kind + 3] + ": " + prob); }
                    if (after != before && rnd.nextBool())   // one step back and forth
                    {
                        if (! laneView.canUndo()) { ++undoBad; note (juce::String (kindName[kind + 3]) + ": changed the song but there is nothing to undo"); }
                        else
                        {
                            laneView.undo();
                            if (ftFullHash (song) != before) { ++undoBad; note (juce::String (kindName[kind + 3]) + ": undo did not bring the song back"); }
                            const auto p2 = sane(); if (p2.isNotEmpty()) { ++insane; note ("after undo of " + juce::String (kindName[kind + 3]) + ": " + p2); }
                            laneView.redo();
                            if (ftFullHash (song) != after) { ++redoBad; note (juce::String (kindName[kind + 3]) + ": redo did not bring the edit back"); }
                            const auto p3 = sane(); if (p3.isNotEmpty()) { ++insane; note ("after redo of " + juce::String (kindName[kind + 3]) + ": " + p3); }
                        }
                    }
                }
                // the whole chain: undo back to the start, then redo forward to the end
                const auto hEnd = ftFullHash (song);
                int guard = 0;
                while (laneView.canUndo() && guard++ < 60) laneView.undo();
                ++chains;
                if (ftFullHash (song) != h0) { ++chainBad; note ("chain " + juce::String (chain) + ": undoing everything did not give the first song back"); }
                { const auto p4 = sane(); if (p4.isNotEmpty()) { ++insane; note ("chain " + juce::String (chain) + " after the full undo: " + p4); } }
                guard = 0;
                while (laneView.canRedo() && guard++ < 60) laneView.redo();
                if (ftFullHash (song) != hEnd) { ++chainBad; note ("chain " + juce::String (chain) + ": redoing everything did not give the last song back"); }
                { const auto p5 = sane(); if (p5.isNotEmpty()) { ++insane; note ("chain " + juce::String (chain) + " after the full redo: " + p5); } }
            }
            juce::String log;
            log << "lane view fuzz: " << ops << " random operations in " << chains << " chains of 25: " << changed << " changed the song\n";
            for (auto& kv : perKind) log << "  " << kindName[kv.first + 3] << ": " << kv.second << " tried, " << perKindChanged[kv.first] << " changed something\n";
            log << "songs that were not sane after an operation: " << insane << (insane == 0 ? "  ok" : "  FAIL") << "\n";
            log << "undo that did not restore the song: " << undoBad << (undoBad == 0 ? "  ok" : "  FAIL") << "\n";
            log << "redo that did not restore the edit: " << redoBad << (redoBad == 0 ? "  ok" : "  FAIL") << "\n";
            log << "chains where undo-all / redo-all missed the song: " << chainBad << (chainBad == 0 ? "  ok" : "  FAIL") << "\n";
            log << why;
            out.replaceWithText (log);
            juce::JUCEApplication::getInstance()->quit();
        });
    }
    if (args.contains ("--test-lanes")) // dev: runs the lane view's block / slot operations on the Half Past Two demo and writes what happened to the given file
    {
        juce::Timer::callAfterDelay (1500, [this, out = juce::File (argValue ("--test-lanes"))]
        {
            loadDemo (2);
            showView (View::Lanes);
            laneView.refresh();
            juce::String log;
            auto notesIn = [this] (int slot, int track)
            {
                int n = 0;
                const auto& p = song.patterns[(size_t) song.order[(size_t) slot]];
                for (int r = 0; r < p.numRows; ++r) if (p.at (r, track).note >= 0) ++n;
                return n;
            };
            auto line = [&log] (const juce::String& what, bool ok) { log << what << (ok ? "  ok" : "  FAIL") << "\n"; };
            const auto order0 = song.order;
            const int np0 = (int) song.patterns.size();
            // lanes are leader tracks: lane 0 = track 0 (kick), lane 3 = track 3 (hats)
            const int k4 = notesIn (4, 0), k0 = notesIn (0, 0), h4 = notesIn (4, 3);
            line ("kick has notes in slot 4 (" + juce::String (k4) + ") and none in slot 0 (" + juce::String (k0) + ")", k4 > 0 && k0 == 0);

            laneView.testMoveBlock (4, 0, 0, 0, true);                       // copy the kick block of slot 4 to slot 0
            line ("copy block: slot 0 now has " + juce::String (notesIn (0, 0)) + " kick notes, slot 4 keeps " + juce::String (notesIn (4, 0)), notesIn (0, 0) == k4 && notesIn (4, 0) == k4);
            laneView.undo();
            line ("undo: slot 0 back to " + juce::String (notesIn (0, 0)), notesIn (0, 0) == k0);
            laneView.redo();
            line ("redo: slot 0 has " + juce::String (notesIn (0, 0)), notesIn (0, 0) == k4);
            laneView.undo();

            laneView.testMoveBlock (4, 0, 0, 0, false);                      // move it
            line ("move block: slot 0 has " + juce::String (notesIn (0, 0)) + ", slot 4 has " + juce::String (notesIn (4, 0)), notesIn (0, 0) == k4 && notesIn (4, 0) == 0);
            laneView.undo();
            line ("undo move: slot 4 back to " + juce::String (notesIn (4, 0)), notesIn (4, 0) == k4 && notesIn (0, 0) == k0);

            laneView.testMoveBlock (4, 0, 4, 3, true);                       // copy the kick onto the hats lane of the same slot
            line ("copy to another lane: hats lane now has " + juce::String (notesIn (4, 3)) + " notes (was " + juce::String (h4) + ")", notesIn (4, 3) == k4);
            laneView.undo();
            line ("undo: hats lane back to " + juce::String (notesIn (4, 3)), notesIn (4, 3) == h4);

            laneView.testSelect (4, 0); laneView.copy(); laneView.testSelect (0, 0); laneView.paste();
            line ("copy + paste: slot 0 has " + juce::String (notesIn (0, 0)), notesIn (0, 0) == k4);
            laneView.clear();
            line ("delete: slot 0 has " + juce::String (notesIn (0, 0)), notesIn (0, 0) == 0);
            laneView.undo(); laneView.undo();

            laneView.testMoveSlot (0, 3, false);                             // slot 0 goes between slots 2 and 3
            line ("move slot: the order starts " + juce::String (song.order[0]) + " " + juce::String (song.order[1]) + " " + juce::String (song.order[2]),
                  song.order[0] == order0[1] && song.order[1] == order0[2] && song.order[2] == order0[0] && song.order.size() == order0.size());
            laneView.undo();
            line ("undo move slot", song.order == order0);

            laneView.testAddSlot (1, 0);
            line ("duplicate slot (linked): " + juce::String ((int) song.order.size()) + " slots, slot 2 = pattern " + juce::String (song.order[2]),
                  song.order.size() == order0.size() + 1 && song.order[2] == order0[1] && (int) song.patterns.size() == np0);
            laneView.undo();
            laneView.testAddSlot (1, 1);
            line ("duplicate as a new pattern: " + juce::String ((int) song.patterns.size()) + " patterns", (int) song.patterns.size() == np0 + 1 && song.order[2] == np0);
            laneView.undo();
            line ("undo: " + juce::String ((int) song.patterns.size()) + " patterns, order as before", (int) song.patterns.size() == np0 && song.order == order0);
            laneView.testRemoveSlot (2);
            line ("remove slot: " + juce::String ((int) song.order.size()) + " slots", song.order.size() == order0.size() - 1);
            laneView.undo();
            // sections and repeating blocks
            laneView.testSetSection (1, 2, "Verse");
            laneView.testSetSection (3, 3, "Chorus");
            line ("two sections: Verse (slots 1-2) and Chorus (slot 3)", laneView.testSectionRuns() == 2 && song.patterns[(size_t) song.order[1]].section == "Verse" && song.patterns[(size_t) song.order[3]].section == "Chorus");
            laneView.testMoveRun (3, 3, -1);
            line ("move the Chorus earlier: it swaps with the Verse", song.order[1] == order0[3] && song.order[2] == order0[1] && song.order[3] == order0[2]);
            laneView.undo();
            line ("undo the move", song.order == order0);
            laneView.testDuplicateRun (1, 2);
            line ("duplicate the Verse: two slots more, one merged band", song.order.size() == order0.size() + 2 && song.order[3] == order0[1] && laneView.testSectionRuns() == 2);
            laneView.undo();
            laneView.testDeleteRun (1, 2);
            line ("delete the Verse's slots", song.order.size() == order0.size() - 2);
            laneView.undo();
            laneView.testRepeat (4, 0, 6);
            line ("repeat the kick block of slot 4 into slots 5 and 6", notesIn (5, 0) == k4 && notesIn (6, 0) == k4);
            laneView.undo();
            line ("undo the repeat", notesIn (5, 0) == 0 || notesIn (5, 0) != k4);
            laneView.undo(); laneView.undo();
            for (int s = 0; s < (int) song.patterns.size(); ++s) { song.patterns[(size_t) s].section = {}; song.patterns[(size_t) s].sectionColour = -1; }
            line ("everything undone: order and pattern count as at the start", song.order == order0 && (int) song.patterns.size() == np0 && notesIn (4, 0) == k4 && notesIn (0, 0) == k0);
            // slot length, split, join and nudge
            {
                const int pi4 = song.order[4];
                const int R4 = song.patterns[(size_t) pi4].numRows;
                const Pattern before = song.patterns[(size_t) pi4];
                auto same = [] (const Pattern& a, const Pattern& b)
                {
                    if (a.numRows != b.numRows) return false;
                    for (int r = 0; r < a.numRows; ++r)
                        for (int t = 0; t < kMaxTracks; ++t)
                        {
                            const auto& x = a.at (r, t); const auto& y = b.at (r, t);
                            if (x.note != y.note || x.inst != y.inst || x.vol != y.vol || x.fx != y.fx || x.fxVal != y.fxVal) return false;
                        }
                    return true;
                };
                line ("ruler edge: slot 4's right edge is found at 0 / 5 / -5 px, not at 9 px",
                      laneView.testEdgeHit (4, 0) && laneView.testEdgeHit (4, 5) && laneView.testEdgeHit (4, -5) && ! laneView.testEdgeHit (4, 9));
                laneView.testResizeSlot (4, R4 + 16);
                line ("resize longer: slot 4 has " + juce::String (laneView.testSlotRows (4)) + " rows (was " + juce::String (R4) + "), notes kept", laneView.testSlotRows (4) == R4 + 16 && notesIn (4, 0) == k4);
                laneView.undo();
                line ("undo the resize: " + juce::String (laneView.testSlotRows (4)) + " rows, the pattern is as before", laneView.testSlotRows (4) == R4 && same (song.patterns[(size_t) pi4], before));
                laneView.testResizeSlot (4, 8);
                line ("resize shorter: " + juce::String (laneView.testSlotRows (4)) + " rows, " + juce::String (notesIn (4, 0)) + " kick notes left", laneView.testSlotRows (4) == 8 && notesIn (4, 0) <= 8);
                laneView.undo();
                line ("undo: every note is back", same (song.patterns[(size_t) pi4], before) && notesIn (4, 0) == k4);
                laneView.testResizeSlot (4, 9999);
                line ("resize is limited to 512 rows (" + juce::String (laneView.testSlotRows (4)) + ")", laneView.testSlotRows (4) == 512);
                laneView.undo();

                const int half = R4 / 2, p1 = R4 / 8, p2 = R4 * 5 / 8;
                laneView.testAddAutoPoint (4, 0, (float) p1, 0.2f); laneView.testAddAutoPoint (4, 0, (float) p2, 1.0f);
                const Pattern beforeSplit = song.patterns[(size_t) pi4];
                const float vHalf = 0.2f + 0.8f * (float) (half - p1) / (float) (p2 - p1);
                laneView.testSplitSlot (4, 0); laneView.testSplitSlot (4, R4);
                line ("split at row 0 or at the end does nothing", song.order.size() == order0.size());
                laneView.testSplitSlot (4, half);
                {
                    const auto& hd = song.patterns[(size_t) pi4]; const auto& tl = song.patterns[(size_t) song.order[5]];
                    line ("split slot 4 at row " + juce::String (half) + ": " + juce::String ((int) song.order.size()) + " slots, " + juce::String (hd.numRows) + " + " + juce::String (tl.numRows) + " rows, the kick notes are split " + juce::String (notesIn (4, 0)) + " + " + juce::String (notesIn (5, 0)),
                          song.order.size() == order0.size() + 1 && song.order[4] == pi4 && song.order[5] == np0 && hd.numRows == half && tl.numRows == R4 - half && notesIn (4, 0) + notesIn (5, 0) == k4 && song.order[6] == order0[5]);
                    const AutoLane* hl = nullptr; const AutoLane* tlane = nullptr;
                    for (auto& l : hd.lanes) if (l.track == 0 && l.param == 0) hl = &l;
                    for (auto& l : tl.lanes) if (l.track == 0 && l.param == 0) tlane = &l;
                    line ("split cuts the automation curve and keeps its value (" + juce::String (vHalf, 2) + ") on both sides of the cut",
                          hl != nullptr && tlane != nullptr && ! hl->points.empty() && ! tlane->points.empty()
                          && std::abs (hl->points.back().value - vHalf) < 0.01f && hl->points.back().row < (float) half
                          && tlane->points.front().row == 0.0f && std::abs (tlane->points.front().value - vHalf) < 0.01f && tlane->points.back().row == (float) (p2 - half));
                }
                laneView.testJoinSlot (4);
                {
                    const auto& jn = song.patterns[(size_t) song.order[4]];
                    bool curveOk = false;
                    const AutoLane* jl = nullptr;
                    for (auto& l : jn.lanes) if (l.track == 0 && l.param == 0) jl = &l;
                    if (jl != nullptr)
                    {
                        curveOk = true;
                        const AutoLane* ol = nullptr;
                        for (auto& l : beforeSplit.lanes) if (l.track == 0 && l.param == 0) ol = &l;
                        for (int r : { 0, p1, 20, half - 1, half, half + 3, p2, R4 - 1 })
                            if (ol == nullptr || std::abs (LaneView::testAutoValue (jl->points, (float) r) - LaneView::testAutoValue (ol->points, (float) r)) > 0.01f) curveOk = false;
                    }
                    line ("join slots 4 and 5: " + juce::String ((int) song.order.size()) + " slots again, the same notes and the same curve as before the split",
                          song.order.size() == order0.size() && song.order[4] == np0 + 1 && same (jn, beforeSplit) && curveOk && song.order[5] == order0[5]);
                }
                laneView.testJoinSlot ((int) song.order.size() - 1);
                line ("join on the last slot does nothing", song.order.size() == order0.size());
                laneView.undo(); laneView.undo();
                line ("undo join + split: order and pattern count as before", song.order == order0 && (int) song.patterns.size() == np0 && same (song.patterns[(size_t) pi4], beforeSplit));
                laneView.undo(); laneView.undo();
                line ("the two test points are gone again", same (song.patterns[(size_t) pi4], before) && song.patterns[(size_t) pi4].lanes.size() == before.lanes.size());

                std::vector<int> pos0;
                for (int r = 0; r < R4; ++r) if (song.patterns[(size_t) pi4].at (r, 0).note >= 0) pos0.push_back (r);
                auto shifted = [&] (int d)
                {
                    if (notesIn (4, 0) != (int) pos0.size()) return false;
                    for (int r : pos0) if (song.patterns[(size_t) pi4].at ((r + d + R4 * 4) % R4, 0).note < 0) return false;
                    return true;
                };
                laneView.testNudge (4, 0, 1);
                line ("nudge a row later: every kick note moved one row (" + juce::String ((int) pos0.size()) + " notes)", shifted (1) && ! same (song.patterns[(size_t) pi4], before));
                laneView.undo();
                laneView.testNudge (4, 0, -1);
                line ("nudge a row earlier wraps around the pattern", shifted (-1));
                laneView.undo();
                laneView.testNudge (4, 0, R4);
                line ("nudge by the whole pattern changes nothing", same (song.patterns[(size_t) pi4], before));
                laneView.testNudge (4, 0, 4); laneView.testNudge (4, 0, -4);
                line ("nudge 4 later and 4 earlier is the original", same (song.patterns[(size_t) pi4], before));
                laneView.undo(); laneView.undo();
                line ("undo: the kick block is as at the start", same (song.patterns[(size_t) pi4], before) && song.order == order0);
            }
            // automation in the lanes: points on the kick lane (volume, since nothing was chosen for that track), with undo
            laneView.setAutomationMode (true);
            const int a0 = laneView.testAutoPoints (4, 0);
            laneView.testAddAutoPoint (4, 0, 8.0f, 0.9f); laneView.testAddAutoPoint (4, 0, 40.0f, 0.2f); laneView.testAddAutoPoint (4, 0, 24.0f, 0.6f);
            line ("automation: 3 points added to the kick lane of slot 4 (" + juce::String (a0) + " -> " + juce::String (laneView.testAutoPoints (4, 0)) + ")", laneView.testAutoPoints (4, 0) == a0 + 3);
            {
                const auto& lanes = song.patterns[(size_t) song.order[4]].lanes;
                bool sorted = false;
                for (auto& l : lanes) if (l.track == 0 && l.param == 0 && l.points.size() >= 3) sorted = l.points[0].row < l.points[1].row && l.points[1].row < l.points[2].row;
                line ("automation: the points are a volume lane of track 0, in row order", sorted);
            }
            laneView.undo(); laneView.undo(); laneView.undo();
            line ("automation: undone, " + juce::String (laneView.testAutoPoints (4, 0)) + " points", laneView.testAutoPoints (4, 0) == a0);
            laneView.setAutomationMode (false);
            {   // Live-style clip handling: deactivate, colour, loop brace, fit
                const int pi4 = song.order[4];
                laneView.testToggleOff (4, 0);
                line ("deactivate the clip", song.patterns[(size_t) pi4].off[0]);
                laneView.undo();
                line ("deactivate: undone", ! song.patterns[(size_t) pi4].off[0]);
                laneView.testSetColour (4, 5);
                line ("clip colour", song.patterns[(size_t) pi4].colour == 5);
                laneView.undo();
                line ("clip colour: undone", song.patterns[(size_t) pi4].colour == -1);
                laneView.testSetLoop (1, 2);
                line ("loop brace 1..2 handed to the engine", engine.loopFrom.load() == 1 && engine.loopTo.load() == 2);
                laneView.testSetLoop (-1, -1);
                line ("loop brace cleared", engine.loopFrom.load() == -1 && engine.loopTo.load() == -1);
                const float z0 = laneView.testPxPerRow(); laneView.testFit();
                line ("fit changes the zoom", laneView.testPxPerRow() != z0);
            }
            {   // 0.3.83: session undo, a piano roll bound to one clip, automation in the roll
                showView (View::Session); sessionView.refresh();
                const auto sc0 = song.scenes; const int np0 = (int) song.patterns.size(), ord0 = (int) song.order.size();
                sessionView.testAddScene();
                line ("session: scene added", song.scenes.size() == sc0.size() + 1);
                sessionView.undo();
                line ("session: add scene undone", song.scenes.size() == sc0.size());
                sessionView.redo();
                line ("session: add scene redone", song.scenes.size() == sc0.size() + 1);
                sessionView.undo();
                int ss = 0, st = 0, spi = -1;
                for (size_t s = 0; s < song.scenes.size() && spi < 0; ++s) for (int t = 0; t < song.numTracks; ++t) if (song.scenes[s].clip[(size_t) t] >= 0) { ss = (int) s; st = t; spi = song.scenes[s].clip[(size_t) t]; break; }
                const bool off0 = song.patterns[(size_t) spi].off[(size_t) st];
                sessionView.testToggle (ss, st);
                line ("session: clip deactivated", song.patterns[(size_t) spi].off[(size_t) st] != off0);
                sessionView.undo();
                line ("session: deactivate undone", song.patterns[(size_t) spi].off[(size_t) st] == off0);
                sessionView.redo(); sessionView.undo();
                sessionView.testDelete (ss, st);
                line ("session: clip deleted", song.scenes[(size_t) ss].clip[(size_t) st] < 0);
                sessionView.undo();
                line ("session: delete undone", song.scenes[(size_t) ss].clip[(size_t) st] == spi);
                sessionView.testRename (ss, "Intro x");
                sessionView.undo();
                line ("session: scene rename undone", song.scenes[(size_t) ss].name == sc0[(size_t) ss].name);
                line ("session: nothing else changed", (int) song.patterns.size() == np0 && (int) song.order.size() == ord0 && ! sessionView.canUndo());

                // the piano roll of one clip: its own pattern, whatever the pattern editor shows
                const int other = (grid.orderIndex + 1) % juce::jmax (1, (int) song.order.size());
                if (other != grid.orderIndex) orderList.onSelect (other);
                openPianoRoll (st, spi);
                auto* win = rollWindows.getLast();
                line ("roll: bound to the clip's pattern", win != nullptr && win->getFixedPattern() == spi);
                openPianoRoll (st, spi);
                line ("roll: the same clip reuses its window", rollWindows.size() >= 1 && rollWindows.getLast() == win);
                const int pats = (int) song.patterns[(size_t) spi].lanes.size();
                auto* roll = win->getRoll();
                const int lt = song.leaderOf (st);
                const int before = (int) roll->testPoints();
                roll->testAddPoint (2.0f, 0.3f); roll->testAddPoint (6.0f, 0.9f);
                line ("roll: envelope points added to that pattern", roll->testPoints() == before + 2 && (int) song.patterns[(size_t) spi].lanes.size() >= pats);
                roll->testUndo();
                line ("roll: envelope undo", roll->testPoints() == before + 1);
                roll->testUndo();
                line ("roll: envelope undo again", roll->testPoints() == before);
                const auto nrows0 = song.patterns[(size_t) spi].cells.size();
                const auto note0 = song.patterns[(size_t) spi].cells[0].note;
                grid.editAt (spi, [] (Pattern& p) { p.cells[0].note = 61; });
                line ("roll: grid.editAt wrote into the clip's pattern", song.patterns[(size_t) spi].cells[0].note == 61 && song.patterns[(size_t) spi].cells.size() == nrows0);
                grid.undo();
                line ("roll: ... and undo restores it", song.patterns[(size_t) spi].cells[0].note == note0);
                (void) lt;
                rollWindows.clear();
            }
            out.replaceWithText (log);
            juce::JUCEApplication::getInstance()->quit();
        });
    }
    if (args.contains ("--manual-shots")) // dev: every screenshot of the instruction manual (Aurora theme, maximised window size) into the given folder; --lib-root <folder> (manual\make_demo_library.py) adds the sample library
    {
        juce::Timer::callAfterDelay (1500, [this, dir = juce::File (argValue ("--manual-shots")), libRoot = juce::File (argValue ("--lib-root")), themeName = argValue ("--shots-theme")]
        {
            dir.createDirectory();
            if (! juce::JUCEApplication::getCommandLineParameters().contains ("--shots-keep")) { Config::get().scheme = "Aurora"; Config::get().patternBg = 0; Config::get().chordColour = 0; }   // (in memory only; --shots-keep: the colours of the config)
            if (const auto name = themeName; themeNames().contains (name)) { Config::get().scheme = name; Config::get().patternBg = 0; Config::get().chordColour = 0; Config::get().rowColour = Config::get().beatColour = 0; Config::get().colours.erase (name); }   // dev: the pictures in another scheme (in memory only)
            Config::get().smoothScroll = true; grid.smooth = true;
            applyConfig();
            loadDemo (2);                         // Half Past Two: shows most features
            if (auto* w = getTopLevelComponent()) w->setSize (2048, 1104);
            setSize (2048, 1073);
            const auto th = Config::get().theme();
            auto write = [&] (const juce::Image& img, const char* name)
            {
                juce::PNGImageFormat png;
                juce::FileOutputStream out (dir.getChildFile (juce::String (name) + ".png"));
                if (out.openedOk()) { out.setPosition (0); out.truncate(); png.writeImageToStream (img, out); }
            };
            auto shotMain = [&] (const char* name) { resized(); write (createComponentSnapshot (getLocalBounds()), name); };
            // a dialog / panel on its own: drawn on the dialog background, as it looks in its window
            auto snap = [&] (juce::Component& c, const char* name)
            {
                c.setLookAndFeel (&laf);
                c.resized();
                juce::Image img (juce::Image::ARGB, c.getWidth(), c.getHeight(), true, juce::SoftwareImageType());
                { juce::Graphics g (img); g.fillAll (th.card); c.paintEntireComponent (g, true); }
                write (img, name);
                c.setLookAndFeel (nullptr);
            };
            // the sample / synth editor lives in a floating window now: drawn on its own at the size of such a window
            auto shotView = [&] (const char* name, int h) { sampleView.setBounds (0, 0, 1300, h); snap (sampleView, name); };

            orderList.onSelect (4);
            grid.cursorRow = 24;   // (so the rows fill the picture)
            showView (View::Pattern); shotMain ("pattern");
            showView (View::Mixer); shotMain ("mixer");
            {   // the same view in the Prism theme (the picture of the manual), then back
                const auto keepScheme = Config::get().scheme;
                Config::get().scheme = "Prism"; applyConfig(); showView (View::Mixer); shotMain ("prism");
                Config::get().scheme = keepScheme; applyConfig();
            }
            showView (View::Auto);
            autoView.showParam (8, 0);   // the chords track's volume: a flat curve over its notes
            shotMain ("automation");
            if (auto* tp = grid.pat())   // 0.3.183: a tempo curve on the master (speeds up, holds, slows down at the end), then gone again
            {
                const size_t had = tp->lanes.size();
                AutoLane tl; tl.track = -1; tl.param = kTempoParam;
                tl.points = { { 0.0f, 0.5f, 0.0f }, { 24.0f, 0.6f, 0.0f }, { 44.0f, 0.6f, 0.4f }, { (float) (tp->numRows - 1), 0.42f, 0.0f } };
                { const juce::ScopedLock sl (song.lock); tp->lanes.push_back (tl); }
                autoView.showParam (-1, kTempoParam);
                shotMain ("automation_tempo");
                { const juce::ScopedLock sl (song.lock); tp->lanes.resize (had); }
                autoView.showParam (8, 0);
            }
            showView (View::Lanes); laneView.refresh(); shotMain ("lanes");
            {   // the same view with the automation curves on: a volume fade drawn on the first lanes of the shown slots
                laneView.setAutomationMode (true);
                for (int li = 0; li < 3; ++li) { laneView.testAddAutoPoint (1, li, 0.0f, 0.15f); laneView.testAddAutoPoint (1, li, 48.0f, 0.8f); laneView.testAddAutoPoint (2, li, 16.0f, 0.8f); laneView.testAddAutoPoint (2, li, 56.0f, 0.35f); }
                shotMain ("lanes_automation");
                for (int k = 0; k < 12; ++k) laneView.undo();
                laneView.setAutomationMode (false);
            }
            {   // audio clips (0.3.264): a take in two parts and a texture under the middle of the song; and the same in the pattern editor, and with the top panels folded away
                auto voice = [] (double secs, int kind)   // (a made-up recording: phrases that swell and fall)
                {
                    juce::AudioBuffer<float> b (2, (int) (secs * 44100.0)); juce::Random rnd (kind * 7 + 3); double ph = 0, f0 = 220;
                    for (int i = 0; i < b.getNumSamples(); ++i)
                    {
                        const double t = i / 44100.0, word = std::fmod (t, 0.62 + 0.1 * kind), e = std::sin (juce::MathConstants<double>::pi * juce::jmin (1.0, word / (kind == 0 ? 0.45 : 0.68)));
                        if (i % 4410 == 0) f0 = 180.0 + 90.0 * rnd.nextDouble();
                        ph += f0 / 44100.0; const double x = (0.5 * std::sin (6.2832 * ph) + 0.25 * std::sin (12.566 * ph) + 0.12 * (rnd.nextDouble() - 0.5)) * e * (0.55 + 0.35 * std::sin (t * 1.7));
                        b.setSample (0, i, (float) x); b.setSample (1, i, (float) x * 0.9f);
                    }
                    return b;
                };
                orderList.onSelect (5); showView (View::Lanes); laneView.refresh();
                laneView.addSound (ClipAudio::make ("Take 1", voice (6.4, 0), 44100.0), 1, 5, 0, 0.0);
                laneView.testPickAudio (5, 0); laneView.testSplitAudio (laneView.testSlotStart (5) + 24.0);
                laneView.addSound (ClipAudio::make ("Street noise", voice (7.0, 1), 44100.0), 3, 5, 8, 0.0);
                shotMain ("lanes_audio");
                showView (View::Pattern); grid.cursorRow = 24; shotMain ("pattern_audio");
                Config::get().topHidden = true; resized(); shotMain ("pattern_folded"); Config::get().topHidden = false; resized();
                for (int k = 0; k < 3; ++k) laneView.undo();
                orderList.onSelect (4); grid.cursorRow = 24; showView (View::Pattern);
            }
            workShots (dir);
            selectInstrument (0); shotView ("sample", 560);
            { int syn = -1; for (int i = 0; i < (int) song.instruments.size(); ++i) if (song.instruments[(size_t) i].type == Instrument::Synth) { syn = i; break; }
              if (syn >= 0) { selectInstrument (syn); sampleView.showAdvancedSynth(); shotView ("synth", 900);
                              { const juce::ScopedLock sl (song.lock); song.instruments[(size_t) syn].engine = 1; } sampleView.refresh(); sampleView.showAdvancedSynth(); shotView ("synth_wavetable", 1040);
                              {   // the pop-out window of the filter screen, with a filter that shows something
                                  const Instrument keepPop = song.instruments[(size_t) syn];
                                  { const juce::ScopedLock sl (song.lock); auto& s = song.instruments[(size_t) syn]; s.filtType = Instrument::LowPass; s.cutoff = 900.0f; s.reso = 0.6f; s.fltEnv = 0.35f; }
                                  sampleView.refresh(); sampleView.setBounds (0, 0, 1300, 900); sampleView.testOpenPopout (2); snap (sampleView, "synth_popout"); sampleView.closePopout();
                                  { const juce::ScopedLock sl (song.lock); song.instruments[(size_t) syn] = keepPop; } sampleView.refresh(); }
                              { const juce::ScopedLock sl (song.lock); song.instruments[(size_t) syn].engine = 2; } sampleView.refresh(); sampleView.showAdvancedSynth(); shotView ("synth_granular", 1040);
                              { const juce::ScopedLock sl (song.lock); song.instruments[(size_t) syn].engine = 3; } sampleView.refresh(); sampleView.showAdvancedSynth(); shotView ("synth_additive", 1040);
                              {   // the Layers engine: the five layers (the picture of the manual)
                                  const Instrument keepLay = song.instruments[(size_t) syn];
                                  { const juce::ScopedLock sl (song.lock);
                                    auto& s = song.instruments[(size_t) syn];
                                    Instrument li = synFactoryInstrument (synFactoryIndex (5, "Five Layers"));
                                    li.owner = s.owner; li.sample = std::move (s.sample); s = std::move (li);
                                    s.lyPan[1] = -0.35f; s.lyPan[2] = 0.35f; }
                                  sampleView.refresh(); sampleView.showAdvancedSynth(); shotView ("synth_layers", 1140);
                                  { const juce::ScopedLock sl (song.lock); song.instruments[(size_t) syn] = keepLay; } }
                              {   // the MOD page: an example sound with a few rows in the matrix, a drawn LFO curve and macros (the picture of the manual)
                                  const Instrument keepMod = song.instruments[(size_t) syn];
                                  { const juce::ScopedLock sl (song.lock); fillModExample (song.instruments[(size_t) syn]); }
                                  sampleView.refresh(); sampleView.showAdvancedSynth(); sampleView.showModPage (true); shotView ("synth_mod", 1140);
                                  sampleView.showModPage (false);
                                  { const juce::ScopedLock sl (song.lock); song.instruments[(size_t) syn] = keepMod; } }
                              {   // the FX page with an example chain and the PLAY page with an example (the pictures of the manual, 0.3.126)
                                  const Instrument keepFx = song.instruments[(size_t) syn];
                                  { const juce::ScopedLock sl (song.lock); song.instruments[(size_t) syn].engine = 1; fillFxExample (song.instruments[(size_t) syn]); }
                                  sampleView.refresh(); sampleView.showAdvancedSynth(); sampleView.showSynthPage (2); sampleView.refreshFxPictures(); shotView ("synth_fx", 780);
                                  { const juce::ScopedLock sl (song.lock); song.instruments[(size_t) syn] = keepFx; song.instruments[(size_t) syn].engine = 1; fillPlayExample (song.instruments[(size_t) syn]); }
                                  sampleView.refresh(); sampleView.showSynthPage (3); shotView ("synth_play", 840);
                                  sampleView.showSynthPage (0);
                                  { const juce::ScopedLock sl (song.lock); song.instruments[(size_t) syn] = keepFx; } sampleView.refresh(); }
                              { const juce::ScopedLock sl (song.lock); song.instruments[(size_t) syn].engine = 0; }
                              const Instrument keepSyn = song.instruments[(size_t) syn];   // the analog page with a factory preset ("Sync Bass"), then the instrument as it was
                              { const juce::ScopedLock sl (song.lock); vaApplyPreset (song.instruments[(size_t) syn], vaFindPreset ("Sync Bass")); }
                              sampleView.refresh(); sampleView.showAdvancedSynth(); shotView ("synth_analog", 1040);
                              { const juce::ScopedLock sl (song.lock); song.instruments[(size_t) syn] = keepSyn; } sampleView.refresh(); } }
            showView (View::Pattern);

            {   // the plug-in list ("VST" button of the instrument card), with example plug-ins (the demo song has none)
                const auto keepFetch = instList.fetchPlugins;
                instList.fetchPlugins = [this]
                {
                    std::vector<PluginRow> rows;
                    auto add = [&] (bool inst, const char* name, const char* fmt, const char* preset, const char* io, const juce::String& where, const juce::String& tracks, bool loaded = true)
                    {
                        PluginRow r; r.instrument = inst; r.name = name; r.type = juce::String (inst ? "Instrument (" : "Effect (") + fmt + ")";
                        r.preset = loaded ? juce::String (preset) : juce::String ("not installed here"); r.io = loaded ? io : "-"; r.where = where; r.tracks = tracks; r.loaded = loaded;
                        rows.push_back (r);
                    };
                    add (true,  "Wavetable Synth", "VST2", "PLUCK - Bright", "0/2", "04 Pluck", trackLabel (song, 8));
                    add (true,  "Bass Synth",      "VST3", "BASS - Tube",     "0/2", "05 Bass",  trackLabel (song, 6) + ", " + trackLabel (song, 7));
                    add (false, "Parametric EQ",   "VST2", "Default",         "2/2", "Fx 1", trackLabel (song, 0));
                    add (false, "Plate Reverb",    "VST2", "Big Wet Plate",   "2/2", "Fx 1", trackLabel (song, 3));
                    add (false, "Compressor",      "VST3", "Default",         "4/2", "Fx 2", trackLabel (song, 3));
                    add (false, "Old Chorus",      "VST2", "",                "",    "Fx 3", trackLabel (song, 4), false);
                    add (false, "Limiter",         "VST2", "Master -1 dB",    "2/2", "Fx 1", "Master");
                    return rows;
                };
                instList.setPluginList (true);
                resized(); write (createComponentSnapshot (instCard.expanded (4)), "plugin_list");   // just the Instruments panel
                instList.setPluginList (false);
                instList.fetchPlugins = keepFetch;
            }
            { BeatDialog p (song, grid); snap (p, "beat"); }
            { ColoursPanel p ([] {}); snap (p, "colours"); }
            { const juce::ScopedValueSetter<juce::String> clapDirs (Config::get().clapPaths, "C:\\Program Files\\Common Files\\CLAP");   // (a picture for everyone: no user name in a path)
              ConfigDialog p (deviceManager, keyReader, [] {}); p.setSize (juce::jmax (620, p.getWidth()), juce::jmax (520, p.getHeight()));
              p.setCurrentTabIndex (0); snap (p, "config_general"); p.setCurrentTabIndex (4); snap (p, "config_display"); p.setCurrentTabIndex (5); snap (p, "config_shortcuts"); }
            write (keyPressurePicture(), "config_keypress");
            { PluginPicker p (plugins, true, [] (const juce::PluginDescription&) {}); snap (p, "plugin_picker"); }
            { RackPanel p (song, [] (int, int, PluginAction) {}); p.setBounds (0, 0, 560, 640); snap (p, "rack"); }
            for (const auto& fxShot : { std::pair<int, const char*> { 1, "fx_filter" }, { 6, "fx_compress" }, { 2, "fx_delay" } })   // effect panels, with their example
            {
                EffectSlot keep;
                { const juce::ScopedLock sl (song.lock); auto& f = song.tracks[2].fx[1]; keep = f; resetSlot (f, fxShot.first); if (fxShot.first == 1) { f.p[1] = 1200.0f; f.p[2] = 3.0f; } if (fxShot.first == 2) { f.p[1] = 0.6f; f.p[3] = 0.8f; } }
                { EffectEditor p (song, 2, 1, [] (int, int) {}); snap (p, fxShot.second); }
                { const juce::ScopedLock sl (song.lock); song.tracks[2].fx[1] = keep; }
            }
            { ModMatrixPanel p (song); p.rebuild(); p.setSize (860, 520); snap (p, "modmatrix"); }
            {   // ext.Hardware editor: a drum-machine style instrument with a few controller routes
                int hi;
                {
                    const juce::ScopedLock sl (song.lock);
                    Instrument in; in.type = Instrument::Hardware; in.name = "ext.Hardware"; in.hwPort = "USB MIDI Interface"; in.hwChan = 2; in.hwProgram = 12; in.hwClock = true;
                    { HwRoute r; r.cc = 74; r.src = HwSrcLfo; r.beats = 0.5f; r.shape = 1; r.depth = 0.8f; r.centre = 64; in.hwRoutes.push_back (r); }
                    { HwRoute r; r.cc = 11; r.src = HwSrcTrackLevel; r.srcIdx = 0; r.depth = -1.0f; r.centre = 100; r.lo = 30; r.smooth = 0.05f; in.hwRoutes.push_back (r); }
                    { HwRoute r; r.cc = 91; r.src = HwSrcNoteEnv; r.envTime = 0.4f; r.depth = 0.9f; r.centre = 40; in.hwRoutes.push_back (r); }
                    song.instruments.push_back (std::move (in));
                    hi = (int) song.instruments.size() - 1;
                }
                { HardwarePanel p (song, engine, hwMidi, deviceManager, hi); snap (p, "hardware"); }
                { const juce::ScopedLock sl (song.lock); song.instruments.pop_back(); }
            }
            { TrackEqPanel p (song, 0); p.setBounds (0, 0, 620, 360); snap (p, "eq"); }
            { { const juce::ScopedLock sl (song.lock); song.scaleRoot = 9; song.scaleType = 1; }   // A natural minor, the key of the demo
              PianoRoll p (song, engine, grid, song.leaderOf (8)); p.setSize (1100, 560); snap (p, "pianoroll");
              p.testShowBox (0.03f, 0.42f); snap (p, "pianoroll_select");   // 0.3.184: a selection box over the first chords
              { const juce::ScopedLock sl (song.lock); song.scaleType = -1; song.scaleRoot = 0; } }
            { SongMap p (song, engine); p.setSize (1100, 560); snap (p, "songmap"); }
            { MorphDialog p (song, 0); snap (p, "morph"); }
            { MutateDialog p (song, grid); snap (p, "mutate"); }
            { MarkovDialog p (song, grid); snap (p, "learn"); }
            { ChordDialog p (song, grid); snap (p, "chords"); }
            { SliceDialog p (song, 0); snap (p, "slice"); }
            {   // note effects of a melodic track: minor 7 chords played as an up-and-down arpeggio over two octaves (switched off again after the picture)
                int t = 0;
                for (int i = 0; i < song.numTracks; ++i)
                    if (song.tracks[i].name.containsIgnoreCase ("lead") || song.tracks[i].name.containsIgnoreCase ("chord") || song.tracks[i].name.containsIgnoreCase ("keys")
                        || song.tracks[i].name.containsIgnoreCase ("synth") || song.tracks[i].name.containsIgnoreCase ("pad")) { t = i; break; }
                const int lead = song.leaderOf (t);
                { const juce::ScopedLock sl (song.lock); auto& f = song.tracks[lead].nfx; f.on = true; f.stack = 10; f.arp = 3; f.arpRate = 4; f.arpOct = 2; f.gate = 60; }
                { NoteFxDialog p (song, grid, t); snap (p, "note_effects"); }
                { const juce::ScopedLock sl (song.lock); song.tracks[lead].nfx = NoteFx {}; }
            }
            {   // audio to notes: a piano take with chords
                const std::vector<FtPolyNote> chords { { 0.3, 1.5, 48 }, { 0.3, 1.5, 60 }, { 0.3, 1.5, 64 }, { 0.3, 1.5, 67 }, { 1.8, 3.0, 45 }, { 1.8, 3.0, 57 }, { 1.8, 3.0, 60 }, { 1.8, 3.0, 64 },
                                                       { 3.3, 4.5, 41 }, { 3.3, 4.5, 53 }, { 3.3, 4.5, 57 }, { 3.3, 4.5, 60 }, { 4.8, 6.0, 43 }, { 4.8, 6.0, 59 }, { 4.8, 6.0, 62 }, { 4.8, 6.0, 67 } };
                AudioToNotesDialog p (song, grid);
                p.testShow (ftPolyTake (chords, 44100.0, 6.6), 44100.0, "piano chords.wav", 2);
                snap (p, "audio_to_notes_chords");
            }
            {   // the pitch editor: a sung line, three notes changed (two moved, one straightened)
                std::vector<FtVoiceNote> seq;
                const int vn[8] = { 65, 63, 60, 60, 58, 63, 65, 68 };
                for (int n : vn) seq.push_back ({ (double) n, 0.45, 0.05 });
                const auto take = ftRealVoice (seq, 44100.0, 5, 12.0);
                juce::String msg;
                auto found = ped::detect (take, 44100.0, 0.5f, 1, msg);
                for (size_t i = 0; i < found.size(); ++i) { if (i == 3) found[i].dst = found[i].src + 2.0; if (i == 5) found[i].straight = 1.0f; if (i == 6) found[i].dst = found[i].src - 3.0; }
                PitchEditPanel p (song, engine, 0, 0, 0, {});
                p.testShow (found, take.getNumSamples() / 44100.0, msg);
                snap (p, "pitch_edit");
            }
            if (libRoot.isDirectory())   // the indexed sample library, on a made-up folder, as a loop search around the tempo of the song
            {
                const auto cache = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tk_manual_lib.json");
                cache.deleteFile();
                SampleIndex idx (cache);
                idx.setRoot (libRoot); idx.scanBlocking (180000);
                SampleLibraryBrowser::withDemoFilters (3, "118", "130", [&]
                {
                    SampleLibraryBrowser p ("Load sample", idx, nullptr, 124.0f, 9, 1, [] (const juce::File&) {}, {});
                    p.setSize (1196, 736);
                    snap (p, "library");
                });
                cache.deleteFile();
            }
            { ResampleDialog p; snap (p, "resample"); }
            { PerformPanel p (song, engine); p.setSize (760, 520); snap (p, "perform"); }
            // (no screenshot of the co-op dialog: it shows the user name and network address of this computer)
            { RecordPanel p (deviceManager); p.plainNames(); snap (p, "record"); }
            { RecordPanel::WithSong ws; ws.play = [] (int, bool) {}; ws.stop = [] {}; ws.played = [] { return (juce::int64) 0; }; ws.late = [] { return 0; }; RecordPanel p (deviceManager, ws); p.plainNames(); snap (p, "record_track"); }
            { history.reset (song); { const juce::ScopedLock sl (song.lock); song.patterns[0].at (3, 2).note = 50; } for (int i = 0; i < 6; ++i) history.poll (song);
              { const juce::ScopedLock sl (song.lock); song.bpm += 4.0f; } for (int i = 0; i < 6; ++i) history.poll (song);
              HistoryPanel p (history); p.setSize (520, 460); snap (p, "history"); }
            {   // tracks that play through the same channel, with what they send into it (the picture of the manual); last, because it plays the song
                deviceManager.removeAudioCallback (&player);
                { const juce::ScopedLock sl (song.lock); song.tracks[2].mixOut = 1; song.tracks[4].mixOut = 3; song.tracks[5].mixOut = 3; }
                engine.prepareToPlay (512, 44100.0);
                engine.play (4, 0);
                juce::AudioBuffer<float> b (2, 512); juce::AudioSourceChannelInfo info (&b, 0, 512);
                for (int i = 0; i < 1500; ++i)   // up to a moment where the clap and a hat or percussion have just played
                {
                    b.clear(); engine.getNextAudioBlock (info);
                    if (i > 200 && engine.getRoutedLevel (2) > 0.15f && juce::jmax (engine.getRoutedLevel (4), engine.getRoutedLevel (5)) > 0.08f) break;
                }
                showView (View::Mixer); mixer.refresh(); shotMain ("mixer_groups");
                engine.stop();
            }
            newShots (dir); loadDemo (2);   // (0.3.267; a module is opened for one of them)
            // the Visual synth's window (drawn by the graphics card, so it comes a moment later), then the end
            visualManualShot (visualSynth(), dir.getChildFile ("visual_synth.png"), [] { juce::JUCEApplication::getInstance()->quit(); });
        });
    }
    if (args.contains ("--shot-promo-decode")) // dev (0.3.250): <sound file> --promo-wav <wav>: decode a sound file (MP3 ...) with Media Foundation into a 16-bit WAV, then quit
        juce::MessageManager::callAsync ([in = juce::File (argValue ("--shot-promo-decode")), out = juce::File (argValue ("--promo-wav"))]
        {
            std::vector<float> l, r; double rate = 0.0; juce::String err;
            if (VideoReader::readAudio (in, l, r, rate, err))
            {
                juce::AudioBuffer<float> b (2, (int) l.size());
                b.copyFrom (0, 0, l.data(), (int) l.size()); b.copyFrom (1, 0, r.data(), (int) r.size());
                out.deleteFile();
                juce::WavAudioFormat wav;
                if (auto os = out.createOutputStream())
                    if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (os.get(), rate, 2, 16, {}, 0))) { os.release(); w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
            }
            else out.withFileExtension ("txt").replaceWithText (err);
            juce::JUCEApplication::getInstance()->quit();
        });
    if (args.contains ("--shot-film")) // dev: the raw material of the fourth promotional film (PromoFilm.inc), then quits
        juce::Timer::callAfterDelay (1500, [this, dir = juce::File (argValue ("--shot-film"))] { makeFilm (dir); });
    if (args.contains ("--shot-lesson")) // dev: the raw material of the tutorial film (LessonFilm.inc), then quits
        juce::Timer::callAfterDelay (1500, [this, dir = juce::File (argValue ("--shot-lesson"))] { makeLesson (dir); });
    if (args.contains ("--shot-techno")) // dev: the raw material of the techno tutorial (TechnoFilm.inc), then quits
        juce::Timer::callAfterDelay (1500, [this, dir = juce::File (argValue ("--shot-techno")), script = juce::File (argValue ("--techno-script"))] { makeTechno (dir, script); });
    if (args.contains ("--shot-plates")) // dev: screens and looks for the second promotional film (PromoPlates.inc), then quits
        juce::Timer::callAfterDelay (1500, [this, dir = juce::File (argValue ("--shot-plates"))] { makePlates (dir); });
    if (args.contains ("--shot-promo")) // dev (0.3.249): a 60 s promotional film of the app into the given folder (PromoMaker.inc), then quits
        juce::Timer::callAfterDelay (1500, [this, dir = juce::File (argValue ("--shot-promo"))] { makePromo (dir); });
    if (args.contains ("--shot-analyser")) // dev: plays the demo and snapshots the mix analyser window
    {
        juce::Timer::callAfterDelay (1500, [this, file = juce::File (argValue ("--shot-analyser"))]
        {
            loadDemo (true);
            showAnalyser();
            playSong();
            juce::Timer::callAfterDelay (9000, [this, file]
            {
                if (analyserWin != nullptr)
                {
                    auto img = analyserWin->createComponentSnapshot (analyserWin->getLocalBounds());
                    juce::PNGImageFormat png;
                    juce::FileOutputStream out (file);
                    if (out.openedOk()) { out.setPosition (0); out.truncate(); png.writeImageToStream (img, out); }
                }
                juce::JUCEApplication::getInstance()->quit();
            });
        });
    }
    if (args.contains ("--loadsample-shot")) // dev: opens the "Load sample" browser, logs how long that took and snapshots the dialog
    {
        juce::Timer::callAfterDelay (2000, [this, file = juce::File (argValue ("--loadsample-shot")), pick = juce::File (argValue ("--ls-file"))]
        {
            const auto log = file.withFileExtension ("txt");
            log.replaceWithText ("opening\n");
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            const bool grain = juce::JUCEApplication::getCommandLineParameters().contains ("--ls-grain");
            if (grain)
            {
                { const juce::ScopedLock sl (song.lock); Instrument ni; ni.name = "Grain test"; ni.engine = 2; song.instruments.push_back (ni); }
                const int inst = (int) song.instruments.size() - 1;
                instList.refresh (inst);
                openInstrumentEditor (inst);
                sampleView.onChooseGrain (inst);
            }
            else loadSampleDialog();
            log.appendText ("opened in " + juce::String (juce::Time::getMillisecondCounterHiRes() - t0, 1) + " ms\n");
            juce::Timer::callAfterDelay (2500, [this, file, log, pick]
            {
                if (pick.existsAsFile())   // pick a file like the user would: select it (pre-listen), then press Open
                {
                    if (auto* c = juce::Component::getCurrentlyModalComponent())
                        {
                            std::function<juce::FileBrowserComponent* (juce::Component*)> find = [&find] (juce::Component* p) -> juce::FileBrowserComponent*
                            {
                                if (auto* fb = dynamic_cast<juce::FileBrowserComponent*> (p)) return fb;
                                for (auto* ch : p->getChildren()) if (auto* r = find (ch)) return r;
                                return nullptr;
                            };
                            if (auto* fb = find (c))
                            {
                                auto t1 = juce::Time::getMillisecondCounterHiRes();
                                fb->setRoot (pick.getParentDirectory());
                                fb->setFileName (pick.getFileName());
                                log.appendText ("root set in " + juce::String (juce::Time::getMillisecondCounterHiRes() - t1, 1) + " ms\n");
                                t1 = juce::Time::getMillisecondCounterHiRes();
                                if (samplePreview != nullptr) samplePreview->selectedFileChanged (pick);
                                log.appendText ("preview started in " + juce::String (juce::Time::getMillisecondCounterHiRes() - t1, 1) + " ms\n");
                                juce::Timer::callAfterDelay (1500, [this, c = juce::Component::SafePointer<juce::Component> (c), log]
                                {
                                    log.appendText ("pressing Open\n");
                                    const auto t2 = juce::Time::getMillisecondCounterHiRes();
                                    if (c != nullptr) c->exitModalState (1);
                                    juce::Timer::callAfterDelay (1500, [this, log, t2]
                                    {
                                        const auto& in = song.instruments.back();
                                        log.appendText ("after Open (" + juce::String (juce::Time::getMillisecondCounterHiRes() - t2, 1) + " ms): last instrument " + in.name + " type " + juce::String ((int) in.type)
                                                        + " engine " + juce::String (in.engine) + " grSource " + juce::String (in.grSource) + " frames " + juce::String (in.sample.getNumSamples()) + "\n");
                                        juce::JUCEApplication::getInstance()->systemRequestedQuit();
                                    });
                                });
                                return;
                            }
                        }
                    log.appendText ("no browser found\n");
                }
                auto& d = juce::Desktop::getInstance();
                for (int i = 0; i < d.getNumComponents(); ++i)
                {
                    auto* c = d.getComponent (i);
                    log.appendText ("window " + juce::String (i) + ": " + c->getName() + " " + c->getBounds().toString() + (c->isCurrentlyModal() ? " modal" : "") + "\n");
                }
                if (auto* m = juce::Component::getCurrentlyModalComponent())
                    log.appendText ("modal: " + m->getName() + " " + m->getBounds().toString() + (m->getParentComponent() == this ? " inside the main window " : " own window ")
                                    + getLocalBounds().toString() + (m->isShowing() ? " showing" : " hidden") + "\n");
                {
                    const auto img = createComponentSnapshot (getLocalBounds());
                    juce::FileOutputStream os (file); os.setPosition (0); os.truncate();
                    juce::PNGImageFormat().writeImageToStream (img, os);
                }
                log.appendText ("done\n");
                juce::JUCEApplication::getInstance()->systemRequestedQuit();
            });
        });
    }
    if (args.contains ("--mixfix-shot")) // dev: plays the demo, presses "Auto-fix all" in the mix analyser, snapshots it, then undoes the fix
    {
        juce::Timer::callAfterDelay (1500, [this, file = juce::File (argValue ("--mixfix-shot"))]
        {
            loadDemo (true);
            showAnalyser();
            playSong();
            juce::Timer::callAfterDelay (8000, [this, file]
            {
                auto* ma = analyserWin != nullptr ? dynamic_cast<MixAnalyser*> (analyserWin->getContentComponent()) : nullptr;
                auto describe = [this]
                {
                    juce::String s;
                    s << "master " << juce::String (song.masterVol, 3) << " mods " << (int) song.mods.size();
                    for (int t = 0; t < song.numTracks; ++t)
                    {
                        const auto& tr = song.tracks[t];
                        int fx = 0;
                        for (int k = 0; k < kNumFxSlots; ++k) fx += tr.fx[k].type != 0 ? 1 : 0;
                        s << " | " << t << ": pan " << juce::String (tr.pan, 2) << " eq " << (tr.eqOn ? 1 : 0) << " "
                          << juce::String (tr.eqGain[0], 1) << "/" << juce::String (tr.eqGain[1], 1) << "/" << juce::String (tr.eqGain[2], 1)
                          << " fx " << fx << " dc " << (tr.dcRemove ? 1 : 0);
                    }
                    return s;
                };
                const juce::String before = describe();
                const int n = ma != nullptr ? ma->autoFixAll() : -1;
                const juce::String after = describe(), status = ma != nullptr ? ma->fixStatus() : juce::String();
                juce::Timer::callAfterDelay (2500, [this, file, before, after, status, n, describe]
                {
                    auto* ma2 = analyserWin != nullptr ? dynamic_cast<MixAnalyser*> (analyserWin->getContentComponent()) : nullptr;
                    if (analyserWin != nullptr)
                    {
                        auto img = analyserWin->createComponentSnapshot (analyserWin->getLocalBounds());
                        juce::PNGImageFormat png;
                        juce::FileOutputStream out (file);
                        if (out.openedOk()) { out.setPosition (0); out.truncate(); png.writeImageToStream (img, out); }
                    }
                    const juce::String later = describe() + "\r\nstatus then: " + (ma2 != nullptr ? ma2->fixStatus() : juce::String());
                    file.withFileExtension ("later.txt").replaceWithText (later);
                    const bool undone = ma2 != nullptr && ma2->undoLastFix();
                    const juce::String back = describe();
                    file.withFileExtension ("txt").replaceWithText ("fixes: " + juce::String (n) + "\r\nstatus: " + status + "\r\nbefore: " + before
                                                                    + "\r\nafter:  " + after + "\r\nundone: " + juce::String (undone ? "yes" : "no") + "\r\nback:   " + back
                                                                    + "\r\nrestored: " + juce::String (back == before ? "yes" : "NO") + "\r\n");
                    juce::JUCEApplication::getInstance()->quit();
                });
            });
        });
    }
    if (args.contains ("--shot-songmap")) // dev: snapshot of the song map for an arrangement with a long unchanged repeat
    {
        juce::Timer::callAfterDelay (1500, [this, file = juce::File (argValue ("--shot-songmap"))]
        {
            loadDemo (true);
            {
                const juce::ScopedLock sl (song.lock);
                const int np = (int) song.patterns.size();
                std::vector<int> o;
                for (int i = 0; i < 5; ++i) o.push_back (0);
                for (int i = 1; i < juce::jmin (np, 4); ++i) { o.push_back (i); o.push_back (i); }
                o.push_back (0);
                song.order = o;
                song.patterns[0].name = "Intro"; if (np > 1) song.patterns[1].name = "Verse";
            }
            SongMap sm (song, engine);
            sm.currentSlot = [] { return 2; };
            sm.setSize (1040, 700);
            sm.setLookAndFeel (&laf);
            auto img = sm.createComponentSnapshot (sm.getLocalBounds());
            juce::PNGImageFormat png;
            juce::FileOutputStream out (file);
            if (out.openedOk()) { out.setPosition (0); out.truncate(); png.writeImageToStream (img, out); }
            sm.setLookAndFeel (nullptr);
            juce::JUCEApplication::getInstance()->quit();
        });
    }
    if (args.contains ("--neuro-ogg")) // dev: see packNeuroSamples (--neuro-q 0-10, default 5)
    {
        packNeuroSamples (juce::File (argValue ("--neuro-ogg")), args.contains ("--neuro-q") ? argValue ("--neuro-q").getIntValue() : 5);
        juce::JUCEApplication::getInstance()->quit();
    }
    if (args.contains ("--test-linux-export")) // dev: the MP3 and video export of the Linux version: <folder> [--ffmpeg <program>] [--lame <library>]
    {
        const juce::File folder (argValue ("--test-linux-export"));
        const auto report = testLinuxExport (folder, args.contains ("--ffmpeg") ? argValue ("--ffmpeg") : juce::String(), args.contains ("--lame") ? argValue ("--lame") : juce::String());
        folder.getChildFile ("report.txt").replaceWithText (report);
        juce::JUCEApplication::getInstance()->quit();
    }
    if (args.contains ("--test-crypto")) // dev: known-answer tests of the co-op crypto primitives
    {
        juce::File (argValue ("--test-crypto")).replaceWithText (crypto::selfTest());
        juce::JUCEApplication::getInstance()->quit();
    }
    if (args.contains ("--test-steam")) // dev: signs in to Steam, lists friends, hosts and connects to ourselves through the relay
    {
        auto out = juce::File (argValue ("--test-steam"));
        auto log = std::make_shared<juce::String>();
        juce::String err;
        auto& sn = SteamNet::get();
        if (! sn.init (err)) { *log << "init failed: " << err << "\n"; out.replaceWithText (*log); juce::JUCEApplication::getInstance()->quit(); }
        else
        {
            *log << "steam ok, id " << juce::String ((juce::int64) sn.myId()) << ", name " << sn.myName() << "\n";
            const auto fr = sn.getFriends();
            *log << "friends: " << (int) fr.size() << "\n";
            for (size_t i = 0; i < fr.size() && i < 5; ++i) *log << "  " << fr[i].name << (fr[i].online ? " (online)" : "") << "\n";
            auto got = std::make_shared<int>(0);
            sn.listen ([log, got] (std::shared_ptr<CoopStream> s) { *log << "host: incoming " << s->peerName() << "\n"; ++*got; });
            sn.connect (sn.myId(), [log] (std::shared_ptr<CoopStream> s, const juce::String& e) { *log << (s ? "self connect OK\n" : "self connect failed: " + e + "\n"); });
            juce::Timer::callAfterDelay (12000, [out, log] { out.replaceWithText (*log); juce::JUCEApplication::getInstance()->quit(); });
        }
    }
    if (args.contains ("--test-steam-coop")) // dev: a full co-op session through Steam inside this process (host song A, guest song B, connected to our own Steam ID)
    {
        auto out = juce::File (argValue ("--test-steam-coop"));
        auto A = std::make_shared<Song>(), B = std::make_shared<Song>();
        auto H = std::make_shared<CoopSession> (*A), G = std::make_shared<CoopSession> (*B);
        auto log = std::make_shared<juce::String>();
        juce::String err;
        A->patterns.emplace_back (64); B->patterns.emplace_back (64); A->order = { 0 }; B->order = { 0 };
        A->patterns[0].at (5, 2).note = 61; A->bpm = 133.0f;
        A->instruments.push_back (Instrument {});
        { auto& in = A->instruments.back(); in.type = Instrument::Sampler; in.name = "HostSample"; in.sample.setSize (1, 5000); for (int i = 0; i < 5000; ++i) in.sample.setSample (0, i, std::sin (i * 0.03f) * 0.4f); }
        *log << "host: " << (H->hostSteam ("Hosty", "pw-test", err) ? "ok" : "failed " + err) << "\n";
        const auto code = H->getSessionCode();
        *log << "code: " << code << "\n";
        *log << "join: " << (G->joinSteam (code, "Guesty", "pw-test", err) ? "ok" : "failed " + err) << "\n";
        juce::Timer::callAfterDelay (9000, [=]
        {
            *log << "guest joined: " << (int) G->isJoined() << ", status: " << G->getStatus() << "\n";
            *log << "guest sees bpm " << juce::String (B->bpm, 1) << ", p0(5,2) note " << B->patterns[0].at (5, 2).note << ", instruments " << (int) B->instruments.size()
                 << ", last sample len " << (B->instruments.empty() ? -1 : B->instruments.back().sample.getNumSamples()) << "\n";
            { const juce::ScopedLock sl (B->lock); B->patterns[0].at (6, 3).note = 77; B->patterns[0].at (6, 3).inst = 0; }
            juce::Timer::callAfterDelay (3000, [=]
            {
                *log << "host sees guest edit p0(6,3) note " << A->patterns[0].at (6, 3).note << "\n";
                *log << "peers on host: " << (int) H->getPeers().size() << "\n";
                G->stop(); H->stop();
                out.replaceWithText (*log);
                juce::Timer::callAfterDelay (500, [A, B, H, G] { juce::JUCEApplication::getInstance()->quit(); });
            });
        });
    }
    if (args.contains ("--coop-test")) // dev: two-instance co-op test; value "host:PORT" or "guest:PORT", result log goes to --coop-out FILE
    {
        const auto spec = argValue ("--coop-test");
        const bool isHost = spec.startsWith ("host");
        const bool viaSteam = spec.endsWith (":steam");
        const int port = spec.fromFirstOccurrenceOf (":", false, false).getIntValue();
        auto out = juce::File (argValue ("--coop-out"));
        auto log = std::make_shared<juce::String>();
        auto L = [log] (const juce::String& s) { *log << s << "\n"; };
        auto dumpState = [this, L] (const char* tag)
        {
            const juce::ScopedLock sl (song.lock);
            L (juce::String (tag) + ": bpm " + juce::String (song.bpm, 1) + ", patterns " + juce::String ((int) song.patterns.size()) + ", instruments " + juce::String ((int) song.instruments.size())
               + ", p0(5,2) note " + juce::String (song.patterns[0].at (5, 2).note) + ", p1(6,3) note " + juce::String (song.patterns.size() > 1 ? song.patterns[1].at (6, 3).note : -9)
               + ", track1 name '" + song.tracks[1].name + "', last inst sample len " + juce::String (song.instruments.back().sample.getNumSamples())
               + ", p0(9,4) note " + juce::String (song.patterns[0].at (9, 4).note)
               + ", mute t0 " + juce::String ((int) song.tracks[0].mute) + " t3 " + juce::String ((int) song.tracks[3].mute)
               + ", clip gain " + juce::String (song.patterns[0].clips.empty() ? 0.0f : song.patterns[0].clips[0].gain, 2) + ", clips " + juce::String ((int) song.patterns[0].clips.size()) + " of " + juce::String (song.patterns[0].clips.empty() || song.patterns[0].clips[0].src == nullptr ? 0 : song.patterns[0].clips[0].src->audio.getNumSamples())
               + " samples, impulse " + juce::String (song.masterFx[7].impulse == nullptr ? 0 : song.masterFx[7].impulse->audio.getNumSamples()) + ", hq " + juce::String ((int) song.hqSound) + ", meter " + juce::String (song.sigNum) + "/" + juce::String (song.sigDen)
               + ", side " + juce::String (song.tracks[2].fx[7].side)
               + ", tracks " + juce::String (song.numTracks) + " '" + song.tracks[2].name + "', takes " + [this] { juce::String s; for (auto& k : song.patterns[0].clips) s << k.track << ":" << k.numTakes() << "/" << k.take << "/" << k.bpm << " "; return s; }()
               + ", owner first '" + song.instruments[0].owner + "' last '" + song.instruments.back().owner + "'");
        };
        auto finish = [this, out, log] { out.replaceWithText (*log); juce::JUCEApplication::getInstance()->quit(); };
        coop.onHostLeft = [L] (const juce::String& m) { L ("onHostLeft: " + m); };
        const bool readOnlyTest = spec.startsWith ("hostro");
        if (spec.startsWith ("guestbad")) // wrong password 5x (each is refused), then even the right password is locked out
        {
            auto attempt = std::make_shared<int>(0);
            auto next = std::make_shared<std::function<void()>>();
            *next = [this, attempt, next, port, L, finish]
            {
                const int n = *attempt;
                if (n >= 7) { finish(); return; }
                juce::String err;
                const juce::String pw = n < 5 ? "wrong-pass-" + juce::String (n) : "test-pass-1";
                coop.onHostLeft = [this, attempt, next, L, n] (const juce::String& m) { L ("attempt " + juce::String (n) + ": " + m); ++*attempt; juce::Timer::callAfterDelay (500, *next); };
                if (! coop.join ("127.0.0.1", port, "Mallory", pw, err)) { L ("attempt " + juce::String (n) + " join failed: " + err); ++*attempt; juce::Timer::callAfterDelay (500, *next); }
                else if (n == 6) { L ("attempt 6 connected?! status: " + coop.getStatus()); }
            };
            juce::Timer::callAfterDelay (4000, *next);
        }
        else if (isHost)
        {
            juce::Timer::callAfterDelay (1500, [this, port, L, dumpState, finish, readOnlyTest, viaSteam]
            {
                juce::String err;
                L ((viaSteam ? coop.hostSteam ("HostUser", "test-pass-1", err) : coop.host (port, "HostUser", "test-pass-1", err)) ? "hosting" : "host failed: " + err);
                if (readOnlyTest) { coop.setReadOnly (true); L ("host set guests read-only"); }
                auto waitStart = juce::Time::getMillisecondCounter();
                auto poll = std::make_shared<std::function<void()>>();
                *poll = [this, L, dumpState, finish, waitStart, poll]
                {
                    if (coop.numLinks() < 1)
                    {
                        if (juce::Time::getMillisecondCounter() - waitStart > 40000) { L ("no guest joined"); finish(); return; }
                        juce::Timer::callAfterDelay (300, *poll);
                        return;
                    }
                    L ("guest joined");
                    juce::Timer::callAfterDelay (1500, [this, L, dumpState, finish]
                    {
                        { const juce::ScopedLock sl (song.lock); song.patterns[0].at (5, 2).note = 61; song.patterns[0].at (5, 2).inst = 0; song.bpm = 111.0f; song.tracks[0].mute = true;
                          AudioClip k; k.track = 4; k.row = 3; k.src = hqRamp (2.0, 44100.0); k.length = 2.0; song.patterns[0].clips.push_back (k);   // (0.3.264)
                          juce::AudioBuffer<float> ir (2, 5000); ir.clear(); ir.setSample (0, 10, 1.0f);
                          song.masterFx[7].type = 13; hqDefaults (song.masterFx[7]); song.masterFx[7].impulse = ImpulseFile::make ("ir", std::move (ir), 44100.0);
                          song.tracks[2].fx[7].type = 6; hqDefaults (song.tracks[2].fx[7]); song.tracks[2].fx[7].side = 1; song.hqSound = ! song.hqSound; song.sigNum = 3; }
                        {   // (0.3.266) a clip with two takes that follows the tempo, and a little later a track that is moved
                            const juce::ScopedLock sl (song.lock); AudioClip k; k.track = 6; k.row = 0; k.length = 1.5; k.bpm = 100.0f; k.mode = 3;
                            auto tk = std::make_shared<std::vector<ClipTake>>(); tk->push_back ({ hqRamp (1.5, 44100.0), 0.0 }); tk->push_back ({ hqRamp (1.7, 44100.0), 0.1 }); k.src = (*tk)[1].src; k.take = 1; k.takes = tk;
                            song.patterns[0].clips.push_back (k);
                        }
                        juce::Timer::callAfterDelay (1600, [this, L] { const auto name = song.tracks[6].name; trackCommand (TrackLeft, 6); L ("host moved track 7 to the left: " + name + " is now at 6: " + juce::String ((int) (song.tracks[5].name == name))); });
                        L ("host edited p0 and bpm");
                        juce::Timer::callAfterDelay (8500, [this, L, dumpState, finish]
                        {
                            dumpState ("host sees guest edits");
                            juce::Timer::callAfterDelay (2000, [this, L, dumpState, finish]
                            {
                                L ("fingerprint " + juce::String ((juce::int64) coop.songFingerprint()) + " " + coop.componentHashes());
                                juce::Timer::callAfterDelay (1500, [this, L, dumpState, finish]
                                {
                                    coop.stop(); L ("host stopped the session");
                                    juce::Timer::callAfterDelay (6000, [L, finish] { finish(); });
                                });
                            });
                        });
                    });
                };
                (*poll)();
            });
        }
        else
        {
            juce::Timer::callAfterDelay (4000, [this, port, L, dumpState, finish, viaSteam]
            {
                juce::String err;
                juce::String mySteam; if (viaSteam) { SteamNet::get().init (err); mySteam = juce::String ((juce::int64) SteamNet::get().myId()); }
                L ((viaSteam ? coop.joinSteam (mySteam, "GuestUser", "test-pass-1", err) : coop.join ("127.0.0.1", port, "GuestUser", "test-pass-1", err)) ? "joining" : "join failed: " + err);
                auto waitStart = juce::Time::getMillisecondCounter();
                auto poll = std::make_shared<std::function<void()>>();
                *poll = [this, L, dumpState, finish, waitStart, poll]
                {
                    if (! coop.isJoined())
                    {
                        if (juce::Time::getMillisecondCounter() - waitStart > 30000) { L ("never joined: " + coop.getStatus()); finish(); return; }
                        juce::Timer::callAfterDelay (300, *poll);
                        return;
                    }
                    L ("joined, readOnly=" + juce::String ((int) coop.isReadOnly()));
                    dumpState ("guest after welcome");
                    juce::Timer::callAfterDelay (5000, [this, L, dumpState, finish]
                    {
                        dumpState ("guest sees host edits");
                        {
                            const juce::ScopedLock sl (song.lock);
                            if (song.patterns.size() < 2) song.patterns.emplace_back (64);   // (a fresh start has one pattern)
                            if (! song.patterns[0].clips.empty()) song.patterns[0].clips[0].gain = 0.5f;
                            song.patterns[1].at (6, 3).note = 55; song.patterns[1].at (6, 3).inst = 0;
                            song.tracks[1].name = "GuestTrack"; song.tracks[3].mute = true;
                            Instrument in; in.type = Instrument::Sampler; in.name = "GuestSample"; in.source = "C:/does/not/exist/guest.wav"; /* loaded from a file on the guest */
                            in.sample.setSize (1, 1234);
                            for (int i = 0; i < 1234; ++i) in.sample.setSample (0, i, std::sin (i * 0.05f) * 0.5f);
                            song.instruments.push_back (std::move (in));
                        }
                        { const int n = song.numTracks; trackCommand (TrackDup, 1); L ("guest duplicated track 2: " + juce::String (n) + " -> " + juce::String (song.numTracks)); }
                        L ("guest edited p1, track name, added a sample instrument");
                        juce::Timer::callAfterDelay (6000, [this, L, dumpState, finish]
                        {
                            L ("fingerprint " + juce::String ((juce::int64) coop.songFingerprint()) + " " + coop.componentHashes());
                            auto waitStart = juce::Time::getMillisecondCounter();
                            auto poll2 = std::make_shared<std::function<void()>>();
                            *poll2 = [this, L, dumpState, finish, waitStart, poll2]
                            {
                                if (coop.getRole() != CoopSession::Role::None)
                                {
                                    if (juce::Time::getMillisecondCounter() - waitStart > 15000) { L ("host never left"); finish(); return; }
                                    juce::Timer::callAfterDelay (200, *poll2);
                                    return;
                                }
                                L ("session ended on the guest side");
                                dumpState ("guest after host left");
                                { const juce::ScopedLock sl (song.lock); song.patterns[0].at (9, 4).note = 70; song.patterns[0].at (9, 4).inst = 0; }
                                dumpState ("guest keeps editing alone");
                                finish();
                            };
                            (*poll2)();
                        });
                    });
                };
                (*poll)();
            });
        }
    }
    if (args.contains ("--test-fps")) // dev: plays the song and counts vblank callbacks / grid paints per second
    {
        if (args.contains ("--gdi")) juce::Timer::callAfterDelay (3000, [this] { if (auto* pe = getPeer()) pe->setCurrentRenderingEngine (0); });   // dev: compare with the software renderer
        juce::Timer::callAfterDelay (9000, [this, stepMode = args.contains ("--step")] { grid.smooth = ! stepMode; playSong(); });
        juce::Timer::callAfterDelay (13000, [this] { grid.dbgPaintCount = 0; grid.dbgVblankCount = 0; grid.dbgMaxGap = 0; grid.dbgA.clear(); grid.dbgB.clear(); grid.dbgStep.clear(); grid.dbgRecord = true; });
        juce::Timer::callAfterDelay (19000, [this, out = juce::File (argValue ("--test-fps"))]
        {
            auto stats = [] (const std::vector<double>& v)
            {
                std::vector<double> d;
                for (size_t i = 1; i < v.size(); ++i) { const double x = v[i] - v[i - 1]; if (x > 0 && x < 0.5) d.push_back (x); }
                if (d.empty()) return juce::String ("n/a");
                double m = 0; for (auto x : d) m += x; m /= (double) d.size();
                double var = 0; for (auto x : d) var += (x - m) * (x - m); var /= (double) d.size();
                return "mean step " + juce::String (m * 12.0, 3) + " px, stddev " + juce::String (std::sqrt (var) * 12.0, 3) + " px (" + juce::String ((int) d.size()) + " steps)";
            };
            auto* pe = getPeer();
            out.replaceWithText ("vblanks/s " + juce::String (grid.dbgVblankCount / 6.0, 1) + "\npaints/s " + juce::String (grid.dbgPaintCount / 6.0, 1) + "\nmax gap between paints ms " + juce::String (grid.dbgMaxGap, 1)
                                 + "\nfocused " + juce::String (pe != nullptr && pe->isFocused() ? 1 : 0) + "\npaint-time glide: " + stats (grid.dbgA) + "\nvsync-time glide: " + stats (grid.dbgB) + "\nstep mode: rows seen " + juce::String ((int) grid.dbgStep.size()) + ", expected row time " + juce::String (grid.dbgStepMs, 1) + " ms, " + [&] { std::vector<double> d; for (size_t i = 1; i < grid.dbgStep.size(); ++i) d.push_back (grid.dbgStep[i] - grid.dbgStep[i - 1]); if (d.empty()) return juce::String ("n/a"); double m = 0; for (auto x : d) m += x; m /= (double) d.size(); double v = 0; for (auto x : d) v += (x - m) * (x - m); return "mean interval " + juce::String (m, 2) + " ms, stddev " + juce::String (std::sqrt (v / (double) d.size()), 2) + " ms"; }() + [&] { auto c = grid.dbgCost; if (c.empty()) return juce::String ("\npaint cost: n/a"); std::sort (c.begin(), c.end(), [] (auto& a, auto& b) { return a.all < b.all; }); double sr = 0, sa = 0, sh = 0, sall = 0; int slow = 0; for (auto& x : c) { sr += x.rows; sa += x.autom; sh += x.head; sall += x.all; if (x.all > 8.0) ++slow; } const double n = (double) c.size(); return "\npaint cost ms: mean " + juce::String (sall / n, 2) + " (rows " + juce::String (sr / n, 2) + ", automation " + juce::String (sa / n, 2) + ", header " + juce::String (sh / n, 2) + "), median " + juce::String (c[c.size() / 2].all, 2) + ", 95% " + juce::String (c[(size_t) (n * 0.95)].all, 2) + ", worst " + juce::String (c.back().all, 2) + ", over 8 ms: " + juce::String (slow) + " of " + juce::String ((int) c.size()); }() + "\nscale " + juce::String (juce::Desktop::getInstance().getGlobalScaleFactor()) + " dpi-scale " + juce::String (pe != nullptr ? pe->getPlatformScaleFactor() : 0.0) + "\n");
            juce::JUCEApplication::getInstance()->quit();
        });
    }
    if (args.contains ("--test-glide")) // dev: samples the extrapolated play position every ~4 ms for 14 s and reports backward / forward jumps
    {
        juce::Timer::callAfterDelay (1500, [this, out = juce::File (argValue ("--test-glide"))]
        {
            playSong();
            struct St { double last = -1, minD = 1e9, maxD = -1e9; int back = 0, n = 0; double t0 = 0; juce::String worst; int engOrder = 0; double engT = 0, lastNow = 0; bool waiting = false; juce::String switches; };
            auto st = std::make_shared<St>();
            st->t0 = juce::Time::getMillisecondCounterHiRes();
            auto tick = std::make_shared<std::function<void()>>();
            *tick = [this, st, tick, out]
            {
                const double now = juce::Time::getMillisecondCounterHiRes();
                if (st->lastNow > 0 && now - st->lastNow > 25.0) st->switches << "stall " << juce::String (now - st->lastNow, 0) << " ms at t=" << juce::String ((now - st->t0) / 1000.0, 2) << " s\n";
                st->lastNow = now;
                if (engine.getOrderPos() != st->engOrder) { st->engOrder = engine.getOrderPos(); st->engT = now; st->waiting = true; }
                if (st->waiting && grid.orderIndex == st->engOrder) { st->waiting = false; st->switches << "notify " << juce::String (grid.dbgNotifyMs, 1) << " ms, worst paint " << juce::String (grid.dbgPaintMs, 1) << " ms; engine order " << st->engOrder << " -> grid shows it after " << juce::String (now - st->engT, 0) << " ms\n"; }
                Engine::PlayPos pp;
                if (engine.readPlayPos (pp))
                {
                    const double pos = juce::jlimit (0.0, 2.0, pp.frac + (now - pp.ms) / juce::jmax (1.0, pp.rowMs));
                    const int whole = (int) pos;
                    double abs = (double) pp.order * 64.0 + pp.row + whole + (pos - whole);
                    if (st->last >= 0)
                    {
                        const double d = abs - st->last;
                        if (d < st->minD) st->minD = d;
                        if (d > st->maxD) st->maxD = d;
                        if (d < -0.02) { ++st->back; if (st->worst.length() < 400) st->worst << "t=" << juce::String ((now - st->t0) / 1000.0, 2) << " step " << juce::String (d, 3) << " (order " << pp.order << " row " << pp.row << " frac " << juce::String (pp.frac, 2) << ")\n"; }
                    }
                    st->last = abs; ++st->n;
                }
                if (now - st->t0 > 14000)
                {
                    out.replaceWithText ("samples " + juce::String (st->n) + "\nmin step " + juce::String (st->minD, 4) + " rows\nmax step " + juce::String (st->maxD, 4) + " rows\nbackward jumps (< -0.02): " + juce::String (st->back) + "\n" + st->worst + st->switches + "final notifyView ms " + juce::String (grid.dbgNotifyMs, 2) + "\n");
                    juce::JUCEApplication::getInstance()->quit();
                    return;
                }
                juce::Timer::callAfterDelay (4, *tick);
            };
            (*tick)();
        });
    }
    if (args.contains ("--test-lag")) // dev: message-thread responsiveness while the song plays (gaps between a 4 ms timer's callbacks) + audio CPU load
    {
        struct Probe : juce::Timer
        {
            double last = 0, maxGap = 0, sum = 0, cpuMax = 0, cpuSum = 0; int n = 0, over50 = 0, over100 = 0; std::function<double()> cpu;
            void timerCallback() override
            {
                const double now = juce::Time::getMillisecondCounterHiRes();
                if (last > 0) { const double g = now - last; maxGap = juce::jmax (maxGap, g); sum += g; ++n; over50 += g > 50.0; over100 += g > 100.0; }
                last = now; const double c = cpu(); cpuMax = juce::jmax (cpuMax, c); cpuSum += c;
            }
        };
        juce::Timer::callAfterDelay (7000, [this, out = juce::File (argValue ("--test-lag"))]
        {
            auto probe = std::make_shared<Probe>();
            probe->cpu = [this] { return deviceManager.getCpuUsage(); };
            if (juce::JUCEApplicationBase::getCommandLineParameterArray().contains ("--lag-editor"))
                for (int i = 0; i < juce::jmin (3, (int) song.instruments.size()); ++i) openInstrumentEditor (i);
            engine.play (0, 0);
            probe->startTimer (4);
            juce::Timer::callAfterDelay (8000, [this, out, probe]
            {
                probe->stopTimer(); engine.stop();
                out.replaceWithText ("timer gap avg ms " + juce::String (probe->sum / juce::jmax (1, probe->n), 2) + ", max ms " + juce::String (probe->maxGap, 1)
                                     + ", gaps>50ms " + juce::String (probe->over50) + ", gaps>100ms " + juce::String (probe->over100)
                                     + " | audio cpu avg " + juce::String (probe->cpuSum / juce::jmax (1, probe->n) * 100.0, 1) + "%, max " + juce::String (probe->cpuMax * 100.0, 1) + "%");
                juce::JUCEApplication::getInstance()->quit();
            });
        });
    }
    if (args.contains ("--test-stop")) // dev: the song ends instead of looping; stopping leaves the cursor where the play bar was
    {
        juce::Timer::callAfterDelay (1500, [this, out = juce::File (argValue ("--test-stop"))]
        {
            auto log = std::make_shared<juce::String>();
            grid.follow = true;
            const int last = (int) song.order.size() - 1;
            const int lastRows = song.patterns[(size_t) song.order[(size_t) last]].numRows;
            engine.play (last, lastRows - 6);
            juce::Timer::callAfterDelay (4000, [this, out, log, last, lastRows]
            {
                *log << "end of song: playing=" << (int) engine.isPlaying() << " (want 0), engine order/row " << engine.getOrderPos() << "/" << engine.getRow()
                     << " (want " << last << "/" << lastRows - 1 << "), grid order/cursorRow " << grid.orderIndex << "/" << grid.cursorRow << " (want same)\n";
                engine.play (0, 0);
                juce::Timer::callAfterDelay (2000, [this, out, log]
                {
                    engine.stop();
                    juce::Timer::callAfterDelay (600, [this, out, log]
                    {
                        *log << "manual stop: playing=" << (int) engine.isPlaying() << ", engine order/row " << engine.getOrderPos() << "/" << engine.getRow()
                             << ", grid order/cursorRow " << grid.orderIndex << "/" << grid.cursorRow << " (want about 13 rows in, not 0)\n";
                        out.replaceWithText (*log);
                        juce::JUCEApplication::getInstance()->quit();
                    });
                });
            });
        });
    }
    if (args.contains ("--test-plugin-window")) // dev: open a song, open the window of its first plug-in instrument and write the sizes to --test-plugin-window-out: the window and the area the plug-in draws in (screen pixels) next to what the plug-in reports; again after the plug-in asks for another size
    {
        juce::Timer::callAfterDelay (1500, [this, in = juce::File (argValue ("--test-plugin-window")), out = juce::File (argValue ("--test-plugin-window-out"))]
        {
            loadFile (in);
            juce::Timer::callAfterDelay (20000, [this, out]
            {
                int inst = -1;
                for (int i = 0; i < (int) song.instruments.size() && inst < 0; ++i) if (engine.getInstrumentPlugin (i) != nullptr) inst = i;
                if (inst < 0) { out.replaceWithText ("no plug-in instrument loaded\n"); juce::JUCEApplication::getInstance()->quit(); return; }
                openInstrumentEditor (inst);
                auto log = std::make_shared<juce::String>();
                auto* p = engine.getInstrumentPlugin (inst);
                auto dump = [this, p, log] (const juce::String& what)
                {
                    auto* w = plugins.findWindow (p);
                    auto* vi = dynamic_cast<vst2::Instance*> (p);
                    *log << what << ": ";
                    if (w == nullptr || vi == nullptr) { *log << "no window / not a VST2 plug-in\n"; return; }
                    vst2::ERect* r = nullptr;
                    vi->module().call (vst2::effEditGetRect, 0, 0, &r);
                   #if JUCE_WINDOWS
                    RECT rc {}; GetClientRect ((HWND) w->getWindowHandle(), &rc);
                   #else
                    struct { int left, top, right, bottom; } rc { 0, 0, w->getWidth(), w->getHeight() };
                   #endif
                    const auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (w->getScreenBounds());
                    *log << "display scale " << (d != nullptr ? d->scale : 0.0) << ", window " << w->getWidth() << "x" << w->getHeight() << " units, area of the window "
                         << (int) (rc.right - rc.left) << "x" << (int) (rc.bottom - rc.top) << " pixels, plug-in reports " << (r != nullptr ? r->right - r->left : -1) << "x" << (r != nullptr ? r->bottom - r->top : -1)
                         << ", position " << w->getX() << "," << w->getY() << "\n";
                };
                juce::Timer::callAfterDelay (3000, [this, p, out, log, dump]
                {
                    dump ("opened");
                    if (auto* vi = dynamic_cast<vst2::Instance*> (p)) if (vi->onResizeRequest) vi->onResizeRequest (1100, 800);   // the plug-in scales its interface
                    juce::Timer::callAfterDelay (1500, [this, p, out, log, dump]
                    {
                        dump ("after a request for 1100x800");
                        if (auto* vi = dynamic_cast<vst2::Instance*> (p)) if (vi->onResizeRequest) vi->onResizeRequest (700, 500);
                        juce::Timer::callAfterDelay (1500, [this, out, log, dump]
                        {
                            dump ("after a request for 700x500");
                            out.replaceWithText (*log);
                            juce::JUCEApplication::getInstance()->quit();
                        });
                    });
                });
            });
        });
    }
    if (args.contains ("--test-plugin-list")) // dev: open a song file like File > Open, switch the instrument card to the plug-in list ("VST" button), wait for the plug-ins, dump the rows to --test-plugin-list-out and snapshot the card next to it (.png)
    {
        juce::Timer::callAfterDelay (1500, [this, in = juce::File (argValue ("--test-plugin-list")), out = juce::File (argValue ("--test-plugin-list-out"))]
        {
            loadFile (in);
            instList.clickPluginButton();                                   // (a click on the button: on)
            juce::Timer::callAfterDelay (25000, [this, out]
            {
                instList.refreshPlugins();
                juce::String log = "pending loads " + juce::String (pendingPlugins) + ", plug-in list on " + juce::String ((int) instList.isPluginList()) + ", overview showing " + juce::String ((int) instList.getOverview().isShowing())
                                   + ", card bounds " + instCard.toString() + ", list bounds " + instList.getBounds().toString() + "\n" + instList.getOverview().summary() + "\n";
                for (auto& r : instList.getOverview().getRows())
                    log << r.name << " | " << r.type << " | " << r.preset << " | " << r.io << " | " << r.where << " | " << r.tracks << " | loaded " << (int) r.loaded << "\n";
                out.replaceWithText (log);
                juce::PNGImageFormat png;
                juce::FileOutputStream os (out.withFileExtension ("png"));
                if (os.openedOk()) { os.setPosition (0); os.truncate(); png.writeImageToStream (createComponentSnapshot (instCard.expanded (4)), os); }
                instList.clickPluginButton();                               // another click: back to the instrument list
                juce::Timer::callAfterDelay (500, [this, out]
                {
                    juce::String again = "after the second click: plug-in list on " + juce::String ((int) instList.isPluginList()) + ", overview showing " + juce::String ((int) instList.getOverview().isShowing()) + "\n";
                    out.appendText (again);
                    juce::PNGImageFormat png2;
                    juce::FileOutputStream os2 (out.withFileExtension ("off.png"));
                    if (os2.openedOk()) { os2.setPosition (0); os2.truncate(); png2.writeImageToStream (createComponentSnapshot (instCard.expanded (4)), os2); }
                    juce::JUCEApplication::getInstance()->quit();
                });
            });
        });
    }
    if (args.contains ("--test-import")) // dev: import a .xrns / .mt2 and dump every instrument (and how often the pattern cells use it) to --test-import-out
    {
        juce::Timer::callAfterDelay (800, [this, in = juce::File (argValue ("--test-import")), out = juce::File (argValue ("--test-import-out")), loadIt = args.contains ("--test-import-load")]
        {
            auto s = std::make_unique<Song>();
            juce::FileLogger dbg (out.withFileExtension ("dbg"), "import debug");
            juce::Logger::setCurrentLogger (&dbg);
            juce::String err, log;
            ImportReport rep;
            const bool ok = in.getFileExtension().equalsIgnoreCase (".mt2") ? importMadTracker (in, *s, err) : isModuleFile (in) ? importModule (in, *s, err, &rep) : importRenoise (in, *s, err);
            if (rep.kind.isNotEmpty()) log << rep.kind << "\n" << rep.lines().joinIntoString ("\n") << "\n";
            log << "ok=" << (int) ok << " " << err << " tracks " << s->numTracks << " bpm " << s->bpm << " patterns " << (int) s->patterns.size() << "\n";
            log << "title: " << s->title << "\nsong notes:\n" << s->notes << "\n(end of the notes)\n";
            std::vector<int> uses (s->instruments.size() + 1, 0);
            int missing = 0;
            for (auto& p : s->patterns)
                for (int r = 0; r < p.numRows; ++r)
                    for (int t = 0; t < s->numTracks; ++t)
                    {
                        auto& c = p.at (r, t);
                        if (c.note >= 0 && c.note < 128) { if (c.inst >= 0 && c.inst < (int) s->instruments.size()) ++uses[(size_t) c.inst]; else ++missing; }
                    }
            log << "notes without a valid instrument: " << missing << "\n";
            for (int t = 0; t < s->numTracks; ++t)
                log << "track " << t << " \"" << s->tracks[t].name << "\"" << (s->tracks[t].joined ? " joined" : "") << " vol " << s->tracks[t].vol << " pan " << s->tracks[t].pan << "\n";
            for (size_t i = 0; i < s->instruments.size(); ++i)
            {
                auto& in2 = s->instruments[i];
                log << i << " \"" << in2.name << "\" type " << (int) in2.type << " frames " << in2.sample.getNumSamples() << " ch " << in2.sample.getNumChannels()
                    << " rate " << in2.sampleRate << " root " << in2.rootNote << " gain " << in2.gain << " loop " << in2.loopStart << "-" << in2.loopEnd << " used " << uses[i] << "\n";
                if (in2.zones)
                    for (auto& z : *in2.zones)
                        log << "   zone " << z.name << " keys " << z.keyLo << "-" << z.keyHi << " frames " << z.sample.getNumSamples() << " ch " << z.sample.getNumChannels()
                            << " gain " << z.gain << " peak " << z.sample.getMagnitude (0, z.sample.getNumSamples()) << "\n";
                if (in2.type == Instrument::Plugin)   // a plug-in instrument: what the song says, and what this computer makes of it
                {
                    log << "   plug-in " << in2.plugin.name << ", state " << (int) in2.plugin.state.getSize() << " bytes (first byte " << (in2.plugin.state.getSize() > 0 ? (int) ((const juce::uint8*) in2.plugin.state.getData())[0] : -1) << "), asks for " << in2.plugin.desc << "\n";
                    PluginRef ref = in2.plugin;
                    const bool found = resolveLocalPlugin (ref);
                    log << "   found here: " << (found ? "yes, " + pluginFormatName (ref) + " " + pluginFilePath (ref) : juce::String ("no")) << "\n";
                    if (found && loadIt)   // (--test-import-load) really load it, give it the state of the song and read back the preset name
                    {
                        juce::PluginDescription pd;
                        if (auto px = juce::parseXML (ref.desc)) pd.loadFromXml (*px);
                        plugins.createInstance (pd, [out, log, state = ref.state] (std::unique_ptr<juce::AudioPluginInstance> p, const juce::String& e) mutable
                        {
                            if (p == nullptr) log << "   LOAD FAILED: " << e << "\n";
                            else
                            {
                                log << "   loaded " << p->getName() << ", preset before: '" << p->getProgramName (p->getCurrentProgram()) << "'";
                                p->setStateInformation (state.getData(), (int) state.getSize());
                                juce::MemoryBlock back; p->getStateInformation (back);
                                log << ", after the state of the song: '" << p->getProgramName (p->getCurrentProgram()) << "', state read back " << (int) back.getSize() << " bytes\n";
                            }
                            out.replaceWithText (log);
                        });
                    }
                }
            }
            log << "master vol " << s->masterVol << "\n";
            for (int t = -1; t < s->numTracks; ++t)   // the EQ and the effects of every track
            {
                if (t >= 0 && s->tracks[t].eqOn)
                    log << "eq " << t << ": " << s->tracks[t].eqGain[0] << " dB @" << s->tracks[t].eqFreq[0] << ", " << s->tracks[t].eqGain[1] << " dB @" << s->tracks[t].eqFreq[1]
                        << " q " << s->tracks[t].eqQ << ", " << s->tracks[t].eqGain[2] << " dB @" << s->tracks[t].eqFreq[2] << "\n";
                for (int k = 0; k < kNumFxSlots; ++k)
                {
                    auto& fx = slotRef (*s, t, k);
                    if (fx.type == 0 || fx.type == kPluginFx) continue;
                    log << "fx " << t << " slot " << k << " " << effectDef (fx.type).name << ":";
                    for (int n = 0; n < effectDef (fx.type).numParams; ++n) log << " " << fx.p[n];
                    log << "\n";
                }
            }
            for (size_t p = 0; p < s->patterns.size(); ++p)
                for (auto& l : s->patterns[p].lanes) log << "lane pattern " << (int) p << " track " << l.track << " param " << l.param << " points " << (int) l.points.size() << "\n";
            for (int t = -1; t < s->numTracks; ++t)   // the effect plug-ins of the song and whether they are installed here
                for (int k = 0; k < kNumFxSlots; ++k)
                {
                    auto& fx = slotRef (*s, t, k);
                    if (fx.type != kPluginFx) continue;
                    PluginRef ref = fx.plugin;
                    const bool found = resolveLocalPlugin (ref);
                    log << "effect on " << fxOwnerName (*s, t) << " slot " << (k + 1) << ": " << fx.plugin.name << ", state " << (int) fx.plugin.state.getSize() << " bytes, found here: "
                        << (found ? "yes, " + pluginFilePath (ref) : juce::String ("no")) << "\n";
                }
            juce::Logger::setCurrentLogger (nullptr);
            out.replaceWithText (log);
        });
    }
    if (args.contains ("--test-template")) // dev: template round trip, result goes to the given file (restores the real setting afterwards)
    {
        juce::Timer::callAfterDelay (1500, [this, out = juce::File (argValue ("--test-template"))]
        {
            juce::String log;
            const auto keep = Config::get().startupTemplate;
            loadDemo (true);
            const float bpm = song.bpm; const auto title = song.title; const auto np = (int) song.patterns.size();
            Config::templateDir().createDirectory();
            const auto f = Config::templateDir().getChildFile ("zz-test.tkr");
            log << "written: " << (int) writeSong (f) << "\n";
            { const juce::ScopedLock sl (song.lock); song.initEmpty(); }
            log << "blank bpm " << song.bpm << " patterns " << (int) song.patterns.size() << "\n";
            Config::get().startupTemplate = "zz-test.tkr";
            log << "listed: " << (int) templateFiles().contains (f) << "\n";
            log << "applied: " << (int) applyStartupTemplate() << "\n";
            log << "after template: bpm " << song.bpm << " (want " << bpm << "), patterns " << (int) song.patterns.size() << " (want " << np << "), title match " << (int) (song.title == title) << "\n";
            Config::get().startupTemplate = "missing.tkr";
            log << "missing file applies: " << (int) applyStartupTemplate() << " (want 0)\n";
            Config::get().startupTemplate = keep;
            f.deleteFile();
            out.replaceWithText (log);
            juce::JUCEApplication::getInstance()->quit();
        });
    }
    if (args.contains ("--test-crash")) // dev: crashes after 3 s, the trouble log must name it
        juce::Timer::callAfterDelay (3000, [] { volatile int* p = nullptr; *p = 1; });
    if (args.contains ("--test-stall")) // dev: blocks the window for 3 s so the trouble log has something to report, then quits
        juce::Timer::callAfterDelay (3000, [] { juce::Thread::sleep (3000); juce::Timer::callAfterDelay (2000, [] { juce::JUCEApplication::getInstance()->quit(); }); });
    if (args.contains ("--test-misc")) // dev: MIDI export, temp sample folder, limiter, loudness meter
    {
        juce::Timer::callAfterDelay (2500, [this, out = juce::File (argValue ("--test-misc"))]
        {
            juce::String log;
            auto line = [&log] (const juce::String& what, bool ok) { log << what << (ok ? "  ok" : "  FAIL") << "\n"; };
            loadDemo (2);
            const auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("misctest");
            tmp.deleteRecursively(); tmp.createDirectory();
            // MIDI
            juce::String msg;
            const auto mid = tmp.getChildFile ("song.mid");
            const int w1 = writeMidiFiles (mid, false, msg);
            juce::MidiFile mf;
            bool read = false;
            if (auto in = mid.createInputStream()) read = mf.readFrom (*in);
            int firstNote = -1, noteOns = 0;
            if (read && mf.getNumTracks() > 1)
                for (int t = 1; t < mf.getNumTracks(); ++t)
                    for (auto* ev : *mf.getTrack (t)) if (ev->message.isNoteOn()) { ++noteOns; if (firstNote < 0) firstNote = ev->message.getNoteNumber(); }
            line ("MIDI: one file, " + juce::String (read ? mf.getNumTracks() : 0) + " tracks, " + juce::String (noteOns) + " notes, 480 ticks", w1 == 1 && read && mf.getNumTracks() > 4 && noteOns > 100 && mf.getTimeFormat() == 480 && firstNote >= 0);
            const auto dirM = tmp.getChildFile ("midi");
            dirM.createDirectory();
            const int w2 = writeMidiFiles (dirM, true, msg);
            line ("MIDI: one file per track (" + juce::String (w2) + " files)", w2 > 4 && dirM.findChildFiles (juce::File::findFiles, false, "*.mid").size() == w2);
            {   // sample zones that came with an imported song are saved inside the song file
                auto a = std::make_unique<Song>(), b = std::make_unique<Song>();
                a->initEmpty();
                a->instruments.resize (2);
                auto zones = std::make_shared<std::vector<SampleZone>>();
                for (int z = 0; z < 2; ++z)
                {
                    SampleZone sz; sz.name = "zone " + juce::String (z); sz.keyLo = z * 60; sz.keyHi = z * 60 + 59; sz.root = 48 + z; sz.gain = 0.5f + z; sz.stereo = z == 1; sz.loopStart = 10; sz.loopEnd = 900;
                    sz.sample.setSize (z + 1, 1000);
                    for (int c = 0; c <= z; ++c)
                        for (int i = 0; i < 1000; ++i) sz.sample.setSample (c, i, 0.7f * std::sin ((float) i * 0.03f * (float) (c + 1)));
                    zones->push_back (std::move (sz));
                }
                a->instruments[1].type = Instrument::Sampler; a->instruments[1].zones = zones;
                const bool read2 = b->fromVar (juce::JSON::parse (juce::JSON::toString (a->toVarForFile())));
                bool okZ = read2 && b->instruments.size() > 1 && b->instruments[1].zones != nullptr && b->instruments[1].zones->size() == 2;
                if (okZ)
                    for (int z = 0; z < 2; ++z)
                    {
                        const auto& x = (*zones)[(size_t) z]; const auto& y = (*b->instruments[1].zones)[(size_t) z];
                        okZ = okZ && x.name == y.name && x.keyLo == y.keyLo && x.keyHi == y.keyHi && x.root == y.root && std::abs (x.gain - y.gain) < 1.0e-5f && x.stereo == y.stereo
                              && x.loopStart == y.loopStart && x.loopEnd == y.loopEnd && y.sample.getNumChannels() == x.sample.getNumChannels() && y.sample.getNumSamples() == 1000;
                        for (int c = 0; okZ && c < x.sample.getNumChannels(); ++c)
                            for (int i = 0; okZ && i < 1000; ++i) okZ = std::abs (x.sample.getSample (c, i) - y.sample.getSample (c, i)) < 1.0e-4f;
                    }
                line ("sample zones of an imported song survive saving and opening", okZ);
            }
            {   // the EQ between two effects, and a delay that spreads its echoes: both are saved, and both are heard
                Song s; s.numTracks = 1; s.tracks[0].eqOn = true; s.tracks[0].eqGain[1] = 3.0f; s.tracks[0].eqPos = 2;
                resetSlot (s.tracks[0].fx[0], 2);
                bool okE = s.tracks[0].fx[0].p[4] == 0.0f;
                s.tracks[0].fx[0].p[4] = 1.0f;
                Song s2; s2.fromVar (s.toVar());
                okE = okE && s2.tracks[0].eqPos == 2 && s2.tracks[0].fx[0].p[4] == 1.0f;
                EffectProcessor d; d.prepare (44100.0); d.setType (2);
                EffectSlot e; resetSlot (e, 2); e.p[0] = 0.5f; e.p[1] = 0.5f; e.p[2] = 1.0f; e.p[3] = 1.0f; e.p[4] = 1.0f;
                std::vector<float> L (44100, 0.0f), R (44100, 0.0f);
                L[0] = R[0] = 0.5f;
                for (int i = 0; i < 44100; i += 441) d.process (e.p, L.data() + i, R.data() + i, 441, 120.0);
                const size_t one = 11025, two = 22050;   // half a beat at 120 BPM, and twice that
                okE = okE && std::abs (L[one]) > 0.5f && std::abs (R[one]) < 1.0e-4f && std::abs (R[two]) > 0.25f && std::abs (L[two]) < 1.0e-4f;
                line ("EQ position and delay spread: saved, and a hit from the middle echoes left, then right", okE);
            }
            {   // slice markers edited in the waveform: add (double-click), find under the mouse, remove (right-click)
                int si = -1;
                for (size_t k = 0; k < song.instruments.size(); ++k) if (song.instruments[k].type == Instrument::Sampler && song.instruments[k].sample.getNumSamples() > 4000) { si = (int) k; break; }
                bool okS = si >= 0;
                if (okS)
                {
                    WaveDisplay wd (song); wd.instrument = si; wd.setSize (800, 200);
                    auto& in = song.instruments[(size_t) si];
                    const auto keep = in.slices; const int len = in.sample.getNumSamples();
                    { const juce::ScopedLock sl (song.lock); in.slices.clear(); }
                    wd.addSliceAt (len / 2);
                    okS = okS && in.slices.size() == 2 && in.slices[0] == 0 && in.slices[1] == len / 2;   // the first marker also makes a slice of the start
                    wd.addSliceAt (len / 4);
                    okS = okS && in.slices.size() == 3 && in.slices[1] == len / 4 && wd.sliceHit ({ 205.0f, 7.0f }) == 1 && wd.sliceHit ({ 405.0f, 7.0f }) == 2 && wd.sliceHit ({ 300.0f, 7.0f }) == -1 && wd.sliceHit ({ 200.0f, 100.0f }) == -1;
                    wd.removeSlice (1);
                    okS = okS && in.slices.size() == 2 && in.slices[1] == len / 2;
                    wd.removeSlice (1);
                    okS = okS && in.slices.empty();   // only the start was left: no slices
                    { const juce::ScopedLock sl (song.lock); in.slices = keep; }
                }
                line ("Slice markers: add, find and remove in the waveform", okS);
            }
            // temp samples
            const auto tf = Config::tempSampleDir().getChildFile ("test sample.wav");
            {
                juce::WavAudioFormat wav;
                if (auto os = tf.createOutputStream())
                    if (auto wr = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (os.get(), 44100.0, 1, 16, {}, 0)))
                    {
                        os.release();
                        juce::AudioBuffer<float> b (1, 100); b.clear();
                        wr->writeFromAudioSampleBuffer (b, 0, 100);
                    }
            }
            const auto oldSource = song.instruments[0].source;
            song.instruments[0].source = tf.getFullPathName();
            moveTempSamples (tmp.getChildFile ("my song.tkr"));
            const auto moved = juce::File (song.instruments[0].source);
            line ("temp sample copied next to the song: " + moved.getFullPathName().replace (tmp.getFullPathName(), "..."), moved.existsAsFile() && moved.isAChildOf (tmp.getChildFile ("my song samples")) && tf.existsAsFile());
            song.instruments[0].source = oldSource;
            tf.deleteFile();
            // limiter
            {
                EffectProcessor lim; lim.prepare (44100.0); lim.setType (8);
                float prm[kMaxFxParams] = { 12.0f, -1.0f, 100.0f };   // +12 dB into a -1 dB ceiling
                std::vector<float> L (512), R (512);
                float peak = 0.0f; double ph = 0.0;
                for (int blk = 0; blk < 200; ++blk)
                {
                    for (int i = 0; i < 512; ++i) { L[(size_t) i] = R[(size_t) i] = 0.5f * (float) std::sin (ph); ph += 6.2831853 * 220.0 / 44100.0; }
                    lim.process (prm, L.data(), R.data(), 512, 120.0);
                    for (int i = 0; i < 512; ++i) peak = juce::jmax (peak, std::abs (L[(size_t) i]));
                }
                const float ceilLin = std::pow (10.0f, -1.0f / 20.0f);
                line ("limiter: +12 dB into a -1 dB ceiling peaks at " + juce::String (20.0f * std::log10 (peak), 2) + " dB", peak <= ceilLin + 1.0e-4f && peak > ceilLin * 0.9f);
                lim.setType (8);
                float quiet[kMaxFxParams] = { 0.0f, -1.0f, 100.0f };
                std::vector<float> a (512), b (512);
                float maxDiff = 0.0f; double ph2 = 0.0;
                std::vector<float> ref;
                for (int blk = 0; blk < 4; ++blk)
                {
                    for (int i = 0; i < 512; ++i) { a[(size_t) i] = b[(size_t) i] = 0.2f * (float) std::sin (ph2); ref.push_back (a[(size_t) i]); ph2 += 6.2831853 * 220.0 / 44100.0; }
                    lim.process (quiet, a.data(), b.data(), 512, 120.0);
                    for (int i = 0; i < 512; ++i) { const size_t k = (size_t) (blk * 512 + i); if (k >= 100) maxDiff = juce::jmax (maxDiff, std::abs (a[(size_t) i] - ref[k - 88])); }
                }
                line ("limiter leaves a quiet signal alone (only delayed): max difference " + juce::String (maxDiff, 5), maxDiff < 1.0e-3f);
            }
            // loudness meter: a 997 Hz sine at -20 dBFS peak in both channels reads -20.0 LUFS
            {
                LoudnessMeter lm; lm.prepare (44100.0);
                std::vector<float> L (441); double ph = 0.0;
                for (int blk = 0; blk < 600; ++blk)
                {
                    for (int i = 0; i < 441; ++i) { L[(size_t) i] = 0.1f * (float) std::sin (ph); ph += 6.2831853 * 997.0 / 44100.0; }
                    lm.process (L.data(), L.data(), 441);
                }
                const float m = lm.momentary.load(), s = lm.shortTerm.load(), ig = lm.integrated.load(), pk = lm.peakDb.load();
                line ("loudness: momentary " + juce::String (m, 2) + ", short-term " + juce::String (s, 2) + ", integrated " + juce::String (ig, 2) + " LUFS, peak " + juce::String (pk, 1) + " dB (want -20.0, -20 dB)",
                      std::abs (m + 20.0f) < 0.3f && std::abs (s + 20.0f) < 0.3f && std::abs (ig + 20.0f) < 0.3f && std::abs (pk + 20.0f) < 0.2f);
            }
            {   // a click on a step: the cursor goes there and the active bar stays; typing a note (or any key) brings the bar to the cursor
                auto& cfg = Config::get();
                const bool keepCenter = cfg.centerRow, keepEdit = grid.editMode;
                const int keepLayout = cfg.keyLayout;
                cfg.centerRow = true; grid.editMode = true; cfg.keyLayout = 0;   // (QWERTY: Z is the note C)
                grid.cursorRow = 4; grid.cursorTrack = 0; grid.field = 0; grid.viewFocus = -1;
                auto paintGrid = [this] { auto img = grid.createComponentSnapshot (grid.getLocalBounds(), false); (void) img; };
                paintGrid();
                const int bar0 = grid.devBarRow();
                const bool c1 = grid.devClickStep (9, 1, 0);
                paintGrid();
                {   // (a picture of it, for a look: the cursor on row 9, the active bar on row 4)
                    auto img = grid.createComponentSnapshot (grid.getLocalBounds(), false);
                    const auto png = out.withFileExtension ("click.png");
                    png.deleteFile();
                    if (auto os = png.createOutputStream()) juce::PNGImageFormat().writeImageToStream (img, *os);
                }
                const bool stays1 = c1 && grid.cursorRow == 9 && grid.cursorTrack == 1 && grid.devBarRow() == bar0 && bar0 == 4;
                const bool c2 = grid.devClickStep (11, 2, 0);
                paintGrid();
                const bool stays2 = c2 && grid.cursorRow == 11 && grid.cursorTrack == 2 && grid.devBarRow() == 4;
                grid.keyPressed (juce::KeyPress ('z', juce::ModifierKeys(), 'z'));   // a note (C) into the step under the cursor
                paintGrid();
                const bool typed = grid.cursorRow == 11 + grid.editStep && grid.devBarRow() == grid.cursorRow && grid.viewFocus < 0
                                   && grid.pat() != nullptr && grid.pat()->at (11, 2).note >= 0;
                line ("pattern click: the cursor goes to the clicked step (rows 9, 11) and the active bar stays on row 4 (" + juce::String (bar0) + " / " + juce::String (grid.devBarRow()) + ")", stays1 && stays2);
                line ("pattern click: typing a note puts it in the clicked step and brings the active bar to the cursor (row " + juce::String (grid.cursorRow) + ", step " + juce::String (grid.editStep) + ", bar " + juce::String (grid.devBarRow())
                     + ", note " + juce::String (grid.pat() != nullptr ? grid.pat()->at (11, 2).note : -9) + ", focus " + juce::String (grid.viewFocus) + ")", typed);
                cfg.centerRow = keepCenter; grid.editMode = keepEdit; cfg.keyLayout = keepLayout;
            }
            tmp.deleteRecursively();
            out.replaceWithText (log);
            juce::JUCEApplication::getInstance()->quit();
        });
    }
    if (args.contains ("--test-stems")) // dev: stem files (one per track), a loop with the tail folded in, and the song left as it was
    {
        juce::Timer::callAfterDelay (2500, [this, out = juce::File (argValue ("--test-stems"))]
        {
            juce::String log;
            auto line = [&log] (const juce::String& what, bool ok) { log << what << (ok ? "  ok" : "  FAIL") << "\n"; };
            loadDemo (2);
            const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("stemtest");
            dir.deleteRecursively();
            const auto order0 = song.order;
            juce::String msg;
            const bool ok = exportStemFiles (dir, 4, 4, false, false, msg);
            const auto files = dir.findChildFiles (juce::File::findFiles, false, "*.wav");
            line ("stems exported: " + juce::String (files.size()) + " files", ok && files.size() >= 3);
            bool same = ! files.isEmpty();
            for (auto& f : files) same &= f.getSize() == files[0].getSize();
            line ("all stems have the same length (" + juce::String (files.isEmpty() ? 0 : (int) files[0].getSize()) + " bytes)", same);
            juce::StringArray sums;
            for (auto& f : files) sums.addIfNotAlreadyThere (juce::MD5 (f).toHexString());
            line ("the stems are different from each other (" + juce::String (sums.size()) + " different files)", sums.size() >= files.size() - 1);
            line ("order and solo / mute are restored", song.order == order0 && ! song.tracks[0].solo);
            const auto nat = dir.getChildFile ("natural.wav"), seam = dir.getChildFile ("seamless.wav");
            exportStemFiles (nat, 4, 4, false, true, msg);
            exportStemFiles (seam, 4, 4, true, true, msg);
            line ("seamless loop is shorter than the natural one by the tail (" + juce::String ((int) seam.getSize()) + " vs " + juce::String ((int) nat.getSize()) + " bytes)",
                  seam.getSize() > 100000 && nat.getSize() - seam.getSize() > 400000);
            dir.deleteRecursively();
            out.replaceWithText (log);
            juce::JUCEApplication::getInstance()->quit();
        });
    }
    if (args.contains ("--test-autosave")) // dev: autosave writes a copy only for unsaved changes, and a save / clean close removes it
    {
        juce::Timer::callAfterDelay (2500, [this, out = juce::File (argValue ("--test-autosave"))]
        {
            juce::String log;
            auto line = [&log] (const juce::String& what, bool ok) { log << what << (ok ? "  ok" : "  FAIL") << "\n"; };
            const auto f = recoveryDir().getChildFile ("autosave.tkr");
            clearRecovery();
            autosaveTick();
            line ("no changes: no autosave file", ! f.existsAsFile());
            { const juce::ScopedLock sl (song.lock); song.title = "autosave test"; }
            autosaveTick();
            line ("after an edit: autosave file exists", f.existsAsFile());
            line ("it holds the edited title", f.loadFileAsString().contains ("autosave test"));
            const auto t = f.getLastModificationTime();
            autosaveTick();
            line ("no new change: file left alone", f.getLastModificationTime() == t);
            markClean();
            autosaveTick();
            line ("after a save (clean): autosave file removed", ! f.existsAsFile());
            clearRecovery();
            out.replaceWithText (log);
            juce::JUCEApplication::getInstance()->quit();
        });
    }
    if (args.contains ("--test-dirty")) // dev: checks the unsaved-changes detection and writes the result to the given file
    {
        juce::Timer::callAfterDelay (1500, [this, out = juce::File (argValue ("--test-dirty"))]
        {
            juce::String log;
            log << "startup dirty: " << (int) isDirty() << " (want 0)\n";
            { const juce::ScopedLock sl (song.lock); song.title = "changed"; }
            log << "after title change: " << (int) isDirty() << " (want 1)\n";
            const auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("dirtytest.tkr");
            writeSong (tmp); markClean();
            log << "after save: " << (int) isDirty() << " (want 0)\n";
            { const juce::ScopedLock sl (song.lock); song.patterns[0].at (3, 0).note = 60; }
            log << "after note edit: " << (int) isDirty() << " (want 1)\n";
            loadFile (tmp);
            juce::Timer::callAfterDelay (1000, [this, out, log]
            {
                out.replaceWithText (log + "after reload: " + juce::String ((int) isDirty()) + " (want 0)\n");
                juce::JUCEApplication::getInstance()->quit();
            });
        });
    }
    startTimerHz (10);
    juce::Timer::callAfterDelay (9000, [sp = juce::Component::SafePointer<MainComponent> (this)] { if (sp != nullptr) sp->askVersion (false); });
    if (Config::get().autosave && ! args.contains ("--") && recoveryDir().getChildFile ("autosave.tkr").existsAsFile())
        juce::Timer::callAfterDelay (1500, [sp = juce::Component::SafePointer<MainComponent> (this)] { if (sp != nullptr) sp->offerRecovery(); });
    juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<MainComponent> (this)] { if (sp) sp->grid.grabKeyboardFocus(); });
}

MainComponent::~MainComponent()
{
    juce::Desktop::getInstance().removeFocusChangeListener (this);
    for (int i = juce::Desktop::getInstance().getNumComponents(); --i >= 0;)   // (the windows that outlive this component must not call anyWindowKeys)
        if (auto* c = juce::Desktop::getInstance().getComponent (i)) c->removeKeyListener (&anyWindowKeys);
    delete configDlg.getComponent();   // (0.3.264: it listens to the audio device, so closing the program with this window open crashed on the way out)
    clipEditor.reset();
    fxMoveHook() = nullptr;
    fxStretchHook() = nullptr;
    fxScopeHook() = nullptr;
    fxLiveHook() = nullptr;
    synFxScopeHook() = nullptr;
    synHalfScopeHook() = nullptr;
    fxWindowHook() = nullptr;
    fxWindows.clear();
    visuals.reset();
    for (int s = 0; s < 4; ++s)   // (0.3.220) the views in their own windows: where they are; they open there again next time
        if (docks[(size_t) s] != nullptr) { Config::get().dockWin[s] = docks[(size_t) s]->stateString(); docks[(size_t) s].reset(); dockChanged = true; }
    if (dockChanged) Config::get().save();
    if (instWin != nullptr) { instWin->remember(); Config::get().save(); instWin.reset(); }   // (before sampleView, which the window shows)
    rollWindows.clear();
    clearRecovery();   // a normal close: nothing to recover
    saveAudioState();
    menuBar.setModel (nullptr);
    plugins.closeAllEditors();
    deviceManager.removeMidiInputDeviceCallback ({}, this);
    deviceManager.removeAudioCallback (&diag);
    deviceManager.removeAudioCallback (&player);
    player.setSource (nullptr);
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
}

void MainComponent::paint (juce::Graphics& g)
{
    const auto th = Config::get().theme();
    paintBackdrop (g, getLocalBounds(), th);
    for (auto* c : { &topCard, &orderCard, &centerCard, &instCard, &viewCard })
        if (! c->isEmpty()) drawCard (g, c->toFloat(), th, 12.0f);
    if (! orderCard.isEmpty()) drawCaption (g, "Order", orderCard.withTrimmedLeft (14).withHeight (28), th, Config::get().topFont, 4);
    if (! instCard.isEmpty()) drawCaption (g, "Instruments", instCard.withTrimmedLeft (14).withHeight (28), th, Config::get().topFont, 1);
    // time readout pill
    if (! posRect.isEmpty())
    {
        g.setGradientFill (vGradient (posRect.toFloat(), th.field.darker (th.dark ? 0.3f : 0.04f), th.field.brighter (th.dark ? 0.03f : 0.0f)));
        tk::sqFill (g, posRect.toFloat(), 8.0f);
        g.setColour (juce::Colours::black.withAlpha (th.dark ? 0.35f : 0.06f));
        g.drawLine ((float) posRect.getX() + 7.0f, (float) posRect.getY() + 1.0f, (float) posRect.getRight() - 7.0f, (float) posRect.getY() + 1.0f, 1.2f);
        g.setColour (th.border);
        tk::sqDraw (g, posRect.toFloat().reduced (0.5f), 8.0f, 1.0f);
    }
    // tab strip separator
    g.setColour (th.border);
    g.fillRect (viewCard.getX() + 1, tabStrip.getBottom(), viewCard.getWidth() - 2, 1);
}

void MainComponent::paintOverChildren (juce::Graphics& g)
{
    const auto th = Config::get().theme();
    for (auto* c : getChildren()) if (c->isVisible() && (dynamic_cast<SampleBrowser*> (c) != nullptr || dynamic_cast<SampleLibraryBrowser*> (c) != nullptr)) return;   // the sample browsers cover the window: nothing is drawn over them
    for (auto* c : getChildren())   // a dialog shown inside the window stays clear of what is drawn here
        if (c->isVisible() && dynamic_cast<juce::ResizableWindow*> (c) != nullptr) g.excludeClipRegion (c->getBounds());
    // round the bottom corners of whichever view is showing
    juce::Path outside, inner;
    outside.setUsingNonZeroWinding (false);
    outside.addRectangle (viewCard.toFloat());
    tk::sqAdd (inner, viewCard.toFloat(), 12.0f);
    outside.addPath (inner);
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (viewCard);   // all four corners (the tab strip's too)
        g.reduceClipRegion (outside);
        paintBackdrop (g, getLocalBounds(), th);
    }
    g.setColour (th.border);
    tk::sqDraw (g, viewCard.toFloat().reduced (0.5f), 12.0f, 1.0f);
    for (int s = 0; s < 4; ++s)   // (0.3.220) a view in its own window: a small pop-out mark at the right of its tab
        if (docks[(size_t) s] != nullptr && slotTab (s).isVisible())
        {
            const auto r = slotTab (s).getBounds().toFloat();
            drawPopOutIcon (g, juce::Rectangle<float> (r.getRight() - 16.0f, r.getCentreY() - 4.5f, 9.0f, 9.0f), th.accent, 1.3f);
        }
}

void MainComponent::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (splitRect.expanded (2, 0).contains (e.getPosition()) ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void MainComponent::mouseDown (const juce::MouseEvent& e)
{
    splitDrag = splitRect.expanded (2, 0).contains (e.getPosition());
    splitStartW = instCard.getWidth();
}

void MainComponent::mouseDrag (const juce::MouseEvent& e)
{
    if (! splitDrag) return;
    instW = splitStartW - e.getDistanceFromDragStartX();
    resized();
    repaint();
}

// Text boxes keep their own font; scale it (once remembering the original height) for the top-bar font slider.
void MainComponent::scaleEditors (juce::Component& c, float s)
{
    if (auto* te = dynamic_cast<juce::TextEditor*> (&c))
    {
        if (! te->getProperties().contains ("baseH")) te->getProperties().set ("baseH", te->getFont().getHeight());
        const float base = (float) (double) te->getProperties()["baseH"];
        te->applyFontToAllText (te->getFont().withHeight (base * s));
        te->setFont (te->getFont().withHeight (base * s));
    }
    for (auto* ch : c.getChildren()) scaleEditors (*ch, s);
}

void MainComponent::mouseUp (const juce::MouseEvent&)
{
    if (splitDrag) { auto& c = Config::get(); c.instPanelW = instW; c.save(); } // remember how the top row is divided
    splitDrag = false;
}

void MainComponent::resized()
{
    auto r = getLocalBounds();
    const int W = r.getWidth(), H = r.getHeight();
    menuBar.setBounds (r.removeFromTop (28).reduced (8, 0));
    const float topScale = Config::get().topScale;
    const auto S = [topScale] (int v) { return (int) std::lround (v * topScale); };   // the top bar and the upper row of panels have their own size
    const int margin = W < 900 ? 6 : 10;
    r.reduce (margin, 0);
    r.removeFromBottom (margin);
    topCard = r.removeFromTop (S (W < 700 ? 50 : 56));
    r.removeFromTop (8);
    // the order / info / instruments row shrinks, then disappears, as the window gets shorter
    const int upperH = H < 600 || Config::get().topHidden ? 0 : S (H < 760 ? 124 : 184);
    auto upper = r.removeFromTop (upperH);
    if (upperH > 0) r.removeFromTop (8);
    viewCard = r;

    // ---- top bar: items drop out, lowest priority first, as the width shrinks
    auto tb = topCard.reduced (W < 700 ? 8 : 12, 9);
    auto hide = [] (std::initializer_list<juce::Component*> cs) { for (auto* c : cs) c->setVisible (false); };
    auto show = [] (std::initializer_list<juce::Component*> cs) { for (auto* c : cs) c->setVisible (true); };
    configBtn.setBounds (tb.removeFromRight (S (74)).reduced (2, 0));
    tb.removeFromRight (S (10));
    const int btnW = S (W < 760 ? 46 : 58), trW = S (W < 760 ? 38 : 44);
    // Everything else is optional and is dropped lowest priority first as the window gets narrower:
    // octave, add, scroll step, KJ, follow, smooth, time readout, loop, metronome, CPU meter, volume.
    int avail = tb.getWidth() - (3 * btnW + S (12) + 5 * trW + S (14)) - S (70);   // (the Notes button is always there)
    bool okOct = false, okAdd = false, okKj = false, okFol = false, okSmooth = false, okLoop = false, okMetro = false, okPos = false, okScroll = false, okCpu = false, okVol = false;
    auto take = [&] (int w, bool& flag, bool& chain) { if (chain && avail >= w) { flag = true; avail -= w; } else chain = false; };
    bool chain = true;
    take (S (122), okOct, chain); take (S (110), okAdd, chain); take (S (120), okScroll, chain); take (S (52), okKj, chain); take (S (52), okFol, chain); take (S (104), okSmooth, chain); take (S (52), okLoop, chain); take (S (52), okMetro, chain);
    take (S (120), okPos, chain); take (S (82), okCpu, chain); take (S (286), okVol, chain);

    posRect = {};
    posLbl.setVisible (okPos);
    if (okPos)
    {
        // the readout takes what is left over, up to 170 px
        const int extra = juce::jlimit (0, 50, avail);
        posRect = tb.removeFromRight (120 + extra);
        posLbl.setBounds (posRect.reduced (10, 0));
    }
    cpuMeter.setVisible (okCpu);
    if (okCpu) { tb.removeFromRight (S (8)); cpuMeter.setBounds (tb.removeFromRight (S (74)).reduced (0, 1)); }
    tb.removeFromRight (S (8));
    notesBtn.setBounds (tb.removeFromRight (S (62)).reduced (2, 0));

    for (auto* b : { &newBtn, &openBtn, &saveBtn })
        b->setBounds (tb.removeFromLeft (btnW).reduced (2, 0));
    tb.removeFromLeft (S (12));
    for (auto* b : std::initializer_list<juce::Component*> { &playBtn, &playPatBtn, &playCurBtn, &stopBtn, &editBtn })
        b->setBounds (tb.removeFromLeft (trW).reduced (2, 0));
    tb.removeFromLeft (S (14));
    mainVolLbl.setVisible (okVol); mainVol.setVisible (okVol);
    if (okVol) { mainVolLbl.setBounds (tb.removeFromLeft (S (52))); mainVol.setBounds (tb.removeFromLeft (S (220)).reduced (0, 3)); tb.removeFromLeft (S (14)); }
    octaveLbl.setVisible (okOct); octaveSpin.setVisible (okOct);
    if (okOct) { octaveLbl.setBounds (tb.removeFromLeft (S (44))); octaveSpin.setBounds (tb.removeFromLeft (S (70)).withSizeKeepingCentre (S (70), 22)); tb.removeFromLeft (S (8)); }
    stepLbl.setVisible (okAdd); stepSpin.setVisible (okAdd);
    if (okAdd) { stepLbl.setBounds (tb.removeFromLeft (S (32))); stepSpin.setBounds (tb.removeFromLeft (S (70)).withSizeKeepingCentre (S (70), 22)); tb.removeFromLeft (S (8)); }
    scrollLbl.setVisible (okScroll); scrollSpin.setVisible (okScroll);
    if (okScroll) { scrollLbl.setBounds (tb.removeFromLeft (S (42))); scrollSpin.setBounds (tb.removeFromLeft (S (70)).withSizeKeepingCentre (S (70), 22)); tb.removeFromLeft (S (8)); }
    kjToggle.setVisible (okKj);
    if (okKj) kjToggle.setBounds (tb.removeFromLeft (S (52)));
    followToggle.setVisible (okFol);
    if (okFol) followToggle.setBounds (tb.removeFromLeft (S (52)));
    smoothToggle.setVisible (okSmooth);
    if (okSmooth) smoothToggle.setBounds (tb.removeFromLeft (S (52)));
    conToggle.setVisible (okSmooth);
    if (okSmooth) conToggle.setBounds (tb.removeFromLeft (S (52)));
    loopToggle.setVisible (okLoop);
    if (okLoop) loopToggle.setBounds (tb.removeFromLeft (S (52)));
    metroToggle.setVisible (okMetro);
    if (okMetro) metroToggle.setBounds (tb.removeFromLeft (S (52)));

    // ---- upper row of cards
    orderCard = centerCard = instCard = {};
    const bool showUpper = upperH > 0;
    const int uw = upper.getWidth();
    const bool showCenter = showUpper && upperH >= S (170) && uw >= 900;
    const bool showOrder = showUpper && uw >= 560;
    const bool showInst = showUpper;
    if (showOrder) orderCard = upper.removeFromLeft (uw >= 900 ? S (250) : juce::jmax (S (190), uw * 2 / 5));
    if (showOrder && showInst) upper.removeFromLeft (S (8));
    splitRect = {};
    if (showInst) instCard = showCenter ? upper.removeFromRight (juce::jlimit (260, juce::jmax (260, upper.getWidth() - 8 - 380), instW)) : upper;
    if (showCenter) { splitRect = upper.removeFromRight (S (8)); centerCard = upper; }
    orderList.setVisible (showOrder);
    instList.setVisible (showInst);
    trackMap.setVisible (showCenter);
    info.setVisible (showCenter);
    if (showOrder) orderList.setBounds (orderCard.withTrimmedTop (26).reduced (8, 6));
    if (showInst)
    {
        // the number / name fields sit in the caption row, to the right of the "INSTRUMENTS" caption
        instList.captionW = 6 + (int) std::ceil (juce::GlyphArrangement::getStringWidth (uiFont (11.0f * Config::get().topFont, true), "INSTRUMENTS")) + 12;
        instList.setBounds (instCard.withTrimmedTop (2).withTrimmedBottom (6).reduced (8, 0));
        instList.resized();
    }
    if (showCenter)
    {
        auto cc = centerCard.reduced (14, 12);
        trackMap.setBounds (cc.removeFromTop (S (70)));
        cc.removeFromTop (6);
        info.setBounds (cc);
    }

    // ---- view tabs + status
    tabStrip = viewCard.withHeight (46);
    auto ts = tabStrip.reduced (10, 7);
    foldBtn.setVisible (H >= 600);
    if (H >= 600) foldBtn.setBounds (ts.removeFromRight (32).withSizeKeepingCentre (30, 30));
    undockBtn.setBounds (ts.removeFromRight (32).withSizeKeepingCentre (30, 30));   // (0.3.220)
    const bool narrow = ts.getWidth() < 480;
    if (narrow)
    {
        const int q = ts.getWidth() / 5;
        for (auto* b : { &viewPattern, &viewMixer, &viewAuto, &viewLanes, &viewSession })
            b->setBounds (ts.removeFromLeft (q).reduced (2, 0));
    }
    else
    {
        viewPattern.setBounds (ts.removeFromLeft (90).reduced (2, 0));
        viewMixer.setBounds (ts.removeFromLeft (84).reduced (2, 0));
        viewAuto.setBounds (ts.removeFromLeft (110).reduced (2, 0));
        viewLanes.setBounds (ts.removeFromLeft (80).reduced (2, 0));
        viewSession.setBounds (ts.removeFromLeft (84).reduced (2, 0));
        ts.removeFromLeft (10);
    }
    statusLbl.setVisible (! narrow && ts.getWidth() >= 220);
    statusLbl.setBounds (ts);

    auto body = viewCard.withTrimmedTop (46 + 1).reduced (1, 1);
    grid.setBounds (body);
    for (int s = 0; s < 4; ++s)
        if (docks[(size_t) s] == nullptr) slotComp (s).setBounds (body);   // (a view in its own window fills that window)
    repaint();
}

namespace
{
struct MenuMap { int cmd; const char* id; };
} // namespace

const char* MainComponent::shortcutIdFor (int menuId)
{
    static const MenuMap map[] = {
        { FileNew, "file.new" }, { FileOpen, "file.open" }, { FileSave, "file.save" }, { FileSaveAs, "file.saveas" },
        { FileExport, "file.export" }, { FileExportStems, "file.stems" }, { FileExportMidi, "file.midi" }, { FileImportMidi, "file.importmidi" }, { FileQuit, "file.quit" },
        { EditUndo, "edit.undo" }, { EditRedo, "edit.redo" }, { EditCut, "edit.cut" }, { EditCopy, "edit.copy" },
        { EditPaste, "edit.paste" }, { EditClear, "edit.clear" }, { EditSelectAll, "edit.selectall" },
        { ModuleConfig, "module.config" }, { ModuleShortcuts, "module.shortcuts" }, { WinPalette, "view.palette" }, { WinPerformance, "view.performance" }, { PatGroove, "pattern.groove" },
        { TrackInsBefore, "track.insert" }, { TrackInsAfter, "track.insertafter" }, { TrackDup, "track.duplicate" }, { TrackLeft, "track.moveleft" }, { TrackRight, "track.moveright" }, { TrackDelete, "track.delete" },
        { ModuleAddTrack, "module.addtrack" }, { ModuleRemoveTrack, "module.removetrack" },
        { PatBeat, "pat.beat" }, { PatNew, "pat.new" }, { PatDup, "pat.dup" }, { PatClear, "pat.clear" },
        { PatTranspUp, "pat.transpup" }, { PatTranspDown, "pat.transpdown" }, { PatOctUp, "pat.octup" }, { PatOctDown, "pat.octdown" },
        { InstNewSynth, "inst.newsynth" }, { InstNewDrum, "inst.newdrum" }, { InstLoadSample, "inst.loadsample" }, { InstPlugin, "inst.plugin" }, { InstHardware, "inst.hardware" }, { InstLibrary, "inst.library" }, { InstLoadMulti, "inst.loadmulti" },
        { InstShowPlugin, "inst.showplugin" }, { InstPluginList, "inst.pluginlist" }, { InstChangePlugin, "inst.changeplugin" }, { InstTrackMenu, "track.instmenu" }, { ModulePlugins, "module.plugins" }, { ModFxRack, "module.fxrack" }, { ModAddColumn, "track.addcolumn" }, { ModRemoveColumn, "track.removecolumn" }, { ModPianoRoll, "track.pianoroll" }, { PluginScan, "plugins.scan" }, { PluginRescan, "plugins.rescan" },
        { InstRecord, "inst.record" }, { ModNotes, "module.notes" }, { SampReverse, "samp.reverse" }, { SampNormalize, "samp.normalize" }, { SampFadeIn, "samp.fadein" },
        { SampFadeOut, "samp.fadeout" }, { SampCrop, "samp.crop" }, { SampDelete, "samp.delete" },
        { SampSilence, "samp.silence" }, { SampRepeat, "samp.repeat" }, { SampGainUp, "samp.gainup" }, { SampGainDown, "samp.gaindown" },
        { SampInvert, "samp.invert" }, { SampDc, "samp.dc" }, { SampTrim, "samp.trim" }, { SampMono, "samp.mono" }, { SampOctUp, "samp.octup" },
        { SampOctDown, "samp.octdown" }, { SampLoopSel, "samp.loopsel" }, { SampLoopClear, "samp.loopclear" },
        { WinPattern, "view.pattern" }, { WinMixer, "view.mixer" }, { WinSample, "view.sample" }, { WinAuto, "view.auto" }, { WinLanes, "view.lanes" }, { WinFoldTop, "view.foldtop" }, { MidiMapCmd, "view.midi" }, { ModRecordTrack, "track.recordhere" }, { WinSession, "view.session" }, { WinColours, "view.colours" }, { WinVisuals, "view.visuals" },
    };
    for (auto& m : map)
        if (m.cmd == menuId) return m.id;
    return nullptr;
}

// Runs a shortcut command that is not owned by the pattern editor. Returns true when it was handled.
bool MainComponent::runCommand (const juce::String& id)
{
    if (id.startsWith ("samp.")) return false;   // the sample shortcuts belong to the floating editor window, which runs them itself (SampleView::keyPressed)
    for (int c = 1; c < LastCmd; ++c)
        if (auto* sid = shortcutIdFor (c))
            if (id == sid) { menuItemSelected (c, 0); return true; }

    if (id == "play.song") { playSong(); return true; }
    if (id == "play.loop") { playPattern(); return true; }
    if (id == "play.cursor") { playCursor(); return true; }
    if (id == "play.stop" || id == "play.stop2") { stopPlay(); return true; }
    if (id == "play.toggle") { togglePlay(); return true; }
    if (id == "view.instrument") { showInstrumentWindow (true); return true; }
    if (id == "view.fullscreen")
    {
        if (auto* w = findParentComponentOfClass<juce::DocumentWindow>()) w->setFullScreen (! w->isFullScreen());
        return true;
    }
    if (id == "sound.toggle")
    {
        soundOn = ! soundOn;
        if (soundOn) deviceManager.addAudioCallback (&player); else deviceManager.removeAudioCallback (&player);
        statusLbl.setText (soundOn ? "Sound on" : "Sound off", juce::dontSendNotification);
        return true;
    }
    return false;
}

bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    if (key.isKeyCode (juce::KeyPress::escapeKey) && midiLearn.on) { midiLearn.on = false; statusLbl.setText ("MIDI learn: stopped", juce::dontSendNotification); return true; }
    if (key.isKeyCode (juce::KeyPress::escapeKey) && sampleView.isShowing() && sampleView.closePopout()) return true;
    if (auto* e = Shortcuts::get().find (key))
        return runCommand (e->id);
    return playNoteKey (key, true);   // a note key nothing in the main window used (another view, the order list, a button, ...)
}

// The computer keyboard plays the selected instrument wherever the keys are free (0.3.181). A text field or a value field with the cursor keeps
// its keys (it uses them itself, so they never get here; a value column of the pattern in edit mode swallows the note keys it has no use for).
// In the Pattern view the pattern editor takes the key as if it had the focus (edit mode: the note is written at the cursor); everywhere
// else, and while the pattern cursor is in a value column in edit mode, the note only sounds.
bool MainComponent::playNoteKey (const juce::KeyPress& k, bool inMainWindow)
{
    const auto m = k.getModifiers();
    if (m.isCtrlDown() || m.isAltDown() || m.isCommandDown() || ! TrackerGrid::isNoteKey (k.getTextCharacter())) return false;
    if (inMainWindow && view == View::Pattern && ! (grid.editMode && grid.field != 0)) return grid.keyPressed (k);
    return grid.auditionKey (k.getKeyCode(), k.getTextCharacter());
}

// A key that reached one of our windows without being used. The window's own shortcuts come first (it runs them itself after this listener),
// and the windows whose letter keys do something else keep them: the performance pads and plug-in editors (those keys come through PluginHost::Bridge).
bool MainComponent::windowKey (const juce::KeyPress& k, juce::Component* window)
{
    if (window == nullptr) return false;
    if (k.isKeyCode (juce::KeyPress::escapeKey) && midiLearn.on) { midiLearn.on = false; statusLbl.setText ("MIDI learn: stopped", juce::dontSendNotification); return true; }
    if (k.isKeyCode (juce::KeyPress::escapeKey) && sampleView.isShowing() && sampleView.closePopout()) return true;   // (a pop-out window of the synth page)
    if (window == getTopLevelComponent())   // the main window: when the focus is inside this component, keyPressed above has already had the key
        return ! isParentOf (juce::Component::getCurrentlyFocusedComponent()) && keyPressed (k);
    if (Shortcuts::get().find (k) != nullptr || window == perfWin.get() || dynamic_cast<PluginWindow*> (window) != nullptr) return false;
    return playNoteKey (k, false);
}

// 0.3.181: the computer keyboard plays the selected instrument in every window, except where a text or value field has the cursor
juce::String MainComponent::runNoteKeyTests()
{
    juce::StringArray bad, info;
    engine.stop();
    const auto keepView = view;
    const bool keepEdit = grid.editMode, keepJazz = Config::get().keyjazz;
    const int keepField = grid.field, keepInst = grid.currentInst, keepOct = grid.octave, keepTrack = grid.cursorTrack, keepRow = grid.cursorRow;
    // the selected instrument is one that the cursor track does not play
    int track = -1, sel = -1;
    for (int t = 0; t < song.numTracks && sel < 0; ++t)
    {
        if (song.leaderOf (t) != t) continue;
        for (int i = 0; i < (int) song.instruments.size(); ++i)
        {
            const auto& in = song.instruments[(size_t) i];
            if (i != song.tracks[t].inst && (in.type == Instrument::Synth || (in.type == Instrument::Sampler && in.sample.getNumSamples() > 0))) { track = t; sel = i; break; }
        }
    }
    if (sel < 0) return "note keys: no instrument to try them with  FAIL\n";
    juce::String chars, vks;
    noteKeys (chars, vks, Config::get().keyLayout);
    grid.octave = 4; grid.cursorTrack = track; grid.cursorRow = 5; grid.field = 0; grid.editMode = false;
    Config::get().keyjazz = true;
    selectInstrument (sel);
    auto key = [&] (int i) { return juce::KeyPress ((int) juce::CharacterFunctions::toUpperCase (vks[i]), {}, chars[i]); };
    auto noteOf = [&] (int i) { return 60 + i; };   // (octave 4; the first 17 keys are the lower row)
    auto stopAll = [&] { grid.testReleaseKeys(); sampleView.stopHeld(); engine.previewAllOff(); };
    // the way ComponentPeer::handleKeyPress takes a key from the focused component up to its window (the window's listeners before the window itself)
    auto route = [this] (juce::Component* from, const juce::KeyPress& k)
    {
        for (auto* c = from; c != nullptr; c = c->getParentComponent())
        {
            if (c->getParentComponent() == nullptr && dynamic_cast<juce::DocumentWindow*> (c) != nullptr && windowKey (k, c)) return true;
            if (c->keyPressed (k)) return true;
        }
        return false;
    };
    auto cell = [&] () -> Cell& { return song.patterns[(size_t) song.order[(size_t) grid.orderIndex]].at (grid.cursorRow, grid.cursorTrack); };
    const Cell keepCell = cell();
    cell() = Cell {};
    auto plays = [&] (int i, const juce::String& what, int want)   // want: the instrument that should sound (-1: nothing)
    {
        const int got = engine.testPreviewInst (noteOf (i));
        if (got != want) bad.add (what + ": " + (got < 0 ? juce::String ("nothing played") : "instrument " + juce::String (got) + " played") + (want < 0 ? ", should be silent" : ", should be " + juce::String (want)));
        stopAll();
    };
    // 1. another view (mixer), even in edit mode: it only sounds
    showView (View::Mixer); grid.editMode = true;
    route (&mixer, key (0)); plays (0, "mixer view", sel);
    if (cell().note >= 0) bad.add ("mixer view: a note was written into the pattern");
    // 2. the pattern view, the focus on the order list: not editing it sounds, editing it is written with the selected instrument (as if the pattern had the focus)
    showView (View::Pattern); grid.editMode = false;
    route (&orderList, key (1)); plays (1, "order list, not editing", sel);
    grid.cursorRow = 5; grid.editMode = true;
    route (&orderList, key (2)); plays (2, "order list, editing", sel);
    const auto written = song.patterns[(size_t) song.order[(size_t) grid.orderIndex]].at (5, track);
    if (written.note != noteOf (2) || written.inst != sel) bad.add ("order list, editing: the note was not written with the selected instrument (" + juce::String (written.note) + " / " + juce::String (written.inst) + ")");
    grid.cursorRow = 5; cell() = Cell {};
    // 3. the cursor in a value column of the pattern (edit mode): that field keeps the note keys, nothing sounds or is written
    int nonHex = -1; for (int i = 0; i < 17 && nonHex < 0; ++i) if (juce::CharacterFunctions::getHexDigitValue (chars[i]) < 0 && ! juce::CharacterFunctions::isDigit (chars[i])) nonHex = i;
    if (nonHex < 0) { bad.add ("no note key that is not a hex digit"); nonHex = 0; }
    grid.field = 3;
    const bool kept = route (&grid, key (nonHex));
    plays (nonHex, "pattern value column", -1);
    if (! kept) bad.add ("pattern value column: the key went on");
    if (! cell().isEmpty()) bad.add ("pattern value column: the cell changed");
    // ... while the focus is somewhere else, the note sounds (nothing is written)
    route (&orderList, key (3)); plays (3, "order list, pattern cursor in a value column", sel);
    if (! cell().isEmpty()) bad.add ("order list, pattern cursor in a value column: the cell changed");
    grid.field = 0; grid.editMode = false;
    // 4. a tool window: a button with the focus plays the selected instrument; a text field and a value box (a label being edited) keep their keys
    {
        juce::Component content; content.setSize (400, 200);
        juce::TextButton btn ("x"); juce::TextEditor ed; juce::Label value ({}, "120");
        value.setEditable (true);
        content.addAndMakeVisible (btn); content.addAndMakeVisible (ed); content.addAndMakeVisible (value);
        btn.setBounds (0, 0, 100, 30); ed.setBounds (0, 40, 200, 30); value.setBounds (0, 80, 100, 30);
        juce::DocumentWindow w ("note key test", juce::Colours::black, juce::DocumentWindow::closeButton);
        w.setUsingNativeTitleBar (true);
        w.setContentNonOwned (&content, true);
        w.setTopLeftPosition (-3000, -3000);   // (off every screen)
        w.setVisible (true);
        floatwin::makeFullScreenAble (w);
        globalFocusChanged (&btn);   // (as when the window gets the focus)
        route (&btn, key (4)); plays (4, "tool window, a button has the focus", sel);
        const bool typed = route (&ed, key (5));
        plays (5, "text field", -1);
        if (! typed || ed.getText() != juce::String::charToString (chars[5])) bad.add ("text field: the key was not typed (" + ed.getText() + ")");
        value.showEditor();
        if (auto* te = value.getCurrentTextEditor()) { route (te, key (6)); plays (6, "value box being edited", -1); value.hideEditor (true); }
        else bad.add ("value box: no editor");
        // a shortcut is left to the window (it runs it itself after the listener)
        if (auto* e = Shortcuts::get().byId ("play.toggle"); e != nullptr && e->key.isValid() && windowKey (e->key, &w)) bad.add ("a shortcut was taken as a note");
        // the real way in (the window's peer), when the focus can be put into the window (not always: a program in the background may not take it)
        btn.grabKeyboardFocus();
        if (btn.hasKeyboardFocus (false) && w.getPeer() != nullptr) { w.getPeer()->handleKeyPress (key (7)); plays (7, "tool window through its peer", sel); info.add ("peer: checked"); }
        else info.add ("peer: not checked (no focus for a background program)");
        // the performance pads keep their letters
        std::unique_ptr<juce::DialogWindow> keep;
        std::swap (keep, perfWin);
        perfWin.reset (new juce::DialogWindow ("pads", juce::Colours::black, true, false));
        if (windowKey (key (8), perfWin.get())) bad.add ("the performance pads lost their keys");
        stopAll();
        perfWin.reset(); std::swap (keep, perfWin);
        w.removeKeyListener (&anyWindowKeys);
    }
    // 5. an effect plug-in window (through the plug-in key bridge) plays the selected instrument
    {
        int dummy = 0;
        if (plugins.onBridgeKey) plugins.onBridgeKey (reinterpret_cast<juce::AudioProcessor*> (static_cast<void*> (&dummy)), key (9).getKeyCode(), chars[9]);
        plays (9, "effect plug-in window", sel);
    }
    // 6. the instrument window plays the selected instrument too (its own keys)
    const int keepSvOct = sampleView.baseOctave;
    sampleView.baseOctave = 4;
    sampleView.keyPressed (key (10)); plays (10, "instrument window", sel);
    sampleView.baseOctave = keepSvOct;
    // 7. keyjazz off, not editing: the keys stay silent outside the pattern too
    Config::get().keyjazz = false;
    showView (View::Mixer);
    route (&mixer, key (11)); plays (11, "keyjazz off", -1);
    Config::get().keyjazz = keepJazz;
    // the main window's peer, in the mixer view (whatever has the focus there)
    if (auto* peer = getPeer(); peer != nullptr && (juce::Component::getCurrentlyFocusedComponent() == nullptr || getTopLevelComponent()->isParentOf (juce::Component::getCurrentlyFocusedComponent())
                                                    || juce::Component::getCurrentlyFocusedComponent() == getTopLevelComponent()))
    { peer->handleKeyPress (key (12)); plays (12, "main window through its peer (mixer view)", sel); info.add ("main peer: checked"); }
    else info.add ("main peer: not checked (the focus is in another window)");
    stopAll();
    cell() = keepCell;
    grid.editMode = keepEdit; grid.field = keepField; grid.octave = keepOct; grid.cursorTrack = keepTrack; grid.cursorRow = keepRow;
    selectInstrument (keepInst);
    showView (keepView);
    return "note keys play the selected instrument (" + juce::String (sel) + ", track " + juce::String (track + 1) + " plays " + juce::String (song.tracks[track].inst) + "): mixer view, order list, value column, tool window, text field, value box, shortcut, pads, effect plug-in, instrument window, keyjazz off; "
           + info.joinIntoString (", ") + (bad.isEmpty() ? " - ok" : " - " + bad.joinIntoString ("; ") + "  FAIL") + "\n";
}

// 0.3.182: a chord played on the computer keys is recorded into the note columns side by side, as one from a MIDI keyboard
juce::String MainComponent::runChordRecordTests()
{
    juce::StringArray bad;
    engine.stop();
    const auto keepView = view;
    const bool keepEdit = grid.editMode;
    const int keepField = grid.field, keepOct = grid.octave, keepTrack = grid.cursorTrack, keepRow = grid.cursorRow, keepStep = grid.editStep, keepInst = grid.currentInst;
    showView (View::Pattern);
    int lead = -1;
    for (int t = 0; t < song.numTracks && lead < 0; ++t) if (song.leaderOf (t) == t && song.columnsOf (t) == 1) lead = t;
    int inst = -1;
    for (int i = 0; i < (int) song.instruments.size() && inst < 0; ++i)
        if (const auto& in = song.instruments[(size_t) i]; in.type == Instrument::Synth && in.playMode == 0 && (in.playVoices == 0 || in.playVoices >= 4)) inst = i;   // (polyphonic: all chord notes sound)
    if (lead < 0 || inst < 0) return "chord recording on the computer keys: no single-column track or synth to try it with  FAIL\n";
    selectInstrument (inst);
    juce::String chars, vks;
    noteKeys (chars, vks, Config::get().keyLayout);
    auto key = [&] (int i) { return juce::KeyPress ((int) juce::CharacterFunctions::toUpperCase (vks[i]), {}, chars[i]); };
    auto pat = [&] () -> Pattern& { return song.patterns[(size_t) song.order[(size_t) grid.orderIndex]]; };
    std::vector<Cell> keepCells;
    for (int r = 0; r < 8; ++r) { keepCells.push_back (pat().at (r, lead)); pat().at (r, lead) = Cell {}; }
    auto at = [&] (int r, int c) { return c < song.columnsOf (lead) ? pat().at (r, lead + c) : Cell {}; };
    auto noteAt = [&] (int r, int c) { return at (r, c).note; };
    grid.cursorTrack = lead; grid.cursorRow = 0; grid.field = 0; grid.editMode = true; grid.editStep = 1; grid.octave = 4;
    // 1. C, E and G held together: one chord on row 0, in three columns (two are added), the cursor one row down in its own column
    grid.keyPressed (key (0)); grid.keyPressed (key (4)); grid.keyPressed (key (7));
    if (song.columnsOf (lead) != 3) bad.add ("chord: " + juce::String (song.columnsOf (lead)) + " columns, not 3");
    if (noteAt (0, 0) != 60 || noteAt (0, 1) != 64 || noteAt (0, 2) != 67) bad.add ("chord: row 0 holds " + juce::String (noteAt (0, 0)) + " " + juce::String (noteAt (0, 1)) + " " + juce::String (noteAt (0, 2)));
    if (at (0, 1).inst != inst || at (0, 2).inst != inst) bad.add ("chord: not the selected instrument");
    if (grid.cursorRow != 1 || grid.cursorTrack != lead) bad.add ("chord: the cursor is at row " + juce::String (grid.cursorRow) + ", column " + juce::String (grid.cursorTrack - lead + 1));
    if (engine.testPreviewInst (60) != inst || engine.testPreviewInst (64) != inst || engine.testPreviewInst (67) != inst) bad.add ("chord: a note stopped sounding when a column was added");
    // 2. the chord held (stopped): the next step repeats the whole chord
    grid.testFillStep();
    if (noteAt (1, 0) != 60 || noteAt (1, 1) != 64 || noteAt (1, 2) != 67 || grid.cursorRow != 2 || grid.cursorTrack != lead) bad.add ("holding the chord: row 1 holds " + juce::String (noteAt (1, 0)) + " " + juce::String (noteAt (1, 1)) + " " + juce::String (noteAt (1, 2)) + ", cursor row " + juce::String (grid.cursorRow));
    // 3. a key pressed while the chord is held joins it on that row (a fourth column)
    grid.keyPressed (key (11));
    if (song.columnsOf (lead) != 4 || noteAt (1, 3) != 71 || noteAt (0, 3) != kNone || grid.cursorRow != 2) bad.add ("a key joining the held chord: " + juce::String (song.columnsOf (lead)) + " columns, row 1 column 4 = " + juce::String (noteAt (1, 3)));
    // 4. let go, then one key: back in the cursor's column
    grid.testReleaseKeys();
    grid.keyPressed (key (2));
    if (noteAt (2, 0) != 62 || noteAt (2, 1) != kNone || grid.cursorRow != 3) bad.add ("one key after the chord: row 2 holds " + juce::String (noteAt (2, 0)) + " / " + juce::String (noteAt (2, 1)));
    grid.testReleaseKeys();
    // 5. a MIDI note and a key together make a chord too
    grid.cursorRow = 4;
    grid.midiNote (48, 100, true); grid.keyPressed (key (0));
    if (noteAt (4, 0) != 48 || noteAt (4, 1) != 60 || grid.cursorRow != 5) bad.add ("MIDI note + key: row 4 holds " + juce::String (noteAt (4, 0)) + " " + juce::String (noteAt (4, 1)));
    grid.midiNote (48, 0, false); grid.testReleaseKeys();
    // 6. edit mode off: a chord only sounds (nothing written, no column added)
    grid.editMode = false; grid.cursorRow = 6;
    const int cols = song.columnsOf (lead);
    grid.keyPressed (key (0)); grid.keyPressed (key (4));
    bool empty6 = true; for (int c = 0; c < song.columnsOf (lead); ++c) empty6 = empty6 && at (6, c).isEmpty();
    if (! empty6 || song.columnsOf (lead) != cols) bad.add ("edit mode off: something was written");
    if (engine.testPreviewInst (60) != inst || engine.testPreviewInst (64) != inst) bad.add ("edit mode off: the chord does not sound");
    grid.testReleaseKeys(); engine.previewAllOff();
    // put the song back
    while (song.columnsOf (lead) > 1) doRemoveColumn (lead);
    for (int r = 0; r < 8; ++r) pat().at (r, lead) = keepCells[(size_t) r];
    grid.editMode = keepEdit; grid.field = keepField; grid.octave = keepOct; grid.cursorTrack = keepTrack; grid.cursorRow = keepRow; grid.editStep = keepStep;
    selectInstrument (keepInst);
    showView (keepView);
    return "chord recording on the computer keys (chord into 3 columns, sounds kept, holding repeats it, a key joins it, single key after, MIDI + key, edit mode off)"
           + juce::String (bad.isEmpty() ? " - ok" : " - " + bad.joinIntoString ("; ") + "  FAIL") + "\n";
}

// 0.3.183: tempo modulation on the master: a tempo lane (automation) and a modulation route move the song's tempo; the rows follow it
juce::String MainComponent::runTempoModTests()
{
    juce::StringArray bad;
    // a click on every row, 120 BPM, 4 rows a beat: a row lasts 125 ms
    auto make = [] { auto sp = std::make_unique<Song>(); ftBase (*sp, 32, 1); sp->bpm = 120.0f; for (int r = 0; r < 32; ++r) { sp->patterns[0].at (r, 0).note = 60; sp->patterns[0].at (r, 0).inst = 0; } return sp; };
    auto onsets = [] (const std::vector<float>& a)   // the sample where each click starts
    {
        std::vector<double> on; int quiet = 1000;
        for (size_t i = 0; i < a.size(); ++i) { if (std::abs (a[i]) < 0.01f) ++quiet; else { if (quiet > 300) on.push_back ((double) i); quiet = 0; } }
        return on;
    };
    auto gapMs = [] (const std::vector<double>& on, size_t i) { return i + 1 < on.size() ? (on[i + 1] - on[i]) / 44.1 : -1.0; };
    juce::String notes;
    // 1. no tempo lane: 125 ms rows (as before)
    {
        auto sp = make();
        const auto on = onsets (ftRender (*sp, 2.0));
        if (on.size() < 10 || std::abs (gapMs (on, 3) - 125.0) > 0.5) bad.add ("steady tempo: rows of " + juce::String (gapMs (on, 3), 2) + " ms");
    }
    // 2. a tempo lane at the top (twice the song's tempo): 62.5 ms rows; its label and range
    {
        auto sp = make();
        AutoLane l; l.track = -1; l.param = kTempoParam; l.points = { { 0.0f, 1.0f, 0.0f } };
        sp->patterns[0].lanes.push_back (l);
        const auto on = onsets (ftRender (*sp, 1.5));
        if (on.size() < 10 || std::abs (gapMs (on, 3) - 62.5) > 0.5) bad.add ("tempo lane at 240 BPM: rows of " + juce::String (gapMs (on, 3), 2) + " ms");
        ParamDef d {}; juce::String label;
        if (! describeParam (*sp, -1, kTempoParam, d, label) || label != "Tempo (BPM)" || d.min != 60.0f || d.max != 240.0f || std::abs (normToValue (d, 0.5f) - 120.0f) > 0.01f)
            bad.add ("the master's tempo parameter: '" + label + "' " + juce::String (d.min) + ".." + juce::String (d.max));
        if (! describeParam (*sp, 0, 1, d, label) || label != "Pan") bad.add ("a track's parameter 1 is no longer its pan");
        // saved and loaded with the song
        auto bk = std::make_unique<Song>(); Song& back = *bk; back.fromVar (sp->toVar());
        if (back.patterns.empty() || back.patterns[0].lanes.empty() || back.patterns[0].lanes[0].track != -1 || back.patterns[0].lanes[0].param != kTempoParam) bad.add ("the tempo lane is not saved");
    }
    // 3. a ramp from the song's tempo (middle) to twice it over the pattern: every row is shorter than the one before
    {
        auto sp = make();
        AutoLane l; l.track = -1; l.param = kTempoParam; l.points = { { 0.0f, 0.5f, 0.0f }, { 32.0f, 1.0f, 0.0f } };
        sp->patterns[0].lanes.push_back (l);
        const auto on = onsets (ftRender (*sp, 3.5));
        bool shrinking = on.size() >= 30;
        for (size_t i = 1; shrinking && i + 1 < 30; ++i) shrinking = gapMs (on, i) < gapMs (on, i - 1) + 0.05;
        if (! shrinking || gapMs (on, 0) < 120.0 || gapMs (on, 28) > 70.0) bad.add ("tempo ramp: rows " + juce::String (gapMs (on, 0), 1) + " ms ... " + juce::String (gapMs (on, 28), 1) + " ms");
        notes << "ramp " << juce::String (gapMs (on, 0), 1) << " -> " << juce::String (gapMs (on, 28), 1) << " ms";
    }
    // 4. an LFO on the master's tempo (square, 4 beats: up for 2 beats, back for 2): the rows are shorter in the first half
    {
        auto sp = make();
        sp->lfos[0].shape = 3; sp->lfos[0].beats = 4.0f;
        ModRoute r; r.srcKind = 1; r.dstTrack = -1; r.param = kTempoParam; r.amount = 0.25f; r.enabled = true;
        sp->mods.push_back (r);
        double stopped = 0.0;
        const auto on = onsets (ftRender (*sp, 2.5, [&stopped] (Engine& e, double t) { if (t > 2.4 && stopped == 0.0) { e.stop(); stopped = -1.0; } else if (stopped < 0.0) stopped = e.liveTempo(); }));
        const double fast = gapMs (on, 2), slow = gapMs (on, 10);   // (beat 1 / beat 3)
        if (on.size() < 14 || ! (fast < 110.0 && std::abs (slow - 125.0) < 1.0)) bad.add ("tempo LFO: rows of " + juce::String (fast, 1) + " ms (up) and " + juce::String (slow, 1) + " ms (down)");
        if (stopped > 0.0 && std::abs (stopped - 120.0) > 0.01) bad.add ("stopped, the LFO still moves the tempo (" + juce::String (stopped, 2) + ")");
        notes << ", LFO " << juce::String (fast, 1) << " / " << juce::String (slow, 1) << " ms";
    }
    // 5. the label beside the BPM box shows the tempo as it plays
    {
        const float keep = song.bpm;
        song.bpm = 120.0f;
        info.showLiveTempo (96.5); const auto a = info.liveTempoText();
        info.showLiveTempo (120.0); const auto b = info.liveTempoText();
        info.showLiveTempo (0.0); const auto c = info.liveTempoText();
        song.bpm = keep;
        if (a != "96.5" || b != "BPM" || c != "BPM") bad.add ("the live tempo label shows '" + a + "' / '" + b + "' / '" + c + "'");
    }
    return "tempo on the master (steady, lane at 240 BPM, label + range, saved, ramp, LFO, stopped, live label; " + notes + ")"
           + juce::String (bad.isEmpty() ? " - ok" : " - " + bad.joinIntoString ("; ") + "  FAIL") + "\n";
}

// 0.3.184: several notes selected in the piano roll (click, Shift+click, a Shift+drag box, Ctrl+A) and moved together (Shift+Up: an octave)
juce::String MainComponent::runRollSelectTests()
{
    juce::StringArray bad;
    engine.stop();
    showView (View::Pattern);
    int lead = -1;
    for (int t = 0; t < song.numTracks && lead < 0; ++t) if (song.leaderOf (t) == t && song.columnsOf (t) == 1) lead = t;
    auto* p = grid.pat();
    if (lead < 0 || p == nullptr || p->numRows < 16) return "piano roll selection: no single-column track to try it on  FAIL\n";
    std::vector<Cell> keep;
    {
        const juce::ScopedLock sl (song.lock);
        for (int r = 0; r < p->numRows; ++r) { keep.push_back (p->at (r, lead)); p->at (r, lead) = Cell {}; }
        const int pitches[4] = { 60, 64, 67, 72 };   // C E G C, one every 4 rows
        for (int i = 0; i < 4; ++i) { auto& c = p->at (i * 4, lead); c.note = pitches[i]; c.inst = 0; }
    }
    openPianoRoll (lead, -1);
    auto* win = rollWindows.getLast();
    auto* roll = win != nullptr ? win->getRoll() : nullptr;
    if (roll == nullptr) return "piano roll selection: no window  FAIL\n";
    roll->testView (80, 0, 24.0f);
    auto src = juce::Desktop::getInstance().getMainMouseSource();
    auto ev = [&] (juce::Point<float> at, juce::ModifierKeys m, juce::Point<float> downAt, bool dragged)
    {
        const auto now = juce::Time::getCurrentTime();
        return juce::MouseEvent (src, at, m.withFlags (juce::ModifierKeys::leftButtonModifier), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, roll, roll, now, downAt, now, 1, dragged);
    };
    auto click = [&] (int row, int pitch, juce::ModifierKeys m) { const auto at = roll->testCellPos (row, pitch); roll->mouseDown (ev (at, m, at, false)); roll->mouseUp (ev (at, m, at, false)); };
    auto dragTo = [&] (int r0, int p0, int r1, int p1, juce::ModifierKeys m)
    {
        const auto a = roll->testCellPos (r0, p0), b = roll->testCellPos (r1, p1);
        roll->mouseDown (ev (a, m, a, false)); roll->mouseDrag (ev (b, m, a, true)); roll->mouseUp (ev (b, m, a, true));
    };
    auto key = [&] (int code, juce::ModifierKeys m = {}, juce::juce_wchar ch = 0) { return roll->keyPressed (juce::KeyPress (code, m, ch)); };
    auto notes = [&] { juce::String s; for (int r = 0; r < 16; ++r) if (grid.pat()->at (r, lead).note >= 0) s << r << ":" << grid.pat()->at (r, lead).note << " "; return s.trim(); };
    const juce::ModifierKeys none, shift (juce::ModifierKeys::shiftModifier), ctrl (juce::ModifierKeys::ctrlModifier);
    auto expect = [&] (const juce::String& what, const juce::String& want) { if (notes() != want) bad.add (what + ": " + notes() + " (want " + want + ")"); };

    // 1. a click selects one note, Shift+click adds one / takes it out again
    click (4, 64, none);
    if (roll->testSelectedCount() != 1) bad.add ("a click: " + juce::String (roll->testSelectedCount()) + " selected");
    click (8, 67, shift);
    const int two = roll->testSelectedCount();
    click (8, 67, shift);
    const int backOne = roll->testSelectedCount();
    click (8, 67, ctrl);
    if (two != 2 || backOne != 1 || roll->testSelectedCount() != 2) bad.add ("Shift / Ctrl + click: " + juce::String (two) + " / " + juce::String (backOne) + " / " + juce::String (roll->testSelectedCount()));
    // 2. Shift+Up: both selected notes an octave higher, the others stay; one undo step takes both back
    key (juce::KeyPress::upKey, shift);
    expect ("Shift+Up", "0:60 4:76 8:79 12:72");
    grid.undo();
    expect ("undo of Shift+Up", "0:60 4:64 8:67 12:72");
    // 3. Ctrl+A selects every note; Down moves them all a semitone, Up back
    key ('A', ctrl, 'a');
    if (roll->testSelectedCount() != 4) bad.add ("Ctrl+A: " + juce::String (roll->testSelectedCount()) + " selected");
    key (juce::KeyPress::downKey);
    expect ("Down", "0:59 4:63 8:66 12:71");
    key (juce::KeyPress::upKey);
    // 4. the velocity slider sets every selected note
    roll->testSetVelocity (64);
    bool vel = true; for (int r = 0; r < 16; r += 4) vel = vel && grid.pat()->at (r, lead).vol == 64;
    if (! vel) bad.add ("the velocity did not reach every selected note");
    // 5. too high for the keyboard: the whole chord stays where it is (no note is squeezed)
    for (int i = 0; i < 4; ++i) key (juce::KeyPress::upKey, shift);
    expect ("Shift+Up up to the top", "0:96 4:100 8:103 12:108");
    if (! roll->testInfo().startsWith ("Not moved")) bad.add ("no message when a move is refused ('" + roll->testInfo() + "')");
    grid.undo(); grid.undo(); grid.undo();
    expect ("three undos", "0:60 4:64 8:67 12:72");
    // 6. Esc empties the selection; a Shift+drag box selects the notes it touches
    key (juce::KeyPress::escapeKey);
    if (roll->testSelectedCount() != 0) bad.add ("Esc: " + juce::String (roll->testSelectedCount()) + " still selected");
    dragTo (1, 75, 10, 62, shift);
    if (roll->testSelectedCount() != 2) bad.add ("selection box: " + juce::String (roll->testSelectedCount()) + " selected, not 2");
    // 7. dragging one of them moves both (2 rows later, a semitone up)
    dragTo (4, 64, 6, 65, none);
    expect ("dragging the selection", "0:60 6:65 10:68 12:72");
    // 8. a click on one note of the selection (no drag) selects it alone; Delete removes the selected notes
    dragTo (5, 75, 11, 61, shift);
    const int boxed = roll->testSelectedCount();
    click (6, 65, none);
    if (boxed != 2 || roll->testSelectedCount() != 1) bad.add ("a click inside the selection: " + juce::String (boxed) + " -> " + juce::String (roll->testSelectedCount()));
    click (10, 68, shift);
    key (juce::KeyPress::deleteKey);
    expect ("Delete", "0:60 12:72");
    // 9. a move onto a note that is not selected is refused
    click (0, 60, none);
    for (int i = 0; i < 12; ++i) key (juce::KeyPress::rightKey);
    expect ("moving onto another note", "11:60 12:72");

    rollWindows.clear();
    {
        const juce::ScopedLock sl (song.lock);
        auto* pp = grid.pat();
        for (int r = 0; pp != nullptr && r < pp->numRows && r < (int) keep.size(); ++r) pp->at (r, lead) = keep[(size_t) r];
    }
    return "piano roll: several notes selected and moved together (click, Shift/Ctrl+click, Shift+Up octave + one undo, Ctrl+A, Down, velocity, top of the keyboard refused, Esc, box, group drag, click in a group, Delete, blocked move)"
           + juce::String (bad.isEmpty() ? " - ok" : " - " + bad.joinIntoString ("; ") + "  FAIL") + "\n";
}

// Every window of ours that gets the focus gets the note keys too: the tool windows, the dialogs, the instrument and effect windows. Not the
// pop-up menus, message boxes and the full-screen visuals (not a DocumentWindow: they keep their keys).
void MainComponent::globalFocusChanged (juce::Component* focused)
{
    if (focused == nullptr) return;
    if (auto* w = dynamic_cast<juce::DocumentWindow*> (focused->getTopLevelComponent())) w->addKeyListener (&anyWindowKeys);   // (added once: addKeyListener skips a listener it has)
}

void MainComponent::refreshTooltips()
{
    auto tip = [] (const char* text, const char* id) { auto k = Shortcuts::get().text (id); return juce::String (text) + (k.isEmpty() ? juce::String() : " (" + k + ")"); };
    newBtn.setTooltip (tip ("New song", "file.new"));
    openBtn.setTooltip (tip ("Open song", "file.open"));
    saveBtn.setTooltip (tip ("Save song", "file.save"));
    playBtn.setTooltip (tip ("Play song from start", "play.song"));
    playPatBtn.setTooltip (tip ("Loop current pattern", "play.loop"));
    playCurBtn.setTooltip (tip ("Play from cursor", "play.cursor"));
    stopBtn.setTooltip (tip ("Stop", "play.stop"));
    editBtn.setTooltip (tip ("Edit mode", "edit.toggle"));
}

//==============================================================================
juce::StringArray MainComponent::getMenuBarNames()
{
    return { "File", "Edit", "Module", "Pattern", "Instrument", "Sample", "Window", "Help" };
}

juce::PopupMenu MainComponent::getMenuForIndex (int index, const juce::String&)
{
    juce::PopupMenu m;
    auto item = [&] (int id, const juce::String& text, const juce::String& shortcut = {}, bool enabled = true, bool ticked = false)
    {
        juce::PopupMenu::Item it (text);
        it.itemID = id;
        it.isEnabled = enabled;
        it.isTicked = ticked;
        const auto* sid = shortcutIdFor (id);
        it.shortcutKeyDescription = sid != nullptr ? Shortcuts::get().text (sid) : shortcut;
        m.addItem (it);
    };
    switch (index)
    {
        case 0:
            item (FileNew, "New", "Ctrl+N"); item (FileOpen, "Open...", "Ctrl+O");
            {
                juce::PopupMenu rec; const auto& list = Config::get().recent;
                for (int i = 0; i < list.size(); ++i) { const juce::File f (list[i]); rec.addItem (RecentBase + i, f.getFileName() + "     " + f.getParentDirectory().getFileName(), true, f == currentFile); }   // (not looked up here: a drive of the network that is away would hold the menu up)
                if (list.isEmpty()) rec.addItem (-1, "(no songs yet)", false); else { rec.addSeparator(); rec.addItem (RecentClear, "Clear this list"); }
                m.addSubMenu ("Open recent", rec);
            }
            item (FileSave, "Save", "Ctrl+S"); item (FileSaveAs, "Save As...", "Ctrl+Shift+S");
            m.addSeparator();
            item (FileSaveTemplate, "Save as startup template...");
            {
                juce::PopupMenu sel, del;
                const auto cur = Config::get().startupTemplate;
                sel.addItem (StartupBase, "Blank song", true, cur.isEmpty());
                int i = 0;
                for (auto& f : templateFiles())
                {
                    sel.addItem (StartupBase + 1 + i, f.getFileNameWithoutExtension(), true, cur == f.getFileName());
                    del.addItem (TemplateDeleteBase + i, f.getFileNameWithoutExtension());
                    ++i;
                }
                if (i == 0) del.addItem (-1, "(no templates saved)", false);
                m.addSubMenu ("Startup template", sel);
                m.addSubMenu ("Delete a template", del);
            }
            m.addSeparator(); item (FileExport, "Export audio (WAV / MP3)...", "Ctrl+E");
            item (FileExportStems, "Export stems / loop...", "");
            item (FileExportMidi, "Export MIDI file...", "");
            item (FileImportMidi, "Import MIDI file... (at the cursor)", "");
            m.addSeparator(); item (FileDemoTrap, "Load demo: Glass Crown (trap)"); item (FileDemoDeep, "Load demo: Low Tide (deep house)"); item (FileDemoGlitch, "Load demo: Ferrofluid (neurofunk)"); item (FileDemoVictory, "Load demo: Bitcrushed Victory (chip anthem)");   // (0.3.185: the older demos are only used by the self-tests now)
            m.addSeparator(); item (FileQuit, "Quit");
            break;
        case 1:
            item (EditUndo, "Undo", "Ctrl+Z"); item (EditRedo, "Redo", "Ctrl+Y");
            item (EditHistory, "History (time travel)...");
            m.addSeparator();
            item (EditCut, "Cut", "Ctrl+X"); item (EditCopy, "Copy", "Ctrl+C"); item (EditPaste, "Paste", "Ctrl+V");
            item (EditClear, "Clear", "Del"); item (EditSelectAll, "Select all", "Ctrl+A");
            m.addSeparator();
            break;
        case 2:
            item (ModuleConfig, "Configuration..."); item (WinColours, "Colors..."); item (ModuleShortcuts, "Keyboard shortcuts..."); item (ModulePlugins, "Plug-ins used in this song..."); item (ModFxRack, "FX rack..."); item (ModNotes, "Song notes..."); item (ModMatrixCmd, "Modulation matrix / sidechain...");
            m.addSeparator();
            item (ModRecordTrack, "Record sound onto this track from here...");
            item (ModHqSound, "HQ sound for this song (stereo samples, clean drives, limiter, new reverb)", {}, true, song.hqSound);
            {
                juce::PopupMenu r;   // 0.3.267
                r.addItem (ModFxRules, "M-Track3r (as in every song before)", true, song.trackerFx == 0);
                r.addItem (ModFxRules + 1, "FastTracker 2 and ProTracker", true, song.trackerFx == 1);
                r.addItem (ModFxRules + 2, "Impulse Tracker", true, song.trackerFx == 2);
                m.addSubMenu ("The effect column of this song works as in", r);
            }
            item (ModImportReport, "Import report of the last module...", {}, lastImport.kind.isNotEmpty());
            m.addSeparator();
            addTrackItems (m, grid.cursorTrack);
            item (ModuleAddTrack, "Add track at the end", {}, song.numTracks < kMaxTracks);
            item (ModAddColumn, "Add note column to current track (polyphony)", {}, song.numTracks < kMaxTracks);
            item (ModRemoveColumn, "Remove last note column of current track", {}, song.columnsOf (song.leaderOf (grid.cursorTrack)) > 1);
            item (ModPianoRoll, "Piano roll of current track...");
            item (ModuleRemoveTrack, "Remove last track", {}, song.numTracks > 1);
            break;
        case 3:
            item (VoiceCmdId, "Play with your voice (hum, whistle or beatbox live)...");
            item (AudioToNotesCmd, "Audio to notes (hum a melody, beatbox a rhythm)...");
            item (PatBeat, "Beat generator...");
            item (PatGroove, "Groove pool...");
            {
                juce::PopupMenu fm;
                const auto fn = rf::subdivisionNames();
                for (int i = 0; i < fn.size(); ++i) { const int per = rf::subdivisionOf (i); fm.addItem (FixRhythmBase + i, fn[i], per == 0 || song.lpb % per == 0); }
                m.addSubMenu ("Fix rhythm of the melody (selection, or the whole pattern)", fm);
            }
            item (PatMorph, "Morph patterns...");
            item (EvolveCmd, "Mutate pattern (DNA)...");
            item (ChordsCmd, "Chord track...");
            item (NoteFxCmd, "Note effects of this track (arpeggiator, strum, Euclid...)...");
            item (TuningCmd, "Microtonal tuning (24 steps, just intonation, .scl...)...");
            item (RiffCmd, "Microtonal riffs between my notes...");
            item (LearnCmd, "Learn melody style...");
            item (PatNew, "New pattern"); item (PatDup, "Duplicate pattern"); item (PatClear, "Clear pattern");
            m.addSeparator();
            item (PatTranspUp, "Transpose +1 semitone"); item (PatTranspDown, "Transpose -1 semitone");
            item (PatOctUp, "Transpose +1 octave"); item (PatOctDown, "Transpose -1 octave");
            m.addSeparator();
            {
                static const int probs[] = { 100, 90, 75, 50, 33, 25, 10 };
                juce::PopupMenu pm, cm;
                for (int i = 0; i < (int) (sizeof (probs) / sizeof (int)); ++i)
                {
                    juce::PopupMenu::Item it (juce::String (probs[i]) + " %" + (probs[i] == 100 ? " (always)" : ""));
                    it.itemID = TrigProbBase + probs[i];
                    pm.addItem (it);
                }
                for (int i = 0; i < kNumConds; ++i)
                {
                    juce::PopupMenu::Item it (condName (i));
                    it.itemID = TrigCondBase + i;
                    cm.addItem (it);
                }
                {
                    // puts the notes of the selection (the whole pattern when nothing is selected) on the grid the melody was meant for; Edit > Undo puts them back
                    juce::PopupMenu fm;
                    const auto fn = rf::subdivisionNames();
                    for (int i = 0; i < fn.size(); ++i)
                    {
                        const int per = rf::subdivisionOf (i);
                        fm.addItem (FixRhythmBase + i, fn[i], per == 0 || song.lpb % per == 0);
                    }
                    m.addSubMenu ("Fix rhythm of selected notes (or the pattern)", fm);
                }
                m.addSubMenu ("Trigger chance of selected notes", pm);
                m.addSubMenu ("Trigger condition of selected notes", cm);
            }
            break;
        case 4:
            item (InstNewSynth, "New synth instrument"); item (InstNewDrum, "New drum synth instrument"); item (InstLoadSample, "Load sample..."); item (InstLibrary, "Sample library (indexed: filter by kind, key, BPM)..."); item (InstLoadMulti, "Load multisample (SFZ / SoundFont)...");
            m.addSeparator();
            item (InstRecord, "Record audio into a new instrument...");
            item (InstFatten, "Fatten selected synth (fuller, wider)");
            item (InstFattenAll, "Fatten all synths in this song");
            item (InstRemove, "Remove selected instrument...");
            item (InstPlugin, "New plug-in instrument (VST2 / VST3 / CLAP)..."); item (InstChangePlugin, "Change plug-in of selected instrument...");
            item (InstHardware, "New ext.Hardware instrument (MIDI out to a synth or drum machine)...");
            item (InstTrackMenu, "Choose instrument for current track...");
            {
                const int sel = instList.getSelected();
                const bool isPlug = sel < (int) song.instruments.size() && song.instruments[(size_t) sel].type == Instrument::Plugin;
                item (InstShowPlugin, "Show plug-in window", "Double-click", isPlug);
                item (InstPluginList, "List of all plug-ins and their tracks (VST button)", {}, true, instList.isPluginList());
            }
            m.addSeparator();
            item (PluginScan, "Scan for new plug-ins"); item (PluginRescan, "Rescan all plug-ins");
            break;
        case 5:
            item (SampReverse, "Reverse"); item (SampNormalize, "Normalize");
            item (SampFadeIn, "Fade in"); item (SampFadeOut, "Fade out");
            m.addSeparator();
            item (SampCrop, "Crop to selection"); item (SampDelete, "Delete selection");
            item (SampSilence, "Silence selection"); item (SampRepeat, "Repeat selection");
            m.addSeparator();
            item (SampGainUp, "Amplify +3 dB"); item (SampGainDown, "Amplify -3 dB");
            item (SampInvert, "Invert phase"); item (SampDc, "Remove DC offset");
            m.addSeparator();
            item (SampTrim, "Trim silence"); item (SampMono, "Mix to mono");
            item (SampOctUp, "Octave up (resample)"); item (SampOctDown, "Octave down (resample)");
            m.addSeparator();
            item (SampLoopSel, "Loop = selection"); item (SampLoopClear, "Clear loop");
            m.addSeparator();
            item (ResampleCmd, "Resample pattern / song to a new sample...");
            break;
        case 6:
            item (WinPattern, "Pattern editor", "F12", true, view == View::Pattern);
            item (WinMixer, "Mixer", "Shift+F11", true, view == View::Mixer);
            item (WinSample, "Sample / synth editor (floating window)", "F10", true, instrumentWindowOpen());
            item (WinAuto, "Automation", "Ctrl+F11", true, view == View::Auto);
            item (WinLanes, "Lane view (the song from left to right)", "Shift+F12", true, view == View::Lanes);
            item (WinSession, "Session view (clips and scenes)", "Ctrl+Shift+F12", true, view == View::Session);
            m.addSeparator();   // (0.3.220)
            item (WinFloatMixer, "Mixer in its own window", {}, true, isFloating (View::Mixer));
            item (WinFloatAuto, "Automation in its own window", {}, true, isFloating (View::Auto));
            item (WinFloatLanes, "Lane view in its own window", {}, true, isFloating (View::Lanes));
            item (WinFloatSession, "Session view in its own window", {}, true, isFloating (View::Session));
            m.addSeparator();
            item (PerformCmd, "Live performance grid...");
            item (SongMapCmd, "Song map...");
            item (CoopCmd, "Co-op session (host / join)...");
            item (AnalyserCmd, "Mix analyser...");
            item (MidiMapCmd, "MIDI controllers...");
            item (WinPerformance, "Performance (CPU per track)...");
            item (WinFoldTop, "Fold the top panels away (order, song, instruments)", {}, true, Config::get().topHidden);
            item (WinPalette, "Command palette...");
            item (WinVisuals, "Visual synth (master output)...");
            break;
        case 7:
            item (HelpManual, "Instruction manual");
            m.addSeparator();
            item (HelpKeys, "Keyboard shortcuts..."); item (HelpEffects, "Effect commands");
            m.addSeparator();
            item (HelpLog, "Show the trouble log file (tracker.log)");
            m.addSeparator();
            item (HelpVersion, "Check for a new version...");
            if (UpdateCheck::canAsk) item (HelpVersionWeekly, "Check every week, when M-Track3r starts", {}, true, Config::get().checkVersion);
            m.addSeparator();
            item (HelpAbout, "About M-Track3r and licences...");
            break;
        default: break;
    }
    return m;
}

void MainComponent::menuItemSelected (int id, int)
{
    switch (id)
    {
        case FileNew: newSong(); break;
        case FileSaveTemplate: saveStartupTemplate(); break;
        case FileDemoFunk: case FileDemoHouse: case FileDemoHalfTwo: case FileDemoElectro: case FileDemoTrap: case FileDemoDeep: case FileDemoGlitch: case FileDemoVictory:
            confirmDiscard ([this, which = id == FileDemoVictory ? 7 : id == FileDemoGlitch ? 6 : id == FileDemoDeep ? 5 : id == FileDemoTrap ? 4 : id == FileDemoElectro ? 3 : id == FileDemoHalfTwo ? 2 : id == FileDemoFunk ? 1 : 0] { loadDemo (which); });
            break;
        case FileOpen: openSong(); break;
        case RecentClear: Config::get().recent.clear(); Config::get().save(); break;
        case HelpVersion: askVersion (true); break;
        case HelpVersionWeekly:
            Config::get().checkVersion = ! Config::get().checkVersion; Config::get().save();
            statusLbl.setText (Config::get().checkVersion ? "M-Track3r asks GitHub once a week whether there is a newer version. Nothing about you or your songs is sent." : "M-Track3r does not look for new versions any more.", juce::dontSendNotification);
            break;
        case FileSave: saveSong (false); break;
        case FileSaveAs: saveSong (true); break;
        case FileExport: exportWav(); break;
        case FileExportStems: exportStems(); break;
        case FileExportMidi: exportMidi(); break;
        case FileImportMidi: importMidiDialog(); break;
        case FileQuit: requestQuit(); break;
        case EditUndo: undoAnywhere (false); break;   // the latest change, in the pattern, the lane view, the session view or the mixer; the sample / synth editor undoes inside its own window (instrumentWindowKey)
        case EditRedo: undoAnywhere (true); break;
        case EditCut: if (editTarget() == View::Lanes) laneView.cut(); else grid.copySel (true); break;   // in the lane view: the selected block
        case EditCopy: if (editTarget() == View::Lanes) laneView.copy(); else grid.copySel (false); break;
        case EditPaste: if (editTarget() == View::Lanes) laneView.paste(); else grid.paste(); break;
        case EditClear: if (editTarget() == View::Lanes) laneView.clear(); else grid.clearSel(); break;
        case EditSelectAll: grid.selectAll(); break;
        case ModuleConfig: showConfig(); break;
        case TrackInsBefore: case TrackInsAfter: case TrackDup: case TrackLeft: case TrackRight: case TrackDelete: trackCommand (id, grid.cursorTrack); break;
        case ModuleAddTrack: addTrack (1); break;
        case ModHqSound: info.setHq (! song.hqSound); break;
        case ModFxRules: case ModFxRules + 1: case ModFxRules + 2: { const juce::ScopedLock sl (song.lock); song.trackerFx = id - ModFxRules; break; }
        case ModImportReport: showImportReport(); break;
        case ModuleRemoveTrack: addTrack (-1); break;
        case PatNew: orderCommand (OrderList::NewPattern); break;
        case PatDup: orderCommand (OrderList::DupPattern); break;
        case PatClear: grid.clearPattern(); break;
        case PatBeat: showBeatGenerator(); break;
        case PatGroove: showGroove(); break;
        case WinFoldTop: foldTop (! Config::get().topHidden); break;
        case ModRecordTrack: recordOntoTrack (song.leaderOf (grid.cursorTrack), grid.orderIndex, grid.cursorRow); break;
        case WinPalette: showPalette(); break;
        case WinPerformance: showPerformance(); break;
        case FixRhythmBase: case FixRhythmBase + 1: case FixRhythmBase + 2: case FixRhythmBase + 3: case FixRhythmBase + 4: case FixRhythmBase + 5:
            grid.fixRhythm (rf::subdivisionOf (id - FixRhythmBase)); break;
        case PatMorph: showMorph(); break;
        case EditHistory: showHistory(); break;
        case ModMatrixCmd: showModMatrix(); break;
        case PerformCmd: showPerform(); break;
        case ResampleCmd: showResample(); break;
        case EvolveCmd: showEvolve(); break;
        case ChordsCmd: showChords(); break;
        case NoteFxCmd: showNoteFx(); break;
        case TuningCmd: showTuning(); break;
        case RiffCmd: showRiffs(); break;
        case AudioToNotesCmd: showAudioToNotes(); break;
        case VoiceCmdId: showVoice(); break;
        case LearnCmd: showLearn(); break;
        case SongMapCmd: showSongMap(); break;
        case CoopCmd: showCoop(); break;
        case AnalyserCmd: showAnalyser(); break;
        case MidiMapCmd: showMidiMap(); break;
        case PatTranspUp: grid.transpose (1); break;
        case PatTranspDown: grid.transpose (-1); break;
        case PatOctUp: grid.transpose (12); break;
        case PatOctDown: grid.transpose (-12); break;
        case InstNewSynth:
        {
            {
                const juce::ScopedLock sl (song.lock);
                Instrument in = vaInit();   // the default synth is the analog engine, everything on default
                in.name = "Synth " + juce::String (song.instruments.size());
                song.instruments.push_back (std::move (in));
            }
            selectInstrument ((int) song.instruments.size() - 1);
            break;
        }
        case InstNewDrum:   // 0.3.271: the drum synth, with the 808 kit on its twelve pads
        {
            {
                const juce::ScopedLock sl (song.lock);
                Instrument in = defaultSynth (8);
                in.name = "Drums " + juce::String (song.instruments.size());
                song.instruments.push_back (std::move (in));
            }
            selectInstrument ((int) song.instruments.size() - 1);
            break;
        }
        case InstLoadSample: loadSampleDialog(); break;
        case InstFatten: case InstFattenAll:
        {
            int n = 0;
            {
                const juce::ScopedLock sl (song.lock);
                if (id == InstFattenAll) n = fattenAllSynths (song, 1.0f);
                else { const int sel = instList.getSelected(); if (sel >= 0 && sel < (int) song.instruments.size() && fattenInstrument (song.instruments[(size_t) sel], 1.0f)) n = 1; }
            }
            sampleView.setInstrument (grid.currentInst);
            instList.refresh (grid.currentInst);
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Fatten",
                n > 0 ? juce::String (n) + (n == 1 ? " synth instrument is" : " synth instruments are") + " fuller and wider now (unison, layers, fat, width, chorus, body, warmth were raised, never lowered). Edit > History brings the old sound back."
                      : "Nothing to change: there is no synth instrument here, or it is already as fat as the recipe makes it.");
            break;
        }
        case InstRecord: recordInto (-1, true); break;
        case ModNotes: showNotes(); break;
        case InstRemove: removeInstrument (instList.getSelected()); break;
        case InstPlugin: addPluginInstrument(); break;
        case InstHardware: addHardwareInstrument(); break;
        case InstLoadMulti: importMultisampleDialog(); break;
        case InstLibrary: showSampleLibrary ("Sample library", [this] (const juce::File& f) { loadSampleFile (f); }, this); break;
        case InstShowPlugin: openInstrumentEditor (instList.getSelected()); break;
        case InstPluginList: instList.setPluginList (! instList.isPluginList()); break;
        case InstChangePlugin: replacePlugin (instList.getSelected()); break;
        case InstTrackMenu: showTrackMenu (grid.cursorTrack); break;
        case ModulePlugins: showSongPlugins(); break;
        case ModFxRack: showRackWindow(); break;
        case ModAddColumn: addColumn (grid.cursorTrack); break;
        case ModRemoveColumn: removeColumn (grid.cursorTrack); break;
        case ModPianoRoll: openPianoRoll (grid.cursorTrack); break;
        case PluginScan: plugins.startScan (false); break;
        case PluginRescan: plugins.startScan (true); break;
        case SampReverse: sampleView.reverse(); break;
        case SampNormalize: sampleView.normalize(); break;
        case SampFadeIn: sampleView.fadeIn(); break;
        case SampFadeOut: sampleView.fadeOut(); break;
        case SampCrop: sampleView.crop(); break;
        case SampDelete: sampleView.deleteSel(); break;
        case SampSilence: sampleView.silence(); break;
        case SampInvert: sampleView.invert(); break;
        case SampGainUp: sampleView.amplify (3.0f); break;
        case SampGainDown: sampleView.amplify (-3.0f); break;
        case SampDc: sampleView.removeDc(); break;
        case SampMono: sampleView.toMono(); break;
        case SampTrim: sampleView.trimSilence(); break;
        case SampOctUp: sampleView.resample (2.0); break;
        case SampOctDown: sampleView.resample (0.5); break;
        case SampRepeat: sampleView.repeatSel(); break;
        case SampLoopSel: sampleView.loopFromSelection(); break;
        case SampLoopClear: sampleView.clearLoop(); break;
        case WinPattern: showView (View::Pattern); break;
        case WinMixer: showView (View::Mixer); break;
        case WinSample: showInstrumentWindow(); break;
        case WinAuto: showView (View::Auto); break;
        case WinLanes: showView (View::Lanes); break;
        case WinSession: showView (View::Session); break;
        case WinFloatMixer: case WinFloatAuto: case WinFloatLanes: case WinFloatSession:
        {
            const auto v = slotView (id - WinFloatMixer);
            if (isFloating (v)) redockView (v); else undockView (v);
            break;
        }
        case WinColours: showColours(); break;
        case WinVisuals: visualSynth().showWindow(); break;
        case ModuleShortcuts: case HelpKeys: showConfig (5); break;
        case HelpManual:   // the manual is one HTML file next to the program; it opens in the web browser
        {
            const auto f = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile ("manual.html");
            if (! f.existsAsFile() || ! f.startAsProcess())
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Instruction manual",
                    "The manual (manual.html) was not found next to the program:\n" + f.getFullPathName() + "\n\nInstall M-Track3r again to put it back.");
            break;
        }
        case HelpLog: instance::dataDir().getChildFile (instance::logName()).revealToUser(); break;   // (this copy's own log)
        case HelpAbout:   // (0.3.252) the version and the licences of the third-party software
        {
            juce::DialogWindow::LaunchOptions o;
            o.content.setOwned (new AboutPanel());
            o.dialogTitle = "About M-Track3r";
            o.componentToCentreAround = this;
            o.dialogBackgroundColour = Config::get().theme().card;
            o.escapeKeyTriggersCloseButton = true;
            o.useNativeTitleBar = true;
            o.resizable = true;
            o.launchAsync();
            break;
        }
        case HelpEffects:
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Effect commands",
                "Pxx pan (80 = centre)    Cxx cut after xx/256 of a row    Dxx delay note by xx ticks\n"
                "Rxx retrigger every xx ticks    Oxx sample offset (xx*256)    Axy arpeggio    Uxx / Jxx pitch slide up / down\n\n"
                "Mixer: click a slot to pick an insert effect; the A button in the effect editor creates an automation envelope.\n"
                "Every key can be changed in Module > Keyboard shortcuts.");
            break;
        default:
            if (id >= StartupBase && id < StartupBase + 100)
            {
                const auto files = templateFiles();
                const int k = id - StartupBase - 1;
                Config::get().startupTemplate = k >= 0 && k < files.size() ? files[k].getFileName() : juce::String();
                Config::get().save();
            }
            else if (id >= RecentBase && id < RecentClear) openRecent (id - RecentBase);
            else if (id >= TemplateDeleteBase && id < TemplateDeleteBase + 100)
            {
                const auto files = templateFiles();
                const int k = id - TemplateDeleteBase;
                if (k >= 0 && k < files.size())
                {
                    const auto f = files[k];
                    juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::QuestionIcon, "Delete template",
                                                                                                "Delete the template \"" + f.getFileNameWithoutExtension() + "\"?", "Delete", "Cancel", this),
                                                  [f] (int r)
                    {
                        if (r != 1) return;
                        f.deleteFile();
                        if (Config::get().startupTemplate == f.getFileName()) { Config::get().startupTemplate = {}; Config::get().save(); }
                    });
                }
            }
            else if (id >= FixRhythmBase && id < FixRhythmBase + 6) grid.fixRhythm (rf::subdivisionOf (id - FixRhythmBase));
            else if (id >= TrigProbBase && id <= TrigProbBase + 100) grid.setTrigger (id - TrigProbBase, -1);
            else if (id >= TrigCondBase && id < TrigCondBase + kNumConds) grid.setTrigger (-1, id - TrigCondBase);
            break;
    }
}

//==============================================================================
void MainComponent::togglePlay()
{
    if (engine.isPlaying() || engine.isCounting()) stopPlay(); else playSong();
}

void MainComponent::showView (View v)
{
    if (isFloating (v))   // (0.3.220) a view in its own window: that window comes to the front, the main window keeps what it shows
    {
        auto& w = *docks[(size_t) dockSlot (v)];
        if (w.isMinimised()) w.setMinimised (false);
        w.toFront (true);
    }
    else
    {
        view = v;
        grid.setVisible (v == View::Pattern);
        for (int s = 0; s < 4; ++s)
            if (docks[(size_t) s] == nullptr) slotComp (s).setVisible (v == slotView (s));
        if (v == View::Pattern) grid.grabKeyboardFocus();
    }
    syncTabs();
    if (v == View::Mixer) mixer.refresh();
    if (v == View::Auto) autoView.refresh();
    if (v == View::Session) { sessionView.refresh(); sessionView.grabKeyboardFocus(); }
}

// The tabs show what the main window shows (a tab of a view in its own window is never lit: it gets a small pop-out mark instead, paintOverChildren)
void MainComponent::syncTabs()
{
    viewPattern.setToggleState (view == View::Pattern, juce::dontSendNotification);
    viewMixer.setToggleState (view == View::Mixer, juce::dontSendNotification);
    viewAuto.setToggleState (view == View::Auto, juce::dontSendNotification);
    viewLanes.setToggleState (view == View::Lanes, juce::dontSendNotification);
    viewSession.setToggleState (view == View::Session, juce::dontSendNotification);
    undockBtn.setVisible (dockSlot (view) >= 0);
    repaint (tabStrip);
}

juce::Component& MainComponent::slotComp (int s)
{
    switch (s) { case 0: return mixer; case 1: return autoView; case 2: return laneView; default: return sessionView; }
}

juce::Button& MainComponent::slotTab (int s)
{
    switch (s) { case 0: return viewMixer; case 1: return viewAuto; case 2: return viewLanes; default: return viewSession; }
}

// 0.3.220: a view of the main window into a window of its own. The window opens where it was last time (else over the place of the view, a little lower);
// the main window goes back to the pattern when it showed this view. The keys of the window are the main window's shortcuts (play, stop, undo, ...).
void MainComponent::undockView (View v)
{
    const int s = dockSlot (v);
    if (s < 0 || docks[(size_t) s] != nullptr) return;
    auto& c = slotComp (s);
    const auto fallback = localAreaToGlobal (viewCard.withTrimmedTop (47)).translated (36, 36);
    removeChildComponent (&c);
    c.setVisible (true);
    juce::Component::SafePointer<MainComponent> sp (this);
    docks[(size_t) s] = std::make_unique<DockWindow> (c, slotName (s),
                                                      [this] (const juce::KeyPress& k) { const auto* e = Shortcuts::get().find (k); return e != nullptr && runCommand (e->id); },
                                                      [sp, v] { if (sp != nullptr) sp->redockView (v); });
    if (view == v) showView (View::Pattern);
    docks[(size_t) s]->showAt (Config::get().dockWin[s], fallback);
    Config::get().dockFloat |= 1 << s;
    dockChanged = true;
    syncTabs();
    if (v == View::Mixer) mixer.refresh();
    if (v == View::Auto) autoView.refresh();
    if (v == View::Session) { sessionView.refresh(); sessionView.grabKeyboardFocus(); }
    statusLbl.setText (slotName (s) + " is in its own window now (\"Dock in main window\" at the top of it puts it back)", juce::dontSendNotification);
    repaint();
}

// ... and back into the main window (the button at the top of its window, its close button, a right-click on the tab or the Window menu)
void MainComponent::redockView (View v, bool show)
{
    const int s = dockSlot (v);
    if (s < 0 || docks[(size_t) s] == nullptr) return;
    auto& cfg = Config::get();
    cfg.dockWin[s] = docks[(size_t) s]->stateString();
    cfg.dockFloat &= ~(1 << s);
    dockChanged = true;
    auto& c = slotComp (s);
    docks[(size_t) s].reset();   // (the frame lets go of the view)
    addChildComponent (c, getIndexOfChildComponent (&grid) + 1);
    resized();
    if (show) showView (v);
    else { c.setVisible (false); syncTabs(); }
    statusLbl.setText (slotName (s) + " is back in the main window", juce::dontSendNotification);
    repaint();
}

// Undo / Copy / Paste / ... act on the view in the window that is active (a view in its own window when that window is in front, else the view of the main window)
// Takes back (or brings back) the latest change, wherever it was made (0.3.264, see UndoOrder.h)
void MainComponent::undoAnywhere (bool redo)
{
    mixUndo.poll (song);   // (a change of a moment ago is a step too)
    auto able = [this, redo] (const void* o)
    {
        if (o == &grid) return redo ? grid.canRedoEdit() : grid.canUndoEdit();
        if (o == &laneView) return redo ? laneView.canRedo() : laneView.canUndo();
        if (o == &sessionView) return redo ? sessionView.canRedo() : sessionView.canUndo();
        if (o == &mixUndo) return redo ? mixUndo.canRedo() : mixUndo.canUndo();
        if (o == &trackUndo) return redo ? ! trackRedo.empty() : ! trackUndo.empty();
        return false;
    };
    const void* o = undoorder::next (redo, able);
    juce::String where;
    if (o == &grid) { redo ? grid.redo() : grid.undo(); where = "in the pattern"; }
    else if (o == &laneView) { redo ? laneView.redo() : laneView.undo(); where = "in the song"; }
    else if (o == &sessionView) { redo ? sessionView.redo() : sessionView.undo(); where = "in the session"; }
    else if (o == &mixUndo) { redo ? mixUndo.redo (song) : mixUndo.undo (song); where = "in the mixer"; }
    else if (o == &trackUndo) { auto& st = redo ? trackRedo : trackUndo; const auto what = st.back().what; if (! stepTracks (redo)) return; where = "- " + what; }
    statusLbl.setText (o == nullptr ? (redo ? "Nothing to redo" : "Nothing to undo") : (redo ? "Redone " : "Undone ") + where, juce::dontSendNotification);
}

MainComponent::View MainComponent::editTarget() const
{
    for (int s = 0; s < 4; ++s)
        if (docks[(size_t) s] != nullptr && docks[(size_t) s]->isActiveWindow()) return slotView (s);
    return view;
}

// At the start: the views that were in their own windows when the program was closed open there again
void MainComponent::restoreDocks()
{
    const int mask = Config::get().dockFloat;
    if (mask == 0) return;
    juce::Component::SafePointer<MainComponent> sp (this);
    juce::Timer::callAfterDelay (300, [sp, mask]
    {
        if (sp == nullptr) return;
        for (int s = 0; s < 4; ++s)
            if ((mask & (1 << s)) != 0) sp->undockView (slotView (s));
        sp->dockChanged = false;
    });
}

// A right-click on the tab of the Mixer, Automation, Lanes or Session view
void MainComponent::showTabMenu (juce::Component* tab)
{
    int s = -1;
    for (int k = 0; k < 4; ++k) if (&slotTab (k) == tab) s = k;
    if (s < 0) return;
    const auto v = slotView (s);
    juce::PopupMenu m;
    m.addSectionHeader (slotName (s));
    if (isFloating (v)) { m.addItem (2, "Bring its window to the front"); m.addItem (1, "Dock in main window"); }
    else m.addItem (1, "Open in its own window");
    juce::Component::SafePointer<MainComponent> sp (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (tab), [sp, v] (int r)
    {
        if (sp == nullptr || r == 0) return;
        if (r == 2) sp->showView (v);
        else if (sp->isFloating (v)) sp->redockView (v);
        else sp->undockView (v);
    });
}

//==============================================================================
// 0.3.221: the command palette (Ctrl+K). Everything it can find: every menu command (with the path of its submenu), the shortcut commands no menu has,
// the instruments, the places in the order, the tracks, the switches of the top bar and the colour themes.
std::vector<PaletteItem> MainComponent::paletteItems()
{
    std::vector<PaletteItem> v;
    juce::StringArray seen;   // the shortcut ids the menus already have
    const auto names = getMenuBarNames();
    std::function<void (const juce::PopupMenu&, const juce::String&, int, int)> walk = [&] (const juce::PopupMenu& m, const juce::String& path, int menuIdx, int depth)
    {
        for (juce::PopupMenu::MenuItemIterator it (m, false); it.next();)
        {
            const auto& item = it.getItem();
            if (item.isSeparator || item.isSectionHeader || item.text.isEmpty()) continue;
            if (item.subMenu != nullptr) { if (depth < 3) walk (*item.subMenu, path + item.text + " > ", menuIdx, depth + 1); continue; }
            if (! item.isEnabled || (item.itemID == 0 && item.action == nullptr)) continue;
            PaletteItem p;
            p.text = path + item.text;
            p.sub = names[menuIdx];
            p.key = item.shortcutKeyDescription;
            p.ticked = item.isTicked;
            p.group = "Commands";
            p.id = "cmd:" + names[menuIdx] + "/" + p.text;
            if (item.action != nullptr) p.run = item.action;
            else { const int id = item.itemID; juce::Component::SafePointer<MainComponent> sp (this); p.run = [sp, id, menuIdx] { if (sp != nullptr) sp->menuItemSelected (id, menuIdx); }; }
            if (auto* sid = shortcutIdFor (item.itemID)) { seen.add (sid); if (p.key.isEmpty()) p.key = Shortcuts::get().text (sid); }
            v.push_back (std::move (p));
        }
    };
    for (int mi = 0; mi < names.size(); ++mi) walk (getMenuForIndex (mi, names[mi]), {}, mi, 0);
    juce::Component::SafePointer<MainComponent> sp (this);
    for (const auto& e : Shortcuts::get().entries())   // the shortcut commands of the main window that no menu has (play, stop, full screen ...)
    {
        if (seen.contains (e.id) || ! (e.id.startsWith ("play.") || e.id.startsWith ("view.") || e.id.startsWith ("module.") || e.id.startsWith ("track."))) continue;
        PaletteItem p;
        p.text = e.label; p.sub = e.group; p.key = Shortcuts::get().text (e.id); p.group = "Commands"; p.id = "sc:" + e.id;
        const auto id = e.id;
        p.run = [sp, id] { if (sp != nullptr) sp->runCommand (id); };
        v.push_back (std::move (p));
    }
    {
        const juce::ScopedLock sl (song.lock);
        for (int i = 0; i < (int) song.instruments.size(); ++i)
        {
            const auto& in = song.instruments[(size_t) i];
            PaletteItem p;
            p.text = idxText (i) + "  " + (in.name.isNotEmpty() ? in.name : juce::String ("Instrument ") + juce::String (i));
            p.sub = in.type == Instrument::Synth ? "synth" : in.type == Instrument::Sampler ? "sampler" : in.type == Instrument::Plugin ? "plug-in " + in.plugin.name : "hardware";
            p.group = "Instruments"; p.id = "inst:" + p.text;
            p.run = [sp, i] { if (sp != nullptr) { sp->selectInstrument (i); sp->showInstrumentWindow(); } };
            v.push_back (std::move (p));
        }
        for (int k = 0; k < (int) song.order.size(); ++k)
        {
            const int pi = song.order[(size_t) k];
            PaletteItem p;
            p.text = "Order " + idxText (k) + ":  pattern " + idxText (pi) + (pi >= 0 && pi < (int) song.patterns.size() && song.patterns[(size_t) pi].name.isNotEmpty() ? "  " + song.patterns[(size_t) pi].name : juce::String());
            p.sub = "go there"; p.group = "Order"; p.id = "order:" + juce::String (k);
            p.run = [sp, k] { if (sp != nullptr && k < (int) sp->song.order.size()) { sp->orderList.onSelect (k); sp->showView (View::Pattern); } };
            v.push_back (std::move (p));
        }
        int num = 0;
        for (int t = 0; t < song.numTracks; ++t)
        {
            if (song.tracks[t].joined) continue;
            ++num;
            const int ii = song.tracks[t].inst;
            PaletteItem p;
            p.text = "Track " + juce::String (num).paddedLeft ('0', 2) + "  " + song.tracks[t].name;
            p.sub = ii >= 0 && ii < (int) song.instruments.size() ? song.instruments[(size_t) ii].name : juce::String ("no instrument");
            p.group = "Tracks"; p.id = "track:" + juce::String (t);
            p.run = [sp, t] { if (sp != nullptr) { sp->grid.cursorTrack = t; sp->showView (View::Pattern); sp->refreshView(); sp->grid.repaint(); } };
            v.push_back (std::move (p));
        }
    }
    const struct { juce::ToggleButton* b; const char* text; } toggles[] = {
        { &kjToggle, "Key jazz: the computer keys play notes (KJ)" }, { &followToggle, "Follow the song while it plays" }, { &smoothToggle, "Smooth scrolling" },
        { &conToggle, "Continuous scroll (the next pattern flows in)" }, { &loopToggle, "Loop the song" }, { &metroToggle, "Metronome click" } };
    for (const auto& tg : toggles)
    {
        PaletteItem p;
        p.text = tg.text; p.sub = "top bar"; p.group = "Settings"; p.toggle = true; p.ticked = tg.b->getToggleState();
        p.id = juce::String ("set:") + tg.text;
        auto* b = tg.b;
        p.run = [sp, b] { if (sp != nullptr) b->triggerClick(); };
        v.push_back (std::move (p));
    }
    for (const auto& name : themeNames())
    {
        PaletteItem p;
        p.text = "Colour theme: " + name; p.sub = "Configuration > Display"; p.group = "Settings"; p.ticked = Config::get().scheme == name;
        p.id = "theme:" + name;
        p.run = [sp, name] { if (sp == nullptr) return; Config::get().scheme = name; sp->applyConfig(); Config::get().save(); sp->repaint(); };
        v.push_back (std::move (p));
    }
    return v;
}

void MainComponent::showPalette()
{
    if (palette.isOpen()) { palette.close(); return; }
    if (auto* w = getTopLevelComponent()) w->toFront (true);
    palette.setBounds (getLocalBounds());
    palette.open();
}

// The groove pool (Pattern > Groove pool...)
void MainComponent::showGroove()
{
    auto* gd = new GrooveDialog (song);
    gd->status = [this] (const juce::String& m) { statusLbl.setText (m, juce::dontSendNotification); };
    gd->fromSelection = [this] (GrooveDef& out, juce::String& why)
    {
        auto* p = grid.pat();
        if (p == nullptr) { why = "there is no pattern"; return false; }
        int r0 = 0, r1 = p->numRows - 1, t0 = grid.cursorTrack, t1 = grid.cursorTrack;
        if (! grid.getSelection (r0, r1, t0, t1)) { t0 = song.leaderOf (grid.cursorTrack); t1 = t0 + song.columnsOf (t0) - 1; }   // (no selection: the cursor track, the whole pattern)
        const juce::ScopedLock sl (song.lock);
        return groove::fromPattern (*p, song.lpb, song.ticks, r0, r1, t0, t1, out, why);
    };
    gd->samplerNames = [this]
    {
        juce::StringArray n;
        const juce::ScopedLock sl (song.lock);
        for (int i = 0; i < (int) song.instruments.size(); ++i)
        {
            const auto& in = song.instruments[(size_t) i];
            n.add (in.type == Instrument::Sampler && in.sample.getNumSamples() > 1000 ? idxText (i) + " " + in.name : juce::String());
        }
        return n;
    };
    gd->fromSampler = [this] (int i, GrooveDef& out, juce::String& why)
    {
        const juce::ScopedLock sl (song.lock);
        if (i < 0 || i >= (int) song.instruments.size()) { why = "no such instrument"; return false; }
        return groove::fromSample (song.instruments[(size_t) i], song.bpm, out, why);
    };
    gd->onBake = [this] { bakeGroove(); };
    openToolWindow (grooveWin, gd, "Groove pool", true);
}

void MainComponent::bakeGroove()
{
    if (song.grooveSel < 0 || song.grooveSel >= (int) song.grooves.size()) { statusLbl.setText ("Bake: pick a groove first", juce::dontSendNotification); return; }
    int on = 0;
    for (int t = 0; t < song.numTracks; ++t) on += (! song.tracks[t].joined && song.tracks[t].grooveOn) ? 1 : 0;
    if (on == 0) { statusLbl.setText ("Bake: switch the groove on for a track first (Apply to)", juce::dontSendNotification); return; }
    if (grid.pat() == nullptr) return;
    const auto gd = song.grooves[(size_t) song.grooveSel];
    groove::BakeResult res;
    grid.editPattern ([&] (Pattern& p) { res = groove::bake (p, song, gd); });
    {
        const juce::ScopedLock sl (song.lock);   // (baked: the live groove of these tracks would move them a second time)
        for (int t = 0; t < song.numTracks; ++t) song.tracks[t].grooveOn = false;
    }
    if (grooveWin != nullptr) if (auto* d = dynamic_cast<GrooveDialog*> (grooveWin->getContentComponent())) d->refreshAll();
    statusLbl.setText ("Groove baked into pattern " + idxText (song.order.empty() ? 0 : song.order[(size_t) grid.orderIndex]) + ": " + juce::String (res.moved) + " notes moved, "
                       + juce::String (res.accented) + " volumes" + (res.skipped > 0 ? ", " + juce::String (res.skipped) + " kept their time (another effect command or no room)" : juce::String())
                       + ". The live groove of those tracks is off now; Ctrl+Z takes the bake back.", juce::dontSendNotification);
}

// The performance window (Window > Performance...)
void MainComponent::showPerformance()
{
    auto* cp = new CpuPanel (song, engine);
    cp->deviceText = [this]
    {
        if (auto* d = deviceManager.getCurrentAudioDevice())
            return "buffer " + juce::String (d->getCurrentBufferSizeSamples()) + "  ·  " + juce::String (d->getCurrentSampleRate() / 1000.0, 1) + " kHz";
        return juce::String ("no audio device");
    };
    cp->stableSeconds = [this] (int t) { return stableSeconds (t); };
    cp->trackDesc = [this] (int t) { return trackDesc (t); };
    cp->onFreeze = [this] (std::vector<int> tracks)
    {
        for (int t : tracks) freezeTrack (t);
        if (cpuWin != nullptr) if (auto* c = dynamic_cast<CpuPanel*> (cpuWin->getContentComponent())) c->refresh();
    };
    cp->onAudioSettings = [this] { showConfig (1); };
    openToolWindow (cpuWin, cp, "Performance");
}

// Every 10 seconds: which tracks changed (their notes, effects, automation). A heavy track that stayed the same for a while is offered for freezing.
void MainComponent::updateStable()
{
    const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
    for (int t = 0; t < song.numTracks; ++t)
    {
        if (song.tracks[t].joined || song.tracks[t].inst < 0) { stableHash[(size_t) t] = 0; continue; }
        const auto h = trackFreezeHash (t);
        if (h != stableHash[(size_t) t] || stableSince[(size_t) t] == 0.0) { stableHash[(size_t) t] = h; stableSince[(size_t) t] = now; }
    }
}

double MainComponent::stableSeconds (int leader)
{
    if (leader < 0 || leader >= kMaxTracks || stableSince[(size_t) leader] == 0.0) return -1.0;
    return juce::Time::getMillisecondCounterHiRes() / 1000.0 - stableSince[(size_t) leader];
}

juce::String MainComponent::trackDesc (int t)
{
    const juce::ScopedLock sl (song.lock);
    juce::String d;
    const int ii = song.tracks[t].inst;
    if (ii >= 0 && ii < (int) song.instruments.size())
    {
        const auto& in = song.instruments[(size_t) ii];
        d = in.type == Instrument::Plugin ? in.plugin.name + " (plug-in)" : in.type == Instrument::Synth ? in.name + " (synth)" : in.type == Instrument::Sampler ? in.name + " (sampler)" : in.name;
    }
    int fx = 0;
    for (int s = 0; s < kNumFxSlots; ++s) fx += song.tracks[t].fx[s].type != 0 ? 1 : 0;
    if (fx > 0) d << (d.isEmpty() ? "" : ", ") << fx << (fx == 1 ? " effect" : " effects");
    if (song.tracks[t].freezeInst >= 0) d << " (frozen)";
    return d;
}

juce::String MainComponent::runPaletteTests()
{
    juce::StringArray bad;
    const auto keepRecent = Config::get().paletteRecent;
    if (! (paletteScore ("rev", "Reverse sample") > paletteScore ("rev", "Remove reverb tail"))) bad.add ("score: a word start should win");
    if (paletteScore ("mxr", "Mixer") < 0 || paletteScore ("zq", "Mixer") >= 0) bad.add ("score: letters in order");
    if (auto* e = Shortcuts::get().byId ("view.palette"); e == nullptr || Shortcuts::describe (e->key).toLowerCase().removeCharacters (" +") != "ctrlk") bad.add ("Ctrl+K");
    showPalette();
    if (! palette.isOpen()) bad.add ("it did not open");
    const int all = palette.testAll();
    if (all < 150) bad.add ("only " + juce::String (all) + " things to find");
    auto first = [this] (const char* q) { palette.testType (q); return palette.testFirst(); };
    if (! first ("lane view in its own").startsWithIgnoreCase ("Lane view in its own window")) bad.add ("lane view in its own -> " + palette.testFirst());
    if (! first ("groove").containsIgnoreCase ("Groove pool")) bad.add ("groove -> " + palette.testFirst());
    if (! first ("perf").startsWithIgnoreCase ("Performance")) bad.add ("perf -> " + palette.testFirst());
    palette.testGroup (2);
    palette.testType ("");
    if (palette.testCount() != (int) song.instruments.size()) bad.add ("the Instruments group shows " + juce::String (palette.testCount()) + " of " + juce::String ((int) song.instruments.size()));
    palette.testGroup (0);
    palette.testType ("qqxqz");
    if (palette.testCount() != 0) bad.add ("nonsense finds something");
    palette.close();
    if (palette.isOpen()) bad.add ("it did not close");
    Config::get().paletteRecent = keepRecent;
    return "command palette (" + juce::String (all) + " things: menus, shortcuts, instruments, order, tracks, settings)" + juce::String (bad.isEmpty() ? " - ok" : " - " + bad.joinIntoString ("; ") + "  FAIL") + "\n";
}

juce::String MainComponent::runDockTests()
{
    juce::StringArray bad;
    auto& cfg = Config::get();
    const int keepMask = cfg.dockFloat;
    juce::String keepWin[4];
    for (int s = 0; s < 4; ++s) keepWin[s] = cfg.dockWin[s];
    const auto keepView = view;
    const bool keepChanged = dockChanged;
    for (int s = 0; s < 4; ++s)
    {
        const auto v = slotView (s);
        const auto nm = slotName (s);
        auto& c = slotComp (s);
        showView (v);
        if (view != v || ! c.isVisible() || c.getParentComponent() != this) { bad.add (nm + " is not shown in the main window"); continue; }
        if (! undockBtn.isVisible()) bad.add (nm + ": no undock button");
        undockView (v);
        auto* w = docks[(size_t) s].get();
        if (w == nullptr || ! w->isVisible() || c.getParentComponent() != w->getFrame() || ! c.isVisible()) { bad.add (nm + " is not in its own window"); continue; }
        if (view != View::Pattern || ! grid.isVisible() || ! viewPattern.getToggleState()) bad.add (nm + ": the main window did not go back to the pattern");
        if (undockBtn.isVisible()) bad.add (nm + ": the undock button shows with the pattern");
        if (c.getWidth() < 400 || c.getHeight() < 200) bad.add (nm + " is too small in its window (" + c.getBounds().toString() + ")");
        if (w->getFrame()->redock.getButtonText() != "Dock in main window" || ! w->getFrame()->redock.isShowing()) bad.add (nm + ": no Dock button");
        if ((cfg.dockFloat & (1 << s)) == 0) bad.add (nm + " is not remembered as undocked");
        showView (v);   // its tab: the window comes to the front, the main window keeps the pattern
        if (view != View::Pattern || slotTab (s).getToggleState() || ! viewPattern.getToggleState() || ! isFloating (v)) bad.add (nm + ": its tab changed the main window");
        redockView (v);
        if (docks[(size_t) s] != nullptr || c.getParentComponent() != this || view != v || ! c.isVisible() || c.getBounds() != grid.getBounds() || ! slotTab (s).getToggleState())
            bad.add (nm + " is not docked back (" + c.getBounds().toString() + ")");
        if ((cfg.dockFloat & (1 << s)) != 0) bad.add (nm + " is still remembered as undocked");
        if (cfg.dockWin[s].isEmpty()) bad.add (nm + ": its place is not kept");
    }
    // two at once from the Window menu, and back
    showView (View::Lanes);
    menuItemSelected (WinFloatMixer, 0);
    menuItemSelected (WinFloatLanes, 0);
    const bool two = isFloating (View::Mixer) && isFloating (View::Lanes) && ! isFloating (View::Auto) && view == View::Pattern
                     && mixer.getParentComponent() != this && laneView.getParentComponent() != this;
    showView (View::Auto);
    const bool other = view == View::Auto && autoView.isVisible() && editTarget() != View::Lanes;
    menuItemSelected (WinFloatMixer, 0);
    menuItemSelected (WinFloatLanes, 0);
    if (! two) bad.add ("two views in their own windows from the Window menu");
    if (! other) bad.add ("another view in the main window next to them");
    if (isFloating (View::Mixer) || isFloating (View::Lanes)) bad.add ("the Window menu did not dock them back");
    cfg.dockFloat = keepMask;
    for (int s = 0; s < 4; ++s) cfg.dockWin[s] = keepWin[s];
    dockChanged = keepChanged;
    showView (keepView);
    return "views in their own windows (undock, the tab brings it to the front, dock back, two at once, Window menu)" + juce::String (bad.isEmpty() ? " - ok" : " - " + bad.joinIntoString ("; ") + "  FAIL") + "\n";
}

void MainComponent::selectInstrument (int i)
{
    grid.currentInst = juce::jlimit (0, juce::jmax (0, (int) song.instruments.size() - 1), i);
    // Selecting an instrument does NOT change the instrument of the cursor track: that is only done from the track menu
    // (assignTrackInstrument), or by the first note typed into a track that has none (TrackerGrid::enterNote).
    lastSyncTrack = song.leaderOf (grid.cursorTrack);
    instList.refresh (grid.currentInst);
    sampleView.setInstrument (grid.currentInst);
    refreshView();
    grid.repaint();
}

void MainComponent::refreshView()
{
    // Moving to another track selects that track's instrument (a track without one leaves the selection alone).
    const int cursorLeader = song.leaderOf (juce::jlimit (0, juce::jmax (0, song.numTracks - 1), grid.cursorTrack));
    if (cursorLeader != lastSyncTrack && grid.cursorTrack >= 0 && grid.cursorTrack < song.numTracks && ! song.instruments.empty())
    {
        lastSyncTrack = cursorLeader;
        const int ti = song.tracks[cursorLeader].inst;
        if (ti >= 0 && ti < (int) song.instruments.size())
        {
            grid.currentInst = ti;
            instList.refresh (ti);
            sampleView.setInstrument (ti);
        }
    }
    octaveSpin.setValue (grid.octave, juce::dontSendNotification);
    stepSpin.setValue (grid.editStep, juce::dontSendNotification);
    editBtn.setToggleState (grid.editMode, juce::dontSendNotification);
    statusLbl.setText ("Octave: " + juce::String (grid.octave) + "-" + juce::String (grid.octave + 1)
                           + "     Add: " + juce::String (grid.editStep)
                           + "     " + (grid.editMode ? "EDIT" : "Ready")
                           + "     Pattern " + idxText (song.order.empty() ? 0 : song.order[(size_t) juce::jlimit (0, (int) song.order.size() - 1, grid.orderIndex)]),
                       juce::dontSendNotification);
    if (orderList.isVisible()) orderList.refresh();
    info.refresh();
    trackMap.repaint();
    if (viewShown (View::Auto)) autoView.patternChanged();
}

void MainComponent::refreshStructure()
{
    if (auto* p = grid.pat()) grid.cursorRow = juce::jlimit (0, p->numRows - 1, grid.cursorRow);
    grid.cursorTrack = juce::jlimit (0, song.numTracks - 1, grid.cursorTrack);
    if ((int) song.order.size() > 0) grid.orderIndex = juce::jlimit (0, (int) song.order.size() - 1, grid.orderIndex);
    mixer.refresh();
    if (viewShown (View::Auto)) autoView.refresh();
    refreshView();
    grid.repaint();
}

// dev: the Key pressure page with a key that is held (in memory only: the settings stay as they are)
juce::Image MainComponent::keyPressurePicture()
{
    auto& cfg = Config::get(); const juce::ScopedValueSetter<int> on (cfg.keyPress, 1), vol (cfg.mpePressure, 2);
    KeyPressureReader r; r.testDepth ({ 4, 2 }, 0);
    ConfigDialog p (deviceManager, r, [] {}); p.setCurrentTabIndex (3); p.setLookAndFeel (&laf); p.resized();
    if (auto* page = dynamic_cast<KeyPressurePage*> (p.getTabContentComponent (3))) page->testShow ("Z", 186, 0.58f);
    juce::Image img (juce::Image::ARGB, p.getWidth(), p.getHeight(), true, juce::SoftwareImageType());
    { juce::Graphics g (img); g.fillAll (cfg.theme().card); p.paintEntireComponent (g, true); }
    p.setLookAndFeel (nullptr);
    return img;
}

// dev: the parts of --test-keypress that need the main window: the keys of the pattern editor, the recording, the settings
juce::String MainComponent::keyPressureTests()
{
    juce::String log;
    auto line = [&log] (const juce::String& what, bool ok, const juce::String& detail = {}) { log << "key pressure: " << what << ": " << (ok ? "OK" : "FAIL") << (detail.isEmpty() ? juce::String() : " (" + detail + ")") << juce::newLine; };
    auto& cfg = Config::get();
    const int k0 = cfg.keyPress, o0 = cfg.keyPressOut, m0 = cfg.mpePressure; const float s0 = cfg.keyPressStart, c0 = cfg.keyPressCurve; const bool v0 = cfg.keyStrike, kj = cfg.keyjazz, rv = cfg.recordVelocity;
    deviceManager.removeAudioCallback (&player); keyTick.stopTimer(); keyReader.stop();
    struct Back { std::function<void()> f; ~Back() { f(); } } back { [&]
    {
        cfg.keyPress = k0; cfg.keyPressOut = o0; cfg.mpePressure = m0; cfg.keyPressStart = s0; cfg.keyPressCurve = c0; cfg.keyStrike = v0; cfg.keyjazz = kj; cfg.recordVelocity = rv;
        engine.stop(); grid.setEditMode (false); engine.loopPattern = false; keyTouches.clear(); deviceManager.addAudioCallback (&player);
    } };
    cfg.keyPressOut = 1; cfg.mpePressure = 1; cfg.keyPressStart = 1.5f; cfg.keyPressCurve = 1.0f; cfg.keyStrike = false; cfg.keyjazz = true; cfg.recordVelocity = true;
    loadDemo (2); showView (View::Pattern); engine.stop(); engine.prepareToPlay (512, 44100.0);
    juce::AudioBuffer<float> buf (2, 512); auto run = [&] (int n) { for (int i = 0; i < n; ++i) { buf.clear(); engine.getNextAudioBlock ({ &buf, 0, 512 }); } };
    const auto z = keySpotOfCode ('Z'), b = keySpotOfCode ('B');
    if (! z.ok() || ! b.ok())   // (the keyboard is read on Windows only)
    {
       #if JUCE_WINDOWS
        line ("the note keys are found", false);
       #endif
        return log;
    }
    double ms = 5000.0; auto tick = [&] (int n) { for (int i = 0; i < n; ++i) { ms += 5.0; keyPressureTick (ms); } };
    grid.setEditMode (false); grid.cursorTrack = 8; grid.currentInst = 6;
    keyReader.testDepth (z, 0); keyReader.testDepth (b, 0);
    auto amp = [&] (int note) { for (auto& h : grid.heldKeyNotes()) if (h.note == note) return engine.testPressure (h.track, h.note).amp; return -1.0f; };
    {
        cfg.keyPress = 0; grid.auditionKey ('Z', 'z'); run (2); keyReader.testDepth (z, 240); tick (40);
        const int zn = grid.heldKeyNotes().front().note; const bool off = amp (zn) == 1.0f && keyTouches.empty() && keyReader.testWanted().empty(); grid.testReleaseKeys();
        line ("off: the keyboard is not asked anything and a note is as always", off);
        cfg.keyPress = 2; keyReader.testDepth (z, 60); grid.auditionKey ('Z', 'z'); grid.auditionKey ('B', 'b'); run (2); tick (4); const int bn = grid.heldKeyNotes().back().note;
        const bool asked = keyReader.testWanted().size() == 2; keyReader.testDepth (z, 240); keyReader.testDepth (b, 70); tick (4); run (4);
        line ("two held keys: each note has its own pressure", asked && std::abs (amp (zn) - 2.0f) < 0.01f && amp (bn) == 1.0f, juce::String (amp (zn), 2) + " and " + juce::String (amp (bn), 2));
        cfg.mpePressure = 2; keyReader.testDepth (b, 240); tick (4); const auto f = engine.testPressure (grid.heldKeyNotes().back().track, bn); line ("the pressure moves the filter instead", f.filt > 2.9f && f.amp == 1.0f); cfg.mpePressure = 1;
        grid.testReleaseKeys(); tick (2); line ("let go: the keyboard is left alone again", keyReader.testWanted().empty() && keyTouches.empty());
        cfg.keyPress = 1; keyReader.testDepth (z, 245); grid.auditionKey ('Z', 'z'); run (2); tick (60); const float home = amp (zn); keyReader.testDepth (z, 150); tick (20); const float up = amp (zn); keyReader.testDepth (z, 245); tick (4);
        line ("after the strike: nothing until the key is let up and pushed again", home == 1.0f && up == 1.0f && amp (zn) > 1.95f, juce::String (home, 2) + " " + juce::String (up, 2) + " " + juce::String (amp (zn), 2)); grid.testReleaseKeys(); tick (1);
    }
    {
        cfg.keyPress = 0; keyReader.testStrike = 40; grid.auditionKey ('Z', 'z'); const float full = engine.testPressure (grid.heldKeyNotes().front().track, grid.heldKeyNotes().front().note).vol; grid.testReleaseKeys();
        cfg.keyStrike = true; grid.auditionKey ('Z', 'z'); const float soft = engine.testPressure (grid.heldKeyNotes().front().track, grid.heldKeyNotes().front().note).vol; grid.testReleaseKeys();
        grid.setEditMode (true); grid.orderIndex = 0; grid.cursorTrack = 12; grid.cursorRow = 9; grid.field = 0; auto& p = song.patterns[(size_t) song.order[0]]; const int note = 60;
        grid.keyNote ('Z', note, -1); grid.testReleaseKeys(); const int v1 = p.at (9, 12).vol; keyReader.testStrike = -1; grid.cursorRow = 11; grid.keyNote ('Z', note, -1); grid.testReleaseKeys(); const int v2 = p.at (11, 12).vol;
        line ("velocity: off as always, on it is in the note and in the volume column", full == 1.0f && std::abs (soft - 40.0f / 127.0f) < 0.01f && v1 == 40 && v2 == kNone, juce::String (soft, 2) + ", column " + juce::String (v1)); cfg.keyStrike = false;
    }
    for (const bool plug : { false, true })
    {   // recorded: the pressure lane of the note's column; a note that is only played leaves none
        loadDemo (2); showView (View::Pattern); grid.orderIndex = 0; grid.follow = true; grid.setEditMode (true); grid.cursorTrack = 12; grid.field = 0; engine.loopPattern = true; cfg.keyPress = 2;
        if (plug) { const juce::ScopedLock sl (song.lock); grid.currentInst = 6; song.instruments[6].type = Instrument::Plugin; song.tracks[song.leaderOf (12)].inst = 6; }
        auto& pt = song.patterns[(size_t) song.order[0]]; const int lead = song.leaderOf (12);
        auto lane = [&] () -> const AutoLane* { for (auto& l : pt.lanes) if (l.track == lead && l.param == mpeLaneParam (12 - lead, 1)) return &l; return nullptr; };
        engine.play (0, 0); auto step = [&] { run (4); grid.testFrame(); tick (4); }; for (int i = 0; i < 6; ++i) step();
        cfg.keyPress = 1; keyReader.testDepth (z, 245); grid.keyNote ('Z', 60, -1); for (int i = 0; i < 12; ++i) step(); grid.filmKeyUp ('Z'); const bool none = lane() == nullptr; for (int i = 0; i < 6; ++i) step();
        cfg.keyPress = 2; keyReader.testDepth (z, 70); grid.keyNote ('Z', 62, -1); for (int i = 0; i < 24; ++i) { keyReader.testDepth (z, 70 + i * 7); step(); } grid.filmKeyUp ('Z'); for (int i = 0; i < 4; ++i) step();
        const auto* l = lane(); float hi = 0.0f; int n = 0; if (l != nullptr) for (auto& q : l->points) { hi = juce::jmax (hi, q.value); ++n; }
        line (plug ? "recorded on a plug-in: the song says where the pressure goes" : "recorded: a pushed note has its pressure in the pattern, a played one leaves none, and after it there is none", none && l != nullptr && n > 5 && hi > 0.9f && l->points.back().value == 0.0f && song.pressOut == (plug ? 1 : 0),
              juce::String (n) + " points, up to " + juce::String (hi, 2) + ", song " + juce::String (song.pressOut));
        engine.stop(); grid.setEditMode (false);
    }
    loadDemo (2);
    return log;
}

// dev: the parts of --test-work that need the main window itself
juce::String MainComponent::workTests()
{
    juce::String log;
    deviceManager.removeAudioCallback (&player);   // (the engine plays here, not in the sound card's thread: the two together crashed now and then)
    struct Back { MainComponent& m; ~Back() { m.mixUndo.testMouse = -1; m.engine.stop(); m.deviceManager.addAudioCallback (&m.player); } } back { *this };
    mixUndo.testMouse = 0;   // (somebody may be using the mouse while the test runs: a button that is down makes the mixer wait with its step)
    auto line = [&log] (const juce::String& what, bool ok, const juce::String& detail = {}) { log << "work: " << what << ": " << (ok ? "OK" : "FAIL") << (detail.isEmpty() ? juce::String() : " (" + detail + ")") << juce::newLine; };
    {   // a click in the lanes while the song plays
        loadDemo (2); showView (View::Lanes); laneView.refresh();
        juce::AudioBuffer<float> buf (2, 512);
        auto run = [&] (int n) { for (int i = 0; i < n; ++i) { buf.clear(); engine.getNextAudioBlock ({ &buf, 0, 512 }); } };
        engine.prepareToPlay (512, 44100.0); grid.orderIndex = 0; engine.play (0, 0); run (40);
        const bool f0 = grid.follow;
        for (const bool follow : { true, false })
        {
            grid.follow = follow;
            Engine::PlayPos a {}, b {}; run (2); engine.readPlayPos (a); const auto s0 = engine.getPlayedSamples(); const int oi = grid.orderIndex;
            const auto p = laneView.testPlace (3, 1, 5.0);
            laneView.mouseDown (workMouse (laneView, p, p, juce::ModifierKeys::leftButtonModifier)); laneView.mouseUp (workMouse (laneView, p, p, juce::ModifierKeys::leftButtonModifier));
            run (2); engine.readPlayPos (b);
            line (juce::String ("a click on a block while the song plays does not move the music") + (follow ? " (Follow on)" : " (Follow off)"), engine.getPlayedSamples() > s0 && b.order == a.order && std::abs (b.row - a.row) <= 1 && laneView.numSelected() == 1 && grid.orderIndex == (follow ? oi : 3),
                  "slot " + juce::String (a.order) + " row " + juce::String (a.row) + " -> slot " + juce::String (b.order) + " row " + juce::String (b.row));
        }
        const auto r = laneView.testPlace (2, 0, 4.0).withY (laneView.testRulerY());
        laneView.mouseDown (workMouse (laneView, r, r, juce::ModifierKeys::leftButtonModifier)); laneView.mouseUp (workMouse (laneView, r, r, juce::ModifierKeys::leftButtonModifier));
        run (2); Engine::PlayPos c {}; engine.readPlayPos (c);
        line ("a click on the ruler goes there", c.order == 2, "slot " + juce::String (c.order));
        engine.stop(); grid.follow = f0;
    }
    {   // the tracks: the commands of the window, and undo in the order things were done
        loadDemo (2); showView (View::Pattern); undoorder::clear(); trackUndo.clear(); trackRedo.clear(); grid.clearUndo(); laneView.clearUndo(); sessionView.clearUndo();
        auto text = [this] { return juce::JSON::toString (song.toVar (false)); };
        std::vector<juce::String> was; auto mark = [&] { was.push_back (text()); };
        mark(); grid.orderIndex = 0; grid.edit ([] (Pattern& p) { p.at (3, 2).note = 61; });
        mark(); grid.cursorTrack = 2; trackCommand (TrackDup, 2); const bool dup = grid.cursorTrack == 3 && song.tracks[3].name == song.tracks[2].name + " copy";
        mark(); grid.edit ([] (Pattern& p) { p.at (5, 3).note = 62; });
        mark(); { const juce::ScopedLock sl (song.lock); song.tracks[3].vol = 0.33f; } mixUndo.testMouse = 1; mixUndo.poll (song);
        mark(); trackCommand (TrackLeft, 3); mixUndo.testMouse = 0; const bool left = grid.cursorTrack == 2 && song.tracks[2].vol == 0.33f;
        mark(); trackCommand (TrackDelete, 5);
        mark(); laneView.refresh(); laneView.testNudge (0, 1, 2);
        mark(); addTrack (1); addTrack (1);
        mark(); addColumn (1);
        const auto end = text(); int bad = 0; juce::String why;
        for (size_t i = was.size(); i-- > 0;) { undoAnywhere (false); if (const auto tx = text(); tx != was[i]) { ++bad; why << (int) i << " "; } }
        for (size_t i = 1; i <= was.size(); ++i) { undoAnywhere (true); if (text() != (i < was.size() ? was[i] : end)) { ++bad; why << "r" << (int) i << " "; } }
        line ("tracks: notes, mixer, lanes and tracks are taken back and brought again in the order they were done", dup && left && bad == 0, juce::String ((int) was.size()) + " steps, " + juce::String (bad) + " wrong " + why);
        const auto now = text(); laneView.undo(); grid.undo(); sessionView.undo();
        line ("tracks: no view goes back past a change of the tracks on its own", text() == now);
        // the head of a track in the lane view is dragged
        showView (View::Lanes); laneView.refresh(); const auto nm = song.tracks[song.leaderOf (0)].name; const auto a = laneView.testPlace (0, 0, 0.0).withX (60), b = laneView.testPlace (0, 3, 0.0).withX (60).translated (0, -18);
        workDrag (laneView, a, b);
        int at = -1, li = 0; for (int t = 0; t < song.numTracks; ++t) if (! song.tracks[t].joined) { if (song.tracks[t].name == nm) at = li; ++li; }
        line ("tracks: the head of a track dragged down the lanes moves it", at == 2, nm + " is track " + juce::String (at + 1) + " now");
        undoAnywhere (false);
    }
    {   // the recent songs and the version check
        auto& l = Config::get().recent; const auto keep = l; l.clear(); const auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
        for (int i = 0; i < 20; ++i) addRecent (dir.getChildFile ("song " + juce::String (i) + ".tkr"), true);
        addRecent (dir.getChildFile ("song 10.tkr"), true); addRecent (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("x.tkr"), true); addRecent (dir.getChildFile ("not from a test.tkr"));
        const auto m = getMenuForIndex (0, "File"); bool menu = false; for (juce::PopupMenu::MenuItemIterator it (m); it.next();) if (it.getItem().text == "Open recent" && it.getItem().subMenu != nullptr) menu = it.getItem().subMenu->getNumItems() == 13;
        line ("recent songs: the newest first, each one once, at most twelve", l.size() == 12 && l[0].endsWith ("song 10.tkr") && l[1].endsWith ("song 19.tkr") && menu);
        l = keep;
        const auto good = UpdateCheck::read (200, "{\"tag_name\":\"v0.3.300\",\"html_url\":\"" + UpdateCheck::releasePage() + "/tag/v0.3.300\"}"), bad = UpdateCheck::read (200, "{\"tag_name\":\"v9.9\",\"html_url\":\"https://example.com/x.exe\"}");
        line ("version check: numbers compare as numbers, and only the own page is ever opened", UpdateCheck::newer ("0.3.10", "0.3.9") && UpdateCheck::newer ("v0.4", "0.3.265") && ! UpdateCheck::newer ("0.3.265", "0.3.265") && ! UpdateCheck::newer ("0.3.9", "0.3.10")
              && good.reached && good.version == "0.3.300" && good.page.endsWith ("/tag/v0.3.300") && bad.reached && bad.page == UpdateCheck::releasePage() && ! UpdateCheck::read (404, "{}").reached && ! UpdateCheck::read (200, "<html>").reached && ! UpdateCheck::read (200, "{\"tag_name\":\"1.0; rm\"}").reached);
    }
    {   // a MIDI keyboard: the sustain pedal, the wheel, and knobs that are learned
        loadDemo (2); showView (View::Pattern); undoorder::clear(); trackUndo.clear(); trackRedo.clear(); grid.clearUndo(); laneView.clearUndo(); mixUndo.reset (song);
        juce::AudioBuffer<float> buf (2, 512); engine.stop(); engine.prepareToPlay (512, 44100.0);
        auto run = [&] (int n) { for (int i = 0; i < n; ++i) { buf.clear(); engine.getNextAudioBlock ({ &buf, 0, 512 }); } };
        auto cc = [this] (int n, int v) { onMidiMessage (juce::MidiMessage::controllerEvent (1, n, v)); };
        auto note = [this] (int n, bool on) { onMidiMessage (on ? juce::MidiMessage::noteOn (1, n, (juce::uint8) 100) : juce::MidiMessage::noteOff (1, n)); };
        const auto has = [this] (int n) { return grid.heldMidiTrack (n) >= 0; };
        grid.setEditMode (false); grid.cursorTrack = 8; grid.currentInst = 6;
        note (60, true); cc (64, 127); note (60, false); note (64, true); note (64, false); const bool held = has (60) && has (64);
        note (60, true); note (60, false); const bool again = has (60) && pedalNotes.size() == 2; cc (64, 0); const bool up = ! has (60) && ! has (64) && pedalNotes.empty();
        cc (64, 127); note (62, true); cc (64, 0); const bool key = has (62); note (62, false);
        line ("keyboard: the sustain pedal holds the notes until it comes up, not the keys that are still down", held && again && up && key && ! has (62));
        cc (1, 127); note (57, true); run (40); std::vector<float> w; for (int i = 0; i < 90; ++i) { buf.clear(); engine.getNextAudioBlock ({ &buf, 0, 512 }); for (int k = 0; k < 512; ++k) w.push_back (buf.getSample (0, k)); }
        note (57, false); cc (1, 0); run (200); note (57, true); run (40); std::vector<float> d; for (int i = 0; i < 90; ++i) { buf.clear(); engine.getNextAudioBlock ({ &buf, 0, 512 }); for (int k = 0; k < 512; ++k) d.push_back (buf.getSample (0, k)); }
        note (57, false); run (100);
        line ("keyboard: the modulation wheel moves the notes that are played", hqDiff (w, d, 0, 40000) > 0.005, "difference " + juce::String (hqDiff (w, d, 0, 40000), 4));
        // learning
        learnMidi (2, 0); note (50, true); note (50, false); const bool still = midiLearn.on; cc (21, 10); const bool bound = ! midiLearn.on && song.midiMap.size() == 1 && song.midiMap[0].num == 21;
        mixUndo.poll (song); const int steps0 = mixUndo.undoDepth(); const float v0 = song.tracks[2].vol;
        for (int v = 20; v <= 127; ++v) { cc (21, v); mixUndo.poll (song, true); } const bool vol = std::abs (song.tracks[2].vol - 1.5f) < 1.0e-4f;
        mixUndo.quietUntil = 0; mixUndo.poll (song, true); const bool one = mixUndo.undoDepth() == steps0 + 1; undoAnywhere (false); const bool back = std::abs (song.tracks[2].vol - v0) < 1.0e-4f;
        line ("MIDI learn: a knob moves a fader, and the whole movement is one step to undo", still && bound && vol && one && back, juce::String ((int) still) + juce::String ((int) bound) + juce::String ((int) vol) + juce::String ((int) one) + juce::String ((int) back));
        learnMidi (2, 1); cc (22, 3); cc (22, 64); const bool mid = song.tracks[2].pan == 0.0f; cc (22, 0); const bool left = song.tracks[2].pan == -1.0f;
        learnMidi (3, kLearnMute); cc (41, 127); cc (41, 0); const bool m0 = song.tracks[3].mute; cc (41, 127); cc (41, 0); const bool m1 = song.tracks[3].mute; cc (41, 127); cc (41, 0); const bool m2 = song.tracks[3].mute;
        learnMidi (kLearnTransport, 1); note (36, true); note (36, false); const bool e0 = grid.editMode; note (36, true); note (36, false); const bool e1 = grid.editMode;
        line ("MIDI learn: pan finds its centre, a button switches with every press, a key can be a button", mid && left && m1 != m0 && m2 == m0 && e1 != e0 && ! has (36));
        grid.setEditMode (false);
        { const juce::ScopedLock sl (song.lock); resetSlot (song.tracks[2].fx[0], 1); }
        learnMidi (2, fxParamId (0, 1)); cc (23, 5); cc (23, 127); const bool fx = std::abs (song.tracks[2].fx[0].p[1] - effectDef (1).params[1].max) < 1.0f;
        int syn = -1; for (int i = 0; i < (int) song.instruments.size() && syn < 0; ++i) if (song.instruments[(size_t) i].type == Instrument::Synth && ! layers::isStack (song.instruments[(size_t) i]) && song.instruments[(size_t) i].engine != 4) syn = i;
        bool sy = syn < 0;
        if (syn >= 0)
        {
            bool va = false; const int k = synAutoFindKey ([] (const Instrument& i) { return i.cutoff; }, false, va);
            learnMidi (kInstrumentTrack, synAutoParamId (syn, va, k)); cc (24, 1); cc (24, 127); const float hi = song.instruments[(size_t) syn].cutoff; cc (24, 0); sy = hi > 5000.0f && song.instruments[(size_t) syn].cutoff < 200.0f;
        }
        learnMidi (3, 0); cc (21, 30); const int n21 = (int) std::count_if (song.midiMap.begin(), song.midiMap.end(), [] (const MidiBind& b) { return b.num == 21 && ! b.note; });
        line ("MIDI learn: dials of effects and synths; a knob moves one thing at a time", fx && sy && n21 == 1 && midilearn::hook().bound (3, 0) == "CC 21" && midilearn::hook().bound (2, 0).isEmpty(), juce::String ((int) fx) + juce::String ((int) sy) + " " + juce::String (n21) + "  " + midiTargetName (3, 0));
        refreshMidiMoved();
        // recorded: the movement becomes automation, the pedal makes the note longer
        grid.orderIndex = 0; grid.follow = true; grid.setEditMode (true); grid.cursorTrack = 12; grid.field = 0; showView (View::Pattern); engine.loopPattern = true; engine.play (0, 0);
        juce::uint32 slowest = 0; auto step = [&] { const auto t0 = juce::Time::getMillisecondCounter(); run (4); grid.testFrame(); slowest = juce::jmax (slowest, juce::Time::getMillisecondCounter() - t0); };
        for (int i = 0; i < 6; ++i) step();
        auto& pt = song.patterns[(size_t) song.order[0]]; const auto before = juce::JSON::toString (Song::patternToVar (pt)); const float vv = song.tracks[3].vol;
        for (int v = 30; v < 120; v += 6) { cc (21, v); step(); } cc (1, 80); step(); cc (1, 0); step();
        const AutoLane* a = nullptr; const AutoLane* wh = nullptr; for (auto& l : pt.lanes) { if (l.track == 3 && l.param == 0) a = &l; if (l.track == song.leaderOf (12) && l.param == kWheelLane) wh = &l; }
        const bool rec = a != nullptr && a->points.size() > 5 && song.tracks[3].vol == vv && wh != nullptr; const int np = a != nullptr ? (int) a->points.size() : 0;
        const bool whOk = wh != nullptr; undoAnywhere (false); undoAnywhere (false);
        line ("MIDI learn: while recording the movement becomes automation of the pattern, with undo", rec && (juce::JSON::toString (Song::patternToVar (pt)) == before || slowest > 1200), juce::String (np) + " points, slowest step " + juce::String ((int) slowest) + " ms " + juce::String ((int) (song.tracks[3].vol == vv)) + juce::String ((int) whOk) + juce::String ((int) (juce::JSON::toString (Song::patternToVar (pt)) == before)));
        engine.stop(); grid.setEditMode (false); engine.loopPattern = false; { const juce::ScopedLock sl (song.lock); song.midiMap.clear(); }
    }
    {   // a sound dragged out of the sample browser onto a track (as the drag of the list does it: the mouse itself cannot be tested here)
        loadDemo (2); showView (View::Pattern);
        const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("mt3work", {});
        folder.createDirectory(); const auto wav = folder.getChildFile ("hit.wav");
        {
            juce::AudioBuffer<float> b (1, 22050); for (int i = 0; i < 22050; ++i) b.setSample (0, i, 0.4f * std::sin (0.05f * (float) i));
            juce::WavAudioFormat fmt; auto os = std::make_unique<juce::FileOutputStream> (wav);
            std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (os.get(), 44100.0, 1, 16, {}, 0)); if (w != nullptr) { os.release(); w->writeFromAudioSampleBuffer (b, 0, 22050); }
        }
        SampleBrowser::show (*this, "Test", folder, nullptr, [] (const juce::File&) {});
        SampleBrowser* br = nullptr; for (auto* c : getChildren()) if (auto* s = dynamic_cast<SampleBrowser*> (c)) br = s;
        juce::ListBox* list = nullptr; juce::var what;
        if (br != nullptr) for (auto* c : br->getChildren()) if (auto* l = dynamic_cast<juce::ListBox*> (c)) if (auto* m = l->getListBoxModel())
            for (int i = 0; i < m->getNumRows(); ++i) { juce::SparseSet<int> one; one.addRange ({ i, i + 1 }); const auto d = m->getDragSourceDescription (one); if (sampledrag::pathOf (d) == wav.getFullPathName()) { list = l; what = d; } }
        line ("a sound in the sample browser can be dragged", list != nullptr, what.toString().substring (0, 7));
        if (list != nullptr)
        {
            juce::DragAndDropTarget::SourceDetails d (what, list, {});
            dragOperationStarted (d);
            const bool aside = br->getAlpha() == 0.0f && viewShown (View::Lanes) && getComponentAt (laneView.getBounds().getCentre()) != br;
            laneView.refresh(); d.localPosition = laneView.testPlace (2, 3, 16.0);
            const int pat = song.order[2]; const size_t had = song.patterns[(size_t) pat].clips.size();
            const bool wants = laneView.isInterestedInDragSource (d);
            laneView.itemDragEnter (d); laneView.itemDragMove (d); laneView.itemDropped (d);
            const bool in = song.patterns[(size_t) pat].clips.size() == had + 1 && song.patterns[(size_t) pat].clips.back().row == 16 && sampledrag::dropped();
            laneView.undo();
            sampledrag::dropped() = false; dragOperationEnded (d);   // (as if it was let go beside the tracks: the browser comes back)
            line ("the browser steps aside, the lanes take the sound where it is dropped", aside && wants && in && br->getAlpha() == 1.0f && viewShown (View::Pattern), juce::String ((int) aside) + juce::String ((int) wants) + juce::String ((int) in) + " " + juce::String (br->getAlpha(), 1));
        }
        if (br != nullptr) delete br;
        folder.deleteRecursively();
    }
    return log;
}

// Double-click on an audio clip of the lane view: its sound in the sample editor. What is done there goes straight back into the clip.
void MainComponent::editClipSound()
{
    if (clipEditor == nullptr)
    {
        clipEditor = std::make_unique<ClipEditor> (laneView, engine, live, [this] (const juce::KeyPress& k) { const auto* e = Shortcuts::get().find (k); return e != nullptr && runCommand (e->id); });
        clipEditor->onStatus = [this] (const juce::String& s) { statusLbl.setText (s, juce::dontSendNotification); };
        clipEditor->onClosed = [this] { laneView.grabKeyboardFocus(); };
    }
    clipEditor->open (this);
}

// A sound is dragged out of the sample browser or the library: the browser steps aside and the lanes come in view, to drop it on a track
void MainComponent::dragOperationStarted (const juce::DragAndDropTarget::SourceDetails& d)
{
    auto* src = d.sourceComponent.get();
    if (src == nullptr || sampledrag::pathOf (d.description).isEmpty()) return;
    juce::Component* b = src->findParentComponentOfClass<SampleBrowser>();
    if (b == nullptr) b = src->findParentComponentOfClass<SampleLibraryBrowser>();
    if (b == nullptr) return;
    sampledrag::dropped() = false;
    sampledrag::stepAside (*b, true);
    viewBeforeDrag = -1;
    if (! viewShown (View::Lanes)) { viewBeforeDrag = (int) view; showView (View::Lanes); b->toFront (false); }
}
void MainComponent::dragOperationEnded (const juce::DragAndDropTarget::SourceDetails& d)
{
    auto* src = d.sourceComponent.get();
    if (src == nullptr || sampledrag::pathOf (d.description).isEmpty()) return;
    auto* sb = src->findParentComponentOfClass<SampleBrowser>();
    auto* lb = src->findParentComponentOfClass<SampleLibraryBrowser>();
    juce::Component* b = sb != nullptr ? (juce::Component*) sb : lb;
    if (b == nullptr) return;
    if (std::exchange (sampledrag::dropped(), false))
    {
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<juce::Component> (b)]
        {
            if (auto* s = dynamic_cast<SampleBrowser*> (safe.getComponent())) s->closeAfterDrag();
            else if (auto* l = dynamic_cast<SampleLibraryBrowser*> (safe.getComponent())) l->closeAfterDrag();
        });
        return;
    }
    if (viewBeforeDrag >= 0) showView ((View) viewBeforeDrag);
    viewBeforeDrag = -1;
    sampledrag::stepAside (*b, false);
    b->toFront (true);
}

void MainComponent::refreshAll()
{
    clipEditor.reset();          // (the clip it was on is gone with the song)
    engine.deckFade (0.0f, 0); engine.forgetCues();   // another song: deck A
    if (voiceWin != nullptr) if (auto* p = dynamic_cast<VoicePanel*> (voiceWin->getContentComponent())) p->songChanged();
    sampleView.clearHistory();   // a whole song was replaced: old sample states no longer apply
    for (auto* w : fxWindows) w->dismiss();   // ... and neither do the effect windows (removed a moment later: a key in one of them may have led here)
    lastSyncTrack = -1;
    for (auto& b : playLiveTrack) b = false;
    updateFrozenFlags();
    if (rackWin != nullptr) rackWin->refreshAll();
    syncNotes();
    {
        // a track that has no assigned instrument yet gets the first one its notes use (older songs, imports, demos)
        const juce::ScopedLock sl (song.lock);
        for (int t = 0; t < song.numTracks; ++t)
        {
            if (song.tracks[t].joined) continue;
            if (song.tracks[t].inst >= 0 && song.tracks[t].inst < (int) song.instruments.size()) continue;
            song.tracks[t].inst = -1;
            const int cols = song.columnsOf (t);
            for (auto& p : song.patterns)
            {
                for (int r = 0; r < p.numRows && song.tracks[t].inst < 0; ++r)
                    for (int cc = 0; cc < cols; ++cc)
                    {
                        const auto& c = p.at (r, t + cc);
                        if (c.note >= 0 && c.inst >= 0 && c.inst < (int) song.instruments.size()) { song.tracks[t].inst = c.inst; break; }
                    }
                if (song.tracks[t].inst >= 0) break;
            }
        }
    }
    grid.orderIndex = 0;
    grid.cursorRow = 0;
    grid.cursorTrack = 0;
    grid.field = 0;
    grid.currentInst = 0;
    grid.clearUndo();
    grid.clampCursor();
    mixer.rebuild();
    instList.refresh (0);
    sampleView.setInstrument (0);
    autoView.refresh();
    refreshStructure();
    updateTitle();
    restorePlugins();
}

// A TextEditor keeps the text colour it had when its text was entered; after a theme switch the existing text
// (e.g. the song title) could stay dark-on-dark, so push the new colour into every editor.
static void retintEditors (juce::Component& c, juce::Colour text)
{
    if (auto* e = dynamic_cast<juce::TextEditor*> (&c))
    {
        e->setColour (juce::TextEditor::textColourId, text);
        e->applyColourToAllText (text, true);
    }
    for (auto* ch : c.getChildren()) retintEditors (*ch, text);
}

void MainComponent::applyConfig()
{
    auto& cfg = Config::get();
    laf.apply (cfg.theme());
    synfx::refreshSkin();   // (the Dark and Light looks of the synth pages follow the colour theme)
    for (auto& d : docks) if (d != nullptr) d->applyTheme();   // (0.3.220)
    posLbl.setColour (juce::Label::textColourId, cfg.theme().accent2);
    statusLbl.setColour (juce::Label::textColourId, cfg.theme().textDim);
    if (auto* top = getTopLevelComponent()) top->sendLookAndFeelChange();
    sendLookAndFeelChange();
    retintEditors (*this, cfg.theme().text);
    grid.setRefresh (cfg.fps);
    refreshTooltips();
    engine.softClip = cfg.softClip; engine.outMode = cfg.outMode;
    engine.dcFilter = cfg.dcFilter;
    live.on = cfg.metronome; live.volume = cfg.metroVol;
    if (cfg.keyPress != 0 || cfg.keyStrike) keyReader.start(); else keyReader.stop();   // (0.3.269: off = the keyboard is never asked anything)
    if (cfg.keyPress != 0) { if (! keyTick.isTimerRunning()) keyTick.startTimer (5); } else if (keyTick.isTimerRunning()) { keyTick.stopTimer(); keyPressureTick (0.0); }
    metroToggle.setToggleState (cfg.metronome, juce::dontSendNotification);
    kjToggle.setToggleState (cfg.keyjazz, juce::dontSendNotification);
    // top bar + panels: tag the components whose fonts follow the top font slider, and refit the text boxes in them
    for (juce::Component* c : std::initializer_list<juce::Component*> { &newBtn, &openBtn, &saveBtn, &playBtn, &playPatBtn, &playCurBtn, &stopBtn, &editBtn, &configBtn, &notesBtn,
                                                                    &mainVolLbl, &mainVol, &octaveLbl, &octaveSpin, &stepLbl, &stepSpin, &scrollLbl, &scrollSpin,
                                                                    &kjToggle, &followToggle, &smoothToggle, &conToggle, &loopToggle, &metroToggle, &posLbl, &cpuMeter, &orderList, &instList, &trackMap, &info })
    {
        c->getProperties().set ("topUi", true);
        scaleEditors (*c, cfg.topFont);
    }
    posLbl.setFont (monoFont (15.0f * cfg.topFont, true));
    grid.setMetrics (cfg.rowScale, cfg.patFont);
    resized();
    repaint();
}

void MainComponent::timerCallback()
{
    if (const double nowS = juce::Time::getMillisecondCounterHiRes() / 1000.0; nowS - lastStableCheck > 10.0) { lastStableCheck = nowS; updateStable(); }   // (0.3.221)
    diag.beat();
    info.showLiveTempo (engine.isPlaying() ? engine.liveTempo() : 0.0);   // a tempo lane / LFO on the master: the tempo as it plays, beside the BPM box
    if (engine.isPlaying() && live.audition.active()) live.audition.stop();   // the song itself is playing: an audition loop would only get in the way
    if (auto* ad = deviceManager.getCurrentAudioDevice()) engine.outputLatencyMs = 1000.0 * ad->getOutputLatencyInSamples() / juce::jmax (8000.0, ad->getCurrentSampleRate());
    engine.numInputChannels = deviceManager.getCurrentAudioDevice() != nullptr ? deviceManager.getCurrentAudioDevice()->getActiveInputChannels().countNumberOfSetBits() : 0;
    if (juce::Time::getMillisecondCounterHiRes() - lastAutosaveMs > 120000.0) autosaveTick();
    diag.status (deviceManager, juce::String (engine.isPlaying() ? "playing" : "stopped") + (coop.getRole() != CoopSession::Role::None ? ", in co-op" : ""));
    if (const int pf = engine.pluginFaults.load(); pf != shownPluginFaults)   // a plug-in threw an error on the audio thread
    {
        const auto nm = juce::String::fromUTF8 (engine.pluginFaultName);
        if (shownPluginFaults == 0 || pf - shownPluginFaults > 500 || nm != shownFaultName)
        {
            Diag::note ("PLUG-IN ERROR: " + nm + " had an internal error while making sound, or has more channels than the app can serve (" + juce::String (pf) + " times so far); it was kept silent instead of crashing the app");
            statusLbl.setText ("Plug-in " + nm + " had an internal error (it stays loaded)", juce::dontSendNotification);
            shownPluginFaults = pf; shownFaultName = nm;
        }
    }
    if (const double nowA = juce::Time::getMillisecondCounterHiRes() / 1000.0; nowA - lastA11y > 2.0) { lastA11y = nowA; a11y::nameEverything(); }   // names for screen readers on what was opened since
    history.poll (song);
    engine.prepareDecks();   // (0.3.267)
    if (const float b = engine.decksLive() && engine.isPlaying() && ! engine.isLive() ? engine.getDeckNow() : -1.0f; b != shownDeck)   // (the pattern editor follows deck A: say it when something else sounds)
    {
        if (b > 0.0f) statusLbl.setText (b >= 1.0f ? juce::String ("Deck B plays (the crossfader of the Song map)") : "From deck A to B: " + juce::String (juce::roundToInt (b * 100.0f)) + " % is deck B", juce::dontSendNotification);
        else if (b == 0.0f && shownDeck > 0.0f) statusLbl.setText ("Deck A plays", juce::dontSendNotification);
        shownDeck = b;
    }
    mixUndo.poll (song, true);
    if (midiMoved) refreshMidiMoved();
    tempoSync.tick (song);
    if (cpuMeter.isVisible()) cpuMeter.setLoad ((float) deviceManager.getCpuUsage());
    if (! mainVol.isMouseButtonDown() && std::abs ((float) mainVol.getValue() - song.masterVol) > 0.0005f) mainVol.setValue (song.masterVol, juce::dontSendNotification);
    if (scanTestOut != juce::File() && ! plugins.isScanning())
    {
        juce::String dump;
        for (auto& d : plugins.getList().getTypes())
            dump << d.pluginFormatName << "|" << (d.isInstrument ? "instrument" : "effect") << "|" << d.name << "|" << d.fileOrIdentifier << juce::newLine;
        scanTestOut.replaceWithText (dump);
        scanTestOut = juce::File();
        juce::MessageManager::callAsync ([] { juce::JUCEApplication::getInstance()->quit(); });
    }
    if (shotAllOut != juce::File() && shotAllTicks == 2 && juce::JUCEApplicationBase::getCommandLineParameterArray().contains ("--theme-switch"))
    {
        // dev: switch theme at runtime (as the config dialog does) to catch widgets that keep old colours
        const auto args = juce::JUCEApplicationBase::getCommandLineParameterArray();
        Config::get().scheme = args[args.indexOf ("--theme-switch") + 1].replace ("_", " ");   // (a name with a space: Lumen_Blue)
        applyConfig();
    }
    if (shotAllOut != juce::File() && shotAllTicks == 1 && juce::JUCEApplicationBase::getCommandLineParameterArray().contains ("--shot-view"))   // dev: session | lanes (--shot-play: clips already playing)
    {
        const auto args = juce::JUCEApplicationBase::getCommandLineParameterArray();
        const auto v = args[args.indexOf ("--shot-view") + 1];
        if (v == "session")
        {
            showView (View::Session); sessionView.refresh();
            if (args.contains ("--shot-play"))
            {
                engine.prepareToPlay (512, 44100.0);
                engine.sessRecord = true;
                engine.launchScene (1);
                juce::AudioBuffer<float> b (2, 512); juce::AudioSourceChannelInfo info (&b, 0, 512);
                for (int i = 0; i < 200; ++i) { b.clear(); engine.getNextAudioBlock (info); }
                engine.launchScene (2);   // waits for the next bar: shown as queued
            }
        }
        else
        {
            showView (View::Lanes); laneView.refresh();
            laneView.testSetLoop (1, 2); laneView.testToggleOff (1, 2); laneView.testSetColour (3, 4);
        }
    }
    if (shotAllOut != juce::File() && shotAllTicks == 1 && juce::JUCEApplicationBase::getCommandLineParameterArray().contains ("--shot-order"))   // dev: show this order slot
    {
        const auto args = juce::JUCEApplicationBase::getCommandLineParameterArray();
        orderList.onSelect (args[args.indexOf ("--shot-order") + 1].getIntValue());
    }
    if (shotAllOut != juce::File() && ++shotAllTicks >= 5)
    {
        const auto target = shotAllOut;
        shotAllOut = juce::File();
        resized();
        auto img = createComponentSnapshot (getLocalBounds());
        juce::PNGImageFormat png;
        juce::FileOutputStream out (target);
        if (out.openedOk()) { out.setPosition (0); out.truncate(); png.writeImageToStream (img, out); }
        juce::MessageManager::callAsync ([] { juce::JUCEApplication::getInstance()->quit(); });
    }
    if (saveOnReady != juce::File() && pendingPlugins <= 0)
    {
        writeSong (saveOnReady);
        {
            juce::String dump; // dev aid: parameter names of every hosted plug-in, to pick automation targets
            for (int i = 0; i < kMaxInstruments; ++i)
                if (auto* p = engine.getInstrumentPlugin (i))
                    for (int k = 0; k < p->getParameters().size(); ++k)
                        dump << "inst " << i << " " << k << " " << p->getParameters()[k]->getName (60) << "\n";
            saveOnReady.withFileExtension ("params.txt").replaceWithText (dump);
        }
        saveOnReady = juce::File();
        if (exportOnReady == juce::File()) juce::MessageManager::callAsync ([] { juce::JUCEApplication::getInstance()->quit(); });
    }
    if (exportOnReady != juce::File() && pendingPlugins <= 0 && ! plugins.isScanning())
    {
        const auto target = exportOnReady;
        exportOnReady = juce::File();
        juce::String msg;
        auto opt = exportOptionsFromConfig();
        if (target.hasFileExtension ("mp3")) opt.format = 1;
        renderToFile (target, msg, opt);
        if (msg.isNotEmpty() && juce::SystemStats::getEnvironmentVariable ("TRACKER_DEV", {}).isNotEmpty())
            target.withFileExtension ("export.txt").replaceWithText (msg);
        juce::MessageManager::callAsync ([] { juce::JUCEApplication::getInstance()->quit(); });
    }
    if (polyOnReady != juce::File() && pendingPlugins <= 0) // dev: three live notes at once on one instrument, rendered to a WAV
    {
        const auto target = polyOnReady;
        polyOnReady = juce::File();
        engine.stop();
        deviceManager.removeAudioCallback (&player);
        {
        auto offHeap = std::make_unique<Engine> (song); // big: keep it off the stack
        Engine& off = *offHeap;
        off.prepareToPlay (512, 44100.0);
        off.swapPlugins (engine);
        for (int n : { 45, 52, 57 }) off.previewNote (0, polyInst, n);
        target.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::FileOutputStream> stream (target.createOutputStream());
        std::unique_ptr<juce::AudioFormatWriter> writer (stream != nullptr ? wav.createWriterFor (stream.get(), 44100.0, 2, 16, {}, 0) : nullptr);
        if (writer != nullptr)
        {
            stream.release();
            juce::AudioBuffer<float> buf (2, 512);
            for (int i = 0; i < 100; ++i)
            {
                buf.clear();
                juce::AudioSourceChannelInfo info (&buf, 0, 512);
                off.getNextAudioBlock (info);
                writer->writeFromAudioSampleBuffer (buf, 0, 512);
                if (i == 80) for (int n : { 45, 52, 57 }) off.previewOff (0, n);
            }
        }
        off.swapPlugins (engine);
        juce::MessageManager::callAsync ([] { juce::JUCEApplication::getInstance()->quit(); });
        }
        deviceManager.addAudioCallback (&player);
    }
    const bool playing = engine.isPlaying();
    playBtn.setToggleState (playing && ! engine.loopPattern.load(), juce::dontSendNotification);
    playPatBtn.setToggleState (playing && engine.loopPattern.load(), juce::dontSendNotification);
    const int secs = (int) engine.getPlayedSeconds();
    posLbl.setText ("Ord " + idxText (engine.getOrderPos()) + "  Row " + idxText (engine.getRow())
                        + "  " + juce::String (secs / 60) + ":" + juce::String (secs % 60).paddedLeft ('0', 2),
                    juce::dontSendNotification);
}

void MainComponent::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    if (! (m.isNoteOnOrOff() || m.isPitchWheel() || m.isChannelPressure() || m.isAftertouch() || m.isController())) return;
    // one queue, in arrival order: an MPE controller sends a note's bend / pressure just before its note-on
    juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<MainComponent> (this), m]
    {
        if (sp) sp->onMidiMessage (m);
    });
}

static MpeSettings mpeSettings()
{
    const auto& c = Config::get();
    return { c.mpeMode, c.mpeBend, c.mpeMaster };
}

void MainComponent::onMidiMessage (const juce::MidiMessage& m)
{
    if (visuals != nullptr && (m.isController() || m.isNoteOnOrOff())) visuals->handleMidi (m);   // the live mode of the Visual synth (pads, faders, holds that were learned)
    if (midiControl (m)) return;   // a knob that was learned, or that is being learned now
    const auto s = mpeSettings();
    const auto e = mpe.feed (m, s);
    switch (e.kind)
    {
        case MpeTracker::Event::NoteOn:
        {
            // a note on a member channel goes to plug-in instruments on that channel (each note its own, so the plug-in can bend it alone)
            if (mpe.active (s) && mpe.memberChannel (e.channel, s))
            {
                const bool upper = s.mode == 3 || (s.mode == 1 && mpe.upperZoneMembers() > 0 && mpe.lowerZoneMembers() == 0);
                engine.mpeOut = { e.channel, upper, s.mode == 2 || s.mode == 3 ? 15 : juce::jmax (1, upper ? mpe.upperZoneMembers() : mpe.lowerZoneMembers()), s.bendRange, s.masterRange };
            }
            if (const auto it = std::find (pedalNotes.begin(), pedalNotes.end(), e.note); it != pedalNotes.end()) { pedalNotes.erase (it); grid.midiNote (e.note, 0, false); }   // (struck again while the pedal holds it)
            grid.midiNote (e.note, e.velocity, true);
            engine.mpeOut.channel = 0;
            applyMpeExpression();
            break;
        }
        case MpeTracker::Event::NoteOff:
            if (pedalDown && grid.heldMidiTrack (e.note) >= 0) { if (std::find (pedalNotes.begin(), pedalNotes.end(), e.note) == pedalNotes.end()) pedalNotes.push_back (e.note); grid.midiPedalHolds (e.note); }
            else grid.midiNote (e.note, 0, false);
            break;
        case MpeTracker::Event::Expression:
        {
            // plug-in instruments: the raw message on the note's own channel (master channel messages go to all of them)
            if (e.master && mpe.active (s)) engine.previewMidiAll (m);
            else if (const int n = mpe.channel (e.channel).note; n >= 0)
                if (const int t = grid.heldMidiTrack (n); t >= 0) engine.previewMidi (t, n, m);
            applyMpeExpression();
            if (! e.master && mpe.channel (e.channel).note >= 0)   // what the controller sends, so it is clear whether pressure / slide arrive
            {
                const auto& ch = mpe.channel (e.channel);
                statusLbl.setText ("MPE channel " + juce::String (e.channel) + ":  bend " + juce::String (mpe.bendSemis (e.channel, s), 1) + " st,  pressure "
                                   + juce::String (juce::roundToInt (ch.pressure * 100.0f)) + "%,  slide " + juce::String (juce::roundToInt (mpe.slideMove (e.channel) * 100.0f)) + "%", juce::dontSendNotification);
            }
            break;
        }
        default: liveControl (m); break;
    }
}

void MainComponent::releasePedal()
{
    pedalDown = false;
    const auto held = std::exchange (pedalNotes, {});
    for (int n : held) grid.midiNote (n, 0, false);
}

// 0.3.266: the controllers of a keyboard for the notes that are played live: the sustain pedal holds them, the modulation wheel moves the synths and the samplers, and a plug-in or a hardware
// instrument gets every one of them (and the pressure of the whole keyboard). Recorded with the notes: a held note is as long as the pedal held it, the wheel becomes a lane of the track.
void MainComponent::liveControl (const juce::MidiMessage& m)
{
    const int lead = song.leaderOf (juce::jlimit (0, song.numTracks - 1, grid.cursorTrack));
    if (m.isChannelPressure()) { engine.liveController (lead, grid.currentInst, 0xD0, 0, m.getChannelPressureValue()); return; }
    if (! m.isController()) return;
    const int cc = m.getControllerNumber(), v = m.getControllerValue();
    if (cc >= 120) { if (cc == 120 || cc == 123) { releasePedal(); grid.releaseMidi(); } return; }   // all sound / all notes off
    if (cc == 6 || cc == 38 || (cc >= 96 && cc <= 101) || cc == 0 || cc == 32) return;                 // (settings of the keyboard itself)
    if (cc == 64)
    {
        if (v >= 64) pedalDown = true;
        else releasePedal();
    }
    if (cc == 1) { engine.setLiveWheel ((float) v / 127.0f); recordControl (lead, kWheelLane, (float) v / 127.0f); }
    engine.liveController (lead, grid.currentInst, 0xB0, cc, v);
}

juce::String MainComponent::midiTargetName (int t, int p)
{
    if (t == kLearnTransport) { static const char* n[] = { "Play / stop", "Record mode", "Loop the pattern", "Click" }; return n[juce::jlimit (0, 3, p)]; }
    const juce::String own = t == kInstrumentTrack ? juce::String() : t == -1 ? juce::String ("Master") : isRackAddr (t) ? song.racks[(size_t) juce::jlimit (0, kMaxRacks - 1, kRackBase - t)].name
                           : t < song.numTracks ? trackTitle (song, t) : "Track " + juce::String (t + 1);
    if (p == kLearnMute) return own + ": mute";
    if (p == kLearnSolo) return own + ": solo";
    if (p <= kLearnSend && p > kLearnSend - kMaxRacks) return own + ": send to " + song.racks[(size_t) (kLearnSend - p)].name;
    if (isRackAddr (t) && p == 0) return own + ": level";
    ParamDef pd {}; juce::String l;
    if (isRackAddr (t))
    {
        if (! isFxParamId (p)) return own;
        const auto& e = slotRef (song, t, fxIdSlot (p)); const auto& d = effectDef (e.type); const int k = fxIdIndex (p);
        return own + ": " + (e.type > 0 && k < d.numParams ? juce::String (d.name) + " - " + d.params[k].name : juce::String ("(the effect is gone)"));
    }
    if (t >= song.numTracks || ! describeAny (song, engine, t, p, pd, l)) return (own.isEmpty() ? juce::String() : own + ": ") + "(not there any more)";
    return own.isEmpty() ? l : own + ": " + l;
}

juce::String MainComponent::midiLearnState()
{
    if (! midiLearn.on) return {};
    return midiLearn.plugin ? juce::String ("MIDI learn: move a control in the window of a plug-in (Esc stops)")
                            : "MIDI learn: move a knob" + juce::String (learnIsSwitch (midiLearn.track, midiLearn.param) ? " or press a key" : "") + " on your controller for " + midiTargetName (midiLearn.track, midiLearn.param) + " (Esc stops)";
}

void MainComponent::learnMidi (int track, int param)
{
    midiLearn = { true, false, track, param };
    statusLbl.setText (midiLearnState(), juce::dontSendNotification);
}

void MainComponent::forgetMidi (int track, int param)
{
    const juce::ScopedLock sl (song.lock);
    song.midiMap.erase (std::remove_if (song.midiMap.begin(), song.midiMap.end(), [=] (const MidiBind& b) { return b.track == track && b.param == param; }), song.midiMap.end());
    statusLbl.setText (midiTargetName (track, param) + " has no MIDI control any more", juce::dontSendNotification);
}

void MainComponent::showMidiMap()
{
    auto* p = new MidiMapPanel (song);
    p->nameOf = [this] (int t, int prm) { return midiTargetName (t, prm); };
    p->state = [this] { return midiLearnState(); };
    p->waitsForPlugin = [this] { return midiLearn.on && midiLearn.plugin; };
    p->onPlugin = [this] (bool on) { midiLearn = { on, on, 0, 0 }; if (on) statusLbl.setText (midiLearnState(), juce::dontSendNotification); };
    p->onTransport = [this] (int which) { learnMidi (kLearnTransport, which); };
    p->onStop = [this] { midiLearn.on = false; };
    openToolWindow (midiWin, p, "MIDI controllers", true);
}

// A control of a MIDI controller: the one that is learned now, or one that was learned. False: it is not one of them.
bool MainComponent::midiControl (const juce::MidiMessage& m)
{
    const bool cc = m.isController();
    if (! cc && ! m.isNoteOnOrOff()) return false;
    const int num = cc ? m.getControllerNumber() : m.getNoteNumber(), chan = m.getChannel(), v = cc ? m.getControllerValue() : m.isNoteOn() ? 127 : 0;
    if (cc && (num == 6 || num == 38 || (num >= 96 && num <= 101) || num >= 120)) return false;
    const int key = (cc ? 0 : 65536) + chan * 256 + num;
    if (midiLearn.on && ! midiLearn.plugin && (cc || (m.isNoteOn() && learnIsSwitch (midiLearn.track, midiLearn.param))))
    {
        const MidiBind b { chan, num, ! cc, midiLearn.track, midiLearn.param };
        {
            const juce::ScopedLock sl (song.lock);
            song.midiMap.erase (std::remove_if (song.midiMap.begin(), song.midiMap.end(), [&b] (const MidiBind& o) { return (o.chan == b.chan && o.num == b.num && o.note == b.note) || (o.track == b.track && o.param == b.param); }), song.midiMap.end());
            if (song.midiMap.size() < (size_t) kMaxMidiBinds) song.midiMap.push_back (b);
        }
        midiLearn.on = false; midiLast[key] = v;
        statusLbl.setText (midilearn::controlName (b) + " now moves " + midiTargetName (b.track, b.param), juce::dontSendNotification);
        return true;
    }
    MidiBind hit; bool found = false;
    for (const auto& b : song.midiMap) if (b.num == num && b.chan == chan && b.note != cc) { hit = b; found = true; break; }
    if (! found) return false;
    const int before = midiLast.count (key) != 0 ? midiLast[key] : 0;
    midiLast[key] = v;
    if (learnIsSwitch (hit.track, hit.param)) { if (v >= 64 && before < 64) applyMidi (hit, v); }   // (a button: every press)
    else if (cc) applyMidi (hit, v);
    return true;
}

// A movement that is made while recording goes into the pattern, as automation. False: not recording (or the setting has no lane).
bool MainComponent::recordControl (int track, int param, float norm)
{
    int pi = 0; float row = 0.0f;
    if (isRackAddr (track) || param < 0 || ! grid.recordPlace (pi, row)) return false;
    ParamDef pd {}; juce::String l;
    if (! describeAny (song, engine, track, param, pd, l)) return false;
    const auto now = juce::Time::getMillisecondCounter();
    auto& ge = midiGestures[{ track, param }];
    if (now - ge.at > 1500)
    {
        mixUndo.poll (song); laneView.noteStep (pi);   // (what was moved before is a step of its own)
        float at = norm;   // where it stood: before the first movement the lane stays there
        if (param == kWheelLane) at = 0.0f;
        else if (track != kInstrumentTrack && param == 0) at = valueToNorm (volumeDef(), track < 0 ? song.masterVol : song.tracks[track].vol);
        else if (track >= 0 && param == 1) at = valueToNorm (panDef(), song.tracks[track].pan);
        else if (track != kInstrumentTrack && isFxParamId (param)) at = valueToNorm (pd, slotRef (song, track, fxIdSlot (param)).p[fxIdIndex (param)]);
        ge.from = at;
    }
    ge.at = now;
    { const juce::ScopedLock sl (song.lock); putLanePoint (song.patterns[(size_t) pi], track, param, row, norm, ge.from); }
    midiMoved = true;
    return true;
}

void MainComponent::applyMidi (const MidiBind& b, int value)
{
    const int t = b.track, p = b.param;
    if (t == kLearnTransport)
    {
        if (p == 0) togglePlay();
        else if (p == 1) grid.setEditMode (! grid.editMode);
        else if (p == 2) { if (engine.isPlaying()) engine.stop(); else playPattern(); }
        else if (p == 3) metroToggle.triggerClick();
        return;
    }
    if (t >= song.numTracks) return;
    const float n = value == 64 ? 0.5f : juce::jlimit (0.0f, 1.0f, (float) value / 127.0f);   // (64 is the middle: a pan knob finds the centre)
    const auto now = juce::Time::getMillisecondCounter();
    auto said = [&] (const juce::String& val) { statusLbl.setText (midiTargetName (t, p) + "   " + val, juce::dontSendNotification); };
    midiMoved = true;
    if (p == kLearnMute || p == kLearnSolo)
    {
        bool on = false;
        {
            const juce::ScopedLock sl (song.lock);
            if (isRackAddr (t)) { auto& r = song.racks[(size_t) juce::jlimit (0, kMaxRacks - 1, kRackBase - t)]; on = r.mute = ! r.mute; }
            else if (t >= 0) { auto& tr = song.tracks[t]; auto& x = p == kLearnMute ? tr.mute : tr.solo; on = x = ! x; }
        }
        said (on ? "on" : "off");
        return;
    }
    if (recordControl (t, p, n)) { ParamDef pd {}; juce::String l; if (describeAny (song, engine, t, p, pd, l)) said (fmtParam (engine, t, p, pd, n) + "   (recorded)"); return; }
    mixUndo.quietUntil = now + 700;
    auto& ge = midiGestures[{ t, p }]; const bool first = now - ge.at > 1500; ge.at = now;
    if (p <= kLearnSend && p > kLearnSend - kMaxRacks)
    {
        if (t < 0) return;
        { const juce::ScopedLock sl (song.lock); song.tracks[t].send[kLearnSend - p] = n; }
        said (juce::String (juce::roundToInt (n * 100.0f)) + " %"); return;
    }
    if (isRackAddr (t))
    {
        const int r = juce::jlimit (0, kMaxRacks - 1, kRackBase - t);
        if (p == 0) { const float lv = n * n * 2.0f; { const juce::ScopedLock sl (song.lock); song.racks[(size_t) r].level = lv; } said (lv <= 0.001f ? juce::String ("-inf") : juce::String (20.0 * std::log10 (lv), 1) + " dB"); return; }
        if (! isFxParamId (p)) return;
    }
    ParamDef pd {}; juce::String l;
    if (! isRackAddr (t) && ! describeAny (song, engine, t, p, pd, l)) return;
    if (isSynAutoParam (t, p))   // a setting of a synth (of a layer: its sound is shared with the undo steps, so it is copied first)
    {
        const auto k = synAutoDecode (p);
        if (! k.ok || k.inst >= (int) song.instruments.size() || song.instruments[(size_t) k.inst].type != Instrument::Synth) return;
        if (first) sampleView.midiTouch (k.inst);
        const float val = synAutoValue (k, n);
        {
            const juce::ScopedLock sl (song.lock);
            auto& in = song.instruments[(size_t) k.inst];
            if (k.layer < 0) { if (! layers::isStack (in)) k.set (in, val); }
            else if (layers::isStack (in) && layers::used (in, k.layer)) { auto c = std::make_shared<Instrument> (*in.lySnd[(size_t) k.layer]); k.set (*c, val); in.lySnd[(size_t) k.layer] = c; }
        }
        midiMovedInst.insert (k.inst); said (valueText (pd, val)); return;
    }
    if (p >= kPluginParamBase) { if (auto* ap = engine.findPluginParam (t, p)) { ap->setValueNotifyingHost (n); said (fmtParam (engine, t, p, pd, n)); } return; }
    if (isFxParamId (p))
    {
        auto& e = slotRef (song, t, fxIdSlot (p)); const auto& d = effectDef (e.type); const int k = fxIdIndex (p);
        if (e.type <= 0 || e.type >= kNumEffects || k >= d.numParams) return;
        const float val = normToValue (d.params[k], n);
        { const juce::ScopedLock sl (song.lock); e.p[k] = val; }
        said (valueText (d.params[k], val)); return;
    }
    const float val = normToValue (pd, n);
    { const juce::ScopedLock sl (song.lock); if (p == 0) (t < 0 ? song.masterVol : song.tracks[t].vol) = val; else if (p == 1 && t >= 0) song.tracks[t].pan = val; }
    said (valueText (pd, val));
}

// What a learned control moved is shown (from the timer: not for every message)
void MainComponent::refreshMidiMoved()
{
    midiMoved = false;
    mixer.refresh(); trackMap.repaint(); grid.repaint();
    if (viewShown (View::Lanes)) laneView.repaint();
    if (viewShown (View::Auto)) autoView.repaint();
    for (int i : std::exchange (midiMovedInst, {})) sampleView.midiMoved (i);
}

// Pushes the bend / pressure / slide of every held note to the engine: pitch always, and pressure / slide to volume or filter as chosen in Configuration > MIDI.
void MainComponent::applyMpeExpression()
{
    const auto s = mpeSettings();
    const auto& cfg = Config::get();
    for (int c = 1; c <= 16; ++c)
    {
        const auto& ch = mpe.channel (c);
        if (ch.note < 0) continue;
        const int t = grid.heldMidiTrack (ch.note);
        if (t < 0) continue;
        const bool off = engine.previewMpeOff (t, ch.note);   // (a synth with MPE off: no per-note bend, pressure or slide; the wheel still bends)
        const bool mem = mpe.active (s) && mpe.memberChannel (c, s) && ! off;
        float filt = 0.0f, amp = 1.0f;
        const float pr = mem ? ch.pressure : 0.0f, sl = mem ? mpe.slideMove (c) : 0.0f;
        if (mem) mpeExpressionFx (cfg.mpePressure, cfg.mpeSlide, pr, sl, filt, amp);
        const double bend = mpe.bendSemis (c, s, mem ? 0 : engine.previewBendRange (t, ch.note), ! off);   // (the pitch wheel: the range of the Play page of the synth, when it has one)
        engine.previewExpression (t, ch.note, bend, filt, amp);
        grid.recordExpression (ch.note, (float) bend, pr, sl);   // while recording: into the pattern's automation
    }
}

// The note keys that are held on a Hall-effect keyboard: what their pressure does now (message thread, every 5 ms). Built-in instruments: volume or filter, as "Pressure controls" says; plug-ins and
// hardware: aftertouch. While recording it goes into the pattern, as the pressure of an MPE controller does.
void MainComponent::keyPressureTick (double ms)
{
    const auto& cfg = Config::get();
    if (cfg.keyPress == 0) { keyTouches.clear(); keyReader.follow (0, {}); return; }
    std::vector<KeyTouch> now;
    auto see = [&] (int code, int track, int note)
    {
        for (auto& t : keyTouches) if (t.code == code && t.track == track && t.note == note) { now.push_back (t); return; }
        KeyTouch t; t.code = code; t.track = track; t.note = note; t.spot = keySpotOfCode (code);
        if (t.spot.ok()) now.push_back (t);
    };
    for (auto& h : grid.heldKeyNotes()) see (h.code, h.track, h.note);
    for (auto& h : sampleView.heldKeys) see (h.code, h.track, h.note);
    keyTouches = std::move (now);
    std::vector<KeySpot> spots; for (auto& t : keyTouches) spots.push_back (t.spot);
    keyReader.follow (0, spots);
    for (auto& t : keyTouches)
    {
        const float p = t.feed (keyReader.travel (t.spot), ms, cfg.keyPress, cfg.keyPressStart, cfg.keyPressCurve);
        if (t.told < 0.0f && p <= 0.0f) continue;                       // never pushed: the note is left alone
        if (std::abs (p - t.told) > 0.002f || (p == 0.0f && t.told != 0.0f)) { t.told = p; t.toldMs = ms; }
        else if (ms - t.toldMs > 60.0) continue;                        // (a little longer than it moves: a hardware cable gets fewer steps, and then the last one)
        float filt = 0.0f, amp = 1.0f;
        if (! engine.previewMpeOff (t.track, t.note)) mpeExpressionFx (cfg.mpePressure, 0, t.told, 0.0f, filt, amp);
        engine.previewPressure (t.track, t.note, filt, amp, t.told, cfg.keyPressOut);
        if (grid.recordKeyPressure (t.code, t.note, t.told))
        {
            // recorded on a plug-in or hardware: the song says that its pressure lanes go there as aftertouch (songs from before never do)
            auto outside = [this] (int i) { return i >= 0 && i < (int) song.instruments.size() && (song.instruments[(size_t) i].type == Instrument::Plugin || song.instruments[(size_t) i].type == Instrument::Hardware); };
            if (cfg.keyPressOut != 0 && song.pressOut != cfg.keyPressOut && (outside (grid.currentInst) || outside (song.tracks[song.leaderOf (juce::jlimit (0, song.numTracks - 1, t.track))].inst)))
            { const juce::ScopedLock sl (song.lock); song.pressOut = cfg.keyPressOut; }
        }
        if (ms - keySaidMs > 100.0) { keySaidMs = ms; statusLbl.setText ("Key pressure:  " + noteName (t.note) + "  " + juce::String (juce::roundToInt (t.told * 100.0f)) + " %", juce::dontSendNotification); }
    }
}

//==============================================================================
void MainComponent::orderCommand (OrderList::Cmd c)
{
    {
        const juce::ScopedLock sl (song.lock);
        const int idx = juce::jlimit (0, (int) song.order.size() - 1, grid.orderIndex);
        auto& slot = song.order[(size_t) idx];
        switch (c)
        {
            case OrderList::InsertSlot:
                song.order.insert (song.order.begin() + idx + 1, slot);
                grid.orderIndex = idx + 1;
                break;
            case OrderList::NewPattern:
            {
                const int rows = song.patterns[(size_t) slot].numRows;
                song.patterns.emplace_back (rows);
                song.order.insert (song.order.begin() + idx + 1, (int) song.patterns.size() - 1); // a new slot after the current one
                grid.orderIndex = idx + 1;
                break;
            }
            case OrderList::DupPattern:
            {
                Pattern copy = song.patterns[(size_t) slot];
                song.patterns.push_back (std::move (copy));
                song.order.insert (song.order.begin() + idx + 1, (int) song.patterns.size() - 1); // the copy gets its own slot after the original
                grid.orderIndex = idx + 1;
                break;
            }
            case OrderList::DeleteSlot:
                if (song.order.size() > 1)
                {
                    song.order.erase (song.order.begin() + idx);
                    grid.orderIndex = juce::jmin (idx, (int) song.order.size() - 1);
                }
                break;
            case OrderList::PatPrev:
                slot = juce::jmax (0, slot - 1);
                break;
            case OrderList::PatNext:
                if (slot + 1 >= (int) song.patterns.size()) song.patterns.emplace_back (song.patterns[(size_t) slot].numRows);
                slot++;
                break;
        }
    }
    refreshStructure();
}

void MainComponent::addTrack (int delta)
{
    setTrackCount (song.numTracks + delta);
    refreshStructure();
}

// The number of tracks (the Tracks box, Add track, Remove last track): the tracks past the last one keep what they hold, so they come back with it
void MainComponent::setTrackCount (int n)
{
    n = juce::jlimit (1, kMaxTracks, n);
    if (n == song.numTracks) return;
    mixUndo.poll (song);
    const auto& d = undoorder::done();
    if (! trackUndo.empty() && trackUndo.back().count && ! d.empty() && d.back() == &trackUndo) trackUndo.back().newN = n;   // (the box is turned: one step)
    else
    {
        TrackStep st; st.count = true; st.oldN = song.numTracks; st.newN = n; st.what = "number of tracks";
        trackUndo.push_back (std::move (st)); undoorder::note (&trackUndo);
    }
    trackRedo.clear();
    { const juce::ScopedLock sl (song.lock); song.numTracks = n; }
    mixUndo.rebase (song);
}

// What an operation on the tracks needs first: the sound of hosted effects that go (undo brings it back) or are copied, their windows closed. Returns the frozen tracks that are up to date.
std::vector<int> MainComponent::beforeTrackEdit (const TrackRemap& r)
{
    std::vector<int> fresh;
    for (int t = 0; t < song.numTracks; ++t)
    {
        if (song.tracks[t].freezeInst >= 0 && ! song.tracks[t].joined && ! isFreezeStale (t)) fresh.push_back (t);
        int uses = 0; for (int f : r.from) uses += f == t ? 1 : 0;
        if (uses == 1) continue;
        for (int s = 0; s < kNumFxSlots; ++s)
            if (auto* p = engine.getFxPlugin (t, s))
            {
                juce::MemoryBlock state; p->getStateInformation (state);
                { const juce::ScopedLock sl (song.lock); slotRef (song, t, s).plugin.state = state; }
                if (uses == 0) plugins.closeEditor (p);
            }
    }
    return fresh;
}

// ... and what follows it: everything on the screen that belongs to a track goes with it
void MainComponent::afterTrackEdit (const TrackRemap& r, std::vector<std::unique_ptr<juce::AudioPluginInstance>>& gone, const std::vector<int>& freshFrozen)
{
    ++trackEpoch;
    gone.clear();
    for (int t : freshFrozen) if (const int to = r.place (t); to >= 0 && song.tracks[to].freezeInst >= 0) { const auto h = trackFreezeHash (to); const juce::ScopedLock sl (song.lock); song.tracks[to].freezeHash = h; }
    {
        std::array<bool, kMaxTracks> live; for (int t = 0; t < kMaxTracks; ++t) live[(size_t) t] = playLiveTrack[t];
        for (int t = 0; t < kMaxTracks; ++t) { const int f = r.source (t); playLiveTrack[t] = f >= 0 && live[(size_t) f]; }
        stableHash.fill (0); stableSince.fill (0.0);
    }
    grid.tracksMoved (r); laneView.tracksMoved(); sessionView.tracksMoved (r); autoView.tracksMoved (r);
    for (auto* w : fxWindows) w->getEditor().tracksMoved (r);
    for (int i = rollWindows.size(); --i >= 0;) { const int to = r.place (rollWindows[i]->getLeader()); if (to == TrackRemap::kLost) rollWindows.remove (i); else rollWindows[i]->setLeader (to); }
    eqWindows.clear(); noteFxWin.reset();   // (they belong to a track by its number: opened again with one click)
    mixUndo.rebase (song);
    mixer.rebuild();
    refreshStructure();
    updateFrozenFlags();
    pluginsChanged();
    loadTrackPlugins();
    grid.repaint(); laneView.repaint(); trackMap.repaint();
}

// The hosted effects of the tracks that have no instance (a copied track, one that came back): load them
void MainComponent::loadTrackPlugins()
{
    for (int t = 0; t < song.numTracks; ++t)
        for (int s = 0; s < kNumFxSlots; ++s)
        {
            auto& fx = slotRef (song, t, s);
            if (fx.type != kPluginFx || ! fx.plugin.isSet() || engine.getFxPlugin (t, s) != nullptr) continue;
            resolveLocalPlugin (fx.plugin);
            if (! fx.plugin.canLoad()) continue;
            loadPluginRef (fx.plugin, [this, t, s, ep = trackEpoch, desc = fx.plugin.desc] (auto p)
            {
                if (ep == trackEpoch && slotRef (song, t, s).type == kPluginFx && slotRef (song, t, s).plugin.desc == desc) engine.setFxPlugin (t, s, std::move (p));
                else loadTrackPlugins();
                pluginsChanged();
            });
        }
}

void MainComponent::editTracks (const std::vector<int>& from, const juce::String& what, int cursorTo)
{
    const TrackRemap r (from, song.numTracks);
    if (! r.ok()) { statusLbl.setText (r.newN > kMaxTracks ? "No more than " + juce::String (kMaxTracks) + " tracks (note columns count too)" : juce::String ("A song has at least one track"), juce::dontSendNotification); return; }
    if (r.same()) return;
    mixUndo.poll (song);   // (a change of a moment ago is a step of its own)
    const auto fresh = beforeTrackEdit (r);
    std::vector<std::unique_ptr<juce::AudioPluginInstance>> gone;
    auto st = trackedit::run (song, from, [&] (const TrackRemap& m) { engine.remapTracks (m, gone); });
    st.what = what;
    trackUndo.push_back (std::move (st)); undoorder::note (&trackUndo);
    if (trackUndo.size() > 60) trackUndo.erase (trackUndo.begin());
    trackRedo.clear();
    coop.trackOp (from);
    afterTrackEdit (r, gone, fresh);
    if (cursorTo >= 0) { grid.cursorTrack = juce::jlimit (0, song.numTracks - 1, cursorTo); grid.clampCursor(); refreshView(); }
}

bool MainComponent::stepTracks (bool redo)
{
    auto& fromStack = redo ? trackRedo : trackUndo; auto& toStack = redo ? trackUndo : trackRedo;
    if (fromStack.empty()) return false;
    auto st = std::move (fromStack.back()); fromStack.pop_back();
    redo ? undoorder::redone (&trackUndo) : undoorder::undone (&trackUndo);
    if (song.numTracks != st.newN) { statusLbl.setText ("The number of tracks was changed since: that step cannot be taken back", juce::dontSendNotification); return false; }
    if (st.count)
    {
        { const juce::ScopedLock sl (song.lock); song.numTracks = st.oldN; }
        std::swap (st.oldN, st.newN); toStack.push_back (std::move (st));
        mixUndo.rebase (song); refreshStructure(); mixer.rebuild();
        return true;
    }
    const TrackRemap fwd (st.from, st.oldN);
    std::vector<int> back ((size_t) st.oldN); for (int i = 0; i < st.oldN; ++i) back[(size_t) i] = fwd.to[(size_t) i] == TrackRemap::kLost ? kNewTrack : fwd.to[(size_t) i];
    const TrackRemap r (back, st.newN);
    const auto fresh = beforeTrackEdit (r);
    std::vector<std::unique_ptr<juce::AudioPluginInstance>> gone;
    auto again = trackedit::reverse (song, st, [&] (const TrackRemap& m) { engine.remapTracks (m, gone); });
    toStack.push_back (std::move (again));
    coop.trackOp (back);
    afterTrackEdit (r, gone, fresh);
    return true;
}

void MainComponent::trackCommand (int cmd, int t)
{
    t = song.leaderOf (juce::jlimit (0, song.numTracks - 1, t));
    const int cols = song.columnsOf (t);
    const auto name = trackTitle (song, t);
    auto said = [this] (const juce::String& s) { statusLbl.setText (s + "   (Ctrl+Z takes it back)", juce::dontSendNotification); };
    const int n = song.numTracks;
    if (cmd == TrackInsBefore) { editTracks (trackedit::insertAt (song, t), "insert track", t); if (song.numTracks > n) said ("An empty track before " + name); }
    else if (cmd == TrackInsAfter) { editTracks (trackedit::insertAt (song, t + cols), "insert track", t + cols); if (song.numTracks > n) said ("An empty track after " + name); }
    else if (cmd == TrackDup) { editTracks (trackedit::duplicate (song, t), "duplicate track", t + cols); if (song.numTracks > n) said ("Duplicated " + name); }
    else if (cmd == TrackLeft || cmd == TrackRight)
    {
        const auto from = trackedit::moveBy (song, t, cmd == TrackLeft ? -1 : 1); const TrackRemap r (from, n);
        if (r.same()) return;
        editTracks (from, "move track", r.place (t));
        if (cmd == TrackLeft) said ("Moved " + name + " to the left"); else said ("Moved " + name + " to the right");
    }
    else if (cmd == TrackDelete)
    {
        if (song.numLeaders() <= 1) { statusLbl.setText ("A song has at least one track", juce::dontSendNotification); return; }
        const auto from = trackedit::remove (song, t);
        editTracks (from, "delete track", juce::jmin (t, (int) from.size() - 1));
        said ("Deleted " + name + " with its notes, clips, automation and effects");
    }
}

void MainComponent::addTrackItems (juce::PopupMenu& m, int t)
{
    t = song.leaderOf (juce::jlimit (0, song.numTracks - 1, t));
    const int cols = song.columnsOf (t); const bool room = song.numTracks < kMaxTracks;
    auto add = [&] (int cmd, const juce::String& text, bool on)
    {
        juce::PopupMenu::Item i (text); i.itemID = cmd; i.isEnabled = on;
        if (auto* id = shortcutIdFor (cmd)) i.shortcutKeyDescription = Shortcuts::get().text (id);
        m.addItem (i);
    };
    juce::PopupMenu sub; std::swap (sub, m);   // (the items go into a menu of their own)
    add (TrackInsBefore, "Insert a track before it", room); add (TrackInsAfter, "Insert a track after it", room);
    add (TrackDup, "Duplicate track (notes, clips, effects, automation)", song.numTracks + cols <= kMaxTracks);
    add (TrackLeft, "Move track to the left (up in the lane view)", t > 0); add (TrackRight, "Move track to the right (down in the lane view)", t + cols < song.numTracks);
    m.addSeparator(); add (TrackDelete, "Delete track", song.numLeaders() > 1);
    std::swap (sub, m);
    m.addSubMenu (trackTitle (song, t) + ": insert, duplicate, move, delete", sub);
}

// Right-click on the head of a track in the lane view
void MainComponent::showTrackEditMenu (int t)
{
    t = song.leaderOf (juce::jlimit (0, song.numTracks - 1, t));
    juce::PopupMenu m, all;
    m.addSectionHeader (trackTitle (song, t));
    const int cols = song.columnsOf (t); const bool room = song.numTracks < kMaxTracks;
    auto add = [&] (int cmd, const juce::String& text, bool on)
    { juce::PopupMenu::Item i (text); i.itemID = cmd; i.isEnabled = on; if (auto* id = shortcutIdFor (cmd)) i.shortcutKeyDescription = Shortcuts::get().text (id); m.addItem (i); };
    add (TrackInsBefore, "Insert a track above it", room); add (TrackInsAfter, "Insert a track below it", room);
    add (TrackDup, "Duplicate track (notes, clips, effects, automation)", song.numTracks + cols <= kMaxTracks);
    add (TrackLeft, "Move track up   (or drag its head)", t > 0); add (TrackRight, "Move track down", t + cols < song.numTracks);
    m.addSeparator(); add (TrackDelete, "Delete track", song.numLeaders() > 1);
    m.addSeparator();
    m.addItem (20001, "Instrument, freeze and more..."); m.addItem (20002, "Play through another mixer channel...");
    const int inst = song.tracks[t].inst;
    if (inst >= 0 && inst < (int) song.instruments.size()) m.addItem (20003, "Edit " + song.instruments[(size_t) inst].name + "...");
    m.showMenuAsync (juce::PopupMenu::Options(), [this, t, inst] (int r)
    {
        if (r == 20001) showTrackMenu (t);
        else if (r == 20002) showMixRouteMenu (t);
        else if (r == 20003) openInstrumentEditor (inst);
        else if (r != 0) trackCommand (r, t);
    });
}

void MainComponent::rememberDir (juce::String& slot, const juce::File& f)
{
    const auto d = f.getParentDirectory().getFullPathName();
    if (d.isNotEmpty() && d != slot) { slot = d; Config::get().save(); }
}

juce::File MainComponent::defaultDir (const juce::String& path) const
{
    return path.isNotEmpty() && juce::File (path).isDirectory() ? juce::File (path)
                                                                : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
}

void MainComponent::loadSampleDialog()
{
    chooseSample ("Load sample", [this] (const juce::File& f) { loadSampleFile (f); });
}

// Sample browser. With "preview" on it is JUCE's own file browser (the native Windows dialog cannot show a preview panel)
// with a panel that plays the selected file. The browser is opened inside the main window (parent = this): as a window of its own
// JUCE centres it on the primary monitor, where it can hide behind other windows or sit on another screen than the app, and the
// app then looks frozen because the unseen dialog is modal.
// The sample browser opens in the view that was used last: the library or the standard browser (saved with the configuration)
void MainComponent::rememberBrowserView (bool library)
{
    if (Config::get().indexedBrowser == library) return;
    Config::get().indexedBrowser = library;
    Config::get().save();
}

void MainComponent::chooseSample (const juce::String& title, std::function<void (const juce::File&)> done, juce::Component* parent)
{
    // The app's own browser (sorting by name or date, pre-listening): it opens inside the window that asked for it.
    // the indexed library is an option (Configuration, or the Library button of the standard browser); the standard browser stays the default
    juce::Component& host = parent != nullptr ? *parent : *this;
    if (Config::get().indexedBrowser) { showSampleLibrary (title, done, &host); return; }   // (indexedBrowser remembers the view that was used last)
    rememberBrowserView (false);
    SampleBrowser::show (host, title, defaultDir (Config::get().samplePath), Config::get().previewSamples ? &deviceManager : nullptr, done,
                         [this, title, done, hp = juce::Component::SafePointer<juce::Component> (&host)] { showSampleLibrary (title, done, hp.getComponent()); });
   #if 0   // (the JUCE file chooser that was used before: no sorting by date)
    const bool preview = Config::get().previewSamples;
    chooser = std::make_unique<juce::FileChooser> (title, defaultDir (Config::get().samplePath), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3", ! preview, false, parent != nullptr ? parent : this);
    SamplePreview* pc = nullptr;
    if (preview) { samplePreview = std::make_unique<SamplePreview> (deviceManager); pc = samplePreview.get(); }
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, done] (const juce::FileChooser& fc)
    {
        const auto f = fc.getResult();
        samplePreview.reset(); // stops the audition
        done (f);
    }, pc);
   #endif
}

// The indexed sample library: a covering overlay like the standard browser, with a button to go back to it.
void MainComponent::showSampleLibrary (const juce::String& title, std::function<void (const juce::File&)> done, juce::Component* parent)
{
    float bpmSong = 0.0f; int root = -1, scale = -1;
    { const juce::ScopedLock sl (song.lock); bpmSong = song.bpm; if (song.scaleType == 0 || song.scaleType == 1) { root = song.scaleRoot; scale = song.scaleType; } }
    juce::Component& host = parent != nullptr ? *parent : *this;
    rememberBrowserView (true);
    SampleLibraryBrowser::show (host, title, sampleIndex, Config::get().previewSamples ? &deviceManager : nullptr, bpmSong, root, scale, done,
                                [this, title, done, hp = juce::Component::SafePointer<juce::Component> (&host)]
                                { rememberBrowserView (false);
                                  SampleBrowser::show (hp != nullptr ? *hp : *this, title, defaultDir (Config::get().samplePath), Config::get().previewSamples ? &deviceManager : nullptr, done,
                                                       [this, title, done, hp] { showSampleLibrary (title, done, hp.getComponent()); }); });
}

// Adds a sample file as a new instrument (file dialog and drag & drop onto the instrument list)
void MainComponent::loadMultisampleFile (const juce::File& f)
{
    if (! f.existsAsFile()) return;
    auto start = [this, f] (int preset)
    {
        Instrument in; juce::String msg;
        if (! ms::loadInto (in, f, preset, msg))
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Load multisample", msg.isNotEmpty() ? msg : "Could not read " + f.getFileName());
            return;
        }
        const int zones = (int) in.zones->size();
        {
            const juce::ScopedLock sl (song.lock);
            song.instruments.push_back (std::move (in));
        }
        rememberDir (Config::get().samplePath, f);
        selectInstrument ((int) song.instruments.size() - 1);
        statusLbl.setText ("Multisample loaded: " + juce::String (zones) + " zones" + (msg.isNotEmpty() ? " (" + msg + ")" : ""), juce::dontSendNotification);
    };
    if (f.hasFileExtension ("sf2"))
    {
        const auto names = ms::sf2PresetNames (f);
        if (names.isEmpty()) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Load multisample", "This is not a readable SoundFont 2 file."); return; }
        if (names.size() == 1) { start (0); return; }
        juce::PopupMenu m;
        m.addSectionHeader ("Choose a preset of " + f.getFileName());
        for (int i = 0; i < names.size() && i < 400; ++i) m.addItem (i + 1, juce::String (i) + "  " + names[i].trim(), true, false);
        m.showMenuAsync (juce::PopupMenu::Options(), [start] (int r) { if (r > 0) start (r - 1); });
        return;
    }
    start (0);
}

void MainComponent::importMultisampleDialog()
{
    chooser = std::make_unique<juce::FileChooser> ("Load multisample (SFZ or SoundFont)", defaultDir (Config::get().samplePath), "*.sfz;*.sf2");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (f != juce::File()) loadMultisampleFile (f);
    });
}

void MainComponent::loadSampleFile (const juce::File& f)
{
    if (! f.existsAsFile()) return;
    if (f.hasFileExtension ("sfz;sf2")) { loadMultisampleFile (f); return; }
    Instrument in;
    if (! in.loadSource (f.getFullPathName()))
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Load sample", "Could not read " + f.getFileName());
        return;
    }
    in.name = f.getFileNameWithoutExtension();
    in.gain = 0.8f;
    const auto tempoMsg = autoTempo (in, f);
    {
        const juce::ScopedLock sl (song.lock);
        song.instruments.push_back (std::move (in));
    }
    rememberDir (Config::get().samplePath, f);
    selectInstrument ((int) song.instruments.size() - 1);
    if (tempoMsg.isNotEmpty()) statusLbl.setText (tempoMsg, juce::dontSendNotification);
}

// A loop that was just loaded: find its tempo (from the audio and its length; a tempo in the file name such as "break_128bpm.wav" settles doubts)
// and, with the option on in Configuration, make it play at the song tempo. Samples without a clear beat (hits, pads, speech) are left alone.
juce::String MainComponent::autoTempo (Instrument& in, const juce::File& f)
{
    if (in.type != Instrument::Sampler || in.sample.getNumSamples() < 64) return {};
    const auto r = detectBpm (in.sample, in.sampleRate);
    const int nb = SampleAnalysis::bpmFromName (f.getFileNameWithoutExtension());
    float bpm = r.bpm, conf = r.confidence;
    if (nb > 0 && in.sample.getNumSamples() > in.sampleRate * 1.0)
    {
        bool agree = false;
        for (double m : { 0.5, 1.0, 2.0 }) if (r.bpm > 0.0f && std::abs (r.bpm * m / nb - 1.0) < 0.05) agree = true;
        if (agree || conf < 0.5f) { bpm = (float) nb; conf = 1.0f; }
    }
    if (bpm < 20.0f || conf < 0.5f) return {};
    // a loop at half or double the song tempo: store the tempo that is nearest to the song's, so the sync stays close to normal speed
    for (float m : { 0.5f, 2.0f }) if (std::abs (std::log ((double) song.bpm / (bpm * m))) < std::abs (std::log ((double) song.bpm / bpm)) - 0.05) { bpm *= m; break; }
    in.sampleBpm = bpm;
    if (! Config::get().autoSyncBpm) return "Detected " + juce::String (bpm, 2) + " BPM (sync is off in Configuration)";
    in.bpmSync = true;
    const double ratio = Instrument::tempoRatio (bpm, song.bpm);
    return "Detected " + juce::String (bpm, 2) + " BPM, synced to the song tempo " + juce::String (song.bpm, 2) + " (speed x" + juce::String (ratio, 3) + ", pitch kept). Change it in the Sample page.";
}

// Removes instrument `row`: later instruments move up one number, every note / track / automation lane follows, notes of the removed one lose their instrument.
void MainComponent::removeInstrument (int row)
{
    if (row < 0 || row >= (int) song.instruments.size()) return;
    if (song.instruments.size() <= 1)
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Remove instrument", "The song needs at least one instrument.");
        return;
    }
    const auto name = song.instruments[(size_t) row].name;
    juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Remove instrument",
        "Remove instrument " + juce::String (row).paddedLeft ('0', 2) + " (" + name + ")?\n\nNotes that use it lose their instrument number, and the instruments after it move up by one. This cannot be undone.",
        "Remove", "Cancel", this, juce::ModalCallbackFunction::create ([this, row] (int r)
    {
        if (r != 1) return;
        removeInstrumentNow (row);
    }));
}

void MainComponent::removeInstrumentNow (int row)
{
    {
        if (row < 0 || row >= (int) song.instruments.size() || song.instruments.size() <= 1) return;
        engine.stop();
        if (auto* old = engine.getInstrumentPlugin (row)) plugins.closeEditor (old);
        {
            const juce::ScopedLock sl (song.lock);
            song.instruments.erase (song.instruments.begin() + row);
            auto fix = [row] (int& v) { if (v == row) v = kNone; else if (v > row) --v; };
            for (auto& p : song.patterns)
            {
                for (auto& c : p.cells) if (c.inst != kNone) fix (c.inst);
                for (size_t k = p.lanes.size(); k-- > 0;)
                {
                    auto& l = p.lanes[k];
                    if (l.track != kInstrumentTrack || l.param < kPluginParamBase) continue;
                    const int unit = (l.param - kPluginParamBase) / kPluginParamStride;
                    if (unit == row) p.lanes.erase (p.lanes.begin() + (long) k);
                    else if (unit > row) l.param -= kPluginParamStride;
                }
            }
            for (size_t k = song.midiMap.size(); k-- > 0;)   // the learned MIDI controls of its settings go with it, those of the later ones follow
            {
                auto& b = song.midiMap[k];
                if (b.track != kInstrumentTrack || b.param < kPluginParamBase) continue;
                const int unit = (b.param - kPluginParamBase) / kPluginParamStride;
                if (unit == row) song.midiMap.erase (song.midiMap.begin() + (long long) k); else if (unit > row) b.param -= kPluginParamStride;
            }
            for (auto& fi : song.instruments)      // frozen tracks remember which instrument each note was recorded with
                for (auto& m : fi.freezeMap) { if (m.inst == row) m.inst = -1; else if (m.inst > row) --m.inst; }
            for (auto& t : song.tracks)
            {
                if (t.inst == row) t.inst = -1; else if (t.inst > row) --t.inst;
                if (t.freezeInst == row) { t.freezeInst = -1; t.freezeHash = 0; } else if (t.freezeInst > row) --t.freezeInst;
            }
        }
        engine.removeInstrumentSlot (row);
        const int sel = juce::jlimit (0, (int) song.instruments.size() - 1, row);
        grid.clampCursor(); grid.clearUndo();                 // (the pattern undo history refers to the old numbers)
        if (! trackUndo.empty() || ! trackRedo.empty()) { trackUndo.clear(); trackRedo.clear(); laneView.clearUndo(); sessionView.clearUndo(); mixUndo.reset (song); undoorder::clear(); }   // (so do the tracks that were deleted)
        selectInstrument (sel);
        instList.refresh (sel);
        sampleView.clearHistory();
        sampleView.setInstrument (sel);
        grid.repaint();
        pluginsChanged();
        updateFrozenFlags();
        statusLbl.setText ("Instrument removed", juce::dontSendNotification);
    }
}

// The song's notepad: free text that is saved in the song file.
class NotesPanel : public juce::Component
{
public:
    explicit NotesPanel (Song& s) : song (s)
    {
        ed.setMultiLine (true, true);
        ed.setReturnKeyStartsNewLine (true);
        ed.setTabKeyUsedAsCharacter (true);
        ed.setScrollbarsShown (true);
        ed.setFont (uiFont (14.0f));
        ed.setTextToShowWhenEmpty ("Notes for this song: ideas, to-do, lyrics, credits...  (saved in the song file)", juce::Colours::grey);
        { const juce::ScopedLock sl (song.lock); ed.setText (song.notes, false); }
        ed.onTextChange = [this] { const juce::ScopedLock sl (song.lock); song.notes = ed.getText(); };
        addAndMakeVisible (ed);
        setSize (480, 420);
    }
    void resized() override { ed.setBounds (getLocalBounds().reduced (8)); }
    void paint (juce::Graphics& g) override { g.fillAll (Config::get().theme().card); }
    void focusNow() { ed.grabKeyboardFocus(); }
    // The notes changed from outside (loaded a song, a co-op peer edited them): show them, unless the user is typing right now.
    void sync()
    {
        juce::String t; { const juce::ScopedLock sl (song.lock); t = song.notes; }
        if (! ed.hasKeyboardFocus (true) && ed.getText() != t) ed.setText (t, false);
    }
private:
    Song& song;
    juce::TextEditor ed;
};

void MainComponent::syncNotes()
{
    if (notesWin != nullptr) if (auto* np = dynamic_cast<NotesPanel*> (notesWin->getContentComponent())) np->sync();
}

void MainComponent::showNotes()
{
    if (notesWin != nullptr) { notesWin->setVisible (true); notesWin->toFront (true); return; }
    auto* p = new NotesPanel (song);
    openToolWindow (notesWin, p, "Song notes", true);
    p->focusNow();
}

// The takes of the recording window go onto a track: the chosen one plays, the others go along to choose from (0.3.266)
void MainComponent::putTakes (const std::vector<RecTake>& takes, int chosen, int track, int slot, int row, float bpm)
{
    if (slot >= (int) song.order.size() || chosen < 0 || chosen >= (int) takes.size() || track >= song.numTracks) return;
    const int at = takes[(size_t) chosen].row >= 0 ? takes[(size_t) chosen].row : row;
    const double spr = song.secondsPerRow();
    std::vector<ClipTake> ct; int pick = -1;
    for (size_t i = 0; i < takes.size(); ++i)
    {
        const auto& t = takes[i];
        auto a = ClipAudio::make (t.name, RecordPanel::bufferOf (t), t.rate);
        if (a == nullptr) continue;
        if ((int) i == chosen) pick = (int) ct.size();
        ct.push_back ({ a, t.lead + (t.row >= 0 ? (at - t.row) * spr : 0.0) });   // (a take that was recorded from another row: the second where this row is)
    }
    if (pick < 0) return;
    const auto name = ct[(size_t) pick].src->name; const int n = (int) ct.size();
    laneView.addTakes (std::move (ct), pick, takes[(size_t) chosen].length, track, slot, at, takes[(size_t) chosen].row >= 0 ? bpm : 0.0f);
    statusLbl.setText ("Put " + name + " on " + trackTitle (song, track) + (n > 1 ? ", with " + juce::String (n - 1) + (n == 2 ? " other take" : " other takes") + " to choose from (right-click the clip)." : juce::String (". It is kept in the song.")), juce::dontSendNotification);
}

// (0.3.264) Records onto a track: the song plays from that place, the take becomes an audio clip there
void MainComponent::recordOntoTrack (int track, int slot, int row)
{
    if (recWin != nullptr) { recWin->toFront (true); return; }
    voiceWin.reset();
    track = song.leaderOf (track);
    RecordPanel::WithSong ws;
    auto bpm = std::make_shared<float> (0.0f);   // the tempo the takes were played to (0: it moves during the song, so they keep their own speed)
    ws.play = [this, track, slot, row, bpm] (int bars, bool repeat)
    {
        bool moves = false;
        for (const auto& pt : song.patterns) for (const auto& l : pt.lanes) moves = moves || (l.track == -1 && l.param == kTempoParam);
        for (const auto& r : song.mods) moves = moves || (r.dstTrack == -1 && r.param == kTempoParam);
        *bpm = moves ? 0.0f : song.bpm;
        engine.stop(); engine.muteClips = track; engine.loopPattern = repeat;
        engine.playCounted (slot, repeat ? 0 : row, bars);
    };
    ws.stop = [this] { engine.stop(); engine.loopPattern = false; engine.muteClips = -1; };
    ws.played = [this] { return engine.isPlaying() ? engine.samplesPlayed() : (juce::int64) 0; };
    ws.late = [this] { return engine.pdcLatency(); };
    ws.rounds = [this] { return engine.roundStarts(); };
    ws.row = [row] (bool repeat) { return repeat ? 0 : row; };
    for (const auto& pt : song.patterns) for (const auto& k : pt.clips) k.eachSound ([&] (const std::shared_ptr<const ClipAudio>& s) { if (s->name.startsWith ("Take ")) ws.firstNumber = juce::jmax (ws.firstNumber, s->name.substring (5).getIntValue() + 1); });
    auto* p = new RecordPanel (deviceManager, ws);
    auto closeWin = [this] { juce::MessageManager::callAsync ([this] { recWin.reset(); }); };
    p->onClose = closeWin;
    p->onUse = [this, p, track, slot, row, bpm, closeWin] (juce::AudioBuffer<float>&, double)
    {
        putTakes (p->takes(), p->chosenTake(), track, slot, row, *bpm);
        closeWin();
    };
    openToolWindow (recWin, p, "Record onto " + trackTitle (song, track));
}

// Opens the recording window. created: first adds an empty sampler instrument to record into (removed again when nothing is recorded).
void MainComponent::recordInto (int inst, bool created)
{
    if (created)
    {
        Instrument in;
        in.type = Instrument::Sampler; in.name = "Recording"; in.gain = 0.8f;
        {
            const juce::ScopedLock sl (song.lock);
            song.instruments.push_back (std::move (in));
            inst = (int) song.instruments.size() - 1;
        }
        selectInstrument (inst);
    }
    if (inst < 0 || inst >= (int) song.instruments.size() || song.instruments[(size_t) inst].type != Instrument::Sampler)
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Record", "Select a sampler instrument first (or use Instrument > Record audio into a new instrument).");
        return;
    }
    const int count = (int) song.instruments.size();
    voiceWin.reset();
    auto* p = new RecordPanel (deviceManager);
    auto closeWin = [this, created, inst, count]
    {
        juce::MessageManager::callAsync ([this, created, inst, count]
        {
            recWin.reset();
            if (created && (int) song.instruments.size() == count && inst == count - 1 && song.instruments[(size_t) inst].sample.getNumSamples() == 0)
            {
                { const juce::ScopedLock sl (song.lock); song.instruments.pop_back(); }
                selectInstrument (juce::jmax (0, (int) song.instruments.size() - 1));
            }
        });
    };
    p->onClose = closeWin;
    p->onUse = [this, inst, closeWin] (juce::AudioBuffer<float>& b, double rate)
    {
        if (inst >= (int) song.instruments.size()) return;
        auto dir = sampleView.sampleFolder ? sampleView.sampleFolder() : juce::File();
        dir.createDirectory();
        const auto nm = song.instruments[(size_t) inst].name.trim();
        const auto base = juce::String::formatted ("%02d ", inst) + juce::File::createLegalFileName (nm.isEmpty() ? juce::String ("Recording") : nm);
        auto f = dir.getChildFile (base + ".wav");
        for (int n = 2; f.exists() && n < 1000; ++n) f = dir.getChildFile (base + " " + juce::String (n) + ".wav");   // never overwrite a file
        bool saved = false;
        if (dir.isDirectory() && ! f.exists())
            if (auto fos = std::unique_ptr<juce::FileOutputStream> (f.createOutputStream()))
            {
                juce::WavAudioFormat wav;
                if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (fos.get(), rate, (unsigned) b.getNumChannels(), 24, {}, 0)))
                {
                    fos.release();
                    saved = w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
                }
            }
        sampleView.setInstrument (inst);
        sampleView.snapshot();      // Undo in the sample editor brings the previous sample back
        {
            const juce::ScopedLock sl (song.lock);
            auto& in = song.instruments[(size_t) inst];
            in.sample = b; in.sampleRate = rate; in.loopStart = in.loopEnd = 0; in.slices.clear();
            if (saved) { in.source = f.getFullPathName(); in.sampleEdited = false; }
            else in.sampleEdited = true;                    // keep the audio inside the song when the file could not be written
        }
        sampleView.setInstrument (inst);
        selectInstrument (inst);
        if (! saved) juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Record", "The WAV file could not be written to " + dir.getFullPathName() + ", so the recording is only kept inside the song.");
        statusLbl.setText (saved ? "Recorded to " + f.getFileName() : juce::String ("Recorded (kept in the song)"), juce::dontSendNotification);
        closeWin();
    };
    openToolWindow (recWin, p, "Record audio");
}

void MainComponent::updateTitle()
{
    if (auto* top = getTopLevelComponent())
        top->setName ("M-Track3r - " + song.title + (currentFile != juce::File() ? "  [" + currentFile.getFileName() + "]" : "")
                      + (coop.getRole() == CoopSession::Role::Host ? "  [co-op: hosting, " + juce::String (coop.numLinks()) + " guest(s)]"
                         : coop.getRole() == CoopSession::Role::Guest ? "  [co-op: guest]" : ""));
}

void MainComponent::loadDemo (int which)
{
    engine.stop();
    { const juce::ScopedLock sl (song.lock); switch (which) { case 1: song.initFunkDemo(); break; case 2: song.initHalfPastTwoDemo(); break; case 3: song.initElectroDemo(); break;
                                                         case 4: song.initTrapDemo(); break; case 5: song.initDeepHouseDemo(); break; case 6: song.initNeuroDemo(); break; case 7: song.initVictoryDemo(); break; default: song.initDemo(); break; } }
    { const juce::ScopedLock sl (song.lock); song.hqSound = true; }
    currentFile = juce::File();
    refreshAll();
    markCleanSoon();
}

void MainComponent::newSong()
{
    confirmDiscard ([this]
    {
        engine.stop();
        { const juce::ScopedLock sl (song.lock); song.initEmpty(); song.hqSound = true; }
        applyStartupTemplate();
        currentFile = juce::File();
        MixAnalyser::log().clear();
        refreshAll();
        markCleanSoon();
    });
}

juce::Array<juce::File> MainComponent::templateFiles()
{
    auto files = Config::templateDir().findChildFiles (juce::File::findFiles, false, "*.tkr");
    files.sort();
    return files;
}

bool MainComponent::applyStartupTemplate()
{
    const auto name = Config::get().startupTemplate;
    if (name.isEmpty()) return false;
    const auto f = Config::templateDir().getChildFile (name);
    if (! f.existsAsFile()) return false;
    const juce::ScopedLock sl (song.lock);
    if (song.fromVar (juce::JSON::parse (f))) return true;
    song.initEmpty(); song.hqSound = true; // unreadable template: fall back to a blank song
    return false;
}

void MainComponent::saveStartupTemplate()
{
    auto* w = new juce::AlertWindow ("Save as startup template",
                                     "Every new song (and the next start of the app) will begin as a copy of the current song. Name the template:",
                                     juce::MessageBoxIconType::QuestionIcon, this);
    w->addTextEditor ("name", song.title.isNotEmpty() ? song.title : juce::String ("My template"));
    w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<MainComponent> sp (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([sp, w] (int r)
    {
        if (r != 1 || sp == nullptr) return;
        const auto name = juce::File::createLegalFileName (w->getTextEditorContents ("name").trim());
        if (name.isEmpty()) return;
        Config::templateDir().createDirectory();
        const auto f = Config::templateDir().getChildFile (name).withFileExtension ("tkr");
        if (! sp->writeSong (f))
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Template", "Could not write " + f.getFullPathName());
            return;
        }
        Config::get().startupTemplate = f.getFileName();
        Config::get().save();
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Template",
                                                "Saved. \"" + f.getFileNameWithoutExtension() + "\" is now the startup template (change it under File > Startup template).");
    }), true);
}

// ---- unsaved changes: the song is compared with a fingerprint taken when it was last loaded / saved / created
// (Song::fingerprint holds the song lock only for the small part: before 0.3.175 the whole song, sample audio included, was turned into text
// under the lock, and with a long recorded / edited sample the sound dropped out every 2 minutes when the autosave looked.)
static juce::int64 songFingerprint (Song& s) { return s.fingerprint(); }

bool MainComponent::isDirty() { return cleanSet && songFingerprint (song) != cleanHash; }
void MainComponent::markClean() { cleanHash = songFingerprint (song); cleanSet = true; updateTitle(); }

void MainComponent::markCleanSoon() // refreshAll and plug-in loading may still touch the song for a moment
{
    markClean();
    history.reset (song);
    mixUndo.reset (song); undoorder::clear(); trackUndo.clear(); trackRedo.clear();
    if (visuals != nullptr) visuals->getDirector().newSong();   // (another song: its looks are not steps back for this one)
    juce::Component::SafePointer<MainComponent> sp (this);
    juce::Timer::callAfterDelay (700, [sp] { if (sp != nullptr) sp->markClean(); });
}

// ---- autosave: every 2 minutes, when the song changed, a copy goes to %APPDATA%\TrackerDAW\recovery. A normal close or a save removes it,
// so a copy that is still there at the next start means the app was cut off (crash, power loss) and it is offered back.
juce::File MainComponent::recoveryDir() const
{
    // one folder per copy of the program (Instance.h): a second copy, a test, an export or a screenshot run must not offer, remove or replace
    // the recovery file of the copy that is in use (a dev run: recovery-dev)
    return instance::dataDir().getChildFile ("recovery" + instance::suffix());
}

void MainComponent::clearRecovery()
{
    recoveryDir().getChildFile ("autosave.tkr").deleteFile();
    recoveryDir().getChildFile ("autosave.txt").deleteFile();
    lastAutosaveHash = 0;
}

void MainComponent::moveTempSamples (const juce::File& songFile)
{
    const auto tmp = Config::tempSampleDir();
    const auto dest = songFile.getParentDirectory().getChildFile (juce::File::createLegalFileName (songFile.getFileNameWithoutExtension()) + " samples");
    for (auto& in : song.instruments)
    {
        if (in.source.isEmpty() || in.source.startsWith ("builtin:")) continue;
        const juce::File src (in.source);
        if (! src.isAChildOf (tmp) || ! src.existsAsFile()) continue;
        dest.createDirectory();
        auto t = dest.getChildFile (src.getFileName());
        for (int n = 2; t.existsAsFile() && t.getSize() != src.getSize() && n < 1000; ++n)   // another file of that name: never overwrite it
            t = dest.getChildFile (src.getFileNameWithoutExtension() + " " + juce::String (n) + src.getFileExtension());
        if (! t.existsAsFile() && ! src.copyFileTo (t)) { Diag::note ("could not copy " + src.getFullPathName() + " to " + t.getFullPathName()); continue; }
        const juce::ScopedLock sl (song.lock);
        in.source = t.getFullPathName();
    }
}

void MainComponent::autosaveTick()
{
    lastAutosaveMs = juce::Time::getMillisecondCounterHiRes();
    if (! Config::get().autosave || ! cleanSet) return;
    const auto fp = songFingerprint (song);
    if (fp == cleanHash) { if (lastAutosaveHash != 0) clearRecovery(); return; }   // nothing unsaved
    if (fp == lastAutosaveHash) return;                                             // nothing new since the last autosave
    const auto dir = recoveryDir();
    dir.createDirectory();
    if (! writeSong (dir.getChildFile ("autosave.tkr"))) { Diag::note ("autosave: could not write " + dir.getFullPathName()); return; }
    dir.getChildFile ("autosave.txt").replaceWithText (currentFile.getFullPathName() + "\n" + song.title + "\n" + juce::Time::getCurrentTime().toString (true, true));
    lastAutosaveHash = fp;
}

void MainComponent::offerRecovery()
{
    const auto f = recoveryDir().getChildFile ("autosave.tkr"), meta = recoveryDir().getChildFile ("autosave.txt");
    if (! f.existsAsFile()) return;
    juce::StringArray m; m.addLines (meta.loadFileAsString());
    const juce::File orig (m.size() > 0 ? m[0] : juce::String());
    const juce::String title = m.size() > 1 && m[1].isNotEmpty() ? m[1] : juce::String ("an unsaved song");
    const juce::String when = m.size() > 2 ? m[2] : f.getLastModificationTime().toString (true, true);
    juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsYesNoCancel (juce::MessageBoxIconType::QuestionIcon, "Restore your work?",
        "M-Track3r was not closed normally last time. An autosaved copy of \"" + title + "\" from " + when + " is still here.\n\nRestore it? (It opens as unsaved changes; saving puts it back in "
        + (orig != juce::File() ? orig.getFileName() : juce::String ("a file of your choice")) + ".)", "Restore", "Discard it", {}, this),
        [sp = juce::Component::SafePointer<MainComponent> (this), f, orig] (int r)
    {
        if (sp == nullptr) return;
        if (r != 1) { sp->clearRecovery(); return; }
        sp->loadFile (f);
        sp->currentFile = orig.existsAsFile() || orig.getParentDirectory().isDirectory() ? orig : juce::File();
        juce::Timer::callAfterDelay (1000, [sp]   // loading marks everything as saved; the recovered song is not
        {
            if (sp == nullptr) return;
            sp->cleanHash = songFingerprint (sp->song) ^ 1;
            sp->updateTitle();
        });
    });
}

void MainComponent::confirmDiscard (std::function<void()> proceed)
{
    if (! isDirty()) { proceed(); return; }
    const juce::String name = currentFile != juce::File() ? currentFile.getFileName() : song.title;
    juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsYesNoCancel (juce::MessageBoxIconType::QuestionIcon, "Unsaved changes",
                                                                                   "Save the changes to \"" + name + "\" first?", "Save", "Don't save", "Cancel", this),
                                  [this, proceed] (int r)
    {
        if (r == 1) saveSong (false, proceed);
        else if (r == 2) proceed();
    });
}

void MainComponent::requestQuit()
{
    confirmDiscard ([] { juce::JUCEApplication::getInstance()->quit(); });
}

bool MainComponent::writeSong (const juce::File& f)
{
    capturePluginState();
    const juce::var v = song.toVarForFile();   // (the lock is held only for the small part, not while the sample audio is encoded)
    return f.replaceWithText (juce::JSON::toString (v));
}

void MainComponent::saveSong (bool saveAs, std::function<void()> then)
{
    auto write = [this, then] (juce::File f)
    {
        f = f.withFileExtension ("tkr");
        moveTempSamples (f);
        if (! writeSong (f))
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Save", "Could not write " + f.getFullPathName());
            return;
        }
        currentFile = f;
        rememberDir (Config::get().songPath, f);
        addRecent (f);
        markClean();
        clearRecovery();   // the saved file is now newer than the autosave
        if (then) then();
    };
    if (! saveAs && currentFile != juce::File()) { write (currentFile); return; }

    chooser = std::make_unique<juce::FileChooser> ("Save song", defaultDir (Config::get().songPath).getChildFile (song.title + ".tkr"), "*.tkr");
    int flags = juce::FileBrowserComponent::saveMode;
    if (Config::get().confirmOverwrite) flags |= juce::FileBrowserComponent::warnAboutOverwriting;
    chooser->launchAsync (flags, [write] (const juce::FileChooser& fc)
    {
        if (fc.getResult() != juce::File()) write (fc.getResult());
    });
}

void MainComponent::openSong()
{
    confirmDiscard ([this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Open song", defaultDir (Config::get().songPath), "*.tkr;*.xrns;*.mt2;*.mod;*.xm;*.it;mod.*");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
        {
            if (fc.getResult().existsAsFile()) { rememberDir (Config::get().songPath, fc.getResult()); loadFile (fc.getResult()); }
        });
    });
}

void MainComponent::addRecent (const juce::File& f, bool evenInTest)
{
    if (! evenInTest && instance::slot() < 0) return;   // (a dev run leaves the list alone)
    if (f == juce::File() || f.isAChildOf (juce::File::getSpecialLocation (juce::File::tempDirectory))) return;
    auto& l = Config::get().recent;
    const auto path = f.getFullPathName();
    for (int i = l.size(); --i >= 0;) if (juce::File (l[i]) == f) l.remove (i);
    l.insert (0, path);
    while (l.size() > Config::kMaxRecent) l.remove (l.size() - 1);
    if (! evenInTest) Config::get().save();
}

void MainComponent::openRecent (int index)
{
    if (index < 0 || index >= Config::get().recent.size()) return;
    const juce::File f (Config::get().recent[index]);
    if (! f.existsAsFile())
    {
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Open recent", "This song is not there any more:\n" + f.getFullPathName() + "\n\nTake it out of the list?", "Take it out", "Keep it", nullptr,
            juce::ModalCallbackFunction::create ([path = f.getFullPathName()] (int r) { if (r == 1) { Config::get().recent.removeString (path); Config::get().save(); } }));
        return;
    }
    confirmDiscard ([this, f] { rememberDir (Config::get().songPath, f); loadFile (f); });
}

// Asks GitHub for the number of the newest release (UpdateCheck.h). By itself only when the weekly check is switched on; then it keeps quiet unless there is something newer.
void MainComponent::askVersion (bool byUser)
{
    auto& cfg = Config::get();
    if (! UpdateCheck::canAsk) { if (byUser) juce::URL (UpdateCheck::releasePage()).launchInDefaultBrowser(); return; }
    if (! byUser && (instance::slot() < 0 || ! cfg.checkVersion || juce::Time::currentTimeMillis() - cfg.versionAsked < (juce::int64) 7 * 24 * 3600 * 1000)) return;
    if (versionCheck == nullptr) versionCheck = std::make_unique<UpdateCheck>();
    if (versionCheck->busy()) return;
    if (byUser) statusLbl.setText ("Asking GitHub for the newest version...", juce::dontSendNotification);
    versionCheck->ask ([sp = juce::Component::SafePointer<MainComponent> (this), byUser] (UpdateCheck::Result r)
    {
        if (sp == nullptr) return;
        auto& c = Config::get(); const juce::String mine (JUCE_APPLICATION_VERSION_STRING);
        if (r.status != 0) { c.versionAsked = juce::Time::currentTimeMillis(); c.save(); }
        if (byUser) sp->statusLbl.setText ("Ready", juce::dontSendNotification);
        const bool newer = r.reached && UpdateCheck::newer (r.version, mine);
        if (newer && (byUser || r.version != c.versionSkip))
        {
            auto* w = new juce::AlertWindow ("A new version", "M-Track3r " + r.version + " is there. You have " + mine + ".", juce::MessageBoxIconType::InfoIcon);
            w->addButton ("Show the download page", 1); w->addButton ("Later", 0, juce::KeyPress (juce::KeyPress::escapeKey)); w->addButton ("Skip this version", 2);
            w->enterModalState (true, juce::ModalCallbackFunction::create ([r] (int b)
            {
                if (b == 1) juce::URL (r.page).launchInDefaultBrowser();
                else if (b == 2) { Config::get().versionSkip = r.version; Config::get().save(); }
            }), true);
            return;
        }
        if (! byUser) return;
        if (r.reached) juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Check for a new version", "You have the newest version (" + mine + ").");
        else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Check for a new version", (r.status == 0 ? juce::String ("GitHub could not be reached. Is this computer online?") : juce::String ("There is no public release to compare with yet (GitHub answered ") + juce::String (r.status) + ").") + "\n\nYou have version " + mine + ".");
    });
}

void MainComponent::loadFile (const juce::File& f)
{
    engine.stop();
    bool ok;
    juce::String err = "Not a valid song file: " + f.getFileName();
    const auto ext = f.getFileExtension().toLowerCase();
    const bool module = ext != ".tkr" && isModuleFile (f);   // (0.3.267: .mod, .xm, .it)
    const bool imported = ext == ".xrns" || ext == ".mt2" || module;
    ImportReport report;
    {
        const TrustedShare share (f);   // (network paths in the file only on the server the file itself is on)
        const juce::ScopedLock sl (song.lock);
        if (ext == ".xrns") ok = importRenoise (f, song, err);
        else if (ext == ".mt2") ok = importMadTracker (f, song, err);
        else if (module) ok = importModule (f, song, err, &report);
        else ok = song.fromVar (juce::JSON::parse (f));
        if (ok && imported) song.hqSound = true;   // (0.3.264: an imported song is a new one here)
    }
    if (! ok)
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Open", err);
        return;
    }
    currentFile = imported ? juce::File() : f; // an import is saved as a new .tkr
    addRecent (f);
    refreshAll();
    markCleanSoon();
    if (Config::get().playAfterLoad) playSong();
    else if (engine.isPlaying()) engine.stop();   // opening a song never starts it unless "Play after loading" is on
    juce::Logger::writeToLog ("Opened " + f.getFullPathName() + (engine.isPlaying() ? " (playing)" : " (stopped)"));
    lastImport = std::move (report); lastImportName = f.getFileName();
    if (module)   // what a module has that a song here cannot say: in the status line, in the trouble log, and in full under Module > Import report
    {
        const auto l = lastImport.lines();
        statusLbl.setText (lastImport.kind + " opened" + (l.isEmpty() ? juce::String (": everything came along") : ". " + juce::String (l.size()) + (l.size() == 1 ? " thing" : " things") + " could not come along as it was: see Module > Import report"), juce::dontSendNotification);
        for (const auto& x : l) juce::Logger::writeToLog ("Import of " + lastImportName + ": " + x);
    }
    {
        // samples / multisamples the song names on another computer of the network were not opened (see pathMayBeOpened)
        juce::StringArray blocked;
        const TrustedShare share (f);
        const juce::ScopedLock sl (song.lock);
        auto add = [&] (const juce::String& p) { const auto s = networkServer (p); blocked.addIfNotAlreadyThere (s.isNotEmpty() ? s : p); };
        for (const auto& in : song.instruments)
        {
            if (in.source.isNotEmpty() && in.sample.getNumSamples() == 0 && ! pathMayBeOpened (in.source)) add (in.source);
            if (in.zonesSource.isNotEmpty() && in.zones == nullptr && ! pathMayBeOpened (in.zonesSource)) add (in.zonesSource);
        }
        if (! blocked.isEmpty())
        {
            const auto msg = "Not opened: samples this song keeps on another computer (" + blocked.joinIntoString (", ") + "). Open the song from that computer's share, or copy the samples here.";
            statusLbl.setText (msg, juce::dontSendNotification);
            juce::Logger::writeToLog (msg);
        }
    }
}

void MainComponent::showImportReport()
{
    const auto l = lastImport.lines();
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Import report", lastImportName + ", " + lastImport.kind + "\n\n"
        + (l.isEmpty() ? juce::String ("Everything in this module came along.") : "Not, or not quite, as it was in the module:\n\n- " + l.joinIntoString ("\n- ")), {}, this);
}

MainComponent::ExportOptions MainComponent::exportOptionsFromConfig()
{
    auto& c = Config::get();
    ExportOptions o;
    o.format = c.exportFormat; o.bits = c.exportBits; o.rate = c.exportRate; o.kbps = c.exportKbps; o.dither = c.exportDither;
    return o;
}

bool MainComponent::renderToFile (const juce::File& target, juce::String& msg, const ExportOptions& opt, bool seamless)
{
    const bool mp3 = opt.format == 1;
    const double sr = mp3 ? (opt.rate == 48000 ? 48000.0 : 44100.0) : (double) opt.rate; // MP3 only does 44.1 / 48 kHz
    engine.stop();
    deviceManager.removeAudioCallback (&diag);
    deviceManager.removeAudioCallback (&player);
    bool ok = false;
    {
        auto offHeap = std::make_unique<Engine> (song); // big: keep it off the stack
        Engine& off = *offHeap;
        off.prepareToPlay (512, sr);
        off.endOnWrap = true;
        off.softClip = Config::get().softClip; off.outMode = Config::get().outMode; off.dcFilter = Config::get().dcFilter;
        off.copyFrozenFrom (engine);   // what you hear (frozen tracks included) is what gets exported
        off.swapPlugins (engine);
        struct Giveback { Engine& off; Engine& live; ~Giveback() { off.swapPlugins (live); } } giveback { off, engine };
        off.play (0, 0);

        target.deleteFile();
        std::unique_ptr<juce::FileOutputStream> stream;
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> writer;
        Mp3Writer mp3Writer;
        juce::String openErr;
        bool opened = false;
        if (mp3)
            opened = mp3Writer.open (target, (int) sr, opt.kbps, openErr);
        else
        {
            stream = target.createOutputStream();
            if (stream != nullptr)
                writer.reset (wav.createWriterFor (stream.get(), sr, 2, opt.bits, {}, 0)); // 32 = floating point
            opened = writer != nullptr;
            if (opened) stream.release(); // owned by the writer now
        }
        if (! opened)
            msg = openErr.isNotEmpty() ? openErr : "Could not create " + target.getFullPathName();
        else
        {
            juce::AudioBuffer<float> buf (2, 512);
            juce::int64 samples = 0, tail = 0;
            const juce::int64 maxSamples = (juce::int64) sr * 60 * 30;
            juce::Random noise (1234);
            const bool ditherWav = opt.dither && opt.bits == 16;
            // a seamless loop is kept in memory until the tail is known; everything else streams straight into the file
            std::vector<float> keepL, keepR;
            auto emit = [&] (juce::AudioBuffer<float>& b, int n)
            {
                if (mp3)
                    mp3Writer.write (b.getReadPointer (0), b.getReadPointer (1), n, opt.dither);
                else
                {
                    if (ditherWav) // triangular dither at +-1 LSB hides the rounding distortion of the 16 bit conversion
                        for (int c = 0; c < 2; ++c)
                            for (int i = 0; i < n; ++i)
                                b.setSample (c, i, b.getSample (c, i) + (noise.nextFloat() - noise.nextFloat()) / 32768.0f);
                    writer->writeFromAudioSampleBuffer (b, 0, n);
                }
            };
            const juce::int64 keepMax = (juce::int64) sr * 60 * 10;   // a loop longer than 10 minutes is not a loop
            juce::int64 leadLeft = -1;
            while (samples < (seamless ? juce::jmin (maxSamples, keepMax) : maxSamples))
            {
                buf.clear();
                juce::AudioSourceChannelInfo info (&buf, 0, 512);
                off.getNextAudioBlock (info);
                if (leadLeft < 0) leadLeft = off.pdcLatency();   // plug-in delay compensation: the song is this many samples late at the output; the file starts at the song
                const int from = (int) juce::jmin<juce::int64> (512, leadLeft); leadLeft -= from;
                const int keepN = 512 - from;
                if (from > 0) for (int c = 0; c < 2; ++c) for (int i = 0; i < keepN; ++i) buf.setSample (c, i, buf.getSample (c, i + from));
                if (keepN > 0)
                {
                    if (seamless) { keepL.insert (keepL.end(), buf.getReadPointer (0), buf.getReadPointer (0) + keepN); keepR.insert (keepR.end(), buf.getReadPointer (1), buf.getReadPointer (1) + keepN); }
                    else emit (buf, keepN);
                }
                samples += 512;
                if (! off.isPlaying() && (tail += 512) >= (juce::int64) (sr * 3)) break;
            }
            if (seamless)
            {
                // the song ended exactly at getPlayedSamples(); what rings on after that (reverb, delays, release) is added to the
                // start, so playing the file in a loop has no gap and no click
                const auto len = juce::jmin ((juce::int64) keepL.size(), off.getPlayedSamples());
                const auto extra = (juce::int64) keepL.size() - len;
                for (juce::int64 i = 0; i < extra && i < len; ++i) { keepL[(size_t) i] += keepL[(size_t) (len + i)]; keepR[(size_t) i] += keepR[(size_t) (len + i)]; }
                for (juce::int64 pos = 0; pos < len; pos += 512)
                {
                    const int n = (int) juce::jmin ((juce::int64) 512, len - pos);
                    buf.clear();
                    for (int i = 0; i < n; ++i) { buf.setSample (0, i, keepL[(size_t) (pos + i)]); buf.setSample (1, i, keepR[(size_t) (pos + i)]); }
                    emit (buf, n);
                }
                samples = len;
            }
            writer.reset();
            const bool closedOk = mp3Writer.close();
            if (mp3 && ! closedOk) msg = "The MP3 file could not be finished";
            else
            msg = "Exported " + juce::String (samples / sr, 1) + " s to " + target.getFileName()
                  + (mp3 ? " (MP3 " + juce::String (opt.kbps) + " kbps, " : " (WAV " + juce::String (opt.bits) + (opt.bits == 32 ? "-bit float, " : "-bit, "))
                  + juce::String (sr / 1000.0, 1) + " kHz)";
            if (juce::SystemStats::getEnvironmentVariable ("TRACKER_DEV", {}).isNotEmpty())
                target.withFileExtension ("transport.txt").replaceWithText ("time queries " + juce::String (hostTimeQueries.load()) + " bpm " + juce::String (hostTransport.bpm.load()) + " ppq " + juce::String (hostTransport.ppq.load()));
            ok = true;
        }
    }
    deviceManager.addAudioCallback (&player);
    deviceManager.addAudioCallback (&diag);   // trouble log (silent)
    return ok;
}

// The video export of the Visual synth: the song played offline (48 kHz) from `fromOrder` while `keep` says so, with where the song was at every block
bool MainComponent::renderForVideo (int fromOrder, std::function<bool (int, int, double)> keep, bool tail, VisExportAudio& out, juce::String& msg)
{
    const double sr = 48000.0;
    engine.stop();
    deviceManager.removeAudioCallback (&diag);
    deviceManager.removeAudioCallback (&player);
    bool ok = false;
    {
        auto offHeap = std::make_unique<Engine> (song); // big: keep it off the stack
        Engine& off = *offHeap;
        off.prepareToPlay (VisExportAudio::kBlock, sr);
        off.endOnWrap = true;
        off.softClip = Config::get().softClip; off.outMode = Config::get().outMode; off.dcFilter = Config::get().dcFilter;
        off.copyFrozenFrom (engine);
        off.swapPlugins (engine);
        struct Giveback { Engine& off; Engine& live; ~Giveback() { off.swapPlugins (live); } } giveback { off, engine };
        off.play (juce::jmax (0, fromOrder), 0);
        out = VisExportAudio {};
        out.sampleRate = sr;
        constexpr int n = VisExportAudio::kBlock;
        juce::AudioBuffer<float> buf (2, n);
        const juce::int64 maxSamples = (juce::int64) sr * 60 * 30;
        juce::int64 samples = 0, tailN = 0;
        int leadLeft = -1;
        while (samples < maxSamples)
        {
            buf.clear();
            juce::AudioSourceChannelInfo info (&buf, 0, n);
            off.getNextAudioBlock (info);
            if (leadLeft < 0) { leadLeft = off.pdcLatency(); out.lead = leadLeft; }   // plug-in delay: the song is this many samples late at the output
            Engine::PlayPos pp;
            const bool playing = off.isPlaying() && off.readPlayPos (pp);
            if (playing && keep != nullptr && ! keep (pp.order, pp.row, pp.frac)) break;   // the part is over
            VisExportAudio::Pos p;
            p.playing = playing;
            if (playing) { p.order = pp.order; p.row = pp.row; p.frac = pp.frac; }
            for (int t = 0; t < kMaxTracks; ++t) p.tracks[(size_t) t] = off.getTrackLevel (t);
            out.blocks.push_back (p);
            const int from = juce::jmin (n, leadLeft); leadLeft -= from;
            out.l.insert (out.l.end(), buf.getReadPointer (0) + from, buf.getReadPointer (0) + n);
            out.r.insert (out.r.end(), buf.getReadPointer (1) + from, buf.getReadPointer (1) + n);
            samples += n;
            if (! off.isPlaying() && (! tail || (tailN += n) >= (juce::int64) (sr * 3))) break;
        }
        ok = ! out.l.empty();
        if (! ok) msg = "The song gave no sound";
        if (ok && promoAudioHook) promoAudioHook (out);   // (dev: the promo film's own music)
    }
    deviceManager.addAudioCallback (&player);
    deviceManager.addAudioCallback (&diag);   // trouble log (silent)
    return ok;
}

//==============================================================================
// VST3 hosting
juce::String MainComponent::descToXml (const juce::PluginDescription& d)
{
    if (auto xml = d.createXml()) return xml->toString (juce::XmlElement::TextFormat().singleLine());
    return {};
}

void MainComponent::pluginsChanged()
{
    instList.repaint();
    instList.refreshPlugins();
    mixer.refresh();
    if (viewShown (View::Auto)) autoView.refresh();
    if (rackWin != nullptr) rackWin->refreshAll();
}

void MainComponent::addPluginInstrument (int assignTrack)
{
    launchPluginPicker (plugins, true, [this, assignTrack] (const juce::PluginDescription& d)
    {
        plugins.createInstance (d, [this, d, assignTrack] (std::unique_ptr<juce::AudioPluginInstance> p, const juce::String& err)
        {
            if (p == nullptr)
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Plug-in", "Could not load " + d.name + ":\n" + err);
                return;
            }
            int idx;
            {
                const juce::ScopedLock sl (song.lock);
                if ((int) song.instruments.size() >= kMaxInstruments) return;
                Instrument in;
                in.type = Instrument::Plugin;
                in.name = d.name;
                in.plugin.desc = descToXml (d);
                in.plugin.name = d.name;
                song.instruments.push_back (std::move (in));
                idx = (int) song.instruments.size() - 1;
                if (assignTrack >= 0 && assignTrack < song.numTracks) song.tracks[song.leaderOf (assignTrack)].inst = idx;
            }
            auto* raw = p.get();
            engine.setInstrumentPlugin (idx, std::move (p));
            selectInstrument (idx);
            grid.repaint();
            pluginsChanged();
            plugins.showEditor (raw, d.name, trackBarFor (raw));
        });
    });
}

// A new ext.Hardware instrument: the notes go out of a MIDI port. Its editor opens at once to choose the port.
void MainComponent::addHardwareInstrument()
{
    int idx;
    {
        const juce::ScopedLock sl (song.lock);
        if ((int) song.instruments.size() >= kMaxInstruments) return;
        Instrument in;
        in.type = Instrument::Hardware;
        in.name = "ext.Hardware";
        song.instruments.push_back (std::move (in));
        idx = (int) song.instruments.size() - 1;
        if (grid.cursorTrack >= 0 && grid.cursorTrack < song.numTracks) song.tracks[song.leaderOf (grid.cursorTrack)].inst = idx;
    }
    selectInstrument (idx);
    grid.repaint();
    pluginsChanged();
    openHardwareEditor (idx);
}

void MainComponent::openHardwareEditor (int inst)
{
    if (inst < 0 || inst >= (int) song.instruments.size() || song.instruments[(size_t) inst].type != Instrument::Hardware) return;
    hwWin.reset();
    auto* panel = new HardwarePanel (song, engine, hwMidi, deviceManager, inst);
    panel->onChanged = [this] { instList.repaint(); };
    panel->onAudioSetup = [this] { saveAudioState(); };
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (panel);
    o.dialogTitle = "ext.Hardware  -  " + song.instruments[(size_t) inst].name;
    o.componentToCentreAround = this;
    o.dialogBackgroundColour = Config::get().theme().card;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    hwWin.reset (floatwin::floatWin (o.create()));
    hwWin->setVisible (true);
    hwWin->toFront (true);
}

// The callbacks of the Track bar: found again by the plug-in each time, so the bar keeps working when instruments above it are removed (the list is renumbered).
PluginTrackBarSpec MainComponent::trackBarFor (juce::AudioProcessor* p)
{
    auto instOf = [this, p]
    {
        for (int i = 0; i < (int) song.instruments.size() && i < kMaxInstruments; ++i) if (engine.getInstrumentPlugin (i) == p) return i;
        return -1;
    };
    PluginTrackBarSpec s;
    s.tracks = [this] { return barTrackList(); };
    s.get = [this, instOf] { const int i = instOf(); return i >= 0 ? song.instruments[(size_t) i].outTrack : kOutAuto; };
    s.set = [this, instOf] (int v)
    {
        const int i = instOf();
        if (i < 0) return;
        { const juce::ScopedLock sl (song.lock); song.instruments[(size_t) i].outTrack = v; }
        instList.repaint();
    };
    if (auto* pi = dynamic_cast<juce::AudioPluginInstance*> (p); pi != nullptr && (pi->getBusCount (false) > 1 || pi->getTotalNumOutputChannels() > 2))   // (0.3.264)
    {
        s.outsGet = [this, instOf] { const int i = instOf(); return i >= 0 && song.instruments[(size_t) i].multiOut; };
        s.outsSet = [this, instOf] (bool on)
        {
            const int i = instOf();
            if (i < 0) return;
            { const juce::ScopedLock sl (song.lock); song.instruments[(size_t) i].multiOut = on; }
            engine.rebusInstrument (i);
            statusLbl.setText (on ? "The extra outputs play in the tracks after the instrument's own" : "Only the main output of the plug-in is used", juce::dontSendNotification);
        };
    }
    return s;
}

std::vector<std::pair<int, juce::String>> MainComponent::barTrackList() { return trackBarTracks (song); }

// The Track bar of an effect's window: the chain the effect sits in (found by its plug-in each time: the effect may have moved since the window opened).
PluginTrackBarSpec MainComponent::fxBarFor (juce::AudioProcessor* p)
{
    auto where = [this, p] (int& addr, int& slot)
    {
        for (int t = -1; t < song.numTracks; ++t)
            for (int s = 0; s < kNumFxSlots; ++s)
                if (engine.getFxPlugin (t, s) == p) { addr = t; slot = s; return true; }
        return false;
    };
    PluginTrackBarSpec bs;
    bs.effect = true;
    bs.tracks = [this] { return barTrackList(); };
    bs.get = [where] { int a = 0, s = 0; return where (a, s) ? (a < 0 ? kOutMaster : a) : kOutAuto; };
    bs.set = [this, where] (int v)
    {
        int a = 0, s = 0;
        if (! where (a, s)) return;
        const int to = v == kOutMaster ? -1 : v;
        if (to != a) moveEffectTo (a, s, to);
    };
    if (auto* pi = dynamic_cast<juce::AudioPluginInstance*> (p); pi != nullptr && pi->getBusCount (true) > 1)   // (0.3.264: a plug-in with a side-chain input)
    {
        bs.sideGet = [this, where] { int a = 0, s = 0; return where (a, s) ? slotRef (song, a, s).side : -1; };
        bs.sideSet = [this, where] (int v)
        {
            int a = 0, s = 0;
            if (! where (a, s)) return;
            const bool was = slotRef (song, a, s).side >= 0;
            { const juce::ScopedLock sl (song.lock); slotRef (song, a, s).side = v; }
            if (was != (v >= 0)) engine.rebusFx (a, s);
        };
    }
    return bs;
}

// Moves an effect - its settings, the instance of a plug-in effect, its automation and modulation - to the first free slot of the chain of another track (-1 = master).
int MainComponent::moveEffectTo (int fromTrack, int slot, int toTrack)
{
    int to = toTrack, ns = -1;
    juce::AudioProcessor* moved = nullptr;
    if (slotRef (song, fromTrack, slot).type == kPluginFx) mixUndo.keepPlugin (song, fromTrack, slot);
    {
        const juce::ScopedLock sl (song.lock);
        if (to >= 0) to = song.leaderOf (juce::jmin (to, song.numTracks - 1));
        moved = engine.getFxPlugin (fromTrack, slot);
        ns = song.moveEffect (fromTrack, slot, to);
        if (ns >= 0) engine.moveFxPlugin (fromTrack, slot, to, ns);
    }
    if (ns < 0)
    {
        statusLbl.setText (to != fromTrack ? "Could not move the effect: " + fxOwnerName (song, to) + " has no free effect slot" : juce::String ("The effect is in that track already"), juce::dontSendNotification);
        return -1;
    }
    const auto& fx = slotRef (song, to, ns);
    const auto name = fx.type == kPluginFx ? fx.plugin.name : juce::String (effectDef (fx.type).name);
    if (moved != nullptr)
        if (auto* w = plugins.findWindow (moved)) w->setName (name + "  -  " + fxOwnerName (song, to) + " Fx" + juce::String (ns + 1));
    pluginsChanged();
    statusLbl.setText ("Moved " + name + " to " + fxOwnerName (song, to) + " Fx" + juce::String (ns + 1), juce::dontSendNotification);
    return ns;
}

// The Track bar of the sample / synth window: the one window shows whichever instrument is selected, so the bar asks for that one every time
PluginTrackBarSpec MainComponent::instrumentBarSpec()
{
    PluginTrackBarSpec s;
    s.tracks = [this] { return barTrackList(); };
    s.get = [this]
    {
        const int i = sampleView.getSelected();
        return i >= 0 && i < (int) song.instruments.size() ? song.instruments[(size_t) i].outTrack : kOutAuto;
    };
    s.set = [this] (int v)
    {
        const int i = sampleView.getSelected();
        if (i < 0 || i >= (int) song.instruments.size()) return;
        { const juce::ScopedLock sl (song.lock); song.instruments[(size_t) i].outTrack = v; }
        instList.repaint();
    };
    return s;
}

void MainComponent::openInstrumentEditor (int inst)
{
    if (inst < 0 || inst >= (int) song.instruments.size()) return;
    if (auto* p = engine.getInstrumentPlugin (inst)) { plugins.showEditor (p, song.instruments[(size_t) inst].name, trackBarFor (p)); return; }
    if (song.instruments[(size_t) inst].type == Instrument::Hardware) { grid.currentInst = inst; sampleView.setInstrument (inst); openHardwareEditor (inst); return; }
    grid.currentInst = inst;
    sampleView.setInstrument (inst);
    showInstrumentWindow();
}

// The floating window of the sample editor / synth panel (0.3.120; before that it was the "Sample" tab). One window for the one SampleView: it shows the
// instrument that is selected in the list, as the sampler editor or the synth panel, and remembers a size for each of the two.
void MainComponent::showInstrumentWindow (bool toggle)
{
    if (instWin == nullptr)
        instWin = std::make_unique<InstrumentWindow> (sampleView,
                                                      [this] (const juce::KeyPress& k) { return instrumentWindowKey (k); },
                                                      [this] { grid.grabKeyboardFocus(); },
                                                      instrumentBarSpec());
    if (toggle && instWin->isVisible() && instWin->isActiveWindow()) { instWin->closeButtonPressed(); return; }
    sampleView.baseOctave = grid.octave;
    sampleView.refreshTips();
    sampleView.setInstrument (grid.currentInst);
    updateInstrumentWindow();
    instWin->showAt (*this);
    sampleView.grabKeyboardFocus();
}

// title ("Synth - Lead", "Sampler - Kick") and kind (the size the window had last time for a sampler / a synth)
void MainComponent::updateInstrumentWindow()
{
    if (instWin == nullptr) return;
    const int sel = sampleView.getSelected();
    if (sel < 0 || sel >= (int) song.instruments.size()) return;
    juce::String name;
    bool synth = false, sampler = false;
    {
        const juce::ScopedLock sl (song.lock);
        const auto& in = song.instruments[(size_t) sel];
        name = in.name; synth = in.type == Instrument::Synth; sampler = in.type == Instrument::Sampler;
    }
    instWin->setName ((synth ? "Synth" : "Sampler") + juce::String ("  -  ") + (name.isNotEmpty() ? name : "Instrument " + juce::String (sel + 1)));
    if (synth || sampler) instWin->setKind (synth ? 1 : 0);
    if (auto* bar = instWin->getTrackBar()) bar->rebuild();   // (the Track box shows where the instrument that is shown now plays)
}

// What the editor window did not use goes on to the main shortcuts: Ctrl+Z / Ctrl+Y undo the editor's own history, the rest (play, stop, ...) is the same as in the main window
bool MainComponent::instrumentWindowKey (const juce::KeyPress& key)
{
    const auto* e = Shortcuts::get().find (key);
    if (e == nullptr) return false;
    if (e->id == "edit.undo") { sampleView.undo(); return true; }
    if (e->id == "edit.redo") { sampleView.redo(); return true; }
    if ((e->id == "edit.copy" || e->id == "edit.cut" || e->id == "edit.paste") && sampleView.clipboardKey (e->id)) return true;   // (0.3.214: a range of the sample)
    return runCommand (e->id);
}

void MainComponent::fxPluginAction (int track, int slot, PluginAction a)
{
    auto* cur = engine.getFxPlugin (track, slot);
    const auto where = fxOwnerName (song, track) + " Fx" + juce::String (slot + 1);
    switch (a)
    {
        case PluginAction::Edit:
            if (cur != nullptr) plugins.showEditor (cur, slotRef (song, track, slot).plugin.name + "  -  " + where, isRackAddr (track) ? PluginTrackBarSpec {} : fxBarFor (cur));
            else statusLbl.setText (slotRef (song, track, slot).plugin.name + " is not loaded" + (pendingPlugins > 0 ? " yet" : " - it is not installed on this computer"), juce::dontSendNotification);
            break;
        case PluginAction::Keep: mixUndo.keepPlugin (song, track, slot); break;
        case PluginAction::Clear:
            if (cur != nullptr) plugins.closeEditor (cur);
            engine.setFxPlugin (track, slot, nullptr);
            pluginsChanged();
            break;
        case PluginAction::Choose:
            launchPluginPicker (plugins, false, [this, track, slot, where] (const juce::PluginDescription& d)
            {
                plugins.createInstance (d, [this, track, slot, where, d] (std::unique_ptr<juce::AudioPluginInstance> p, const juce::String& err)
                {
                    if (p == nullptr)
                    {
                        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Plug-in", "Could not load " + d.name + ":\n" + err);
                        return;
                    }
                    if (auto* old = engine.getFxPlugin (track, slot)) { mixUndo.keepPlugin (song, track, slot); plugins.closeEditor (old); }
                    {
                        const juce::ScopedLock sl (song.lock);
                        auto& fx = slotRef (song, track, slot);
                        resetSlot (fx, kPluginFx);
                        fx.plugin.desc = descToXml (d);
                        fx.plugin.name = d.name;
                        fx.plugin.state.reset();
                    }
                    auto* raw = p.get();
                    engine.setFxPlugin (track, slot, std::move (p));
                    pluginsChanged();
                    plugins.showEditor (raw, d.name + "  -  " + where, isRackAddr (track) ? PluginTrackBarSpec {} : fxBarFor (raw));
                });
            });
            break;
    }
}

void MainComponent::loadPluginRef (const PluginRef& ref, std::function<void (std::unique_ptr<juce::AudioPluginInstance>)> install)
{
    juce::PluginDescription d;
    auto xml = juce::parseXML (ref.desc);
    if (xml == nullptr || ! d.loadFromXml (*xml))
    {
        statusLbl.setText ("Plug-in " + ref.name + ": unreadable description", juce::dontSendNotification);
        return;
    }
    const auto gen = pluginGen;
    ++pendingPlugins;
    const auto state = ref.state;
    const auto name = ref.name;
    const auto t0 = juce::Time::getMillisecondCounter();
    plugins.createInstance (d, [this, gen, state, name, t0, install = std::move (install)] (std::unique_ptr<juce::AudioPluginInstance> p, const juce::String& err)
    {
        --pendingPlugins;
        statusLbl.setText (pendingPlugins > 0 ? "Loading plug-ins... (" + juce::String (pendingPlugins) + " left)" : juce::String ("Plug-ins ready") + (pluginsMissingNote.isNotEmpty() ? "  -  not installed here: " + pluginsMissingNote : juce::String()), juce::dontSendNotification);
        if (gen != pluginGen) return; // another song was loaded meanwhile
        if (p == nullptr)
        {
            statusLbl.setText ("Plug-in missing: " + name + "  (" + err + ")", juce::dontSendNotification);
            instList.refreshPlugins();
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Plug-in", "Could not load " + name + ":\n" + err);
            return;
        }
        if (state.getSize() > 0) p->setStateInformation (state.getData(), (int) state.getSize());
        install (std::move (p));
    });
}

// Drops the plug-ins of the previous song and re-creates the ones the current song refers to.
void MainComponent::restorePlugins()
{
    ++pluginGen;
    plugins.closeAllEditors();
    engine.clearPlugins();
    instLoading.clear();
    juce::StringArray missing;   // plug-ins of the song that are not installed here (the notes and the settings stay)
    for (int i = 0; i < (int) song.instruments.size() && i < kMaxInstruments; ++i)
    {
        auto& in = song.instruments[(size_t) i];
        if (in.type != Instrument::Plugin || ! in.plugin.isSet()) continue;
        resolveLocalPlugin (in.plugin);      // a song from a friend (or an older path): use the copy installed here when there is one
        if (in.plugin.canLoad())
            loadPluginRef (in.plugin, [this, i] (auto p) { engine.setInstrumentPlugin (i, std::move (p)); pluginsChanged(); });
        else
            missing.addIfNotAlreadyThere (in.plugin.name + " (" + pluginFormatName (in.plugin) + ")");
    }
    updateFrozenFlags();
    for (int t = -1; t < song.numTracks; ++t)
        for (int s = 0; s < kNumFxSlots; ++s)
        {
            auto& fx = slotRef (song, t, s);
            if (fx.type != kPluginFx || ! fx.plugin.isSet()) continue;
            resolveLocalPlugin (fx.plugin);
            if (fx.plugin.canLoad())
                loadPluginRef (fx.plugin, [this, t, s, ep = trackEpoch] (auto p) { if (t < 0 || ep == trackEpoch) engine.setFxPlugin (t, s, std::move (p)); else loadTrackPlugins(); pluginsChanged(); });
            else
                missing.addIfNotAlreadyThere (fx.plugin.name + " (" + pluginFormatName (fx.plugin) + ")");
        }
    for (int r = 0; r < kMaxRacks; ++r)
        for (int s = 0; s < kNumFxSlots; ++s)
        {
            auto& fx = song.racks[r].fx[s];
            if (fx.type != kPluginFx || ! fx.plugin.isSet()) continue;
            resolveLocalPlugin (fx.plugin);
            if (fx.plugin.canLoad())
                loadPluginRef (fx.plugin, [this, r, s] (auto p) { engine.setFxPlugin (rackAddr (r), s, std::move (p)); pluginsChanged(); });
            else
                missing.addIfNotAlreadyThere (fx.plugin.name + " (" + pluginFormatName (fx.plugin) + ")");
        }
    pluginsMissingNote = missing.joinIntoString (", ");
    if (missing.size() > 0)
        statusLbl.setText ("Not installed here: " + pluginsMissingNote + " - the notes and settings are kept, an effect that is missing is skipped", juce::dontSendNotification);
}

// Copies the live state of every hosted plug-in into the song so it is written by Save.
void MainComponent::capturePluginState()
{
    struct Item { int inst, track, slot; juce::MemoryBlock state; };
    std::vector<Item> items;
    for (int i = 0; i < (int) song.instruments.size() && i < kMaxInstruments; ++i)
        if (auto* p = engine.getInstrumentPlugin (i)) { Item it { i, 0, -1, {} }; p->getStateInformation (it.state); items.push_back (std::move (it)); }
    for (int t = -1; t < song.numTracks; ++t)
        for (int s = 0; s < kNumFxSlots; ++s)
            if (auto* p = engine.getFxPlugin (t, s)) { Item it { -1, t, s, {} }; p->getStateInformation (it.state); items.push_back (std::move (it)); }
    for (int r = 0; r < kMaxRacks; ++r)
        for (int s = 0; s < kNumFxSlots; ++s)
            if (auto* p = engine.getFxPlugin (rackAddr (r), s)) { Item it { -1, rackAddr (r), s, {} }; p->getStateInformation (it.state); items.push_back (std::move (it)); }

    const juce::ScopedLock sl (song.lock);
    for (auto& it : items)
    {
        if (it.slot < 0) { if (it.inst < (int) song.instruments.size()) song.instruments[(size_t) it.inst].plugin.state = it.state; }
        else slotRef (song, it.track, it.slot).plugin.state = it.state;
    }
}

//==============================================================================
// Co-op: plug-ins that only some players own

// Finds the plug-in installed on THIS machine that is the same as `r` (format + unique id, or name + maker). A path that came from
// another machine is never used. true: r.desc now describes the local copy. false: not installed here (r stays a placeholder).
// A VST2 file by its file name (a song from MadTracker only knows "Serum.dll", not where it is): looked for in the folders of the options, the
// usual VST2 folders and the folders of the plug-ins that are known already. Only a DLL this program can run counts (64-bit, or 32-bit through the bridge).
static juce::File findVst2File (const juce::String& dllName, const juce::KnownPluginList& list)
{
    juce::Array<juce::File> roots;
    vst2::Format fmt;
    const auto usual = fmt.getDefaultLocationsToSearch();
    for (int i = 0; i < usual.getNumPaths(); ++i) roots.addIfNotAlreadyThere (usual[i]);
    for (auto dir : juce::StringArray::fromTokens (Config::get().vst2Paths, ";|\n", "\""))
        if (dir.trim().isNotEmpty()) roots.addIfNotAlreadyThere (juce::File (dir.trim().unquoted()));
    for (const auto& d : list.getTypes())
        if (d.pluginFormatName == "VST") roots.addIfNotAlreadyThere (juce::File (d.fileOrIdentifier).getParentDirectory());
    for (const auto& root : roots)
    {
        if (! root.isDirectory()) continue;
        juce::Array<juce::File> hits;
        root.findChildFiles (hits, juce::File::findFiles, true, dllName);
        for (const auto& h : hits)
            if (vst2::Format::exportsEntry (h)) return h;
    }
    return {};
}

bool MainComponent::resolveLocalPlugin (PluginRef& r)
{
    if (! r.isSet()) return false;
    const auto fmt = pluginFormatName (r), uid = pluginDescAttr (r, "uid");
    const auto nm = r.name.toLowerCase(), mk = pluginDescAttr (r, "manufacturer").toLowerCase();
    if (! r.remote)
    {
        // The path saved in the song is used only when it is a plug-in of this computer's own plug-in list (the ones the plug-in scan found), the
        // same plug-in (format and id or name): a song file can say anything, and before 0.3.262 any DLL it named (also on a network share) was
        // loaded and run. The file system is not even looked at for the song's path; a plug-in that is not in the list is found by identity below.
        juce::String saved;
        if (auto x = juce::parseXML (r.desc)) saved = x->getStringAttribute ("file");
        if (saved.isNotEmpty())
            for (const auto& d : plugins.getList().getTypes())
            {
                if (! d.fileOrIdentifier.replaceCharacter ('/', '\\').equalsIgnoreCase (saved.replaceCharacter ('/', '\\'))) continue;
                PluginRef cand; cand.desc = descToXml (d);
                if (pluginFormatName (cand) != fmt) continue;
                const bool same = (uid.isNotEmpty() && uid != "0" && pluginDescAttr (cand, "uid") == uid) || d.name.toLowerCase() == nm;
                if (! same) continue;
                r.desc = cand.desc;   // (the description of the list, not the song's)
                return true;
            }
    }
    for (const auto& d : plugins.getList().getTypes())
    {
        PluginRef cand; cand.desc = descToXml (d);
        if (pluginFormatName (cand) != fmt) continue;
        const bool idMatch = uid.isNotEmpty() && uid != "0" && pluginDescAttr (cand, "uid") == uid;
        const bool nameMatch = d.name.toLowerCase() == nm && (mk.isEmpty() || d.manufacturerName.toLowerCase() == mk);   // (an import knows no maker)
        if (! idMatch && ! nameMatch) continue;
        r.desc = cand.desc;
        r.remote = false;
        return true;
    }
    // Imported from a MadTracker song: only the file name of the DLL is known. The plug-in need not be in the scanned list (it may not have been scanned yet).
    const auto dll = pluginDescAttr (r, "dll");
    // (a bare file name only: no folders, no wildcards - it is matched as a pattern - and a .dll)
    if (dll.isNotEmpty() && fmt == "VST2" && ! dll.containsAnyOf ("\\/:*?\"<>|") && dll.endsWithIgnoreCase (".dll"))
    {
        const auto file = findVst2File (dll, plugins.getList());
        if (file.existsAsFile())
        {
            juce::PluginDescription d;
            d.name = d.descriptiveName = r.name;
            d.pluginFormatName = "VST";
            const bool instrument = pluginDescAttr (r, "instrument") == "1";   // (a VSTi or an effect of the song)
            d.category = instrument ? "Synth" : "Effect";
            d.fileOrIdentifier = file.getFullPathName();
            d.lastFileModTime = file.getLastModificationTime();
            d.lastInfoUpdateTime = juce::Time::getCurrentTime();
            d.uniqueId = d.deprecatedUid = uid.getHexValue32();
            d.isInstrument = instrument;
            d.numInputChannels = instrument ? 0 : 2; d.numOutputChannels = 2;
            r.desc = descToXml (d);
            r.remote = false;
            return true;
        }
    }
    r.remote = true;
    return false;
}

// 0.3.262: what a damaged or hostile song file, module, SoundFont or co-op peer can and cannot make the program do. Every line ends in ok or FAIL.
juce::String MainComponent::runSecurityTests()
{
    juce::String log;
    auto line = [&] (const juce::String& what, bool ok) { log << "security: " << what << (ok ? ": ok" : ":  FAIL") << "\n"; };

    // ---- network paths: only on the server of the file being opened (\\?\ and \\.\ device paths never)
    {
        bool ok = pathMayBeOpened ("C:\\Samples\\kick.wav") && pathMayBeOpened ("builtin:kick") && pathMayBeOpened ("kick.wav")
                  && ! pathMayBeOpened ("\\\\evil.invalid\\share\\kick.wav") && ! pathMayBeOpened ("//evil.invalid/share/kick.wav")
                  && ! pathMayBeOpened ("\\\\?\\C:\\x.wav") && ! pathMayBeOpened ("\\\\.\\pipe\\x");
        {
            const TrustedShare share (juce::File ("\\\\nas.invalid\\music\\song.tkr"));
            ok = ok && pathMayBeOpened ("\\\\NAS.invalid\\samples\\kick.wav") && pathMayBeOpened ("//nas.invalid/samples/kick.wav")
                    && ! pathMayBeOpened ("\\\\evil.invalid\\share\\kick.wav") && ! pathMayBeOpened ("\\\\?\\C:\\x.wav");
        }
        ok = ok && ! pathMayBeOpened ("\\\\nas.invalid\\samples\\kick.wav");   // (the trust ends with the file)
        line ("network paths only on the server of the opened file", ok);
    }

    // ---- a plug-in path in a song is never loaded unless it is a plug-in of this computer's own list
    {
        PluginRef r; r.name = "SecTest";
        r.desc = "<PLUGIN name=\"SecTest\" descriptiveName=\"SecTest\" format=\"VST3\" manufacturer=\"Nobody\" version=\"1\" file=\"C:\\Windows\\System32\\version.dll\" uniqueId=\"1\" uid=\"5ec7e57\"/>";
        PluginRef u = r; u.desc = u.desc.replace ("C:\\Windows\\System32\\version.dll", "\\\\evil.invalid\\share\\x.vst3");
        PluginRef w; w.name = "SecTest"; w.desc = "<PLUGIN name=\"SecTest\" format=\"VST\" uid=\"5ec7e57\" dll=\"*\"/>";   // (an imported DLL name that is a wildcard)
        PluginRef d2 = w; d2.desc = d2.desc.replace ("dll=\"*\"", "dll=\"..\\..\\evil.dll\"");
        const bool refused = ! resolveLocalPlugin (r) && ! r.canLoad() && ! resolveLocalPlugin (u) && ! u.canLoad()
                             && ! resolveLocalPlugin (w) && ! w.canLoad() && ! resolveLocalPlugin (d2) && ! d2.canLoad();
        line ("a DLL path the song names (local, network, wildcard, folders) is not loaded", refused);
        const auto& types = plugins.getList().getTypes();
        if (types.isEmpty()) log << "security: a scanned plug-in still loads from its saved path: skipped (no plug-ins scanned here)\n";
        else
        {
            PluginRef k; k.name = types[0].name; k.desc = descToXml (types[0]);
            juce::String file; if (auto x = juce::parseXML (k.desc)) file = x->getStringAttribute ("file");
            line ("a scanned plug-in still loads from its saved path", resolveLocalPlugin (k) && k.canLoad() && file == types[0].fileOrIdentifier);
        }
    }

    // ---- damaged values in a song file are brought back inside their ranges, and such a song plays without reading outside its sample
    {
        Instrument src;
        src.type = Instrument::Sampler; src.name = "damaged";
        src.sample.setSize (1, 4000);
        for (int i = 0; i < 4000; ++i) src.sample.setSample (0, i, 0.5f * std::sin ((float) i * 0.05f));
        src.sampleRate = 44100.0; src.sampleEdited = true;
        auto v = Song::instrumentToVar (src, true);
        if (auto* o = v.getDynamicObject())
        {
            o->setProperty ("ls", -3000); o->setProperty ("le", 2000); o->setProperty ("lm", 0);
            juce::Array<juce::var> sl; sl.add (-50000); sl.add (100); o->setProperty ("slices", sl);
            o->setProperty ("rate", std::numeric_limits<double>::infinity());
            o->setProperty ("root", 9999);
        }
        auto in = Song::instrumentFromVar (v);
        const bool clamped = in.loopStart >= 0 && in.loopEnd >= 0 && ! in.slices.empty() && in.slices[0] >= 0 && in.sampleRate == 44100.0 && in.rootNote == 127;
        line ("damaged loop / slices / rate / root of an instrument are clamped", clamped);

        Pattern p (16);
        juce::Array<juce::var> cells, cell;
        cell.add (0); cell.add (0); cell.add (9999); cell.add (-7); cell.add (-50); cell.add ((int) 'C'); cell.add (99999);
        cells.add (juce::var (cell));
        auto pv = Song::patternToVar (p);
        if (auto* o = pv.getDynamicObject()) o->setProperty ("cells", cells);
        const auto q = Song::patternFromVar (pv);
        const auto& c = q.at (0, 0);
        line ("damaged note / instrument / volume / effect value of a cell are clamped", c.note == kNone && c.inst == kNone && c.vol == kNone && c.fxVal == 255);

        auto sp = std::make_unique<Song>(); Song& s = *sp;
        auto meta = s.metaToVar();
        if (auto* o = meta.getDynamicObject())
        {
            juce::Array<juce::var> slots, pp;
            auto* fx = new juce::DynamicObject();
            fx->setProperty ("type", 9999);
            pp.add (1.0e30); pp.add (std::numeric_limits<double>::quiet_NaN()); pp.add (-1.0e30);
            fx->setProperty ("p", pp);
            slots.add (juce::var (fx));
            o->setProperty ("masterFx", slots);
        }
        s.applyMeta (meta);
        const auto& def = effectDef (s.masterFx[0].type);
        bool inRange = s.masterFx[0].type >= 0 && s.masterFx[0].type < kNumEffects;
        for (int k = 0; k < def.numParams; ++k) inRange = inRange && std::isfinite (s.masterFx[0].p[k]) && s.masterFx[0].p[k] >= def.params[k].min && s.masterFx[0].p[k] <= def.params[k].max;
        line ("a damaged effect type and settings are brought inside their ranges", inRange);

        // play it: slices (key = slice) and a loop on the sampler, every note for a while
        in.rootNote = 60;   // (slice k sits on key 60 + k)
        s.instruments.clear(); s.instruments.push_back (in);
        auto in2 = in; in2.slices.clear(); in2.loopStart = 0; in2.loopEnd = 3000; s.instruments.push_back (in2);
        s.patterns.clear(); s.patterns.emplace_back (64); s.order = { 0 };
        for (int r = 0; r < 64; r += 2)
        {
            auto& a = s.patterns[0].at (r, 0); a.note = 60 + (r / 2) % 2; a.inst = 0; a.vol = 100;
            auto& b = s.patterns[0].at (r, 1); b.note = 40 + r; b.inst = 1; b.vol = 100;
        }
        s.numTracks = juce::jmax (2, s.numTracks);
        const auto out = ftRender (s, 3.0);
        bool finite = ! out.empty();
        for (auto x : out) if (! std::isfinite (x) || std::abs (x) > 8.0f) { finite = false; break; }
        line ("such a song plays (3 s) with sane output", finite);
    }

    // ---- a damaged SoundFont (bag numbers past the list or backwards) is refused instead of ending the program
    {
        auto chunk = [] (juce::MemoryOutputStream& m, const char* id, const juce::MemoryBlock& data)
        {
            m.write (id, 4); m.writeInt ((int) data.getSize()); m.write (data.getData(), data.getSize());
            if (data.getSize() & 1) m.writeByte (0);
        };
        auto list = [&] (juce::MemoryOutputStream& m, const char* kind, const juce::MemoryBlock& inner)
        {
            juce::MemoryBlock b; b.append (kind, 4); b.append (inner.getData(), inner.getSize());
            chunk (m, "LIST", b);
        };
        auto rec = [] (int bytes) { juce::MemoryBlock b; b.setSize ((size_t) bytes, true); return b; };
        auto put16 = [] (juce::MemoryBlock& b, int at, int v) { b[at] = (char) (v & 255); b[at + 1] = (char) ((v >> 8) & 255); };
        auto put32 = [] (juce::MemoryBlock& b, int at, juce::uint32 v) { for (int k = 0; k < 4; ++k) b[at + k] = (char) ((v >> (8 * k)) & 255); };
        bool allRefused = true;
        for (int variant = 0; variant < 2; ++variant)
        {
            juce::MemoryOutputStream pd;
            juce::MemoryBlock phdr = rec (38 * 2); put16 (phdr, 24, 0); put16 (phdr, 38 + 24, 1);
            juce::MemoryBlock pbag = rec (4 * 2); put16 (pbag, 0, variant == 0 ? 60000 : 0); put16 (pbag, 4, 1);
            juce::MemoryBlock pgen = rec (4); put16 (pgen, 0, 41); put16 (pgen, 2, 0);                  // instrument 0
            juce::MemoryBlock inst = rec (22 * 2); put16 (inst, 20, 0); put16 (inst, 22 + 20, 1);
            juce::MemoryBlock ibag = rec (4 * 2); put16 (ibag, 0, variant == 1 ? 40000 : 0); put16 (ibag, 4, 0);
            juce::MemoryBlock igen = rec (4); put16 (igen, 0, 53); put16 (igen, 2, 0);                  // sample 0
            juce::MemoryBlock shdr = rec (46); put32 (shdr, 20, 0); put32 (shdr, 24, 100); put32 (shdr, 36, 44100); shdr[40] = 60;
            chunk (pd, "phdr", phdr); chunk (pd, "pbag", pbag); chunk (pd, "pmod", rec (10)); chunk (pd, "pgen", pgen);
            chunk (pd, "inst", inst); chunk (pd, "ibag", ibag); chunk (pd, "imod", rec (10)); chunk (pd, "igen", igen); chunk (pd, "shdr", shdr);
            juce::MemoryOutputStream sd; chunk (sd, "smpl", rec (400));
            juce::MemoryOutputStream body; body.write ("sfbk", 4);
            list (body, "sdta", sd.getMemoryBlock()); list (body, "pdta", pd.getMemoryBlock());
            juce::MemoryOutputStream file; file.write ("RIFF", 4); file.writeInt ((int) body.getDataSize()); file.write (body.getData(), body.getDataSize());
            const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mtrack3r-security-" + juce::String (variant) + ".sf2");
            f.replaceWithData (file.getData(), file.getDataSize());
            const auto res = ms::loadSf2 (f, 0);
            allRefused = allRefused && res.zones == nullptr;
            f.deleteFile();
        }
        line ("a SoundFont with damaged bag numbers is refused (no crash)", allRefused);
    }

    // ---- co-op: a peer cannot make this computer open a SoundFont / SFZ or sample file by its path
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        s.instruments.push_back (Instrument {});
        CoopSession co (s);
        auto* io = new juce::DynamicObject();
        io->setProperty ("name", "peer"); io->setProperty ("type", (int) Instrument::Sampler);
        io->setProperty ("zsrc", "C:\\Windows\\Fonts\\arial.sfz"); io->setProperty ("source", "C:\\Windows\\Media\\tada.wav");
        auto* comps = new juce::DynamicObject(); comps->setProperty ("i0", juce::var (io));
        auto* m = new juce::DynamicObject(); m->setProperty ("t", "patch"); m->setProperty ("comps", juce::var (comps)); m->setProperty ("np", 1); m->setProperty ("ni", 1); m->setProperty ("from", 1);
        co.testApplyPatch (juce::var (m));
        const auto& got = s.instruments[0];
        line ("a peer's file paths (sample, SoundFont) are not opened", got.zonesSource.isEmpty() && got.zones == nullptr && got.source.isEmpty() && got.sample.getNumSamples() == 0);
    }
    return log;
}

// After a change from a peer: plug-in instruments that are installed here get loaded (with the owner's saved sound), the others stay
// placeholders: silent, named, their notes untouched, red "N/A" in the list. A newer sound from the owner is pushed into a loaded copy.
void MainComponent::resolveRemotePlugins()
{
    juce::StringArray missing;
    for (int i = 0; i < (int) song.instruments.size() && i < kMaxInstruments; ++i)
    {
        PluginRef ref;
        {
            const juce::ScopedLock sl (song.lock);
            const auto& in = song.instruments[(size_t) i];
            if (in.type != Instrument::Plugin || ! in.plugin.isSet()) continue;
            ref = in.plugin;
        }
        auto* live = engine.getInstrumentPlugin (i);
        if (ref.remote && live != nullptr)   // the owner switched this slot to another plug-in: drop the old instance
        {
            plugins.closeEditor (live);
            engine.setInstrumentPlugin (i, nullptr);
            live = nullptr;
            instLoading.erase (i);
        }
        if (live != nullptr)
        {
            if (ref.stateDirty)
            {
                if (ref.state.getSize() > 0) live->setStateInformation (ref.state.getData(), (int) ref.state.getSize());
                const juce::ScopedLock sl (song.lock);
                if (i < (int) song.instruments.size()) song.instruments[(size_t) i].plugin.stateDirty = false;
            }
            continue;
        }
        if (instLoading.count (i) > 0) continue;
        const bool ok = resolveLocalPlugin (ref);
        {
            const juce::ScopedLock sl (song.lock);
            if (i < (int) song.instruments.size()) { auto& pr = song.instruments[(size_t) i].plugin; pr.desc = ref.desc; pr.remote = ref.remote; pr.stateDirty = false; }
        }
        if (ok)
        {
            instLoading.insert (i);
            loadPluginRef (ref, [this, i] (auto p) { instLoading.erase (i); engine.setInstrumentPlugin (i, std::move (p)); pluginsChanged(); });
        }
        else missing.add (ref.name + " (" + pluginFormatName (ref) + ")");
    }
    if (missing.size() > 0)
        statusLbl.setText ("Not installed here: " + missing.joinIntoString (", ") + " - notes are kept; a frozen track plays as audio", juce::dontSendNotification);
    updateFrozenFlags();
    instList.repaint();
}

//==============================================================================
// Freeze: render a track to audio so players without its plug-ins hear it too

void MainComponent::updateFrozenFlags()
{
    const bool inCoop = coop.getRole() != CoopSession::Role::None;
    const auto me = coop.getMyName();
    const juce::ScopedLock sl (song.lock);
    for (int t = 0; t < kMaxTracks; ++t)
    {
        bool use = false;
        const auto& tr = song.tracks[t];
        if (t < song.numTracks && ! tr.joined && tr.freezeInst >= 0 && tr.freezeInst < (int) song.instruments.size() && ! playLiveTrack[t])
        {
            // alone: a frozen track plays its audio. In co-op the one who froze it hears the real plug-ins, everybody else the audio
            const auto& fi = song.instruments[(size_t) tr.freezeInst];
            use = fi.sample.getNumSamples() > 1 && ! fi.slices.empty() && (! inCoop || fi.owner != me);
        }
        engine.setFrozenUse (t, use);
    }
    grid.repaint();
}

juce::uint64 MainComponent::trackFreezeHash (int leader)
{
    const juce::ScopedLock sl (song.lock);
    juce::uint64 h = 1469598103934665603ull;
    auto mix = [&h] (juce::int64 v) { h = (h ^ (juce::uint64) v) * 1099511628211ull; };
    mix (std::llround ((double) song.bpm * 100.0)); mix (song.lpb); mix (song.ticks);
    for (int o : song.order) mix (o);
    const int last = juce::jmin (kMaxTracks - 1, leader + song.columnsOf (leader) - 1);
    const auto& tr = song.tracks[leader];
    for (size_t pi = 0; pi < song.patterns.size(); ++pi)
    {
        if (std::find (song.order.begin(), song.order.end(), (int) pi) == song.order.end()) continue;
        const auto& p = song.patterns[pi];
        mix ((juce::int64) pi); mix (p.numRows);
        for (int r = 0; r < p.numRows; ++r)
            for (int c = leader; c <= last; ++c)
            {
                const auto& x = p.at (r, c);
                if (x.isEmpty()) continue;
                mix (r * 64 + c); mix (x.note); mix (x.inst); mix (x.vol); mix (x.fx); mix (x.fxVal); mix (x.prob); mix (x.cond);
            }
        for (const auto& l : p.lanes)
            if (l.track == leader && l.param >= 2)
            {
                mix (l.param);
                for (const auto& pt : l.points) { mix (std::llround ((double) pt.row * 100.0)); mix (std::llround ((double) pt.value * 10000.0)); }
            }
        if (tr.chordMode != 0) for (const auto& m : p.chords) { mix (m.row); mix (m.root); mix (m.type); mix (m.bass); }
    }
    mix (tr.inst); mix (tr.chordMode); mix (tr.dcRemove ? 1 : 0);
    if (! tr.nfx.isDefault())   // (the note effects change what the frozen audio would be)
        for (int x : { tr.nfx.on ? 1 : 0, tr.nfx.stack, tr.nfx.strum, tr.nfx.strumDir, tr.nfx.arp, tr.nfx.arpRate, tr.nfx.arpOct, tr.nfx.gate, tr.nfx.repeat, tr.nfx.ratchet,
                       tr.nfx.decay, tr.nfx.euclidK, tr.nfx.euclidN, tr.nfx.euclidRot, tr.nfx.loopRows }) mix (x);
    for (const auto& s : tr.fx)
    {
        mix (s.type); mix (s.bypass ? 1 : 0);
        for (float v : s.p) mix (std::llround ((double) v * 1000.0));
    }
    return h;
}

bool MainComponent::isFreezeStale (int leader)
{
    if (leader < 0 || leader >= kMaxTracks || song.tracks[leader].freezeInst < 0) return false;
    return trackFreezeHash (leader) != song.tracks[leader].freezeHash;
}

// Plays the song offline once and records what this lane sounds like after its effects (before EQ and fader): notes, plug-ins, built-in
// effects and automation are baked in. The audio becomes a sampler instrument ("Freeze: ...") that is synced like any sample.
void MainComponent::freezeTrack (int leader)
{
    leader = song.leaderOf (juce::jlimit (0, juce::jmax (0, song.numTracks - 1), leader));
    if (song.order.empty()) { statusLbl.setText ("Nothing to freeze", juce::dontSendNotification); return; }
    const double sr = 44100.0;
    engine.stop();
    juce::MouseCursor::showWaitCursor();
    statusLbl.setText ("Freezing " + trackName (leader) + "...", juce::dontSendNotification);
    deviceManager.removeAudioCallback (&diag);
    deviceManager.removeAudioCallback (&player);
    std::vector<float> L, R;
    std::vector<Engine::FrozenTrig> trig;
    {
        auto offHeap = std::make_unique<Engine> (song);
        Engine& off = *offHeap;
        off.prepareToPlay (512, sr);
        off.endOnWrap = true;
        off.copyFrozenFrom (engine);
        off.setFrozenUse (leader, false);        // the lane being frozen is rendered from its notes, never from an older freeze
        off.swapPlugins (engine);
        struct Giveback { Engine& off; Engine& live; ~Giveback() { off.swapPlugins (live); } } giveback { off, engine };
        off.tapTrack = leader;
        off.play (0, 0);
        juce::AudioBuffer<float> buf (2, 512);
        const juce::int64 maxSamples = (juce::int64) sr * 60 * 15;
        juce::int64 samples = 0, songEnd = 0;
        while (samples < maxSamples)
        {
            buf.clear();
            juce::AudioSourceChannelInfo info (&buf, 0, 512);
            off.getNextAudioBlock (info);
            samples += 512;
            if (! off.isPlaying())
            {
                if (songEnd == 0) songEnd = samples;
                const auto& t0 = off.tap[0]; const auto& t1 = off.tap[1];   // ring-out: until the lane has been quiet for 0.3 s (at most 5 s)
                const size_t n = juce::jmin (t0.size(), (size_t) (sr * 0.3));
                float peak = 0.0f;
                for (size_t k = t0.size() - n; k < t0.size(); ++k) peak = juce::jmax (peak, std::abs (t0[k]), std::abs (t1[k]));
                if (peak < 1.0e-4f || samples - songEnd >= (juce::int64) (sr * 5.0)) break;
            }
        }
        L = std::move (off.tap[0]); R = std::move (off.tap[1]); trig = std::move (off.trigLog);
    }
    deviceManager.addAudioCallback (&player);
    deviceManager.addAudioCallback (&diag);   // trouble log (silent)
    juce::MouseCursor::hideWaitCursor();

    size_t len = juce::jmin (L.size(), R.size());
    while (len > 0 && std::abs (L[len - 1]) < 1.0e-4f && std::abs (R[len - 1]) < 1.0e-4f) --len;
    if (len < 64 || trig.empty()) { statusLbl.setText (trackName (leader) + " has no notes that make sound - nothing to freeze", juce::dontSendNotification); return; }
    L.resize (len); R.resize (len);
    // one slice per note start: every note keeps its own recorded sound, so notes can be moved, copied and deleted afterwards
    auto fs = buildFreezeSlices (L, R, trig);
    if (fs.slices.empty()) { statusLbl.setText (trackName (leader) + " has no notes that make sound - nothing to freeze", juce::dontSendNotification); return; }
    const int numSlices = (int) fs.slices.size(), numNotes = (int) fs.map.size(), sliceLen = fs.sample.getNumSamples();

    int idx = -1;
    {
        const juce::ScopedLock sl (song.lock);
        auto& tr = song.tracks[leader];
        if (tr.freezeInst >= 0 && tr.freezeInst < (int) song.instruments.size() && song.instruments[(size_t) tr.freezeInst].frozen) idx = tr.freezeInst;
        else if ((int) song.instruments.size() >= kMaxInstruments) { statusLbl.setText ("The instrument list is full", juce::dontSendNotification); return; }
        else { song.instruments.emplace_back(); idx = (int) song.instruments.size() - 1; }
        auto& in = song.instruments[(size_t) idx];
        in = Instrument {};
        in.name = "Freeze: " + (tr.name.isNotEmpty() ? tr.name : trackName (leader));
        in.type = Instrument::Sampler;
        in.frozen = true;
        in.sampleRate = sr;
        in.rootNote = 60;
        in.gain = 0.8f;
        in.owner = coop.getRole() != CoopSession::Role::None ? coop.getMyName() : juce::String();
        in.sample = std::move (fs.sample);
        in.slices = std::move (fs.slices);
        in.freezeMap = std::move (fs.map);
        tr.freezeInst = idx;
    }
    {
        const auto h = trackFreezeHash (leader);
        const juce::ScopedLock sl (song.lock);
        song.tracks[leader].freezeHash = h;
    }
    playLiveTrack[leader] = false;
    updateFrozenFlags();
    instList.refresh (grid.currentInst);
    pluginsChanged();
    statusLbl.setText ("Froze " + trackName (leader) + ": " + juce::String (numNotes) + " notes in " + juce::String (numSlices) + " slices, "
                       + juce::String ((double) sliceLen / sr, 1) + " s of audio (" + juce::String ((double) sliceLen * 4.0 / 1048576.0, 1) + " MB). "
                       + (coop.getRole() != CoopSession::Role::None ? "The other players now hear it without needing your plug-ins." : "The track now plays the audio."),
                       juce::dontSendNotification);
}

void MainComponent::unfreezeTrack (int leader, bool keepSample)
{
    leader = song.leaderOf (juce::jlimit (0, juce::jmax (0, song.numTracks - 1), leader));
    int idx = -1;
    {
        const juce::ScopedLock sl (song.lock);
        idx = song.tracks[leader].freezeInst;
        song.tracks[leader].freezeInst = -1;
        song.tracks[leader].freezeHash = 0;
    }
    playLiveTrack[leader] = false;
    const bool isFrz = idx >= 0 && idx < (int) song.instruments.size() && song.instruments[(size_t) idx].frozen;
    if (isFrz && keepSample)
    {
        // the audio stays in the instrument list as a normal sliced sample (one slice per note of the track); the track forgets it
        const juce::ScopedLock sl (song.lock);
        auto& in = song.instruments[(size_t) idx];
        in.frozen = false;
        in.freezeMap.clear();
        if (in.name.startsWith ("Freeze: ")) in.name = in.name.substring (8) + " (audio)";
    }
    else if (isFrz)
    {
        bool used = false;
        for (int t = 0; t < kMaxTracks; ++t) used |= song.tracks[t].freezeInst == idx;
        if (! used) removeInstrumentNow (idx);
    }
    updateFrozenFlags();
    instList.refresh (grid.currentInst);
    statusLbl.setText (trackName (leader) + (isFrz && keepSample ? " is live again - its audio stays in the instrument list as a sample" : " is live again"), juce::dontSendNotification);
}

void MainComponent::exportWav()
{
    // 1) quality settings, 2) file name, 3) render
    const auto& cfg = Config::get();
    auto* w = new juce::AlertWindow ("Export audio", "Choose the format and the quality.", juce::MessageBoxIconType::NoIcon, this);
    w->addComboBox ("fmt", { "WAV (lossless)", "MP3 (compressed)" }, "Format");
    w->addComboBox ("bits", { "16-bit (dithered)", "24-bit", "32-bit float" }, "WAV bit depth");
    w->addComboBox ("rate", { "44100 Hz", "48000 Hz", "88200 Hz", "96000 Hz" }, "Sample rate (MP3 uses 44.1 or 48 kHz)");
    w->addComboBox ("kbps", { "128 kbps", "192 kbps", "256 kbps", "320 kbps" }, "MP3 bitrate");
    w->getComboBoxComponent ("fmt")->setSelectedItemIndex (cfg.exportFormat, juce::dontSendNotification);
    w->getComboBoxComponent ("bits")->setSelectedItemIndex (cfg.exportBits == 16 ? 0 : cfg.exportBits == 32 ? 2 : 1, juce::dontSendNotification);
    w->getComboBoxComponent ("rate")->setSelectedItemIndex (cfg.exportRate == 48000 ? 1 : cfg.exportRate == 88200 ? 2 : cfg.exportRate == 96000 ? 3 : 0, juce::dontSendNotification);
    w->getComboBoxComponent ("kbps")->setSelectedItemIndex (cfg.exportKbps == 128 ? 0 : cfg.exportKbps == 192 ? 1 : cfg.exportKbps == 320 ? 3 : 2, juce::dontSendNotification);
    w->addButton ("Export...", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w] (int result)
    {
        if (result != 1) return;
        auto& c = Config::get();
        const int bitsIdx = w->getComboBoxComponent ("bits")->getSelectedItemIndex();
        const int rateIdx = w->getComboBoxComponent ("rate")->getSelectedItemIndex();
        const int kbpsIdx = w->getComboBoxComponent ("kbps")->getSelectedItemIndex();
        c.exportFormat = w->getComboBoxComponent ("fmt")->getSelectedItemIndex();
        c.exportBits = bitsIdx == 0 ? 16 : bitsIdx == 2 ? 32 : 24;
        c.exportRate = rateIdx == 1 ? 48000 : rateIdx == 2 ? 88200 : rateIdx == 3 ? 96000 : 44100;
        c.exportKbps = kbpsIdx == 0 ? 128 : kbpsIdx == 1 ? 192 : kbpsIdx == 3 ? 320 : 256;
        c.save();
        const auto opt = exportOptionsFromConfig();
        const char* ext = opt.format == 1 ? "mp3" : "wav";

        chooser = std::make_unique<juce::FileChooser> (opt.format == 1 ? "Export MP3" : "Export WAV",
                                                      defaultDir (Config::get().songPath).getChildFile (song.title + "." + ext), juce::String ("*.") + ext);
        int flags = juce::FileBrowserComponent::saveMode;
        if (Config::get().confirmOverwrite) flags |= juce::FileBrowserComponent::warnAboutOverwriting;
        chooser->launchAsync (flags, [this, opt, ext] (const juce::FileChooser& fc)
        {
            auto f = fc.getResult();
            if (f == juce::File()) return;
            rememberDir (Config::get().songPath, f);
            juce::String msg;
            renderToFile (f.withFileExtension (ext), msg, opt);
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Export", msg);
        });
    }), true);
}

// ---- stems and loops. Stems: one file per track (everything of that track - its effects, sends and the master chain - and nothing else), all of
// the same length so they line up in any other program. Loop: one file of the chosen slots; seamless folds the tail onto the start.
void MainComponent::exportStems()
{
    const int n = (int) song.order.size();
    juce::StringArray slots;
    for (int i = 0; i < n; ++i)
    {
        const int pi = song.order[(size_t) i];
        const auto nm = pi >= 0 && pi < (int) song.patterns.size() ? song.patterns[(size_t) pi].name : juce::String();
        slots.add (juce::String (i).paddedLeft ('0', 2) + "  " + (nm.isNotEmpty() ? nm : "Pattern " + juce::String (pi)));
    }
    auto* w = new juce::AlertWindow ("Export stems / loop", "Uses the format of Export audio (File > Export audio). Muted tracks and tracks without notes in the range are left out of the stems.",
                                     juce::MessageBoxIconType::NoIcon, this);
    w->addComboBox ("mode", { "Stems: one file per track", "Loop: one file of the chosen slots" }, "What to export");
    w->addComboBox ("from", slots, "From slot");
    w->addComboBox ("to", slots, "To slot (included)");
    w->addComboBox ("tail", { "Seamless: the ring-out is folded onto the start", "Natural: the ring-out follows the end" }, "End of the file");
    w->getComboBoxComponent ("from")->setSelectedItemIndex (0, juce::dontSendNotification);
    w->getComboBoxComponent ("to")->setSelectedItemIndex (n - 1, juce::dontSendNotification);
    w->getComboBoxComponent ("tail")->setSelectedItemIndex (1, juce::dontSendNotification);
    w->addButton ("Export...", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w] (int result)
    {
        if (result != 1) return;
        const bool loopOnly = w->getComboBoxComponent ("mode")->getSelectedItemIndex() == 1;
        const int from = w->getComboBoxComponent ("from")->getSelectedItemIndex(), to = w->getComboBoxComponent ("to")->getSelectedItemIndex();
        const bool seamless = w->getComboBoxComponent ("tail")->getSelectedItemIndex() == 0;
        const auto opt = exportOptionsFromConfig();
        const char* ext = opt.format == 1 ? "mp3" : "wav";
        const auto after = [this, from, to, seamless, loopOnly] (const juce::FileChooser& fc)
        {
            auto f = fc.getResult();
            if (f == juce::File()) return;
            rememberDir (Config::get().songPath, loopOnly ? f : f.getChildFile ("x"));
            juce::String msg;
            exportStemFiles (loopOnly ? f.withFileExtension (exportOptionsFromConfig().format == 1 ? "mp3" : "wav") : f, juce::jmin (from, to), juce::jmax (from, to), seamless, loopOnly, msg);
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Export", msg);
        };
        if (loopOnly)
        {
            chooser = std::make_unique<juce::FileChooser> ("Export loop", defaultDir (Config::get().songPath).getChildFile (song.title + " loop." + ext), juce::String ("*.") + ext);
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | (Config::get().confirmOverwrite ? juce::FileBrowserComponent::warnAboutOverwriting : 0), after);
        }
        else
        {
            chooser = std::make_unique<juce::FileChooser> ("Choose the folder for the stems", defaultDir (Config::get().songPath), "");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, after);
        }
    }), true);
}

// loopOnly: `target` is the file; otherwise it is the folder the stems go into.
bool MainComponent::exportStemFiles (const juce::File& target, int fromSlot, int toSlot, bool seamless, bool loopOnly, juce::String& message)
{
    const auto opt = exportOptionsFromConfig();
    const char* ext = opt.format == 1 ? "mp3" : "wav";
    struct Saved { std::vector<int> order; bool mute[kMaxTracks] {}, solo[kMaxTracks] {}; };
    Saved sv;
    std::vector<int> leaders;
    {
        const juce::ScopedLock sl (song.lock);
        const int n = (int) song.order.size();
        fromSlot = juce::jlimit (0, n - 1, fromSlot); toSlot = juce::jlimit (fromSlot, n - 1, toSlot);
        sv.order = song.order;
        for (int t = 0; t < song.numTracks && t < kMaxTracks; ++t) { sv.mute[t] = song.tracks[t].mute; sv.solo[t] = song.tracks[t].solo; }
        std::vector<int> slice (song.order.begin() + fromSlot, song.order.begin() + toSlot + 1);
        for (int t = 0; t < song.numTracks; ++t)
        {
            if (song.tracks[t].joined || song.tracks[t].mute) continue;
            bool has = false;
            for (int pi : slice)
                if (pi >= 0 && pi < (int) song.patterns.size())
                    for (int r = 0; r < song.patterns[(size_t) pi].numRows && ! has; ++r)
                        for (int k = 0; k < song.columnsOf (t) && ! has; ++k) has = song.patterns[(size_t) pi].at (r, t + k).note >= 0;
            if (has) leaders.push_back (t);
        }
        song.order = slice;
    }
    struct Restore
    {
        MainComponent& mc; Saved& sv;
        ~Restore()
        {
            const juce::ScopedLock sl (mc.song.lock);
            mc.song.order = sv.order;
            for (int t = 0; t < mc.song.numTracks && t < kMaxTracks; ++t) { mc.song.tracks[t].mute = sv.mute[t]; mc.song.tracks[t].solo = sv.solo[t]; }
        }
    } restore { *this, sv };

    if (loopOnly)
    {
        const bool ok = renderToFile (target, message, opt, seamless);
        if (ok) message = "Loop of slots " + juce::String (fromSlot) + " to " + juce::String (toSlot) + ":  " + message;
        return ok;
    }
    if (leaders.empty()) { message = "There are no tracks with notes in that range (muted tracks are skipped)."; return false; }
    target.createDirectory();
    const juce::String base = juce::File::createLegalFileName (song.title.isNotEmpty() ? song.title : juce::String ("Song"));
    int done = 0;
    juce::StringArray failed;
    for (int t : leaders)
    {
        const auto nm = song.tracks[t].name.isNotEmpty() ? song.tracks[t].name : juce::String ("Track");
        statusLbl.setText ("Stem " + juce::String (done + 1) + " of " + juce::String ((int) leaders.size()) + ": " + nm, juce::dontSendNotification);
        statusLbl.repaint(); if (auto* peer = getPeer()) peer->performAnyPendingRepaintsNow();
        {
            const juce::ScopedLock sl (song.lock);
            for (int u = 0; u < song.numTracks; ++u) song.tracks[u].solo = (u == t);
        }
        const auto f = target.getChildFile (juce::File::createLegalFileName (base + " - " + juce::String (t).paddedLeft ('0', 2) + " " + nm)).withFileExtension (ext);
        juce::String msg;
        if (renderToFile (f, msg, opt, seamless)) ++done; else failed.add (nm + ": " + msg);
    }
    statusLbl.setText ("Ready", juce::dontSendNotification);
    message = "Exported " + juce::String (done) + " stem" + (done == 1 ? "" : "s") + " of slots " + juce::String (fromSlot) + " to " + juce::String (toSlot)
              + " into " + target.getFullPathName() + "\nThey all have the same length, so they line up in any program."
              + (failed.isEmpty() ? juce::String() : "\n\nNot exported:\n" + failed.joinIntoString ("\n"));
    return failed.isEmpty();
}

// ---- MIDI export: the whole song (all slots in order) as notes. One MIDI track per song track (a track with several note columns
// becomes several MIDI tracks on the same channel); the tempo is the song's BPM, 480 ticks per beat. Volume column = velocity.
int MainComponent::writeMidiFiles (const juce::File& target, bool onePerTrack, juce::String& message)
{
    std::vector<juce::MidiFile> files;       // one file, or one per track
    std::vector<juce::String> names;
    const int lpb = juce::jmax (1, song.lpb);
    const double ticksPerRow = 480.0 / lpb;
    juce::MidiFile all; all.setTicksPerQuarterNote (480);
    auto tempoTrack = [&] (juce::MidiFile& mf)
    {
        juce::MidiMessageSequence ts;
        ts.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::lround (60000000.0 / juce::jmax (20.0f, song.bpm))), 0.0);
        ts.addEvent (juce::MidiMessage::timeSignatureMetaEvent (song.sigNum, song.sigDen), 0.0);
        mf.addTrack (ts);
    };
    juce::String info;
    int chan = 0, written = 0, tracksWithNotes = 0;
    if (! onePerTrack) tempoTrack (all);
    for (int t = 0; t < song.numTracks; ++t)
    {
        if (song.tracks[t].joined) continue;
        const int cols = song.columnsOf (t);
        const int ch = (chan % 15) + 1 + ((chan % 15) + 1 >= 10 ? 1 : 0);   // channel 10 is left for drums
        ++chan;
        const auto trName = song.tracks[t].name.isNotEmpty() ? song.tracks[t].name : trackName (t);
        std::vector<juce::MidiMessageSequence> seqs;
        for (int k = 0; k < cols; ++k)
        {
            juce::MidiMessageSequence sq;
            juce::MidiMessage nm = juce::MidiMessage::textMetaEvent (3, trName);
            sq.addEvent (nm, 0.0);
            int pending = -1, pendVel = 100; double pendTick = 0.0, pos = 0.0;
            bool any = false;
            auto close = [&] (double tick)
            {
                if (pending < 0) return;
                sq.addEvent (juce::MidiMessage::noteOff (ch, pending), juce::jmax (pendTick + 1.0, tick));
                pending = -1;
            };
            for (int pi : song.order)
            {
                if (pi < 0 || pi >= (int) song.patterns.size()) continue;
                const auto& p = song.patterns[(size_t) pi];
                for (int r = 0; r < p.numRows; ++r, pos += 1.0)
                {
                    const auto& c = p.at (r, t + k);
                    const double tick = std::round (pos * ticksPerRow);
                    if (c.note >= 0)
                    {
                        close (tick);
                        pending = juce::jlimit (0, 127, c.note); pendTick = tick; any = true;
                        pendVel = c.vol >= 0 ? juce::jlimit (1, 127, (int) std::lround (c.vol * 127.0 / 128.0)) : 100;
                        sq.addEvent (juce::MidiMessage::noteOn (ch, pending, (juce::uint8) pendVel), tick);
                    }
                    else if (c.note == kNoteOff) close (tick);
                }
            }
            close (std::round (pos * ticksPerRow));
            sq.sort();
            if (any) seqs.push_back (std::move (sq));
        }
        if (seqs.empty()) continue;
        ++tracksWithNotes;
        if (onePerTrack)
        {
            juce::MidiFile mf; mf.setTicksPerQuarterNote (480);
            tempoTrack (mf);
            for (auto& sq : seqs) mf.addTrack (sq);
            const auto f = target.getChildFile (juce::File::createLegalFileName ((song.title.isNotEmpty() ? song.title : juce::String ("Song")) + " - " + juce::String (t).paddedLeft ('0', 2) + " " + trName)).withFileExtension ("mid");
            f.deleteFile();
            if (auto os = f.createOutputStream()) { if (mf.writeTo (*os, 1)) ++written; }
        }
        else for (auto& sq : seqs) all.addTrack (sq);
    }
    if (! onePerTrack && tracksWithNotes > 0)
    {
        target.deleteFile();
        if (auto os = target.createOutputStream()) { if (all.writeTo (*os, 1)) written = 1; }
    }
    message = tracksWithNotes == 0 ? juce::String ("There are no notes in the song to export.")
            : onePerTrack ? "Wrote " + juce::String (written) + " MIDI files into " + target.getFullPathName()
                          : "Wrote " + juce::String (tracksWithNotes) + " tracks to " + target.getFileName();
    if (tracksWithNotes > 0) message += "\nTempo " + juce::String (song.bpm) + " BPM. Notes only: effects, automation and conditions are not part of a MIDI file.";
    return written;
}

void MainComponent::exportMidi()
{
    auto* w = new juce::AlertWindow ("Export MIDI", "Writes the notes of the whole song (every slot in order) as a standard MIDI file.", juce::MessageBoxIconType::NoIcon, this);
    w->addComboBox ("mode", { "One file with a MIDI track for every song track", "One file per track (into a folder)" }, "What to export");
    w->addButton ("Export...", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w] (int result)
    {
        if (result != 1) return;
        const bool per = w->getComboBoxComponent ("mode")->getSelectedItemIndex() == 1;
        const auto after = [this, per] (const juce::FileChooser& fc)
        {
            auto f = fc.getResult();
            if (f == juce::File()) return;
            rememberDir (Config::get().songPath, per ? f.getChildFile ("x") : f);
            juce::String msg;
            if (per) f.createDirectory();
            writeMidiFiles (per ? f : f.withFileExtension ("mid"), per, msg);
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Export MIDI", msg);
        };
        if (per)
        {
            chooser = std::make_unique<juce::FileChooser> ("Choose the folder for the MIDI files", defaultDir (Config::get().songPath), "");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, after);
        }
        else
        {
            chooser = std::make_unique<juce::FileChooser> ("Export MIDI", defaultDir (Config::get().songPath).getChildFile (song.title + ".mid"), "*.mid");
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | (Config::get().confirmOverwrite ? juce::FileBrowserComponent::warnAboutOverwriting : 0), after);
        }
    }), true);
}

void MainComponent::saveAudioState()
{
    if (auto xml = deviceManager.createStateXml())
        Config::get().audioState = xml->toString();
    Config::get().save();
}

//==============================================================================
// Note columns (polyphony) and the piano roll window.
// A MIDI file dropped on a track (pattern editor or lane view): its notes go on that track (and the tracks after it, one per MIDI track), from
// the drop position on. See importMidi.
void MainComponent::dropMidiFile (const juce::File& f, int track, int orderSlot, int row)
{
    juce::MidiFile mf;
    juce::FileInputStream in (f);
    if (! in.openedOk() || ! mf.readFrom (in))
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "MIDI file", "Could not read " + f.getFileName());
        return;
    }
    engine.stop();
    // first the note columns the chords need (they move the tracks to the right), then the notes as one undoable step
    const bool onePattern = song.order.size() <= 1;
    const auto pre = importMidi (song, mf, track, orderSlot, row, grid.currentInst, true, [this] (int lead) { const int c = song.columnsOf (lead); addColumn (lead, true); return song.columnsOf (lead) > c; }, true);
    if (! pre.ok) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "MIDI file", pre.error); return; }
    MidiImportResult res;
    grid.edit ([&] (Pattern&) { res = importMidi (song, mf, track, orderSlot, row, grid.currentInst, false, {}, true); });
    if (pre.columnsAdded > 0) { mixer.rebuild(); pluginsChanged(); }
    refreshStructure();
    grid.clampCursor();
    grid.repaint(); laneView.repaint();
    juce::String msg = "Imported " + juce::String (res.notes) + " notes from " + f.getFileName() + " onto " + juce::String (res.tracks) + (res.tracks == 1 ? " track" : " tracks")
                     + " (" + juce::String (res.rows) + " rows)";
    if (pre.columnsAdded > 0) msg << ", added " << pre.columnsAdded << (pre.columnsAdded == 1 ? " note column" : " note columns") << " for chords";
    if (res.dropped > 0) msg << ". " << res.dropped << " notes did not fit (the song ends there, or more than 8 notes at once)";
    if (res.skippedTracks > 0) msg << ". " << res.skippedTracks << " MIDI tracks had no song track left";
    statusLbl.setText (msg, juce::dontSendNotification);
    if (onePattern)   // (0.3.264) into an empty song of one pattern: the time signature of the file too
    {
        juce::MidiMessageSequence sig; mf.findAllTimeSigEvents (sig);
        if (sig.getNumEvents() > 0)
        {
            int n = 4, d = 4; sig.getEventPointer (0)->message.getTimeSignatureInfo (n, d);
            if (n >= 1 && n <= 32 && (d == 2 || d == 4 || d == 8 || d == 16) && (n != song.sigNum || d != song.sigDen) && song.lpb * 4 * n % d == 0) info.setMeter (n, d);
        }
    }
    if (res.fileBpm > 0.0 && std::abs (res.fileBpm - (double) song.bpm) > 0.5)
    {
        const double fb = juce::jlimit (32.0, 300.0, res.fileBpm);
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "MIDI tempo", "The MIDI file is at " + juce::String (fb, 1) + " BPM; the song is at " + juce::String (song.bpm, 1) + " BPM. Set the song to the tempo of the file?", "Set tempo", "Keep", nullptr,
                                            juce::ModalCallbackFunction::create ([this, fb] (int r) { if (r != 0) { { const juce::ScopedLock sl (song.lock); song.bpm = (float) fb; } refreshStructure(); } }));
    }
}

void MainComponent::importMidiDialog()
{
    chooser = std::make_unique<juce::FileChooser> ("Import MIDI file", defaultDir (Config::get().songPath), "*.mid;*.midi");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (f != juce::File()) dropMidiFile (f, grid.cursorTrack, grid.orderIndex, grid.cursorRow);
    });
}

void MainComponent::addColumn (int track, bool live)
{
    const int leader = song.leaderOf (juce::jlimit (0, song.numTracks - 1, track)), cols = song.columnsOf (leader), at = leader + cols;
    if (song.numTracks >= kMaxTracks || cols >= 8) { statusLbl.setText ("No more note columns possible (8 per track, 128 in total)", juce::dontSendNotification); return; }
    auto from = trackedit::all (song); from.insert (from.begin() + at, kNewColumn);
    editTracks (from, "note column", live ? -1 : at);   // (live: a column added while recording a chord: the cursor stays. The song plays on.)
    if (! live) { grid.field = 0; grid.repaint(); }
}

void MainComponent::removeColumn (int track)
{
    const int leader = song.leaderOf (juce::jlimit (0, song.numTracks - 1, track));
    if (song.columnsOf (leader) <= 1) return;
    const int last = leader + song.columnsOf (leader) - 1;
    bool hasNotes = false;
    for (auto& p : song.patterns)
        for (int r = 0; r < p.numRows && ! hasNotes; ++r) hasNotes = p.at (r, last).note != kNone;
    if (! hasNotes) { doRemoveColumn (leader); return; }
    juce::ignoreUnused (hasNotes);
    doRemoveColumn (leader); statusLbl.setText ("Removed the last note column of " + trackTitle (song, leader) + " with its notes   (Ctrl+Z takes it back)", juce::dontSendNotification);
   #if 0   // (a question before 0.3.266, when it could not be taken back)
    juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::WarningIcon, "Remove note column",
                                        "The last note column of " + trackName (leader) + " contains notes. Remove it anyway?", "Remove", "Cancel", nullptr,
                                        juce::ModalCallbackFunction::create ([this, leader] (int r) { if (r != 0) doRemoveColumn (leader); }));
   #endif
}

void MainComponent::doRemoveColumn (int track)
{
    const int leader = song.leaderOf (juce::jlimit (0, song.numTracks - 1, track)), cols = song.columnsOf (leader);
    if (cols <= 1) return;
    const int removed = leader + cols - 1, c = grid.cursorTrack;
    auto from = trackedit::all (song); from.erase (from.begin() + removed);
    editTracks (from, "note column", c >= removed ? c - 1 : c);
}

bool MainComponent::openEffectWindow (int track, int slot, juce::Rectangle<int> anchor, AutomateFn automate)
{
    for (auto* w : fxWindows)
        if (w->showsSlot (track, slot))   // one window per slot
        {
            w->getEditor().sync();
            w->setVisible (true);
            if (w->isMinimised()) w->setMinimised (false);
            w->toFront (true);
            return true;
        }
    // a window that showed this slot with the effect it had before goes now; the new one takes its place
    juce::Point<int> oldPlace;
    bool replaces = false;
    for (auto* w : fxWindows)
        if (w->isVisible() && ! w->getEditor().stillValid() && w->getEditor().getTrack() == track && w->getEditor().getSlot() == slot)
        {
            oldPlace = w->getPosition(); replaces = true;
            w->dismiss();
        }
    std::vector<juce::Point<int>> taken;
    for (auto* w : fxWindows) if (w->isVisible()) taken.push_back (w->getPosition());
    const auto ref = juce::Component::SafePointer<MainComponent> (this);
    auto* win = fxWindows.add (new EffectWindow (song, track, slot, std::move (automate), [ref] (EffectWindow* w)
    {
        juce::MessageManager::callAsync ([ref, w]
        {
            if (ref != nullptr && ref->fxWindows.contains (w)) ref->fxWindows.removeObject (w);
        });
    }, [ref] (const juce::KeyPress& k) { return ref != nullptr && ref->effectWindowKey (k); },
       [ref] { if (ref != nullptr) { ref->mixer.refresh(); if (ref->rackWin != nullptr) ref->rackWin->refreshAll(); } }));
    if (replaces) win->showAt (oldPlace);
    else win->showBeside (anchor, taken);
    return true;
}

// Keys an effect window does not use: the main shortcuts for playing, undo, files and views; nothing that edits a pattern or a sample out of sight
bool MainComponent::effectWindowKey (const juce::KeyPress& key)
{
    const auto* e = Shortcuts::get().find (key);
    if (e == nullptr) return false;
    const juce::String id (e->id);
    const bool passOn = id.startsWith ("play.") || id.startsWith ("view.") || id.startsWith ("file.") || id == "sound.toggle" || id == "edit.undo" || id == "edit.redo";
    return passOn && runCommand (id);
}

void MainComponent::openTrackEq (int track)
{
    const int leader = song.leaderOf (juce::jlimit (0, juce::jmax (0, song.numTracks - 1), track));
    for (auto* w : eqWindows)
        if (w->getLeader() == leader) { w->toFront (true); return; }
    eqWindows.add (new TrackEqWindow (song, leader, [ref = juce::Component::SafePointer<MainComponent> (this)] (TrackEqWindow* w)
    {
        juce::MessageManager::callAsync ([ref, w]
        {
            if (ref != nullptr && ref->eqWindows.contains (w)) ref->eqWindows.removeObject (w);
        });
    }, [ref = juce::Component::SafePointer<MainComponent> (this)] { if (ref != nullptr) ref->grid.repaint(); }));
}

void MainComponent::openPianoRoll (int track, int pattern)
{
    const int leader = song.leaderOf (juce::jlimit (0, juce::jmax (0, song.numTracks - 1), track));
    if (pattern >= (int) song.patterns.size()) pattern = -1;
    for (auto* w : rollWindows)
        if (w->getLeader() == leader && w->getFixedPattern() == pattern) { w->toFront (true); return; }
    rollWindows.add (new PianoRollWindow (song, engine, grid, leader, pattern, [ref = juce::Component::SafePointer<MainComponent> (this)] (PianoRollWindow* w)
    {
        juce::MessageManager::callAsync ([ref, w]
        {
            if (ref != nullptr && ref->rollWindows.contains (w)) ref->rollWindows.removeObject (w);
        });
    }));
    auto* roll = rollWindows.getLast()->getRoll();
    roll->onPickAutomation = [this] (int t) { showAutomationMenu (t); };
    roll->onParamLabel = [this] (int lt, int p) { ParamDef pd {}; juce::String l; return describeAny (song, engine, lt, p, pd, l) ? l : juce::String ("(not available)"); };
    roll->onAutoChanged = [this] { autoView.patternChanged(); grid.repaint(); laneView.repaint(); };
    roll->onNeedColumn = [this, leader]
    {
        const int before = song.columnsOf (leader);
        if (before >= 8 || song.numTracks >= kMaxTracks) return false;
        addColumn (leader);
        return song.columnsOf (leader) > before;
    };
}

//==============================================================================
// Which instrument (and so which plug-in) plays on which track.
void MainComponent::assignTrackInstrument (int track, int inst)
{
    if (track < 0 || track >= song.numTracks) return;
    {
        const juce::ScopedLock sl (song.lock);
        song.tracks[song.leaderOf (track)].inst = inst < (int) song.instruments.size() ? inst : -1;
    }
    if (inst >= 0) selectInstrument (inst);
    grid.repaint();
    mixer.refresh();
}

void MainComponent::showMixRouteMenu (int t)
{
    if (t < 0 || t >= song.numTracks) return;
    t = song.leaderOf (t);
    juce::PopupMenu m;
    m.addSectionHeader ("Mixer channel for " + trackName (t));
    const int cur = song.tracks[t].mixOut;
    m.addItem (9300, "Its own channel (" + juce::String (mixerNumberOf (song, t)) + ")", true, cur < 0 || song.mixLane (t) == t);
    int n = 0;
    for (int k = 0; k < song.numTracks; ++k)
    {
        if (song.tracks[k].joined) continue;
        ++n;
        if (k == t) continue;
        const auto& tr = song.tracks[k];
        m.addItem (9301 + k, "Play through channel " + juce::String (n) + ":  " + (tr.name.isNotEmpty() ? tr.name : trackName (k)), tr.mixOut < 0 || song.mixLane (k) == k, cur == k);
    }
    m.addSectionHeader ("The sound joins that strip before its effects and fader.");
    m.showMenuAsync (juce::PopupMenu::Options(), [this, t] (int r)
    {
        if (r < 9300) return;
        {
            const juce::ScopedLock sl (song.lock);
            song.tracks[t].mixOut = r == 9300 ? -1 : r - 9301;
        }
        mixer.refresh(); trackMap.repaint(); grid.repaint(); laneView.repaint(); sessionView.repaint();
    });
}

void MainComponent::showTrackMenu (int t)
{
    if (t < 0 || t >= song.numTracks) return;
    juce::PopupMenu m;
    t = song.leaderOf (t);
    const int cur = song.tracks[t].inst;
    m.addSectionHeader ("Instrument for " + trackName (t));
    m.addItem (9000, "None (use the selected instrument)", true, cur < 0);
    for (int i = 0; i < (int) song.instruments.size(); ++i)
    {
        const auto& in = song.instruments[(size_t) i];
        auto label = idxText (i) + "  " + in.name;
        if (in.type == Instrument::Plugin) label += "   [" + pluginFormatName (in.plugin) + "]";
        else if (in.type == Instrument::Hardware) label += "   [MIDI out: " + (in.hwPort.isEmpty() ? juce::String ("no port") : in.hwPort) + "]";
        m.addItem (10000 + i, label, true, i == cur);
    }
    m.addSeparator();
    const bool hasInst = cur >= 0 && cur < (int) song.instruments.size();
    m.addItem (9001, "New plug-in instrument for this track...");
    m.addItem (9002, "Change the plug-in of this instrument...", hasInst);
    m.addItem (9003, "Show plug-in window", hasInst && engine.getInstrumentPlugin (cur) != nullptr);
    m.addSeparator();
    addTrackItems (m, t);
    m.addItem (9200, "Play through another mixer channel...");
    m.addItem (9004, "Set all notes in this pattern to this instrument", hasInst);
    m.addItem (9005, "Set all notes on this track (every pattern) to this instrument", hasInst);
    m.addSeparator();
    {
        const auto& trk = song.tracks[t];
        const bool frozen = trk.freezeInst >= 0 && trk.freezeInst < (int) song.instruments.size();
        if (! frozen) m.addItem (9100, "Freeze track: render it to audio (players without your plug-ins hear it)");
        else
        {
            const auto& fi = song.instruments[(size_t) trk.freezeInst];
            const bool stale = isFreezeStale (t);
            m.addSectionHeader (juce::String ("Frozen") + (fi.owner.isNotEmpty() ? " by " + fi.owner : juce::String()) + (stale ? "  -  out of date" : ""));
            m.addItem (9100, stale ? "Freeze again (the notes or effects changed since)" : "Freeze again");
            m.addItem (9101, "Unfreeze: delete the audio, the track plays live again");
            m.addItem (9103, "Unfreeze, but keep the audio as a sample in the instrument list");
            m.addItem (9102, "Play this track live on this computer (not the frozen audio)", true, playLiveTrack[t]);
        }
    }
    m.showMenuAsync (juce::PopupMenu::Options(), [this, t, cur] (int r)
    {
        if (r >= TrackInsBefore && r <= TrackDelete) { trackCommand (r, t); return; }
        if (r == 9200) { showMixRouteMenu (t); return; }
        if (r == 9100) { freezeTrack (t); return; }
        if (r == 9101) { unfreezeTrack (t); return; }
        if (r == 9103) { unfreezeTrack (t, true); return; }
        if (r == 9102) { playLiveTrack[t] = ! playLiveTrack[t]; updateFrozenFlags(); return; }
        if (r == 9004 || r == 9005)
        {
            // one-time rewrite of the instrument of every note on the track (all its note columns); steps can still be changed afterwards
            const int last = t + song.columnsOf (t) - 1;
            auto apply = [t, last, cur] (Pattern& pp)
            {
                for (int row = 0; row < pp.numRows; ++row)
                    for (int c = t; c <= last; ++c)
                        if (pp.at (row, c).note >= 0) pp.at (row, c).inst = cur;
            };
            if (cur < 0 || cur >= (int) song.instruments.size()) return;
            auto* shown = grid.pat();
            grid.edit (apply);                       // the pattern on screen: can be undone
            if (r == 9005)
            {
                const juce::ScopedLock sl (song.lock);
                for (auto& pp : song.patterns)
                    if (&pp != shown) apply (pp);
            }
            grid.repaint();
            return;
        }
        if (r == 9000) assignTrackInstrument (t, -1);
        else if (r >= 10000) assignTrackInstrument (t, r - 10000);
        else if (r == 9001) addPluginInstrument (t);
        else if (r == 9002) replacePlugin (cur);
        else if (r == 9003) openInstrumentEditor (cur);
    });
}

// Back to a plain synth: drops a hosted plug-in and/or a sample, keeping the name and every note written for it.
static void makeSynth (Song& song, Engine& engine, PluginHost& plugins, int row)
{
    if (auto* old = engine.getInstrumentPlugin (row)) plugins.closeEditor (old);
    engine.setInstrumentPlugin (row, nullptr);
    const juce::ScopedLock sl (song.lock);
    auto& in = song.instruments[(size_t) row];
    in.type = Instrument::Synth;
    in.plugin = PluginRef {};
    in.sample.setSize (0, 0);
    in.source = {};
    in.loopStart = in.loopEnd = 0;
}

void MainComponent::showInstrumentMenu (int row)
{
    if (row < 0 || row >= (int) song.instruments.size()) return;
    const auto type = song.instruments[(size_t) row].type;
    const bool isPlug = type == Instrument::Plugin;
    juce::PopupMenu m;
    m.addItem (5, isPlug ? "Show plug-in window" : type == Instrument::Hardware ? "Edit ext.Hardware (port, channel, controllers)..." : type == Instrument::Sampler ? "Edit sample..." : "Edit synth...", ! isPlug || engine.getInstrumentPlugin (row) != nullptr);
    m.addSeparator();
    m.addItem (6, type == Instrument::Sampler ? "Replace sample..." : "Replace with a sample...");
    m.addItem (1, isPlug ? "Change plug-in..." : "Replace with a plug-in...");
    m.addItem (4, "Convert to a synth", type != Instrument::Synth);
    m.addItem (10, "Convert to ext.Hardware (MIDI out to a synth or drum machine)", type != Instrument::Hardware);
    m.addItem (11, "New ext.Hardware instrument...");
    if (type == Instrument::Sampler)
        m.addItem (9, "Convert to a granular synth", ! song.instruments[(size_t) row].frozen && song.instruments[(size_t) row].sample.getNumSamples() >= 64);
    m.addSeparator();
    m.addItem (3, "Use on the current track (" + trackName (grid.cursorTrack) + ")");
    m.addSeparator();
    if (coop.getRole() != CoopSession::Role::None)
        m.addItem (8, "Mark as mine (co-op owner: " + coop.getMyName() + ")");
    m.addItem (7, "Remove instrument...");
    m.showMenuAsync (juce::PopupMenu::Options(), [this, row] (int r)
    {
        if (r == 1) replacePlugin (row);
        else if (r == 5) openInstrumentEditor (row);
        else if (r == 6) replaceSample (row);
        else if (r == 3) assignTrackInstrument (grid.cursorTrack, row);
        else if (r == 7) removeInstrument (row);
        else if (r == 8)
        {
            { const juce::ScopedLock sl (song.lock); if (row < (int) song.instruments.size()) song.instruments[(size_t) row].owner = coop.getMyName(); }
            instList.refresh (row);
        }
        else if (r == 11) addHardwareInstrument();
        else if (r == 10)
        {
            makeSynth (song, engine, plugins, row);
            { const juce::ScopedLock sl (song.lock); song.instruments[(size_t) row].type = Instrument::Hardware; }
            instList.refresh (row);
            sampleView.setInstrument (row);
            pluginsChanged();
            openHardwareEditor (row);
        }
        else if (r == 9)
        {
            if (sampleView.toGranular (row) && sampleView.onConverted) sampleView.onConverted (row);
        }
        else if (r == 4)
        {
            makeSynth (song, engine, plugins, row);
            instList.refresh (row);
            sampleView.setInstrument (row);
            pluginsChanged();
        }
    });
}

// The "Replace..." button: straight to the file dialog / plug-in picker, or a choice for a synth.
void MainComponent::showReplaceMenu (int row)
{
    if (row < 0 || row >= (int) song.instruments.size()) return;
    const auto type = song.instruments[(size_t) row].type;
    if (type == Instrument::Sampler) { replaceSample (row); return; }
    if (type == Instrument::Plugin) { replacePlugin (row); return; }
    juce::PopupMenu m;
    m.addItem (1, "Replace with a sample...");
    m.addItem (2, "Replace with a plug-in...");
    m.showMenuAsync (juce::PopupMenu::Options(), [this, row] (int r) { if (r == 1) replaceSample (row); else if (r == 2) replacePlugin (row); });
}

// Loads a new sample into an existing instrument; the name, volume and all notes written for it stay.
void MainComponent::replaceSample (int inst)
{
    if (inst < 0 || inst >= (int) song.instruments.size()) return;
    chooseSample ("Replace sample", [this, inst] (const juce::File& f) { replaceSampleFile (inst, f); });
}

void MainComponent::replaceSampleFile (int inst, const juce::File& f)
{
    if (! f.existsAsFile() || inst < 0 || inst >= (int) song.instruments.size()) return;
    Instrument in;
    juce::String tempoMsg;
    if (! in.loadSource (f.getFullPathName()))
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Replace sample", "Could not read " + f.getFileName());
        return;
    }
    if (auto* old = engine.getInstrumentPlugin (inst)) plugins.closeEditor (old);
    engine.setInstrumentPlugin (inst, nullptr);
    {
        const juce::ScopedLock sl (song.lock);
        auto& dst = song.instruments[(size_t) inst];
        const bool wasSampler = dst.type == Instrument::Sampler;
        const auto keepName = dst.name;
        const float keepGain = dst.gain;
        tempoMsg = autoTempo (in, f);
        dst = std::move (in);
        dst.plugin = PluginRef {};
        dst.name = wasSampler ? keepName : f.getFileNameWithoutExtension();
        dst.gain = wasSampler ? keepGain : 0.8f;
    }
    rememberDir (Config::get().samplePath, f);
    instList.refresh (inst);
    sampleView.setInstrument (inst);
    pluginsChanged();
    refreshView();
    if (tempoMsg.isNotEmpty()) statusLbl.setText (tempoMsg, juce::dontSendNotification);
}

// Swaps the plug-in behind an existing instrument, so every note already written for it plays the new sound.
void MainComponent::replacePlugin (int inst)
{
    if (inst < 0 || inst >= (int) song.instruments.size() || inst >= kMaxInstruments) return;
    launchPluginPicker (plugins, true, [this, inst] (const juce::PluginDescription& d)
    {
        plugins.createInstance (d, [this, inst, d] (std::unique_ptr<juce::AudioPluginInstance> p, const juce::String& err)
        {
            if (p == nullptr)
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Plug-in", "Could not load " + d.name + ":\n" + err);
                return;
            }
            if (inst >= (int) song.instruments.size()) return;
            if (auto* old = engine.getInstrumentPlugin (inst)) plugins.closeEditor (old);
            {
                const juce::ScopedLock sl (song.lock);
                auto& in = song.instruments[(size_t) inst];
                const bool autoName = in.type != Instrument::Plugin || in.name == in.plugin.name || in.name.isEmpty() || in.name.startsWith ("Synth ");
                in.type = Instrument::Plugin;
                in.plugin.desc = descToXml (d);
                in.plugin.name = d.name;
                in.plugin.state.reset();
                if (autoName) in.name = d.name;
            }
            auto* raw = p.get();
            engine.setInstrumentPlugin (inst, std::move (p));
            instList.refresh (inst);
            pluginsChanged();
            refreshView();
            plugins.showEditor (raw, d.name, trackBarFor (raw));
        });
    });
}

// A readable list of every plug-in the song uses: where it plays, its format and whether it loaded.
void MainComponent::showSongPlugins()
{
    juce::String t;
    t << "Plug-ins used in \"" << song.title << "\"" << juce::newLine << juce::newLine << "INSTRUMENTS" << juce::newLine;
    bool any = false;
    for (int i = 0; i < (int) song.instruments.size(); ++i)
    {
        const auto& in = song.instruments[(size_t) i];
        if (in.type != Instrument::Plugin) continue;
        any = true;
        juce::StringArray tracks;
        for (int tr = 0; tr < song.numTracks; ++tr)
        {
            bool used = song.tracks[tr].inst == i;
            for (auto& p : song.patterns)
                for (int r = 0; r < p.numRows && ! used; ++r)
                {
                    const auto& c = p.at (r, tr);
                    used = c.note >= 0 && c.inst == i;
                }
            if (used) tracks.add (trackName (tr));
        }
        t << " " << idxText (i) << "  " << in.name << juce::newLine
          << "      " << in.plugin.name << "   [" << pluginFormatName (in.plugin) << "]   "
          << (engine.getInstrumentPlugin (i) != nullptr ? "loaded" : "NOT LOADED") << juce::newLine
          << "      " << pluginFilePath (in.plugin) << juce::newLine
          << "      tracks: " << (tracks.isEmpty() ? juce::String ("not used") : tracks.joinIntoString (", ")) << juce::newLine;
    }
    if (! any) t << " none" << juce::newLine;
    t << juce::newLine << "MIXER EFFECTS" << juce::newLine;
    bool anyFx = false;
    for (int tr = -1; tr < song.numTracks; ++tr)
        for (int s = 0; s < kNumFxSlots; ++s)
        {
            const auto& fx = slotRef (song, tr, s);
            if (fx.type != kPluginFx) continue;
            anyFx = true;
            t << " " << (tr < 0 ? juce::String ("Master") : trackName (tr)) << " Fx" << (s + 1) << "   " << fx.plugin.name
              << "   [" << pluginFormatName (fx.plugin) << "]   " << (engine.getFxPlugin (tr, s) != nullptr ? "loaded" : "NOT LOADED") << juce::newLine;
        }
    for (int r = 0; r < kMaxRacks; ++r)
        for (int s = 0; s < kNumFxSlots; ++s)
        {
            const auto& fx = song.racks[r].fx[s];
            if (fx.type != kPluginFx) continue;
            anyFx = true;
            t << " FX rack " << song.racks[r].name << " Fx" << (s + 1) << "   " << fx.plugin.name
              << "   [" << pluginFormatName (fx.plugin) << "]   " << (engine.getFxPlugin (rackAddr (r), s) != nullptr ? "loaded" : "NOT LOADED") << juce::newLine;
        }
    if (! anyFx) t << " none" << juce::newLine;

    auto* ed = new juce::TextEditor();
    ed->setMultiLine (true, false);
    ed->setReadOnly (true);
    ed->setFont (monoFont (13.0f));
    ed->setText (t, false);
    ed->setSize (700, 460);
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (ed);
    o.dialogTitle = "Plug-ins in this song";
    o.dialogBackgroundColour = Config::get().theme().card;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = true;
    o.launchAsync();
}

// Which parameter of a track the pattern view edits: volume, pan, every effect parameter, plug-in parameters.
void MainComponent::showAutomationMenu (int leader)
{
    struct Pick { int laneTrack, param; };
    auto picks = std::make_shared<std::vector<Pick>>();
    juce::PopupMenu m;
    auto add = [&] (juce::PopupMenu& mm, const juce::String& name, int lt, int param)
    {
        picks->push_back ({ lt, param });
        mm.addItem ((int) picks->size(), (grid.hasAutomation (lt, param) ? juce::String (juce::CharPointer_UTF8 ("\xe2\x97\x8f  ")) : juce::String ("      ")) + name, true, grid.isAutomationTarget (leader, lt, param));
    };
    auto addPlugin = [&] (juce::PopupMenu& mm, juce::AudioPluginInstance* pl, int lt, int unit)
    {
        const auto& ps = pl->getParameters();
        for (int i = 0; i < ps.size() && i < kPluginParamStride && i < 400; ++i)
            if (ps.getUnchecked (i)->isAutomatable()) add (mm, ps.getUnchecked (i)->getName (40), lt, pluginParamId (unit, i));
    };
    m.addSectionHeader (trackName (leader) + " automation");
    add (m, "Volume", leader, 0);
    add (m, "Pan", leader, 1);
    m.addSeparator();
    for (int s = 0; s < kNumFxSlots; ++s)
    {
        const auto& fx = song.tracks[leader].fx[s];
        if (fx.type == 0) continue;
        juce::PopupMenu sub;
        if (fx.type == kPluginFx)
        {
            auto* pl = engine.getFxPlugin (leader, s);
            if (pl == nullptr) continue;
            addPlugin (sub, pl, leader, s);
            m.addSubMenu ("Fx" + juce::String (s + 1) + ":  " + fx.plugin.name, sub);
        }
        else
        {
            const auto& def = effectDef (fx.type);
            for (int k = 0; k < def.numParams; ++k) add (sub, def.params[k].name, leader, fxParamId (s, k));
            m.addSubMenu ("Fx" + juce::String (s + 1) + ":  " + def.name, sub);
        }
    }
    const int inst = song.tracks[leader].inst;
    if (auto* pl = engine.getInstrumentPlugin (inst))
    {
        juce::PopupMenu sub;
        addPlugin (sub, pl, kInstrumentTrack, inst);
        m.addSubMenu ("Instrument:  " + song.instruments[(size_t) inst].name, sub);
    }
    m.showMenuAsync (juce::PopupMenu::Options(), [this, leader, picks] (int id)
    {
        if (id <= 0 || id > (int) picks->size()) return;
        const auto pk = (*picks)[(size_t) id - 1];
        autoView.showParam (pk.laneTrack, pk.param); // makes sure the parameter has an envelope (flat at its current value)
        grid.setAutomationTarget (leader, pk.laneTrack, pk.param);
        grid.repaint();
    });
}

void MainComponent::showRackWindow()
{
    if (rackWin == nullptr)
        rackWin = std::make_unique<RackWindow> (song, [this] (int t, int s, PluginAction a) { fxPluginAction (t, s, a); });
    else
        rackWin->refreshAll();
    rackWin->setVisible (true);
    rackWin->toFront (true);
}

namespace
{
// The sound of a live take (video export with the camera): the rendered song on the sound card in place of the program's own sound
class TakeMonitor : public VisMonitor, private juce::AudioIODeviceCallback
{
public:
    TakeMonitor (juce::AudioDeviceManager& m, juce::AudioIODeviceCallback& ownPlayer, juce::AudioIODeviceCallback& ownDiag, std::shared_ptr<const VisExportAudio> a, float g)
        : manager (m), player (ownPlayer), diag (ownDiag), audio (std::move (a)), gain (g)
    {
        manager.removeAudioCallback (&diag);
        manager.removeAudioCallback (&player);
        manager.addAudioCallback (this);
    }
    ~TakeMonitor() override { detach(); }
    void start() override { startMs = juce::Time::getMillisecondCounterHiRes(); running = true; }
    double seconds() const override
    {
        if (! running) return 0.0;
        const double now = juce::Time::getMillisecondCounterHiRes();
        const juce::SpinLock::ScopedLockType sl (clock);
        // no block yet, or the device stopped calling: the clock of the computer goes on
        if (blockMs <= 0.0) return juce::jmax (0.0, (now - startMs.load()) / 1000.0 - 0.2);
        return juce::jmax (0.0, blockSec + (now - blockMs) / 1000.0 - latency);
    }
    void detach() override
    {
        if (detached) return;
        detached = true;
        manager.removeAudioCallback (this);
        manager.addAudioCallback (&player);
        manager.addAudioCallback (&diag);
    }

private:
    void audioDeviceAboutToStart (juce::AudioIODevice* d) override
    {
        deviceRate = d->getCurrentSampleRate() > 0.0 ? d->getCurrentSampleRate() : 48000.0;
        latency = (double) d->getOutputLatencyInSamples() / deviceRate;
    }
    void audioDeviceStopped() override {}
    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const* out, int numOut, int n, const juce::AudioIODeviceCallbackContext&) override
    {
        for (int c = 0; c < numOut; ++c) if (out[c] != nullptr) juce::FloatVectorOperations::clear (out[c], n);
        if (! running) return;
        {
            const juce::SpinLock::ScopedLockType sl (clock);
            blockSec = pos / audio->sampleRate;
            blockMs = juce::Time::getMillisecondCounterHiRes();
        }
        const double step = audio->sampleRate / deviceRate;
        const auto length = audio->length();
        for (int i = 0; i < n; ++i, pos += step)
        {
            const auto k = (juce::int64) pos;
            if (k + 1 >= length) continue;
            const float f = (float) (pos - (double) k);
            for (int c = 0; c < juce::jmin (2, numOut); ++c)
            {
                if (out[c] == nullptr) continue;
                const auto& s = c == 0 ? audio->l : audio->r;
                out[c][i] = gain * (s[(size_t) k] + (s[(size_t) k + 1] - s[(size_t) k]) * f);
            }
        }
    }

    juce::AudioDeviceManager& manager;
    juce::AudioIODeviceCallback& player;
    juce::AudioIODeviceCallback& diag;
    std::shared_ptr<const VisExportAudio> audio;
    const float gain;
    double deviceRate = 48000.0, latency = 0.0, pos = 0.0, blockSec = 0.0, blockMs = 0.0;
    std::atomic<double> startMs { 0.0 };
    std::atomic<bool> running { false };
    bool detached = false;
    mutable juce::SpinLock clock;
};
} // namespace

// The Visual synth. In its window the keys for playing and stopping work (and Enter); the others stay with the pattern editor.
VisualSynth& MainComponent::visualSynth()
{
    if (visuals == nullptr)
        visuals = std::make_unique<VisualSynth> (song, engine,
                                                 [this] (const juce::KeyPress& k)
                                                 {
                                                     if (k == juce::KeyPress (juce::KeyPress::returnKey)) { togglePlay(); return true; }
                                                     const auto* e = Shortcuts::get().find (k);
                                                     return e != nullptr && (e->id.startsWith ("play.") || e->id == "file.save") && runCommand (e->id);
                                                 },
                                                 [this] { togglePlay(); });
    if (visuals->renderAudio == nullptr)
        visuals->renderAudio = [this] (int fromOrder, std::function<bool (int, int, double)> keep, bool tail, VisExportAudio& out, juce::String& msg)
        { return renderForVideo (fromOrder, std::move (keep), tail, out, msg); };
    if (visuals->playMonitor == nullptr)
        visuals->playMonitor = [this] (std::shared_ptr<const VisExportAudio> a) -> std::unique_ptr<VisMonitor>
        {
            if (deviceManager.getCurrentAudioDevice() == nullptr) return nullptr;
            engine.stop();
            return std::make_unique<TakeMonitor> (deviceManager, player, diag, std::move (a), muteTakeMonitor ? 0.0f : 1.0f);
        };
    return *visuals;
}

// Makes the drum tracks of a beat kit under the cursor (instruments, names) and says which lane and instrument each drum has. Used by the beat generator and audio to notes.
bool MainComponent::prepareBeatLanes (std::array<int, kBeatVoices>& lanes, std::array<int, kBeatVoices>& inst, int voices, const juce::String& kit)
{
    static const char* baseNames[kBeatVoices] = { "Kick", "Snare", "Hihat", "Rim", "Open hat", "Clap" };
    static const char* kinds[kBeatVoices] = { "kick", "snare", "hat", "rim", "ohat", "clap" };
    // the kit is part of the instrument's source, so a different kit gets its own instruments (909 keeps the plain names)
    const juce::String suffix = kit == "909" ? juce::String() : ":" + kit;
    juce::String names[kBeatVoices], srcs[kBeatVoices];
    for (int k = 0; k < kBeatVoices; ++k)
    {
        srcs[k] = "builtin:" + juce::String (kinds[k]) + suffix;
        names[k] = juce::String (baseNames[k]) + (kit == "909" ? juce::String() : " " + kit);
    }
    static const float gains[kBeatVoices] = { 0.9f, 0.85f, 0.55f, 0.7f, 0.55f, 0.75f };
    // The user's own samples for this kit (beat generator > Samples...) replace the built-in drums. They are read here, before
    // the song is locked; a file that is missing or cannot be read falls back to the built-in sound.
    std::unique_ptr<Instrument> own[kBeatVoices];
    int kitIdx = 0;
    for (int i = 0; i < 5; ++i) if (kit == beatKits()[i]) kitIdx = i;
    for (int k = 0; k < juce::jlimit (4, kBeatVoices, voices); ++k)
    {
        const auto path = Config::get().beatSamples[kitIdx][k];
        if (path.isEmpty() || ! juce::File (path).existsAsFile()) continue;
        bool have = false;
        for (auto& in : song.instruments) if (in.type == Instrument::Sampler && in.source == path) have = true;
        if (! have)
        {
            auto in = std::make_unique<Instrument>();
            if (! in->loadSource (path)) continue;
            in->name = juce::String (baseNames[k]) + " - " + juce::File (path).getFileNameWithoutExtension();
            in->gain = 0.8f;
            own[k] = std::move (in);
        }
        srcs[k] = path;
    }
    {
        const juce::ScopedLock sl (song.lock);
        int t = song.leaderOf (juce::jlimit (0, juce::jmax (0, song.numTracks - 1), grid.cursorTrack));
        for (int k = 0; k < juce::jlimit (4, kBeatVoices, voices); ++k)
        {
            if (t >= kMaxTracks) return false;
            if (t >= song.numTracks) song.numTracks = t + 1;
            int idx = -1;
            for (int i = 0; i < (int) song.instruments.size(); ++i)
                if (song.instruments[(size_t) i].type == Instrument::Sampler && song.instruments[(size_t) i].source == srcs[k]) { idx = i; break; }
            if (idx < 0 && own[k] != nullptr)
            {
                song.instruments.push_back (std::move (*own[k]));
                idx = (int) song.instruments.size() - 1;
            }
            if (idx < 0)
            {
                Instrument in;
                in.name = names[k];
                in.gain = gains[k];
                in.loadSource (srcs[k]);
                song.instruments.push_back (std::move (in));
                idx = (int) song.instruments.size() - 1;
            }
            song.tracks[t].inst = idx;
            song.tracks[t].name = baseNames[k];
            lanes[(size_t) k] = t;
            inst[(size_t) k] = idx;
            t += song.columnsOf (t);
        }
    }
    mixer.rebuild();
    instList.refresh (grid.currentInst);
    refreshStructure();
    return true;
}

void MainComponent::showBeatGenerator()
{
    if (beatWin == nullptr)
    {
        auto* bd = new BeatDialog (song, grid);
        bd->setTempo = [this] (int bpm)
        {
            { const juce::ScopedLock sl (song.lock); song.bpm = (float) bpm; }
            info.refresh();
        };
        bd->playAudition = [this] (std::shared_ptr<const juce::AudioBuffer<float>> b) { engine.stop(); live.audition.start (std::move (b)); };
        bd->stopAudition = [this] { live.audition.stop(); };
        bd->auditionRate = [this] { return engine.getSampleRate(); };
        bd->auditionActive = [this] { return live.audition.active(); };
        bd->pickSample = [this] (const juce::String& title, std::function<void (const juce::File&)> done, juce::Component* parent)
        {
            chooseSample (title, [done] (const juce::File& f) { if (f.existsAsFile()) rememberDir (Config::get().samplePath, f); done (f); }, parent);
        };
        bd->prepare = [this] (std::array<int, kBeatVoices>& lanes, std::array<int, kBeatVoices>& inst, int voices, const juce::String& kit) { return prepareBeatLanes (lanes, inst, voices, kit); };
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (bd);
        o.dialogTitle = "Beat generator";
        o.componentToCentreAround = this;
        o.dialogBackgroundColour = Config::get().theme().card;
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = true;
        o.resizable = false;
        beatWin.reset (floatwin::floatWin (o.create()));
    }
    beatWin->setVisible (true);
    beatWin->toFront (true);
}

void MainComponent::showPerform()
{
    perfWin.reset();
    auto* pp = new PerformPanel (song, engine);
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (pp);
    o.dialogTitle = "Live performance grid";
    o.componentToCentreAround = this;
    o.dialogBackgroundColour = Config::get().theme().card;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = true;
    perfWin.reset (floatwin::floatWin (o.create()));
    perfWin->setVisible (true);
    perfWin->toFront (true);
    pp->grabKeyboardFocus();
}

bool MainComponent::resampleRender (const ResampleOptions& opt, juce::AudioBuffer<float>& result, juce::String& msg)
{
    const double sr = 44100.0;
    if (song.order.empty()) { msg = "Nothing to render."; return false; }
    engine.stop();

    // Temporarily narrow the song down to what is rendered
    std::vector<int> savedOrder;
    bool savedMute[kMaxTracks], savedSolo[kMaxTracks];
    const int lead = song.leaderOf (juce::jlimit (0, song.numTracks - 1, opt.track >= 0 ? opt.track : grid.cursorTrack));
    juce::int64 patFrames = 0;
    EffectSlot* const skipChain = opt.bypassAddr >= -1 ? song.fxChain (opt.bypassAddr) : nullptr;
    bool savedBypass[kNumFxSlots] {};
    {
        const juce::ScopedLock sl (song.lock);
        savedOrder = song.order;
        for (int t = 0; t < kMaxTracks; ++t) { savedMute[t] = song.tracks[t].mute; savedSolo[t] = song.tracks[t].solo; }
        if (skipChain != nullptr) for (int k = juce::jmax (0, opt.bypassFrom); k < kNumFxSlots; ++k) { savedBypass[k] = skipChain[k].bypass; skipChain[k].bypass = true; }
        if (! opt.wholeSong)
        {
            const int pat = song.order[(size_t) juce::jlimit (0, (int) song.order.size() - 1, grid.orderIndex)];
            song.order = { pat };
            patFrames = (juce::int64) std::llround (song.patterns[(size_t) pat].numRows * 60.0 / song.bpm / song.lpb * sr);
        }
        if (opt.onlyTrack)
            for (int t = 0; t < song.numTracks; ++t)
            {
                song.tracks[t].mute = false;
                song.tracks[t].solo = song.leaderOf (t) == lead;
            }
    }

    deviceManager.removeAudioCallback (&diag);
    deviceManager.removeAudioCallback (&player);
    std::vector<float> L, R;
    juce::int64 songFrames = 0;
    {
        auto offHeap = std::make_unique<Engine> (song);
        Engine& off = *offHeap;
        off.prepareToPlay (512, sr);
        off.endOnWrap = true;
        off.softClip = Config::get().softClip; off.outMode = Config::get().outMode; off.dcFilter = Config::get().dcFilter;
        off.copyFrozenFrom (engine);
        off.swapPlugins (engine);
        struct Giveback { Engine& off; Engine& live; ~Giveback() { off.swapPlugins (live); } } giveback { off, engine };
        off.play (0, 0);

        juce::AudioBuffer<float> buf (2, 512);
        const juce::int64 maxSamples = (juce::int64) sr * 60 * 10;
        const juce::int64 tailFrames = (juce::int64) (juce::jmax (opt.loop ? 2.0f : opt.tail, 0.0f) * sr);
        juce::int64 samples = 0, tail = 0;
        while (samples < maxSamples)
        {
            buf.clear();
            juce::AudioSourceChannelInfo info (&buf, 0, 512);
            off.getNextAudioBlock (info);
            L.insert (L.end(), buf.getReadPointer (0), buf.getReadPointer (0) + 512);
            R.insert (R.end(), buf.getReadPointer (1), buf.getReadPointer (1) + 512);
            samples += 512;
            if (! off.isPlaying())
            {
                if (songFrames == 0) songFrames = samples;
                if ((tail += 512) >= tailFrames) break;
            }
        }
        if (const size_t lead = (size_t) juce::jmax (0, off.pdcLatency()); lead > 0 && L.size() > lead)   // plug-in delay compensation: drop the lead
        {
            L.erase (L.begin(), L.begin() + (long) lead); R.erase (R.begin(), R.begin() + (long) lead);
            songFrames = juce::jmax<juce::int64> (0, songFrames - (juce::int64) lead);
        }
    }
    deviceManager.addAudioCallback (&player);
    deviceManager.addAudioCallback (&diag);   // trouble log (silent)
    {
        const juce::ScopedLock sl (song.lock);
        song.order = savedOrder;
        for (int t = 0; t < kMaxTracks; ++t) { song.tracks[t].mute = savedMute[t]; song.tracks[t].solo = savedSolo[t]; }
        if (skipChain != nullptr) for (int k = juce::jmax (0, opt.bypassFrom); k < kNumFxSlots; ++k) skipChain[k].bypass = savedBypass[k];
    }

    juce::int64 len = (juce::int64) L.size();
    const juce::int64 body = opt.wholeSong ? juce::jmin (songFrames > 0 ? songFrames : len, len) : juce::jmin (patFrames, len);
    if (opt.loop)
    {
        // wrap the ring-out onto the start so the loop is seamless
        for (juce::int64 i = body; i < len; ++i)
        {
            const juce::int64 j = (i - body) % juce::jmax<juce::int64> (1, body);
            L[(size_t) j] += L[(size_t) i]; R[(size_t) j] += R[(size_t) i];
        }
        len = body;
    }
    else
    {
        while (len > body && std::abs (L[(size_t) len - 1]) < 1.0e-4f && std::abs (R[(size_t) len - 1]) < 1.0e-4f) --len;
        if (len < body) len = juce::jmin (body, (juce::int64) L.size());
    }
    if (len < 16) { msg = "Nothing audible was rendered."; return false; }
    result.setSize (2, (int) len);
    result.copyFrom (0, 0, L.data(), (int) len);
    result.copyFrom (1, 0, R.data(), (int) len);
    return true;
}

int MainComponent::resampleToInstrument (const ResampleOptions& opt, juce::String& msg)
{
    const double sr = 44100.0;
    juce::AudioBuffer<float> audio;
    if (! resampleRender (opt, audio, msg)) return -1;
    const int len = audio.getNumSamples();
    const int lead = song.leaderOf (juce::jlimit (0, song.numTracks - 1, opt.track >= 0 ? opt.track : grid.cursorTrack));

    Instrument in;
    in.name = juce::String (opt.wholeSong ? "Resample song" : "Resample pattern") + (opt.onlyTrack ? " " + trackName (lead) : juce::String());
    in.type = Instrument::Sampler;
    in.sampleRate = sr;
    in.rootNote = 60;
    in.gain = 0.8f;
    in.sample = std::move (audio);
    if (opt.normalize)
    {
        const float peak = in.sample.getMagnitude (0, (int) len);
        if (peak > 1.0e-4f) in.sample.applyGain (0.95f / peak);
    }
    if (opt.loop) { in.loopStart = 0; in.loopEnd = (int) len; }
    int idx;
    {
        const juce::ScopedLock sl (song.lock);
        if ((int) song.instruments.size() >= kMaxInstruments) { msg = "Instrument list is full."; return -1; }
        song.instruments.push_back (std::move (in));
        idx = (int) song.instruments.size() - 1;
    }
    msg = "Rendered " + juce::String ((double) len / sr, 2) + " s to instrument " + juce::String (idx);
    return idx;
}

int MainComponent::stretchToInstrument (int track, int slot, int source, juce::String& msg)
{
    if (slot < 0 || slot >= kNumFxSlots) { msg = "That effect is gone."; return -1; }
    EffectSlot fx;
    {
        const juce::ScopedLock sl (song.lock);
        auto* chain = song.fxChain (track);
        if (chain == nullptr || chain[slot].type != kFxStretch) { msg = "That effect is gone."; return -1; }
        fx = chain[slot];
    }
    juce::AudioBuffer<float> src;
    double sr = 44100.0;
    juce::String what;
    if (source >= 10)
    {
        const juce::ScopedLock sl (song.lock);
        const int i = source - 10;
        if (i >= (int) song.instruments.size() || song.instruments[(size_t) i].type != Instrument::Sampler || song.instruments[(size_t) i].sample.getNumSamples() == 0) { msg = "That instrument has no sample."; return -1; }
        src.makeCopyOf (song.instruments[(size_t) i].sample);
        sr = song.instruments[(size_t) i].sampleRate > 0.0 ? song.instruments[(size_t) i].sampleRate : 44100.0;
        what = song.instruments[(size_t) i].name;
    }
    else
    {
        if (isRackAddr (track)) { msg = "For an effect of a rack, choose the sample of an instrument."; return -1; }
        ResampleOptions o;
        o.wholeSong = source == 2; o.onlyTrack = track >= 0; o.track = track; o.tail = 1.0f;
        o.bypassAddr = track; o.bypassFrom = slot;   // the sound as it arrives at this effect
        if (! resampleRender (o, src, msg)) return -1;
        what = (track < 0 ? juce::String ("mix") : trackName (track)) + (source == 2 ? " song" : " pattern");
    }
    juce::MouseCursor::showWaitCursor();
    const int maxOut = (int) (sr * 600.0);
    auto out = stretch::render (src, sr, stretchParams (fx.p), maxOut);
    juce::MouseCursor::hideWaitCursor();
    const int len = out.getNumSamples();
    if (len < 16 || out.getMagnitude (0, len) < 1.0e-4f) { msg = "Nothing audible came out."; return -1; }
    const bool capped = (double) src.getNumSamples() * fx.p[0] > (double) maxOut;
    out.applyGain (0.95f / out.getMagnitude (0, len));
    Instrument in;
    in.name = "Stretch " + juce::String (fx.p[0], fx.p[0] < 10.0f ? 1 : 0) + "x " + what;
    in.type = Instrument::Sampler;
    in.sampleRate = sr;
    in.rootNote = 60;
    in.gain = 0.8f;
    in.sample = std::move (out);
    int idx;
    {
        const juce::ScopedLock sl (song.lock);
        if ((int) song.instruments.size() >= kMaxInstruments) { msg = "Instrument list is full."; return -1; }
        in.owner = coop.getRole() != CoopSession::Role::None ? coop.getMyName() : juce::String();
        song.instruments.push_back (std::move (in));
        idx = (int) song.instruments.size() - 1;
    }
    msg = "Rendered " + juce::String ((double) len / sr, 1) + " s to instrument " + juce::String (idx) + (capped ? " (stopped at 10 minutes)" : "");
    return idx;
}

void MainComponent::showResample()
{
    resampleWin.reset();
    auto* rd = new ResampleDialog();
    rd->onRender = [this] (const ResampleOptions& o)
    {
        juce::String msg;
        const int idx = resampleToInstrument (o, msg);
        resampleWin.reset();
        if (idx >= 0) { selectInstrument (idx); showInstrumentWindow(); }
        else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Resample", msg);
    };
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (rd);
    o.dialogTitle = "Resample to a new sample";
    o.componentToCentreAround = this;
    o.dialogBackgroundColour = Config::get().theme().card;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    resampleWin.reset (floatwin::floatWin (o.create()));
    resampleWin->setVisible (true);
    resampleWin->toFront (true);
}

void MainComponent::showAnalyser()
{
    analyserWin.reset();
    MixAnalyser::setSongId (currentFile.getFullPathName());   // the timeline of another song is of no use here
    auto* ap = new MixAnalyser (song, engine);
    ap->onChanged = [this] { mixer.rebuild(); mixer.repaint(); grid.repaint(); };
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (ap);
    o.dialogTitle = "Mix analyser";
    o.componentToCentreAround = this;
    o.dialogBackgroundColour = Config::get().theme().card;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = true;
    analyserWin.reset (floatwin::floatWin (o.create()));
    analyserWin->setVisible (true);
    analyserWin->toFront (true);
}

void MainComponent::openToolWindow (std::unique_ptr<juce::DialogWindow>& slot, juce::Component* content, const juce::String& title, bool resizable)
{
    slot.reset();
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (content);
    o.dialogTitle = title;
    o.componentToCentreAround = this;
    o.dialogBackgroundColour = Config::get().theme().card;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = resizable;
    slot.reset (floatwin::floatWin (o.create()));
    slot->setVisible (true);
    slot->toFront (true);
}

void MainComponent::showEvolve() { openToolWindow (evolveWin, new MutateDialog (song, grid), "Mutate pattern (DNA)"); }
void MainComponent::showLearn() { openToolWindow (learnWin, new MarkovDialog (song, grid), "Learn melody style"); }

void MainComponent::showCoop()
{
    auto* cd = new CoopDialog (coop);
    cd->confirmReplace = [this] (std::function<void()> go) { confirmDiscard (std::move (go)); };
    openToolWindow (coopWin, cd, "Co-op session");
}

void MainComponent::showSongMap()
{
    auto* sm = new SongMap (song, engine);
    sm->currentSlot = [this] { return grid.orderIndex; };
    sm->onJump = [this] (int i) { if (i >= 0 && i < (int) song.order.size()) orderList.onSelect (i); };
    sm->onChanged = [this] { refreshStructure(); if (orderList.isVisible()) orderList.refresh(); };
    sm->onOpenPattern = [this] (int pat) { openPianoRoll (grid.cursorTrack, pat); };
    openToolWindow (songMapWin, sm, "Song map", true);
}

void MainComponent::showChords()
{
    auto* cd = new ChordDialog (song, grid);
    cd->onChanged = [this] { grid.repaint(); };
    cd->ensureColumns = [this] (int lane, int voices)
    {
        const int leader = song.leaderOf (lane), need = (lane - leader) + voices;
        while (song.columnsOf (leader) < need)
        {
            const int before = song.columnsOf (leader);
            addColumn (leader);
            if (song.columnsOf (leader) == before) break;
        }
        grid.cursorTrack = lane;
        grid.clampCursor();
        refreshStructure();
    };
    openToolWindow (chordWin, cd, "Chord track");
}

void MainComponent::showNoteFx()
{
    auto* nd = new NoteFxDialog (song, grid, grid.cursorTrack);   // (a new one every time: it belongs to the track under the cursor)
    nd->status = [this] (const juce::String& m) { statusLbl.setText (m, juce::dontSendNotification); };
    nd->changed = [this] { refreshStructure(); };
    nd->addColumn = [this] (int lead)
    {
        const int before = song.columnsOf (lead);
        addColumn (lead);
        return song.columnsOf (lead) > before;
    };
    noteFxWin.reset();
    openToolWindow (noteFxWin, nd, "Note effects");
}

void MainComponent::showTuning()
{
    auto* td = new TuningDialog (song, grid);
    td->status = [this] (const juce::String& m) { statusLbl.setText (m, juce::dontSendNotification); };
    td->onChanged = [this] { refreshStructure(); grid.repaint(); };
    tuningWin.reset();
    openToolWindow (tuningWin, td, "Microtonal tuning");
}

void MainComponent::showRiffs()
{
    auto* rd = new RiffDialog (song, grid);
    rd->status = [this] (const juce::String& m) { statusLbl.setText (m, juce::dontSendNotification); };
    rd->onChanged = [this] { grid.repaint(); };
    riffWin.reset();
    openToolWindow (riffWin, rd, "Microtonal riffs");
}

void MainComponent::showVoice()
{
    if (voiceWin != nullptr) { voiceWin->toFront (true); return; }
    recWin.reset();   // (one window at a time holds the microphone)
    auto* p = new VoicePanel (deviceManager, song, engine);
    p->target = [this]() -> std::pair<int, int> { return { juce::jlimit (0, juce::jmax (0, song.numTracks - 1), grid.cursorTrack), grid.currentInst }; };
    p->cursor = [this]() -> std::pair<int, int> { return { grid.orderIndex, grid.cursorRow }; };
    p->capture.edit = [this] (int pat, const std::function<void (Pattern&)>& f) { grid.editAt (pat, f); };
    p->changed = [this] { refreshStructure(); grid.repaint(); };
    p->playPattern = [this] (int bars) { const int slot = grid.orderIndex; engine.stop(); engine.loopPattern = true; engine.playCounted (slot, 0, bars); };
    p->stopSong = [this] { engine.stop(); engine.loopPattern = false; };
    p->makeDrums = [this] (std::array<int, 3>& t)
    {
        std::array<int, kBeatVoices> lanes {}, inst {};
        if (! prepareBeatLanes (lanes, inst, 4, "909")) return false;
        for (int k = 0; k < 3; ++k) t[(size_t) k] = lanes[(size_t) k];
        return true;
    };
    p->onClose = [this] { juce::MessageManager::callAsync ([this] { voiceWin.reset(); }); };
    openToolWindow (voiceWin, p, "Play with your voice");
    p->listen();
}

void MainComponent::showAudioToNotes()
{
    auto* ad = new AudioToNotesDialog (song, grid);   // (a new one every time: its audio list is the song's samples as they are now)
    ad->status = [this] (const juce::String& m) { statusLbl.setText (m, juce::dontSendNotification); };
    ad->setTempo = [this] (int bpm)
    {
        { const juce::ScopedLock sl (song.lock); song.bpm = (float) bpm; }
        info.refresh();
    };
    ad->changed = [this] { refreshStructure(); };
    ad->playAudition = [this] (std::shared_ptr<const juce::AudioBuffer<float>> b) { engine.stop(); live.audition.start (std::move (b)); };
    ad->stopAudition = [this] { live.audition.stop(); };
    ad->auditionRate = [this] { return engine.getSampleRate(); };
    ad->auditionActive = [this] { return live.audition.active(); };
    ad->pickFile = [this] (const juce::String& title, std::function<void (const juce::File&)> done, juce::Component* parent)
    {
        chooseSample (title, [done] (const juce::File& f) { if (f.existsAsFile()) rememberDir (Config::get().samplePath, f); done (f); }, parent);
    };
    ad->prepareMelody = [this]() -> int
    {
        const int lead = song.leaderOf (juce::jlimit (0, juce::jmax (0, song.numTracks - 1), grid.cursorTrack));
        const int row = grid.cursorRow;
        grid.cursorTrack = lead; grid.cursorRow = row;
        return lead;
    };
    ad->ensureColumns = [this] (int lead, int cols)
    {
        while (song.columnsOf (lead) < cols)
        {
            const int before = song.columnsOf (lead);
            addColumn (lead);
            if (song.columnsOf (lead) == before) break;
        }
        return song.columnsOf (lead);
    };
    ad->prepareDrums = [this] (std::array<int, kBeatVoices>& lanes, std::array<int, kBeatVoices>& inst, int voices, const juce::String& kit)
    {
        return prepareBeatLanes (lanes, inst, voices, kit);
    };
    openToolWindow (audioNotesWin, ad, "Audio to notes");
}

void MainComponent::showModMatrix()
{
    modWin.reset(); // rebuilt every time so the track and effect lists are current
    auto* mp = new ModMatrixPanel (song);
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (mp);
    o.dialogTitle = "Modulation matrix";
    o.componentToCentreAround = this;
    o.dialogBackgroundColour = Config::get().theme().card;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    modWin.reset (floatwin::floatWin (o.create()));
    modWin->setVisible (true);
    modWin->toFront (true);
}

// Copies every slice of a sampler instrument into an instrument of its own (WAV files in the song's sample folder). The original is not changed.
void MainComponent::slicesToInstruments (int inst)
{
    if (inst < 0 || inst >= (int) song.instruments.size()) return;
    Instrument src;
    { const juce::ScopedLock sl (song.lock); src = song.instruments[(size_t) inst]; }
    const int len = src.sample.getNumSamples();
    if (src.type != Instrument::Sampler || len == 0 || src.slices.empty()) return;
    auto dir = sampleView.sampleFolder ? sampleView.sampleFolder() : juce::File();
    dir.createDirectory();
    auto clean = [] (juce::String t) { return juce::File::createLegalFileName (t.trim()); };
    int made = 0, unsaved = 0, first = -1;
    for (size_t i = 0; i < src.slices.size(); ++i)
    {
        const int a = juce::jlimit (0, len, src.slices[i]), e = juce::jlimit (a, len, i + 1 < src.slices.size() ? src.slices[i + 1] : len);
        if (e - a < 2) continue;
        Instrument in = src;
        in.slices.clear(); in.loopStart = in.loopEnd = 0;
        in.owner.clear();                                   // a new instrument: the one who made the slices owns it
        in.sample.setSize (src.sample.getNumChannels(), e - a);
        for (int c = 0; c < src.sample.getNumChannels(); ++c) in.sample.copyFrom (c, 0, src.sample, c, a, e - a);
        in.name = src.name + " " + juce::String ((int) i + 1).paddedLeft ('0', 2);
        bool saved = false;
        juce::File f;
        if (dir.isDirectory())
        {
            f = dir.getChildFile (clean (in.name) + ".wav");
            for (int n = 2; f.exists() && n < 1000; ++n) f = dir.getChildFile (clean (in.name) + " " + juce::String (n) + ".wav");   // never overwrite a file
            if (auto fos = std::unique_ptr<juce::FileOutputStream> (f.createOutputStream()))
            {
                juce::WavAudioFormat wav;
                if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (fos.get(), src.sampleRate, (unsigned) in.sample.getNumChannels(), 24, {}, 0)))
                {
                    fos.release();
                    saved = w->writeFromAudioSampleBuffer (in.sample, 0, in.sample.getNumSamples());
                }
            }
        }
        if (saved) { in.source = f.getFullPathName(); in.sampleEdited = false; }
        else { in.sampleEdited = true; ++unsaved; }
        {
            const juce::ScopedLock sl (song.lock);
            song.instruments.push_back (std::move (in));
            if (first < 0) first = (int) song.instruments.size() - 1;
        }
        ++made;
    }
    if (made > 0) selectInstrument (first);
    statusLbl.setText (juce::String (made) + " slices copied to new instruments" + (unsaved > 0 ? " (" + juce::String (unsaved) + " kept inside the song: could not write the WAV)" : juce::String()), juce::dontSendNotification);
}

void MainComponent::showSlicer (int inst)
{
    if (inst < 0 || inst >= (int) song.instruments.size() || song.instruments[(size_t) inst].type != Instrument::Sampler)
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Slicer", "Select a sample instrument to slice.");
        return;
    }
    auto* sd = new SliceDialog (song, inst);
    sd->onChanged = [this] { sampleView.refresh(); };
    sampleView.onSlicesEdited = [this] { if (sliceWin != nullptr) if (auto* d = dynamic_cast<SliceDialog*> (sliceWin->getContentComponent())) d->refreshInfo(); };
    sd->onToInstruments = [this, inst] { slicesToInstruments (inst); };
    sd->onWrite = [this, inst] (int base, int count, int rowsPer) { grid.writeSliceNotes (inst, base, count, rowsPer); };
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (sd);
    o.dialogTitle = "Sample slicer";
    o.componentToCentreAround = this;
    o.dialogBackgroundColour = Config::get().theme().card;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    sliceWin.reset (floatwin::floatWin (o.create()));
    sliceWin->setVisible (true);
    sliceWin->toFront (true);
}

void MainComponent::showHistory()
{
    if (historyWin == nullptr)
    {
        auto* hp = new HistoryPanel (history);
        hp->onRestore = [this] (int id)
        {
            engine.stop();
            if (history.restore (song, id)) refreshStructure();
        };
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (hp);
        o.dialogTitle = "History";
        o.componentToCentreAround = this;
        o.dialogBackgroundColour = Config::get().theme().card;
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = true;
        o.resizable = true;
        historyWin.reset (floatwin::floatWin (o.create()));
    }
    historyWin->setVisible (true);
    historyWin->toFront (true);
}

void MainComponent::showMorph()
{
    int cur = 0;
    if (! song.order.empty()) cur = song.order[(size_t) juce::jlimit (0, (int) song.order.size() - 1, grid.orderIndex)];
    auto* md = new MorphDialog (song, cur);
    md->onCreate = [this] (std::vector<Pattern> pats, bool insert)
    {
        {
            const juce::ScopedLock sl (song.lock);
            int pos = juce::jlimit (0, (int) song.order.size() - 1, grid.orderIndex);
            for (auto& p : pats)
            {
                song.patterns.push_back (std::move (p));
                if (insert) { song.order.insert (song.order.begin() + ++pos, (int) song.patterns.size() - 1); }
            }
        }
        refreshStructure();
    };
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (md);
    o.dialogTitle = "Morph patterns";
    o.componentToCentreAround = this;
    o.dialogBackgroundColour = Config::get().theme().card;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    morphWin.reset (floatwin::floatWin (o.create()));
    morphWin->setVisible (true);
    morphWin->toFront (true);
}

// The Colors window: every colour of the scheme can be changed; it stays open next to the program so the result shows at once.
void MainComponent::showColours()
{
    openToolWindow (coloursWin, new ColoursPanel ([this]
    {
        applyConfig();
        auto& desk = juce::Desktop::getInstance();   // the other open windows (piano rolls, tools) follow at once
        for (int i = 0; i < desk.getNumComponents(); ++i) if (auto* c = desk.getComponent (i)) { c->sendLookAndFeelChange(); c->repaint(); }
    }), "Colors");
}

void MainComponent::showConfig (int tab)
{
    auto* dlg = new ConfigDialog (deviceManager, keyReader, [this] { saveAudioState(); applyConfig(); });
    dlg->setCurrentTabIndex (tab);
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (dlg);
    o.dialogTitle = "Configuration";
    o.componentToCentreAround = this;
    o.dialogBackgroundColour = Config::get().theme().window;
    o.useNativeTitleBar = true;
    o.resizable = false;
    configDlg = o.launchAsync();
}
#include "PromoMaker.inc"
#include "PromoPlates.inc"
#include "PromoFilm.inc"
#include "LessonFilm.inc"
#include "TechnoFilm.inc"
#include "WorkShots.inc"
#include "NewShots.inc"

} // namespace tk
