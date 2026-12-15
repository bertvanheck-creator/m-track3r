// Engine::renderAnalog: one voice of the analog engine (engine 4 of a synth instrument), added to l / r. Included by Engine.cpp.
// Signal path:  oscillator 1 (+FM from 2) + oscillator 2 (mix, ring or hard-synced) + sub + noise -> drive -> filter 1 (ladder / SVF) -> filter 2
// (serial or parallel) -> drive -> amplifier envelope -> tone / width / pan -> chorus.   Modulation and filter coefficients run every kCtl samples.
void Engine::renderAnalog (Voice& v, const Instrument& in, float* l, float* r, int n)
{
    const double vsr = sr * osNow;   // the rate this voice renders at (oversampling)
    const float nzG = osNow > 1 ? std::sqrt ((float) osNow) : 1.0f;
    using namespace va;
    auto& S = v.vs;
    const float ekm = envKeyMul (in, v.note);
    const float srf = (float) vsr;
    const int nUni = juce::jlimit (1, kMaxUni, in.uniVoices);
    const float uniScale = MathConstants<float>::sqrt2 / std::sqrt ((float) nUni);
    const double octMul = std::pow (2.0, (double) in.octave + (double) in.semi1 / 12.0 + (double) in.fine1 / 1200.0);
    const double ratio2 = std::pow (2.0, ((double) in.semi2 + (double) in.fine2 / 100.0) / 12.0);
    const int w1 = juce::jlimit (0, 4, (int) in.wave), w2 = juce::jlimit (0, 4, (int) in.wave2), wSub = juce::jlimit (0, 3, in.subWave);
    float* dly = vaDly.data() + (size_t) (&v - voices.data()) * (size_t) kDlyLen;

    // detune, spread and stereo position of the unison voices (oscillator 2 mirrors oscillator 1, so the two do not beat in lock-step)
    double uniMul[kMaxUni];
    float uL1[kMaxUni], uR1[kMaxUni], uL2[kMaxUni], uR2[kMaxUni];
    for (int k = 0; k < nUni; ++k)
    {
        const double u = nUni > 1 ? (double) k / (nUni - 1.0) : 0.0;
        uniMul[k] = nUni > 1 ? std::exp2 ((u - 0.5) * 2.0 * in.uniDetune / 1200.0) : 1.0;
        if (nUni > 1 && in.uniStack > 0)
        {
            if (in.uniStack == 1 && (k & 1) != 0) uniMul[k] *= 2.0;
            else if (in.uniStack == 2 && k % 3 == 1) uniMul[k] *= 2.0;
            else if (in.uniStack == 2 && k % 3 == 2) uniMul[k] *= 3.0;
            else if (in.uniStack == 3 && (k & 1) != 0) uniMul[k] *= 0.5;
        }
        const float pan = nUni > 1 ? (float) (u * 2.0 - 1.0) * in.uniSpread : 0.0f;
        const float ang = (pan + 1.0f) * MathConstants<float>::pi * 0.25f;
        uL1[k] = std::cos (ang); uR1[k] = std::sin (ang);
        uL2[k] = uR1[k]; uR2[k] = uL1[k];
    }

    // a note starts: the part tolerances of this note, the start phases, the chorus delay line
    if (! S.init)
    {
        S.init = true;
        std::fill (dly, dly + kDlyLen, 0.0f);
        const float tol = in.vaTol;
        S.tolP1 = tol * 0.07f * rnd11 (v.rng); S.tolP2 = tol * 0.07f * rnd11 (v.rng);      // semitones (7 cents)
        S.tolCut = tol * 0.15f * rnd11 (v.rng); S.tolRes = tol * 0.08f * rnd11 (v.rng);
        S.tolLvl = 1.0f + tol * 0.1f * rnd11 (v.rng); S.tolT = 1.0f + tol * 0.08f * rnd11 (v.rng); S.tolPw = tol * 0.03f * rnd11 (v.rng);
        for (int k = 0; k < kMaxUni; ++k)
        {
            if (in.vaFree != 0) { S.p1[k] = 0.5 + 0.5 * (double) rnd11 (v.rng); S.p2[k] = 0.5 + 0.5 * (double) rnd11 (v.rng); }
            else { S.p1[k] = k == 0 ? 0.0 : std::fmod (k * 0.6180339887, 1.0); S.p2[k] = k == 0 ? 0.0 : std::fmod (k * 0.6180339887 + 0.31, 1.0); }
            S.sl[k].p = S.p2[k];
        }
        if (in.vaFree != 0) { S.lfoPh[0] = 0.5 + 0.5 * (double) rnd11 (v.rng); S.lfoPh[1] = 0.5 + 0.5 * (double) rnd11 (v.rng); }
        for (int j = 0; j < 2; ++j)
        {
            S.lfoPrev[j] = rnd11 (v.rng); S.lfoNext[j] = rnd11 (v.rng);
            S.drA[j] = S.drAto[j] = rnd11 (v.rng); S.drB[j] = S.drBto[j] = rnd11 (v.rng);
        }
        for (int j = 0; j < 3; ++j) S.cph[j] = 0.5 + 0.5 * (double) rnd11 (v.rng);
        S.ctl = 0;
    }
    // block constants
    const float tT = S.tolT;
    const float kAtk = in.attack > 0.0f ? 1.0f - std::exp (-1.466f / (in.attack * ekm * tT * srf)) : 1.0f;   // RC charge toward 1.3: reaches 1 after `attack`
    const float kDec = 1.0f - std::exp (-4.6f / (juce::jmax (in.decay * ekm * tT, 0.001f) * srf));          // within 1 % of the sustain after `decay`
    const float kRel = 1.0f - std::exp (-6.9f / (juce::jmax (in.release * ekm * tT, 0.002f) * srf));        // -60 dB after `release`
    // a slope that bulges upward is still loud close to its end: it runs on further before it counts as over
    const float endD = in.envCurveD > 0.0f ? Instrument::envBendK (in.envCurveD) : 1.0f, endR = in.envCurveR > 0.0f ? Instrument::envBendK (in.envCurveR) : 1.0f;
    const float fkAtk = 1.0f - std::exp (-1.466f * kCtl / (juce::jmax (in.fltAtk * tT, 0.0005f) * srf));
    const float fkDec = 1.0f - std::exp (-4.6f * kCtl / (juce::jmax (in.fltDecay * tT, 0.002f) * srf));
    const float fkRel = 1.0f - std::exp (-6.9f * kCtl / (juce::jmax (in.fltRel * tT, 0.002f) * srf));
    const float penvK = in.pitchTime > 0.0f ? (float) std::exp (-3.0 * kCtl / (in.pitchTime * vsr)) : 0.0f;
    const double glideK = in.glide > 0.0f ? std::exp (-3.0 * kCtl / ((double) in.glide * vsr)) : 0.0;
    const bool lfo1On = in.lfoDepth > 0.0f, lfo2On = in.lfo2Depth > 0.0f;
    // 0.3.258: rows of the matrix that move a setting by its key (the only rows this engine reads). Their sources: LFO 1 / 2 of this engine, velocity, key, the random
    // value of the note and the macros (the other sources give 0 here). What a row adds is left in v.mmKey; renderVoice moves the setting with it.
    int kRow[modsys::kRows]; int kN = 0; bool kL1 = false, kL2 = false;
    for (int k = 0; k < modsys::kRows; ++k)
        if (modsys::isKeyDst (in.mmDst[k]) && in.mmSrc[k] > 0 && in.mmSrc[k] < modsys::SrcCount && in.mmAmt[k] != 0.0f)
        {
            kRow[kN++] = k;
            const int a = in.mmSrc[k], b = in.mmVia[k];
            kL1 = kL1 || a == modsys::SrcLfo1 || b == modsys::SrcLfo1; kL2 = kL2 || a == modsys::SrcLfo2 || b == modsys::SrcLfo2;
        }
    const bool whOn = v.wheel > 0.0f && ! wheelInMatrix (in); const double whInc = kWheelVib / vsr;   // (0.3.266)
    if (kN > 0 && ! v.mmKeyRnd) { v.mmKeyRnd = true; v.mrand = rnd11 (v.rng); }
    const double lfo1Inc = in.lfoRate * kCtl / vsr, lfo2Inc = in.lfo2Rate * kCtl / vsr;
    const float fadeInc = in.lfoFade > 0.0f ? (float) (kCtl / ((double) in.lfoFade * vsr)) : 0.0f;
    const int l1s = juce::jlimit (0, 6, in.lfoShape), l2s = juce::jlimit (0, 6, in.lfo2Shape);
    const int l1t = (int) in.lfoTarget, l2t = in.lfo2Target;
    const bool ringOn = in.osc2Mode == 1;
    const bool lfo2Mix = lfo2On && l2t == 6;
    const bool needO2 = in.mix2 > 0.0f || in.fmAmount > 0.0f || in.fmEnv > 0.0f || lfo2Mix;
    const bool syncOn = in.osc2Mode == 2 && needO2 && w2 != 4;
    const bool subOn = in.subLevel > 0.0f, noiseOn = in.noiseLevel > 0.0f;
    const float sumLv = in.lvl1 + (ringOn ? 0.0f : juce::jmax (in.mix2, lfo2Mix ? 0.5f : 0.0f)) + in.subLevel + in.noiseLevel;
    const float mixNorm = 1.0f / (0.5f + 0.5f * juce::jmax (sumLv, 0.5f));
    const bool stereoF = nUni > 1 && in.uniSpread > 0.001f;
    const int nCh = stereoF ? 2 : 1;
    const int fType = juce::jlimit (0, 6, in.vaFilt), f2Type = juce::jlimit (0, 3, in.vaFilt2);
    const bool f2Par = in.vaFilt2Mode == 1;
    const bool fdOn = in.fltDrive > 0.0f;
    const float fdG = 1.0f + in.fltDrive * 6.0f, fdN = 1.0f / fastTanh (fdG);
    const float vVel = in.ampVel != 1.0f ? 1.0f + in.ampVel * (v.vol - 1.0f) : v.vol;
    const float fcMax = (float) juce::jmin (20000.0, vsr * 0.45);
    const bool tiltOn = in.tilt != 0.0f, widthOn = in.width != 1.0f;
    const float tiltA = 1.0f - std::exp (-MathConstants<float>::twoPi * 700.0f / srf), tiltLo = std::exp2 (-in.tilt), tiltHi = std::exp2 (in.tilt);
    const bool chOn = in.vaChorus > 0.0f;
    const float chMix = in.vaChorus, chDry = 1.0f - 0.45f * chMix, chWet = 0.75f * chMix;
    const int evSlow = juce::jmax (1, (int) (vsr / kCtl * 1.1)), evFast = juce::jmax (1, (int) (vsr / kCtl * 0.21));
    const float kSlow = 1.0f - std::exp (-(float) kCtl / (0.35f * srf)), kFast = 1.0f - std::exp (-(float) kCtl / (0.06f * srf));
    const float msToSmp = srf / 1000.0f;

    // control-rate values (recomputed every kCtl samples)
    auto& m1 = S.m1; auto& m2 = S.m2; auto& cdInc = S.cdInc;
    float& ampModC = S.ampModC; float& panModC = S.panModC; float& driveModC = S.driveModC; float& pw1 = S.pw1; float& pw2 = S.pw2; float& mix2e = S.mix2e; float& fmIdx = S.fmIdx;
    LadderK& lk = S.lk; SvfK& sk1 = S.sk1; SvfK& sk2 = S.sk2;

    auto ctlUpdate = [&]
    {
        if (v.fenv > 0.5f)   // a note starts or a retrigger fires: the filter envelope starts over (the engine sets fenv to 1 for that)
        {
            v.fenv = 0.0f;
            S.fe = in.fltAtk <= 0.0f ? 1.0f : 0.0f; S.fst = in.fltAtk <= 0.0f ? 1 : 0;
        }
        float pitchC = 0.0f, pitch2 = 0.0f, filtOct = 0.0f, resoMod = 0.0f, fmMul = 1.0f, pwMod = 0.0f, mixMod = 0.0f;
        ampModC = 1.0f; panModC = 0.0f; driveModC = 0.0f;
        const float fade = fadeInc > 0.0f ? (S.fadeLvl = juce::jmin (1.0f, S.fadeLvl + fadeInc)) : 1.0f;
        auto runLfo = [&] (int j, double inc, int shape) -> float
        {
            S.lfoPh[j] += inc;
            if (S.lfoPh[j] >= 1.0)
            {
                S.lfoPh[j] -= std::floor (S.lfoPh[j]);
                S.lfoPrev[j] = S.lfoNext[j]; S.lfoNext[j] = rnd11 (v.rng);
            }
            return lfoValue (shape, S.lfoPh[j], S.lfoPrev[j], S.lfoNext[j]);
        };
        float kLv1 = 0.0f, kLv2 = 0.0f;   // (the LFO values the key rows read)
        if (lfo1On || kL1)
        {
            const float lv = runLfo (0, lfo1Inc, l1s), d = in.lfoDepth * fade;
            kLv1 = lv * fade;
            if (lfo1On)
            switch (l1t)
            {
                case 0: pitchC += lv * d * 3.0f; break;
                case 1: filtOct += lv * d * 3.0f; break;
                case 2: ampModC *= 1.0f - d * (0.5f - 0.5f * lv); break;
                case 3: pwMod += lv * d * 0.4f; break;
                case 4: fmMul += lv * d; break;
                case 5: resoMod += lv * d * 0.5f; break;
                case 6: panModC += lv * d; break;
                default: driveModC += lv * d * 0.5f; break;
            }
        }
        if (lfo2On || kL2)
        {
            const float lv = runLfo (1, lfo2Inc, l2s), d = in.lfo2Depth * fade;
            kLv2 = lv * fade;
            if (lfo2On)
            switch (l2t)
            {
                case 0: pwMod += lv * d * 0.4f; break;
                case 1: pitchC += lv * d * 3.0f; break;
                case 2: filtOct += lv * d * 3.0f; break;
                case 3: ampModC *= 1.0f - d * (0.5f - 0.5f * lv); break;
                case 4: panModC += lv * d; break;
                case 5: pitch2 += lv * d * 3.0f; break;
                case 6: mixMod += lv * d * 0.5f; break;
                case 7: resoMod += lv * d * 0.5f; break;
                case 8: driveModC += lv * d * 0.5f; break;
                default: fmMul += lv * d; break;
            }
        }
        for (int q = 0; q < kN; ++q)
        {
            auto src = [&] (int s) -> float
            {
                switch (s)
                {
                    case modsys::SrcLfo1: return kLv1;
                    case modsys::SrcLfo2: return kLv2;
                    case modsys::SrcVel: return juce::jlimit (0.0f, 1.0f, v.vol);
                    case modsys::SrcKey: return juce::jlimit (-1.0f, 1.0f, (float) (v.note - 60) / 60.0f);
                    case modsys::SrcRand: return v.mrand;
                    case modsys::SrcWheel: return v.wheel;
                    case modsys::SrcMacro1: case modsys::SrcMacro2: case modsys::SrcMacro3: case modsys::SrcMacro4: return juce::jlimit (0.0f, 1.0f, in.macro[s - modsys::SrcMacro1]);
                    default: return 0.0f;
                }
            };
            const int k = kRow[q];
            float x = src (in.mmSrc[k]) * juce::jlimit (-1.0f, 1.0f, in.mmAmt[k]);
            if (in.mmVia[k] > 0 && in.mmVia[k] < modsys::SrcCount) x *= src (in.mmVia[k]);
            v.mmKey[k] = x;
        }

        // filter envelope (attack toward 1.3, decay to the sustain level, release to 0)
        if (v.stage == 3 && S.fst != 3) S.fst = 3;
        switch (S.fst)
        {
            case 0: S.fe += (1.3f - S.fe) * fkAtk; if (S.fe >= 1.0f) { S.fe = 1.0f; S.fst = 1; } break;
            case 1: S.fe += (in.fltSus - S.fe) * fkDec; if (S.fe - in.fltSus < 0.002f) { S.fe = in.fltSus; S.fst = 2; } break;
            case 2: S.fe = in.fltSus; break;
            default: S.fe += (0.0f - S.fe) * fkRel; break;
        }

        // pitch: envelope, glide, drift
        v.penv *= penvK;
        const float penvS = in.pitchEnv * v.penv;
        float glideSemis = 0.0f;
        if (v.glideLog != 0.0) { glideSemis = (float) (v.glideLog * 12.0); v.glideLog *= glideK; if (std::abs (v.glideLog) < 1.0e-5) v.glideLog = 0.0; }
        float dr1 = 0.0f, dr2 = 0.0f;
        if (in.vaDrift > 0.0f)
        {
            if (S.drCnt % evSlow == 0) { S.drAto[0] = rnd11 (v.rng); S.drAto[1] = rnd11 (v.rng); }
            if (S.drCnt % evFast == 0) { S.drBto[0] = rnd11 (v.rng); S.drBto[1] = rnd11 (v.rng); }
            for (int j = 0; j < 2; ++j) { S.drA[j] += (S.drAto[j] - S.drA[j]) * kSlow; S.drB[j] += (S.drBto[j] - S.drB[j]) * kFast; }
            dr1 = in.vaDrift * (0.10f * S.drA[0] + 0.025f * S.drB[0]);   // semitones: up to +-10 cents slow, +-2.5 cents quick
            dr2 = in.vaDrift * (0.10f * S.drA[1] + 0.025f * S.drB[1]);
        }
        ++S.drCnt;
        const float common = penvS + pitchC + glideSemis;
        const double f1 = std::exp2 ((double) (common + dr1 + S.tolP1) / 12.0);
        const double f2 = std::exp2 ((double) (common + dr2 + S.tolP2 + pitch2 + in.pitchEnv2 * v.penv) / 12.0) * ratio2;
        for (int k = 0; k < nUni; ++k) { m1[k] = f1 * uniMul[k]; m2[k] = f2 * uniMul[nUni - 1 - k]; }
        pw1 = juce::jlimit (0.05f, 0.95f, in.pulseW + S.tolPw + pwMod);
        pw2 = juce::jlimit (0.05f, 0.95f, in.pulseW2 - S.tolPw + pwMod);
        mix2e = juce::jlimit (0.0f, 1.0f, in.mix2 + mixMod);
        {
            const float fa = juce::jmax (0.0f, in.fmAmount + in.fmEnv * S.fe) * juce::jmax (0.0f, fmMul);
            fmIdx = fa * fa * 1.5f;
        }

        // filters
        float oct = in.fltEnv * 6.0f * S.fe + filtOct + in.fltKey * (float) (v.note - 60) / 12.0f + S.tolCut + v.mpeFilt;
        if (in.fltVel != 0.0f) oct += in.fltVel * 3.0f * (v.vol - 1.0f);
        const float fc = juce::jlimit (20.0f, fcMax, in.cutoff * std::exp2 (oct));
        v.wCut = fType < 6 ? fc : 0.0f;
        const float res = juce::jlimit (0.0f, 1.0f, in.reso + S.tolRes + resoMod);
        const float push = 1.0f + 2.0f * in.fltDrive;   // (0.3.263: the filter drive also drives the filter circuit itself)
        if (fType == 0 || fType == 1) lk.set (fc, srf, res, fType == 0 ? 4 : 3, 0.2f * push);
        else if (fType < 6) sk1.set (fc, srf, res, 0.15f * push);
        if (f2Type > 0) sk2.set (juce::jlimit (20.0f, fcMax, fc * std::exp2 (in.vaFilt2Off)), srf, in.vaReso2);

        // chorus: three delay taps, each moved by its own slow modulator
        if (chOn)
        {
            static const double rate[3] = { 0.47, 0.61, 0.19 };
            for (int j = 0; j < 3; ++j) { S.cph[j] += rate[j] * kCtl / vsr; S.cph[j] -= std::floor (S.cph[j]); }
            const float depth = 0.35f + 0.65f * chMix;
            const float t0 = (11.0f + 2.6f * depth * (float) std::sin (6.283185307179586 * S.cph[0])) * msToSmp;
            const float t1 = (9.5f - 2.6f * depth * (float) std::sin (6.283185307179586 * S.cph[1])) * msToSmp;
            const float t2 = (14.0f + 1.6f * depth * (float) std::sin (6.283185307179586 * S.cph[2])) * msToSmp;
            const float lim = (float) (kDlyLen - 4);
            const float cdT[3] = { juce::jlimit (4.0f, lim, t0), juce::jlimit (4.0f, lim, t1), juce::jlimit (4.0f, lim, t2) };
            for (int j = 0; j < 3; ++j) { if (S.cd[j] == 0.0f) S.cd[j] = cdT[j]; cdInc[j] = (cdT[j] - S.cd[j]) / (float) kCtl; }
        }
    };

    for (int i = 0; i < n; ++i)
    {
        if (v.delayLeft > 0) { --v.delayLeft; if (v.cutLeft > 0) --v.cutLeft; continue; }

        if (v.tickLen > 0 && --v.tickLeft <= 0)
        {
            v.tickLeft += v.tickLen;
            ++v.tickIdx;
            onTick (v);
        }
        if (v.slideRate != 1.0) v.pitchMul *= v.slideRate;
        double base = v.step * v.pitchMul * v.arpMul * v.mpeBend * v.fxMul * v.lyMul * octMul;
        if (whOn) { base *= wheelVibrato (v); v.whPh += whInc; if (v.whPh > 6.283185307179586) v.whPh -= 6.283185307179586; }

        // amplifier envelope: analogue-style curves (the attack charges toward 1.3 and is cut at 1, decay and release are exponential)
        switch (v.stage)
        {
            case 0: v.level += (1.3f - v.level) * kAtk; if (v.level >= 1.0f) { v.level = 1.0f; v.stage = 1; } break;
            case 1: v.level += (in.sustain - v.level) * kDec; if (v.level - in.sustain < 0.002f * endD) { v.level = in.sustain; v.stage = 2; } break;
            case 2: v.level = in.sustain; if (v.level <= 1.0e-4f && v.retrigTicks == 0) { v.active = false; return; } break;
            default:
                if (v.relFast) v.level -= v.relStep; else v.level += (0.0f - v.level) * kRel;
                if (v.level <= (v.relFast ? 0.0f : 1.0e-3f * endR)) { v.active = false; return; }
                break;
        }

        if (S.ctl <= 0) { ctlUpdate(); S.ctl = kCtl; }
        --S.ctl;

        // oscillators
        float aL = 0.0f, aR = 0.0f;
        for (int k = 0; k < nUni; ++k)
        {
            const double d1 = base * m1[k], d2 = base * m2[k];
            const double pp1 = S.p1[k];
            const double n1 = pp1 + d1;
            const bool wraps = n1 >= 1.0;                              // the master's cycle ends within this step: where, as a fraction of it
            const double ws = wraps ? juce::jlimit (0.0, 1.0, (1.0 - pp1) / d1) : 0.0;
            float o2 = 0.0f;
            if (needO2) o2 = syncOn ? S.sl[k].step (w2, pw2, d2, wraps, ws) : wave (w2, S.p2[k], d2, pw2, v.rng) * (w2 == 4 ? nzG : 1.0f);
            double pm = pp1;
            if (fmIdx > 0.0005f) { pm += (double) (fmIdx * S.o2prev[k]); pm -= std::floor (pm); }
            const float o1 = wave (w1, pm, d1, pw1, v.rng) * (w1 == 4 ? nzG : 1.0f);
            S.o2prev[k] = o2;
            S.p1[k] = wraps ? n1 - 1.0 : n1;
            if (! syncOn) { double n2 = S.p2[k] + d2; if (n2 >= 1.0) n2 -= 1.0; S.p2[k] = n2; }
            if (ringOn)
            {
                const float s1 = in.lvl1 * o1 * (1.0f - mix2e + mix2e * o2);
                aL += s1 * uL1[k]; aR += s1 * uR1[k];
            }
            else
            {
                const float s1 = in.lvl1 * o1, s2 = mix2e * o2;
                aL += s1 * uL1[k] + s2 * uL2[k]; aR += s1 * uR1[k] + s2 * uR2[k];
            }
        }
        float sL = aL * uniScale, sR = aR * uniScale;
        float extra = 0.0f;
        if (subOn)
        {
            S.pSub += base * (in.subOct == 2 ? 0.25 : 0.5); if (S.pSub >= 1.0) S.pSub -= 1.0;
            extra += in.subLevel * wave (wSub, S.pSub, base * 0.5, 0.5, v.rng);
        }
        if (noiseOn)
        {
            float w = v.nzHeld;
            if (v.nzLeft > 0) --v.nzLeft;
            else
            {
                w = rnd11 (v.rng);
                if (in.noiseColor == 1) { v.nz0 = 0.99886f * v.nz0 + w * 0.0555179f; v.nz1 = 0.99332f * v.nz1 + w * 0.0750759f; v.nz2 = 0.96900f * v.nz2 + w * 0.1538520f; w = (v.nz0 + v.nz1 + v.nz2 + w * 0.1848f) * 0.9f; }
                else if (in.noiseColor == 2) { v.nz0 = (v.nz0 + 0.02f * w) / 1.02f; w = juce::jlimit (-1.0f, 1.0f, v.nz0 * 8.0f); }
                else if (in.noiseColor == 3) { const float x = w; w = (x - v.nzPrev) * 0.7f; v.nzPrev = x; }
                v.nzHeld = w; v.nzLeft = osNow - 1;
            }
            extra += in.noiseLevel * w;
        }
        sL = (sL + extra) * mixNorm;
        sR = (sR + extra) * mixNorm;

        // filters
        float* ch[2] = { &sL, &sR };
        for (int c = 0; c < nCh; ++c)
        {
            float x = *ch[c];
            if (fdOn) x = song.hqSound ? v.shF[c].tanh ((double) x * fdG) * fdN : fastTanh (x * fdG) * fdN;
            float y = x;
            if (fType <= 1) y = S.lad[c].process (lk, x);
            else if (fType < 6)
            {
                float lp, bp, hp;
                const bool band = fType >= 4;   // (band-pass and notch: the level inside follows the damping, see SvfS)
                S.f1[c].run (sk1, x, lp, bp, hp, band ? sk1.k : 1.0f);
                y = fType == 2 ? lp : fType == 3 ? hp : fType == 4 ? bp : x - bp;   // 5: notch = what the band-pass leaves
            }
            if (f2Type > 0)
            {
                float lp, bp, hp;
                S.f2[c].run (sk2, f2Par ? x : y, lp, bp, hp, f2Type == 3 ? sk2.k : 1.0f);
                const float y2 = f2Type == 1 ? lp : f2Type == 2 ? hp : bp;
                y = f2Par ? 0.7f * (y + y2) : y2;
            }
            *ch[c] = y;
        }
        if (nCh == 1) sR = sL;

        // drive
        if (in.drive > 0.0f || driveModC != 0.0f)
        {
            const float dg = 1.0f + juce::jlimit (0.0f, 1.0f, in.drive + driveModC) * 9.0f, dn = 1.0f / fastTanh (dg);
            if (song.hqSound)
            {
                float* ch[2] = { &sL, &sR };
                const float b = fastTanh (0.35f);
                for (int c = 0; c < 2; ++c)
                {
                    const double x = (double) *ch[c] * dg;
                    *ch[c] = in.driveMode == 0 ? v.shD[c].tanh (x) * dn : in.driveMode == 1 ? v.shD[c].clip (x) : in.driveMode == 2 ? v.shD[c].fold (x * 1.2) : (v.shD[c].tanh (x + 0.35) - b) * dn;
                }
            }
            else if (in.driveMode == 0) { sL = fastTanh (sL * dg) * dn; sR = fastTanh (sR * dg) * dn; }
            else if (in.driveMode == 1) { sL = juce::jlimit (-1.0f, 1.0f, sL * dg); sR = juce::jlimit (-1.0f, 1.0f, sR * dg); }
            else if (in.driveMode == 2) { sL = std::sin (sL * dg * 1.2f); sR = std::sin (sR * dg * 1.2f); }
            else { const float b = fastTanh (0.35f); sL = (fastTanh (sL * dg + 0.35f) - b) * dn; sR = (fastTanh (sR * dg + 0.35f) - b) * dn; }
        }
        if (panModC != 0.0f) { sL *= 1.0f - juce::jmax (0.0f, panModC); sR *= 1.0f + juce::jmin (0.0f, panModC); }
        if (tiltOn)
        {
            v.tl[0] += tiltA * (sL - v.tl[0]); v.tl[1] += tiltA * (sR - v.tl[1]);
            sL = v.tl[0] * tiltLo + (sL - v.tl[0]) * tiltHi;
            sR = v.tl[1] * tiltLo + (sR - v.tl[1]) * tiltHi;
        }
        if (widthOn) { const float m = 0.5f * (sL + sR), sd = 0.5f * (sL - sR) * in.width; sL = m + sd; sR = m - sd; }

        // ensemble chorus: the mono sum goes into a delay line, three moving taps come back out spread over left and right
        if (chOn)
        {
            dly[S.dW] = 0.5f * (sL + sR);
            float tap[3];
            for (int j = 0; j < 3; ++j)
            {
                S.cd[j] += cdInc[j];
                const int di = (int) S.cd[j];
                const float fr = S.cd[j] - (float) di;
                const float b0 = dly[(S.dW - di) & (kDlyLen - 1)], b1 = dly[(S.dW - di - 1) & (kDlyLen - 1)];
                tap[j] = b0 + (b1 - b0) * fr;
            }
            S.dW = (S.dW + 1) & (kDlyLen - 1);
            sL = sL * chDry + chWet * (0.62f * tap[0] + 0.38f * tap[2]);
            sR = sR * chDry + chWet * (0.62f * tap[1] + 0.38f * tap[2]);
        }

        if (v.fxAmpS != v.fxAmp) { v.fxAmpS += (v.fxAmp - v.fxAmpS) * (0.02f / (float) osNow); if (std::abs (v.fxAmp - v.fxAmpS) < 1.0e-4f) v.fxAmpS = v.fxAmp; }
        if (v.mpeGlide)   // (the pressure of a held Hall-effect key, 0.3.269: there in some 10 ms)
        {
            const float k = juce::jmin (1.0f, 250.0f / (float) (sr * osNow));
            v.mpeAmp += (v.mpeAmpTo - v.mpeAmp) * k; v.mpeFilt += (v.mpeFiltTo - v.mpeFilt) * k;
            if (std::abs (v.mpeAmpTo - v.mpeAmp) < 1.0e-4f && std::abs (v.mpeFiltTo - v.mpeFilt) < 1.0e-4f) { v.mpeAmp = v.mpeAmpTo; v.mpeFilt = v.mpeFiltTo; v.mpeGlide = false; }
        }
        const float amp = envOutput (in, v.stage, v.level, v.relRaw, v.relOut, v.relFast) * vVel * in.gain * ampModC * S.tolLvl * v.mpeAmp * v.fxAmpS;
        l[i] += sL * amp * v.gl;
        r[i] += sR * amp * v.gr;

        if (v.cutLeft > 0 && --v.cutLeft == 0)
            beginRelease (v, false);
    }
}
