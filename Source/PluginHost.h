#pragma once
#include "Look.h"
#include "Engine.h"
#include "Vst2Format.h"
#include "ClapFormat.h"
#include "Diag.h"
#include "FloatWin.h"
#include "TrackBar.h"
#include <functional>

namespace tk
{
// The content of a plug-in window that has the bar: the bar on top, the plug-in's own editor below it. The window follows the size the editor asks for
// (a plug-in that resizes itself) and the editor follows the size of the window (the user drags the border).
class PluginFrame : public juce::Component
{
public:
    PluginFrame (juce::AudioProcessorEditor* ed, PluginTrackBarSpec spec) : editor (ed), bar (std::move (spec))
    {
        addAndMakeVisible (bar);
        addAndMakeVisible (*editor);
        setSize (editor->getWidth(), editor->getHeight() + PluginTrackBar::kHeight);
    }

    juce::AudioProcessorEditor& getEditor() { return *editor; }
    PluginTrackBar& getBar() { return bar; }

    void resized() override
    {
        auto r = getLocalBounds();
        bar.setBounds (r.removeFromTop (PluginTrackBar::kHeight));
        laying = true;
        editor->setBounds (r);
        laying = false;
    }

    void childBoundsChanged (juce::Component* c) override
    {
        if (c != editor.get() || laying) return;
        const int w = editor->getWidth(), h = editor->getHeight() + PluginTrackBar::kHeight;
        if (w != getWidth() || h != getHeight()) setSize (w, h);   // the plug-in asked for another size
    }

private:
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    PluginTrackBar bar;
    bool laying = false;
};

//==============================================================================
// Window that shows a hosted plug-in's own editor.
class PluginWindow : public juce::DocumentWindow, private juce::AudioProcessorParameter::Listener
{
public:
    // onTouch(plugin, parameterIndex) fires when the user grabs a control in the plug-in's own editor.
    // `bar` (a plug-in instrument): the Track bar above the editor.
    PluginWindow (juce::AudioPluginInstance& p, const juce::String& title, std::function<void (PluginWindow*)> onClose,
                  std::function<void (juce::AudioProcessor*, int)> onTouch, PluginTrackBarSpec bar = {})
        : juce::DocumentWindow (title, Config::get().theme().card, juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton),
          plugin (&p), closeFn (std::move (onClose)), touchFn (std::move (onTouch))
    {
        for (auto* prm : p.getParameters()) prm->addListener (this);
        setUsingNativeTitleBar (true);
        setAlwaysOnTop (true); // plug-in windows stay above the main window
        Diag::note ("opening the window of plug-in " + p.getName());
        juce::AudioProcessorEditor* ed = p.hasEditor() ? p.createEditorIfNeeded() : nullptr;
        Diag::note ("the window of plug-in " + p.getName() + " is open");
        if (ed == nullptr) ed = new juce::GenericAudioProcessorEditor (p);
        if (bar.isSet())
        {
            auto* frame = new PluginFrame (ed, std::move (bar));
            trackBar = &frame->getBar();
            setContentOwned (frame, true);
        }
        else setContentOwned (ed, true);
        // a plug-in editor that can change its size (and the generic parameter list) gets the maximise button and F11 like the other floating windows;
        // an editor of a fixed size has nothing to fill a bigger window with, so it stays as it is
        const bool canResize = ed->isResizable() || dynamic_cast<juce::GenericAudioProcessorEditor*> (ed) != nullptr;
        setResizable (canResize, false);
        if (canResize) floatwin::makeFullScreenAble (*this, true);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
        toFront (true);
    }

    ~PluginWindow() override
    {
        for (auto* prm : plugin->getParameters()) prm->removeListener (this);
    }

    void closeButtonPressed() override { if (closeFn) closeFn (this); }
    juce::AudioProcessor* getPlugin() const { return plugin; }
    PluginTrackBar* getTrackBar() const { return trackBar; }   // null for an effect (no bar)

private:
    PluginTrackBar* trackBar = nullptr;   // (inside the content frame, which the window owns)
    void parameterValueChanged (int, float) override {}
    void parameterGestureChanged (int index, bool starting) override
    {
        if (starting && touchFn) touchFn (plugin, index);
    }

    juce::AudioProcessor* plugin;
    std::function<void (PluginWindow*)> closeFn;
    std::function<void (juce::AudioProcessor*, int)> touchFn;
};

//==============================================================================
// Plug-in list (cached on disk), out-of-process scanning, instance creation and editor windows.
// Scanning launches this executable with --scan-plugin so a crashing plug-in cannot take the host down.
class PluginHost : public juce::ChangeBroadcaster, private juce::Thread
{
public:
    using CreateCallback = std::function<void (std::unique_ptr<juce::AudioPluginInstance>, const juce::String& error)>;

    PluginHost() : juce::Thread ("Plug-in scan")
    {
        formats.addFormat (new juce::VST3PluginFormat());
        formats.addFormat (new vst2::Format());
        formats.addFormat (new clapfmt::Format());
        load();
    }

    ~PluginHost() override
    {
        stopThread (8000);
        windows.clear();
        masterReference.clear();
    }

    std::function<void (juce::AudioProcessor*, int)> onParamTouched; // message thread

    juce::KnownPluginList& getList() { return list; }
    bool isScanning() const { return isThreadRunning(); }
    juce::String getStatus() const { const juce::ScopedLock sl (statusLock); return status; }

    static juce::File& otherListFile() { static juce::File f; return f; }   // (the tests: never the user's own list)
    static juce::File listFile()
    {
        if (otherListFile() != juce::File()) return otherListFile();
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
            .getChildFile ("TrackerDAW").getChildFile ("plugins.xml");
    }

    void startScan (bool rescanAll)
    {
        if (isThreadRunning()) return;
        forceAll = rescanAll;
        setStatus ("Scanning...");
        startThread();
    }

    void createInstance (const juce::PluginDescription& d, CreateCallback cb)
    {
        // The trouble log names every plug-in before it is created: when the app dies inside one, the last line says which.
        const auto what = d.name + " (" + d.pluginFormatName + ", " + juce::File (d.fileOrIdentifier).getFileName() + ")";
        Diag::note ("loading plug-in " + what);
        const auto t0 = juce::Time::getMillisecondCounter();
        formats.createPluginInstanceAsync (d, 44100.0, 512, [what, t0, cb = std::move (cb)] (std::unique_ptr<juce::AudioPluginInstance> p, const juce::String& err)
        {
            Diag::note ("plug-in " + what + (p != nullptr ? " created in " + juce::String ((int) (juce::Time::getMillisecondCounter() - t0)) + " ms" : " FAILED: " + err));
            cb (std::move (p), err);
            Diag::note ("plug-in " + what + " is in place");
        });
    }

    //==========================================================================
    // `bar` (plug-in instruments only): the Track bar above the editor
    void showEditor (juce::AudioPluginInstance* p, const juce::String& title, PluginTrackBarSpec bar = {})
    {
        if (p == nullptr) return;
        for (auto* w : windows)
            if (w->getPlugin() == p) { if (auto* b = w->getTrackBar()) b->rebuild(); w->toFront (true); return; }
        juce::WeakReference<PluginHost> self (this);
        windows.add (new PluginWindow (*p, title, [self] (PluginWindow* w)
        {
            juce::MessageManager::callAsync ([ref = self, w]
            {
                if (ref != nullptr && ref->windows.contains (w)) ref->windows.removeObject (w);
            });
        },
        [self] (juce::AudioProcessor* proc, int idx)
        {
            juce::MessageManager::callAsync ([ref = self, proc, idx]
            {
                if (ref != nullptr && ref->onParamTouched) ref->onParamTouched (proc, idx);
            });
        }, std::move (bar)));
    }

    void closeEditor (juce::AudioProcessor* p)
    {
        for (int i = windows.size(); --i >= 0;)
            if (windows[i]->getPlugin() == p) windows.remove (i);
    }

    PluginWindow* findWindow (juce::AudioProcessor* p) const   // (also for the dev tests)
    {
        for (auto* w : windows) if (w->getPlugin() == p) return w;
        return nullptr;
    }

    void closeAllEditors() { windows.clear(); }
    bool hasOpenEditors() const { return windows.size() > 0; }

    // A computer-keyboard note pressed while a plug-in window has the focus: (plug-in, key code, character). The plug-in's own window
    // swallows key presses, so they are read from the keyboard state here and forwarded to the main program's key-jazz.
    std::function<void (juce::AudioProcessor*, int, juce::juce_wchar)> onBridgeKey; // message thread

private:
    struct Job
    {
        std::unique_ptr<juce::ChildProcess> proc;
        juce::File out;
        juce::String file;
        juce::int64 started = 0;
    };

    void load()
    {
        if (auto xml = juce::parseXML (listFile())) list.recreateFromXml (*xml);
    }

    void save()
    {
        listFile().getParentDirectory().createDirectory();
        if (auto xml = list.createXml()) xml->writeTo (listFile());
    }

    void setStatus (const juce::String& s)
    {
        { const juce::ScopedLock sl (statusLock); status = s; }
        juce::MessageManager::callAsync ([ref = juce::WeakReference<PluginHost> (this)] { if (ref != nullptr) ref->sendChangeMessage(); });
    }

    void run() override
    {
        list.clearBlacklistedFiles();   // files that failed before get another chance

        // Only the folders the user set in the options are scanned (VST2 folders for .dll plug-ins, VST3 folders for .vst3, CLAP folders for .clap).
        auto foldersOf = [] (const juce::String& txt)
        {
            juce::Array<juce::File> r;
            for (auto dir : juce::StringArray::fromTokens (txt, ";|\n", "\""))
                if (dir.trim().isNotEmpty()) r.addIfNotAlreadyThere (juce::File (dir.trim().unquoted()));
            return r;
        };
        const auto dirs2 = foldersOf (Config::get().vst2Paths), dirs3 = foldersOf (Config::get().vst3Paths), dirsC = foldersOf (Config::get().clapPaths);
        auto dirsOf = [&] (const juce::String& format) -> const juce::Array<juce::File>& { return format == "VST3" ? dirs3 : format == "CLAP" ? dirsC : dirs2; };

        // plug-ins found earlier in folders that are no longer in the options leave the list. (0.3.265: a kind without any folder set is left as it is.
        // Before, a scan with empty folder fields threw the whole list away.)
        for (auto& d : list.getTypes())
        {
            const auto& dirs = dirsOf (d.pluginFormatName);
            if (dirs.isEmpty()) continue;
            if (forceAll) { list.removeType (d); continue; }
            const juce::File f (d.fileOrIdentifier);
            bool inside = false;
            for (auto& dir : dirs) if (f == dir || f.isAChildOf (dir)) inside = true;
            if (! inside) list.removeType (d);
        }

        juce::StringArray todo;
        int missingDirs = 0;
        for (int fi = 0; fi < formats.getNumFormats(); ++fi)
        {
            auto* fmt = formats.getFormat (fi);
            juce::FileSearchPath where;
            for (auto& dir : dirsOf (fmt->getName()))
            {
                if (dir.isDirectory()) where.add (dir); else if (fmt->getName() != "CLAP") ++missingDirs;   // (the usual CLAP folders are filled in for everyone, so they may be absent)
            }
            for (auto& f : fmt->searchPathsForPlugins (where, true, true))
                if (forceAll || (! list.isListingUpToDate (f, *fmt) && ! list.getBlacklistedFiles().contains (f)))
                    todo.add (f);
        }
        if (dirs2.isEmpty() && dirs3.isEmpty() && dirsC.isEmpty())
        {
            save();
            setStatus ("No plug-in folders set - add your VST2, VST3 or CLAP folders in Options (Config)");
            return;
        }

        const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
        const auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tracker-scan-" + juce::String::toHexString (juce::Time::currentTimeMillis()));
        tmp.createDirectory();

        std::vector<Job> jobs;
        int next = 0, done = 0, found = 0, failedCount = 0;
        const int total = todo.size();
        const int maxJobs = 4;
        while (! threadShouldExit() && (next < total || ! jobs.empty()))
        {
            while ((int) jobs.size() < maxJobs && next < total)
            {
                Job j;
                j.file = todo[next];
                j.out = tmp.getChildFile ("scan-" + juce::String (next) + ".xml");
                j.out.deleteFile();
                j.proc = std::make_unique<juce::ChildProcess>();
                j.started = juce::Time::getMillisecondCounter();
                if (! j.proc->start (juce::StringArray { exe.getFullPathName(), "--scan-plugin", j.file, j.out.getFullPathName() }, 0))
                {
                    list.addToBlacklist (j.file);
                    ++done;
                }
                else
                    jobs.push_back (std::move (j));
                ++next;
            }

            for (size_t i = 0; i < jobs.size();)
            {
                auto& j = jobs[i];
                const bool timeout = juce::Time::getMillisecondCounter() - (juce::uint32) j.started > 45000;
                if (j.proc->isRunning() && ! timeout) { ++i; continue; }
                if (timeout) j.proc->kill();

                int n = 0;
                if (auto xml = juce::parseXML (j.out))
                    for (auto* e : xml->getChildIterator())
                    {
                        juce::PluginDescription d;
                        if (d.loadFromXml (*e)) { list.addType (d); ++n; }
                    }
                if (n == 0) { list.addToBlacklist (j.file); ++failedCount; }
                found += n;
                j.out.deleteFile();
                jobs.erase (jobs.begin() + (long) i);
                ++done;
                if (done % 10 == 0) save();
                setStatus ("Scanning " + juce::String (done) + " / " + juce::String (total) + "  -  " + juce::String (found) + " found");
            }
            wait (60);
        }
        for (auto& j : jobs) j.proc->kill();
        save();
        tmp.deleteRecursively();
        int nv2 = 0, nv3 = 0, nvc = 0;
        for (auto& t : list.getTypes()) (t.pluginFormatName == "VST3" ? nv3 : t.pluginFormatName == "CLAP" ? nvc : nv2)++;
        setStatus ("Found " + juce::String (list.getNumTypes()) + " plug-ins  (" + juce::String (nv3) + " VST3, " + juce::String (nv2) + " VST2, " + juce::String (nvc) + " CLAP)"
                   + (dirs2.isEmpty() && dirs3.isEmpty() ? juce::String ("  -  no VST folders set in Config > General, so only CLAP was scanned") : juce::String())
                   + (missingDirs > 0 ? "  -  " + juce::String (missingDirs) + " folder(s) not found" : juce::String())
                   + (failedCount > 0 ? "  -  " + juce::String (failedCount) + " file(s) could not be read" : juce::String()));
    }

    juce::AudioPluginFormatManager formats;
    juce::KnownPluginList list;
    juce::OwnedArray<PluginWindow> windows;

    // Keeps the plug-in windows above the main window (only while this program is in front, so other programs are never covered) and
    // forwards the note keys typed while a plug-in window is the active one.
    struct Bridge : private juce::Timer
    {
        explicit Bridge (PluginHost& h) : host (h) { startTimer (8); }
        PluginHost& host;
        juce::Array<int> held;
        void timerCallback() override
        {
            auto& ws = host.windows;
            if (ws.isEmpty()) { held.clear(); return; }
            const bool fg = juce::Process::isForegroundProcess();
            for (auto* w : ws) if (w->isAlwaysOnTop() != fg) w->setAlwaysOnTop (fg);
            PluginWindow* front = nullptr;
            for (auto* w : ws) if (w->isActiveWindow()) front = w;
            if (front == nullptr || ! host.onBridgeKey) { held.clear(); return; }
            const auto mods = juce::ModifierKeys::getCurrentModifiersRealtime();
            if (mods.isCtrlDown() || mods.isAltDown() || mods.isCommandDown()) return;
            juce::String keys, vks;
            noteKeys (keys, vks, Config::get().keyLayout);
            for (int i = 0; i < keys.length(); ++i)
            {
                const juce::juce_wchar ch = keys[i];
                const int code = (int) juce::CharacterFunctions::toUpperCase (vks[i]);
                const bool down = juce::KeyPress::isKeyCurrentlyDown (code);
                if (down && ! held.contains (code)) { held.add (code); host.onBridgeKey (front->getPlugin(), code, ch); if (host.windows.isEmpty()) return; }
                else if (! down) held.removeFirstMatchingValue (code);
            }
        }
    };
    Bridge bridge { *this };
    juce::CriticalSection statusLock;
    juce::String status;
    bool forceAll = false;

    JUCE_DECLARE_WEAK_REFERENCEABLE (PluginHost)
};

// Out-of-process scan entry point (Main.cpp): writes the descriptions found in one plug-in file as XML.
inline void runPluginScan (const juce::String& file, const juce::File& out)
{
    juce::OwnedArray<juce::PluginDescription> found;
    if (juce::File (file).hasFileExtension ("dll"))
    {
        vst2::Format fmt;
        fmt.findAllTypesForFile (found, file);
    }
    else if (juce::File (file).hasFileExtension ("clap"))
    {
        clapfmt::Format fmt;
        fmt.findAllTypesForFile (found, file);
    }
    else
    {
        juce::VST3PluginFormat fmt;
        fmt.findAllTypesForFile (found, file);
    }
    juce::XmlElement root ("PLUGINS");
    for (auto* d : found) root.addChildElement (d->createXml().release());
    root.writeTo (out);
}

//==============================================================================
// Category of a plug-in for the picker. Worked out from what the plug-in says about itself (VST3 sub-categories such as
// "Fx|Reverb") and from words in its name (VST2 plug-ins only say "Synth" or "Effect").
inline juce::StringArray pluginCategoryNames (bool instruments)
{
    return instruments ? juce::StringArray { "Synth", "Sampler", "Drums", "Piano & keys", "Orchestral", "Guitar & bass", "Other" }
                       : juce::StringArray { "Reverb", "Delay", "EQ", "Filter", "Dynamics", "Distortion", "Modulation", "Pitch & vocal", "Stereo", "Analyzer", "Other" };
}

inline juce::String autoPluginCategory (const juce::PluginDescription& d)
{
    const auto cat = d.category.toLowerCase();
    const auto name = " " + d.name.toLowerCase() + " ";
    auto has = [] (const juce::String& text, std::initializer_list<const char*> words)
    {
        for (auto* w : words) if (text.contains (w)) return true;
        return false;
    };
    if (d.isInstrument)
    {
        if (has (cat, { "drum" }))    return "Drums";
        if (has (cat, { "sampler" })) return "Sampler";
        if (has (cat, { "piano" }))   return "Piano & keys";
        if (has (name, { "drum", "battery", "percussion", " kick", " 808", " 909", "beat" })) return "Drums";
        if (has (name, { "piano", " keys", "organ", "rhodes", "clav", "wurli", " b-3", "keyscape" })) return "Piano & keys";
        if (has (name, { "string", "orchestra", "brass", "woodwind", "choir", "symphon", "abbey road", "cello", "violin" })) return "Orchestral";
        if (has (name, { "guitar", " bass ", "strum" })) return "Guitar & bass";
        if (has (name, { "sampler", "kontakt", "sample", "player", "halion", "sforzando" })) return "Sampler";
        if (has (cat, { "synth" })) return "Synth";
        return "Other";
    }
    if (has (cat, { "reverb" }))                 return "Reverb";
    if (has (cat, { "delay" }))                  return "Delay";
    if (has (cat, { "eq" }))                     return "EQ";
    if (has (cat, { "filter" }))                 return "Filter";
    if (has (cat, { "dynamics", "mastering" }))  return "Dynamics";
    if (has (cat, { "distortion" }))             return "Distortion";
    if (has (cat, { "modulation" }))             return "Modulation";
    if (has (cat, { "pitch", "vocal" }))         return "Pitch & vocal";
    if (has (cat, { "spatial", "surround", "stereo" })) return "Stereo";
    if (has (cat, { "analyzer" }))               return "Analyzer";
    if (has (name, { "reverb", "verb", " room", " hall", " plate", "space" })) return "Reverb";
    if (has (name, { "delay", "echo" })) return "Delay";
    if (has (name, { " eq", "eq ", "equal" })) return "EQ";
    if (has (name, { "comp", "limit", " gate", "dynamic", "maxim", "transient", "de-ess", "deess", "leveler" })) return "Dynamics";
    if (has (name, { "dist", "satur", "drive", " amp", "fuzz", "crush", "tape", "tube", "clip" })) return "Distortion";
    if (has (name, { "chorus", "flang", "phas", "tremolo", "vibrato", "rotary", "ensemble" })) return "Modulation";
    if (has (name, { "filter", "wah" })) return "Filter";
    if (has (name, { "pitch", "tune", "vocoder", "vocal", "harmon" })) return "Pitch & vocal";
    if (has (name, { "stereo", "imager", "width", " pan" })) return "Stereo";
    if (has (name, { "analy", "meter", "scope", "spectrum", "loudness" })) return "Analyzer";
    return "Other";
}

// The category the picker shows: the one set by hand, otherwise the automatic one.
inline juce::String pluginCategory (const juce::PluginDescription& d)
{
    const auto own = Config::get().pluginCats[d.createIdentifierString()];
    return own.isNotEmpty() ? own : autoPluginCategory (d);
}

//==============================================================================
// Searchable list of the scanned plug-ins; double-click or "Select" picks one.
class PluginPicker : public juce::Component, private juce::ListBoxModel, private juce::ChangeListener
{
public:
    PluginPicker (PluginHost& h, bool wantInstruments, std::function<void (const juce::PluginDescription&)> pick)
        : host (h), instruments (wantInstruments), onPick (std::move (pick))
    {
        search.setTextToShowWhenEmpty ("Search plug-ins...", Config::get().theme().textDim);
        search.onTextChange = [this] { rebuild(); };
        catBox.setTooltip ("Show only the plug-ins of one category. Right-click a plug-in to put it in another category.");
        catBox.onChange = [this] { rebuild(); };
        addAndMakeVisible (catBox);
        addAndMakeVisible (search);
        listBox.setModel (this);
        listBox.setRowHeight (28);
        addAndMakeVisible (listBox);
        rescan.setButtonText ("Rescan");
        rescan.setTooltip ("Scan the VST2, VST3 and CLAP folders set in the options for new plug-ins");
        rescan.onClick = [this] { host.startScan (false); };
        addAndMakeVisible (rescan);
        select.setButtonText ("Select");
        select.onClick = [this] { choose (listBox.getSelectedRow()); };
        addAndMakeVisible (select);
        statusLbl.setColour (juce::Label::textColourId, Config::get().theme().textDim);
        addAndMakeVisible (statusLbl);
        host.addChangeListener (this);
        if (host.getStatus().isEmpty() && host.getList().getNumTypes() > 0)
            statusLbl.setText (juce::String (host.getList().getNumTypes()) + " plug-ins in the saved list - Rescan only finds new ones", juce::dontSendNotification);
        rebuild();
        setSize (680, 520);
        if (host.getList().getNumTypes() == 0 && ! host.isScanning()) host.startScan (false);
    }

    ~PluginPicker() override { host.removeChangeListener (this); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        auto top = r.removeFromTop (28);
        rescan.setBounds (top.removeFromRight (80));
        top.removeFromRight (8);
        catBox.setBounds (top.removeFromRight (190));
        top.removeFromRight (8);
        search.setBounds (top);
        r.removeFromTop (8);
        auto bottom = r.removeFromBottom (30);
        select.setBounds (bottom.removeFromRight (90));
        statusLbl.setBounds (bottom);
        r.removeFromBottom (8);
        listBox.setBounds (r);
    }

private:
    int getNumRows() override { return shown.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool sel) override
    {
        if (row >= shown.size()) return;
        const auto th = Config::get().theme();
        if (sel) { g.setColour (th.accent); tk::sqFill (g, 2.0f, 1.0f, (float) w - 4, (float) h - 2, 6.0f); }
        const auto& d = shown.getReference (row);
        g.setColour (sel ? th.accentText : th.text);
        g.setFont (uiFont (14.0f, true));
        g.drawText (d.name, 10, 0, w * 2 / 5, h, juce::Justification::centredLeft, true);
        g.setColour (sel ? th.accentText.withAlpha (0.8f) : th.textDim);
        g.setFont (uiFont (12.5f));
        g.drawText (pluginCategory (d) + (Config::get().pluginCats[d.createIdentifierString()].isNotEmpty() ? " *" : ""), w * 2 / 5 + 14, 0, w / 5, h, juce::Justification::centredLeft, true);
        g.setColour (sel ? th.accentText.withAlpha (0.8f) : th.textDim);
        g.setFont (uiFont (12.5f));
        g.drawText (d.manufacturerName + "   [" + (d.pluginFormatName == "VST" ? juce::String ("VST2") : d.pluginFormatName) + "]", w * 3 / 5 + 14, 0, w * 2 / 5 - 22, h,
                    juce::Justification::centredRight, true);
    }

    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override { choose (row); }

    // Right-click: put the plug-in in another category (kept in the settings; "Automatic" goes back to the app's own guess).
    void listBoxItemClicked (int row, const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu() || row < 0 || row >= shown.size()) return;
        const auto d = shown[row];
        const auto key = d.createIdentifierString();
        const auto own = Config::get().pluginCats[key];
        const auto names = allCategories();
        juce::PopupMenu m;
        m.addSectionHeader ("Category of " + d.name);
        m.addItem (1, "Automatic (" + autoPluginCategory (d) + ")", true, own.isEmpty());
        m.addSeparator();
        for (int i = 0; i < names.size(); ++i) m.addItem (10 + i, names[i], true, own == names[i]);
        m.addSeparator();
        m.addItem (2, "New category...");
        juce::Component::SafePointer<PluginPicker> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options(), [safe, key, names] (int r)
        {
            if (safe == nullptr || r == 0) return;
            if (r == 1) safe->setCategory (key, {});
            else if (r >= 10) safe->setCategory (key, names[r - 10]);
            else
            {
                auto* w = new juce::AlertWindow ("New category", "Name of the new category:", juce::MessageBoxIconType::NoIcon);
                w->addTextEditor ("name", {});
                w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
                w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
                w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, key, w] (int ok)
                {
                    const auto name = w->getTextEditorContents ("name").trim();
                    if (ok == 1 && name.isNotEmpty() && safe != nullptr) safe->setCategory (key, name);
                }), true);
            }
        });
    }

    void setCategory (const juce::String& key, const juce::String& cat)
    {
        if (cat.isEmpty()) Config::get().pluginCats.remove (juce::StringRef (key)); else Config::get().pluginCats.set (key, cat);
        Config::get().save();
        rebuild();
    }

    // The fixed categories plus the ones the user made (for this kind of plug-in).
    juce::StringArray allCategories() const
    {
        auto names = pluginCategoryNames (instruments);
        for (auto& d : host.getList().getTypes())
            if (d.isInstrument == instruments) names.addIfNotAlreadyThere (pluginCategory (d));
        return names;
    }

    void changeListenerCallback (juce::ChangeBroadcaster*) override
    {
        statusLbl.setText (host.getStatus(), juce::dontSendNotification);
        rebuild();
    }

    void rebuild()
    {
        shown.clear();
        const auto q = search.getText().trim();
        // Category filter: only categories that have plug-ins, with how many; the choice is kept while the list is rebuilt.
        const auto names = allCategories();
        juce::Array<int> counts; counts.insertMultiple (0, 0, names.size());
        int total = 0;
        for (auto& d : host.getList().getTypes())
            if (d.isInstrument == instruments) { ++total; ++counts.getReference (names.indexOf (pluginCategory (d))); }
        if (catBox.getSelectedId() > 1) wantedCat = catNames[catBox.getSelectedId() - 2]; else if (catBox.getSelectedId() == 1) wantedCat.clear();
        catBox.clear (juce::dontSendNotification);
        catNames.clear();
        catBox.addItem ("All categories (" + juce::String (total) + ")", 1);
        for (int i = 0; i < names.size(); ++i)
            if (counts[i] > 0) { catNames.add (names[i]); catBox.addItem (names[i] + " (" + juce::String (counts[i]) + ")", catNames.size() + 1); }
        if (! catNames.contains (wantedCat)) wantedCat.clear();
        catBox.setSelectedId (wantedCat.isEmpty() ? 1 : catNames.indexOf (wantedCat) + 2, juce::dontSendNotification);
        for (auto& d : host.getList().getTypes())
        {
            if (d.isInstrument != instruments) continue;
            if (q.isNotEmpty() && ! d.name.containsIgnoreCase (q) && ! d.manufacturerName.containsIgnoreCase (q)) continue;
            if (wantedCat.isNotEmpty() && pluginCategory (d) != wantedCat) continue;
            shown.add (d);
        }
        struct Cmp { static int compareElements (const juce::PluginDescription& a, const juce::PluginDescription& b)
                     { return a.name.compareNatural (b.name); } } cmp;
        shown.sort (cmp);
        listBox.updateContent();
        listBox.repaint();
        if (statusLbl.getText().isEmpty())
            statusLbl.setText (juce::String (shown.size()) + (instruments ? " instruments" : " effects"), juce::dontSendNotification);
    }

    void choose (int row)
    {
        if (row < 0 || row >= shown.size()) return;
        const auto d = shown[row];
        auto cb = onPick;
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>()) dw->exitModalState (1);
        if (cb) juce::MessageManager::callAsync ([cb, d] { cb (d); });
    }

    PluginHost& host;
    bool instruments;
    std::function<void (const juce::PluginDescription&)> onPick;
    juce::Array<juce::PluginDescription> shown;
    juce::TextEditor search;
    juce::ComboBox catBox;
    juce::StringArray catNames;   // categories in the box, in its order
    juce::String wantedCat;       // chosen category, empty = all
    juce::ListBox listBox;
    juce::TextButton rescan, select;
    juce::Label statusLbl;
};

inline void launchPluginPicker (PluginHost& host, bool instruments, std::function<void (const juce::PluginDescription&)> pick)
{
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (new PluginPicker (host, instruments, std::move (pick)));
    o.dialogTitle = instruments ? "Choose a plug-in instrument" : "Choose a plug-in effect";
    o.dialogBackgroundColour = Config::get().theme().card;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = true;
    o.launchAsync();
}
} // namespace tk
