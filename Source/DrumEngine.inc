// Engine::renderDrum: one hit of the drum synth (engine 8 of a synth instrument, 0.3.271), added to l / r. Included by Engine.cpp.
// The sound itself is drum::Hit (DrumSynth.h); here is what every voice of the engine does: the delay of the note, the ticks of its command,
// the pitch of slides and vibrato, the volume commands, the cut. A hit always rings out; only its pad's note-off mode, its choke group, a
// cut or a new hit of the same pad let it go (stage 3).
void Engine::renderDrum (Voice& v, const Instrument& in, float* l, float* r, int n)
{
    if (v.drPad < 0 || v.drPad >= drum::kPads) { v.active = false; return; }
    const auto& pd = in.dPads[(size_t) v.drPad];
    auto& h = v.dr;
    const float fs = (float) (sr * osNow);
    const float nzG = osNow > 1 ? std::sqrt ((float) osNow) : 1.0f;   // (white noise keeps its level in the audible band)
    constexpr float kMakeUp = 2.0f;   // (the gain of an instrument starts at 0.5: there a pad plays at its own level)
    bool prepared = false;
    float env = v.level;
    const float envK = 1.0f - std::exp (-1.0f / (0.03f * fs));
    for (int i = 0; i < n; ++i)
    {
        if (v.delayLeft > 0) { --v.delayLeft; if (v.cutLeft > 0) --v.cutLeft; continue; }
        if (v.tickLen > 0 && --v.tickLeft <= 0)
        {
            v.tickLeft += v.tickLen;
            ++v.tickIdx;
            onTick (v);
        }
        if (! h.started)
        {
            drum::StartInfo si;
            si.vel = v.vol; si.semis = v.drSemis; si.seed = v.rng ^ (unsigned) (v.id * 2654435761ull);
            h.start (pd, si);
            prepared = false;
        }
        if (! prepared) { h.prepare (pd, fs); prepared = true; }
        if (v.slideRate != 1.0) v.pitchMul *= v.slideRate;
        const double pm = v.pitchMul * v.arpMul * v.mpeBend * v.fxMul;
        if (v.fxAmpS != v.fxAmp) { v.fxAmpS += (v.fxAmp - v.fxAmpS) * (0.02f / (float) osNow); if (std::abs (v.fxAmp - v.fxAmpS) < 1.0e-4f) v.fxAmpS = v.fxAmp; }
        if (v.mpeGlide)
        {
            const float k = juce::jmin (1.0f, 250.0f / fs);
            v.mpeAmp += (v.mpeAmpTo - v.mpeAmp) * k; v.mpeFilt += (v.mpeFiltTo - v.mpeFilt) * k;
            if (std::abs (v.mpeAmpTo - v.mpeAmp) < 1.0e-4f && std::abs (v.mpeFiltTo - v.mpeFilt) < 1.0e-4f) { v.mpeAmp = v.mpeAmpTo; v.mpeFilt = v.mpeFiltTo; v.mpeGlide = false; }
        }
        float sL = 0.0f, sR = 0.0f;
        if (! h.next (pd, pm, nzG, v.stage == 3, v.relFast, sL, sR)) { v.level = 0.0f; v.active = false; return; }
        const float amp = in.gain * kMakeUp * v.mpeAmp * v.fxAmpS;
        l[i] += sL * amp * v.gl;
        r[i] += sR * amp * v.gr;
        const float a = juce::jmax (std::abs (sL), std::abs (sR));   // (how loud the pad sounds, for the lights of the pads)
        env = a > env ? a : env + (a - env) * envK;
        if (v.cutLeft > 0 && --v.cutLeft == 0)
            beginRelease (v, false);
    }
    v.level = juce::jlimit (0.0f, 1.0f, env);
}
