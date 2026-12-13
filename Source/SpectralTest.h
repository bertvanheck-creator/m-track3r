// Self-test of the Spectral effect (0.3.260), run by --test-features: what each part does to test tones, the pitch it finds, the generator, the monitors,
// the delay compensation of the engine and the numbers of the extra effect settings.
#pragma once

namespace tk
{
inline juce::String ftSpectral()
{
    juce::StringArray bad;
    const double sr = 44100.0;
    const int len = 44100 * 2, N = spectral::latencyFor (sr);
    auto num = [] (double v) { return juce::String (v, 2); };
    // a tone: harmonics 1..20 at 1/m, plus noise
    auto tone = [] (double f, float noise) { return [f, noise] (int i) { juce::Random r ((juce::int64) i * 7919 + 3); double s = 0.0; for (int m = 1; m <= 20 && m * f < 20000.0; ++m) s += std::sin (6.283185307179586 * m * f * i / 44100.0) / m; return (float) (0.25 * s) + noise * (r.nextFloat() * 2.0f - 1.0f); }; };
    struct Out { std::vector<float> l, r; float f0 = 0.0f, conf = 0.0f; };
    auto run = [&] (std::function<void (float*)> set, std::function<float (int)> src, float hint = 0.0f)
    {
        EffectSlot s; resetSlot (s, kFxSpectral); if (set) set (s.p);
        EffectProcessor p; p.prepare (sr); p.setType (kFxSpectral); p.setNoteHint (hint);
        Out o; o.l.resize ((size_t) len); o.r.resize ((size_t) len);
        for (int i = 0; i < len; ++i) o.l[(size_t) i] = o.r[(size_t) i] = src (i);
        for (int i = 0; i < len; i += 256) p.process (s.p, o.l.data() + i, o.r.data() + i, juce::jmin (256, len - i), 120.0);
        o.f0 = p.spectralState()->f0; o.conf = p.spectralState()->conf;
        return o;
    };
    // the level (dB) of one frequency in the second half of a sound (Hann window, Goertzel)
    auto at = [] (const std::vector<float>& v, double f)
    {
        const int a = (int) v.size() / 2, n = (int) v.size() - a;
        double re = 0.0, im = 0.0;
        for (int i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos (6.283185307179586 * i / n), ph = 6.283185307179586 * f * (a + i) / 44100.0; re += v[(size_t) (a + i)] * w * std::cos (ph); im += v[(size_t) (a + i)] * w * std::sin (ph); }
        return 20.0 * std::log10 (std::sqrt (re * re + im * im) / (n * 0.25) + 1.0e-12);
    };
    auto input = [&] (std::function<float (int)> src) { std::vector<float> v ((size_t) len); for (int i = 0; i < len; ++i) v[(size_t) i] = i >= N ? src (i - N) : 0.0f; return v; };   // (as late as the effect)
    using namespace spectral;

    // all at 0 dB: the sound itself, a window later
    {
        const auto src = tone (220.0, 0.05f);
        const auto o = run ({}, src);
        float err = 0.0f; for (int i = N * 3; i < len; ++i) err = juce::jmax (err, std::abs (o.l[(size_t) i] - src (i - N)));
        if (err > 2.0e-4f) bad.add ("not transparent at 0 dB (" + juce::String (err, 6) + ")");
        if (std::abs (o.f0 - 220.0f) > 2.0f || o.conf < 0.8f) bad.add ("pitch of 220 Hz: " + num (o.f0) + " sure " + num (o.conf));
        const auto m = run ([] (float* p) { p[pMix] = 0.0f; p[pFund] = 12.0f; p[pNoise] = kOffDb; }, src);
        err = 0.0f; for (int i = N; i < len; ++i) err = juce::jmax (err, std::abs (m.l[(size_t) i] - src (i - N)));
        if (err > 1.0e-6f) bad.add ("mix 0 is not the dry sound (" + juce::String (err, 6) + ")");
    }
    // the pitch of a bass and of a high tone
    for (double f : { 41.2, 55.0, 98.0, 440.0, 880.0 })
    {
        const auto o = run ({}, tone (f, 0.0f));
        if (std::abs (o.f0 / f - 1.0) > 0.01 || o.conf < 0.8f) bad.add ("pitch of " + num (f) + " Hz: " + num (o.f0) + " sure " + num (o.conf));
    }
    {   // manual and MIDI
        const auto m = run ([] (float* p) { p[pPitch] = 1.0f; p[pNote] = 45.0f; }, tone (110.0, 0.0f));
        if (std::abs (m.f0 - 110.0f) > 0.01f) bad.add ("manual pitch " + num (m.f0));
        const auto k = run ([] (float* p) { p[pPitch] = 2.0f; }, tone (110.0, 0.0f), 110.0f);
        if (std::abs (k.f0 - 110.0f) > 0.01f) bad.add ("MIDI pitch " + num (k.f0));
        const auto a = run ([] (float* p) { p[pPitch] = 2.0f; }, tone (110.0, 0.0f), 0.0f);
        if (std::abs (a.f0 - 110.0f) > 1.5f) bad.add ("MIDI without a note does not find the pitch itself (" + num (a.f0) + ")");
    }
    const auto src = tone (220.0, 0.0f);
    const auto in = input (src);
    {   // the even harmonics off: 440 Hz gone, 660 Hz stays
        const auto o = run ([] (float* p) { p[pEven] = kOffDb; }, src);
        const double d2 = at (o.l, 440.0) - at (in, 440.0), d3 = at (o.l, 660.0) - at (in, 660.0), d1 = at (o.l, 220.0) - at (in, 220.0);
        if (d2 > -25.0 || std::abs (d3) > 1.0 || std::abs (d1) > 1.0) bad.add ("even off: 2nd " + num (d2) + " dB, 3rd " + num (d3) + " dB, fundamental " + num (d1) + " dB");
        // and what was taken away is what Monitor minus plays
        const auto x = run ([] (float* p) { p[pEven] = kOffDb; p[pMonitor] = 3.0f; }, src);
        const double x2 = at (x.l, 440.0) - at (in, 440.0), x1 = at (x.l, 220.0) - at (in, 220.0);
        if (std::abs (x2) > 1.0 || x1 > -30.0) bad.add ("monitor minus: 2nd " + num (x2) + " dB, fundamental " + num (x1) + " dB");
    }
    {   // the fundamental up 6 dB, the rest stays
        const auto o = run ([] (float* p) { p[pFund] = 6.0f; }, src);
        const double d1 = at (o.l, 220.0) - at (in, 220.0), d2 = at (o.l, 440.0) - at (in, 440.0);
        if (std::abs (d1 - 6.0) > 0.7 || std::abs (d2) > 0.7) bad.add ("fundamental +6: " + num (d1) + " / 2nd " + num (d2));
        const auto t = run ([] (float* p) { p[pTiltOdd] = -6.0f; }, src);   // 3 is log2 (3) octaves up: -9.5 dB; 5: -13.9 dB
        const double t3 = at (t.l, 660.0) - at (in, 660.0), t5 = at (t.l, 1100.0) - at (in, 1100.0), t2 = at (t.l, 440.0) - at (in, 440.0);
        if (std::abs (t3 + 9.5) > 1.0 || std::abs (t5 + 13.9) > 1.2 || std::abs (t2) > 0.7) bad.add ("tilt odd: 3rd " + num (t3) + ", 5th " + num (t5) + ", 2nd " + num (t2));
    }
    {   // the noise between the harmonics out, the harmonics stay
        const auto nsrc = tone (220.0, 0.08f);
        const auto nin = input (nsrc);
        const auto o = run ([] (float* p) { p[pNoise] = kOffDb; }, nsrc);
        double between = 0.0, between0 = 0.0;
        for (double f : { 330.0, 550.0, 770.0, 1210.0, 2530.0 }) { between += at (o.l, f) / 5.0; between0 += at (nin, f) / 5.0; }
        const double h1 = at (o.l, 220.0) - at (nin, 220.0), h3 = at (o.l, 660.0) - at (nin, 660.0);
        if (between - between0 > -15.0 || std::abs (h1) > 1.5 || std::abs (h3) > 1.5) bad.add ("noise off: between " + num (between - between0) + " dB, harmonics " + num (h1) + " / " + num (h3));
        const auto b = run ([] (float* p) { p[pNoise] = 12.0f; }, nsrc);
        double up = 0.0; for (double f : { 330.0, 550.0, 770.0, 1210.0, 2530.0 }) up += at (b.l, f) / 5.0;
        if (up - between0 < 8.0) bad.add ("noise +12: between " + num (up - between0) + " dB");
    }
    {   // harmonic dynamics: above the threshold a loud tone gets less harmonics
        const auto o = run ([] (float* p) { p[pHarmDyn] = -1.0f; p[pHarmThr] = -40.0f; }, src);
        const double d3 = at (o.l, 660.0) - at (in, 660.0), d1 = at (o.l, 220.0) - at (in, 220.0);
        if (d3 > -6.0 || std::abs (d1) > 1.0) bad.add ("harmonic dynamics: 3rd " + num (d3) + " dB, fundamental " + num (d1));
    }
    {   // the generator: a pure 55 Hz gets partials at 110 and 165 Hz (and a sub at 27.5 Hz)
        auto sine = [] (int i) { return 0.5f * (float) std::sin (6.283185307179586 * 55.0 * i / 44100.0); };
        const auto sin0 = input (sine);
        const auto o = run ([] (float* p) { p[pGenOn] = 1.0f; p[pGenAmt] = 1.0f; p[pGenSub] = 0.5f; }, sine);
        const double f1 = at (o.l, 55.0), h2 = at (o.l, 110.0) - f1, h3 = at (o.l, 165.0) - f1, s = at (o.l, 27.5) - f1, h2in = at (sin0, 110.0) - at (sin0, 55.0);
        bool finite = true; float peak = 0.0f; for (float v : o.l) { finite = finite && std::isfinite (v); peak = juce::jmax (peak, std::abs (v)); }
        if (! finite || peak > 2.0f || h2 < -16.0 || h3 < -20.0 || s < -16.0 || h2in > -60.0) bad.add ("generator: 2nd " + num (h2) + " 3rd " + num (h3) + " sub " + num (s) + " dB (peak " + num (peak) + ")");
        const auto off = run ([] (float* p) { p[pGenOn] = 0.0f; p[pGenAmt] = 1.0f; }, sine);
        if (at (off.l, 110.0) - at (off.l, 55.0) > -60.0) bad.add ("generator off still adds partials");
        const auto plus = run ([] (float* p) { p[pGenOn] = 1.0f; p[pGenAmt] = 1.0f; p[pMonitor] = 2.0f; }, sine);
        if (at (plus.l, 110.0) < at (o.l, 110.0) - 3.0 || at (plus.l, 55.0) > at (o.l, 55.0) - 30.0) bad.add ("monitor plus: not only what is added");
    }
    {   // automatic gain: harmonics down 12 dB, the level comes back
        auto rms = [] (const std::vector<float>& v) { double e = 0.0; const int a = (int) v.size() / 2; for (int i = a; i < (int) v.size(); ++i) e += (double) v[(size_t) i] * v[(size_t) i]; return 10.0 * std::log10 (e / (v.size() - a) + 1.0e-20); };
        const auto o = run ([] (float* p) { p[pHarm] = -12.0f; p[pFund] = -12.0f; p[pAuto] = 1.0f; }, src);
        const auto q = run ([] (float* p) { p[pHarm] = -12.0f; p[pFund] = -12.0f; }, src);
        if (std::abs (rms (o.l) - rms (in)) > 1.0 || rms (q.l) - rms (in) > -9.0) bad.add ("auto gain: " + num (rms (o.l) - rms (in)) + " dB (without: " + num (rms (q.l) - rms (in)) + ")");
    }
    {   // M/S: a sound only in the side passes unchanged at 0 dB
        EffectSlot s; resetSlot (s, kFxSpectral); s.p[pStereo] = 1.0f;
        EffectProcessor p; p.prepare (sr); p.setType (kFxSpectral);
        std::vector<float> L ((size_t) len), R ((size_t) len);
        for (int i = 0; i < len; ++i) { L[(size_t) i] = src (i); R[(size_t) i] = -src (i) * 0.5f; }
        for (int i = 0; i < len; i += 256) p.process (s.p, L.data() + i, R.data() + i, juce::jmin (256, len - i), 120.0);
        float err = 0.0f; for (int i = N * 3; i < len; ++i) err = juce::jmax (err, juce::jmax (std::abs (L[(size_t) i] - src (i - N)), std::abs (R[(size_t) i] + 0.5f * src (i - N))));
        if (err > 2.0e-4f) bad.add ("M/S not transparent (" + juce::String (err, 6) + ")");
    }
    // the engine waits for it: the other lanes are delayed as long as the effect takes
    {
        auto es = std::make_unique<Song>(); Song& q = *es; ftBase (q, 16, 1);
        resetSlot (q.tracks[0].fx[1], kFxSpectral);
        Cell c; c.note = 48; c.inst = 0; q.patterns[0].at (0, 0) = c;
        auto eh = std::make_unique<Engine> (q); eh->prepareToPlay (512, sr); eh->play (0, 0);
        juce::AudioBuffer<float> buf (2, 512);
        for (int i = 0; i < 6; ++i) { buf.clear(); eh->getNextAudioBlock ({ &buf, 0, 512 }); }
        if (eh->pdcLatency() != N) bad.add ("engine latency " + juce::String (eh->pdcLatency()) + " want " + juce::String (N));
        q.tracks[0].fx[1].bypass = true;
        for (int i = 0; i < 2; ++i) { buf.clear(); eh->getNextAudioBlock ({ &buf, 0, 512 }); }
        if (eh->pdcLatency() != 0) bad.add ("engine latency when bypassed " + juce::String (eh->pdcLatency()));
    }
    // the numbers of the settings: 0 .. 11 as before, 12 .. 31 after all of those, none twice
    {
        std::set<int> seen;
        for (int s = 0; s < kNumFxSlots; ++s)
            for (int n = 0; n < kMaxFxParams; ++n)
            {
                const int id = fxParamId (s, n);
                const int old = n < 6 ? 2 + s * 6 + n : 2 + kNumFxSlots * 6 + s * 6 + (n - 6);
                if ((n < 12 && id != old) || fxIdSlot (id) != s || fxIdIndex (id) != n || ! isFxParamId (id) || ! seen.insert (id).second || id >= kMpeLaneBend) bad.add ("parameter number " + juce::String (s) + "/" + juce::String (n));
            }
    }
    return "spectral effect (transparent, pitch, odd/even, tilt, noise, dynamics, generator, monitors, auto gain, M/S, engine latency " + juce::String (N) + ", parameter numbers)"
           + (bad.isEmpty() ? juce::String (" - ok") : " - " + bad.joinIntoString ("; ") + "  FAIL") + "\n";
}

// dev (--shot-spectral <dir>): the full panel and the compact one (a synth's FX page) while a reedy tone with breath plays through the effect
inline void shotSpectral (const juce::File& dir)
{
    using namespace spectral;
    dir.createDirectory();
    auto write = [] (const juce::File& f, const juce::Image& im) { f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat png; if (os.openedOk()) png.writeImageToStream (im, os); };
    struct Look { const char* name; std::function<void (float*)> set; double f0; float breath; };
    const Look looks[] = {
        { "spectral_full", [] (float* p) { p[pEven] = kOffDb; p[pNoise] = -9.0f; p[pFund] = 4.0f; p[pHarmDyn] = -0.4f; p[pGenOn] = 1.0f; p[pGenSub] = 0.35f; }, 98.0, 0.035f },
        { "spectral_default", [] (float*) {}, 196.0, 0.05f },
    };
    for (const auto& lk : looks)
    {
        float prm[kMaxFxParams] {};
        for (int k = 0; k < effectDef (kFxSpectral).numParams; ++k) prm[k] = effectDef (kFxSpectral).params[k].def;
        lk.set (prm);
        auto proc = std::make_shared<EffectProcessor>(); proc->prepare (44100.0); proc->setType (kFxSpectral);
        juce::Random rnd (5);
        std::vector<float> L (256), R (256);
        double ph = 0.0;
        for (int done = 0; done < 44100 * 2; done += 256)
        {
            for (int i = 0; i < 256; ++i)
            {
                ph += 6.283185307179586 * lk.f0 / 44100.0;
                double s = 0.0; for (int m = 1; m <= 24; ++m) s += std::sin (m * ph) / (m * (m % 2 == 0 ? 1.4 : 1.0));
                L[(size_t) i] = R[(size_t) i] = (float) (0.22 * s) + lk.breath * (rnd.nextFloat() * 2.0f - 1.0f);
            }
            proc->process (prm, L.data(), R.data(), 256, 120.0);
        }
        for (bool tiny : { false, true })
        {
            FxPanel panel (kFxSpectral, tiny);
            panel.get = [&prm] (int k) { return prm[juce::jlimit (0, kMaxFxParams - 1, k)]; };
            panel.set = [&prm] (int k, float v) { prm[juce::jlimit (0, kMaxFxParams - 1, k)] = v; };
            panel.getBypass = [] { return false; };
            panel.setBypass = [] (bool) {};
            panel.scope = [proc] { return proc->fxScope(); };
            panel.bpm = [] { return 120.0f; };
            panel.slotName = "FX 1";
            panel.setVisible (true);   // (a compact panel only follows the sound while it is visible)
            panel.refresh();
            write (dir.getChildFile (juce::String (lk.name) + (tiny ? "_compact.png" : ".png")), panel.createComponentSnapshot (panel.getLocalBounds(), true, tiny ? 2.0f : 1.5f));
        }
    }
}
} // namespace tk
