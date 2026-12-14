// LessonFilm.inc - included at the end of MainComponent.cpp after PromoFilm.inc (dev only)
// `--shot-lesson <dir>`: the raw material of the tutorial "Your first song" (tutorial/film.py puts it together). One take without a cut: the program is worked by a list of
// timed actions (buttons are pressed, keys play notes that are recorded while the pattern loops, the piano roll is drawn in with the mouse), and what the engine plays
// meanwhile is written down sample by sample. So what is heard is what is done.
//   * take.wav: the sound (48 kHz), plate_<from>.mp4: the screen (a window of 1440 x 810 and the tool windows over it), lesson.json: the mouse, the keys, the places
//   * song.tkr: the finished song, vj_<n>.mp4: the Visual synth over the whole song
// --lesson-range a,b (s; every process plays the whole take and paints its part), --lesson-scale f, --lesson-fps n, --lesson-vj 24,4 | none (default none)

void MainComponent::makeLesson (const juce::File& dir)
{
    dir.createDirectory();
    const auto args = juce::JUCEApplication::getCommandLineParameterArray();
    auto arg = [args] (const char* name) { const int i = args.indexOf (name); return i >= 0 && i + 1 < args.size() ? args[i + 1].unquoted().trim() : juce::String(); };
    juce::StringArray said;
    auto log = [dir, &said] (const juce::String& s) { if (said.contains (s)) return; said.add (s); dir.getChildFile ("lesson.txt").appendText (s + "\n"); };
    static constexpr double sr = 48000.0, bar = 4.0 * 60.0 / 128.0, total = 112.5;
    const int fps = arg ("--lesson-fps").isNotEmpty() ? arg ("--lesson-fps").getIntValue() : 60;
    const float scale = arg ("--lesson-scale").isNotEmpty() ? arg ("--lesson-scale").getFloatValue() : 3840.0f / 1440.0f;
    const auto range = juce::StringArray::fromTokens (arg ("--lesson-range"), ",", "");
    const double from = range.size() == 2 ? range[0].getDoubleValue() : 0.0, to = range.size() == 2 ? range[1].getDoubleValue() : 0.0;   // (no range: the sound only)
    static constexpr int SW = 1440, SH = 810;
    auto choice = [arg] (const char* name, const char* def) { const auto v = arg (name).replace ("_", " "); return v.isNotEmpty() ? v : juce::String (def); };

    auto& cfg = Config::get();   // (in memory only: a run with --shot... never saves)
    cfg.smoothScroll = true; grid.smooth = true; cfg.keyLayout = 0; cfg.topHidden = false; cfg.keyjazz = true; cfg.startupTemplate = {};
    cfg.scheme = "Prism"; cfg.patternBg = 0; cfg.chordColour = 0; applyConfig(); synfx::refreshSkin(); sampleView.refresh();
    if (auto* w = getTopLevelComponent()) w->setSize (SW, SH + 31);
    setSize (SW, SH); resized();
    deviceManager.removeAudioCallback (&diag); deviceManager.removeAudioCallback (&player);
    loadDemo (5); engine.stop(); engine.endOnWrap = true; markClean();
    juce::Random::getSystemRandom().setSeed (choice ("--lesson-seed", "20").getLargeIntValue());
    engine.filmClock = true; live.prepareToPlay (200, sr);
    if (args.contains ("--lesson-vjwin"))   // only the window of the Visual synth at twice its size (its picture is put in by film.py), with a look of the export
    {
        auto& synth = visualSynth(); visact::preset (song, arg ("--lesson-vjwin").getIntValue());
        synth.showWindow(); synth.getWindow()->setContentComponentSize (1280, 720);
        juce::Timer::callAfterDelay (2000, [this, dir]
        {
            auto& p = visualSynth().getWindow()->getPanel(); p.getControls().sync (true);
            const auto shot = p.createComponentSnapshot (p.getLocalBounds(), true, 2.0f);
            const auto file = dir.getChildFile ("vjwin.png"); file.deleteFile();
            if (auto os = file.createOutputStream()) { juce::PNGImageFormat png; png.writeImageToStream (shot, *os); }
            const auto r = p.getLocalArea (&p.getView(), p.getView().getLocalBounds());
            dir.getChildFile ("vjwin.txt").replaceWithText (juce::String (r.getX()) + " " + juce::String (r.getY()) + " " + juce::String (r.getWidth()) + " " + juce::String (r.getHeight()));
            juce::Timer::callAfterDelay (500, [this] { visuals.reset(); juce::JUCEApplication::getInstance()->quit(); });
        });
        return;
    }
    sampleView.setLookAndFeel (&laf);

    // ---- what is written down
    juce::Array<juce::var> jClicks, jKeys, jRects, jMouse;
    auto num = [] (std::initializer_list<double> v) { juce::Array<juce::var> a; for (double d : v) a.add (std::round (d * 1000.0) / 1000.0); return juce::var (a); };

    // ---- the tool windows over the main window
    struct Win { juce::Component* c = nullptr; juce::String title; juce::Point<int> at; double t0 = 0.0, t1 = 1.0e9; };
    std::vector<Win> wins;
    static constexpr int kTitle = 30;
    auto openWin = [&] (juce::Component* c, const juce::String& title, double t, int dx = 0, int dy = 0)
    { Win w; w.c = c; w.title = title; w.at = { (SW - c->getWidth()) / 2 + dx, (SH - c->getHeight() + kTitle) / 2 + dy }; w.t0 = t; wins.push_back (w); };
    auto closeWin = [&] (juce::Component* c, double t) { for (auto& w : wins) if (w.c == c && w.t1 > t) w.t1 = t; };

    // ---- places on the virtual screen
    auto place = [&] (juce::Component* c) -> juce::Rectangle<double>
    {
        if (c == nullptr) { log ("a place is missing"); return { 700.0, 400.0, 10.0, 10.0 }; }
        for (auto& w : wins) if (w.t1 > 1.0e8 && (w.c == c || w.c->isParentOf (c))) return (w.c->getLocalArea (c, c->getLocalBounds()) + w.at).toDouble();
        return getLocalArea (c, c->getLocalBounds()).toDouble();
    };
    std::function<void (juce::Component&, const std::function<bool (juce::Component&)>&)> each = [&] (juce::Component& root, const std::function<bool (juce::Component&)>& f)
    { for (auto* k : root.getChildren()) if (k->isVisible()) { if (! f (*k)) return; each (*k, f); } };
    auto button = [&] (juce::Component& root, const juce::String& text) -> juce::Button*
    {
        juce::Button* hit = nullptr;
        each (root, [&] (juce::Component& c) { if (auto* b = dynamic_cast<juce::Button*> (&c); b != nullptr && hit == nullptr && b->getButtonText() == text) hit = b; return hit == nullptr; });
        if (hit == nullptr) log ("no button " + text);
        return hit;
    };
    auto slider = [&] (juce::Component& root, const juce::String& name) -> juce::Slider*
    {
        juce::Slider* hit = nullptr;
        each (root, [&] (juce::Component& c) { if (auto* s = dynamic_cast<juce::Slider*> (&c); s != nullptr && hit == nullptr && s->getName() == name) hit = s; return hit == nullptr; });
        if (hit == nullptr)
        {
            juce::StringArray have; each (root, [&] (juce::Component& c) { if (auto* s = dynamic_cast<juce::Slider*> (&c)) have.add (s->getName()); return true; });
            log ("no slider " + name + " (" + have.joinIntoString (", ") + ")");
        }
        return hit;
    };
    auto boxes = [&] (juce::Component& root, int below)   // the choice boxes whose top is above `below`, from left to right
    {
        std::vector<juce::ComboBox*> v;
        each (root, [&] (juce::Component& c) { if (auto* b = dynamic_cast<juce::ComboBox*> (&c)) if (root.getLocalPoint (b, juce::Point<int>()).y < below) v.push_back (b); return true; });
        std::sort (v.begin(), v.end(), [&] (juce::ComboBox* a, juce::ComboBox* b) { return root.getLocalPoint (a, juce::Point<int>()).x < root.getLocalPoint (b, juce::Point<int>()).x; });
        return v;
    };

    // ---- the script
    struct Act { double t; std::function<void()> f; };
    std::vector<Act> acts;
    double now = 0.0;
    auto at = [&] (double t, std::function<void()> f) { acts.push_back ({ t, std::move (f) }); };
    juce::Point<double> mouse { 900.0, 520.0 }, mFrom, mTo;
    double m0 = -1.0, m1 = -1.0;
    bool down = false;
    std::function<void (juce::Point<double>)> dragging;   // told where the mouse is while it is held
    using Where = std::function<juce::Point<double>()>;
    auto move = [&] (double t0, double t1, Where target) { at (t0, [&, t0, t1, target] { mFrom = mouse; mTo = target(); m0 = t0; m1 = t1; }); };
    auto press = [&] (double t) { at (t, [&, t] { down = true; jClicks.add (num ({ t, mouse.x, mouse.y })); }); };
    auto release = [&] (double t) { at (t, [&] { down = false; dragging = nullptr; }); };
    auto click = [&] (double t, Where target, std::function<void()> f, double travel = 0.55)
    { move (t - travel - 0.06, t - 0.06, target); press (t); at (t + 0.02, std::move (f)); release (t + 0.12); };
    auto clickButton = [&] (double t, std::function<juce::Button*()> b, double travel = 0.55)
    {
        click (t, [&, b] { return place (b()).getCentre(); }, [&, b]
        {
            auto* k = b();
            if (k == nullptr) return;
            if (k->getClickingTogglesState()) k->setToggleState (! k->getToggleState(), juce::dontSendNotification);
            if (k->onClick) k->onClick();
            k->setState (juce::Button::buttonDown);
        }, travel);
        at (t + 0.16, [b] { if (auto* k = b()) k->setState (juce::Button::buttonNormal); });
    };
    auto key = [&] (double t, const juce::String& name, double secs = 0.0) { at (t, [&, t, name, secs] { juce::Array<juce::var> a; a.add (t); a.add (name); a.add (secs); jKeys.add (juce::var (a)); }); };
    auto mark = [&] (double t, const juce::String& name, std::function<juce::Rectangle<double>()> r)
    { at (t, [&, name, r] { const auto q = r(); auto* o = new juce::DynamicObject(); o->setProperty ("name", name); o->setProperty ("r", num ({ q.getX(), q.getY(), q.getWidth(), q.getHeight() })); jRects.add (juce::var (o)); }); };
    auto typeNote = [&] (double t, double secs, char k, int octave)   // a key of the computer keyboard, held for a while
    {
        static const juce::String low ("zsxdcvgbhnjm"), high ("q2w3er5t6y7u");
        const int off = low.containsChar ((juce::juce_wchar) k) ? low.indexOfChar ((juce::juce_wchar) k) : 12 + high.indexOfChar ((juce::juce_wchar) k);
        at (t, [&, k, off, octave] { grid.keyNote ((int) k, (octave + 1) * 12 + off, -1); });
        at (t + secs, [&, k] { grid.filmKeyUp ((int) k); });
        key (t, juce::String::charToString (juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) k)), secs);
    };
    auto mouseOn = [&] (juce::Component* c, juce::Point<double> p, juce::Point<double> downAt, bool drag)
    {
        const auto o = place (c).getPosition(); const auto tm = juce::Time::getCurrentTime();
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), (p - o).toFloat(), juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier),
                                 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, c, c, tm, (downAt - o).toFloat(), tm, 1, drag);
    };
    auto newSynth = [&] (double t) { clickButton (t, [&] { return button (instList, "New synth"); }); };
    auto topBox = [&] (int which) -> juce::ComboBox*   // 0 bank, 1 voice (on top of the synth)
    { const auto v = boxes (sampleView, 60); const int i = (int) v.size() - 2 + which; return i >= 0 ? v[(size_t) i] : nullptr; };
    auto pickText = [&] (juce::ComboBox* b, const juce::String& text)
    {
        if (b == nullptr) { log ("no box for " + text); return; }
        juce::StringArray have;
        for (int k = 0; k < b->getNumItems(); ++k) { if (b->getItemText (k).startsWithIgnoreCase (text)) { b->setSelectedItemIndex (k, juce::sendNotificationSync); return; } have.add (b->getItemText (k)); }
        log ("not in the box: " + text + " (" + have.joinIntoString (", ") + ")");
    };
    auto combo = [&] (double t, int which, const juce::String& text) { click (t, [&, which] { return place (topBox (which)).getCentre(); }, [&, which, text] { pickText (topBox (which), text); }, 0.45); };
    auto openSynth = [&] (double t)
    {
        clickButton (t, [&] { return button (instList, "Edit..."); }, 0.4);
        at (t + 0.05, [&, t] { sampleView.setInstrument (grid.currentInst); sampleView.setBounds (0, 0, 1180, 700); sampleView.resized(); openWin (&sampleView, "Synth", t + 0.05); });
    };
    auto shutSynth = [&] (double t)
    {
        click (t, [&] { for (auto& w : wins) if (w.c == &sampleView && w.t1 > 1.0e8) return juce::Point<double> (w.at.x + sampleView.getWidth() - 18.0, w.at.y - 15.0); return mouse; },
               [&, t] { closeWin (&sampleView, t + 0.05); }, 0.4);
    };
    auto trackRect = [&] (int tr) { return (grid.filmTrack (tr) + getLocalPoint (&grid, juce::Point<int>())).toDouble(); };
    auto track = [&] (double t, int tr, const juce::String& name, int octave)
    {
        click (t, [&, tr] { const auto r = trackRect (tr); return juce::Point<double> (r.getX() + r.getWidth() * 0.28, r.getCentreY()); }, [&, tr, name, octave]
        {
            grid.cursorTrack = tr; grid.field = 0;
            { const juce::ScopedLock sl (song.lock); song.tracks[tr].name = name; }
            grid.octave = octave; octaveSpin.setValue (octave, juce::dontSendNotification); grid.repaint();
        }, 0.45);
    };

    // ---- 1. a new song, the tempo
    const double L = 11.25;                  // the loop starts; every pass takes 7.5 s
    key (0.9, "Ctrl+N"); at (0.95, [&] { runCommand ("file.new"); });
    mark (1.4, "info", [&] { return place (&info); }); mark (1.4, "inst", [&] { return place (&instList); });
    mark (1.4, "order", [&] { return place (&orderList); }); mark (1.4, "grid", [&] { return place (&grid); });
    auto bpmBox = [&] () -> juce::Slider* { juce::Slider* s = nullptr; each (info, [&] (juce::Component& c) { if (s == nullptr) s = dynamic_cast<juce::Slider*> (&c); return s == nullptr; }); return s; };
    mark (1.4, "bpm", [&] { return place (bpmBox()); });
    click (2.05, [&] { const auto r = place (bpmBox()); return juce::Point<double> (r.getX() + r.getWidth() * 0.28, r.getCentreY()); }, [] {}, 0.8);
    key (2.35, "1"); key (2.5, "2"); key (2.65, "8"); at (2.75, [&] { if (auto* s = bpmBox()) s->setValue (128.0, juce::sendNotificationSync); });

    // ---- 2. the beat
    std::unique_ptr<BeatDialog> beat;
    key (3.7, "Ctrl+Alt+B");
    at (3.8, [&]
    {
        grid.cursorTrack = 0; grid.cursorRow = 0;
        beat = std::make_unique<BeatDialog> (song, grid);
        beat->playAudition = [this] (std::shared_ptr<const juce::AudioBuffer<float>> b) { engine.stop(); live.audition.start (std::move (b)); };
        beat->stopAudition = [this] { live.audition.stop(); };
        beat->auditionRate = [this] { return engine.getSampleRate(); };
        beat->auditionActive = [this] { return live.audition.active(); };
        beat->setTempo = [this] (int b) { { const juce::ScopedLock sl (song.lock); song.bpm = (float) b; } info.refresh(); };
        beat->prepare = [this] (std::array<int, kBeatVoices>& lanes, std::array<int, kBeatVoices>& inst, int voices, const juce::String& kit) { return prepareBeatLanes (lanes, inst, voices, kit); };
        beat->setLookAndFeel (&laf); openWin (beat.get(), "Beat generator", 3.8);
    });
    mark (4.4, "beat", [&] { return place (beat.get()); });
    clickButton (5.4, [&] { return button (*beat, "Audition"); }, 0.9);
    clickButton (9.0, [&] { return button (*beat, "Generate"); }, 0.8);
    clickButton (9.9, [&] { return button (*beat, "Close"); }, 0.45);
    at (9.95, [&] { live.audition.stop(); closeWin (beat.get(), 9.95); orderList.onSelect (0); grid.cursorRow = 0; grid.cursorTrack = 0; });
    key (L, "Enter"); at (L, [&] { runCommand ("play.loop"); });

    // ---- 3. the bass: a sound, then played along with the loop
    newSynth (L + 2.4); openSynth (L + 3.25);
    mark (L + 3.6, "synth", [&] { return place (&sampleView); });
    mark (L + 3.6, "voice", [&] { return place (topBox (0)).getUnion (place (topBox (1))); });
    combo (L + 4.3, 0, "Bass"); combo (L + 5.15, 1, choice ("--lesson-bass", "Fat Saw Bass"));
    shutSynth (L + 6.2);
    track (L + 6.85, 4, "Bass", 2);
    key (L + 7.2, "Space"); at (L + 7.2, [&] { grid.setEditMode (true); });
    mark (L + 7.0, "track5", [&] { return trackRect (4); });
    const double step = bar / 16.0;
    {
        const double b0 = L + 7.5; const char root[4] = { 'n', 'v', 'z', 'b' };                        // A  F  C  G
        const int rows[6] = { 2, 3, 6, 10, 11, 14 }; const double len[6] = { 0.8, 1.5, 1.6, 0.8, 1.5, 1.3 };
        for (int b = 0; b < 4; ++b) for (int k = 0; k < 6; ++k) typeNote (b0 + b * bar + (rows[k] + 0.12) * step, len[k] * step, root[b], 2);
    }

    // ---- 4. the chords: three keys at once
    const double C = L + 15.0;
    at (C + 0.05, [&] { grid.setEditMode (false); });
    newSynth (C + 1.0); openSynth (C + 1.8);
    combo (C + 2.9, 0, "Pad"); combo (C + 3.8, 1, choice ("--lesson-pad", "Warm Pad"));
    shutSynth (C + 5.9);
    track (C + 6.6, 5, "Chords", 3);
    mark (C + 6.7, "track6", [&] { return trackRect (5); });
    key (C + 7.1, "Space"); at (C + 7.1, [&] { grid.setEditMode (true); });
    {
        const char* chord[4] = { "nqe", "vnq", "bqe", "bmw" };                                          // Am  F  C/G  G
        for (int b = 0; b < 4; ++b) for (int k = 0; k < 3; ++k) typeNote (C + 7.5 + b * bar + 0.10 * step, 14.6 * step, chord[b][k], 3);
    }

    // ---- 5. the melody: drawn in the piano roll
    const double M = L + 30.0;
    at (M + 0.05, [&] { grid.setEditMode (false); });
    std::unique_ptr<PianoRoll> roll;
    newSynth (M + 0.8); openSynth (M + 1.5);
    combo (M + 2.4, 0, "Pluck"); combo (M + 3.1, 1, choice ("--lesson-pluck", "FM Pick"));
    shutSynth (M + 4.0);
    track (M + 4.6, 8, "Melody", 4);
    at (M + 4.65, [&] { assignTrackInstrument (8, grid.currentInst); });
    key (M + 5.2, "Ctrl+R");
    at (M + 5.25, [&]
    {
        roll = std::make_unique<PianoRoll> (song, engine, grid, 8);
        roll->setLookAndFeel (&laf); roll->setSize (1120, 560); roll->resized(); roll->testView (81, 0, 16.4f);
        openWin (roll.get(), "Piano roll  -  Melody", M + 5.25);
    });
    mark (M + 5.6, "roll", [&] { return place (roll.get()); });
    auto scaleBox = [&] (int which) -> juce::ComboBox* { const auto v = boxes (*roll, 10000); return v.size() < 2 ? nullptr : v[(size_t) ((int) v.size() - 2 + which)]; };
    mark (M + 5.6, "scale", [&] { return place (scaleBox (0)).getUnion (place (scaleBox (1))); });
    click (M + 6.2, [&] { return place (scaleBox (0)).getCentre(); }, [&] { pickText (scaleBox (0), "A"); }, 0.6);
    click (M + 6.8, [&] { return place (scaleBox (1)).getCentre(); }, [&] { pickText (scaleBox (1), "Natural Minor"); }, 0.4);
    struct Tone { int row, len, pitch; };
    const std::vector<Tone> tune { { 0, 3, 76 }, { 6, 2, 74 }, { 10, 4, 72 }, { 16, 3, 72 }, { 22, 2, 69 }, { 26, 5, 72 }, { 32, 3, 76 }, { 38, 2, 79 }, { 42, 4, 76 }, { 48, 3, 74 }, { 54, 2, 71 }, { 58, 5, 74 } };
    auto cell = [&] (int row, int pitch) { const auto p = roll->testCellPos (row, pitch); const auto r = place (roll.get()); return juce::Point<double> (r.getX() + p.x, r.getY() + p.y); };
    {
        double t = M + 7.55; const double one = (M + 14.5 - t) / (double) tune.size();
        for (const auto n : tune)
        {
            const double a = t + one * 0.42, b = t + one * 0.86;
            move (t, a - 0.02, [&, n] { return cell (n.row, n.pitch); });
            press (a);
            at (a + 0.001, [&, n] { const auto p = cell (n.row, n.pitch); roll->mouseDown (mouseOn (roll.get(), p, p, false)); dragging = [&, p] (juce::Point<double> q) { roll->mouseDrag (mouseOn (roll.get(), q, p, true)); }; });
            move (a + 0.02, b - 0.02, [&, n] { return cell (n.row + n.len - 1, n.pitch); });
            at (b - 0.001, [&] { roll->mouseUp (mouseOn (roll.get(), mouse, mouse, true)); });
            release (b);
            t += one;
        }
    }
    at (M + 14.9, [&] { closeWin (roll.get(), M + 14.9); });

    // ---- 6. the sound moves: the cutoff, and a curve that turns it
    const double S = L + 45.0;
    int padInst = -1;
    at (S - 0.1, [&] { padInst = song.tracks[5].inst; if (padInst >= 0) selectInstrument (padInst); });
    openSynth (S + 0.45);
    auto cut = [&] { return slider (sampleView, "CUTOFF"); };
    auto onSlider = [&] (juce::Slider* s, double v)
    {
        if (s == nullptr) return mouse;
        const auto r = place (s); const double pos = s->getPositionOfValue (v);
        return s->getSliderStyle() == juce::Slider::LinearVertical ? juce::Point<double> (r.getCentreX(), r.getY() + pos) : juce::Point<double> (r.getX() + pos, r.getCentreY());
    };
    auto follow = [&] (juce::Slider* s, juce::Point<double> q)   // the value under the mouse
    {
        if (s == nullptr) return;
        double best = 1.0e9, val = s->getValue();
        for (int k = 0; k <= 300; ++k) { const double v = s->proportionOfLengthToValue (k / 300.0), d = onSlider (s, v).getDistanceFrom (q); if (d < best) { best = d; val = v; } }
        s->setValue (val, juce::sendNotificationSync);
    };
    click (S + 1.05, [&] { return place (sampleView.filmStage (1)).getCentre(); }, [&] { sampleView.setStage (1); }, 0.35);
    mark (S + 1.2, "cutoff", [&] { return place (cut()); });
    auto onDial = [&] { return place (cut()).getCentre(); };
    move (S + 1.22, S + 1.6, onDial);
    press (S + 1.66);
    at (S + 1.67, [&] { const double y0 = mouse.y, p0 = cut() != nullptr ? cut()->valueToProportionOfLength (cut()->getValue()) : 0.5;   // (a dial: up is more)
                        dragging = [&, y0, p0] (juce::Point<double> q) { if (auto* s = cut()) s->setValue (s->proportionOfLengthToValue (juce::jlimit (0.0, 1.0, p0 + (y0 - q.y) / 300.0)), juce::sendNotificationSync); }; });
    move (S + 1.7, S + 2.25, [&] { return mouse.translated (0.0, -52.0); }); move (S + 2.27, S + 3.0, [&] { return mouse.translated (0.0, 104.0); });
    release (S + 3.05);
    at (S + 3.25, [&] { closeWin (&sampleView, S + 3.25); });
    at (S + 3.7, [&] { sampleView.setStage (0); });
    clickButton (S + 3.75, [&] { return &viewAuto; }, 0.42);
    at (S + 3.8, [&] { lessonCutoff (padInst, 0.35f); });
    auto canvas = [&] () -> EnvelopeCanvas* { EnvelopeCanvas* c = nullptr; each (autoView, [&] (juce::Component& k) { if (c == nullptr) c = dynamic_cast<EnvelopeCanvas*> (&k); return c == nullptr; }); return c; };
    mark (S + 3.95, "auto", [&] { return place (canvas()); });
    {
        const double pts[5][2] = { { 14, 0.46 }, { 30, 0.80 }, { 34, 0.42 }, { 50, 0.62 }, { 62, 0.90 } };
        for (int k = 0; k < 5; ++k)
            click (S + 4.6 + 0.56 * k, [&, r0 = pts[k][0], v0 = pts[k][1]] { const auto r = place (canvas()); return juce::Point<double> (r.getX() + 74.0 + (r.getWidth() - 84.0) * r0 / 64.0, r.getBottom() - 20.0 - (r.getHeight() - 28.0) * v0); },
                   [&] { if (auto* c = canvas()) { const auto e = mouseOn (c, mouse, mouse, false); c->mouseDown (e); c->mouseUp (e); } }, 0.4);
    }

    // ---- 7. the mixer: levels and effects
    const double X = L + 52.5;
    auto strip = [&] (int tr) -> MixerStrip*
    { MixerStrip* m = nullptr; each (mixer, [&] (juce::Component& c) { if (auto* s = dynamic_cast<MixerStrip*> (&c); s != nullptr && s->trackIndex() == tr) m = s; return m == nullptr; }); if (m == nullptr) log ("no strip " + juce::String (tr)); return m; };
    auto fader = [&] (int tr) -> juce::Slider*
    { juce::Slider* f = nullptr; if (auto* m = strip (tr)) each (*m, [&] (juce::Component& c) { if (auto* s = dynamic_cast<juce::Slider*> (&c); s != nullptr && s->getSliderStyle() == juce::Slider::LinearVertical) f = s; return f == nullptr; }); return f; };
    auto slot = [&] (int tr, int k) -> juce::Button*
    { std::vector<juce::Button*> v; if (auto* m = strip (tr)) each (m->fxRack(), [&] (juce::Component& c) { if (auto* b = dynamic_cast<juce::Button*> (&c)) v.push_back (b); return true; }); return k < (int) v.size() ? v[(size_t) k] : nullptr; };
    clickButton (X + 0.25, [&] { return &viewMixer; }, 0.4);
    at (X + 0.3, [&] { mixer.refresh(); });
    mark (X + 0.6, "mixer", [&] { return place (&mixer); }); mark (X + 0.6, "strip6", [&] { return place (strip (5)); }); mark (X + 0.6, "strip9", [&] { return place (strip (8)); });
    move (X + 0.6, X + 1.05, [&] { return onSlider (fader (5), fader (5) != nullptr ? fader (5)->getValue() : 0.0); });
    press (X + 1.1); at (X + 1.12, [&] { dragging = [&] (juce::Point<double> q) { follow (fader (5), q); }; });
    move (X + 1.15, X + 1.7, [&] { return onSlider (fader (5), 0.55); }); release (X + 1.75);
    auto put = [&] (int tr, int k, int type) { const juce::ScopedLock sl (song.lock); resetSlot (song.tracks[tr].fx[k], type); };
    click (X + 2.5, [&] { return place (slot (8, 0)).getCentre(); }, [&] { put (8, 0, 2); song.tracks[8].fx[0].p[3] = 1.0f; mixer.refresh(); });
    click (X + 3.1, [&] { return place (slot (8, 1)).getCentre(); }, [&] { put (8, 1, 3); mixer.refresh(); }, 0.3);
    std::unique_ptr<FxPanel> fx;
    at (X + 3.5, [&]
    {
        fx = std::make_unique<FxPanel> (3);
        fx->get = [this] (int n) { return song.tracks[8].fx[1].p[n]; };
        fx->set = [this] (int n, float v) { const juce::ScopedLock sl (song.lock); song.tracks[8].fx[1].p[n] = v; };
        fx->bpm = [this] { return song.bpm; }; fx->scope = [] () -> const FxScope* { return fxLiveHook() != nullptr ? fxLiveHook() (8, 1) : nullptr; };
        fx->setLookAndFeel (&laf); fx->refresh(); openWin (fx.get(), "Reverb  -  Melody", X + 3.5, -60, 60);
    });
    mark (X + 3.6, "fx", [&] { return place (fx.get()); });
    at (X + 3.8, [&] { lessonFrom = X + 3.8; lessonTo = X + 4.9; lessonTurn = [&] (double q)
    { const float e = (float) q; { const juce::ScopedLock sl (song.lock); song.tracks[8].fx[1].p[0] = 0.6f + 0.25f * e; song.tracks[8].fx[1].p[2] = 0.12f + 0.28f * e; } if (fx) fx->refresh(); }; });
    at (X + 5.2, [&] { closeWin (fx.get(), X + 5.2); });
    click (X + 5.9, [&] { return place (slot (5, 0)).getCentre(); }, [&]
    { put (5, 0, 6); { const juce::ScopedLock sl (song.lock); auto& c = song.tracks[5].fx[0]; c.p[0] = -32.0f; c.p[1] = 6.0f; c.p[2] = 2.0f; c.p[3] = 170.0f; c.side = 0; } mixer.refresh(); }, 0.5);   // (the kick is the side chain: the chords duck under it)

    std::unique_ptr<FxPanel> comp;
    at (X + 6.15, [&]
    {
        comp = std::make_unique<FxPanel> (6);
        comp->get = [this] (int n) { return song.tracks[5].fx[0].p[n]; };
        comp->set = [this] (int n, float v) { const juce::ScopedLock sl (song.lock); song.tracks[5].fx[0].p[n] = v; };
        comp->bpm = [this] { return song.bpm; }; comp->scope = [] () -> const FxScope* { return fxLiveHook() != nullptr ? fxLiveHook() (5, 0) : nullptr; };
        comp->extraText = [this]() -> juce::String { return "Side chain: " + song.tracks[0].name; };
        comp->setLookAndFeel (&laf); comp->refresh(); openWin (comp.get(), "Compress  -  Chords", X + 6.15, -60, 60);
    });
    mark (X + 6.2, "comp", [&] { return place (comp.get()); });
    at (X + 7.35, [&] { closeWin (comp.get(), X + 7.35); });

    // ---- 8. the arrangement: copies, then less in some of them
    const double A = L + 60.0;
    clickButton (A + 0.2, [&] { return &viewPattern; }, 0.35);
    for (int k = 0; k < 3; ++k) clickButton (A + 1.0 + 0.4 * k, [&] { return button (orderList, "Dup"); }, k == 0 ? 0.5 : 0.2);
    clickButton (A + 2.5, [&] { return &viewLanes; }, 0.5);
    at (A + 2.55, [&] { laneView.refresh(); laneView.testFit(); laneView.filmLaneHeight (44); });
    mark (A + 2.8, "lanes", [&] { return place (&laneView); });
    {
        const int cuts[7][2] = { { 0, 0 }, { 0, 1 }, { 0, 4 }, { 0, 6 }, { 2, 0 }, { 2, 1 }, { 2, 4 } };   // slot, lane: the first part without kick, snare, bass and melody; the third without kick, snare and bass
        for (int k = 0; k < 7; ++k)   // (a click in another part makes the loop jump there: on the bar line; the bass goes out between two of its notes)
        {
            const double t = k < 4 ? A + 3.25 + 0.46 * k : A + 5.605 + 0.42 * (k - 4); const int si = cuts[k][0], li = cuts[k][1];
            click (t, [&, si, li] { const auto r = laneView.filmBlock (si, li); const auto o = place (&laneView).getPosition(); return juce::Point<double> (o.x + r.getCentreX(), o.y + r.getCentreY()); },
                   [&] { const auto e = mouseOn (&laneView, mouse, mouse, false); laneView.mouseDown (e); laneView.mouseUp (e); }, 0.3);
            at (t + 0.17, [&] { laneView.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)); });
            key (t + 0.17, "Del");
        }
    }

    // ---- 9. the song from the start
    const double P = L + 67.5;
    at (P - 0.02, [&] { const juce::ScopedLock sl (song.lock); const char* names[4] = { "Intro", "Drop", "Break", "Final" }; for (int k = 0; k < 4 && k < (int) song.order.size(); ++k) song.patterns[(size_t) song.order[(size_t) k]].name = names[k]; });
    key (P, "Ctrl+Enter"); at (P, [&] { orderList.onSelect (0); runCommand ("play.song"); orderList.refresh(); laneView.refresh(); });
    key (P + 2.2, "Ctrl+K"); at (P + 2.3, [&] { showPalette(); });
    mark (P + 2.6, "palette", [&] { return place (&palette); });
    auto titleBox = [&] () -> juce::TextEditor* { juce::TextEditor* e = nullptr; each (info, [&] (juce::Component& c) { if (e == nullptr) e = dynamic_cast<juce::TextEditor*> (&c); return e == nullptr; }); return e; };
    const juce::String word ("record");
    for (int k = 1; k <= word.length(); ++k) at (P + 2.9 + 0.11 * k, [&, k] { palette.testType (word.substring (0, k)); });
    at (P + 5.4, [&] { palette.close(); });
    click (P + 5.95, [&] { const auto r = place (titleBox()); return juce::Point<double> (r.getX() + 60.0, r.getCentreY()); }, [] {}, 0.4);
    const juce::String name ("My first song");
    for (int k = 1; k <= name.length(); ++k) at (P + 6.0 + 0.05 * k, [&, k] { if (auto* e = titleBox()) e->setText (name.substring (0, k), false); const juce::ScopedLock sl (song.lock); song.title = name.substring (0, k); });
    key (P + 6.95, "Ctrl+S");
    clickButton (P + 21.6, [&] { return &viewPattern; }, 0.5);
    // (the second part is shown as the picture of the Visual synth) then the export window
    std::unique_ptr<juce::AlertWindow> exp;
    key (P + 15.6, "Ctrl+E");
    at (P + 15.7, [&]
    {
        exp = std::make_unique<juce::AlertWindow> ("Export audio", "Choose the format and the quality.", juce::MessageBoxIconType::NoIcon);   // (the window of exportWav, taken off the desktop)
        exp->addComboBox ("fmt", { "WAV (lossless)", "MP3 (compressed)" }, "Format");
        exp->addComboBox ("bits", { "16-bit (dithered)", "24-bit", "32-bit float" }, "WAV bit depth");
        exp->addComboBox ("rate", { "44100 Hz", "48000 Hz", "88200 Hz", "96000 Hz" }, "Sample rate (MP3 uses 44.1 or 48 kHz)");
        exp->addComboBox ("kbps", { "128 kbps", "192 kbps", "256 kbps", "320 kbps" }, "MP3 bitrate");
        exp->getComboBoxComponent ("bits")->setSelectedItemIndex (1); exp->getComboBoxComponent ("rate")->setSelectedItemIndex (1); exp->getComboBoxComponent ("kbps")->setSelectedItemIndex (3);
        exp->addButton ("Export...", 1); exp->addButton ("Cancel", 0);
        exp->setLookAndFeel (&laf); exp->removeFromDesktop(); exp->setVisible (true); openWin (exp.get(), "", P + 15.7);
    });
    mark (P + 16.0, "export", [&] { return place (exp.get()); });
    click (P + 17.6, [&] { return place (exp->getComboBoxComponent ("fmt")).getCentre(); }, [&] { exp->getComboBoxComponent ("fmt")->setSelectedItemIndex (1); }, 0.7);
    clickButton (P + 20.0, [&] { return button (*exp, "Export..."); }, 0.6);
    at (P + 20.1, [&] { closeWin (exp.get(), P + 20.1); });

    juce::String beats;   // (the order and the row in the middle of every bar, to see that nothing has jumped out of time)
    for (double t = L + bar * 0.5; t < P + 30.0; t += bar) at (t, [&] { beats << engine.getOrderPos() << "/" << engine.getRow() << " "; });
    std::stable_sort (acts.begin(), acts.end(), [] (const Act& a, const Act& b) { return a.t < b.t; });

    // ---- the take
    const bool paint = to > from;
    const int W = juce::roundToInt (SW * scale) & ~1, H = juce::roundToInt (SH * scale) & ~1;
    VideoEncoder enc; juce::String err;
    if (paint)
    {
        grid.testImageScale (scale);
        const auto file = dir.getChildFile ("plate_" + juce::String (juce::roundToInt (from * 10.0)).paddedLeft ('0', 4) + ".mp4"); file.deleteFile();
        VideoEncoder::Options o; o.width = W; o.height = H; o.fps = fps; o.videoKbps = juce::jmax (12000, (int) (90000.0 * W * H / (3840.0 * 2160.0))); o.audio = false;
        if (! enc.open (file, o, err)) { log (err); juce::JUCEApplication::getInstance()->quit(); return; }
    }
    juce::Image img (juce::Image::ARGB, paint ? W : 8, paint ? H : 8, true, juce::SoftwareImageType()), tiny (juce::Image::ARGB, 32, 18, true, juce::SoftwareImageType());
    std::vector<juce::uint8> bgra ((size_t) img.getWidth() * (size_t) img.getHeight() * 4);
    juce::AudioBuffer<float> sound (2, (int) (total * sr) + 4800), pb (2, 200); sound.clear();
    juce::int64 pumped = 0; size_t next = 0; int pf = 0;
    const int frames = (int) (total * fps);
    auto tween = [] (double q) { q = juce::jlimit (0.0, 1.0, q); return q * q * q * (q * (q * 6.0 - 15.0) + 10.0); };
    for (int f = 0; f < frames; ++f)
    {
        const double t = (double) f / fps;
        if (paint && t >= to) break;
        // the sound and the actions up to this picture, the actions in step with the sound (blocks of 200 samples)
        const auto upTo = (juce::int64) (t * sr);
        while (pumped <= upTo)
        {
            now = (double) pumped / sr;
            if (m1 > m0 && now >= m0)
            {
                mouse = mFrom + (mTo - mFrom) * tween ((now - m0) / (m1 - m0));
                if (now >= m1) { mouse = mTo; m0 = m1 = -1.0; }
                if (dragging && (pumped % 800) == 0) dragging (mouse);
            }
            while (next < acts.size() && acts[next].t <= now) { auto fn = std::move (acts[next].f); ++next; if (fn) fn(); }
            pb.clear(); juce::AudioSourceChannelInfo inf (&pb, 0, 200); live.getNextAudioBlock (inf);
            for (int c = 0; c < 2; ++c) if (pumped + 200 <= sound.getNumSamples()) sound.copyFrom (c, (int) pumped, pb, c, 0, 200);
            pumped += 200;
        }
        if (lessonTurn && t >= lessonFrom) { lessonTurn (tween ((t - lessonFrom) / (lessonTo - lessonFrom))); if (t > lessonTo) lessonTurn = nullptr; }
        timerCallback(); grid.vblank();
        if (paint) for (auto& w : wins) if (w.c == &sampleView && t < w.t1 && t >= from - 1.0) { sampleView.testWave().pollNow(); sampleView.testPollCards(); }
        if (view == View::Pattern)   // (the grid learns from its painting which row is playing)
        { juce::Graphics g (tiny); g.addTransform (juce::AffineTransform::scale (32.0f / (float) SW)); g.setOrigin (getLocalPoint (&grid, juce::Point<int>())); grid.paint (g); }
        jMouse.add (std::round (mouse.x * 10.0) / 10.0); jMouse.add (std::round (mouse.y * 10.0) / 10.0); jMouse.add (down ? 1 : 0);
        if (! paint || t < from) continue;
        {
            juce::Graphics g (img); g.setImageResamplingQuality (juce::Graphics::highResamplingQuality); g.fillAll (cfg.theme().card);
            g.addTransform (juce::AffineTransform::scale (scale));
            paintEntireComponent (g, true);
            for (auto& w : wins)
            {
                if (t < w.t0 || t > w.t1 + 0.18) continue;
                const float a = (float) (tween ((t - w.t0) / 0.22) * (1.0 - tween ((t - w.t1) / 0.16)));
                if (a <= 0.004f) continue;
                juce::Graphics::ScopedSaveState ss (g);
                const bool bare = w.title.isEmpty(); const int th = bare ? 0 : kTitle;
                const juce::Rectangle<int> box (w.at.x, w.at.y - th, w.c->getWidth(), w.c->getHeight() + th);
                g.setColour (juce::Colours::black.withAlpha (0.45f * a)); g.fillRect (0, 0, SW, SH);
                const float z = 0.94f + 0.06f * a; g.addTransform (juce::AffineTransform::scale (z, z, (float) box.getCentreX(), (float) box.getCentreY()));
                for (int k = 10; k >= 1; --k) { g.setColour (juce::Colours::black.withAlpha (0.05f * a)); g.fillRoundedRectangle (box.toFloat().expanded (3.0f * (float) k).translated (0.0f, 10.0f), 10.0f + 3.0f * (float) k); }
                if (a < 0.996f) g.beginTransparencyLayer (a);
                juce::Path clip; clip.addRoundedRectangle (box.toFloat(), 9.0f);
                {
                    juce::Graphics::ScopedSaveState s2 (g); g.reduceClipRegion (clip);
                    if (! bare)
                    {
                        g.setColour (cfg.theme().panel.darker (0.35f)); g.fillRect (box.withHeight (th));
                        g.setColour (cfg.theme().text); g.setFont (uiFont (13.5f, true));
                        g.drawText (w.c == &sampleView && grid.currentInst < (int) song.instruments.size() ? "Synth  -  " + song.instruments[(size_t) grid.currentInst].name : w.title, box.withHeight (th).reduced (14, 0), juce::Justification::centredLeft);
                        const float cx = (float) box.getRight() - 18.0f, cy = (float) box.getY() + 15.0f; g.drawLine (cx - 4.5f, cy - 4.5f, cx + 4.5f, cy + 4.5f, 1.3f); g.drawLine (cx - 4.5f, cy + 4.5f, cx + 4.5f, cy - 4.5f, 1.3f);
                    }
                    g.setOrigin (w.at); g.reduceClipRegion (w.c->getLocalBounds()); w.c->paintEntireComponent (g, true);
                }
                g.setColour (cfg.theme().border.brighter (0.3f)); g.strokePath (clip, juce::PathStrokeType (1.0f));
                if (a < 0.996f) g.endTransparencyLayer();
            }
        }
        juce::Image::BitmapData bd (img, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < H; ++y) { auto* dst = bgra.data() + (size_t) (H - 1 - y) * (size_t) W * 4; std::memcpy (dst, bd.getLinePointer (y), (size_t) W * 4); for (int x = 0; x < W; ++x) dst[x * 4 + 3] = 255; }
        if (! enc.writeFrame (bgra.data(), pf++)) { log ("frame " + juce::String (f)); break; }
        if (pf % 600 == 0) log (juce::String (from, 1) + ": " + juce::String (t, 1) + " s");
    }
    engine.stop(); live.audition.stop(); sampleView.setLookAndFeel (nullptr); lessonTurn = nullptr;
    for (juce::Component* c : std::initializer_list<juce::Component*> { beat.get(), roll.get(), fx.get(), comp.get(), exp.get() }) if (c != nullptr) c->setLookAndFeel (nullptr);
    if (paint) { if (! enc.close (err)) log (err); log ("painted " + juce::String (from, 1) + " to " + juce::String (to, 1)); juce::JUCEApplication::getInstance()->quit(); return; }

    {   // the sound, and the list of what happened
        const auto wavFile = dir.getChildFile ("take.wav"); wavFile.deleteFile();
        juce::WavAudioFormat wav;
        if (auto os = wavFile.createOutputStream()) if (std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.release(), sr, 2, 24, {}, 0)); w != nullptr) w->writeFromAudioSampleBuffer (sound, 0, sound.getNumSamples());
        auto* o = new juce::DynamicObject(); o->setProperty ("fps", fps); o->setProperty ("clicks", jClicks); o->setProperty ("keys", jKeys); o->setProperty ("rects", jRects); o->setProperty ("mouse", jMouse);
        dir.getChildFile ("lesson.json").replaceWithText (juce::JSON::toString (juce::var (o), true));
        writeSong (dir.getChildFile ("song.tkr"));
        juce::String s; for (int t = 0; t < juce::jmin (12, song.numTracks); ++t) { int n = 0; for (auto& p : song.patterns) for (int r = 0; r < p.numRows; ++r) n += p.at (r, t).note >= 0 ? 1 : 0; s << song.tracks[t].name << " " << n << "  "; }
        for (auto& in : song.instruments) s << "| " << in.name << " ";
        log ("bars: " + beats);
        log ("take: peak " + juce::String (sound.getMagnitude (0, sound.getNumSamples()), 3) + ", notes " + s + ", acts " + juce::String ((int) next) + "/" + juce::String ((int) acts.size()));
    }

    // ---- the Visual synth over the finished song
    auto looks = std::make_shared<std::vector<int>>();
    for (const auto& n : juce::StringArray::fromTokens (arg ("--lesson-vj"), ",", "")) if (n.isNotEmpty() && n != "none") looks->push_back (n.getIntValue());
    if (looks->empty()) { juce::JUCEApplication::getInstance()->quit(); return; }
    auto& vs = visualSynth(); vs.showWindow (false);
    const int offX = juce::Desktop::getInstance().getDisplays().getTotalBounds (true).getRight() + 200;
    if (auto* win = vs.getWindow()) win->setBounds (offX, 40, 1500, 900);
    vs.showExport (false); auto* ex = vs.getExport();
    if (ex == nullptr) { log ("no export window"); juce::JUCEApplication::getInstance()->quit(); return; }
    ex->setBounds (offX, 60, 1240, 760);
    auto chain = std::make_shared<std::function<void (int)>>(); std::weak_ptr<std::function<void (int)>> weak = chain;
    *chain = [this, ex, dir, looks, weak] (int k)
    {
        auto self = weak.lock();
        if (k >= (int) looks->size() || self == nullptr)
        {
            dir.getChildFile ("lesson.txt").appendText ("looks done\n");
            juce::Timer::callAfterDelay (800, [this] { visuals.reset(); juce::JUCEApplication::getInstance()->quit(); });
            return;
        }
        {
            const juce::ScopedLock sl (song.lock);
            song.visualRig = {}; song.visualRig.mode = 0; song.visualRig.text = {};
            auto v = visPreset ((*looks)[(size_t) k]); v.set (vpQuality, 2.0f); v.set (vpAuto, 0.0f); v.set (vpFlash, 0.0f); song.visual = v;
        }
        auto s = ex->getSettings(); s.format = 0; s.fps = 60; s.quality = 2; s.part = 0; s.sound = false; s.text = {}; s.width = 1920; s.height = 1080; s.file = dir.getChildFile ("vj_" + juce::String ((*looks)[(size_t) k]) + ".mp4");
        ex->setSettings (s);
        juce::Timer::callAfterDelay (k == 0 ? 3000 : 500, [ex, dir, self, k]
        {
            ex->startExport ([dir, self, k] (bool ok, juce::String say) { dir.getChildFile ("lesson.txt").appendText ("look " + juce::String (ok ? "ok " : "FAILED ") + say + "\n"); juce::Timer::callAfterDelay (300, [self, k] { (*self) (k + 1); }); });
        });
    };
    promoChain = chain; (*chain) (0);
}

// the filter cutoff of a synth in the automation view, as the menu of the dial does it
void MainComponent::lessonCutoff (int inst, float norm)
{
    showView (View::Auto); autoView.refresh();
    if (inst < 0 || inst >= (int) song.instruments.size()) return;
    const bool va = song.instruments[(size_t) inst].engine == 4; const int n = va ? (int) vaKeys().size() : (int) synKeys().size();
    for (int k = 0; k < n; ++k)
    {
        ParamDef pd {}; juce::String label; const int id = synAutoParamId (inst, va, k, -1);
        if (describeAny (song, engine, kInstrumentTrack, id, pd, label) && label.containsIgnoreCase ("cutoff") && ! label.containsIgnoreCase ("2")) { autoView.showParam (kInstrumentTrack, id, norm); return; }
    }
}
