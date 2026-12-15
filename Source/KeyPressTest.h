#pragma once
#include "WorkTest.h"
#include "KeyPressure.h"

// Self-test of the pressure of a Hall-effect keyboard (0.3.269), without a keyboard: the arithmetic of a key, the sound, what plug-ins and hardware hear, the song file.
// Run it alone with --test-keypress FILE (it is also part of --test-features). --test-keyboard FILE asks the real keyboard, when there is one.
namespace tk
{
static juce::String ftKeyPress()
{
    juce::String log;
    auto line = [&log] (const juce::String& what, bool ok, const juce::String& detail = {}) { log << "key pressure: " << what << ": " << (ok ? "OK" : "FAIL") << (detail.isEmpty() ? juce::String() : " (" + detail + ")") << juce::newLine; };
    auto num = [] (double v, int d = 2) { return juce::String (v, d); };
    auto is = [] (KeySpot s, int r, int c) { return s.row == r && s.col == c; };
    line ("the place of a key from its scan code", is (keySpotOfScan (0x2C), 4, 2) && is (keySpotOfScan (0x32), 4, 8) && is (keySpotOfScan (0x35), 4, 11) && is (keySpotOfScan (0x1F), 3, 2) && is (keySpotOfScan (0x10), 2, 1)
          && is (keySpotOfScan (0x19), 2, 10) && is (keySpotOfScan (0x03), 1, 2) && is (keySpotOfScan (0x0B), 1, 10) && ! keySpotOfScan (0x39).ok() && ! keySpotOfScan (0x2A).ok() && ! keySpotOfScan (0).ok());

    // ---- one key. A path is a list of (ms, mm); the keyboard is read every 5 ms
    using Path = std::vector<std::pair<double, double>>;
    auto play = [] (const Path& p, int mode, float* biggestStep = nullptr, double until = 1.0e9)
    {
        KeyTouch t; std::vector<float> out; float last = 0.0f, step = 0.0f;
        for (double ms = 0; ms <= juce::jmin (until, p.back().first); ms += 5.0)
        {
            double mm = p.back().second; for (size_t i = 0; i + 1 < p.size(); ++i) if (ms >= p[i].first && ms < p[i + 1].first) mm = p[i].second + (p[i + 1].second - p[i].second) * (ms - p[i].first) / (p[i + 1].first - p[i].first);
            const float v = t.feed (juce::jlimit (0, 245, juce::roundToInt (mm * 60.0)), ms + 1000.0, mode, 1.5f, 1.0f);
            out.push_back (v); step = juce::jmax (step, std::abs (v - last)); last = v;
        }
        if (biggestStep != nullptr) *biggestStep = step;
        return out;
    };
    auto top = [] (const std::vector<float>& v) { return v.empty() ? 0.0f : *std::max_element (v.begin(), v.end()); };
    const Path soft { { 0, 1.2 }, { 66, 4.05 }, { 1200, 4.05 }, { 1650, 0.6 } };   // (a soft note as somebody played it)
    const Path gentle { { 0, 1.0 }, { 120, 4.05 }, { 500, 4.05 }, { 600, 0.6 } }, hit { { 0, 4.05 }, { 300, 4.05 }, { 340, 0.6 } }, slowish { { 0, 1.0 }, { 400, 4.0 }, { 900, 4.0 }, { 1100, 0.6 } };
    line ("a note that is simply played has no pressure after the strike, gentle, hard or slow", top (play (soft, 1)) == 0.0f && top (play (gentle, 1)) == 0.0f && top (play (hit, 1)) == 0.0f && top (play (slowish, 1)) == 0.0f);
    line ("the depth of the key: pushed home is full, let go is nothing", top (play (gentle, 2)) == 1.0f && play (gentle, 2).back() == 0.0f && top (play (hit, 2)) == 1.0f);
    {
        float step = 0.0f;
        const Path half { { 0, 1.0 }, { 40, 2.2 }, { 200, 2.2 }, { 700, 4.0 }, { 900, 4.0 } }, again { { 0, 4.05 }, { 200, 4.05 }, { 400, 2.6 }, { 500, 2.6 }, { 900, 4.0 }, { 1100, 2.6 } }, creep { { 0, 1.1 }, { 1500, 4.0 } };
        const auto a = play (half, 1, &step), b = play (again, 1), c = play (creep, 1);
        line ("struck halfway and pushed on: from nothing to full, without a jump", a[(size_t) (190 / 5)] == 0.0f && a.back() > 0.98f && step < 0.05f, "largest step " + num (step, 3));
        line ("let up and pushed again: from nothing to full, and back", b[(size_t) (490 / 5)] == 0.0f && b[(size_t) (900 / 5)] > 0.95f && b.back() < 0.02f);
        line ("a key that creeps down is pushed, not struck", c.back() > 0.95f);
        KeyTouch t; float worst = 0.0f; for (int i = 0; i < 200; ++i) worst = juce::jmax (worst, t.feed (150 + (i % 3) - 1, 1000.0 + i * 5.0, 1, 1.5f, 1.0f));
        line ("a still finger is not quite still: no pressure from that", worst == 0.0f);
        line ("the curve keeps the ends", keyCurve (0.0f, 2.0f) == 0.0f && keyCurve (1.0f, 2.0f) == 1.0f && keyCurve (0.5f, 2.0f) < 0.3f && keyCurve (0.5f, 0.5f) > 0.6f && keyDepthNorm (245, 3.0f) == 1.0f && keyDepthNorm (100, 3.0f) == 0.0f);
    }
    {
        int was = 0; bool up = true; for (float v = 1.0f; v < 3000.0f; v *= 1.3f) { const int k = keyStrikeVelocity (v); up = up && k >= was && k >= 1 && k <= 127; was = k; }
        line ("velocity: gentle is soft, a hit is full", up && keyStrikeVelocity (20) < 45 && keyStrikeVelocity (43) < 60 && keyStrikeVelocity (150) > 70 && keyStrikeVelocity (150) < 100 && keyStrikeVelocity (550) > 108 && keyStrikeVelocity (1400) == 127,
              juce::String (keyStrikeVelocity (20)) + " " + juce::String (keyStrikeVelocity (43)) + " " + juce::String (keyStrikeVelocity (150)) + " " + juce::String (keyStrikeVelocity (550)));
    }

    // ---- the sound: every engine louder by the factor that is asked, and brighter; a note that is not pushed is the same to the last bit
    for (int engine = 0; engine <= 8; ++engine)   // 8 = a sample. 5 is a stack of layers: its layers sound
    {
        double rms[3] {}; std::vector<float> out[3]; bool same = true;
        for (int k = 0; k < 3; ++k)
        {
            auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 16, 1); s.masterVol = 0.3f;
            Instrument in = defaultSynth (0); in.attack = 0.0f; in.sustain = 1.0f; in.gain = 0.3f; in.detuneRand = 0.0f;
            if (engine == 5) { auto a = std::make_shared<Instrument> (in), b = std::make_shared<Instrument> (in); b->engine = 1; in.lySnd[0] = a; in.lySnd[1] = b; in.lyMode[0] = in.lyMode[1] = 1; in.lyVer = 3; in.engine = 5; in.gain = layers::kHostGain; }
            else if (engine < 8) in.engine = engine;
            else
            {
                in = Instrument {}; in.type = Instrument::Sampler; in.sampleRate = 44100.0; in.gain = 0.3f; in.sustain = 1.0f; in.attack = 0.0f;
                in.sample.setSize (1, 88200); for (int i = 0; i < 88200; ++i) in.sample.setSample (0, i, 0.5f * std::sin (0.03f * (float) i));
            }
            s.instruments[0] = std::move (in);
            bool started = false, set = false;
            out[k] = ftRender (s, 0.8, [&] (Engine& e, double tm)
            {
                if (! started) { started = true; e.previewNote (0, 0, 57); }
                if (k > 0 && ! set && tm > 0.1) { set = true; e.previewPressure (0, 57, 0.0f, k == 1 ? 1.6f : 1.0f, 0.5f, 0); }
            });
            rms[k] = hqRms (out[k], (size_t) (0.3 * 44100), (size_t) (0.7 * 44100));
        }
        same = out[0] == out[2];
        const double q = rms[1] / juce::jmax (1.0e-9, rms[0]);
        line (engine < 8 ? "the sound of synth engine " + juce::String (engine + 1) : juce::String ("the sound of a sample"), rms[0] > 1.0e-5 && std::abs (q - 1.6) < 0.1 && same, "volume x" + num (q) + (same ? "" : ", a note that is not pushed changed"));
    }
    {   // a step of the pressure is heard as a slide of some 10 ms, not as a click
        double worst[2] {};
        for (int k = 0; k < 2; ++k)
        {
            auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 16, 1); s.masterVol = 0.3f;
            Instrument in = defaultSynth (0); in.engine = 0; in.wave = Instrument::Sine; in.attack = 0.0f; in.sustain = 1.0f; in.gain = 0.3f; in.detuneRand = 0.0f; s.instruments[0] = in;
            bool started = false, set = false;
            const auto out = ftRender (s, 0.5, [&] (Engine& e, double tm)
            {
                if (! started) { started = true; e.previewNote (0, 0, 45); }
                if (! set && tm > 0.25) { set = true; if (k == 0) e.previewExpression (0, 45, 0.0, 0.0f, 2.0f); else e.previewPressure (0, 45, 0.0f, 2.0f, 1.0f, 0); }
            });
            for (size_t i = 8820; i + 2 < out.size(); ++i) worst[k] = juce::jmax (worst[k], (double) std::abs (out[i + 2] - 2.0f * out[i + 1] + out[i]));
        }
        line ("no click when the pressure jumps", worst[1] * 3.0 < worst[0] || worst[0] < 1.0e-4, "sharpest corner " + num (worst[0], 5) + " at once, " + num (worst[1], 5) + " here");
    }

    // ---- plug-ins: aftertouch, live and from the pattern
    auto plugSong = [] (Song& s) { ftBase (s, 64, 1); s.bpm = 120.0f; s.numTracks = 3; s.instruments[0] = defaultSynth (0); s.instruments[0].type = Instrument::Plugin; s.tracks[1].inst = 0; };
    auto touches = [] (const HqFakePlugin& f) { juce::String t; for (auto& m : f.got) { if (m.isAftertouch()) t << "p" << m.getNoteNumber() << "=" << m.getAfterTouchValue() << "/" << m.getChannel() << " "; else if (m.isChannelPressure()) t << "c" << m.getChannelPressureValue() << "/" << m.getChannel() << " "; else if (m.isNoteOff()) t << "off" << m.getNoteNumber() << " "; } return t.trim(); };
    for (const int out : { 1, 2 })
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp; plugSong (s); s.patterns[0].at (0, 1) = {};
        WorkRun r (s); auto* f = new HqFakePlugin (true); r.e->setInstrumentPlugin (0, std::unique_ptr<juce::AudioPluginInstance> (f)); r.e->stop(); r.run (0.05);
        r.e->previewNote (1, 0, 60); r.e->previewNote (1, 0, 64); r.run (0.02); f->got.clear();
        auto push = [&] (int n, float p) { r.e->previewPressure (1, n, 0.0f, 1.0f, p, out); };
        push (60, 0.5f); push (64, 1.0f); push (60, 0.75f); push (60, 0.75f); push (64, 0.25f); r.run (0.02);
        r.e->previewOff (1, 60); r.e->previewOff (1, 64); r.run (0.02);
        const auto t = touches (*f);
        const juce::String want = out == 2 ? "p60=64/2 p64=127/2 p60=95/2 p64=32/2 p60=0/2 off60 p64=0/2 off64" : "c64/2 c127/2 c95/2 c32/2 off60 c0/2 off64";
        line (out == 2 ? "a plug-in hears the pressure of every note, and nothing stays behind" : "a plug-in hears the deepest key of the channel, and nothing stays behind", t == want, t);
    }
    {
        juce::String got[4];
        for (int k = 0; k < 4; ++k)   // 0: a song from before, 1 and 2: the two kinds, 3: no lane
        {
            auto sp = std::make_unique<Song>(); Song& s = *sp; plugSong (s); s.pressOut = k == 3 ? 2 : k;
            s.patterns[0].at (0, 1) = { 60, 0, kNone, 0, 0 }; s.patterns[0].at (8, 1) = { 62, 0, kNone, 0, 0 }; s.patterns[0].at (16, 1).note = kNoteOff;
            AutoLane l; l.track = 1; l.param = mpeLaneParam (0, 1); l.points = { { 0.0f, 0.0f, 0.0f }, { 1.95f, 0.0f, 0.0f }, { 2.0f, 1.0f, 0.0f }, { 5.95f, 1.0f, 0.0f }, { 6.0f, 0.5f, 0.0f }, { 64.0f, 0.5f, 0.0f } };
            if (k != 3) s.patterns[0].lanes.push_back (l);
            WorkRun r (s); auto* f = new HqFakePlugin (true); r.e->setInstrumentPlugin (0, std::unique_ptr<juce::AudioPluginInstance> (f)); r.e->play (0, 0); r.run (2.6); r.e->stop(); r.run (0.05);
            got[k] = touches (*f);
        }
        auto tidy = [] (const juce::String& t) { juce::StringArray a; a.addTokens (t, " ", {}); juce::String last, out; for (auto& x : a) if (x != last) { out << x << " "; last = x; } return out.trim(); };
        line ("a song from before 0.3.269 sends no pressure to its plug-ins", ! got[0].contains ("c") && ! got[0].contains ("p") && ! got[3].contains ("c") && ! got[3].contains ("p"), got[0].substring (0, 60));
        line ("the recorded pressure plays in a plug-in, of the channel", got[1].contains ("c127/2") && got[1].contains ("c64/2") && got[1].lastIndexOf ("c0/2") > got[1].lastIndexOf ("c64/2"), tidy (got[1]).substring (0, 200));
        line ("the recorded pressure plays in a plug-in, of the note", got[2].contains ("p60=127/2") && got[2].contains ("p60=64/2") && got[2].contains ("p60=0/2") && got[2].contains ("p62=64/2") && got[2].contains ("p62=0/2"), tidy (got[2]).substring (0, 200));
    }
    {   // hardware: the same over a MIDI cable, at a pace it can carry
        auto sp = std::make_unique<Song>(); Song& s = *sp; plugSong (s); auto& in = s.instruments[0]; in.type = Instrument::Hardware; in.hwPort = "(test) synth"; in.hwChan = 5; in.hwChanMode = 0; in.hwTranspose = 12;
        HardwareMidi hub; auto e = std::make_unique<Engine> (s); e->setHardware (&hub); e->prepareToPlay (512, 44100.0);
        e->previewNote (1, 0, 60); for (int i = 1; i <= 40; ++i) { e->previewPressure (1, 60, 0.0f, 1.0f, (float) i / 40.0f, 2); juce::Thread::sleep (2); }
        for (int i = 0; i < 8; ++i) { e->previewPressure (1, 60, 0.0f, 1.0f, 1.0f, 2); juce::Thread::sleep (5); }
        e->previewOff (1, 60); juce::Thread::sleep (120);
        int n = 0, last = -1, biggest = 0; bool ok = true, offLast = false; for (auto& m : hub.takeCaptured()) { offLast = (m.b[0] & 0xf0) == 0x80; if ((m.b[0] & 0xf0) == 0xA0) { ++n; last = m.b[2]; biggest = juce::jmax (biggest, last); ok = ok && m.b[1] == 72 && (m.b[0] & 15) == 4; } }
        line ("hardware hears it as polyphonic aftertouch, at most some 80 times a second", ok && n >= 4 && n <= 16 && biggest == 127 && last == 0 && offLast, juce::String (n) + " messages");
    }
    {   // in the song file only when it is used
        auto sp = std::make_unique<Song>(); Song& s = *sp; s.initEmpty(); const bool none = ! juce::JSON::toString (s.toVar()).contains ("pressOut");
        s.pressOut = 2; const auto v = juce::JSON::parse (juce::JSON::toString (s.toVar())); auto q = std::make_unique<Song>(); q->fromVar (v); const bool kept = q->pressOut == 2;
        v.getDynamicObject()->setProperty ("pressOut", 99); q->fromVar (v); const bool tame = q->pressOut == 2; s.initEmpty();
        line ("the song remembers where its pressure goes, only when it was recorded", none && kept && tame && s.pressOut == 0);
    }
    return log;
}

// dev (--try-keypress FILE): somebody plays the real keyboard, told what to do by a small window; what was measured goes into the file
struct KeyTry : public juce::Component, private juce::Timer
{
    struct Note { int step, code, vel; double waited, at; float top = 0.0f; int ups = 0; double length = 0.0; };
    KeyTry()
    {
        setSize (720, 300); setWantsKeyboardFocus (true); addAndMakeVisible (go); go.setButtonText ("Start"); go.setWantsKeyboardFocus (false);
        go.onClick = [this] { if (step > kSteps) { if (onDone) onDone(); return; } next(); };
        startTimer (20);
    }
    void resized() override { go.setBounds (getWidth() / 2 - 70, getHeight() - 52, 140, 34); }
    void paint (juce::Graphics& g) override
    {
        static const char* text[] = { "A short playing test. You hear what you play.", "Play any tune of 12 notes on the keys Z to M.", "Play 8 SOFT notes, as you would in a quiet piece.",
                                      "Strike a key 8 times the ORDINARY way.", "Strike a key 8 times HARD.", "Hold Z. Let it come up halfway and push it down again, 4 times, without letting go.", "Done, thank you. This window closes by itself." };
        const auto th = Config::get().theme(); g.fillAll (th.card);
        g.setColour (th.accent); g.setFont (16.0f); g.drawText (step == 0 || step > kSteps ? juce::String ("Test with your HE keyboard") : "Task " + juce::String (step) + " of " + juce::String (kSteps) + "  -  " + juce::String (count()) + " of " + juce::String (want()), 20, 18, getWidth() - 40, 24, juce::Justification::centred);
        g.setColour (th.text); g.setFont (22.0f); g.drawFittedText (text[juce::jlimit (0, kSteps + 1, step)], 30, 50, getWidth() - 60, 80, juce::Justification::centred, 3);
        auto bar = juce::Rectangle<float> (60.0f, 160.0f, (float) getWidth() - 120.0f, 20.0f); g.setColour (th.field); g.fillRoundedRectangle (bar, 4.0f);
        g.setColour (th.accent); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * now), 4.0f);
        g.setColour (th.textDim); g.setFont (14.0f); g.drawText ("pressure " + juce::String (juce::roundToInt (now * 100.0f)) + " %" + (notes.empty() ? juce::String() : "     last strike " + juce::String (notes.back().vel)), bar.translated (0.0f, 26.0f), juce::Justification::centred);
    }
    bool keyPressed (const juce::KeyPress& k) override { return onKey && onKey (k); }
    void struck (int code, int vel, double waited) { if (step >= 1 && step <= kSteps) notes.push_back ({ step, code, vel, waited, juce::Time::getMillisecondCounterHiRes() }); }
    void pressure (int code, float v)   // (every tick, for the keys that are held)
    {
        seen = juce::jmax (seen, v);
        for (size_t i = notes.size(); i-- > 0;) if (notes[i].code == code) { auto& n = notes[i]; if (v < 0.1f) low = true; if (v > 0.6f && low) { ++n.ups; low = false; } n.top = juce::jmax (n.top, v); n.length = juce::Time::getMillisecondCounterHiRes() - n.at; return; }
    }
    juce::String report() const
    {
        juce::String t; t << "finished " << (int) (step > kSteps) << " step " << step << juce::newLine;
        for (auto& n : notes) t << juce::String (n.at, 2) << " step " << n.step << " key " << juce::String::charToString ((juce::juce_wchar) n.code) << " velocity " << n.vel << " waited " << juce::String (n.waited, 1) << " ms, pressure up to " << juce::String (n.top, 2) << ", pushes " << n.ups << ", held " << juce::String (n.length, 0) << " ms" << juce::newLine;
        return t;
    }
    std::function<bool (const juce::KeyPress&)> onKey; std::function<void()> onDone;
    static constexpr int kSteps = 5;
private:
    int want() const { return step == 1 ? 12 : step == 5 ? 4 : 8; }
    int count() const { int c = 0; for (auto& n : notes) if (n.step == step) c += step == 5 ? n.ups : 1; return juce::jmin (c, want()); }
    void next() { ++step; low = true; since = juce::Time::getMillisecondCounterHiRes(); grabKeyboardFocus(); go.setButtonText (step > kSteps ? "Close" : "Skip"); }
    void timerCallback() override
    {
        now = seen; seen = 0.0f; const double t = juce::Time::getMillisecondCounterHiRes();
        if (step >= 1 && step <= kSteps && count() >= want()) { if (full == 0.0) full = t; else if (t - full > 700.0) { full = 0.0; next(); } }
        else if (step > kSteps && t - since > 2500.0) { stopTimer(); if (onDone) onDone(); return; }
        repaint();
    }
    std::vector<Note> notes; int step = 0; float now = 0.0f, seen = 0.0f; bool low = true; double full = 0.0, since = 0.0;
    juce::TextButton go;
};

// dev: the real keyboard, on its cable: found, and how fast it answers (nobody has to press a key)
static juce::String keyboardReport (const juce::File& out)
{
    KeyPressureReader r; juce::String log; auto save = [&] { out.replaceWithText (log); };   // (as it goes)
    log << "note keys:"; juce::String chars, vks; noteKeys (chars, vks, Config::get().keyLayout);
    for (int i = 0; i < vks.length(); ++i) { const auto s = keySpotOfCode ((int) vks[i]); log << " " << juce::String::charToString (vks[i]) << "=" << s.row << "," << s.col; }
    log << juce::newLine; save(); r.start();
    for (int i = 0; i < 30 && ! r.connected(); ++i) juce::Thread::sleep (100);
    log << KeyPressureReader::model << (r.connected() ? " found" : " not found") << juce::newLine; save();
    if (! r.connected()) return log;
    for (int n : { 1, 3, 10 })
    {
        std::vector<KeySpot> k; for (int i = 0; i < n; ++i) k.push_back ({ 4, 2 + i }); r.follow (0, k); juce::Thread::sleep (2300);
        log << n << " keys: " << r.rate() << " answers a second, depth of the first " << r.travel (k[0]) << juce::newLine; save();
    }
    r.follow (0, {}); juce::Thread::sleep (1300); log << "no keys: " << r.rate() << " answers a second" << juce::newLine; save();
    const auto t0 = juce::Time::getMillisecondCounterHiRes(); const int v = r.strike ({ 4, 2 }); log << "a strike of a key that is up: " << v << " after " << juce::String (juce::Time::getMillisecondCounterHiRes() - t0, 1) << " ms" << juce::newLine; save();
    return log;
}
}
