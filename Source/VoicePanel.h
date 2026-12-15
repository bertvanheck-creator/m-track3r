#pragma once
#include "InputPicker.h"
#include "LiveVoice.h"
#include "Engine.h"
#include "Look.h"
#include <deque>

namespace tk
{
// What the live voice hears: the pitch of the last seconds as a line over the notes that were played, or the hits of a beatbox in three lanes
class VoiceView : public juce::Component
{
public:
    struct Held { int note; double t0, t1; bool open; };
    VoiceView() { setOpaque (false); setWantsKeyboardFocus (false); }
    const VoiceSetup* setup = nullptr;
    const Tuning* tuning = nullptr;
    std::deque<VoiceFrame> frames;                                    // one every 10 ms, the newest last
    std::deque<Held> notes;                                           // seconds before now (they grow)
    std::deque<std::pair<double, VoiceFrame>> hits;
    float level = 0.0f;
    static constexpr double kSeconds = 6.0;
    bool quiet = true;                                                 // nothing was heard yet

    void clear() { frames.clear(); notes.clear(); hits.clear(); }
    void pass (double secs)
    {
        for (auto& n : notes) { n.t0 += secs; if (! n.open) n.t1 += secs; }
        while (! notes.empty() && notes.front().t1 > kSeconds + 1.0) notes.pop_front();
        for (auto& h : hits) h.first += secs;
        while (! hits.empty() && hits.front().first > kSeconds) hits.pop_front();
        while (frames.size() > (size_t) (kSeconds * 100.0)) frames.pop_front();
    }
    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme(); const auto all = getLocalBounds().toFloat();
        g.setColour (th.patBg); sqFill (g, all, 4.0f);
        auto r = getLocalBounds().reduced (6, 6); const auto side = r.removeFromRight (118); r.removeFromRight (8);
        if (setup == nullptr) return;
        g.saveState(); g.reduceClipRegion (r);
        auto xOf = [&] (double ago) { return (float) r.getRight() - (float) (ago / kSeconds * r.getWidth()); };
        juce::String big, cents;
        if (setup->mode == 1)
        {
            static const char* nm[3] = { "Kick", "Snare", "Hi-hat" };
            const float h = (float) r.getHeight() / 3.0f;
            for (int k = 0; k < 3; ++k)
            {
                const float y = (float) r.getBottom() - h * (float) (k + 1);
                if (k > 0) { g.setColour (th.grid.withAlpha (0.5f)); g.fillRect ((float) r.getX(), y + h, (float) r.getWidth(), 1.0f); }
                g.setColour (th.textDim); g.setFont (uiFont (11.0f)); g.drawText (nm[k], r.getX() + 4, (int) y + 2, 80, 14, juce::Justification::centredLeft);
            }
            for (const auto& [ago, f] : hits)
            {
                const float y = (float) r.getBottom() - h * (float) (juce::jlimit (0, 2, f.note) + 1), a = (float) juce::jlimit (0.25, 1.0, 1.0 - ago / kSeconds);
                g.setColour (th.accent.withAlpha (a)); g.fillRoundedRectangle (xOf (ago) - 2.5f, y + 5.0f, 5.0f, h - 10.0f, 2.0f);
            }
            if (! hits.empty() && hits.back().first < 0.35) big = nm[juce::jlimit (0, 2, hits.back().second.note)];
        }
        else
        {
            // the range: what was sung lately, with room around it
            float lo = 200.0f, hi = -200.0f;
            for (const auto& f : frames) if (f.voiced) { lo = juce::jmin (lo, f.midi); hi = juce::jmax (hi, f.midi); }
            if (lo > hi) { lo = 55.0f; hi = 67.0f; }
            const float mid = 0.5f * (lo + hi), span = juce::jmax (14.0f, hi - lo + 4.0f);
            lo = mid - span * 0.5f; hi = mid + span * 0.5f;
            auto yOf = [&] (float m) { return (float) r.getBottom() - (m - lo) / span * (float) r.getHeight(); };
            const float semi = (float) r.getHeight() / span;
            for (int n = 0; n < 120; ++n)
            {
                const float p = setup->pitch[(size_t) n]; if (p < lo - 1.0f || p > hi + 1.0f) continue;
                const int pc = ((n % 12) + 12) % 12; const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10, twelve = tuning == nullptr || tuning->steps == 12;
                if (twelve) { g.setColour (th.grid.withAlpha (setup->allowed[(size_t) n] ? (black ? 0.16f : 0.34f) : 0.06f)); g.fillRect ((float) r.getX(), yOf (p) - semi * 0.5f + 0.5f, (float) r.getWidth(), juce::jmax (1.0f, semi - 1.0f)); }
                else { g.setColour (th.grid.withAlpha (0.45f)); g.fillRect ((float) r.getX(), yOf (p), (float) r.getWidth(), 1.0f); }
                if ((twelve && semi >= 9.0f && ! black) || (! twelve && tuning->stepOf (n) == 0)) { g.setColour (th.textDim.withAlpha (0.8f)); g.setFont (uiFont (10.0f)); g.drawText (noteName (n, tuning != nullptr ? *tuning : Tuning {}), r.getX() + 3, (int) yOf (p) - 7, 40, 14, juce::Justification::centredLeft); }
            }
            for (const auto& n : notes)
            {
                const float x0 = xOf (n.t0), x1 = xOf (n.open ? 0.0 : n.t1), y = yOf (setup->pitch[(size_t) juce::jlimit (0, 119, n.note)]), h = juce::jlimit (6.0f, 16.0f, semi);
                g.setColour (th.accent.withAlpha (n.open ? 0.6f : 0.34f)); g.fillRoundedRectangle (x0, y - h * 0.5f, juce::jmax (3.0f, x1 - x0), h, 3.0f);
            }
            juce::Path line; bool pen = false; const int cnt = (int) frames.size();
            for (int i = 0; i < cnt; ++i)
            {
                const auto& f = frames[(size_t) i]; if (! f.voiced) { pen = false; continue; }
                const float x = xOf ((double) (cnt - 1 - i) * 0.01), y = yOf (f.midi);
                if (! pen) line.startNewSubPath (x, y); else line.lineTo (x, y);
                pen = true;
            }
            g.setColour (th.accent2); g.strokePath (line, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            if (! frames.empty())
                if (const auto& f = frames.back(); f.voiced)
                {
                    const int n = f.note >= 0 ? f.note : setup->nearest (f.midi); big = noteName (n, tuning != nullptr ? *tuning : Tuning {});
                    const int c = juce::roundToInt ((f.midi - setup->pitch[(size_t) n]) * 100.0f); cents = c == 0 ? juce::String ("in tune") : juce::String (std::abs (c)) + (c > 0 ? " cents high" : " cents low");
                }
        }
        g.restoreState();
        if (quiet) { g.setColour (th.textDim); g.setFont (uiFont (13.0f)); g.drawFittedText (setup->mode == 1 ? "Beatbox into the microphone: \"b\" is a kick, \"pf\" a snare, \"ts\" a hi-hat" : "Hum, sing or whistle into the microphone", r, juce::Justification::centred, 2); }
        // what is heard now, and the level
        g.setColour (th.text); g.setFont (uiFont (setup->mode == 1 ? 24.0f : 34.0f, true)); g.drawText (big.isEmpty() ? juce::String ("-") : big, side.withHeight (side.getHeight() - 46).withTrimmedBottom (8), juce::Justification::centred);
        g.setColour (th.textDim); g.setFont (uiFont (11.5f)); g.drawText (cents, side.withTop (side.getBottom() - 52).withHeight (16), juce::Justification::centred);
        const auto bar = side.withTop (side.getBottom() - 26).withHeight (10).toFloat(); const float db = juce::Decibels::gainToDecibels (level * 1.414f, -60.0f), k = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        g.setColour (th.grid.withAlpha (0.6f)); sqFill (g, bar, 3.0f);
        g.setColour (db > -3.0f ? juce::Colours::red : db > -9.0f ? juce::Colour (0xffe6b422) : juce::Colour (0xff3ddc84)); sqFill (g, bar.withWidth (bar.getWidth() * k), 3.0f);
        g.setColour (th.textDim); g.setFont (uiFont (10.5f)); g.drawText ("level", side.withTop (side.getBottom() - 14), juce::Justification::centred);
    }
};

// "Play with your voice" (0.3.267): hum, sing, whistle or beatbox, and the instrument you chose plays along at once; with Record the notes land in the pattern.
class VoicePanel : public juce::Component, private juce::AudioIODeviceCallback, private juce::Timer
{
public:
    // what the main window does for this one
    std::function<std::pair<int, int>()> target;                       // the note column and the instrument that are played now
    std::function<std::pair<int, int>()> cursor;                       // the order slot and the row of the cursor
    std::function<void (int)> playPattern;                             // the pattern over and over, after so many bars of counting
    std::function<void()> stopSong;
    std::function<bool (std::array<int, 3>&)> makeDrums;               // makes tracks with a drum kit; gives the tracks of kick, snare and hi-hat
    std::function<void()> changed;
    std::function<void()> onClose;
    VoiceCapture capture;

    VoicePanel (juce::AudioDeviceManager& m, Song& s, Engine& e) : capture (s), dm (m), song (s), engine (e), input (m)
    {
        auto& c = Config::get().voice;
        auto label = [this] (juce::Label& l, const juce::String& t) { l.setText (t, juce::dontSendNotification); l.setFont (uiFont (12.0f, true)); addAndMakeVisible (l); };
        auto combo = [this] (juce::ComboBox& b, std::initializer_list<const char*> items, int sel, int& to, const juce::String& tip)
        {
            int i = 1; for (auto* t : items) b.addItem (t, i++);
            b.setSelectedId (sel + 1, juce::dontSendNotification); b.setTooltip (tip); b.setWantsKeyboardFocus (false);
            b.onChange = [this, &b, &to] { to = b.getSelectedId() - 1; kept(); }; addAndMakeVisible (b);
        };
        auto toggle = [this] (juce::ToggleButton& b, bool& to, const juce::String& tip)
        {
            b.setToggleState (to, juce::dontSendNotification); b.setTooltip (tip); b.setWantsKeyboardFocus (false);
            b.onClick = [this, &b, &to] { to = b.getToggleState(); kept(); }; addAndMakeVisible (b);
        };
        addAndMakeVisible (input); addAndMakeVisible (view); view.setup = &set; view.tuning = &song.tuning;
        label (modeL, "Listen for"); label (rangeL, "Voice"); label (sensL, "Sensitivity"); label (octL, "Octave"); label (pitchL, "Pitch"); label (glideL, "Glide");
        combo (modeBox, { "A melody (hum, sing, whistle)", "A beatbox (kick, snare, hi-hat)" }, c.mode, c.mode, "A melody plays the instrument you chose in the main window. A beatbox plays three drum tracks.");
        combo (rangeBox, { "Low voice", "Any voice", "High voice or whistle" }, c.range, c.range, "The range that is listened to. A narrow choice answers a little faster and makes fewer mistakes: a high voice or a whistle is recognised sooner than a bass.");
        for (auto* q : { &sens, &glide }) { q->setSliderStyle (juce::Slider::LinearHorizontal); q->setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 22); q->setWantsKeyboardFocus (false); addAndMakeVisible (*q); }
        sens.setRange (0, 100, 1); sens.setValue (c.sens, juce::dontSendNotification); sens.setDoubleClickReturnValue (true, 50); sens.onValueChange = [this] { Config::get().voice.sens = (int) sens.getValue(); sync(); saveSoon = 15; };
        sens.setTooltip ("Higher hears a softer voice (and more of the room). Lower is stricter.");
        glide.setRange (0, 200, 5); glide.setTextValueSuffix (" ms"); glide.setValue (c.glide, juce::dontSendNotification); glide.setDoubleClickReturnValue (true, 35); glide.onValueChange = [this] { Config::get().voice.glide = (int) glide.getValue(); sync(); saveSoon = 15; };
        glide.setTooltip ("How long the pitch takes from one note to the next when your voice does not stop in between. A short slide hides that a note is only recognised after it has begun.");
        for (int o = -3; o <= 3; ++o) octBox.addItem (o == 0 ? juce::String ("As sung") : (o > 0 ? "+" : "") + juce::String (o), o + 4);
        octBox.setSelectedId (c.octave + 4, juce::dontSendNotification); octBox.setWantsKeyboardFocus (false); octBox.onChange = [this] { Config::get().voice.octave = octBox.getSelectedId() - 4; kept(); }; addAndMakeVisible (octBox);
        octBox.setTooltip ("Sing where it is easy, and let the instrument play it higher or lower");
        pitchBox.addItem ("Exact notes", 1); pitchBox.addItem ("Follow my voice", 2); pitchBox.setSelectedId (c.exact ? 1 : 2, juce::dontSendNotification); pitchBox.setWantsKeyboardFocus (false);
        pitchBox.setTooltip ("Exact notes: in tune with the song, in the song's own tuning. Follow my voice: slides and vibrato go to the instrument as you sing them (a plug-in follows over two semitones).");
        pitchBox.onChange = [this] { Config::get().voice.exact = pitchBox.getSelectedId() == 1; kept(); }; addAndMakeVisible (pitchBox);
        toggle (tuneBtn, c.tune, "When you sing a little flat or sharp all the time, that is taken out before the notes are chosen");
        toggle (keyBtn, c.key, "Only the notes of the song's key (set it in the piano roll) are played");
        toggle (dynBtn, c.dynamics, "The volume follows your voice, also while a note lasts");
        static const char* dn[3] = { "Kick", "Snare", "Hi-hat" };
        for (int k = 0; k < 3; ++k)
        {
            label (drumL[k], dn[k]); drumBox[k].setWantsKeyboardFocus (false); addAndMakeVisible (drumBox[k]); drumBox[k].setTooltip (juce::String ("The track the ") + dn[k] + " plays on, with the instrument of that track");
            drumBox[k].onChange = [this, k] { drum[k] = drumBox[k].getSelectedId() - 2; chosen[k] = true; };
        }
        kitBtn.setWantsKeyboardFocus (false); kitBtn.setTooltip ("Puts a drum kit on the tracks from the cursor on, and plays those"); addAndMakeVisible (kitBtn);
        kitBtn.onClick = [this] { std::array<int, 3> t { -1, -1, -1 }; if (makeDrums && makeDrums (t)) { for (int k = 0; k < 3; ++k) { drum[k] = t[(size_t) k]; chosen[k] = true; } tracksKey = {}; if (changed) changed(); } };
        playsL.setFont (uiFont (12.5f)); addAndMakeVisible (playsL);

        label (gridL, "Notes on"); label (countL, "Count-in");
        combo (gridBox, { "Every row", "Every 2 rows", "Every beat", "As sung (no grid)" }, c.grid == 0 ? 3 : c.grid - 1, gridPick, "Where the notes begin and end. As sung keeps the part of a row as a note delay.");
        gridBox.onChange = [this] { Config::get().voice.grid = gridBox.getSelectedId() == 4 ? 0 : gridBox.getSelectedId(); kept(); };
        for (auto [t, id] : { std::pair<const char*, int> { "None", 1 }, { "1 bar", 2 }, { "2 bars", 3 }, { "4 bars", 5 } }) countBox.addItem (t, id);
        const int bars = Config::get().recCount; countBox.setSelectedId ((bars == 0 || bars == 2 || bars == 4 ? bars : 1) + 1, juce::dontSendNotification); countBox.setWantsKeyboardFocus (false);
        countBox.onChange = [this] { Config::get().recCount = countBox.getSelectedId() - 1; Config::get().save(); }; countBox.setTooltip ("The metronome counts this long before the pattern begins"); addAndMakeVisible (countBox);
        toggle (songBtn, c.withSong, "Record starts the pattern, and it repeats until you stop: every round writes over the one before. Off: the first note goes to the row of the cursor and the others follow in the tempo of the song.");
        toggle (velBtn, c.velocity, "How loud you sing a note goes into its volume column");
        recBtn.setWantsKeyboardFocus (false); recBtn.onClick = [this] { if (capture.running()) stopCapture(); else startCapture(); }; addAndMakeVisible (recBtn);
        closeBtn.setWantsKeyboardFocus (false); closeBtn.onClick = [this] { if (onClose) onClose(); }; addAndMakeVisible (closeBtn);
        info.setFont (uiFont (12.0f)); info.setJustificationType (juce::Justification::topLeft); addAndMakeVisible (info);
        setSize (640, 640);

        input.failed = [this] (const juce::String& t) { say (t, true); };
        input.opened = [this] { say ({}); };
        guessDrums(); timerCallback(); refresh();
    }
    ~VoicePanel() override
    {
        stopTimer(); stopCapture();
        if (saveSoon > 0) Config::get().save();
        if (hearing) dm.removeAudioCallback (this);
        VoiceEvent e; e.kind = VoiceEvent::Silence; engine.voiceSend ({ e, 0, 0 });   // (nobody else writes into the queue now)
    }

    // Opens the microphone (not in the tests and the pictures)
    void listen() { input.start(); dm.addAudioCallback (this); hearing = true; startTimerHz (30); }
    InputPicker& picker() { return input; }
    VoiceView& testView() { return view; }
    void testTick (double secs) { tick (secs); }
    juce::String plays() const { return playsL.getText(); }
    void feed (const float* const* in, int nIn, int n)                // the audio thread (and the tests)
    {
        tracker.process (in, nIn, n,
                         [this] (const VoiceEvent& e) { const bool hit = e.kind == VoiceEvent::Hit; const int k = juce::jlimit (0, 2, e.note); engine.voiceSend ({ e, hit ? drumTrack[k].load() : track.load(), hit ? drumInst[k].load() : inst.load() }); },
                         [this] (const VoiceFrame& f) { fresh.push (f); });
    }
    void prepareAt (double rate, int late) { tracker.prepare (rate); engine.voiceLate = late; deviceLate = late / juce::jmax (1.0, rate); }

    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme(); g.fillAll (th.card);
        g.setColour (th.grid); g.fillRect (14, recLine, getWidth() - 28, 1);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (14, 12);
        input.setBounds (r.removeFromTop (InputPicker::kHeight)); r.removeFromTop (8);
        view.setBounds (r.removeFromTop (juce::jmax (150, getHeight() - 440))); r.removeFromTop (10);
        auto left = r.withWidth (r.getWidth() / 2 - 8), right = r.withTrimmedLeft (r.getWidth() / 2 + 8);
        auto field = [] (juce::Rectangle<int>& col, juce::Label& l, juce::Component& c) { auto row = col.removeFromTop (24); l.setBounds (row.removeFromLeft (84)); c.setBounds (row); col.removeFromTop (6); };
        field (left, modeL, modeBox); field (left, rangeL, rangeBox); field (left, sensL, sens); field (left, octL, octBox);
        const bool beat = Config::get().voice.mode == 1; auto col = right;
        if (beat) { for (int k = 0; k < 3; ++k) field (col, drumL[k], drumBox[k]); kitBtn.setBounds (col.removeFromTop (24).withTrimmedLeft (84)); }
        else { field (col, pitchL, pitchBox); field (col, glideL, glide); for (auto* b : { &tuneBtn, &keyBtn, &dynBtn }) { b->setBounds (col.removeFromTop (20)); col.removeFromTop (2); } }
        r.removeFromTop (126);
        playsL.setBounds (r.removeFromTop (22)); r.removeFromTop (6);
        recLine = r.getY(); r.removeFromTop (10);
        auto row = r.removeFromTop (30); recBtn.setBounds (row.removeFromLeft (180)); row.removeFromLeft (16);
        gridL.setBounds (row.removeFromLeft (66).withTrimmedTop (3).withHeight (24)); gridBox.setBounds (row.removeFromLeft (140).withTrimmedTop (3).withHeight (24)); row.removeFromLeft (14);
        countL.setBounds (row.removeFromLeft (66).withTrimmedTop (3).withHeight (24)); countBox.setBounds (row.withTrimmedTop (3).withHeight (24));
        r.removeFromTop (8); songBtn.setBounds (r.removeFromTop (22)); r.removeFromTop (2); velBtn.setBounds (r.removeFromTop (22)); r.removeFromTop (6);
        closeBtn.setBounds (r.removeFromRight (90).removeFromBottom (28)); r.removeFromRight (10);
        info.setBounds (r);
    }

    void songChanged()   // another song was opened
    {
        capture.stop(); started = false; tracksKey = {}; synced = false; view.clear();
        for (bool& c : chosen) c = false;
        refresh();
    }
    void startCapture()
    {
        const auto& c = Config::get().voice; const auto at = cursor ? cursor() : std::pair<int, int> { 0, 0 };
        const bool runs = engine.isPlaying() && ! engine.isLive(), with = runs || c.withSong;
        capture.start (at.first, at.second, with); started = ! runs && with;
        if (started && playPattern) playPattern (juce::jmax (0, countBox.getSelectedId() - 1));
        say (with ? "Recording. Every round of the pattern writes over the one before. Stop when you like what you hear; Ctrl+Z in the pattern takes notes back." : "Recording. The first note goes to the row of the cursor.");
        refresh();
    }
    void stopCapture()
    {
        if (! capture.running()) return;
        const int n = capture.written; const bool full = capture.full; capture.stop();
        if (started && stopSong) stopSong();
        started = false;
        say (full ? "The pattern is full: " + juce::String (n) + " notes were written." : n == 0 ? juce::String ("Nothing was recorded.") : juce::String (n) + (n == 1 ? " note was written." : " notes were written."));
        refresh();
    }

private:
    void kept() { Config::get().save(); sync(); refresh(); }
    void say (const juce::String& t, bool bad = false) { told = t; toldBad = bad; toldAt = juce::Time::getMillisecondCounter(); showInfo(); }
    void showInfo()
    {
        const double ms = (tracker.listening() + deviceLate) * 1000.0;
        const juce::String standing = deviceLate > 0.0 ? "Delay: about " + juce::String (juce::roundToInt (ms)) + " ms (" + juce::String (juce::roundToInt (deviceLate * 1000.0)) + " ms of it is the sound card). Use headphones: with loudspeakers the microphone hears the instrument and answers it." : juce::String();
        info.setText (told.isNotEmpty() ? told : standing, juce::dontSendNotification);
        info.setColour (juce::Label::textColourId, toldBad ? juce::Colours::orangered : Config::get().theme().textDim);
    }
    void refresh()
    {
        const auto& c = Config::get().voice; const bool beat = c.mode == 1, on = capture.running();
        for (juce::Component* x : std::initializer_list<juce::Component*> { &pitchL, &pitchBox, &glideL, &glide, &tuneBtn, &keyBtn, &dynBtn }) x->setVisible (! beat);
        for (int k = 0; k < 3; ++k) { drumL[k].setVisible (beat); drumBox[k].setVisible (beat); }
        kitBtn.setVisible (beat); rangeBox.setEnabled (! beat); rangeL.setEnabled (! beat); octBox.setEnabled (! beat); octL.setEnabled (! beat);
        glide.setEnabled (c.exact); keyBtn.setEnabled (song.scaleType >= 0 && song.tuning.steps == 12); countBox.setEnabled (c.withSong && ! on); songBtn.setEnabled (! on);
        recBtn.setButtonText (on ? "Stop recording" : "Record into the pattern");
        recBtn.setColour (juce::TextButton::buttonColourId, on ? juce::Colour (0xffc0392b) : Config::get().theme().raised);
        capture.gridRows = c.grid == 0 ? 0 : c.grid == 1 ? 1 : c.grid == 2 ? 2 : juce::jmax (1, song.lpb); capture.velocity = c.velocity;
        resized(); repaint();
    }
    // The settings and the song's tuning and key, as the tracker wants them
    void sync()
    {
        const auto& c = Config::get().voice; VoiceSetup s;
        s.mode = c.mode; s.range = c.range; s.sens = (float) c.sens / 100.0f; s.exact = c.exact; s.glide = (float) c.glide / 1000.0f; s.followTuning = c.tune; s.dynamics = c.dynamics; s.octave = c.octave;
        const bool key = c.key && song.scaleType >= 0 && song.scaleType < (int) melodyScales().size();
        s.setTuning (song.tuning, key ? &melodyScales()[(size_t) song.scaleType].notes : nullptr, song.scaleRoot);
        if (synced && s == set) return;
        if (s.mode != set.mode || s.range != set.range) view.clear();
        set = s; synced = true; tracker.set (s);
    }
    void guessDrums()   // the tracks that look like a kick, a snare and a hi-hat
    {
        static const std::initializer_list<const char*> want[3] = { { "kick", "bd", "bassdrum", "bass drum" }, { "snare", "sd", "clap", "rim" }, { "hihat", "hi-hat", "hat", "hh" } };
        for (int k = 0; k < 3; ++k)
        {
            if (chosen[k] && drum[k] < song.numTracks) continue;
            drum[k] = -1;
            for (auto* w : want[k])
                for (int t = 0; t < song.numTracks && drum[k] < 0; ++t)
                {
                    if (song.tracks[t].joined) continue;
                    const int i = song.tracks[t].inst; const auto name = trackTitle (song, t) + " " + (i >= 0 && i < (int) song.instruments.size() ? song.instruments[(size_t) i].name : juce::String());
                    if (name.containsIgnoreCase (w) && ! name.containsIgnoreCase ("open")) drum[k] = t;
                }
        }
    }
    void timerCallback() override
    {
        if (isShowing()) wasShown = true;
        else if (wasShown) { wasShown = false; if (onClose) onClose(); return; }   // the window was closed with its X
        const auto now = juce::Time::getMillisecondCounterHiRes(); const double secs = lastTick > 0.0 ? juce::jlimit (0.0, 1.0, (now - lastTick) / 1000.0) : 0.0; lastTick = now;
        if (saveSoon > 0 && --saveSoon == 0) Config::get().save();   // (not at every step of a slider)
        tick (secs);
    }
    void tick (double secs)
    {
        sync();
        // who plays it
        const auto to = target ? target() : std::pair<int, int> { 0, 0 };
        track = to.first; inst = to.second;
        juce::String key; for (int t = 0; t < song.numTracks; ++t) key << trackTitle (song, t) << song.tracks[t].inst << (song.tracks[t].joined ? "j" : "") << "|";
        if (key != tracksKey)
        {
            tracksKey = key; guessDrums();
            for (int k = 0; k < 3; ++k)
            {
                drumBox[k].clear (juce::dontSendNotification); drumBox[k].addItem ("(none)", 1);
                for (int t = 0; t < song.numTracks; ++t) if (! song.tracks[t].joined) drumBox[k].addItem (trackTitle (song, t), t + 2);
                drumBox[k].setSelectedId (drum[k] + 2, juce::dontSendNotification);
            }
        }
        juce::String missing;
        for (int k = 0; k < 3; ++k) { const int t = drum[k]; const int i = t >= 0 && t < song.numTracks ? song.tracks[t].inst : -1; drumTrack[k] = i >= 0 ? t : -1; drumInst[k] = i; if (i < 0) missing = "Choose the tracks of the drums, or press \"Make drum tracks\"."; }
        auto instName = [this] (int i) { return i >= 0 && i < (int) song.instruments.size() ? juce::String (i).paddedLeft ('0', 2) + " " + song.instruments[(size_t) i].name : juce::String ("(no instrument)"); };
        playsL.setText (set.mode == 1 ? (missing.isNotEmpty() ? missing : juce::String ("The drums play on their own tracks.")) : "You play  " + instName (to.second) + "  on the track  " + trackTitle (song, song.leaderOf (to.first)), juce::dontSendNotification);
        // what was heard
        view.pass (secs);
        VoiceFrame f; while (fresh.pop (f)) { if (set.mode == 1) view.hits.push_back ({ 0.0, f }); else view.frames.push_back (f); if (f.voiced) view.quiet = false; }
        view.level = juce::jmax (tracker.level(), view.level * 0.85f);
        VoiceMark m; bool wrote = false;
        while (engine.voiceHeard (m))
        {
            const double ago = (double) m.e.behind / juce::jmax (8000.0, tracker.rate());
            if (m.e.kind == VoiceEvent::On) { if (! view.notes.empty()) view.notes.back().open = false; view.notes.push_back ({ m.e.note, ago, 0.0, true }); }
            if (m.e.kind == VoiceEvent::Off && ! view.notes.empty()) { auto& n = view.notes.back(); n.open = false; n.t1 = ago; n.note = m.e.note; }
            wrote = capture.mark (m) || wrote;
        }
        if (wrote && changed) changed();
        if (capture.running() && capture.full) stopCapture();
        else if (started && ! engine.isPlaying() && ! engine.isCounting()) { started = false; stopCapture(); }   // the song was stopped
        if (told.isNotEmpty() && ! toldBad && ! capture.running() && juce::Time::getMillisecondCounter() - toldAt > 6000) told = {};
        showInfo(); view.repaint();
    }

    void audioDeviceAboutToStart (juce::AudioIODevice* d) override { if (d != nullptr) prepareAt (d->getCurrentSampleRate(), d->getInputLatencyInSamples() + d->getOutputLatencyInSamples()); }
    void audioDeviceStopped() override {}
    void audioDeviceIOCallbackWithContext (const float* const* in, int nIn, float* const* out, int nOut, int n, const juce::AudioIODeviceCallbackContext&) override
    {
        for (int c = 0; c < nOut; ++c) if (out[c] != nullptr) juce::FloatVectorOperations::clear (out[c], n);   // (added to what the song plays)
        if (nIn > 0) feed (in, nIn, n);
    }

    juce::AudioDeviceManager& dm; Song& song; Engine& engine;
    VoiceTracker tracker; VoiceQueue<VoiceFrame, 512> fresh;
    std::atomic<int> track { 0 }, inst { -1 }, drumTrack[3] { { -1 }, { -1 }, { -1 } }, drumInst[3] { { -1 }, { -1 }, { -1 } };
    VoiceSetup set; bool synced = false, hearing = false, started = false, wasShown = false, toldBad = false;
    int drum[3] = { -1, -1, -1 }; bool chosen[3] = {}; int gridPick = 0, recLine = 0, saveSoon = 0;
    double lastTick = 0.0; std::atomic<double> deviceLate { 0.0 };
    juce::String tracksKey, told; juce::uint32 toldAt = 0;
    InputPicker input; VoiceView view;
    juce::Label modeL, rangeL, sensL, octL, pitchL, glideL, drumL[3], playsL, gridL, countL, info;
    juce::ComboBox modeBox, rangeBox, octBox, pitchBox, drumBox[3], gridBox, countBox;
    juce::Slider sens, glide;
    juce::ToggleButton tuneBtn { "Follow my tuning" }, keyBtn { "Only notes of the song's key" }, dynBtn { "Volume follows my voice" }, songBtn { "Play the pattern while I sing (it repeats)" }, velBtn { "Loudness into the volume column" };
    juce::TextButton kitBtn { "Make drum tracks" }, recBtn, closeBtn { "Close" };
};
} // namespace tk
