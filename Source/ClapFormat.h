#pragma once
// CLAP plug-in host (0.3.265). JUCE has none, so this talks to the plug-ins through the official CLAP headers (third_party/clap, MIT licence) and shows
// them to the rest of the program as an ordinary juce::AudioPluginInstance, like the VST2 host (Vst2Format.h) does.
//
// Threads, as CLAP wants them: creating, activating, state, parameter texts and the window happen on the message thread; start / stop of processing, process
// and (while active) flush on "the audio thread", which is whichever thread renders, marked by AudioScope for the time of the call.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "Transport.h"
#include "Vst2Format.h"   // (dllBits)
#include "Config.h"
#include <clap/clap.h>
#include <atomic>
#include <map>
#include <memory>
#include <unordered_map>
#include <vector>
#if JUCE_WINDOWS
 #include <windows.h>
#else
 #include <dlfcn.h>
#endif

namespace tk::clapfmt
{
inline juce::String text (const char* s) { return s != nullptr ? juce::String::fromUTF8 (s) : juce::String(); }

inline thread_local int audioDepth = 0;
struct AudioScope { AudioScope() { ++audioDepth; } ~AudioScope() { --audioDepth; } };
inline bool onMessageThread() { auto* mm = juce::MessageManager::getInstanceWithoutCreating(); return mm != nullptr && mm->isThisTheMessageThread(); }

//==============================================================================
// One loaded .clap file. Every plug-in of the file that is in use shares it; it is let go when the last one is gone.
class Library
{
public:
    static std::shared_ptr<Library> open (const juce::File& file, juce::String& error)
    {
        static std::map<juce::String, std::weak_ptr<Library>> loaded;
        const auto key = file.getFullPathName();
        if (auto l = loaded[key].lock()) return l;
        auto l = std::make_shared<Library>();
        if (! l->load (file, error)) return nullptr;
        loaded[key] = l;
        return l;
    }

    // A plug-in inside this program (the tests)
    static std::shared_ptr<Library> fromEntry (const clap_plugin_entry_t* e, juce::String& error)
    {
        auto l = std::make_shared<Library>();
        return l->start (e, "builtin", error) ? l : nullptr;
    }

    ~Library()
    {
        if (entry != nullptr && entry->deinit != nullptr) entry->deinit();
        unload();
    }

    juce::uint32 count() const { return factory->get_plugin_count (factory); }
    const clap_plugin_descriptor_t* descriptor (juce::uint32 i) const { return factory->get_plugin_descriptor (factory, i); }
    const clap_plugin_t* create (const clap_host_t* host, const char* id) const { return factory->create_plugin (factory, host, id); }

private:
    bool start (const clap_plugin_entry_t* e, const juce::String& path, juce::String& error)
    {
        if (e == nullptr || e->init == nullptr || e->get_factory == nullptr) { error = "Not a CLAP plug-in (no clap_entry)"; return false; }
        if (! clap_version_is_compatible (e->clap_version)) { error = "Made for an old test version of CLAP"; return false; }
        if (! e->init (path.toRawUTF8())) { error = "The plug-in file could not start"; return false; }
        entry = e;
        factory = (const clap_plugin_factory_t*) e->get_factory (CLAP_PLUGIN_FACTORY_ID);
        if (factory == nullptr) { error = "There are no plug-ins in this file"; return false; }
        return true;
    }

    bool load (const juce::File& file, juce::String& error)
    {
        const clap_plugin_entry_t* e = nullptr;
       #if JUCE_WINDOWS
        lib = LoadLibraryExW (file.getFullPathName().toWideCharPointer(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);   // (the DLLs it needs are looked for beside it first)
        if (lib == nullptr) { error = "Could not load the file (error " + juce::String ((int) GetLastError()) + ")"; return false; }
        e = (const clap_plugin_entry_t*) GetProcAddress (lib, "clap_entry");
       #else
        auto bin = file;
        if (file.isDirectory())   // (macOS: a bundle)
        {
            const auto dir = file.getChildFile ("Contents/MacOS");
            bin = dir.getChildFile (file.getFileNameWithoutExtension());
            if (! bin.existsAsFile()) for (auto& f : dir.findChildFiles (juce::File::findFiles, false)) { bin = f; break; }
        }
        lib = dlopen (bin.getFullPathName().toRawUTF8(), RTLD_LOCAL | RTLD_NOW);
        if (lib == nullptr) { error = "Could not load the file (" + text (dlerror()) + ")"; return false; }
        e = (const clap_plugin_entry_t*) dlsym (lib, "clap_entry");
       #endif
        return start (e, file.getFullPathName(), error);   // (a failure: the destructor unloads)
    }

    void unload()
    {
        if (lib == nullptr) return;
       #if JUCE_WINDOWS
        FreeLibrary (lib);
       #else
        dlclose (lib);
       #endif
        lib = nullptr;
    }

   #if JUCE_WINDOWS
    HMODULE lib = nullptr;
   #else
    void* lib = nullptr;
   #endif
    const clap_plugin_entry_t* entry = nullptr;
    const clap_plugin_factory_t* factory = nullptr;
};

//==============================================================================
// What a plug-in sees of this program, and the plug-in itself. Made before the Instance, because a plug-in asks its host questions while it is being created.
class Core
{
public:
    explicit Core (std::shared_ptr<Library> l) : lib (std::move (l))
    {
        host.clap_version = CLAP_VERSION_INIT;
        host.host_data = this;
        host.name = "M-Track3r"; host.vendor = "M-Track3r"; host.url = ""; host.version = JUCE_APPLICATION_VERSION_STRING;
        host.get_extension = &Core::getExtension;
        host.request_restart = [] (const clap_host_t* h) { of (h).wantRestart = true; };
        host.request_process = [] (const clap_host_t*) {};                                  // (it always runs)
        host.request_callback = [] (const clap_host_t* h) { of (h).wantCallback = true; };
    }

    ~Core() { if (plugin != nullptr) plugin->destroy (plugin); }

    bool create (const char* id, juce::String& error)
    {
        plugin = lib->create (&host, id);
        if (plugin == nullptr) { error = "The file did not make this plug-in"; return false; }
        if (! plugin->init (plugin)) { plugin->destroy (plugin); plugin = nullptr; error = "The plug-in could not start"; return false; }
        ext (audioPorts, CLAP_EXT_AUDIO_PORTS); ext (notePorts, CLAP_EXT_NOTE_PORTS); ext (params, CLAP_EXT_PARAMS); ext (state, CLAP_EXT_STATE);
        ext (latency, CLAP_EXT_LATENCY); ext (gui, CLAP_EXT_GUI); ext (timer, CLAP_EXT_TIMER_SUPPORT);
        for (int in = 0; in < 2; ++in)
        {
            const auto n = audioPorts != nullptr ? juce::jmin (audioPorts->count (plugin, in == 1), 64u) : 0u;
            for (juce::uint32 i = 0; i < n; ++i)
            {
                clap_audio_port_info_t pi {};
                if (! audioPorts->get (plugin, i, in == 1, &pi)) pi.channel_count = 2;
                pi.name[sizeof (pi.name) - 1] = 0;
                ports[in].push_back ({ (int) juce::jlimit (1u, 64u, (juce::uint32) pi.channel_count), text (pi.name) });
            }
        }
        if (notePorts != nullptr && notePorts->count (plugin, true) > 0)
        {
            clap_note_port_info_t ni {};
            if (notePorts->get (plugin, 0, true, &ni)) dialects = ni.supported_dialects;
        }
        return true;
    }

    struct Port { int channels; juce::String name; };
    std::vector<Port> ports[2];   // [0] outputs, [1] inputs
    juce::uint32 dialects = 0;    // of the first note input; 0: takes no notes
    const clap_plugin_t* plugin = nullptr;
    const clap_plugin_audio_ports_t* audioPorts = nullptr;
    const clap_plugin_note_ports_t* notePorts = nullptr;
    const clap_plugin_params_t* params = nullptr;
    const clap_plugin_state_t* state = nullptr;
    const clap_plugin_latency_t* latency = nullptr;
    const clap_plugin_gui_t* gui = nullptr;
    const clap_plugin_timer_support_t* timer = nullptr;

    // asked for by the plug-in, from any thread; done by the Instance's timer on the message thread
    std::atomic<bool> wantRestart { false }, wantCallback { false }, wantFlush { false }, latencyChanged { false };
    std::atomic<juce::uint32> wantRescan { 0 };
    std::atomic<juce::uint64> wantSize { 0 };   // width << 32 | height
    struct Timer { clap_id id; juce::uint32 period, next; };
    std::vector<Timer> timers;   // (message thread)

private:
    static Core& of (const clap_host_t* h) { return *(Core*) h->host_data; }
    template <typename T> void ext (const T*& p, const char* id) { p = (const T*) plugin->get_extension (plugin, id); }

    static const void* CLAP_ABI getExtension (const clap_host_t*, const char* id)
    {
        static const clap_host_thread_check_t threads { [] (const clap_host_t*) { return audioDepth == 0 && onMessageThread(); }, [] (const clap_host_t*) { return audioDepth > 0; } };
        static const clap_host_log_t log { [] (const clap_host_t* h, clap_log_severity s, const char* msg)
        {
            if (s < CLAP_LOG_ERROR || of (h).logged.fetch_add (1) >= 20) return;   // (only what went wrong, and never a flood)
            juce::Logger::writeToLog ("  clap: " + text (msg).substring (0, 300));
        } };
        static const clap_host_params_t prm { [] (const clap_host_t* h, clap_param_rescan_flags f) { of (h).wantRescan.fetch_or (f); },
                                              [] (const clap_host_t*, clap_id, clap_param_clear_flags) {}, [] (const clap_host_t* h) { of (h).wantFlush = true; } };
        static const clap_host_state_t st { [] (const clap_host_t*) {} };
        static const clap_host_latency_t lat { [] (const clap_host_t* h) { of (h).latencyChanged = true; } };
        static const clap_host_audio_ports_t ap { [] (const clap_host_t*, uint32_t) { return false; }, [] (const clap_host_t*, uint32_t) {} };   // (the ports stay as they were when it was loaded)
        static const clap_host_note_ports_t np { [] (const clap_host_t*) { return (uint32_t) (CLAP_NOTE_DIALECT_CLAP | CLAP_NOTE_DIALECT_MIDI | CLAP_NOTE_DIALECT_MIDI_MPE); },
                                                 [] (const clap_host_t*, uint32_t) {} };
        static const clap_host_gui_t gu { [] (const clap_host_t*) {},
                                          [] (const clap_host_t* h, uint32_t w, uint32_t hh) { of (h).wantSize = ((juce::uint64) w << 32) | hh; return true; },
                                          [] (const clap_host_t*) { return true; }, [] (const clap_host_t*) { return false; },
                                          [] (const clap_host_t*, bool) {} };
        static const clap_host_timer_support_t tm {
            [] (const clap_host_t* h, uint32_t ms, clap_id* id)
            {
                auto& c = of (h);
                *id = ++c.lastTimer; ms = juce::jlimit ((uint32_t) 10, (uint32_t) 60000, ms);
                c.timers.push_back ({ *id, ms, juce::Time::getMillisecondCounter() + ms });
                return true;
            },
            [] (const clap_host_t* h, clap_id id)
            {
                auto& t = of (h).timers;
                for (size_t i = 0; i < t.size(); ++i) if (t[i].id == id) { t.erase (t.begin() + (long) i); return true; }
                return false;
            } };
        const juce::StringRef s (id);
        if (s == juce::StringRef (CLAP_EXT_THREAD_CHECK)) return &threads;
        if (s == juce::StringRef (CLAP_EXT_LOG)) return &log;
        if (s == juce::StringRef (CLAP_EXT_PARAMS)) return &prm;
        if (s == juce::StringRef (CLAP_EXT_STATE)) return &st;
        if (s == juce::StringRef (CLAP_EXT_LATENCY)) return &lat;
        if (s == juce::StringRef (CLAP_EXT_AUDIO_PORTS)) return &ap;
        if (s == juce::StringRef (CLAP_EXT_NOTE_PORTS)) return &np;
        if (s == juce::StringRef (CLAP_EXT_GUI)) return &gu;
        if (s == juce::StringRef (CLAP_EXT_TIMER_SUPPORT)) return &tm;
        return nullptr;
    }

    std::shared_ptr<Library> lib;
    clap_host_t host {};
    std::atomic<int> logged { 0 };
    clap_id lastTimer = 0;
};

//==============================================================================
class Instance;

class Param : public juce::AudioProcessorParameter
{
public:
    Param (Instance& o, const clap_param_info_t& i) : owner (o), id (i.id) { take (i); value = def.load(); }

    void take (const clap_param_info_t& i)   // (message thread)
    {
        flags = i.flags; cookie = i.cookie;
        const bool fine = std::isfinite (i.min_value) && std::isfinite (i.max_value) && i.max_value > i.min_value;
        lo = fine ? i.min_value : 0.0; hi = fine ? i.max_value : 1.0;
        def = juce::jlimit (lo.load(), hi.load(), std::isfinite (i.default_value) ? i.default_value : lo.load());
        char n[CLAP_NAME_SIZE + 1] = {}, m[CLAP_PATH_SIZE + 1] = {};
        std::memcpy (n, i.name, CLAP_NAME_SIZE); std::memcpy (m, i.module, CLAP_PATH_SIZE);
        name = text (n).trim(); module = text (m).replaceCharacter ('/', ' ').trim();
    }

    double plain (float norm) const
    {
        const double v = lo + (hi - lo) * (double) juce::jlimit (0.0f, 1.0f, norm);
        return (flags & CLAP_PARAM_IS_STEPPED) ? std::round (v) : v;
    }
    float norm (double v) const { return (float) juce::jlimit (0.0, 1.0, (v - lo) / (hi - lo)); }

    float getValue() const override { return norm (value); }
    void setValue (float v) override;
    float getDefaultValue() const override { return norm (def); }
    juce::String getName (int maxLen) const override { const auto s = longName && module.isNotEmpty() ? module + " " + name : name; return maxLen > 0 ? s.substring (0, maxLen) : s; }
    juce::String getLabel() const override { return {}; }
    juce::String getText (float v, int maxLen) const override;
    float getValueForText (const juce::String& s) const override;
    bool isAutomatable() const override { return (flags & CLAP_PARAM_IS_AUTOMATABLE) != 0 && (flags & CLAP_PARAM_IS_READONLY) == 0; }
    bool isDiscrete() const override { return (flags & CLAP_PARAM_IS_STEPPED) != 0; }
    bool isBoolean() const override { return isDiscrete() && hi - lo == 1.0; }
    int getNumSteps() const override { return isDiscrete() ? (int) juce::jlimit (2.0, 2147483000.0, hi - lo + 1.0) : 0x7fffffff; }

    Instance& owner;
    const clap_id id;
    void* cookie = nullptr;
    juce::uint32 flags = 0;
    juce::String name, module;
    bool longName = false;                                        // (another parameter has the same name: the group goes in front)
    std::atomic<double> lo { 0.0 }, hi { 1.0 }, def { 0.0 }, value { 0.0 };
    std::atomic<bool> toPlugin { false }, fromPlugin { false };   // a new value that has to go to the plug-in / came from it
    std::atomic<int> grabs { 0 }, releases { 0 };                 // its knob in the plug-in's window was taken / let go
    bool held = false;
};

//==============================================================================
class Instance : public juce::AudioPluginInstance, private juce::Timer
{
public:
    Instance (std::unique_ptr<Core> c, const juce::PluginDescription& d) : juce::AudioPluginInstance (busesFor (*c)), core (std::move (c)), desc (d)
    {
        if (auto* ep = core->params)
        {
            const auto n = juce::jmin ((juce::uint32) ep->count (core->plugin), (juce::uint32) 8192);
            std::map<juce::String, int> names;
            for (juce::uint32 i = 0; i < n; ++i)
            {
                clap_param_info_t info {};
                if (! ep->get_info (core->plugin, i, &info)) continue;
                auto* p = new Param (*this, info);
                juce::AudioProcessor::addParameter (p);
                list.push_back (p); byId[p->id] = p; ++names[p->name];
            }
            for (auto* p : list) p->longName = names[p->name] > 1;
            readValues (false);
        }
        events.reserve (list.size() + 2048);
        startTimer (20);
    }

    ~Instance() override
    {
        stopTimer();
        const juce::ScopedLock sl (getCallbackLock());
        stop();
        core.reset();
    }

    // --- what it is
    void fillInPluginDescription (juce::PluginDescription& d) const override { d = desc; }
    const juce::String getName() const override { return desc.name; }
    double getTailLengthSeconds() const override { return 0.0; }
    bool acceptsMidi() const override { return core->dialects != 0; }
    bool producesMidi() const override { return false; }

    // Its ports have a fixed size; mono and stereo are translated here (processBlock), so the program can always work with stereo.
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        for (int in = 0; in < 2; ++in)
        {
            const auto& set = in == 1 ? l.inputBuses : l.outputBuses;
            for (int i = 0; i < set.size(); ++i)
            {
                const int n = set.getReference (i).size();
                if ((n == 0 && i == 0) || n > 2) return false;
            }
        }
        return true;
    }

    // --- running
    void prepareToPlay (double sr, int bs) override
    {
        const juce::ScopedLock sl (getCallbackLock());
        stop();
        sampleRate = sr; blockSize = juce::jmax (16, bs);
        for (int in = 0; in < 2; ++in)
        {
            const auto& ps = core->ports[in];
            auto& side = io[in];
            int total = 0; for (auto& p : ps) total += p.channels;
            side.buffer.setSize (juce::jmax (1, total), blockSize); side.buffer.clear();
            side.ptrs.assign ((size_t) juce::jmax (1, total), nullptr); side.clap.assign (ps.size(), {}); side.first.assign (ps.size(), -1); side.width.assign (ps.size(), 0);
            for (int c = 0; c < total; ++c) side.ptrs[(size_t) c] = side.buffer.getWritePointer (c);
            size_t at = 0;
            for (size_t i = 0; i < ps.size(); ++i)
            {
                side.clap[i].data32 = side.ptrs.data() + at; side.clap[i].channel_count = (juce::uint32) ps[i].channels;
                if (auto* b = getBus (in == 1, (int) i); b != nullptr && b->isEnabled() && b->getNumberOfChannels() > 0)
                { side.first[i] = getChannelIndexInProcessBlockBuffer (in == 1, (int) i, 0); side.width[i] = b->getNumberOfChannels(); }
                at += (size_t) ps[i].channels;
            }
        }
        active = core->plugin->activate (core->plugin, sr, 1, (juce::uint32) blockSize);
        if (! active) juce::Logger::writeToLog ("  clap: " + desc.name + " could not be switched on at " + juce::String (sr) + " Hz");
        core->wantRestart = false;
        readLatency();
        std::fill (std::begin (bendRange), std::end (bendRange), 2.0f);
        std::fill (std::begin (rpn), std::end (rpn), 0x3fff);
        steady = 0;
    }

    void releaseResources() override { const juce::ScopedLock sl (getCallbackLock()); stop(); }

    void reset() override
    {
        const juce::ScopedLock sl (getCallbackLock());
        if (active) { const AudioScope as; core->plugin->reset (core->plugin); }
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        const juce::ScopedNoDenormals nd;
        const int n = buffer.getNumSamples();
        if (! active || n > blockSize || n <= 0) { buffer.clear(); midi.clear(); return; }
        {
            const AudioScope as;
            if (! processing && ! (processing = core->plugin->start_processing (core->plugin))) { buffer.clear(); midi.clear(); return; }
            lastRun = juce::Time::getMillisecondCounter();

            events.clear();
            addChangedParams();
            for (const auto m : midi) if (events.size() < events.capacity()) addMidi (m.data, m.numBytes, (juce::uint32) juce::jlimit (0, n - 1, m.samplePosition));

            auto& in = io[1]; auto& out = io[0];
            for (size_t i = 0; i < in.clap.size(); ++i)
            {
                const int have = in.width[i], want = (int) in.clap[i].channel_count;
                float** d = in.clap[i].data32;
                for (int c = 0; c < want; ++c)
                    if (have > c) juce::FloatVectorOperations::copy (d[c], buffer.getReadPointer (in.first[i] + c), n);
                    else if (have == 1 && c == 1) juce::FloatVectorOperations::copy (d[c], d[0], n);
                    else juce::FloatVectorOperations::clear (d[c], n);
                if (want == 1 && have >= 2) { juce::FloatVectorOperations::add (d[0], buffer.getReadPointer (in.first[i] + 1), n); juce::FloatVectorOperations::multiply (d[0], 0.5f, n); }
                in.clap[i].constant_mask = 0;
            }
            for (auto& o : out.clap)
            {
                for (juce::uint32 c = 0; c < o.channel_count; ++c) juce::FloatVectorOperations::clear (o.data32[c], n);
                o.constant_mask = 0;
            }

            const clap_event_transport_t tr = transport();
            const clap_input_events_t inEv { this, &Instance::evCount, &Instance::evGet };
            const clap_output_events_t outEv { this, &Instance::evPush };
            clap_process_t p {};
            p.steady_time = steady; p.frames_count = (juce::uint32) n; p.transport = &tr;
            p.audio_inputs = in.clap.data(); p.audio_inputs_count = (juce::uint32) in.clap.size();
            p.audio_outputs = out.clap.data(); p.audio_outputs_count = (juce::uint32) out.clap.size();
            p.in_events = &inEv; p.out_events = &outEv;
            const auto status = core->plugin->process (core->plugin, &p);
            steady += n;
            events.clear();
            midi.clear();

            buffer.clear();
            if (status != CLAP_PROCESS_ERROR)
                for (size_t i = 0; i < out.clap.size(); ++i)
                {
                    const int want = out.width[i], have = (int) out.clap[i].channel_count;
                    float** s = out.clap[i].data32;
                    for (int c = 0; c < want; ++c) if (c < have || have == 1) buffer.copyFrom (out.first[i] + c, 0, s[juce::jmin (c, have - 1)], n);
                    if (want == 1 && have >= 2) { buffer.addFrom (out.first[i], 0, s[1], n); buffer.applyGain (out.first[i], 0, n, 0.5f); }
                }
        }
        if (core->wantCallback.load() && onMessageThread()) { if (core->wantCallback.exchange (false)) core->plugin->on_main_thread (core->plugin); }   // (an export on the message thread: its timers do not run)
    }

    // --- its window
    bool hasEditor() const override
    {
       #if JUCE_WINDOWS
        return core->gui != nullptr && core->gui->is_api_supported (core->plugin, CLAP_WINDOW_API_WIN32, false);
       #else
        return false;   // (Linux and macOS: the list of parameters)
       #endif
    }
    juce::AudioProcessorEditor* createEditor() override;

    // --- programs: CLAP has none
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    // --- the sound that is set
    void getStateInformation (juce::MemoryBlock& dest) override
    {
        dest.reset();
        if (core->state == nullptr) return;
        flush();   // (what was turned while it stood still belongs to it)
        juce::MemoryOutputStream out (dest, false);
        const clap_ostream_t s { &out, [] (const clap_ostream* st, const void* data, uint64_t size) -> int64_t
        {
            return ((juce::MemoryOutputStream*) st->ctx)->write (data, (size_t) size) ? (int64_t) size : -1;
        } };
        if (! core->state->save (core->plugin, &s)) juce::Logger::writeToLog ("  clap: " + desc.name + " could not save its sound");
    }

    void setStateInformation (const void* data, int size) override
    {
        if (core->state == nullptr || data == nullptr || size < 1) return;
        for (auto* p : list) p->toPlugin = false;
        juce::MemoryInputStream in (data, (size_t) size, false);
        const clap_istream_t s { &in, [] (const clap_istream* st, void* d, uint64_t n) -> int64_t
        {
            return (int64_t) ((juce::MemoryInputStream*) st->ctx)->read (d, (int) juce::jmin (n, (uint64_t) 0x40000000));
        } };
        if (! core->state->load (core->plugin, &s)) juce::Logger::writeToLog ("  clap: " + desc.name + " did not accept the saved sound");
        readValues (true);
    }

    Core& getCore() { return *core; }
    std::function<void (int, int)> onResizeRequest;   // (the window, when it is open)

    void houseKeeping()   // what the plug-in asked for (message thread; also called by the tests)
    {
        auto* p = core->plugin;
        if (core->wantCallback.exchange (false)) p->on_main_thread (p);
        if (core->timer != nullptr && ! core->timers.empty())
        {
            const auto now = juce::Time::getMillisecondCounter();
            std::vector<clap_id> due;
            for (auto& t : core->timers) if ((juce::int32) (now - t.next) >= 0) { t.next = now + t.period; due.push_back (t.id); }
            for (auto id : due)
                if (std::any_of (core->timers.begin(), core->timers.end(), [id] (const Core::Timer& t) { return t.id == id; })) core->timer->on_timer (p, id);
        }
        if (const auto f = core->wantRescan.exchange (0); f != 0 && core->params != nullptr)
        {
            if (f & (CLAP_PARAM_RESCAN_INFO | CLAP_PARAM_RESCAN_ALL)) readInfo();
            readValues (true);
        }
        if (core->wantRestart.exchange (false) && active) prepareToPlay (sampleRate, blockSize);
        if (core->latencyChanged.exchange (false)) readLatency();
        if ((core->wantFlush.load() || anyToPlugin.load()) && juce::Time::getMillisecondCounter() - lastRun.load() > 150) flush();
        if (anyFromPlugin.exchange (false))
            for (auto* prm : list)
            {
                const int up = prm->grabs.exchange (0), down = prm->releases.exchange (0);
                if (up > 0 && ! prm->held) { prm->held = true; prm->beginChangeGesture(); }
                if (prm->fromPlugin.exchange (false)) prm->sendValueChangedMessageToListeners (prm->getValue());
                if (down > 0 && prm->held) { prm->held = false; prm->endChangeGesture(); }
            }
        if (const auto wh = core->wantSize.exchange (0); wh != 0 && onResizeRequest) onResizeRequest ((int) (wh >> 32), (int) (wh & 0xffffffffu));
    }

private:
    friend class Param;
    union Event { clap_event_header_t header; clap_event_note_t note; clap_event_note_expression_t expr; clap_event_param_value_t param; clap_event_midi_t midi; clap_event_midi_sysex_t sysex; };
    struct Side { juce::AudioBuffer<float> buffer; std::vector<float*> ptrs; std::vector<clap_audio_buffer_t> clap; std::vector<int> first, width; };

    static BusesProperties busesFor (const Core& c)
    {
        BusesProperties b;
        for (int in = 0; in < 2; ++in)
            for (size_t i = 0; i < c.ports[in].size(); ++i)
            {
                const auto& p = c.ports[in][i];
                const auto name = p.name.isNotEmpty() ? p.name : juce::String (in == 1 ? "Input " : "Output ") + juce::String ((int) i + 1);
                b.addBus (in == 1, name, p.channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo(), i == 0);   // (of a wider port the first two channels)
            }
        return b;
    }

    void timerCallback() override { houseKeeping(); }

    void stop()   // (the callback lock is held: nothing is being rendered)
    {
        if (! active) return;
        if (processing) { const AudioScope as; core->plugin->stop_processing (core->plugin); }
        core->plugin->deactivate (core->plugin);
        active = processing = false;
    }

    void readLatency()
    {
        if (core->latency != nullptr && active) setLatencySamples ((int) juce::jmin ((juce::uint32) core->latency->get (core->plugin), (juce::uint32) 10000000));
    }

    void readInfo()
    {
        const juce::ScopedLock sl (getCallbackLock());
        const auto n = juce::jmin ((juce::uint32) core->params->count (core->plugin), (juce::uint32) 8192);
        for (juce::uint32 i = 0; i < n; ++i)
        {
            clap_param_info_t info {};
            if (core->params->get_info (core->plugin, i, &info)) if (auto it = byId.find (info.id); it != byId.end()) it->second->take (info);
        }
    }

    void readValues (bool tell)
    {
        if (core->params == nullptr) return;
        for (auto* p : list)
        {
            double v = 0;
            if (p->toPlugin.load() || ! core->params->get_value (core->plugin, p->id, &v) || ! std::isfinite (v)) continue;
            if (p->value.exchange (v) != v && tell) { p->fromPlugin = true; anyFromPlugin = true; }
        }
    }

    // Sends what was turned here to a plug-in that is not being rendered
    void flush()
    {
        if (core->params == nullptr || ! onMessageThread()) return;
        if (! core->wantFlush.load() && ! anyToPlugin.load()) return;
        const juce::ScopedTryLock sl (getCallbackLock());
        if (! sl.isLocked()) return;
        core->wantFlush = false;
        events.clear();
        addChangedParams();
        const clap_input_events_t inEv { this, &Instance::evCount, &Instance::evGet };
        const clap_output_events_t outEv { this, &Instance::evPush };
        if (active) { const AudioScope as; core->params->flush (core->plugin, &inEv, &outEv); }
        else core->params->flush (core->plugin, &inEv, &outEv);
        events.clear();
    }

    // --- events
    static clap_event_header_t head (size_t size, juce::uint32 time, int type) { return { (uint32_t) size, time, CLAP_CORE_EVENT_SPACE_ID, (uint16_t) type, 0 }; }

    void addChangedParams()
    {
        if (! anyToPlugin.exchange (false)) return;
        for (auto* p : list)
        {
            if (! p->toPlugin.exchange (false)) continue;
            if (events.size() >= events.capacity()) { p->toPlugin = true; anyToPlugin = true; return; }
            Event e {};
            e.param.header = head (sizeof (e.param), 0, CLAP_EVENT_PARAM_VALUE);
            e.param.param_id = p->id; e.param.cookie = p->cookie; e.param.note_id = -1; e.param.port_index = e.param.channel = e.param.key = -1; e.param.value = p->value;
            events.push_back (e);
        }
    }

    void addMidi (const juce::uint8* d, int size, juce::uint32 time)
    {
        if (size < 1) return;
        Event e {};
        if (core->dialects & (CLAP_NOTE_DIALECT_MIDI | CLAP_NOTE_DIALECT_MIDI_MPE))
        {
            if (d[0] == 0xf0)
            {
                e.sysex.header = head (sizeof (e.sysex), time, CLAP_EVENT_MIDI_SYSEX); e.sysex.buffer = d; e.sysex.size = (uint32_t) size;
                events.push_back (e);
            }
            else if (size <= 3)
            {
                e.midi.header = head (sizeof (e.midi), time, CLAP_EVENT_MIDI);
                for (int i = 0; i < size; ++i) e.midi.data[i] = d[i];
                events.push_back (e);
            }
            return;
        }
        if ((core->dialects & CLAP_NOTE_DIALECT_CLAP) == 0 || size > 3) return;
        // a plug-in that only knows CLAP's own notes: notes, bend, pressure and slide are translated
        const int ch = d[0] & 15, kind = d[0] & 0xf0, a = size > 1 ? d[1] & 127 : 0, b = size > 2 ? d[2] & 127 : 0;
        auto note = [&] (int type, int key, double vel)
        {
            e.note.header = head (sizeof (e.note), time, type); e.note.note_id = -1; e.note.port_index = 0; e.note.channel = (int16_t) ch; e.note.key = (int16_t) key; e.note.velocity = vel;
            events.push_back (e);
        };
        auto expression = [&] (int id, int key, double v)
        {
            e.expr.header = head (sizeof (e.expr), time, CLAP_EVENT_NOTE_EXPRESSION); e.expr.expression_id = id; e.expr.note_id = -1; e.expr.port_index = 0; e.expr.channel = (int16_t) ch; e.expr.key = (int16_t) key; e.expr.value = v;
            events.push_back (e);
        };
        if (kind == 0x90 && b > 0) note (CLAP_EVENT_NOTE_ON, a, b / 127.0);
        else if (kind == 0x80 || kind == 0x90) note (CLAP_EVENT_NOTE_OFF, a, kind == 0x80 ? b / 127.0 : 0.0);
        else if (kind == 0xe0) expression (CLAP_NOTE_EXPRESSION_TUNING, -1, (double) ((a | (b << 7)) - 8192) / 8192.0 * bendRange[ch]);
        else if (kind == 0xd0) expression (CLAP_NOTE_EXPRESSION_PRESSURE, -1, a / 127.0);
        else if (kind == 0xa0) expression (CLAP_NOTE_EXPRESSION_PRESSURE, a, b / 127.0);
        else if (kind == 0xb0)
        {
            if (a == 101) rpn[ch] = (b << 7) | (rpn[ch] & 127);
            else if (a == 100) rpn[ch] = (rpn[ch] & ~127) | b;
            else if (a == 6 && rpn[ch] == 0) bendRange[ch] = (float) b;   // (RPN 0: how far the bend goes)
            else if (a == 74) expression (CLAP_NOTE_EXPRESSION_BRIGHTNESS, -1, b / 127.0);
            else if (a == 120) note (CLAP_EVENT_NOTE_CHOKE, -1, 0.0);
            else if (a == 123) note (CLAP_EVENT_NOTE_OFF, -1, 0.0);
        }
    }

    clap_event_transport_t transport() const
    {
        hostTimeQueries.fetch_add (1);
        clap_event_transport_t t {};
        t.header = head (sizeof (t), 0, CLAP_EVENT_TRANSPORT);
        const double ppq = hostTransport.ppq.load(), bar = juce::jmax (0.25, hostTransport.sigNum.load() * 4.0 / (double) juce::jmax (1, hostTransport.sigDen.load()));
        t.flags = (uint32_t) (CLAP_TRANSPORT_HAS_TEMPO | CLAP_TRANSPORT_HAS_BEATS_TIMELINE | CLAP_TRANSPORT_HAS_SECONDS_TIMELINE | CLAP_TRANSPORT_HAS_TIME_SIGNATURE
                              | (hostTransport.playing.load() ? CLAP_TRANSPORT_IS_PLAYING : 0));
        t.tempo = hostTransport.bpm.load();
        t.song_pos_beats = (clap_beattime) std::llround (ppq * (double) CLAP_BEATTIME_FACTOR);
        t.song_pos_seconds = (clap_sectime) std::llround ((double) hostTransport.samples.load() / sampleRate * (double) CLAP_SECTIME_FACTOR);
        t.bar_number = (int32_t) std::floor (ppq / bar);
        t.bar_start = (clap_beattime) std::llround (t.bar_number * bar * (double) CLAP_BEATTIME_FACTOR);
        t.tsig_num = (uint16_t) hostTransport.sigNum.load(); t.tsig_denom = (uint16_t) hostTransport.sigDen.load();
        return t;
    }

    static uint32_t CLAP_ABI evCount (const clap_input_events_t* l) { return (uint32_t) ((Instance*) l->ctx)->events.size(); }
    static const clap_event_header_t* CLAP_ABI evGet (const clap_input_events_t* l, uint32_t i) { auto& e = ((Instance*) l->ctx)->events; return i < e.size() ? &e[i].header : nullptr; }
    static bool CLAP_ABI evPush (const clap_output_events_t* l, const clap_event_header_t* h)
    {
        auto& self = *(Instance*) l->ctx;
        if (h == nullptr || h->space_id != CLAP_CORE_EVENT_SPACE_ID) return true;
        const bool val = h->type == CLAP_EVENT_PARAM_VALUE, up = h->type == CLAP_EVENT_PARAM_GESTURE_BEGIN, down = h->type == CLAP_EVENT_PARAM_GESTURE_END;
        if (! val && ! up && ! down) return true;   // (notes it makes are not used)
        const auto it = self.byId.find (val ? ((const clap_event_param_value_t*) h)->param_id : ((const clap_event_param_gesture_t*) h)->param_id);
        if (it == self.byId.end()) return true;
        auto& p = *it->second;
        if (val) { const double v = ((const clap_event_param_value_t*) h)->value; if (std::isfinite (v)) { p.value = v; p.fromPlugin = true; } }
        else if (up) ++p.grabs; else ++p.releases;
        self.anyFromPlugin = true;
        return true;
    }

    std::unique_ptr<Core> core;
    juce::PluginDescription desc;
    std::vector<Param*> list;                      // (owned by the AudioProcessor)
    std::unordered_map<clap_id, Param*> byId;
    std::vector<Event> events;                     // (its room is made beforehand: nothing is allocated while rendering)
    Side io[2];                                    // [0] outputs, [1] inputs
    std::atomic<bool> anyToPlugin { false }, anyFromPlugin { false };
    std::atomic<juce::uint32> lastRun { 0 };
    bool active = false, processing = false;
    double sampleRate = 44100.0;
    int blockSize = 512;
    juce::int64 steady = 0;
    float bendRange[16] {};
    int rpn[16] {};
};

inline void Param::setValue (float v)
{
    if (flags & CLAP_PARAM_IS_READONLY) return;
    value = plain (v); toPlugin = true; owner.anyToPlugin = true;
}
inline juce::String Param::getText (float v, int maxLen) const
{
    const double x = plain (v);
    char buf[256] = {};
    const auto* ep = owner.core->params;
    const bool ok = onMessageThread() && ep != nullptr && ep->value_to_text (owner.core->plugin, id, x, buf, sizeof (buf));
    buf[255] = 0;
    const auto s = ok ? text (buf).trim() : juce::String (x, (flags & CLAP_PARAM_IS_STEPPED) ? 0 : 3);
    return maxLen > 0 ? s.substring (0, maxLen) : s;
}
inline float Param::getValueForText (const juce::String& s) const
{
    double x = 0;
    const auto* ep = owner.core->params;
    if (onMessageThread() && ep != nullptr && ep->text_to_value (owner.core->plugin, id, s.toRawUTF8(), &x) && std::isfinite (x)) return norm (x);
    return norm (s.getDoubleValue());
}

//==============================================================================
// The plug-in's own window content: a native child window the plug-in puts its interface in. It measures in real screen pixels (Win32), see vst2::Editor.
#if JUCE_WINDOWS
class Editor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Editor (Instance& i) : juce::AudioProcessorEditor (i), inst (i), plug (i.getCore().plugin), gui (i.getCore().gui)
    {
        if (const auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) scale = juce::jmax (0.5, (double) d->scale);   // (a first guess: measured once the window is up)
        made = gui->create (plug, CLAP_WINDOW_API_WIN32, false);
        if (made)
        {
            gui->set_scale (plug, scale);
            sizable = gui->can_resize (plug);
            readSize();
            container = CreateWindowExW (0, L"STATIC", L"", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, physW, physH, GetDesktopWindow(), nullptr, nullptr, nullptr);
            clap_window_t w {}; w.api = CLAP_WINDOW_API_WIN32; w.win32 = container;
            made = gui->set_parent (plug, &w);
            if (made) { readSize(); gui->show (plug); }
            else gui->destroy (plug);
        }
        addAndMakeVisible (holder);
        holder.setHWND (container);
        setResizable (made && sizable, false);
        applySize();
        inst.onResizeRequest = [ref = juce::Component::SafePointer<Editor> (this)] (int nw, int nh) { if (ref != nullptr && nw >= 16 && nh >= 16) { ref->physW = nw; ref->physH = nh; ref->applySize(); } };
        startTimerHz (15);
    }

    ~Editor() override
    {
        stopTimer();
        inst.onResizeRequest = nullptr;
        if (made) { gui->hide (plug); gui->destroy (plug); }
        holder.setHWND (nullptr);
        if (container != nullptr) DestroyWindow (container);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black);
        if (! made) { g.setColour (juce::Colours::white); g.drawText ("This plug-in could not open its window.", getLocalBounds(), juce::Justification::centred); }
    }

    void resized() override
    {
        holder.setBounds (getLocalBounds());
        if (applying || ! made || ! sizable) return;
        // the border of the window was dragged: the plug-in takes the size it can have, and the window closes around that when the mouse is let go
        auto w = (uint32_t) juce::jmax (16, juce::roundToInt (getWidth() * scale)), h = (uint32_t) juce::jmax (16, juce::roundToInt (getHeight() * scale));
        gui->adjust_size (plug, &w, &h);
        if (gui->set_size (plug, w, h)) { physW = (int) w; physH = (int) h; }
        snapAt = juce::Time::getMillisecondCounter() + 250; snap = true;
    }

    int pixelWidth() const { return physW; }
    int pixelHeight() const { return physH; }
    bool isOpen() const { return made; }
    HWND nativeWindow() const { return container; }

private:
    void readSize()
    {
        uint32_t w = 0, h = 0;
        if (gui->get_size (plug, &w, &h) && w >= 16 && h >= 16 && w < 20000 && h < 20000) { physW = (int) w; physH = (int) h; }
    }

    void applySize()
    {
        const juce::ScopedValueSetter<bool> sv (applying, true);
        setSize (juce::jmax (1, (int) std::ceil (physW / scale - 0.01)), juce::jmax (1, (int) std::ceil (physH / scale - 0.01)));
    }

    void timerCallback() override
    {
        RECT rc;
        if (container != nullptr && isShowing() && holder.getWidth() > 0 && GetWindowRect (container, &rc) && rc.right > rc.left)
        {
            const double measured = (double) (rc.right - rc.left) / holder.getWidth();   // (the window went to a display with another scale)
            if (measured > 0.5 && measured < 6.0 && std::abs (measured - scale) > 0.02) { scale = measured; if (made) { gui->set_scale (plug, scale); readSize(); } applySize(); }
        }
        if (snap && (juce::int32) (juce::Time::getMillisecondCounter() - snapAt) >= 0 && ! juce::ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown())
        {
            snap = false;
            auto* top = dynamic_cast<juce::ResizableWindow*> (getTopLevelComponent());
            const auto* disp = top != nullptr ? juce::Desktop::getInstance().getDisplays().getDisplayForRect (top->getScreenBounds()) : nullptr;
            if (disp == nullptr || (! top->isFullScreen() && top->getWidth() < disp->userArea.getWidth())) applySize();   // (a full-screen window stays full screen)
        }
    }

    Instance& inst;
    const clap_plugin_t* plug;
    const clap_plugin_gui_t* gui;
    HWND container = nullptr;
    juce::HWNDComponent holder;
    bool made = false, sizable = false, applying = false, snap = false;
    juce::uint32 snapAt = 0;
    int physW = 600, physH = 400;
    double scale = 1.0;
};
inline juce::AudioProcessorEditor* Instance::createEditor() { return hasEditor() ? new Editor (*this) : nullptr; }
#else
inline juce::AudioProcessorEditor* Instance::createEditor() { return nullptr; }
#endif

//==============================================================================
class Format : public juce::AudioPluginFormat
{
public:
    juce::String getName() const override { return "CLAP"; }

    static int uidOf (const char* id) { return text (id).hashCode(); }

    // Everything in a file that makes or changes sound (a plug-in that only makes notes has no place in this program)
    static void describe (const Library& lib, const juce::File& file, juce::OwnedArray<juce::PluginDescription>& results)
    {
        for (juce::uint32 i = 0; i < juce::jmin (lib.count(), (juce::uint32) 4096); ++i)
        {
            const auto* c = lib.descriptor (i);
            if (c == nullptr || c->id == nullptr || c->name == nullptr) continue;
            juce::StringArray f;
            if (c->features != nullptr) for (int k = 0; k < 64 && c->features[k] != nullptr; ++k) f.add (text (c->features[k]).toLowerCase());
            const bool instrument = f.contains ("instrument");
            if (! instrument && ! f.contains ("audio-effect") && (f.contains ("note-effect") || f.contains ("note-detector"))) continue;
            auto d = std::make_unique<juce::PluginDescription>();
            d->name = d->descriptiveName = text (c->name).trim();
            d->pluginFormatName = "CLAP";
            d->category = categoryOf (f, instrument);
            d->manufacturerName = text (c->vendor).trim();
            d->version = text (c->version).trim();
            d->fileOrIdentifier = file.getFullPathName();
            d->lastFileModTime = file.getLastModificationTime();
            d->lastInfoUpdateTime = juce::Time::getCurrentTime();
            d->uniqueId = d->deprecatedUid = uidOf (c->id);
            d->isInstrument = instrument;
            d->numInputChannels = instrument ? 0 : 2; d->numOutputChannels = 2;
            results.add (d.release());
        }
    }

    // CLAP's features in the words the picker looks for (autoPluginCategory); "stereo" and "mono" only say how wide a plug-in is, so they are left out
    static juce::String categoryOf (const juce::StringArray& f, bool instrument)
    {
        static const std::pair<const char*, const char*> words[] = {
            { "drum-machine", "Drum" }, { "drum", "Drum" }, { "sampler", "Sampler" }, { "synthesizer", "Synth" }, { "reverb", "Reverb" }, { "delay", "Delay" }, { "equalizer", "EQ" }, { "filter", "Filter" },
            { "compressor", "Dynamics" }, { "limiter", "Dynamics" }, { "expander", "Dynamics" }, { "gate", "Dynamics" }, { "transient-shaper", "Dynamics" }, { "de-esser", "Dynamics" },
            { "distortion", "Distortion" }, { "chorus", "Modulation" }, { "flanger", "Modulation" }, { "phaser", "Modulation" }, { "tremolo", "Modulation" },
            { "pitch-shifter", "Pitch" }, { "pitch-correction", "Pitch" }, { "phase-vocoder", "Pitch" }, { "frequency-shifter", "Pitch" }, { "analyzer", "Analyzer" }, { "mastering", "Mastering" } };
        for (auto& w : words) if (f.contains (w.first) && (! instrument || juce::String (w.second) == "Drum" || juce::String (w.second) == "Sampler" || juce::String (w.second) == "Synth")) return w.second;
        return instrument ? "Synth" : "Effect";
    }

    static std::unique_ptr<Instance> make (std::shared_ptr<Library> lib, const juce::PluginDescription& d, juce::String& error)
    {
        const char* id = nullptr;
        for (juce::uint32 i = 0; i < lib->count() && id == nullptr; ++i)
            if (const auto* c = lib->descriptor (i); c != nullptr && c->id != nullptr && uidOf (c->id) == d.uniqueId) id = c->id;
        if (id == nullptr) { error = "The file no longer has this plug-in"; return nullptr; }
        auto core = std::make_unique<Core> (lib);
        if (! core->create (id, error)) return nullptr;
        return std::make_unique<Instance> (std::move (core), d);
    }

    void findAllTypesForFile (juce::OwnedArray<juce::PluginDescription>& results, const juce::String& fileOrId) override
    {
        juce::String error;
        const juce::File file (fileOrId);
        if (fileMightContainThisPluginType (fileOrId)) if (auto lib = Library::open (file, error)) describe (*lib, file, results);
    }

    bool fileMightContainThisPluginType (const juce::String& f) override
    {
        const juce::File file (f);
        if (! file.hasFileExtension ("clap")) return false;
       #if JUCE_WINDOWS
        return file.existsAsFile() && vst2::dllBits (file, { "clap_entry" }) == 64;
       #else
        return file.exists();
       #endif
    }
    juce::String getNameOfPluginFromIdentifier (const juce::String& f) override { return juce::File (f).getFileNameWithoutExtension(); }
    bool pluginNeedsRescanning (const juce::PluginDescription& d) override { return juce::File (d.fileOrIdentifier).getLastModificationTime() != d.lastFileModTime; }
    bool doesPluginStillExist (const juce::PluginDescription& d) override { return juce::File (d.fileOrIdentifier).exists(); }
    bool canScanForPlugins() const override { return true; }
    bool isTrivialToScan() const override { return false; }

    juce::StringArray searchPathsForPlugins (const juce::FileSearchPath& dirs, bool recursive, bool) override
    {
        juce::StringArray out;
        for (int i = 0; i < dirs.getNumPaths(); ++i)
            for (auto& f : dirs[i].findChildFiles (juce::File::findFilesAndDirectories, recursive, "*.clap"))
            {
               #if JUCE_MAC
                if (! f.isDirectory()) continue;
               #else
                if (f.isDirectory()) continue;   // (a folder that is called .clap, like Cardinal's: its files are found by themselves)
               #endif
                if (fileMightContainThisPluginType (f.getFullPathName())) out.addIfNotAlreadyThere (f.getFullPathName());
            }
        return out;
    }

    juce::FileSearchPath getDefaultLocationsToSearch() override { return juce::FileSearchPath (Config::usualClapFolders()); }
    bool requiresUnblockedMessageThreadDuringCreation (const juce::PluginDescription&) const override { return false; }

private:
    void createPluginInstance (const juce::PluginDescription& d, double sr, int bs, PluginCreationCallback callback) override
    {
        juce::String error;
        auto lib = Library::open (juce::File (d.fileOrIdentifier), error);
        auto inst = lib != nullptr ? make (lib, d, error) : nullptr;
        if (inst != nullptr) inst->setRateAndBufferSizeDetails (sr, bs);
        callback (std::move (inst), error);
    }
};
} // namespace tk::clapfmt
