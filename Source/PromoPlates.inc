// PromoPlates.inc - included at the end of MainComponent.cpp after PromoMaker.inc (dev only)
// `--shot-plates <dir> --plates-stems <folder of the song's stems>`: the raw material of the second promotional film (promo2/film.py puts it together):
//   * plate_<name>.mp4: one screen of the app each, painted off the screen at two times its size, 30 frames, while the engine plays without a sound card
//   * theme_<n>.png: the app in every colour theme
//   * vj_<name>.mp4: looks of the Visual synth over the whole song, each one hearing the stems named for it
// --plates-only a,b,c: only those plates; --plates-vj a,b,c: only those looks (none: no looks at all). plates.txt is the log.

namespace plates
{
struct Look { const char* name; int preset; std::vector<std::pair<int, float>> set; std::vector<std::array<float, 3>> fx; const char* stems; };
inline std::vector<Look> looks()
{
    // preset -1: from the defaults; fx: type, amount, on the beat; stems: the numbers the files start with ("*" = the whole song)
    return {
        { "galaxy",    27, { { vpPalette, 10 }, { vpSat, 1.3f }, { vpGlow, 0.7f }, { vpStreaks, 0.4f }, { vpStreakShape, 2 } }, {}, "75890" },
        { "nebula",    -1, { { vpScene, 37 }, { vpPalette, 10 }, { vpSat, 1.4f }, { vpGlow, 0.6f }, { vpDust, 0.5f }, { vpTrails, 0.2f }, { vpEchoZoom, 0 } }, {}, "789" },
        { "horizon",    6, { { vpPalette, 10 }, { vpSat, 1.3f }, { vpSpeed, 1.5f } }, {}, "*" },
        { "warp",       5, { { vpPalette, 10 }, { vpSpeed, 2.2f }, { vpSat, 1.3f } }, {}, "23" },
        { "temple",    23, { { vpPalette, 1 }, { vpSpeed, 1.8f }, { vpSat, 1.3f }, { vpGlow, 0.5f } }, {}, "*" },
        { "bulb",      22, { { vpPalette, 7 }, { vpSat, 1.35f }, { vpGlow, 0.6f }, { vpRays, 0.3f } }, {}, "*" },
        { "city",      24, { { vpPalette, 10 }, { vpSat, 1.35f }, { vpSpeed, 1.6f } }, {}, "*" },
        { "cave",      25, { { vpPalette, 5 }, { vpSat, 1.3f }, { vpSpeed, 1.8f }, { vpGlow, 0.6f } }, {}, "*" },
        { "mercury",   26, { { vpPalette, 11 }, { vpSat, 1.4f }, { vpSpeed, 1.3f } }, {}, "37" },
        { "kaleido",   -1, { { vpScene, 23 }, { vpPalette, 11 }, { vpSat, 1.4f }, { vpSpeed, 1.5f }, { vpGlow, 0.5f }, { vpSpin, 0.2f }, { vpTrails, 0.3f } }, {}, "*" },
        { "mandala",   13, { { vpPalette, 7 }, { vpSat, 1.4f }, { vpSpeed, 1.4f }, { vpKaleido, 12 } }, {}, "*" },
        { "tunnel",     0, { { vpPalette, 1 }, { vpSat, 1.4f }, { vpSpeed, 2.2f }, { vpTwist, 0.5f }, { vpGlow, 0.6f }, { vpMist, 0 } }, {}, "23" },
        { "lightning", -1, { { vpScene, 31 }, { vpPalette, 6 }, { vpSat, 1.3f }, { vpGlow, 0.7f }, { vpTrails, 0.45f }, { vpBright, 1.3f } }, {}, "2" },
        { "fireworks", -1, { { vpScene, 25 }, { vpPalette, 11 }, { vpSat, 1.4f }, { vpGlow, 0.7f }, { vpTrails, 0.7f }, { vpSpeed, 1.6f } }, {}, "2" },
        { "blob",      -1, { { vpScene, 28 }, { vpPalette, 7 }, { vpSat, 1.4f }, { vpGlow, 0.6f }, { vpReact, 1.8f }, { vpTrails, 0.2f }, { vpRays, 0.4f } }, {}, "3" },
        { "wire",      -1, { { vpScene, 38 }, { vpPalette, 10 }, { vpSat, 1.4f }, { vpGlow, 0.7f }, { vpSpeed, 1.8f }, { vpTrails, 0.2f }, { vpReact, 1.6f } }, {}, "37" },
        { "circuit",   -1, { { vpScene, 40 }, { vpPalette, 0 }, { vpSat, 1.4f }, { vpGlow, 0.7f }, { vpSpeed, 1.6f }, { vpTrails, 0.25f } }, {}, "*" },
        { "dna",       -1, { { vpScene, 41 }, { vpPalette, 1 }, { vpSat, 1.4f }, { vpGlow, 0.7f }, { vpSpeed, 1.6f }, { vpTrails, 0.3f } }, {}, "*" },
        { "truchet",   -1, { { vpScene, 29 }, { vpPalette, 7 }, { vpSat, 1.4f }, { vpGlow, 0.5f }, { vpSpeed, 1.5f }, { vpFisheye, 0.5f } }, {}, "*" },
        { "fire",      16, { { vpScene, 32 }, { vpPalette, 2 }, { vpSat, 1.3f }, { vpGlow, 0.6f } }, {}, "*" },
        { "ink",       28, { { vpPalette, 10 }, { vpSat, 1.5f }, { vpSpeed, 1.6f }, { vpGlow, 0.4f } }, {}, "*" },
        { "ridge",     -1, { { vpScene, 24 }, { vpPalette, 8 }, { vpGlow, 0.6f }, { vpReact, 1.8f }, { vpTrails, 0.15f } }, {}, "789" },
        { "corrupt",   17, { { vpScene, 15 }, { vpPalette, 1 }, { vpSat, 1.4f } }, {}, "*" },
        { "planet",    24, { { vpPalette, 4 }, { vpSat, 1.4f }, { vpSpeed, 1.4f } }, { { 51, 0.9f, 0.0f } }, "*" },
        { "droste",    22, { { vpPalette, 11 }, { vpSat, 1.4f } }, { { 50, 0.8f, 0.0f } }, "*" },
        { "led",       -1, { { vpScene, 7 }, { vpPalette, 11 }, { vpSat, 1.5f }, { vpSpeed, 1.5f } }, { { 54, 0.8f, 0.0f } }, "*" },
        { "glyph",     -1, { { vpScene, 16 }, { vpPalette, 0 }, { vpSat, 1.4f }, { vpSpeed, 1.6f } }, { { 32, 0.85f, 0.1f } }, "*" },
        { "glass",     -1, { { vpScene, 18 }, { vpPalette, 4 }, { vpSat, 1.4f } }, { { 39, 0.8f, 0.0f } }, "*" },
        { "thermal",   -1, { { vpScene, 28 }, { vpPalette, 2 }, { vpReact, 1.8f } }, { { 34, 0.95f, 0.0f } }, "3" },
        { "riso",      -1, { { vpScene, 10 }, { vpPalette, 7 }, { vpSat, 1.3f }, { vpSpeed, 1.5f } }, { { 18, 0.8f, 0.0f } }, "*" },
        { "smoke",     31, { { vpPalette, 10 }, { vpSat, 1.4f } }, {}, "78" },
        { "orbs",       8, { { vpPalette, 10 }, { vpSat, 1.4f }, { vpSpeed, 1.2f }, { vpGlow, 0.7f } }, {}, "3" },
    };
}

// the stems: file name's first digit -> two channels at 48 kHz (empty when it cannot be read)
struct Stem { std::vector<float> l, r; };
inline std::map<char, Stem> readStems (const juce::File& dir, const std::function<void (const juce::String&)>& log)
{
    std::map<char, Stem> out;
    for (const auto& f : dir.findChildFiles (juce::File::findFiles, false, "*.mp3"))
    {
        PromoMusic m; juce::String err;
        if (! juce::CharacterFunctions::isDigit (f.getFileName()[0])) continue;
        if (! m.load (f, err)) { log ("stem " + f.getFileName() + ": " + err); continue; }
        Stem s; s.l = std::move (m.l); s.r = std::move (m.r);
        out[(char) f.getFileName()[0]] = std::move (s);
    }
    log ("stems: " + juce::String ((int) out.size()));
    return out;
}
// some of them together, as loud as the whole song is
inline Stem mix (const std::map<char, Stem>& all, const char* which, size_t from, size_t count)
{
    Stem m; m.l.assign (count, 0.0f); m.r.assign (count, 0.0f);
    const juce::String w (which);
    for (const auto& s : all)
        if (w == "*" || w.containsChar (s.first))
            for (size_t i = 0; i < count && from + i < s.second.l.size(); ++i) { m.l[i] += s.second.l[from + i]; m.r[i] += s.second.r[from + i]; }
    float pk = 1.0e-6f;
    for (size_t i = 0; i < count; ++i) pk = juce::jmax (pk, std::abs (m.l[i]), std::abs (m.r[i]));
    for (size_t i = 0; i < count; ++i) { m.l[i] *= 0.85f / pk; m.r[i] *= 0.85f / pk; }
    return m;
}
inline void sliders (juce::Component& c, std::vector<juce::Slider*>& out)
{
    for (auto* k : c.getChildren()) { if (auto* s = dynamic_cast<juce::Slider*> (k); s != nullptr && s->isVisible()) out.push_back (s); sliders (*k, out); }
}
} // namespace plates

void MainComponent::makePlates (const juce::File& dir)
{
    using namespace plates;
    dir.createDirectory();
    const auto logFile = dir.getChildFile ("plates.txt");
    std::function<void (const juce::String&)> log = [logFile] (const juce::String& s) { logFile.appendText (s + "\n"); };
    const auto args = juce::JUCEApplication::getCommandLineParameterArray();
    auto arg = [&] (const char* name) { const int i = args.indexOf (name); return i >= 0 && i + 1 < args.size() ? args[i + 1].unquoted().trim() : juce::String(); };
    log ("plates " + juce::String (JUCE_APPLICATION_VERSION_STRING));
    const auto only = juce::StringArray::fromTokens (arg ("--plates-only"), ",", "");
    const bool some = args.contains ("--plates-only");
    auto stems = std::make_shared<std::map<char, Stem>> (readStems (juce::File (arg ("--plates-stems")), log));
    static constexpr double sr = 48000.0, bpm = 150.0, beat = 60.0 / bpm, stemLag = 0.023;   // (how much later the stems start than the song)
    // --plates-song 3: "Bitcrushed Victory" (the third film) instead of "Rolling Bass Drive": its first downbeat, where its loud bars are, which of its stems stand for the numbers below
    // --plates-slow f: the plates last f times as long and everything on them moves f times as slow; --plates-calm f: the speed of the looks
    const bool song3 = arg ("--plates-song") == "3";
    const double start0 = song3 ? 0.42 : 0.167;
    const double slow = arg ("--plates-slow").isNotEmpty() ? arg ("--plates-slow").getDoubleValue() : 1.0;
    const float calm = arg ("--plates-calm").isNotEmpty() ? arg ("--plates-calm").getFloatValue() : 1.0f;
    if (song3) { auto in = std::make_shared<std::map<char, Stem>>(); const char* from = "0012334568"; for (int d = 0; d < 10; ++d) if (d != 1 && d != 4) if (auto it = stems->find (from[d]); it != stems->end()) (*in)[(char) ('0' + d)] = it->second; stems = in; }
    const int barBig = song3 ? 44 : 11, barChop = song3 ? 46 : 13, barKeys = song3 ? 56 : 4;
    constexpr int fps = 60;

    auto theme = [this] (const char* n) { Config::get().scheme = n; Config::get().patternBg = 0; Config::get().chordColour = 0; applyConfig(); synfx::refreshSkin(); sampleView.refresh(); };   // (in memory only)
    Config::get().smoothScroll = true; grid.smooth = true;
    const auto demoName = arg ("--plates-demo");
    loadDemo (demoName.isNotEmpty() ? demoName.getIntValue() : 2);
    { const juce::ScopedLock sl (song.lock); song.bpm = (decltype (song.bpm)) bpm; }
    log ("order of " + juce::String ((int) song.order.size()) + ", tracks " + juce::String (song.numTracks));
    deviceManager.removeAudioCallback (&diag);
    deviceManager.removeAudioCallback (&player);

    // ---- the engine without a sound card
    juce::int64 pumped = 0;
    juce::AudioBuffer<float> pb (2, 512);
    auto pumpTo = [&] (double t) { const auto want = (juce::int64) (t * sr); while (pumped < want) { pb.clear(); juce::AudioSourceChannelInfo inf (&pb, 0, 512); engine.getNextAudioBlock (inf); pumped += 512; } };
    auto restart = [&] (int order) { engine.stop(); engine.prepareToPlay (512, sr); pumped = 0; if (order >= 0) engine.play (juce::jmin (order, (int) song.order.size() - 1), 0); };

    // ---- one plate: `prepare (t)` before each picture, then the component is painted at `scale`
    auto record = [&] (const juce::String& name, double secs, juce::Component& c, float scale, const std::function<void (double)>& prepare)
    {
        secs *= slow;
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        prepare (0.0);
        const int W = juce::roundToInt ((float) c.getWidth() * scale) & ~1, H = juce::roundToInt ((float) c.getHeight() * scale) & ~1;
        const auto file = dir.getChildFile ("plate_" + name + ".mp4");
        file.deleteFile();
        VideoEncoder enc; VideoEncoder::Options o; o.width = W; o.height = H; o.fps = fps; o.videoKbps = 50000; o.audio = false;
        juce::String err;
        if (! enc.open (file, o, err)) { log (name + ": " + err); return; }
        juce::Image img (juce::Image::ARGB, W, H, true, juce::SoftwareImageType());
        std::vector<juce::uint8> bgra ((size_t) W * (size_t) H * 4);
        const int frames = juce::roundToInt (secs * fps);
        for (int f = 0; f < frames; ++f)
        {
            const double t = (double) f / fps;
            if (f > 0) { pumpTo (t); prepare (t); }
            { juce::Graphics g (img); g.setImageResamplingQuality (juce::Graphics::highResamplingQuality); g.fillAll (Config::get().theme().card); g.addTransform (juce::AffineTransform::scale (scale)); c.paintEntireComponent (g, true); }
            juce::Image::BitmapData bd (img, juce::Image::BitmapData::readOnly);
            for (int y = 0; y < H; ++y)
            {
                auto* dst = bgra.data() + (size_t) (H - 1 - y) * (size_t) W * 4;
                std::memcpy (dst, bd.getLinePointer (y), (size_t) W * 4);
                for (int x = 0; x < W; ++x) dst[x * 4 + 3] = 255;
            }
            if (! enc.writeFrame (bgra.data(), f)) { log (name + ": frame " + juce::String (f)); break; }
        }
        if (! enc.close (err)) log (name + ": " + err);
        log ("plate " + name + ": " + juce::String (W) + " x " + juce::String (H) + ", " + juce::String (frames) + " frames, " + juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, 1) + " s");
    };
    auto want = [&] (const char* n) { return ! some || only.contains (n); };
    auto swing = [&] (double t, double beats) { return 0.5f - 0.5f * (float) std::cos (juce::MathConstants<double>::twoPi * t / (beats * beat * slow)); };

    // ---- the main window's views
    auto sizeMain = [this] { if (auto* w = getTopLevelComponent()) w->setSize (1440, 810 + 31); setSize (1440, 810); resized(); };
    theme ("Prism");
    sizeMain();
    auto mainView = [&] (const char* name, View v, double secs, int order, const std::function<void (double)>& more)
    {
        if (! want (name)) return;
        restart (order);
        orderList.onSelect (order);
        showView (v); resized();
        record (name, secs, *this, 1.7778f, [&] (double t) { if (more) more (t); timerCallback(); });
        engine.stop();
    };
    mainView ("pattern", View::Pattern, 6.4, 4, {});
    mainView ("lanes", View::Lanes, 4.8, 4, [&] (double t) { if (t <= 0.0) laneView.refresh(); });
    mainView ("session", View::Session, 4.8, 4, [&] (double t) { if (t <= 0.0) sessionView.refresh(); });
    mainView ("mixer", View::Mixer, 4.8, 4, [&] (double t) { if (t <= 0.0) mixer.refresh(); });
    {
        int at = 0, ap = 0; bool found = false;
        for (int t = 0; t < song.numTracks && ! found; ++t) for (int s = 0; s < kNumFxSlots && ! found; ++s) if (slotRef (song, t, s).type == 1) { at = t; ap = fxParamId (s, 1); found = true; }
        mainView ("auto", View::Auto, 4.8, 4, [&] (double t)
        {
            if (t <= 0.0) { autoView.refresh(); autoView.showParam (at, ap, 0.5f); }
            if (auto* pat = grid.pat())
            {
                const juce::ScopedLock sl (song.lock);
                for (auto& l : pat->lanes)
                    if (l.track == at && l.param == ap)
                    {
                        const int rows = juce::jmax (1, pat->numRows);
                        const float upto = (float) rows * (float) juce::jmin (1.0, t / (2.6 * slow));
                        l.points.clear();
                        for (int r = 0; r <= rows && (float) r <= upto; r += 2) l.points.push_back ({ (float) r, 0.5f + 0.4f * std::sin ((float) r * 0.19f) * (0.6f + 0.4f * std::cos ((float) r * 0.043f)), 0.0f });
                    }
            }
            autoView.patternChanged();
        });
    }
    if (want ("roll"))
    {
        restart (4);
        { const juce::ScopedLock sl (song.lock); song.scaleRoot = 9; song.scaleType = 1; }
        { PianoRoll p (song, engine, grid, song.leaderOf (8)); p.setLookAndFeel (&laf); p.setSize (1280, 720); p.resized(); record ("roll", 4.8, p, 2.0f, [&] (double) { timerCallback(); }); p.setLookAndFeel (nullptr); }
        { const juce::ScopedLock sl (song.lock); song.scaleType = -1; song.scaleRoot = 0; }
        engine.stop();
    }
    if (want ("beat"))   // the beat generator, its dials going to new places on every beat
    {
        BeatDialog p (song, grid); p.setLookAndFeel (&laf); p.resized();
        std::vector<juce::Slider*> sl; sliders (p, sl);
        auto target = [] (int s, int k) { juce::Random r ((juce::int64) s * 977 + k * 131 + 5); r.nextInt(); return 0.1 + 0.85 * r.nextDouble(); };
        restart (-1);
        record ("beat", 3.2, p, 2.0f, [&] (double t)
        {
            const int k = (int) (t / (beat * slow)); const double x = juce::jmin (1.0, (t / (beat * slow) - k) * 2.5), e = 1.0 - (1.0 - x) * (1.0 - x) * (1.0 - x);
            for (int i = 0; i < (int) sl.size(); ++i)
            { const double v = target (i, k) + (target (i, k + 1) - target (i, k)) * e; sl[(size_t) i]->setValue (sl[(size_t) i]->proportionOfLengthToValue (v), juce::dontSendNotification); }
        });
        p.setLookAndFeel (nullptr);
    }

    // ---- the synths (an instrument of its own, a note held)
    int pi = -1;
    { const juce::ScopedLock sl (song.lock); Instrument in = layerDefaultSound (1); in.type = Instrument::Synth; in.name = "Promo"; song.instruments.push_back (in); pi = (int) song.instruments.size() - 1; }
    auto setSound = [&] (const Instrument& s, const juce::String& name)
    {
        { const juce::ScopedLock sl (song.lock); auto& in = song.instruments[(size_t) pi]; in = s; in.type = Instrument::Synth; in.name = name; }
        sampleView.setInstrument (pi); sampleView.showAdvancedSynth(); sampleView.setStage (0); sampleView.setStageTab (0);
    };
    auto viewFrame = [&] (bool refresh) { if (refresh) sampleView.refresh(); sampleView.testWave().pollNow(); sampleView.testPollCards(); sampleView.resized(); };
    auto synth = [&] (const char* name, const char* scheme, double secs, const Instrument& s, int note, const std::function<void (Instrument&, double)>& turn, const std::function<void()>& after = {})
    {
        if (! want (name)) return;
        theme (scheme);
        restart (-1);
        sampleView.setLookAndFeel (&laf);
        sampleView.setBounds (0, 0, 1400, 800);
        setSound (s, juce::String (name).substring (0, 1).toUpperCase() + juce::String (name).substring (1));
        if (after) after();
        engine.previewNote (0, pi, note, 0.8f);
        int lastBar = 0;
        record (name, secs, sampleView, 1.8f, [&] (double t)
        {
            const int b = (int) (t / (2.0 * beat));
            if (b != lastBar) { lastBar = b; const int steps[4] = { 0, 3, 7, -2 }; engine.previewOff (0, note); engine.previewNote (0, pi, note + steps[b % 4], 0.8f); }
            if (turn) { const juce::ScopedLock sl (song.lock); turn (song.instruments[(size_t) pi], t); }
            viewFrame (true);
        });
        engine.stop();
        sampleView.setLookAndFeel (nullptr);
    };
    synth ("classic", "Prism", 3.2, layerDefaultSound (0), 45, [&] (Instrument& in, double t) { in.filtType = Instrument::LowPass; in.cutoff = 250.0f * std::pow (32.0f, swing (t, 4.0)); in.reso = 0.6f; in.uniVoices = 5; });
    synth ("wavetable", "Prism", 3.2, layerDefaultSound (1), 45, [&] (Instrument& in, double t) { in.wtPos = swing (t, 4.0); });
    synth ("granular", "Aurora", 4.8, layerDefaultSound (2), 52, [&] (Instrument& in, double t) { in.grPos = 0.08f + 0.84f * swing (t, 8.0); });
    synth ("additive", "Prism", 3.2, layerDefaultSound (3), 45, [&] (Instrument& in, double t) { in.adBright = 0.1f + 0.9f * swing (t, 4.0); });
    { Instrument va = layerDefaultSound (4); vaApplyPreset (va, vaFindPreset ("Sync Bass")); synth ("analog", "Prism", 3.2, va, 40, {}); }
    { Instrument v = layerDefaultSound (7); v.vwMotion = 0;
      synth ("vowel", "Eclipse", 3.2, v, 52, [&] (Instrument& in, double t) { in.vwMorph = swing (t, 2.0); });
      synth ("mouth", "Eclipse", 4.8, v, 52, [&] (Instrument& in, double t) { in.vwMorph = swing (t, 2.0); }, [&] { sampleView.setStageTab (1); }); }
    { Instrument st = layerDefaultSound (1); st.type = Instrument::Synth; layers::add (st, layerDefaultSound (2)); layers::add (st, layerDefaultSound (7));
      synth ("layers", "Prism", 3.2, st, 50, {}, [&] { sampleView.setStageTab (0); }); }
    { Instrument md = layerDefaultSound (1); md.type = Instrument::Synth; fillModExample (md);
      synth ("mod", "Prism", 3.2, md, 50, {}, [&] { sampleView.setStage (1); }); }

    // ---- effects, one panel each, two dials turning
    theme ("Prism");
    for (int type : { 1, 2, 3, 5, 6, 9 })
    {
        const auto name = "fx" + juce::String (type);
        if (! want (name.toRawUTF8())) continue;
        const auto& def = effectDef (type);
        float val[kMaxFxParams] {};
        for (int k = 0; k < def.numParams; ++k) val[k] = def.params[k].def;
        FxPanel p (type);
        p.get = [&val] (int k) { return val[juce::jlimit (0, kMaxFxParams - 1, k)]; };
        p.set = [&val] (int k, float v) { val[juce::jlimit (0, kMaxFxParams - 1, k)] = v; };
        p.bpm = [] { return 150.0f; };
        p.setLookAndFeel (&laf); p.refresh();
        restart (-1);
        record (name, 3.2, p, 2.0f, [&] (double t)
        {
            const float x = swing (t, 2.0), y = swing (t + 0.3, 4.0);
            if (type == 1) { val[1] = 150.0f * std::pow (80.0f, x); val[2] = 4.0f; }
            else if (type == 5) { val[0] = 0.15f + 0.8f * x; }
            else if (type == 9) { val[2] = 200.0f + 3000.0f * x; val[1] = 0.9f; }
            else for (int k = 0; k < juce::jmin (3, def.numParams); ++k) val[k] = normToValue (def.params[k], 0.2f + 0.6f * (k == 1 ? y : x));
            p.refresh();
        });
        p.setLookAndFeel (nullptr);
    }

    // ---- the audio editor, with parts of the song's own stems
    theme ("Aurora");
    auto cut = [&] (char stem, double songFrom, double secs)   // (songFrom: seconds in the song)
    {
        juce::AudioBuffer<float> b;
        const auto it = stems->find (stem);
        if (it == stems->end()) return b;
        const auto a = (size_t) ((songFrom + stemLag) * sr), n = (size_t) (secs * sr);
        if (a + n > it->second.l.size()) return b;
        b.setSize (2, (int) n);
        b.copyFrom (0, 0, it->second.l.data() + a, (int) n); b.copyFrom (1, 0, it->second.r.data() + a, (int) n);
        const float pk = b.getMagnitude (0, (int) n);
        if (pk > 1.0e-5f) b.applyGain (0.95f / pk);
        return b;
    };
    auto at = [&] (int barNo) { return start0 + (double) barNo * 4.0 * beat; };
    auto sampler = [&] (const juce::AudioBuffer<float>& b, const juce::String& name)
    {
        { const juce::ScopedLock sl (song.lock); Instrument in; in.type = Instrument::Sampler; in.name = name; in.sample = b; in.sampleRate = sr; in.sampleBpm = (float) bpm; song.instruments[(size_t) pi] = std::move (in); }
        sampleView.setInstrument (pi);
    };
    auto audio = [&] (const char* name, int screen, double secs, const juce::AudioBuffer<float>& b, const juce::String& title, const std::function<void()>& first, const std::function<void (double)>& each)
    {
        if (! want (name) || b.getNumSamples() == 0) { if (want (name)) log (juce::String (name) + ": no sound"); return; }
        restart (-1);
        sampler (b, title);
        sampleView.setLookAndFeel (&laf);
        sampleView.setBounds (0, 0, 1280, 760);
        sampleView.showScreen (screen); sampleView.resized();
        if (first) first();
        record (name, secs, sampleView, 2.0f, [&] (double t) { if (each) each (t); viewFrame (true); });
        engine.stop();
        sampleView.setLookAndFeel (nullptr);
    };
    const int bars4 = (int) (16.0 * beat * sr);
    audio ("edit", 0, 4.8, cut ('2', at (barBig), 16.0 * beat), "Drums", [&] { engine.previewNote (0, pi, 60, 0.9f); }, [&] (double t)
    {   // a selection grows over the second bar, then the view goes in on it
        auto& w = sampleView.testWave();
        const double q = juce::jlimit (0.0, 1.0, (t / slow - 0.4) / 1.0), z = juce::jlimit (0.0, 1.0, (t / slow - 1.6) / 1.2), e = z * z * (3.0 - 2.0 * z);
        if (q > 0.0) w.selectRange (bars4 / 4, bars4 / 4 + (int) (q * bars4 / 4) + 1);
        w.setViewRange (e * bars4 * 0.2, bars4 * (1.0 - 0.65 * e));
    });
    audio ("loop", 1, 3.2, cut ('3', at (barBig), 8.0 * beat), "Bass", [&]
    {
        auto& in = song.instruments[(size_t) pi]; in.loopStart = (int) (2.0 * beat * sr); in.loopEnd = (int) (6.0 * beat * sr); in.loopXfade = 40.0f; in.loopInRel = true;
        sampleView.setInstrument (pi); engine.previewNote (0, pi, 60, 0.9f);
    }, [&] (double t)
    {
        const juce::ScopedLock sl (song.lock); auto& in = song.instruments[(size_t) pi];
        in.loopStart = (int) ((1.0 + 1.5 * swing (t, 8.0)) * beat * sr); in.loopEnd = (int) ((7.0 - 1.5 * swing (t, 8.0)) * beat * sr);
    });
    audio ("envelope", 2, 3.2, cut ('3', at (barBig + 1), 8.0 * beat), "Bass", [&] { engine.previewNote (0, pi, 60, 0.9f); }, [&] (double t)
    {
        const juce::ScopedLock sl (song.lock); auto& in = song.instruments[(size_t) pi];
        in.attack = 0.01f + 0.25f * swing (t, 4.0); in.decay = 0.3f; in.sustain = 0.35f + 0.5f * swing (t + 0.4, 4.0); in.release = 0.2f + 0.5f * swing (t, 4.0);
    });
    {
        int lit = -1, count = 0;
        audio ("slices", 3, 6.4, cut ('2', at (barChop), 8.0 * beat), "Drums", [&]
        {
            sampleView.testSlice (2, 2, -1.0f, 0.0);   // on the grid
            count = juce::jmax (1, sampleView.testPadCount());
            log ("slices: " + juce::String ((int) song.instruments[(size_t) pi].slices.size()) + ", pads " + juce::String (count));
        }, [&] (double t)
        {
            const int order[16] = { 0, 1, 4, 3, 8, 5, 2, 7, 12, 9, 6, 13, 10, 3, 14, 15 };
            const int k = order[(int) (t / (0.5 * beat * slow)) % 16] % count;
            if (k != lit) { if (lit >= 0) engine.previewOff (0, 60 + lit); lit = k; engine.previewNote (0, pi, 60 + k, 0.9f); sampleView.testLitSlice (k); }
        });
    }
    if (want ("pitch"))   // the pitch editor, on the keyboard's line: its notes go to their places one after the other
    {
        const auto b = cut (song3 ? '0' : '5', at (song3 ? 62 : barKeys), (song3 ? 12.0 : 8.0) * beat);
        juce::String msg;
        std::vector<PedNote> found;
        if (b.getNumSamples() > 0) found = ped::detect (b, sr, 0.5f, 1, msg);
        log ("pitch editor: " + juce::String ((int) found.size()) + " notes (" + msg + ")");
        if (found.size() < 5)   // (too few to show: a sung line made for the pictures of the manual)
        {
            std::vector<FtVoiceNote> seq; for (int n : { 65, 63, 60, 67, 58, 63, 65, 68 }) seq.push_back ({ (double) n, 0.45, 0.05 });
            const auto take = ftRealVoice (seq, 44100.0, 5, 12.0);
            found = ped::detect (take, 44100.0, 0.5f, 1, msg);
        }
        double len = 0.1; for (auto& n : found) len = juce::jmax (len, n.t1);
        PitchEditPanel p (song, engine, 0, 0, 0, {});
        p.setLookAndFeel (&laf);
        restart (-1);
        record ("pitch", 4.8, p, 2.0f, [&] (double t)
        {
            auto n = found;
            const int moves[6] = { 2, -3, 4, -2, 5, -4 };
            for (size_t i = 0; i < n.size(); ++i)
            {
                const double x = juce::jlimit (0.0, 1.0, (t / slow - 0.4 - 0.2 * (double) i) / 0.15), e = 1.0 - (1.0 - x) * (1.0 - x);
                if (i % 2 == 1) n[i].dst = n[i].src + moves[(i / 2) % 6] * e;
                else n[i].straight = (float) e;
            }
            p.testShow (n, len + 0.1, msg, std::fmod (t, len));
        });
        p.setLookAndFeel (nullptr);
    }
    if (want ("notes"))   // audio to notes: the keyboard again
    {
        const auto b = cut ('5', at (barKeys), 16.0 * beat);
        if (b.getNumSamples() > 0)
        {
            AudioToNotesDialog p (song, grid); p.setLookAndFeel (&laf);
            p.testShow (b, sr, song3 ? "3 Keyboard.mp3" : "5 Keyboard.mp3", 2);
            restart (-1);
            record ("notes", 1.0, p, 2.4f, [] (double) {});
            p.setLookAndFeel (nullptr);
        }
    }

    // ---- every theme, the main window and the Vowel synth
    if (want ("themes"))
    {
        { Instrument v = layerDefaultSound (7); v.vwMorph = 0.4f; setSound (v, "Vowel"); }
        showView (View::Pattern); orderList.onSelect (4); grid.cursorRow = 28;
        juce::PNGImageFormat png;
        int k = 0;
        for (const auto& n : themeNames())
        {
            theme (n.toRawUTF8()); sizeMain();
            auto save = [&] (const juce::String& nm, const juce::Image& i) { const auto f = dir.getChildFile (nm); f.deleteFile(); if (auto os = f.createOutputStream()) png.writeImageToStream (i, *os); };
            save ("theme_" + juce::String (k).paddedLeft ('0', 2) + ".png", createComponentSnapshot (getLocalBounds(), true, 1.3334f));
            ++k;
        }
        theme ("Prism");
    }
    engine.stop();
    log ("plates done");

    // ---- the looks of the Visual synth, one export after the other
    auto list = std::make_shared<std::vector<Look>> (looks());
    if (args.contains ("--plates-vj"))
    {
        const auto names = juce::StringArray::fromTokens (arg ("--plates-vj"), ",", "");
        list->erase (std::remove_if (list->begin(), list->end(), [&] (const Look& l) { return ! names.contains (l.name); }), list->end());
    }
    if (list->empty()) { juce::JUCEApplication::getInstance()->quit(); return; }
    auto& vs = visualSynth();
    vs.showWindow (false);
    const int offX = juce::Desktop::getInstance().getDisplays().getTotalBounds (true).getRight() + 200;
    if (auto* win = vs.getWindow()) win->setBounds (offX, 40, 1500, 900);
    vs.showExport (false);
    auto* ex = vs.getExport();
    if (ex == nullptr) { log ("no export window"); juce::JUCEApplication::getInstance()->quit(); return; }
    ex->setBounds (offX, 60, 1240, 760);
    auto now = std::make_shared<int> (0);
    size_t total = 0; for (auto& s : *stems) total = juce::jmax (total, s.second.l.size());
    promoAudioHook = [stems, list, now, total, start0] (VisExportAudio& out)
    {
        const auto from = (size_t) ((start0 + stemLag) * sr);
        auto m = mix (*stems, (*list)[(size_t) *now].stems, from, total > from ? total - from : 0);
        out.l = std::move (m.l); out.r = std::move (m.r); out.sampleRate = sr; out.lead = 0;
    };
    auto next = std::make_shared<std::function<void (int)>>();
    std::weak_ptr<std::function<void (int)>> weakNext = next;
    *next = [this, ex, dir, list, now, log, weakNext, calm] (int k)
    {
        auto self = weakNext.lock();
        if (k >= (int) list->size() || self == nullptr)
        {
            log ("looks done");
            juce::Timer::callAfterDelay (800, [this] { visuals.reset(); promoAudioHook = nullptr; juce::JUCEApplication::getInstance()->quit(); });
            return;
        }
        *now = k;
        const auto& l = (*list)[(size_t) k];
        {
            const juce::ScopedLock sl (song.lock);
            song.visualRig = {}; song.visualRig.mode = 0; song.visualRig.text = {};
            VisualSettings s = l.preset >= 0 ? visPreset (l.preset) : VisualSettings();
            for (const auto& p : l.set) s.set (p.first, p.second);
            for (size_t i = 0; i < l.fx.size() && i < 3; ++i) { s.set (vpFx1 + (int) i * 3, l.fx[i][0]); s.set (vpFx1Amt + (int) i * 3, l.fx[i][1]); s.set (vpFx1Beat + (int) i * 3, l.fx[i][2]); }
            s.set (vpQuality, 2.0f); s.set (vpAuto, 0.0f); s.set (vpSpeed, s.get (vpSpeed) * calm);
            song.visual = s;
        }
        auto s = ex->getSettings();
        s.format = 0; s.fps = 60; s.quality = 2; s.part = 0; s.sound = false; s.text = {}; s.file = dir.getChildFile ("vj_" + juce::String (l.name) + ".mp4");
        ex->setSettings (s);
        juce::Timer::callAfterDelay (k == 0 ? 3000 : 500, [ex, log, self, k, list]
        {
            ex->startExport ([log, self, k, list] (bool ok, juce::String say)
            {
                log ("look " + juce::String ((*list)[(size_t) k].name) + ": " + (ok ? "ok " : "FAILED ") + say);
                juce::Timer::callAfterDelay (300, [self, k] { (*self) (k + 1); });
            });
        });
    };
    promoChain = next;
    (*next) (0);
}
