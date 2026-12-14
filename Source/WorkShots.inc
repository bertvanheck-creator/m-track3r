// The manual's pictures of what came with 0.3.266 (--manual-shots makes them with the others; dev: --shot-work <folder> makes only these).
// Included at the end of MainComponent.cpp.

void MainComponent::workShots (const juce::File& dir)
{
    dir.createDirectory();
    const auto th = Config::get().theme();
    auto write = [&] (const juce::Image& img, const char* name)
    {
        juce::PNGImageFormat png; juce::FileOutputStream out (dir.getChildFile (juce::String (name) + ".png"));
        if (out.openedOk()) { out.setPosition (0); out.truncate(); png.writeImageToStream (img, out); }
    };
    auto shotMain = [&] (const char* name) { resized(); write (createComponentSnapshot (getLocalBounds()), name); };
    auto snap = [&] (juce::Component& c, const char* name)
    {
        c.setLookAndFeel (&laf); c.resized();
        juce::Image img (juce::Image::ARGB, c.getWidth(), c.getHeight(), true, juce::SoftwareImageType());
        { juce::Graphics g (img); g.fillAll (th.card); c.paintEntireComponent (g, true); }
        write (img, name); c.setLookAndFeel (nullptr);
    };
    auto voice = [] (double secs, int kind)   // (a made-up recording: phrases that swell and fall)
    {
        juce::AudioBuffer<float> b (2, (int) (secs * 44100.0)); juce::Random rnd (kind * 7 + 3); double ph = 0, f0 = 220;
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const double t = i / 44100.0, word = std::fmod (t, 0.62 + 0.1 * kind), e = std::sin (juce::MathConstants<double>::pi * juce::jmin (1.0, word / (kind == 0 ? 0.45 : 0.68)));
            if (i % 4410 == 0) f0 = 180.0 + 90.0 * rnd.nextDouble();
            ph += f0 / 44100.0; const double x = (0.5 * std::sin (6.2832 * ph) + 0.25 * std::sin (12.566 * ph) + 0.12 * (rnd.nextDouble() - 0.5)) * e * (0.55 + 0.35 * std::sin (t * 1.7));
            b.setSample (0, i, (float) x); b.setSample (1, i, (float) x * 0.9f);
        }
        return b;
    };
    // several blocks at once
    orderList.onSelect (4); showView (View::Lanes); laneView.refresh();
    { std::vector<LaneView::Blk> some; for (int s = 3; s <= 5; ++s) for (int l = 1; l <= 4; ++l) some.push_back ({ s, l }); laneView.testSelectMany (some); }
    shotMain ("lanes_many");
    // a track is being moved
    laneView.clearUndo();
    {
        const auto a = laneView.testPlace (0, 1, 0.0).withX (70), b = laneView.testPlace (0, 4, 0.0).withX (70).translated (0, -14);
        laneView.mouseDown (workMouse (laneView, a, a, juce::ModifierKeys::leftButtonModifier)); for (int i = 1; i <= 8; ++i) laneView.mouseDrag (workMouse (laneView, a + (b - a) * i / 8, a, juce::ModifierKeys::leftButtonModifier, 1, true));
        shotMain ("lanes_move");
        laneView.mouseDrag (workMouse (laneView, a, a, juce::ModifierKeys::leftButtonModifier, 1, true)); laneView.mouseUp (workMouse (laneView, a, a, juce::ModifierKeys::leftButtonModifier, 1, true));
    }
    // the sample editor on an audio clip
    laneView.addSound (ClipAudio::make ("Take 1", voice (6.4, 0), 44100.0), 1, 5, 0, 0.0);
    laneView.testPickAudio (5, 0);
    editClipSound();
    if (clipEditor != nullptr) { auto& v = clipEditor->testView(); v.setBounds (0, 0, 1300, 560); snap (v, "clip_editor"); clipEditor.reset(); }
    laneView.undo();
    {   // takes on a track, a part of them another take, crossfaded; and a loop that follows the tempo
        std::vector<RecTake> tk; for (int q = 0; q < 3; ++q) { const auto b = voice (7.68 + 0.4, q); RecTake t; t.name = "Take " + juce::String (q + 1); t.lead = 0.2; t.length = 7.68; t.row = 0; t.ch[0].assign (b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples()); tk.push_back (std::move (t)); }
        { RecordPanel::WithSong ws; ws.play = [] (int, bool) {}; ws.stop = [] {}; ws.played = [] { return (juce::int64) 0; }; ws.late = [] { return 0; }; RecordPanel rp (deviceManager, ws); rp.testTakes (tk); rp.plainNames(); snap (rp, "record_takes"); }
        putTakes (tk, 1, 1, 4, 0, song.bpm);
        laneView.testPickAudio (4, 0); laneView.testSplitAudio (laneView.testSlotStart (4) + 32.0);
        laneView.testTake (2); laneView.testCross (true, 0.5f);
        juce::AudioBuffer<float> lp (1, 44100 * 4); lp.clear(); juce::Random rq (3); for (int b = 0; b < 8; ++b) for (int i = 0; i < 9000; ++i) lp.setSample (0, b * 22050 + i, (rq.nextFloat() - 0.5f) * (b % 2 == 0 ? 1.6f : 0.9f) * std::exp (-(float) i / 2500.0f));
        if (auto a = ClipAudio::make ("Breakbeat", std::move (lp), 44100.0)) { laneView.addTakes ({ { a, 0.0 } }, 0, 0.0, 3, 4, 0, 120.0f); laneView.addTakes ({ { a, 0.0 } }, 0, 0.0, 3, 5, 0, 120.0f); }
        laneView.testPickAudio (4, 1); laneView.testZoom (14.0f, 4); shotMain ("clips_takes");
    }
    {   // the window with what was learned
        int ft = 2, fs = 0; for (int t = song.numTracks; --t >= 0;) for (int k = kNumFxSlots; --k >= 0;) if (song.tracks[t].fx[k].type > 0 && song.tracks[t].fx[k].type != kPluginFx && song.leaderOf (t) == t) { ft = t; fs = k; }
        { const juce::ScopedLock sl (song.lock); song.midiMap = { { 1, 21, false, -1, 0 }, { 1, 22, false, 2, 0 }, { 1, 23, false, 2, 1 }, { 1, 36, true, 2, kLearnMute }, { 1, 24, false, ft, fxParamId (fs, 1) }, { 1, 25, false, 3, kLearnSend }, { 1, 44, true, kLearnTransport, 0 } }; }
        showMidiMap(); if (midiWin != nullptr) if (auto* c = midiWin->getContentComponent()) snap (*c, "midi_map"); midiWin.reset();
        { const juce::ScopedLock sl (song.lock); song.midiMap.clear(); }
    }
    orderList.onSelect (4); grid.cursorRow = 24; showView (View::Pattern);
}
