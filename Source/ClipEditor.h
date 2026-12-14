#pragma once
#include "SampleView.h"
#include "LaneView.h"
#include "FloatWin.h"
#include "Metronome.h"

namespace tk
{
// 0.3.266: the sample editor on the sound of an audio clip (double-click a clip in the lane view).
//
// The editor is the same SampleView as for an instrument, in its clip mode. It works on a small song of its own with one sampler instrument (the piece of the sound
// the clip plays) and an Engine of its own for the preview, which MetronomeSource adds to the live output: the instruments of the user's song are not touched and the
// song can play on meanwhile. Every edit goes straight back into the clip, as one undo step of the lane view for the whole visit.
class ClipEditor : private juce::Timer
{
public:
    ClipEditor (LaneView& l, Engine& main, MetronomeSource& out, std::function<bool (const juce::KeyPress&)> songKey) : lanes (l), mainEngine (main), live (out), songKeys (std::move (songKey))
    {
        own.numTracks = 1; own.hqSound = true;   // (both channels of a stereo sound are heard, as the clip plays them)
        own.patterns.clear(); own.patterns.emplace_back (16); own.order = { 0 };
        own.instruments.clear(); own.instruments.emplace_back();
        engine = std::make_unique<Engine> (own);
        view = std::make_unique<SampleView> (own, *engine);
        view->setClipMode ([this] { playStop(); }, [this] (bool all) { link.all = all; send(); });
        view->onSampleEdited = [this]
        {
            if (waiting) return;   // (after the edit itself, which is still running now)
            waiting = true;
            juce::MessageManager::callAsync ([alive = std::weak_ptr<int> (life), this] { if (alive.expired()) return; waiting = false; send(); });
        };
        window = std::make_unique<InstrumentWindow> (*view, [this] (const juce::KeyPress& k) { return key (k); }, [this] { stop(); if (onClosed) onClosed(); });
        prepare();
        live.setExtra (engine.get());
        startTimerHz (20);
    }
    ~ClipEditor() override { live.setExtra (nullptr); stopTimer(); window.reset(); view.reset(); }

    std::function<void()> onClosed;                       // the window was closed
    std::function<void (const juce::String&)> onStatus;

    // Opens the sound of the clip that is selected in the lane view. False when there is none.
    bool open (juce::Component* around)
    {
        stop();
        juce::String name; juce::AudioBuffer<float> audio; double rate = 44100.0;
        if (! lanes.linkSound (link, name, audio, rate)) return false;
        title = name;
        start = ClipAudio::make (name, audio, rate);
        {
            const juce::ScopedLock sl (own.lock);
            auto& in = own.instruments[0];
            in = Instrument {};
            in.type = Instrument::Sampler; in.name = name; in.rootNote = 60; in.sampleRate = rate; in.sample = std::move (audio);
            in.attack = 0.001f; in.decay = 0.1f; in.sustain = 1.0f; in.release = 0.02f; in.gain = 1.0f;
        }
        view->clearHistory();
        view->setInstrument (0);
        view->setClipCopies ((int) link.spots.size() - 1);
        window->setKind (0);
        window->setName ("Audio clip  -  " + name);
        if (around != nullptr) { window->showAt (*around); view->grabKeyboardFocus(); }
        return true;
    }
    bool isOpen() const { return window->isVisible(); }

    // (the self-test)
    SampleView& testView() { return *view; }
    Song& testSong() { return own; }
    void testSend() { waiting = false; send(); }
    LaneView::SoundLink& testLink() { return link; }

private:
    void prepare()
    {
        rate = juce::jmax (8000.0, mainEngine.getSampleRate());
        engine->prepareToPlay (MetronomeSource::kExtraBlock, rate);
    }
    // the sound as it is in the editor now goes into the clip
    void send()
    {
        std::shared_ptr<const ClipAudio> a;
        {
            const auto& in = own.instruments[0];
            if (in.sample.getNumSamples() < 2) return;
            juce::AudioBuffer<float> b; b.makeCopyOf (in.sample);
            a = ClipAudio::make (title, std::move (b), in.sampleRate);
        }
        if (a == nullptr) return;
        if (start != nullptr && a->id == start->id) a = nullptr;   // every edit was undone: the clip is what it was
        if (! lanes.setSound (link, a) && onStatus) onStatus ("The clip is not in the song any more: the edit was not kept");
    }
    bool key (const juce::KeyPress& k)
    {
        const auto* e = Shortcuts::get().find (k);
        if (e == nullptr) return false;
        if (e->id == "edit.undo") { view->undo(); return true; }
        if (e->id == "edit.redo") { view->redo(); return true; }
        if ((e->id == "edit.copy" || e->id == "edit.cut" || e->id == "edit.paste") && view->clipboardKey (e->id)) return true;
        return songKeys != nullptr && songKeys (k);
    }
    void playStop()
    {
        if (playing) { stop(); return; }
        int from = 0, to = 0; double sr = 44100.0;
        {
            const juce::ScopedLock sl (own.lock);
            auto& in = own.instruments[0];
            to = in.sample.getNumSamples(); sr = in.sampleRate;
            view->selectedRange (from, to);
            const int keep = in.smpStart;
            in.smpStart = from;
            engine->previewNote (0, 0, 60);
            in.smpStart = keep;
        }
        playing = true; endAt = juce::Time::getMillisecondCounterHiRes() + 1000.0 * (to - from) / juce::jmax (1.0, sr);
        view->setClipPlaying (true);
    }
    void stop()
    {
        if (! playing) return;
        playing = false;
        engine->previewOff (0, 60);
        view->setClipPlaying (false);
    }
    void timerCallback() override
    {
        if (std::abs (rate - mainEngine.getSampleRate()) > 1.0 && mainEngine.getSampleRate() >= 8000.0) { live.setExtra (nullptr); prepare(); live.setExtra (engine.get()); }   // (another device)
        if (playing && juce::Time::getMillisecondCounterHiRes() >= endAt) stop();
    }

    LaneView& lanes;
    Engine& mainEngine;
    MetronomeSource& live;
    std::function<bool (const juce::KeyPress&)> songKeys;
    std::shared_ptr<int> life { std::make_shared<int> (0) };
    Song own;
    std::unique_ptr<Engine> engine;
    std::unique_ptr<SampleView> view;
    std::unique_ptr<InstrumentWindow> window;
    LaneView::SoundLink link;
    std::shared_ptr<const ClipAudio> start;
    juce::String title;
    double rate = 44100.0, endAt = 0.0;
    bool waiting = false, playing = false;
};
}
