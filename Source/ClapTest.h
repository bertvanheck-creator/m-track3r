#pragma once
#include "HqTest.h"
#include "ClapFormat.h"
#include "PluginHost.h"

// Self-test of the CLAP host (0.3.265) with plug-ins that are made in here, so it needs nothing installed: a synth with two outputs, an effect with a mono side
// chain, and a note effect that has to be left out. They check the host too: every call on the right thread, events in order, a buffer for every port.
// Part of --test-features; alone, and with real plug-in files, through --test-clap OUT [file.clap...].
namespace tk
{
namespace clapfake
{
inline int wrong = 0, alive = 0, started = 0;
inline juce::String firstWrong;
inline void expect (bool ok, const char* what) { if (! ok && wrong++ == 0) firstWrong = what; }

inline const char* const fSynth[] = { "instrument", "synthesizer", "stereo", nullptr };
inline const char* const fFx[] = { "audio-effect", "compressor", "stereo", nullptr };
inline const char* const fNote[] = { "note-effect", nullptr };
inline const clap_plugin_descriptor_t descs[] = {
    { CLAP_VERSION_INIT, "test.synth.clap", "Test Synth", "Nobody", "", "", "", "1.0", "", fSynth },
    { CLAP_VERSION_INIT, "test.synth.midi", "Test Synth M", "Nobody", "", "", "", "1.0", "", fSynth },
    { CLAP_VERSION_INIT, "test.effect", "Test Effect", "Nobody", "", "", "", "1.0", "", fFx },
    { CLAP_VERSION_INIT, "test.notes", "Test Notes", "Nobody", "", "", "", "1.0", "", fNote } };

struct Plug
{
    clap_plugin_t p {};
    const clap_host_t* host = nullptr;
    const clap_host_thread_check_t* th = nullptr;
    const clap_host_params_t* hp = nullptr;
    const clap_host_timer_support_t* ht = nullptr;
    int kind = 0, key = -1, on = 0, midi = 0, mainCalls = 0, ticks = 0, n = 0;
    double level = 1.0, aux = 0.5, mode = 0.0, bend = 0.0, bright = 0.0, beat = -1.0, tempo = 0.0;
    bool active = false, running = false, sayGesture = false;
    clap_id timer = 0;

    bool main() const { return th->is_main_thread (host); }
    bool audio() const { return th->is_audio_thread (host); }
    static Plug& of (const clap_plugin_t* c) { return *(Plug*) c->plugin_data; }

    void take (const clap_event_header_t* h)
    {
        if (h->space_id != CLAP_CORE_EVENT_SPACE_ID) return;
        if (h->type == CLAP_EVENT_PARAM_VALUE)
        {
            const auto& e = *(const clap_event_param_value_t*) h;
            expect (e.cookie == (void*) (size_t) (e.param_id + 1), "the cookie of a parameter");
            if (e.param_id == 100) level = e.value; else if (e.param_id == 7) mode = e.value; else if (e.param_id == 9) aux = e.value; else expect (false, "an unknown parameter");
        }
        else if (h->type == CLAP_EVENT_NOTE_ON || h->type == CLAP_EVENT_NOTE_OFF)
        {
            const auto& e = *(const clap_event_note_t*) h;
            expect (kind == 0, "a CLAP note for a MIDI plug-in");
            if (h->type == CLAP_EVENT_NOTE_ON) { key = e.key; ++on; } else if (e.key == -1 || e.key == key) key = -1;
        }
        else if (h->type == CLAP_EVENT_NOTE_EXPRESSION)
        {
            const auto& e = *(const clap_event_note_expression_t*) h;
            if (e.expression_id == CLAP_NOTE_EXPRESSION_TUNING) bend = e.value; else if (e.expression_id == CLAP_NOTE_EXPRESSION_BRIGHTNESS) bright = e.value;
        }
        else if (h->type == CLAP_EVENT_MIDI)
        {
            const auto& e = *(const clap_event_midi_t*) h;
            expect (kind == 1, "MIDI for a plug-in that does not take it");
            ++midi;
            if ((e.data[0] & 0xf0) == 0x90 && e.data[2] > 0) { key = e.data[1]; ++on; } else if ((e.data[0] & 0xf0) == 0x80 || (e.data[0] & 0xf0) == 0x90) key = -1;
        }
    }

    static clap_process_status CLAP_ABI process (const clap_plugin_t* c, const clap_process_t* pr)
    {
        auto& s = of (c);
        expect (s.audio() && ! s.main() && s.running, "process on the audio thread, after start_processing");
        expect (pr->audio_inputs_count == (s.kind == 2 ? 2u : 0u) && pr->audio_outputs_count == (s.kind == 2 ? 1u : 2u), "a buffer for every port");
        if (pr->transport != nullptr) { s.beat = (double) pr->transport->song_pos_beats / (double) CLAP_BEATTIME_FACTOR; s.tempo = pr->transport->tempo; }
        const auto ev = pr->in_events->size (pr->in_events);
        juce::uint32 next = 0, last = 0;
        for (juce::uint32 i = 0; i < pr->frames_count; ++i)
        {
            for (; next < ev; ++next)
            {
                const auto* h = pr->in_events->get (pr->in_events, next);
                expect (h->time >= last && h->time < pr->frames_count, "events in order and inside the block");
                if (h->time > i) break;
                last = h->time; s.take (h);
            }
            if (s.kind == 2)
            {
                const float side = pr->audio_inputs[1].data32[0][i];
                for (int k = 0; k < 2; ++k) pr->audio_outputs[0].data32[k][i] = pr->audio_inputs[0].data32[k][i] * 0.5f * (float) s.level + side;
            }
            else
            {
                const float v = s.key >= 0 ? ((s.n++ / 50) % 2 ? 0.1f : -0.1f) : 0.0f;
                pr->audio_outputs[0].data32[0][i] = pr->audio_outputs[0].data32[1][i] = v * (float) s.level;
                pr->audio_outputs[1].data32[0][i] = v * 2.0f * (float) s.aux;   // (a mono output)
            }
        }
        if (s.sayGesture)   // its own knob is turned
        {
            s.sayGesture = false;
            clap_event_param_gesture_t g {}; g.header = { sizeof (g), 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_GESTURE_BEGIN, 0 }; g.param_id = 100;
            pr->out_events->try_push (pr->out_events, &g.header);
            clap_event_param_value_t v {}; v.header = { sizeof (v), 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0 }; v.param_id = 100; v.value = s.level = 1.5;
            pr->out_events->try_push (pr->out_events, &v.header);
            g.header.type = CLAP_EVENT_PARAM_GESTURE_END; pr->out_events->try_push (pr->out_events, &g.header);
        }
        return CLAP_PROCESS_CONTINUE;
    }

    static const void* CLAP_ABI ext (const clap_plugin_t* c, const char* id)
    {
        static const clap_plugin_audio_ports_t ap { [] (const clap_plugin_t* q, bool in) -> uint32_t { expect (of (q).main(), "ports on the main thread"); return of (q).kind == 2 ? (in ? 2u : 1u) : (in ? 0u : 2u); },
            [] (const clap_plugin_t*, uint32_t i, bool, clap_audio_port_info_t* o) { *o = {}; o->id = i; std::strcpy (o->name, i == 0 ? "Main" : "Second"); o->channel_count = i == 0 ? 2 : 1; o->flags = i == 0 ? (uint32_t) CLAP_AUDIO_PORT_IS_MAIN : 0u; o->port_type = i == 0 ? CLAP_PORT_STEREO : CLAP_PORT_MONO; o->in_place_pair = CLAP_INVALID_ID; return true; } };
        static const clap_plugin_note_ports_t np { [] (const clap_plugin_t*, bool in) -> uint32_t { return in ? 1u : 0u; },
            [] (const clap_plugin_t* q, uint32_t, bool, clap_note_port_info_t* o) { *o = {}; o->supported_dialects = o->preferred_dialect = of (q).kind == 1 ? CLAP_NOTE_DIALECT_MIDI : CLAP_NOTE_DIALECT_CLAP; return true; } };
        static const clap_plugin_latency_t la { [] (const clap_plugin_t* q) -> uint32_t { expect (of (q).main() && of (q).active, "latency while it is on"); return 64; } };
        static const clap_plugin_timer_support_t tm { [] (const clap_plugin_t* q, clap_id) { expect (of (q).main(), "the timer on the main thread"); ++of (q).ticks; } };
        static const clap_plugin_state_t st {
            [] (const clap_plugin_t* q, const clap_ostream_t* o) { auto& s = of (q); expect (s.main(), "saving on the main thread"); double v[4] = { 1234.0, s.level, s.mode, s.aux }; return o->write (o, v, sizeof (v)) == (int64_t) sizeof (v); },
            [] (const clap_plugin_t* q, const clap_istream_t* in)
            {
                auto& s = of (q); double v[4] = {}; size_t got = 0;
                while (got < sizeof (v)) { const auto r = in->read (in, (char*) v + got, juce::jmin ((size_t) 5, sizeof (v) - got)); if (r <= 0) break; got += (size_t) r; }   // (in small pieces, as it may)
                char more; if (got != sizeof (v) || v[0] != 1234.0 || in->read (in, &more, 1) != 0) return false;
                s.level = v[1]; s.mode = v[2]; s.aux = v[3]; return true;
            } };
        static const clap_plugin_params_t pa {
            [] (const clap_plugin_t*) -> uint32_t { return 3; },
            [] (const clap_plugin_t*, uint32_t i, clap_param_info_t* o)
            {
                *o = {}; static const clap_id ids[] = { 100, 7, 9 };
                o->id = ids[i]; o->cookie = (void*) (size_t) (o->id + 1); o->flags = CLAP_PARAM_IS_AUTOMATABLE;
                std::strcpy (o->name, i == 1 ? "Mode" : "Level"); std::strcpy (o->module, i == 0 ? "Out" : i == 1 ? "" : "Out/Aux");
                o->max_value = i == 1 ? 3.0 : 2.0; o->default_value = i == 1 ? 0.0 : i == 0 ? 1.0 : 0.5;
                if (i == 1) o->flags |= CLAP_PARAM_IS_STEPPED | CLAP_PARAM_IS_ENUM;
                return true;
            },
            [] (const clap_plugin_t* q, clap_id id, double* v) { auto& s = of (q); expect (s.main(), "reading a value on the main thread"); *v = id == 100 ? s.level : id == 7 ? s.mode : s.aux; return true; },
            [] (const clap_plugin_t*, clap_id id, double v, char* out, uint32_t cap) { (id == 7 ? "mode " + juce::String ((int) v) : juce::String (v * 50.0, 0) + " %").copyToUTF8 (out, cap); return true; },
            [] (const clap_plugin_t*, clap_id, const char* t, double* v) { *v = juce::String (t).getDoubleValue() / 50.0; return true; },
            [] (const clap_plugin_t* q, const clap_input_events_t* in, const clap_output_events_t*)
            {
                auto& s = of (q); expect (s.active ? s.audio() : s.main(), "flush on the right thread");
                for (uint32_t i = 0; i < in->size (in); ++i) s.take (in->get (in, i));
            } };
        const juce::StringRef s (id);
        if (s == juce::StringRef (CLAP_EXT_AUDIO_PORTS)) return &ap;
        if (s == juce::StringRef (CLAP_EXT_NOTE_PORTS)) return of (c).kind == 2 ? nullptr : &np;
        if (s == juce::StringRef (CLAP_EXT_LATENCY)) return &la;
        if (s == juce::StringRef (CLAP_EXT_TIMER_SUPPORT)) return &tm;
        if (s == juce::StringRef (CLAP_EXT_STATE)) return &st;
        if (s == juce::StringRef (CLAP_EXT_PARAMS)) return &pa;
        return nullptr;
    }

    static const clap_plugin_t* make (const clap_host_t* h, int kind)
    {
        auto* s = new Plug(); ++alive;
        s->host = h; s->kind = kind; s->p.desc = descs + kind; s->p.plugin_data = s;
        s->p.init = [] (const clap_plugin_t* c)
        {
            auto& q = of (c);
            q.th = (const clap_host_thread_check_t*) q.host->get_extension (q.host, CLAP_EXT_THREAD_CHECK);
            q.hp = (const clap_host_params_t*) q.host->get_extension (q.host, CLAP_EXT_PARAMS);
            q.ht = (const clap_host_timer_support_t*) q.host->get_extension (q.host, CLAP_EXT_TIMER_SUPPORT);
            expect (q.main() && ! q.audio(), "init on the main thread");
            q.ht->register_timer (q.host, 10, &q.timer);
            q.host->request_callback (q.host);
            return true;
        };
        s->p.destroy = [] (const clap_plugin_t* c) { expect (of (c).main() && ! of (c).active && ! of (c).running, "destroyed while it was on"); --alive; delete (Plug*) c->plugin_data; };
        s->p.activate = [] (const clap_plugin_t* c, double, uint32_t lo, uint32_t hi) { auto& q = of (c); expect (q.main() && ! q.active && lo >= 1 && hi >= lo, "activate on the main thread"); q.active = true; return true; };
        s->p.deactivate = [] (const clap_plugin_t* c) { auto& q = of (c); expect (q.main() && q.active && ! q.running, "deactivate on the main thread, after stop_processing"); q.active = false; };
        s->p.start_processing = [] (const clap_plugin_t* c) { auto& q = of (c); expect (q.audio() && q.active && ! q.running, "start_processing on the audio thread"); q.running = true; return true; };
        s->p.stop_processing = [] (const clap_plugin_t* c) { auto& q = of (c); expect (q.audio() && q.running, "stop_processing on the audio thread"); q.running = false; };
        s->p.reset = [] (const clap_plugin_t* c) { expect (of (c).audio(), "reset on the audio thread"); };
        s->p.process = &Plug::process;
        s->p.get_extension = &Plug::ext;
        s->p.on_main_thread = [] (const clap_plugin_t* c) { expect (of (c).main(), "on_main_thread"); ++of (c).mainCalls; };
        return &s->p;
    }
};

inline const clap_plugin_factory_t factory {
    [] (const clap_plugin_factory_t*) -> uint32_t { return 4; },
    [] (const clap_plugin_factory_t*, uint32_t i) { return i < 4 ? descs + i : nullptr; },
    [] (const clap_plugin_factory_t*, const clap_host_t* h, const char* id) -> const clap_plugin_t* { for (int i = 0; i < 3; ++i) if (std::strcmp (descs[i].id, id) == 0) return Plug::make (h, i); return nullptr; } };
inline const clap_plugin_entry_t entry { CLAP_VERSION_INIT, [] (const char*) { ++started; return true; }, [] { --started; },
                                         [] (const char* id) -> const void* { return std::strcmp (id, CLAP_PLUGIN_FACTORY_ID) == 0 ? &factory : nullptr; } };
} // namespace clapfake

static juce::String ftClap()
{
    using namespace clapfake;
    juce::String log;
    auto line = [&log] (const juce::String& what, bool ok, const juce::String& nums) { log << "clap: " << what << ": " << (ok ? "OK" : "FAIL") << " (" << nums << ")" << juce::newLine; };
    auto num = [] (double v, int d = 3) { return juce::String (v, d); };
    wrong = 0; firstWrong.clear();
    {
        juce::String err;
        auto lib = clapfmt::Library::fromEntry (&entry, err);
        juce::OwnedArray<juce::PluginDescription> found;
        clapfmt::Format::describe (*lib, juce::File::getSpecialLocation (juce::File::currentExecutableFile), found);
        line ("the plug-ins in a file", found.size() == 3 && found[0]->isInstrument && ! found[2]->isInstrument && found[0]->uniqueId != found[1]->uniqueId && found[0]->manufacturerName == "Nobody"
                  && autoPluginCategory (*found[0]) == "Synth" && autoPluginCategory (*found[2]) == "Dynamics",
              juce::String (found.size()) + " of 4, the note effect is left out; " + autoPluginCategory (*found[0]) + ", " + autoPluginCategory (*found[2]));
        if (found.size() != 3) return log;
        auto make = [&] (int i) { return clapfmt::Format::make (lib, *found[i], err); };
        auto plugOf = [] (clapfmt::Instance& i) -> Plug& { return Plug::of (i.getCore().plugin); };

        {   // ---- parameters, state, its own knobs
            auto a = make (0); auto& fake = plugOf (*a); auto ps = a->getParameters();
            const bool names = ps.size() == 3 && ps[0]->getName (64) == "Out Level" && ps[1]->getName (64) == "Mode" && ps[2]->getName (64) == "Out Aux Level";
            ps[1]->setValue (0.6f);   // (four steps: 2 of 3)
            line ("parameters: names, steps, texts", names && std::abs (ps[0]->getValue() - 0.5f) < 1.0e-6f && std::abs (ps[1]->getValue() - 2.0f / 3.0f) < 1.0e-6f && ps[1]->getNumSteps() == 4 && ps[1]->getText (ps[1]->getValue(), 64) == "mode 2"
                      && ps[0]->getText (1.0f, 64) == "100 %" && std::abs (ps[0]->getValueForText ("25 %") - 0.25f) < 1.0e-6f, ps[0]->getName (64) + ", " + ps[2]->getName (64) + ", " + ps[1]->getText (ps[1]->getValue(), 64));
            ps[0]->setValue (0.25f);
            juce::MemoryBlock st; a->getStateInformation (st);   // (it was never switched on: what was turned has to be in it all the same)
            auto b = make (0);
            b->setStateInformation (st.getData(), (int) st.getSize());
            line ("the saved sound", st.getSize() == 32 && std::abs (b->getParameters()[0]->getValue() - 0.25f) < 1.0e-6f && plugOf (*b).level == 0.5 && plugOf (*b).mode == 2.0 && fake.level == 0.5, juce::String ((int) st.getSize()) + " bytes, level " + num (plugOf (*b).level));
            b->setStateInformation ("rubbish", 7);
            line ("a damaged sound is refused", plugOf (*b).level == 0.5, "level " + num (plugOf (*b).level));

            struct Ears : juce::AudioProcessorParameter::Listener { int begins = 0, ends = 0; float v = -1; void parameterValueChanged (int, float x) override { v = x; } void parameterGestureChanged (int, bool s) override { ++(s ? begins : ends); } } ears;
            ps[0]->addListener (&ears);
            a->enableAllBuses(); a->prepareToPlay (48000.0, 256); fake.sayGesture = true;
            juce::AudioBuffer<float> buf (4, 256); juce::MidiBuffer none; a->processBlock (buf, none); a->houseKeeping();
            line ("a knob turned in its own window", ears.begins == 1 && ears.ends == 1 && std::abs (ears.v - 0.75f) < 1.0e-6f, juce::String (ears.begins) + " begin, " + juce::String (ears.ends) + " end, value " + num (ears.v));
            ps[0]->removeListener (&ears);
            juce::Thread::sleep (170); a->houseKeeping();
            ps[2]->setValue (1.0f); a->houseKeeping();   // (it is on but nothing renders: it gets the value all the same)
            line ("timers, main-thread calls, latency, a value while it stands still", fake.ticks > 0 && fake.mainCalls == 1 && a->getLatencySamples() == 64 && fake.aux == 2.0, juce::String (fake.ticks) + " ticks, " + juce::String (a->getLatencySamples()) + " samples, aux " + num (fake.aux));
        }
        for (int kind = 0; kind < 2; ++kind)
        {   // ---- notes
            auto a = make (kind); auto& fake = plugOf (*a); a->prepareToPlay (44100.0, 512);
            juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer m;
            m.addEvent (juce::MidiMessage::noteOn (3, 64, (juce::uint8) 100), 100);
            m.addEvent (juce::MidiMessage::controllerEvent (3, 101, 0), 101); m.addEvent (juce::MidiMessage::controllerEvent (3, 100, 0), 101); m.addEvent (juce::MidiMessage::controllerEvent (3, 6, 12), 101);
            m.addEvent (juce::MidiMessage::pitchWheel (3, 8192 + 4096), 200); m.addEvent (juce::MidiMessage::controllerEvent (3, 74, 127), 900);
            a->processBlock (buf, m);
            const float before = buf.getMagnitude (0, 0, 100), after = buf.getMagnitude (0, 100, 412);
            const bool bent = kind == 1 ? fake.midi == 6 : std::abs (fake.bend - 6.0) < 1.0e-9 && fake.bright == 1.0;
            m.clear(); m.addEvent (juce::MidiMessage::allNotesOff (3), 0); if (kind == 1) m.addEvent (juce::MidiMessage::noteOff (3, 64), 0);
            a->processBlock (buf, m);
            line (kind == 0 ? "notes, bend and slide as CLAP notes" : "notes as MIDI", before == 0.0f && std::abs (after - 0.1f) < 1.0e-6f && fake.on == 1 && bent && buf.getMagnitude (0, 0, 512) == 0.0f,
                  "silent until the note, then " + num (after) + (kind == 0 ? ", bend " + num (fake.bend, 1) + " semitones" : ", " + juce::String (fake.midi) + " MIDI events"));
        }
        {   // ---- in a song: extra outputs to the next track, the tempo, freeing
            auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 64, 1); s.hqSound = true; s.masterVol = 0.5f; s.bpm = 90.0f;
            Instrument pi; pi.type = Instrument::Plugin; pi.name = "Fake"; s.instruments.push_back (pi); const int ii = (int) s.instruments.size() - 1;
            s.tracks[3].inst = ii; s.patterns[0].at (0, 3) = { 60, ii, kNone, 0, 0 };
            for (int t = 0; t < 8; ++t) { s.tracks[t].vol = 1.0f; s.tracks[t].pan = 0.0f; }
            auto eng = std::make_unique<Engine> (s); eng->prepareToPlay (512, 44100.0);
            auto a = make (0); auto& fake = plugOf (*a); a->getParameters()[2]->setValue (0.5f);   // (aux 1: twice the main output)
            eng->setInstrumentPlugin (ii, std::move (a));
            auto level = [&] { eng->play (0, 0); juce::AudioBuffer<float> b (2, 512); double p = 0; for (int k = 0; k < 60; ++k) { b.clear(); juce::AudioSourceChannelInfo in (&b, 0, 512); eng->getNextAudioBlock (in); if (k > 40) p = juce::jmax (p, (double) b.getRMSLevel (0, 0, 512)); } return p; };
            const double one = level(); const double tempo = fake.tempo, beat = fake.beat; eng->stop();
            s.instruments[(size_t) ii].multiOut = true; eng->rebusInstrument (ii); const double two = level(); eng->stop();
            s.tracks[4].mute = true; const double muted = level(); eng->stop();
            line ("in a song, with its second output on the next track", one > 0.01 && std::abs (two / one - 3.0) < 0.2 && std::abs (muted / one - 1.0) < 0.05 && std::abs (tempo - 90.0) < 0.01 && std::abs (beat - 59 * 512 / 44100.0 * 1.5) < 0.1,
                  "main alone 1, both " + num (two / one, 2) + ", next track muted " + num (muted / one, 2) + "; " + num (tempo, 1) + " BPM, beat " + num (beat, 2));
        }
        {   // ---- an effect and its (mono) side chain
            auto a = make (2); juce::AudioProcessor::BusesLayout l = a->getBusesLayout(); l.inputBuses.getReference (1) = juce::AudioChannelSet::stereo(); const bool ok = a->setBusesLayout (l);
            a->prepareToPlay (44100.0, 256);
            juce::AudioBuffer<float> b (4, 256); juce::MidiBuffer none;
            for (int i = 0; i < 256; ++i) { b.setSample (0, i, 0.4f); b.setSample (1, i, -0.4f); b.setSample (2, i, 0.1f); b.setSample (3, i, 0.3f); }
            a->processBlock (b, none);
            const float L = b.getSample (0, 99), R = b.getSample (1, 99);
            l.inputBuses.getReference (1) = juce::AudioChannelSet::disabled(); const bool off = a->setBusesLayout (l); a->prepareToPlay (44100.0, 256);
            for (int i = 0; i < 256; ++i) { b.setSample (0, i, 0.4f); b.setSample (1, i, -0.4f); }
            a->processBlock (b, none);
            line ("an effect with a side chain", ok && off && std::abs (L - 0.4f) < 1.0e-6f && std::abs (R) < 1.0e-6f && std::abs (b.getSample (0, 99) - 0.2f) < 1.0e-6f, "with " + num (L) + " / " + num (R) + ", without " + num (b.getSample (0, 99)));
        }
    }
    line ("everything is let go", alive == 0 && started == 0, juce::String (alive) + " plug-ins, " + juce::String (started) + " files left");
    line ("every call on the right thread and in order", wrong == 0, wrong == 0 ? juce::String ("no complaints") : juce::String (wrong) + " complaints, first: " + firstWrong);
    return log;
}

// Real .clap files (--test-clap OUT file...): scan, load, parameters, sound, state, its window, unload
static juce::String clapTryFile (const juce::File& f)
{
    juce::String log; log << f.getFullPathName() << "\n";
    clapfmt::Format fmt; juce::OwnedArray<juce::PluginDescription> found;
    fmt.findAllTypesForFile (found, f.getFullPathName());
    log << "  plug-ins: " << found.size() << "\n";
    for (int k = 0; k < juce::jmin (3, found.size()); ++k)
    {
        const auto& d = *found[k];
        log << "  " << d.name << " (" << d.manufacturerName << " " << d.version << ", " << autoPluginCategory (d) << (d.isInstrument ? ", instrument" : ", effect") << ")\n";
        juce::String err; std::unique_ptr<clapfmt::Instance> p;
        Diag::note ("clap test: " + d.name);
        if (auto lib = clapfmt::Library::open (f, err)) p = clapfmt::Format::make (lib, d, err);
        if (p == nullptr) { log << "    not loaded: " << err << "  FAIL\n"; continue; }
        auto& c = p->getCore();
        log << "    in " << (int) c.ports[1].size() << " out " << (int) c.ports[0].size() << " notes " << (int) c.dialects << ", parameters " << p->getParameters().size();
        if (auto ps = p->getParameters(); ! ps.isEmpty()) log << " (" << ps[0]->getName (40) << " = " << ps[0]->getText (ps[0]->getValue(), 40) << ")";
        log << "\n";
        p->prepareToPlay (48000.0, 512); p->houseKeeping();
        juce::AudioBuffer<float> b (juce::jmax (2, p->getTotalNumInputChannels(), p->getTotalNumOutputChannels()), 512); juce::MidiBuffer m; float peak = 0; bool bad = false; juce::Random r (1);
        for (int i = 0; i < 280; ++i)
        {
            b.clear();
            if (! d.isInstrument) for (int ch = 0; ch < 2; ++ch) for (int s = 0; s < 512; ++s) b.setSample (ch, s, 0.2f * std::sin (0.05f * (float) (i * 512 + s)) + 0.05f * (r.nextFloat() - 0.5f));
            if (i == 2) m.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 10);
            if (i == 200) m.addEvent (juce::MidiMessage::noteOff (1, 60), 10);
            p->processBlock (b, m); p->houseKeeping();
            for (int ch = 0; ch < 2; ++ch) for (int s = 0; s < 512; ++s) { const float x = b.getSample (ch, s); if (! std::isfinite (x)) bad = true; else peak = juce::jmax (peak, std::abs (x)); }
            if (i % 40 == 0) juce::Thread::sleep (5);
        }
        log << "    peak " << juce::String (peak, 4) << ", latency " << p->getLatencySamples() << (bad ? "  FAIL (not a number)" : "") << "\n";
        // a parameter that is turned and the state that keeps it
        auto settle = [&] { for (int i = 0; i < 25; ++i) { b.clear(); p->processBlock (b, m); p->houseKeeping(); juce::Thread::sleep (10); } };   // (many plug-ins take a sound over in their next blocks)
        juce::AudioProcessorParameter* t = nullptr; int tried = 0;
        for (auto* x : p->getParameters())   // (one that stays where it is put: a tempo that follows the song or a switch does not)
            if (t == nullptr && tried < 12 && x->isAutomatable() && ! x->isDiscrete())
            {
                ++tried; const float was = x->getValue(), to = was > 0.5f ? 0.2f : 0.8f;
                x->setValue (to); settle(); p->houseKeeping(); juce::MemoryBlock keep; p->getStateInformation (keep); p->setStateInformation (keep.getData(), (int) keep.getSize()); settle();
                if (std::abs (x->getValue() - to) < 0.02f) t = x;
                x->setValue (was); settle();
            }
        juce::MemoryBlock before; p->getStateInformation (before);
        if (t != nullptr && before.getSize() > 0)
        {
            const float was = t->getValue(), to = was > 0.5f ? 0.2f : 0.8f;
            t->setValue (to); settle();
            juce::MemoryBlock turned; p->getStateInformation (turned);
            p->setStateInformation (before.getData(), (int) before.getSize()); settle(); const float back = t->getValue();
            p->setStateInformation (turned.getData(), (int) turned.getSize()); settle(); const float again = t->getValue();
            const bool ok = std::abs (back - was) < 0.02f && std::abs (again - to) < 0.02f;
            log << "    state " << (int) before.getSize() << " bytes; " << t->getName (40) << " " << juce::String (was, 3) << " -> " << juce::String (to, 3) << ", restored " << juce::String (back, 3) << " / " << juce::String (again, 3) << (ok ? "  ok" : "  FAIL") << "\n";
        }
        else log << "    state " << (int) before.getSize() << " bytes\n";
       #if JUCE_WINDOWS
        if (p->hasEditor())
        {
            auto w = std::make_unique<PluginWindow> (*p, d.name, [] (PluginWindow*) {}, [] (juce::AudioProcessor*, int) {});
            auto pump = [&] (int ms) { const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms; while (juce::Time::getMillisecondCounter() < end) { MSG msg; while (PeekMessageW (&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage (&msg); DispatchMessageW (&msg); } juce::Thread::sleep (8); b.clear(); p->processBlock (b, m); } };
            pump (900);
            if (auto* ed = dynamic_cast<clapfmt::Editor*> (p->getActiveEditor()))
            {
                RECT outer {}, inner {}; GetWindowRect (ed->nativeWindow(), &outer);
                HWND child = GetWindow (ed->nativeWindow(), GW_CHILD); if (child != nullptr) GetWindowRect (child, &inner);
                log << "    window " << ed->pixelWidth() << " x " << ed->pixelHeight() << " pixels, container " << (int) (outer.right - outer.left) << " x " << (int) (outer.bottom - outer.top)
                    << ", the plug-in's own window " << (int) (inner.right - inner.left) << " x " << (int) (inner.bottom - inner.top) << (ed->isOpen() && child != nullptr && std::abs ((outer.right - outer.left) - ed->pixelWidth()) < 4 ? "  ok" : "  FAIL");
                if (ed->isResizable())
                {
                    const int w0 = ed->pixelWidth(); w->setSize (w->getWidth() * 5 / 4, w->getHeight() * 5 / 4); pump (700);
                    log << "; dragged bigger: " << w0 << " -> " << ed->pixelWidth() << " x " << ed->pixelHeight();
                }
                log << "\n";
            }
            else log << "    window: the list of parameters\n";
            w.reset(); pump (100);
        }
        else log << "    no window of its own\n";
       #endif
        p.reset();
        Diag::note ("clap test: " + d.name + " is gone");
    }
    return log;
}
} // namespace tk
