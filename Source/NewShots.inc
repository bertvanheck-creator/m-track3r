// The manual's pictures of what came with 0.3.267 (--manual-shots makes them with the others; dev: --shot-new <folder> makes only these).
// Included at the end of MainComponent.cpp.

void MainComponent::newShots (const juce::File& dir)
{
    dir.createDirectory();
    const auto th = Config::get().theme();
    auto write = [&] (const juce::Image& img, const char* name)
    {
        juce::PNGImageFormat png; juce::FileOutputStream out (dir.getChildFile (juce::String (name) + ".png"));
        if (out.openedOk()) { out.setPosition (0); out.truncate(); png.writeImageToStream (img, out); }
    };
    auto snap = [&] (juce::Component& c, const char* name)
    {
        c.setLookAndFeel (&laf); c.resized();
        juce::Image img (juce::Image::ARGB, c.getWidth(), c.getHeight(), true, juce::SoftwareImageType());
        { juce::Graphics g (img); g.fillAll (th.card); c.paintEntireComponent (g, true); }
        write (img, name); c.setLookAndFeel (nullptr);
    };
    // ---- the two decks, half way a transition
    {
        deviceManager.removeAudioCallback (&player);
        engine.prepareToPlay (512, 44100.0);
        {
            const juce::ScopedLock sl (song.lock);
            const auto o = song.order; const int n = (int) o.size();
            song.orderB.clear();
            for (int i = 0; i < n; ++i) song.orderB.push_back (o[(size_t) ((i * 5 + n / 2) % n)]);
            song.xfadeBars = 8;
        }
        auto turn = [&] (int blocks) { juce::AudioBuffer<float> b (2, 512); juce::AudioSourceChannelInfo info (&b, 0, 512); for (int i = 0; i < blocks; ++i) { engine.prepareDecks(); b.clear(); engine.getNextAudioBlock (info); } };
        engine.play (2, 0); turn (40); engine.deckFade (1.0f, 8);
        for (int i = 0; i < 200 && engine.getDeckNow() < 0.4f; ++i) turn (20);
        turn (60);
        SongMap sm (song, engine); sm.currentSlot = [] { return 2; }; sm.setSize (1040, 700); snap (sm, "songmap_decks");
        engine.stop();
        engine.playLive (1); turn (60); engine.liveQueued = 4;
        { PerformPanel pp (song, engine); pp.setSize (800, 560); snap (pp, "perform_decks"); }
        engine.stop(); engine.liveMode = false;
        { const juce::ScopedLock sl (song.lock); song.orderB.clear(); }
        { SongMap one (song, engine); one.currentSlot = [] { return 2; }; one.setSize (1040, 700); snap (one, "songmap"); }
        // ---- the live voice
        const auto was = Config::get().voice;
        {
            auto sing = [&] (VoicePanel& p, const std::vector<float>& in)
            {
                p.picker().plainNames(); p.prepareAt (44100.0, 900); p.target = [] { return std::pair<int, int> { 13, 10 }; }; p.testTick (0.0);
                juce::AudioBuffer<float> b (2, 441); juce::AudioSourceChannelInfo info (&b, 0, 441);
                for (size_t at = 0; at + 441 + 26460 <= in.size(); at += 441) { const float* ch[1] = { in.data() + at }; b.clear(); engine.getNextAudioBlock (info); p.feed (ch, 1, 441); p.testTick (0.01); }
            };
            Config::get().voice = {};
            {
                VoicePanel p (deviceManager, song, engine); p.setLookAndFeel (&laf);
                sing (p, vtVoice ({ { 60, 0.5, 0.06 }, { 62, 0.25 }, { 64, 0.25 }, { 67, 0.9, 0.12 }, { 69, 0.3 }, { 67, 0.3 }, { 64, 0.7, 0.1 }, { 62, 0.35 }, { 60, 1.1 } }, 44100.0, 24.0, 8.0, 0.3f, 1.0f, 0.002f, 0.2));
                snap (p, "voice_live");
            }
            Config::get().voice.mode = 1;
            {
                VoicePanel p (deviceManager, song, engine); p.setLookAndFeel (&laf);
                std::vector<FtHit> h; for (int i = 0; i < 24; ++i) if (const int k = i % 8; k == 0 || k == 3 || k == 4 || k % 2 == 0) h.push_back ({ 0.2 + i * 0.23, k == 0 || k == 3 ? 0 : k == 4 ? 1 : 2 });
                const auto t = ftDrumTake (h, 44100.0, 5.75); sing (p, { t.getReadPointer (0), t.getReadPointer (0) + t.getNumSamples() });
                snap (p, "voice_beatbox");
            }
        }
        Config::get().voice = was;
        // ---- a module of FastTracker 2
        {
            const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("dust on the disk.xm");
            const auto bytes = mt::showModule();
            if (file.replaceWithData (bytes.data(), bytes.size()))
            {
                Config::get().playAfterLoad = false;
                loadFile (file); file.deleteFile();
                orderList.onSelect (0); grid.cursorRow = 20; showView (View::Pattern);
                auto shotMain = [&] (const char* name) { resized(); write (createComponentSnapshot (getLocalBounds()), name); };
                shotMain ("module");
                selectInstrument (5); sampleView.showScreen (2); sampleView.setBounds (0, 0, 1300, 800); snap (sampleView, "sampler_envelope");
            }
        }
        deviceManager.addAudioCallback (&player);
    }
}
