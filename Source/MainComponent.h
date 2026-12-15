#pragma once
#include <set>
#include "AutomationView.h"
#include "ConfigDialog.h"
#include "Engine.h"
#include "Mpe.h"
#include "Import.h"
#include "Look.h"
#include "BeatGen.h"
#include "GrooveAudit.h"
#include "ColourWindow.h"
#include "Scales.h"
#include "Morph.h"
#include "History.h"
#include "MixUndo.h"
#include "Slicer.h"
#include "ModMatrix.h"
#include "HardwareEditor.h"
#include "Perform.h"
#include "Resample.h"
#include "Harmony.h"
#include "NoteFxDialog.h"
#include "Microtonal.h"
#include "AudioToNotes.h"
#include "SongMap.h"
#include "Analyzer.h"
#include "CoopDialog.h"
#include "CoopCrypto.h"
#include "MixerPanel.h"
#include "PianoRoll.h"
#include "TrackEq.h"
#include "RackWindow.h"
#include "VisualTest.h"
#include "PluginHost.h"
#include "ScreenFit.h"
#include "Panels.h"
#include "SampleView.h"
#include "Tempo.h"
#include "Metronome.h"
#include "ClipEditor.h"
#include "Record.h"
#include "UpdateCheck.h"
#include "SamplePreview.h"
#include "TrackerGrid.h"
#include "Diag.h"
#include "SampleBrowser.h"
#include "SampleLibrary.h"
#include "LaneView.h"
#include "SessionView.h"
#include "DockWin.h"
#include "A11y.h"
#include "Groove.h"
#include "CpuView.h"
#include "Palette.h"
#include "MidiImport.h"
#include "KeyPressure.h"

namespace tk
{
// Small "CPU 12%" pill in the top bar: audio-callback load, with a thin bar that turns amber / red when the engine runs out of headroom.
class CpuMeter : public juce::Component
{
public:
    // Called from the 10 Hz timer; repaints only when the shown percentage or colour band changes.
    void setLoad (float v)
    {
        smooth = smooth * 0.7f + v * 0.3f;
        const int pct = juce::jlimit (0, 999, (int) std::lround (smooth * 100.0f));
        if (pct != shown) { shown = pct; repaint(); }
    }
    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        auto b = getLocalBounds().toFloat().reduced (0.5f, 3.0f);
        g.setColour (th.field); tk::sqFill (g, b, 7.0f);
        g.setColour (th.border); tk::sqDraw (g, b, 7.0f, 1.0f);
        const auto c = shown >= 85 ? th.danger : shown >= 60 ? th.cInst : th.accent2;
        auto bar = b.reduced (9.0f, 0.0f).removeFromBottom (6.0f).withTrimmedBottom (3.0f);
        g.setColour (th.border.withAlpha (0.8f)); tk::sqFill (g, bar, 1.5f);
        g.setColour (c); tk::sqFill (g, bar.withWidth (bar.getWidth() * juce::jlimit (0.02f, 1.0f, (float) shown / 100.0f)), 1.5f);
        g.setColour (th.textDim); g.setFont (monoFont (9.5f * topFontScale (*this), true));
        g.drawText ("CPU", b.reduced (9.0f, 0.0f).withTrimmedBottom (9.0f).toNearestInt(), juce::Justification::centredLeft);
        g.setColour (shown >= 85 ? th.danger : th.text); g.setFont (monoFont (11.0f * topFontScale (*this), true));
        g.drawText (juce::String (juce::jmax (0, shown)) + "%", b.reduced (9.0f, 0.0f).withTrimmedBottom (9.0f).toNearestInt(), juce::Justification::centredRight);
    }
private:
    float smooth = 0.0f; int shown = -1;
};

struct PromoMusic;   // (dev, PromoMaker.inc)
class MainComponent : public juce::Component,
                      public juce::DragAndDropContainer,
                      public juce::MenuBarModel,
                      private juce::Timer,
                      private juce::MidiInputCallback,
                      private juce::FocusChangeListener
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    // MenuBarModel
    juce::StringArray getMenuBarNames() override;
    juce::PopupMenu getMenuForIndex (int index, const juce::String& name) override;
    void menuItemSelected (int id, int menuIndex) override;

    void newSong();
    void saveStartupTemplate();   // asks for a name, stores the song as a template and makes it the startup template
    bool applyStartupTemplate();  // loads the chosen startup template into the (blank) song; false if none / unreadable
    static juce::Array<juce::File> templateFiles();
    void requestQuit();                                   // asks to save unsaved changes, then quits
    void loadDemo (int which); // 0 four on the floor, 1 funk
    bool keyPressed (const juce::KeyPress&) override;

private:
    enum Cmd
    {
        FileNew = 1, FileSaveTemplate, FileOpen, FileSave, FileSaveAs, FileExport, FileExportStems, FileExportMidi, FileImportMidi, FileQuit, FileDemoFunk, FileDemoHouse, FileDemoHalfTwo,
        EditUndo, EditRedo, EditCut, EditCopy, EditPaste, EditClear, EditSelectAll,
        TrackInsBefore, TrackInsAfter, TrackDup, TrackLeft, TrackRight, TrackDelete,
        ModuleConfig, ModuleAddTrack, ModuleRemoveTrack, ModHqSound, WinFoldTop, ModRecordTrack,
        PatBeat, PatNew, PatDup, PatClear, PatTranspUp, PatTranspDown, PatOctUp, PatOctDown,
        InstNewSynth, InstLoadSample,
        SampReverse, SampNormalize, SampFadeIn, SampFadeOut, SampCrop, SampDelete,
        SampSilence, SampInvert, SampGainUp, SampGainDown, SampDc, SampMono, SampTrim, SampOctUp, SampOctDown, SampRepeat, SampLoopSel, SampLoopClear,
        WinPattern, WinMixer, WinSample, WinAuto, HelpKeys,
        InstPlugin, InstShowPlugin, InstPluginList, PluginScan, PluginRescan, ModuleShortcuts, HelpEffects, InstChangePlugin, InstTrackMenu, ModulePlugins, ModAddColumn, ModRemoveColumn, ModPianoRoll, ModFxRack, ModNotes, InstRecord, InstRemove, HelpLog, HelpManual, WinLanes, WinColours, InstHardware, InstLibrary, InstLoadMulti, WinSession, InstFatten, InstFattenAll, WinVisuals, FileDemoElectro, FileDemoTrap, FileDemoDeep, WinFloatMixer, WinFloatAuto, WinFloatLanes, WinFloatSession, WinPalette, WinPerformance, PatGroove, FileDemoGlitch, HelpAbout, FileDemoVictory, LastCmd,
        ModImportReport = 4520, ModFxRules = 4521,   // (4521 .. 4523: Song::trackerFx 0 .. 2)
        TrigProbBase = 3000, TrigCondBase = 3100, PatMorph = 3200, EditHistory = 3300, ModMatrixCmd = 3400, PerformCmd = 3500, ResampleCmd = 3600, AnalyserCmd = 3700, EvolveCmd = 3800, ChordsCmd = 3900, LearnCmd = 4000, SongMapCmd = 4100, CoopCmd = 4200, NoteFxCmd = 4300, AudioToNotesCmd = 4500, VoiceCmdId = 4510, TuningCmd = 4600, RiffCmd = 4700, MidiMapCmd = 4790, FixRhythmBase = 4800, StartupBase = 5000, TemplateDeleteBase = 5200, RecentBase = 5300, RecentClear = 5390, HelpVersion = 5391, HelpVersionWeekly = 5392, InstNewDrum = 5393 };
    enum class View { Pattern, Mixer, Auto, Lanes, Session };   // (the sample / synth editor is a floating window of its own since 0.3.120)

    void timerCallback() override;
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    void onMidiMessage (const juce::MidiMessage&);   // message thread: notes, and MPE / pitch wheel expression
    void applyMpeExpression();
    // 0.3.269: the pressure of the note keys of a Hall-effect computer keyboard, every 5 ms while it is on (KeyPressure.h, Configuration > Key pressure)
    void keyPressureTick (double ms);
    juce::String keyPressureTests();
    juce::Image keyPressurePicture();
    KeyPressureReader keyReader;
    struct KeyTick : juce::Timer { MainComponent& m; explicit KeyTick (MainComponent& o) : m (o) {} ~KeyTick() override { stopTimer(); } void timerCallback() override { m.keyPressureTick (juce::Time::getMillisecondCounterHiRes()); } } keyTick { *this };
    std::vector<KeyTouch> keyTouches; double keySaidMs = 0.0;
    // 0.3.266: the sustain pedal, the modulation wheel and the other controllers for what is played live, and the knobs that were learned (MidiLearn.h)
    void liveControl (const juce::MidiMessage&);
    void releasePedal();
    bool midiControl (const juce::MidiMessage&);
    void applyMidi (const MidiBind&, int value);
    bool recordControl (int track, int param, float norm);
    void learnMidi (int track, int param);
    void forgetMidi (int track, int param);
    juce::String midiTargetName (int track, int param);
    juce::String midiLearnState();
    void showMidiMap();
    void refreshMidiMoved();
    struct { bool on = false, plugin = false; int track = 0, param = 0; } midiLearn;
    std::map<int, int> midiLast;                                      // the last value of every control (channel * 256 + number)
    std::vector<int> pedalNotes; bool pedalDown = false;              // notes whose key came up while the pedal was down
    struct MidiGesture { juce::uint32 at = 0; float from = 0.0f; };
    std::map<std::pair<int, int>, MidiGesture> midiGestures;          // per setting: when it was moved last, and where it stood when the movement began
    bool midiMoved = false; std::set<int> midiMovedInst;              // what the screen has to show again
    MpeTracker mpe;

    void togglePlay();
    void playSong() { engine.loopPattern = false; engine.play (0, 0); }
    void playPattern() { engine.loopPattern = true; engine.play (grid.orderIndex, 0); }
    void playCursor() { engine.loopPattern = false; engine.play (grid.orderIndex, grid.cursorRow); }
    void stopPlay() { engine.stop(); }

    void showView (View v);
    void refreshAll();
    void refreshStructure();
    void dropMidiFile (const juce::File& f, int track, int orderSlot, int row);   // a MIDI file dropped on a track
    void refreshView();
    void applyConfig();
    static void scaleEditors (juce::Component&, float);
    void orderCommand (OrderList::Cmd);
    void selectInstrument (int i);
    void loadSampleDialog();
    void recordInto (int inst, bool created);
    void putTakes (const std::vector<RecTake>& takes, int chosen, int track, int slot, int row, float bpm);
    void recordOntoTrack (int track, int slot, int row);
    void showNotes();
    void syncNotes();
    void removeInstrument (int row);
    void slicesToInstruments (int inst);
    void saveSong (bool saveAs, std::function<void()> then = {});
    bool isDirty();
    void markClean();
    void markCleanSoon();
    void confirmDiscard (std::function<void()> proceed); // asks to save unsaved changes first (Save / Don't save / Cancel)
    juce::int64 cleanHash = 0;
    bool cleanSet = false;
    juce::File recoveryDir() const;
    void autosaveTick();
    void moveTempSamples (const juce::File& songFile);   // copies the temp samples the song uses into "<song> samples" next to the saved song
    void offerRecovery();
    void clearRecovery();
    juce::int64 lastAutosaveHash = 0; double lastAutosaveMs = 0;
    bool soundOn = true;
    void saveAudioState();
    void openSong();
    void loadFile (const juce::File&);
    ImportReport lastImport; juce::String lastImportName;   // (0.3.267) what the module that was opened last could not bring along
    void showImportReport();
    void exportWav();
    struct ExportOptions { int format = 0, bits = 24, rate = 44100, kbps = 256; bool dither = true; }; // format: 0 = WAV, 1 = MP3
    static ExportOptions exportOptionsFromConfig();
    bool renderToFile (const juce::File&, juce::String& message, const ExportOptions&, bool seamless = false); // seamless: the tail after the end is folded onto the start (a loop)
    bool renderForVideo (int fromOrder, std::function<bool (int, int, double)> keep, bool tail, VisExportAudio& out, juce::String& message);   // (the video export of the Visual synth)
    void makePromo (const juce::File& dir);   // dev (0.3.249, PromoMaker.inc): --shot-promo <dir>, a 60 s film of the app
    void makePromoFilm (const juce::File& dir, const juce::File& visuals, std::shared_ptr<PromoMusic> music, std::function<void (const juce::String&)> log);
    void makeFilm (const juce::File& dir);     // dev (PromoFilm.inc): --shot-film <dir>, the raw material of the fourth film
    void makeLesson (const juce::File& dir);   // dev (LessonFilm.inc): --shot-lesson <dir>, the raw material of the tutorial film
    void lessonCutoff (int inst, float norm);
    void makeTechno (const juce::File& dir, const juce::File& script);   // dev (TechnoFilm.inc): --shot-techno <dir> --techno-script <file>
    std::function<void (double)> lessonTurn; double lessonFrom = 0.0, lessonTo = 1.0;
    void makePlates (const juce::File& dir);   // dev (PromoPlates.inc): --shot-plates <dir>, the raw material of the second film
    std::function<void (VisExportAudio&)> promoAudioHook;
    std::shared_ptr<std::function<void (int)>> promoChain;   // (dev: the chain of exports of the promo's clips of visuals)   // dev (0.3.250): the promo film puts its own music into the sound the Visual synth's export hears
    void exportStems();
    void exportMidi();
    void importMidiDialog();
    void importMultisampleDialog();
    void loadMultisampleFile (const juce::File& f);   // File > Import MIDI file...: the notes land at the cursor
    int writeMidiFiles (const juce::File& target, bool onePerTrack, juce::String& message);   // returns the number of files written
    bool exportStemFiles (const juce::File& dir, int fromSlot, int toSlot, bool seamless, bool loopOnly, juce::String& message);
    void showConfig (int tab = 0);
    bool runCommand (const juce::String& id);
    static const char* shortcutIdFor (int menuId);
    void refreshTooltips();
    void updateTitle();
    juce::File defaultDir (const juce::String& path) const;
    static void rememberDir (juce::String& slot, const juce::File& f); // remembers the folder of a chosen file (samples and songs are kept separately)
    void addTrack (int delta);
    // 0.3.266: tracks that are moved, inserted, duplicated or deleted (TrackEdit.h), with undo
    void setTrackCount (int n);
    void editTracks (const std::vector<int>& from, const juce::String& what, int cursorTo = -1);
    void trackCommand (int cmd, int track);
    void addTrackItems (juce::PopupMenu&, int track);
    void showTrackEditMenu (int track);
    bool stepTracks (bool redo);
    void afterTrackEdit (const TrackRemap&, std::vector<std::unique_ptr<juce::AudioPluginInstance>>&, const std::vector<int>& freshFrozen);
    std::vector<int> beforeTrackEdit (const TrackRemap&);
    void loadTrackPlugins();
    std::vector<TrackStep> trackUndo, trackRedo;
    int trackEpoch = 0;   // counts the changes of the order: a plug-in that was still loading then is loaded again for its new place

    // VST3 hosting
    void pluginsChanged();
    void addPluginInstrument (int assignTrack = -1);
    void addHardwareInstrument();
    void openHardwareEditor (int inst);
    std::unique_ptr<juce::DialogWindow> hwWin;
    void replacePlugin (int inst);
    void replaceSample (int inst);
    void loadSampleFile (const juce::File& f);
    void replaceSampleFile (int inst, const juce::File& f);
    void showReplaceMenu (int inst);
    void showTrackMenu (int track);
    void showMixRouteMenu (int track);
    void showInstrumentMenu (int row);
    void assignTrackInstrument (int track, int inst);
    void showSongPlugins();
    void openPianoRoll (int track, int pattern = -1);
    void openTrackEq (int track);
    void addColumn (int track, bool live = false);
    void removeColumn (int track);
    void doRemoveColumn (int track);
    void openInstrumentEditor (int inst);
    PluginTrackBarSpec trackBarFor (juce::AudioProcessor* instrumentPlugin);   // the Track bar above the window of a plug-in instrument (0.3.131)
    PluginTrackBarSpec instrumentBarSpec();                                    // ... above the sample / synth window: it follows the instrument that is shown (0.3.132)
    std::vector<std::pair<int, juce::String>> barTrackList();                  // the lanes a Track bar offers (not the extra note columns)
    PluginTrackBarSpec fxBarFor (juce::AudioProcessor* effectPlugin);          // ... above the window of a plug-in effect: the chain it sits in (0.3.132)
    int moveEffectTo (int fromTrack, int slot, int toTrack);                   // moves an effect to the first free slot of another chain (-1 = master); the new slot, or -1
    void fxPluginAction (int track, int slot, PluginAction);
    void restorePlugins();
    void capturePluginState();
    // Co-op: plug-ins that only some players own, and frozen tracks
    void removeInstrumentNow (int row);
    bool resolveLocalPlugin (PluginRef&);        // finds the installed plug-in with the same identity; false = not installed here
    void resolveRemotePlugins();                 // after a peer's change: load matching plug-ins, keep placeholders for the others
    void updateFrozenFlags();                    // which tracks play their frozen audio on this machine
    void freezeTrack (int leader);
    void unfreezeTrack (int leader, bool keepSample = false);   // keepSample: the audio stays as a normal sample instrument
    juce::uint64 trackFreezeHash (int leader);   // notes, tempo, effects and automation of a track (what a freeze is a snapshot of)
    bool isFreezeStale (int leader);
    std::set<int> instLoading;                   // plug-in instruments that are being loaded right now
    bool playLiveTrack[kMaxTracks] {};           // this player chose to play the track live instead of its frozen audio (not shared)
    juce::uint32 lastPluginCapture = 0;
    bool hadPluginEditors = false;
    void loadPluginRef (const PluginRef&, std::function<void (std::unique_ptr<juce::AudioPluginInstance>)> install);
    static juce::String descToXml (const juce::PluginDescription&);

    Song song;
    HardwareMidi hwMidi;                           // MIDI out to hardware (ext.Hardware instruments); before the engine: it outlives it
    Engine engine { song };
    MetronomeSource live { engine };               // what the audio device plays: the engine plus the metronome click (renders use their own Engine, without it)
    TempoSync tempoSync;   // keeps the stretched copies of tempo-synced samples up to date
    juce::String autoTempo (Instrument& in, const juce::File& f);   // detect the BPM of a freshly loaded sample, sync it when the option is on; returns a status text
    juce::AudioDeviceManager deviceManager;
    juce::AudioSourcePlayer player;
    Diag diag;
    float shownDeck = -1.0f;
    int shownPluginFaults = 0; juce::String shownFaultName;                                   // trouble log: stalls of the window / the audio device
    ModernLookAndFeel laf;
    PluginHost plugins;
    unsigned pluginGen = 0;
    int lastSyncTrack = -1;
    juce::OwnedArray<PianoRollWindow> rollWindows;
    juce::OwnedArray<TrackEqWindow> eqWindows;
    juce::OwnedArray<EffectWindow> fxWindows;   // the editors of the built-in effects: windows that stay open
    bool openEffectWindow (int track, int slot, juce::Rectangle<int> anchor, AutomateFn automate);
    bool effectWindowKey (const juce::KeyPress&);
    int bridgeHits = 0; // dev counter
    std::unique_ptr<juce::DialogWindow> recWin, voiceWin, beatWin, coloursWin;
    void showBeatGenerator();
    void showColours();
    std::unique_ptr<juce::DialogWindow> morphWin;
    void showMorph();
    SongHistory history;
    MixUndo mixUndo;   // undo / redo of the mixer (Edit > Undo while the Mixer tab is shown)
    std::unique_ptr<juce::DialogWindow> historyWin;
    void showHistory();
    std::unique_ptr<juce::DialogWindow> sliceWin;
    void showSlicer (int inst);
    std::unique_ptr<juce::DialogWindow> modWin;
    void showModMatrix();
    std::unique_ptr<juce::DialogWindow> midiWin, perfWin, resampleWin, analyserWin, evolveWin, chordWin, learnWin, songMapWin, coopWin, notesWin, noteFxWin, tuningWin, riffWin, audioNotesWin;
    void showNoteFx();
    void showTuning();
    void showRiffs();
    void showAudioToNotes();
    bool prepareBeatLanes (std::array<int, kBeatVoices>& lanes, std::array<int, kBeatVoices>& inst, int voices, const juce::String& kit);
    CoopSession coop { song };
    void showCoop();
    void showSongMap();
    void showEvolve();
    void showChords();
    void showLearn();
    void openToolWindow (std::unique_ptr<juce::DialogWindow>& slot, juce::Component* content, const juce::String& title, bool resizable = false);
    void showPerform();
    void showResample();
    void showAnalyser();
public:
    // Renders the current pattern / the song offline through the full mixer into a new sampler instrument. Returns its index or -1.
    int resampleToInstrument (const ResampleOptions& opt, juce::String& message);
    // The sound a Stretch effect would stretch (see fxStretchHook), stretched in one go into a new sampler instrument. Returns its index or -1.
    int stretchToInstrument (int track, int slot, int source, juce::String& message);
private:
    bool resampleRender (const ResampleOptions&, juce::AudioBuffer<float>&, juce::String& message);
    std::unique_ptr<RackWindow> rackWin;
    void showRackWindow();
    bool muteTakeMonitor = false;           // (tests: a camera take without sound from the speakers)
    std::unique_ptr<VisualSynth> visuals;   // the Visual synth: its window and its full screen (made when first asked for)
    VisualSynth& visualSynth();
    void showAutomationMenu (int leader);
    int pendingPlugins = 0;
    juce::String pluginsMissingNote;   // the plug-ins of the song that are not installed here (shown after "Plug-ins ready")
    juce::File exportOnReady, saveOnReady, polyOnReady;
    int polyInst = 4;
    juce::File scanTestOut; // dev: scan all plug-in folders, write the result list here, quit
    bool writeSong (const juce::File&);
    juce::TooltipWindow tooltips { this, 600 };

    juce::MenuBarComponent menuBar;
    TrackerGrid grid { song, engine };
    MixerPanel mixer { song, engine };
    SampleView sampleView { song, engine };   // not a child of this component: it fills the floating instrument window (instWin)
    std::unique_ptr<InstrumentWindow> instWin;   // (declared after sampleView so it is gone first)
public:
    void showInstrumentWindow (bool toggle = false);   // the floating sample / synth editor, for the selected instrument; `toggle` hides it again when it is the active window
    bool instrumentWindowOpen() const { return instWin != nullptr && instWin->isVisible(); }
private:
    void updateInstrumentWindow();
    bool instrumentWindowKey (const juce::KeyPress&);
    // The computer keyboard plays the selected instrument in every window (0.3.181), except where a text or value field has the cursor (it keeps
    // its keys). A note key that nothing used reaches the main component or the window, and these play it.
    bool playNoteKey (const juce::KeyPress&, bool inMainWindow);
    bool windowKey (const juce::KeyPress&, juce::Component* window);
    void globalFocusChanged (juce::Component* focused) override;   // (every window of ours that gets the focus is given anyWindowKeys)
    struct AnyWindowKeys : public juce::KeyListener
    {
        explicit AnyWindowKeys (MainComponent& m) : mc (m) {}
        bool keyPressed (const juce::KeyPress& k, juce::Component* window) override { return mc.windowKey (k, window); }
        MainComponent& mc;
    };
    AnyWindowKeys anyWindowKeys { *this };
    juce::String runNoteKeyTests();   // (--test-features)
    juce::String runChordRecordTests();   // (--test-features)
    juce::String runTempoModTests();      // (--test-features)
    juce::String runRollSelectTests();    // (--test-features)
    juce::String runSecurityTests();      // (--test-features, --test-security; 0.3.262)
    AutomationView autoView { song, grid, engine };
    std::unique_ptr<ClipEditor> clipEditor;    // the sample editor on the sound of an audio clip (made when it is first opened)
    void editClipSound();
    juce::String workTests();
    void workShots (const juce::File&);
    void showVoice();                                         // hum, sing or beatbox: the instrument plays along (VoicePanel.h)
    void newShots (const juce::File&);
    void dragOperationStarted (const juce::DragAndDropTarget::SourceDetails&) override;
    void dragOperationEnded (const juce::DragAndDropTarget::SourceDetails&) override;
    int viewBeforeDrag = -1;
    LaneView laneView { song, engine, grid };   // the song from left to right, one lane per track
    SessionView sessionView { song, engine, grid };   // clips and scenes, launched live
    // 0.3.220: the Mixer, Automation, Lanes and Session views in windows of their own (slot 0-3; null = docked in the main window)
    std::array<std::unique_ptr<DockWindow>, 4> docks;   // (declared after the views they show, so the windows are gone first)
    double lastA11y = 0.0;
    juce::Component::SafePointer<juce::DialogWindow> configDlg;
    FoldButton foldBtn;       // 0.3.264: folds the panels above the view away
    void foldTop (bool hide) { Config::get().topHidden = hide; Config::get().save(); resized(); repaint(); menuItemsChanged(); }
    UndockButton undockBtn;   // at the right end of the view tabs: the view that is showing goes into its own window
    struct TabRightClick : public juce::MouseListener
    {
        std::function<void (juce::Component*)> fn;
        void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu() && fn) fn (e.eventComponent); }
    } tabRightClick;
    bool dockChanged = false;   // (the configuration is saved on quit when a view was undocked or docked)
    static int dockSlot (View v) { return v == View::Mixer ? 0 : v == View::Auto ? 1 : v == View::Lanes ? 2 : v == View::Session ? 3 : -1; }
    static View slotView (int s) { static const View vs[4] = { View::Mixer, View::Auto, View::Lanes, View::Session }; return vs[juce::jlimit (0, 3, s)]; }
    static juce::String slotName (int s) { static const char* n[4] = { "Mixer", "Automation", "Lane view", "Session view" }; return n[juce::jlimit (0, 3, s)]; }
    juce::Component& slotComp (int s);
    juce::Button& slotTab (int s);
public:
    bool isFloating (View v) const { const int s = dockSlot (v); return s >= 0 && docks[(size_t) s] != nullptr; }
    void undockView (View v);                      // into its own window (the main window goes back to the pattern when it showed it)
    void redockView (View v, bool show = true);    // back into the main window (and shown there)
private:
    bool viewShown (View v) const { return view == v || isFloating (v); }
    void undoAnywhere (bool redo);
    View editTarget() const;   // the view that Undo / Copy / ... act on: the one in the active window
    void syncTabs();
    void restoreDocks();
    void showTabMenu (juce::Component* tab);
    juce::String runDockTests();   // (--test-features)
    // 0.3.221: the command palette (Ctrl+K), the groove pool and the performance window
    CommandPalette palette;
    std::vector<PaletteItem> paletteItems();
    std::unique_ptr<juce::DialogWindow> grooveWin, cpuWin;
    void bakeGroove();
    std::array<juce::uint64, kMaxTracks> stableHash {};   // what each track (leader) looked like, and since when (Time::getMillisecondCounterHiRes / 1000)
    std::array<double, kMaxTracks> stableSince {};
    double lastStableCheck = 0.0;
    void updateStable();
    juce::String trackDesc (int leader);
    juce::String runPaletteTests();   // (--test-features)
public:
    void showPalette();
    void showGroove();
    void showPerformance();
    double stableSeconds (int leader);
private:
    OrderList orderList { song, grid };
    TrackMap trackMap { song, grid };
    InfoPanel info { song, grid };
    InstrumentList instList { song };

    juce::TextButton newBtn { "New" }, openBtn { "Open" }, saveBtn { "Save" };
    IconButton playBtn { IconButton::Play }, playPatBtn { IconButton::Loop }, playCurBtn { IconButton::PlayCursor },
        stopBtn { IconButton::Stop }, editBtn { IconButton::Record };
    juce::TextButton configBtn { "Config" }, notesBtn { "Notes" };
    juce::Slider octaveSpin, stepSpin, scrollSpin, mainVol;
    juce::Label mainVolLbl;
    juce::Label octaveLbl, stepLbl, scrollLbl, statusLbl, posLbl;
    CpuMeter cpuMeter;
    juce::ToggleButton kjToggle { "KJ" }, followToggle { "Follow" }, smoothToggle { "Smooth" }, conToggle { "ConScroll" }, loopToggle { "Loop" }, metroToggle { "Click" };
    juce::TextButton viewPattern { "Pattern" }, viewMixer { "Mixer" }, viewAuto { "Automation" }, viewLanes { "Lanes" }, viewSession { "Session" };

    View view = View::Pattern;
    juce::File shotAllOut;
    int shotAllTicks = 0;
    int instW = 340, splitStartW = 340;
    bool splitDrag = false;
    juce::Rectangle<int> splitRect;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    juce::Rectangle<int> topCard, orderCard, centerCard, instCard, viewCard, tabStrip, posRect;
    juce::File currentFile;
    void addRecent (const juce::File& f, bool evenInTest = false);   // (0.3.266) the list of File > Open recent
    void openRecent (int index);
    void askVersion (bool byUser);   // is there a newer version? byUser: also says so when there is none
    std::unique_ptr<UpdateCheck> versionCheck;
    std::unique_ptr<juce::FileChooser> chooser;
    SampleIndex sampleIndex;                        // the indexed sample library (scans in the background, cache file in the app data folder)
    std::unique_ptr<SamplePreview> samplePreview;   // declared after deviceManager: destroyed first
    void chooseSample (const juce::String& title, std::function<void (const juce::File&)> done, juce::Component* parent = nullptr); // parent: the component the browser opens inside (default: the main window)
    void rememberBrowserView (bool library);
    void showSampleLibrary (const juce::String& title, std::function<void (const juce::File&)> done, juce::Component* parent = nullptr);   // the indexed library (SampleLibrary.h)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
} // namespace tk
