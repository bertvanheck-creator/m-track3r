// PromoFilm.inc - included at the end of MainComponent.cpp after PromoPlates.inc (dev only)
// `--shot-film <dir>`: the raw material of the fourth promotional film (promo4/film.py puts it together). The app plays a 48 bar cut of its own song "Ferrofluid";
// every screen is recorded while the very bars play that are heard under it in the film, so the play line and the meters are those of the sound.
//   * song.wav + part_<name>.wav: the cut and parts of it (24 bit)
//   * plate_<name>.mp4: one screen (60 frames a second), theme_<nn>.png, vj_<name>.mp4: looks of the Visual synth over the whole cut
// --film-only a,b: only those (song, themes, a plate's name); --film-vj a,b | none | all35; --film-vj-size w,h; --film-scale f (of the plates, 1 = the film's)

namespace film
{
struct Piece { int pattern, bar, bars; const char* name; };
inline const std::vector<Piece>& cut()
{
    static const std::vector<Piece> c { { 0, 0, 2, "Intro" }, { 3, 4, 4, "Build" }, { 4, 0, 8, "Drop one" }, { 5, 0, 8, "Drop one b" }, { 8, 0, 2, "Break" }, { 10, 4, 4, "Build two" }, { 11, 0, 8, "Drop two" }, { 14, 0, 8, "Final" }, { 16, 0, 4, "End" } };
    return c;
}
// bars of a pattern as a pattern of its own (4/4, 16 rows a bar); the curves are cut where the part starts and ends
inline Pattern piece (const Pattern& from, const Piece& c)
{
    const int a = c.bar * 16, n = c.bars * 16;
    Pattern p (n); p.name = c.name; p.section = c.name; p.colour = from.colour;
    for (int r = 0; r < n; ++r) for (int t = 0; t < kMaxTracks; ++t) if (a + r < from.numRows) p.at (r, t) = from.at (a + r, t);
    for (const auto& l : from.lanes)
    {
        AutoLane o; o.track = l.track; o.param = l.param;
        auto valueAt = [&l] (float row)
        {
            if (l.points.empty()) return 0.5f;
            if (row <= l.points.front().row) return l.points.front().value;
            for (size_t i = 1; i < l.points.size(); ++i)
                if (row <= l.points[i].row) { const auto& p0 = l.points[i - 1]; const auto& p1 = l.points[i]; const float w = p1.row - p0.row; return w <= 0.0f ? p1.value : p0.value + (p1.value - p0.value) * autoCurveShape ((row - p0.row) / w, p0.curve); }
            return l.points.back().value;
        };
        o.points.push_back ({ 0.0f, valueAt ((float) a), 0.0f });
        for (const auto& q : l.points) if (q.row > (float) a && q.row < (float) (a + n)) o.points.push_back ({ q.row - (float) a, q.value, q.curve });
        p.lanes.push_back (std::move (o));
    }
    for (const auto& m : from.chords) if (m.row >= a && m.row < a + n) { auto k = m; k.row -= a; p.chords.push_back (k); }
    return p;
}
}

void MainComponent::makeFilm (const juce::File& dir)
{
    dir.createDirectory();
    const auto logFile = dir.getChildFile ("film.txt");
    std::function<void (const juce::String&)> log = [logFile] (const juce::String& s) { logFile.appendText (s + "\n"); };
    const auto args = juce::JUCEApplication::getCommandLineParameterArray();
    auto arg = [&] (const char* name) { const int i = args.indexOf (name); return i >= 0 && i + 1 < args.size() ? args[i + 1].unquoted().trim() : juce::String(); };
    const auto only = juce::StringArray::fromTokens (arg ("--film-only"), ",", "");
    auto want = [&] (const char* n) { return ! args.contains ("--film-only") || only.contains (n); };
    const float big = arg ("--film-scale").isNotEmpty() ? arg ("--film-scale").getFloatValue() : 1.0f;
    static constexpr double sr = 48000.0, bpm = 174.0, beat = 60.0 / bpm, bar = 4.0 * beat;
    constexpr int fps = 60;

    Config::get().smoothScroll = true; grid.smooth = true;
    loadDemo (6);   // Ferrofluid
    {
        const juce::ScopedLock sl (song.lock);
        std::vector<Pattern> cut; std::vector<int> order;
        for (const auto& c : film::cut()) { order.push_back ((int) cut.size()); cut.push_back (film::piece (song.patterns[(size_t) c.pattern], c)); }
        // a pad chord that was struck before its part starts is struck again; the end has nothing to wait for
        song.patterns = std::move (cut); song.order.assign (order.begin(), order.end());
    }
    orderList.onSelect (0);
    auto theme = [this] (const char* n) { Config::get().scheme = n; Config::get().patternBg = 0; Config::get().chordColour = 0; applyConfig(); synfx::refreshSkin(); sampleView.refresh(); };   // (in memory only)
    theme ("Prism");

    // ---- the sound
    if (want ("song"))
    {
        ExportOptions o; o.format = 0; o.bits = 24; o.rate = 48000; o.dither = false;
        struct Part { const char* name; std::vector<int> tracks; };
        for (const auto& p : std::vector<Part> { { "song", {} }, { "part_kick", { 0 } }, { "part_snare", { 1, 2 } }, { "part_hats", { 3, 4, 5, 6 } }, { "part_sub", { 7 } }, { "part_bass", { 8, 9 } }, { "part_pad", { 10, 11 } }, { "part_fx", { 12, 13, 14, 15 } } })
        {
            for (int t = 0; t < song.numTracks; ++t) song.tracks[t].solo = std::find (p.tracks.begin(), p.tracks.end(), t) != p.tracks.end();
            juce::String msg; const bool ok = renderToFile (dir.getChildFile (juce::String (p.name) + ".wav"), msg, o);
            log (juce::String (p.name) + ": " + (ok ? "ok " : "FAILED ") + msg);
        }
        for (int t = 0; t < song.numTracks; ++t) song.tracks[t].solo = false;
    }
    deviceManager.removeAudioCallback (&diag);
    deviceManager.removeAudioCallback (&player);

    engine.filmClock = true;
    // ---- the engine without a sound card, from any bar of the film on
    juce::int64 pumped = 0;
    juce::AudioBuffer<float> pb (2, 200);
    auto pumpTo = [&] (double t) { const auto upTo = (juce::int64) (t * sr); while (pumped < upTo) { pb.clear(); juce::AudioSourceChannelInfo inf (&pb, 0, 200); engine.getNextAudioBlock (inf); pumped += 200;   // (four to a picture)
         } };
    auto startAt = [&] (double atBar)
    {
        engine.stop(); engine.prepareToPlay (200, sr); pumped = 0;
        if (atBar < 0.0) return;
        int row = (int) std::lround (atBar * 16.0), ord = 0;
        while (ord + 1 < (int) song.order.size() && row >= song.patterns[(size_t) song.order[(size_t) ord]].numRows) { row -= song.patterns[(size_t) song.order[(size_t) ord]].numRows; ++ord; }
        orderList.onSelect (ord);
        engine.play (ord, row);
    };

    auto partOf = [&] (const char* file, double fromBar, double bars)
    {
        juce::AudioBuffer<float> b;
        juce::WavAudioFormat wav;
        if (auto in = dir.getChildFile (file).createInputStream())
            if (std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (in.release(), true)); r != nullptr)
            {
                const int n = (int) (bars * bar * sr); b.setSize (2, n); b.clear(); r->read (&b, 0, n, (juce::int64) (fromBar * bar * sr), true, true);
                const float pk = b.getMagnitude (0, n); if (pk > 1.0e-5f) b.applyGain (0.95f / pk);
            }
        return b;
    };

    // ---- one plate: `prepare (t)` before each picture, then the component (or the part `crop` of it) is painted `scale` times as large
    auto record = [&] (const juce::String& name, double secs, juce::Component& c, float scale, juce::Rectangle<int> crop, const std::function<void (double)>& prepare, double pre = 0.0)
    {
        scale *= big;
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        grid.testImageScale (scale);
        prepare (0.0);
        if (crop.isEmpty()) crop = c.getLocalBounds();
        const int W = juce::roundToInt ((float) crop.getWidth() * scale) & ~1, H = juce::roundToInt ((float) crop.getHeight() * scale) & ~1;
        const auto file = dir.getChildFile ("plate_" + name + ".mp4");
        file.deleteFile();
        VideoEncoder enc; VideoEncoder::Options o; o.width = W; o.height = H; o.fps = fps; o.videoKbps = juce::jmax (30000, (int) (110000.0 * W * H / (3840.0 * 2160.0))); o.audio = false;
        juce::String err;
        if (! enc.open (file, o, err)) { log (name + ": " + err); return; }
        juce::Image img (juce::Image::ARGB, W, H, true, juce::SoftwareImageType());
        std::vector<juce::uint8> bgra ((size_t) W * (size_t) H * 4);
        const int frames = juce::roundToInt (secs * fps);
        for (int f = 0; f < frames; ++f)
        {
            const double t = (double) f / fps;
            pumpTo (pre + t); prepare (t);
            {
                juce::Graphics g (img); g.setImageResamplingQuality (juce::Graphics::highResamplingQuality); g.fillAll (Config::get().theme().card);
                g.addTransform (juce::AffineTransform::translation ((float) -crop.getX(), (float) -crop.getY()).scaled (scale)); g.reduceClipRegion (crop); c.paintEntireComponent (g, true);
            }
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
    auto swing = [&] (double t, double beats) { return 0.5f - 0.5f * (float) std::cos (juce::MathConstants<double>::twoPi * t / (beats * beat)); };

    // ---- the main window
    const int mw = 1280, mh = 720;
    auto sizeMain = [&] { if (auto* w = getTopLevelComponent()) w->setSize (mw, mh + 31); setSize (mw, mh); resized(); };
    sizeMain();
    const juce::Rectangle<int> none;
    auto mainView = [&] (const char* name, View v, double fromBar, double bars, juce::Rectangle<int> crop, float scale, const std::function<void (double)>& more)
    {
        if (! want (name)) return;
        const double lead = juce::jmin (0.5, fromBar);   // (half a bar of run-up: meters and tails)
        startAt (fromBar - lead);
        showView (v); resized();
        record (name, bars * bar, *this, scale, crop, [&] (double t) { if (more) more (t); timerCallback(); grid.vblank(); }, lead * bar);
        engine.stop();
    };

    // the first notes: an empty pattern that is written row by row, first on the beats, then faster and faster with the snare roll
    if (want ("type") || want ("typemacro"))
    {
        Pattern full = song.patterns[2], empty (128);
        full.name = empty.name = "Drop one";
        const int first[9][3] = { { 0, 0, 60 }, { 1, 3, 62 }, { 2, 3, 62 }, { 3, 2, 64 }, { 4, 1, 60 }, { 5, 3, 62 }, { 6, 0, 60 }, { 7, 2, 64 }, { 8, 1, 60 } };   // row, track, note
        const int inst[4] = { song.tracks[0].inst, song.tracks[1].inst, song.tracks[2].inst, song.tracks[3].inst };
        auto keep = song.patterns;
        { const juce::ScopedLock sl (song.lock); song.patterns.assign (1, empty); song.order.assign (1, 0); }
        auto typed = [&] (double t)
        {
            const double b = t / beat;                                    // beats: 0..8 one row each, 8..24 the rest of the rows, ever faster
            const double q = juce::jlimit (0.0, 1.0, (b - 8.0) / 15.0);
            const int upTo = b < 8.0 ? (int) b : 8 + (int) (56.0 * std::pow (q, 1.7));
            const juce::ScopedLock sl (song.lock);
            auto& p = song.patterns[0];
            for (int r = 0; r < 128; ++r)
                for (int tr = 0; tr < song.numTracks; ++tr)
                {
                    Cell c {};
                    if (r < 9) { if (r <= upTo) for (const auto& f : first) if (f[0] == r && f[1] == tr) { c.note = f[2]; c.inst = inst[tr]; c.vol = 0x80; } }
                    else if (b >= 8.0)
                    {   // (the rows ahead of the line fill too, track after track: the pattern grows to both sides)
                        const double h = std::fmod ((double) ((r * 7919 + tr * 104729) % 1000) / 1000.0, 1.0);
                        if (r <= upTo || h < (q - 0.15) * 1.25) c = full.at (r, tr);
                    }
                    p.at (r, tr) = c;
                }
            if (grid.cursorRow != upTo) { grid.cursorRow = upTo; grid.repaint(); }
        };
        auto go = [&] (const char* name, juce::Rectangle<int> crop, float scale, double bars)
        {
            if (! want (name)) return;
            startAt (-1.0); orderList.onSelect (0); showView (View::Pattern); resized();
            record (name, bars * bar, *this, scale, crop, [&] (double t) { typed (t); timerCallback(); grid.repaint(); });
        };
        go ("type", none, 3.0f, 6.0);
        go ("typemacro", { 0, 424, 448, 252 }, 8.5714f, 4.2);
        { const juce::ScopedLock sl (song.lock); song.patterns = keep; song.order.clear(); for (int i = 0; i < (int) keep.size(); ++i) song.order.push_back (i); }
        orderList.onSelect (0);
    }
    mainView ("pattern", View::Pattern, 6.0, 6.0, none, 3.0f, {});
    if (want ("roll"))
    {
        startAt (8.5);
        { const juce::ScopedLock sl (song.lock); song.scaleRoot = 5; song.scaleType = 1; }
        { PianoRoll p (song, engine, grid, song.leaderOf (8)); p.setLookAndFeel (&laf); p.setSize (1280, 720); p.resized(); record ("roll", 3.5 * bar, p, 3.0f, none, [&] (double) { timerCallback(); }, 0.5 * bar); p.setLookAndFeel (nullptr); }
        { const juce::ScopedLock sl (song.lock); song.scaleType = -1; song.scaleRoot = 0; }
        engine.stop();
    }
    auto fold = [&] (bool on) { Config::get().topHidden = on; resized(); };   // (more room for the view itself)
    if (want ("lanes") || want ("finallanes"))
    {   // sound files on the tracks between the notes (what they play is not heard: the sound of the film is the song)
        auto keep = song.patterns; std::array<juce::String, 8> names;
        for (int t = 0; t < 8; ++t) names[(size_t) t] = song.tracks[t].name;
        const struct { int track; const char* name; const char* file; } put[] = { { 1, "Break take 1", "part_snare.wav" }, { 2, "Growl resampled", "part_bass.wav" }, { 4, "Room tops", "part_hats.wav" }, { 5, "Pad bounce", "part_pad.wav" } };
        {
            const juce::ScopedLock sl (song.lock);
            for (const auto& q : put)
            {
                song.tracks[q.track].name = juce::String (q.name).upToFirstOccurrenceOf (" ", false, false);
                int at = 0;
                for (auto& p : song.patterns)
                {
                    for (int r = 0; r < p.numRows; ++r) p.at (r, q.track) = {};
                    const int bars = p.numRows / 16, step = bars > 4 ? 4 : bars;
                    for (int b0 = 0; b0 < bars; b0 += step)
                        if (auto snd = partOf (q.file, at + b0, step); snd.getNumSamples() > 0 && (q.track != 5 || (at + b0) % 8 < 6))
                            if (auto src = ClipAudio::make (q.name, snd, sr)) { AudioClip k; k.track = q.track; k.row = b0 * 16; k.length = src->seconds() * 0.985; k.gain = 0.8f; k.fadeOut = 0.12f; k.src = src; p.clips.push_back (k); }
                    at += bars;
                }
            }
        }
        fold (true);
        auto first = [&] (double t) { if (t <= 0.0) { laneView.refresh(); laneView.testFit(); } };
        mainView ("lanes", View::Lanes, 10.5, 4.0, none, 3.0f, first);
        mainView ("finallanes", View::Lanes, 39.5, 4.5, none, 2.0f, first);
        const juce::ScopedLock sl (song.lock);
        song.patterns = keep; for (int t = 0; t < 8; ++t) song.tracks[t].name = names[(size_t) t];
    }
    fold (true);
    mainView ("session", View::Session, 12.0, 3.0, none, 3.0f, [&] (double t) { if (t <= 0.0) sessionView.refresh(); });
    {   // a mixer that is in use: effects on the tracks, faders on their own heights (what it plays is not heard)
        const juce::ScopedLock sl (song.lock);
        const std::vector<std::vector<int>> racks { { 5, 7 }, { 7, 2 }, { 6 }, { 1 }, { 1, 2, 3 }, { 4 }, { 3 }, { 7 }, { 9, 5, 1 }, { 6, 2 }, { 4, 3 }, { 3 } };
        const float vol[12] = { 0.86f, 0.80f, 0.62f, 0.70f, 0.66f, 0.58f, 0.64f, 0.60f, 0.52f, 0.63f, 0.74f, 0.70f };
        for (int t = 0; t < 12; ++t)
        {
            for (int s = 0; s < (int) racks[(size_t) t].size(); ++s) resetSlot (song.tracks[t].fx[s], racks[(size_t) t][(size_t) s]);
            for (auto& p : song.patterns) p.lanes.erase (std::remove_if (p.lanes.begin(), p.lanes.end(), [t] (const AutoLane& l) { return l.track == t; }), p.lanes.end());
            song.tracks[t].vol = vol[t];
        }
    }
    mainView ("mixer", View::Mixer, 18.5, 4.0, none, 3.0f, [&] (double t) { if (t <= 0.0) mixer.refresh(); });
    fold (false);
    mainView ("finalpattern", View::Pattern, 39.5, 4.5, none, 2.0f, {});
    fold (true);
    mainView ("finalmixer", View::Mixer, 39.5, 4.5, none, 2.0f, [&] (double t) { if (t <= 0.0) mixer.refresh(); });
    fold (false);

    // ---- the synths (an instrument of its own, a note held)
    int pi = -1;
    { const juce::ScopedLock sl (song.lock); Instrument in = layerDefaultSound (1); in.type = Instrument::Synth; in.name = "Film"; song.instruments.push_back (in); pi = (int) song.instruments.size() - 1; }
    auto viewFrame = [&] { sampleView.refresh(); sampleView.testWave().pollNow(); sampleView.testPollCards(); sampleView.resized(); };
    auto synth = [&] (const char* name, double bars, const Instrument& s, int note, const std::function<void (Instrument&, double)>& turn, const std::function<void()>& after = {})
    {
        if (! want (name)) return;
        startAt (-1.0);
        sampleView.setLookAndFeel (&laf); sampleView.setBounds (0, 0, 1400, 800);
        { const juce::ScopedLock sl (song.lock); auto& in = song.instruments[(size_t) pi]; in = s; in.type = Instrument::Synth; in.name = juce::String (name).substring (0, 1).toUpperCase() + juce::String (name).substring (1); }
        sampleView.setInstrument (pi); sampleView.showAdvancedSynth(); sampleView.setStage (0); sampleView.setStageTab (0);
        if (after) after();
        engine.previewNote (0, pi, note, 0.8f);
        int last = 0;
        record (name, bars * bar, sampleView, 2.7f, none, [&] (double t)
        {
            const int b = (int) (t / (2.0 * beat));
            if (b != last) { const int steps[4] = { 0, 3, 7, -2 }; engine.previewOff (0, note); engine.previewNote (0, pi, note + steps[b % 4], 0.8f); last = b; }
            if (turn) { const juce::ScopedLock sl (song.lock); turn (song.instruments[(size_t) pi], t); }
            viewFrame();
        });
        engine.stop(); sampleView.setLookAndFeel (nullptr);
    };
    synth ("classic", 4.0, layerDefaultSound (0), 45, [&] (Instrument& in, double t) { in.filtType = Instrument::LowPass; in.cutoff = 250.0f * std::pow (32.0f, swing (t, 8.0)); in.reso = 0.6f; in.uniVoices = 5; });
    synth ("wavetable", 4.0, layerDefaultSound (1), 45, [&] (Instrument& in, double t) { in.wtPos = swing (t, 8.0); });
    synth ("granular", 4.0, layerDefaultSound (2), 52, [&] (Instrument& in, double t) { in.grPos = 0.08f + 0.84f * swing (t, 16.0); });
    synth ("additive", 4.0, layerDefaultSound (3), 45, [&] (Instrument& in, double t) { in.adBright = 0.1f + 0.9f * swing (t, 8.0); });
    { Instrument va = layerDefaultSound (4); vaApplyPreset (va, vaFindPreset ("Sync Bass")); synth ("analog", 4.0, va, 40, {}); }
    { Instrument v = layerDefaultSound (7); v.vwMotion = 0; synth ("mouth", 5.0, v, 52, [&] (Instrument& in, double t) { in.vwMorph = swing (t, 8.0); }, [&] { sampleView.setStageTab (1); }); }

    // ---- effects, one panel each, the dials turning
    for (int type = 1; type < kNumEffects; ++type)
    {
        const auto name = "fx" + juce::String (type);
        if (! want (name.toRawUTF8()) && ! want ("fx")) continue;
        const auto& def = effectDef (type);
        float val[kMaxFxParams] {};
        for (int k = 0; k < def.numParams; ++k) val[k] = def.params[k].def;
        FxPanel p (type);
        p.get = [&val] (int k) { return val[juce::jlimit (0, kMaxFxParams - 1, k)]; };
        p.set = [&val] (int k, float v) { val[juce::jlimit (0, kMaxFxParams - 1, k)] = v; };
        p.bpm = [] { return 174.0f; };
        p.setLookAndFeel (&laf); p.refresh();
        startAt (-1.0);
        record (name, 3.5 * bar, p, 2.5f, none, [&] (double t)
        {
            const float x = swing (t, 8.0), y = swing (t + 0.3, 12.0);
            if (type == 1) { val[1] = 150.0f * std::pow (80.0f, x); val[2] = 4.0f; }
            else if (type == 5) val[0] = 0.15f + 0.8f * x;
            else if (type == 9) { val[2] = 200.0f + 3000.0f * x; val[1] = 0.9f; }
            else for (int k = 0; k < juce::jmin (3, def.numParams); ++k) val[k] = normToValue (def.params[k], 0.2f + 0.6f * (k == 1 ? y : x));
            p.refresh();
        });
        p.setLookAndFeel (nullptr);
        log ("effect " + juce::String (type) + ": " + def.name);
    }

    // ---- the audio editor, with the drums of the song (the part just rendered)
    auto audio = [&] (const char* name, int screen, double bars, const juce::AudioBuffer<float>& b, const juce::String& title, const std::function<void()>& first, const std::function<void (double)>& each)
    {
        if (! want (name)) return;
        if (b.getNumSamples() == 0) { log (juce::String (name) + ": no sound"); return; }
        startAt (-1.0);
        { const juce::ScopedLock sl (song.lock); Instrument in; in.type = Instrument::Sampler; in.name = title; in.sample = b; in.sampleRate = sr; in.sampleBpm = (float) bpm; song.instruments[(size_t) pi] = std::move (in); }
        sampleView.setInstrument (pi);
        sampleView.setLookAndFeel (&laf); sampleView.setBounds (0, 0, 1280, 720);
        sampleView.showScreen (screen); sampleView.resized();
        if (first) first();
        record (name, bars * bar, sampleView, 3.0f, none, [&] (double t) { if (each) each (t); viewFrame(); });
        engine.stop(); sampleView.setLookAndFeel (nullptr);
    };
    {
        const auto drums = partOf ("part_snare.wav", 6.0, 2.0), kick = partOf ("part_kick.wav", 6.0, 2.0);
        auto both = drums; if (both.getNumSamples() > 0 && kick.getNumSamples() == both.getNumSamples()) for (int ch = 0; ch < 2; ++ch) { both.applyGain (ch, 0, both.getNumSamples(), 0.6f); both.addFrom (ch, 0, kick, ch, 0, both.getNumSamples(), 0.6f); }
        const int len = both.getNumSamples();
        audio ("edit", 0, 4.0, both, "Break", [&] { engine.previewNote (0, pi, 60, 0.9f); }, [&] (double t)
        {
            auto& w = sampleView.testWave();
            const double q = juce::jlimit (0.0, 1.0, (t - 0.9) / 1.1), z = juce::jlimit (0.0, 1.0, (t - 2.2) / 1.6), e = z * z * (3.0 - 2.0 * z);
            if (q > 0.0) w.selectRange (len / 4, len / 4 + (int) ((1.0 - std::pow (1.0 - q, 3.0)) * len / 4) + 1);
            w.setViewRange (e * len * 0.2, len * (1.0 - 0.65 * e));
        });
        int lit = -1, count = 0;
        audio ("slices", 3, 3.5, both, "Break", [&] { sampleView.testSlice (2, 2, -1.0f, 0.0); count = juce::jmax (1, sampleView.testPadCount()); }, [&] (double t)
        {
            const int order[16] = { 0, 1, 4, 3, 8, 5, 2, 7, 12, 9, 6, 13, 10, 3, 14, 15 };
            const int k = order[(int) (t / (0.5 * beat)) % 16] % count;
            if (k != lit) { if (lit >= 0) engine.previewOff (0, 60 + lit); lit = k; engine.previewNote (0, pi, 60 + k, 0.9f); sampleView.testLitSlice (k); }
        });
    }
    if (want ("pitch"))
    {
        juce::String msg; std::vector<FtVoiceNote> seq; for (int n : { 65, 63, 60, 67, 58, 63, 65, 68 }) seq.push_back ({ (double) n, 0.45, 0.05 });
        const auto found = ped::detect (ftRealVoice (seq, 44100.0, 5, 12.0), 44100.0, 0.5f, 1, msg);
        double len = 0.1; for (auto& n : found) len = juce::jmax (len, n.t1);
        PitchEditPanel p (song, engine, 0, 0, 0, {});
        p.setLookAndFeel (&laf); startAt (-1.0);
        record ("pitch", 3.5 * bar, p, 2.6f, none, [&] (double t)
        {
            auto n = found; const int moves[6] = { 2, -3, 4, -2, 5, -4 };
            for (size_t i = 0; i < n.size(); ++i)
            {
                const double x = juce::jlimit (0.0, 1.0, (t - 0.8 - 0.3 * (double) i) / 0.3), e = 1.0 - std::pow (1.0 - x, 3.0);
                if (i % 2 == 1) n[i].dst = n[i].src + moves[(i / 2) % 6] * e; else n[i].straight = (float) e;
            }
            p.testShow (n, len + 0.1, msg, std::fmod (t, len));
        });
        p.setLookAndFeel (nullptr);
    }

    // ---- every theme: the same window, the same moment
    if (want ("themes"))
    {
        startAt (2.5); pumpTo (bar * 1.0); showView (View::Pattern); orderList.onSelect (2); grid.cursorRow = 28; engine.stop();
        juce::PNGImageFormat png; int k = 0;
        for (const auto& n : themeNames())
        {
            theme (n.toRawUTF8()); sizeMain(); timerCallback();
            const auto f = dir.getChildFile ("theme_" + juce::String (k++).paddedLeft ('0', 2) + ".png"); f.deleteFile();
            if (auto os = f.createOutputStream()) png.writeImageToStream (createComponentSnapshot (getLocalBounds(), true, 2.0f), *os);
        }
        theme ("Prism");
    }
    engine.stop();
    log ("plates done");

    // ---- the looks of the Visual synth, one export after the other
    auto list = std::make_shared<std::vector<plates::Look>>();
    const auto vj = arg ("--film-vj");
    auto all = plates::looks();
    all.push_back ({ "silk",    12, { { vpGlow, 0.5f } }, {}, "*" });
    for (int i = 0; i < kNumVisPresets; ++i) list->push_back ({ "", i, {}, {}, "*" });
    auto names = std::make_shared<juce::StringArray>();
    if (vj == "all35") for (int i = 0; i < kNumVisPresets; ++i) names->add ("preset" + juce::String (i));
    else
    {
        list->clear();
        for (const auto& n : juce::StringArray::fromTokens (vj, ",", ""))
        {
            if (n.startsWith ("preset")) { list->push_back ({ "", n.substring (6).getIntValue(), {}, {}, "*" }); names->add (n); }
            for (const auto& l : all) if (n == l.name) { list->push_back (l); names->add (n); }
        }
    }
    if (list->empty()) { juce::JUCEApplication::getInstance()->quit(); return; }
    if (const juce::File from (arg ("--film-vj-music")); arg ("--film-vj-music").isNotEmpty())
    {   // other music for the looks: low.wav, mid.wav and high.wav of one song, bar 1 on their first sample (--film-vj-bpm, --film-vj-bars)
        const float tempo = arg ("--film-vj-bpm").getFloatValue(); const int bars = juce::jmax (4, arg ("--film-vj-bars").getIntValue());
        const juce::ScopedLock sl (song.lock);
        song.initEmpty(); song.bpm = tempo; song.lpb = 4;
        song.patterns.clear(); song.order.clear();
        for (int b = 0; b < bars; b += 4) { Pattern p (64); song.order.push_back ((int) song.patterns.size()); song.patterns.push_back (std::move (p)); }
        int t = 0;
        for (const char* n : { "low", "mid", "high" })
        {
            juce::AudioBuffer<float> b; juce::WavAudioFormat wav;
            if (auto in = from.getChildFile (juce::String (n) + ".wav").createInputStream())
                if (std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (in.release(), true)); r != nullptr) { b.setSize (2, (int) r->lengthInSamples); r->read (&b, 0, b.getNumSamples(), 0, true, true); }
            log ("music " + juce::String (n) + ": " + juce::String (b.getNumSamples()) + " samples");
            song.tracks[t].name = n;
            if (auto src = ClipAudio::make (n, b, sr))
                for (int k = 0; k < (int) song.patterns.size(); ++k)
                {
                    AudioClip c; c.track = t; c.from = k * 16.0 * 60.0 / tempo; c.length = juce::jmin (16.0 * 60.0 / tempo, src->seconds() - c.from); c.gain = 1.5f; c.fadeIn = c.fadeOut = 0.0f; c.src = src;
                    if (c.length > 0.01) song.patterns[(size_t) k].clips.push_back (c);
                }
            ++t;
        }
    }
    auto& vs = visualSynth();
    vs.showWindow (false);
    const int offX = juce::Desktop::getInstance().getDisplays().getTotalBounds (true).getRight() + 200;
    if (auto* win = vs.getWindow()) win->setBounds (offX, 40, 1500, 900);
    vs.showExport (false);
    auto* ex = vs.getExport();
    if (ex == nullptr) { log ("no export window"); juce::JUCEApplication::getInstance()->quit(); return; }
    ex->setBounds (offX, 60, 1240, 760);
    const auto size = juce::StringArray::fromTokens (arg ("--film-vj-size"), ",", "");
    auto next = std::make_shared<std::function<void (int)>>();
    std::weak_ptr<std::function<void (int)>> weakNext = next;
    *next = [this, ex, dir, list, names, log, weakNext, size] (int k)
    {
        auto self = weakNext.lock();
        if (k >= (int) list->size() || self == nullptr)
        {
            log ("looks done");
            juce::Timer::callAfterDelay (800, [this] { visuals.reset(); juce::JUCEApplication::getInstance()->quit(); });
            return;
        }
        const auto& l = (*list)[(size_t) k];
        {
            const juce::ScopedLock sl (song.lock);
            song.visualRig = {}; song.visualRig.mode = 0; song.visualRig.text = {};
            VisualSettings s = l.preset >= 0 ? visPreset (l.preset) : VisualSettings();
            for (const auto& p : l.set) s.set (p.first, p.second);
            for (size_t i = 0; i < l.fx.size() && i < 3; ++i) { s.set (vpFx1 + (int) i * 3, l.fx[i][0]); s.set (vpFx1Amt + (int) i * 3, l.fx[i][1]); s.set (vpFx1Beat + (int) i * 3, l.fx[i][2]); }
            s.set (vpQuality, 2.0f); s.set (vpAuto, 0.0f); s.set (vpFlash, 0.0f);   // (no flashes in this film)
            song.visual = s;
        }
        auto s = ex->getSettings();
        s.format = 0; s.fps = 60; s.quality = 2; s.part = 0; s.sound = false; s.text = {}; s.file = dir.getChildFile ("vj_" + (*names)[k] + ".mp4");
        if (size.size() == 2) { s.width = size[0].getIntValue(); s.height = size[1].getIntValue(); }
        ex->setSettings (s);
        juce::Timer::callAfterDelay (k == 0 ? 3000 : 500, [ex, log, self, k, names]
        {
            ex->startExport ([log, self, k, names] (bool ok, juce::String say)
            {
                log ("look " + (*names)[k] + ": " + (ok ? "ok " : "FAILED ") + say);
                juce::Timer::callAfterDelay (300, [self, k] { (*self) (k + 1); });
            });
        });
    };
    promoChain = next;
    (*next) (0);
}
