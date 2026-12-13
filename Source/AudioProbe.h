// Dev tool (--probe-audio): tempo, key, loudness over time and onsets of an audio file, written as text. Not used by the app itself.
#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <complex>

namespace AudioProbe
{
    inline void fft (std::vector<std::complex<double>>& a)
    {
        const size_t n = a.size();
        for (size_t i = 1, j = 0; i < n; ++i)
        {
            size_t bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap (a[i], a[j]);
        }
        for (size_t len = 2; len <= n; len <<= 1)
        {
            const double ang = -2.0 * juce::MathConstants<double>::pi / (double) len;
            const std::complex<double> wl (std::cos (ang), std::sin (ang));
            for (size_t i = 0; i < n; i += len)
            {
                std::complex<double> w (1.0);
                for (size_t k = 0; k < len / 2; ++k)
                {
                    const auto u = a[i + k], v = a[i + k + len / 2] * w;
                    a[i + k] = u + v; a[i + k + len / 2] = u - v; w *= wl;
                }
            }
        }
    }

    inline juce::String run (const juce::File& f)
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
        if (rd == nullptr) return "cannot read";
        const int n = (int) rd->lengthInSamples; const double sr = rd->sampleRate;
        juce::AudioBuffer<float> b (2, n);
        rd->read (&b, 0, n, 0, true, true);
        std::vector<float> m ((size_t) n);
        for (int i = 0; i < n; ++i) m[(size_t) i] = 0.5f * (b.getSample (0, i) + b.getSample (rd->numChannels > 1 ? 1 : 0, i));
        juce::String o;
        o << "dur " << n / sr << " rate " << sr << "\n";
        o << "rms per 2 s (x100): ";
        for (int s = 0; s + (int) (2 * sr) <= n; s += (int) (2 * sr))
        {
            double e = 0; for (int i = 0; i < (int) (2 * sr); ++i) e += (double) m[(size_t) (s + i)] * m[(size_t) (s + i)];
            o << juce::String (std::sqrt (e / (2 * sr)) * 100, 0) << " ";
        }
        o << "\n";
        // onset strength (all bands and below 200 Hz)
        const int N = 2048, H = 512;
        std::vector<double> flux, fluxLo, prev (N / 2), prevLo (N / 2);
        std::vector<std::complex<double>> buf ((size_t) N);
        for (int p = 0; p + N <= n; p += H)
        {
            for (int i = 0; i < N; ++i) buf[(size_t) i] = m[(size_t) (p + i)] * (0.5 - 0.5 * std::cos (2 * juce::MathConstants<double>::pi * i / N));
            fft (buf);
            double s = 0, sl = 0;
            for (int k = 1; k < N / 2; ++k)
            {
                const double v = std::log1p (std::abs (buf[(size_t) k]) * 50.0);
                s += juce::jmax (0.0, v - prev[(size_t) k]); prev[(size_t) k] = v;
                if (k * sr / N < 200) { sl += juce::jmax (0.0, v - prevLo[(size_t) k]); prevLo[(size_t) k] = v; }
            }
            flux.push_back (s); fluxLo.push_back (sl);
        }
        const double fps = sr / H;
        auto tempo = [&] (std::vector<double> fl, const char* tag)
        {
            double mean = 0; for (auto v : fl) mean += v; mean /= (double) fl.size();
            for (auto& v : fl) v -= mean;
            std::vector<std::pair<double, int>> sc;
            for (int bpm = 60; bpm < 200; ++bpm)
            {
                const double lag = fps * 60.0 / bpm; double v = 0;
                for (int h = 1; h <= 4; ++h)
                {
                    const int L = (int) std::round (lag * h); double a = 0;
                    for (size_t i = 0; i + (size_t) L < fl.size(); ++i) a += fl[i] * fl[i + (size_t) L];
                    v += a / (double) h;
                }
                sc.push_back ({ v, bpm });
            }
            std::sort (sc.rbegin(), sc.rend());
            o << "tempo " << tag << ": ";
            for (int i = 0; i < 6; ++i) o << sc[(size_t) i].second << " ";
            o << "\n";
        };
        tempo (flux, "all"); tempo (fluxLo, "low");
        // key from chroma
        const int Nf = 8192; double ch[12] = {};
        std::vector<std::complex<double>> b2 ((size_t) Nf);
        for (int p = 0; p + Nf <= n; p += Nf)
        {
            for (int i = 0; i < Nf; ++i) b2[(size_t) i] = m[(size_t) (p + i)] * (0.5 - 0.5 * std::cos (2 * juce::MathConstants<double>::pi * i / Nf));
            fft (b2);
            for (int k = 1; k < Nf / 2; ++k)
            {
                const double fr = k * sr / Nf;
                if (fr < 60 || fr > 2000) continue;
                const int mid = (int) std::round (12 * std::log2 (fr / 440.0) + 69);
                ch[((mid % 12) + 12) % 12] += std::norm (b2[(size_t) k]);
            }
        }
        double tot = 0; for (double c : ch) tot += c;
        const char* nm[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
        o << "chroma: "; for (int i = 0; i < 12; ++i) o << nm[i] << ":" << juce::String (ch[i] / tot, 2) << " ";
        o << "\n";
        const double maj[] = { 6.35,2.23,3.48,2.33,4.38,4.09,2.52,5.19,2.39,3.66,2.29,2.88 }, mnr[] = { 6.33,2.68,3.52,5.38,2.60,3.53,2.54,4.75,3.98,2.69,3.34,3.17 };
        std::vector<std::pair<double, juce::String>> ks;
        for (int r = 0; r < 12; ++r)
            for (int t = 0; t < 2; ++t)
            {
                const double* pr = t ? mnr : maj; double ma = 0, mb = 0;
                for (int i = 0; i < 12; ++i) { ma += ch[i] / tot; mb += pr[i]; }
                ma /= 12; mb /= 12; double cv = 0, va = 0, vb = 0;
                for (int i = 0; i < 12; ++i) { const double a = ch[(i + r) % 12] / tot - ma, c = pr[i] - mb; cv += a * c; va += a * a; vb += c * c; }
                ks.push_back ({ cv / std::sqrt (va * vb), juce::String (nm[r]) + (t ? " minor" : " major") });
            }
        std::sort (ks.rbegin(), ks.rend());
        o << "key: "; for (int i = 0; i < 4; ++i) o << ks[(size_t) i].second << " (" << juce::String (ks[(size_t) i].first, 2) << ") ";
        o << "\n";
        // onsets
        double mean = 0, sd = 0; for (auto v : flux) mean += v; mean /= (double) flux.size();
        for (auto v : flux) sd += (v - mean) * (v - mean); sd = std::sqrt (sd / (double) flux.size());
        o << "onsets (s, first 120): ";
        int cnt = 0;
        for (size_t i = 1; i + 1 < flux.size() && cnt < 120; ++i)
            if (flux[i] > mean + 1.5 * sd && flux[i] >= flux[i - 1] && flux[i] > flux[i + 1]) { o << juce::String ((double) i / fps, 2) << " "; ++cnt; }
        o << "\n";
        return o;
    }

    // beat grid + per-16th band onset map: grid(file, from, to) searches tempo and phase on the low band, then prints 3 digits (low/mid/high, 0-9) for every 16th of every bar
    inline juce::String grid (const juce::File& f, double from, double to, int barsToPrint)
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
        if (rd == nullptr) return "cannot read";
        const int n = (int) rd->lengthInSamples; const double sr = rd->sampleRate;
        juce::AudioBuffer<float> b (2, n); rd->read (&b, 0, n, 0, true, true);
        std::vector<float> m ((size_t) n);
        for (int i = 0; i < n; ++i) m[(size_t) i] = 0.5f * (b.getSample (0, i) + b.getSample (rd->numChannels > 1 ? 1 : 0, i));
        const int N = 1024, H = 256; const double fps = sr / H;
        std::vector<double> fb[3], pv[3]; for (auto& p : pv) p.assign (N / 2, 0.0);
        std::vector<std::complex<double>> buf ((size_t) N);
        for (int p = 0; p + N <= n; p += H)
        {
            for (int i = 0; i < N; ++i) buf[(size_t) i] = m[(size_t) (p + i)] * (0.5 - 0.5 * std::cos (2 * juce::MathConstants<double>::pi * i / N));
            fft (buf);
            double s[3] = { 0, 0, 0 };
            for (int k = 1; k < N / 2; ++k)
            {
                const double fr = k * sr / N, v = std::log1p (std::abs (buf[(size_t) k]) * 50.0);
                const int band = fr < 150 ? 0 : (fr < 4000 ? 1 : 2);
                const int bi = (fr < 150 || (fr >= 150 && fr < 4000) || fr >= 6000) ? band : -1;
                if (bi >= 0) s[bi] += juce::jmax (0.0, v - pv[bi][(size_t) k]);
                for (int q = 0; q < 3; ++q) pv[q][(size_t) k] = v;
            }
            for (int q = 0; q < 3; ++q) fb[q].push_back (s[q]);
        }
        auto at = [&] (int q, double t, double span)
        {
            double mx = 0; const int a = (int) ((t - 0.01) * fps), z = (int) ((t + span) * fps);
            for (int i = juce::jmax (0, a); i <= z && i < (int) fb[q].size(); ++i) mx = juce::jmax (mx, fb[q][(size_t) i]);
            return mx;
        };
        double bestScore = -1, bestBpm = 173, bestT0 = 0;
        for (double bpm = 168; bpm <= 178; bpm += 0.05)
        {
            const double per = 60.0 / bpm;
            for (double ph = 0; ph < per; ph += 0.004)
            {
                double sc = 0;
                for (double t = from + ph; t < to; t += per) sc += at (0, t, 0.03) + 0.3 * at (1, t, 0.03);
                if (sc > bestScore) { bestScore = sc; bestBpm = bpm; bestT0 = from + ph; }
            }
        }
        juce::String o; o << "bpm " << bestBpm << " t0 " << bestT0 << " (beat 0 at this time mod beat)\n";
        const double step = 60.0 / bestBpm / 4.0;
        double mx[3] = { 1e-9, 1e-9, 1e-9 };
        for (double t = bestT0; t < to; t += step) for (int q = 0; q < 3; ++q) mx[q] = juce::jmax (mx[q], at (q, t, step * 0.6));
        for (int bar = 0; bar < barsToPrint; ++bar)
        {
            const double tb = bestT0 + bar * 16 * step;
            if (tb < from) continue;
            o << "t " << juce::String (tb, 1) << " ";
            for (int q = 0; q < 3; ++q)
            {
                o << (q == 0 ? "L:" : q == 1 ? " M:" : " H:");
                for (int s = 0; s < 16; ++s) o << juce::String (juce::jlimit (0, 9, (int) (9.0 * at (q, tb + s * step, step * 0.6) / mx[q])));
            }
            o << "\n";
        }
        return o;
    }

    // harmony per half bar: strongest bass note (35-200 Hz) and the 3 strongest pitch classes (80-2000 Hz); bpm and t0 from grid()
    inline juce::String harmony (const juce::File& f, double bpm, double t0, double from, double to)
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
        if (rd == nullptr) return "cannot read";
        const int n = (int) rd->lengthInSamples; const double sr = rd->sampleRate;
        juce::AudioBuffer<float> b (2, n); rd->read (&b, 0, n, 0, true, true);
        const char* nm[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
        const int Nf = 32768; std::vector<std::complex<double>> buf ((size_t) Nf);
        const double half = 60.0 / bpm * 2.0; juce::String o;
        for (double t = t0 + std::ceil ((from - t0) / (half * 2)) * half * 2; t + half <= to; t += half)
        {
            const int c = (int) ((t + half * 0.5) * sr);
            for (int i = 0; i < Nf; ++i)
            {
                const int p = c - Nf / 2 + i; double v = 0;
                if (p >= 0 && p < n) v = 0.5 * (b.getSample (0, p) + b.getSample (rd->numChannels > 1 ? 1 : 0, p));
                buf[(size_t) i] = v * (0.5 - 0.5 * std::cos (2 * juce::MathConstants<double>::pi * i / Nf));
            }
            fft (buf);
            double ch[12] = {}, bm = 0; int bn = 0;
            for (int k = 1; k < Nf / 2; ++k)
            {
                const double fr = k * sr / Nf, a = std::norm (buf[(size_t) k]);
                const int mid = (int) std::round (12 * std::log2 (fr / 440.0) + 69);
                if (fr >= 35 && fr <= 200 && a > bm) { bm = a; bn = mid; }
                if (fr >= 80 && fr <= 2000) ch[((mid % 12) + 12) % 12] += a;
            }
            int idx[12]; for (int i = 0; i < 12; ++i) idx[i] = i;
            std::sort (idx, idx + 12, [&] (int x, int y) { return ch[x] > ch[y]; });
            o << juce::String (t, 1) << "s bass " << nm[((bn % 12) + 12) % 12] << (bn / 12 - 1) << "  top " << nm[idx[0]] << " " << nm[idx[1]] << " " << nm[idx[2]] << " " << nm[idx[3]] << "\n";
        }
        return o;
    }

    // writes cuts of an audio file as 16-bit FLAC: spec = "name:fromSec:toSec;name2:..."  ->  outDir/name.flac (2 ms fades at both ends)
    inline juce::String cut (const juce::File& f, const juce::File& outDir, const juce::String& spec)
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
        if (rd == nullptr) return "cannot read";
        const double sr = rd->sampleRate; juce::String log; outDir.createDirectory();
        juce::FlacAudioFormat flac;
        for (auto& part : juce::StringArray::fromTokens (spec, ";", ""))
        {
            auto t = juce::StringArray::fromTokens (part, ":", "");
            if (t.size() != 3) continue;
            const int a = (int) (t[1].getDoubleValue() * sr), len = (int) ((t[2].getDoubleValue() - t[1].getDoubleValue()) * sr);
            juce::AudioBuffer<float> b (2, len); rd->read (&b, 0, len, a, true, true);
            const int fade = (int) (0.002 * sr);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < fade; ++i) { const float g = (float) i / (float) fade; b.getWritePointer (c)[i] *= g; b.getWritePointer (c)[len - 1 - i] *= g; }
            auto out = outDir.getChildFile (t[0] + ".flac"); out.deleteFile();
            if (auto os = out.createOutputStream())
            {
                std::unique_ptr<juce::AudioFormatWriter> w (flac.createWriterFor (os.get(), sr, 2, 16, {}, 0));
                if (w != nullptr) { os.release(); w->writeFromAudioSampleBuffer (b, 0, len); }
            }
            log << t[0] << " " << len << " frames " << out.getSize() << " bytes\n";
        }
        return log;
    }

    // strongest spectral peaks (Hz, relative dB) between lo and hi in the window starting at t (32768 samples)
    inline juce::String peaks (const juce::File& f, double t, double lo, double hi)
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
        if (rd == nullptr) return "cannot read";
        const double sr = rd->sampleRate; const int Nf = 65536;
        juce::AudioBuffer<float> b (2, Nf); rd->read (&b, 0, Nf, (juce::int64) (t * sr), true, true);
        std::vector<std::complex<double>> buf ((size_t) Nf);
        for (int i = 0; i < Nf; ++i) buf[(size_t) i] = 0.5 * (b.getSample (0, i) + b.getSample (1, i)) * (0.5 - 0.5 * std::cos (2 * juce::MathConstants<double>::pi * i / Nf));
        fft (buf);
        std::vector<std::pair<double, double>> pk;
        for (int k = 2; k < Nf / 2 - 1; ++k)
        {
            const double fr = k * sr / Nf; if (fr < lo || fr > hi) continue;
            const double a = std::abs (buf[(size_t) k]);
            if (a > std::abs (buf[(size_t) k - 1]) && a >= std::abs (buf[(size_t) k + 1])) pk.push_back ({ a, fr });
        }
        std::sort (pk.rbegin(), pk.rend());
        juce::String o; const double top = pk.empty() ? 1.0 : pk[0].first;
        for (size_t i = 0; i < pk.size() && i < 10; ++i) o << juce::String (pk[i].second, 1) << "Hz " << juce::String (20 * std::log10 (pk[i].first / top), 1) << "dB, ";
        return o;
    }

    // where onsets fall inside the bar: for each band (low <150, mid 150-4k, high >6k) a histogram over 48 bins per bar (1/12 beat), onsets picked in [from,to]
    inline juce::String phase (const juce::File& f, double bpm, double t0, double from, double to)
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
        if (rd == nullptr) return "cannot read";
        const int n = (int) rd->lengthInSamples; const double sr = rd->sampleRate;
        juce::AudioBuffer<float> b (2, n); rd->read (&b, 0, n, 0, true, true);
        const int N = 1024, H = 128; const double fps = sr / H;
        std::vector<double> fb[3], pv[3]; for (auto& p : pv) p.assign (N / 2, 0.0);
        std::vector<std::complex<double>> buf ((size_t) N);
        for (int p = (int) (from * sr); p + N <= n && p < to * sr; p += H)
        {
            for (int i = 0; i < N; ++i) buf[(size_t) i] = 0.5 * (b.getSample (0, p + i) + b.getSample (1, p + i)) * (0.5 - 0.5 * std::cos (2 * juce::MathConstants<double>::pi * i / N));
            fft (buf);
            double s[3] = { 0, 0, 0 };
            for (int k = 1; k < N / 2; ++k)
            {
                const double fr = k * sr / N, v = std::log1p (std::abs (buf[(size_t) k]) * 50.0);
                const int q = fr < 150 ? 0 : (fr < 4000 ? 1 : (fr >= 6000 ? 2 : -1));
                if (q >= 0) s[q] += juce::jmax (0.0, v - pv[q][(size_t) k]);
                for (int z = 0; z < 3; ++z) pv[z][(size_t) k] = v;
            }
            for (int q = 0; q < 3; ++q) fb[q].push_back (s[q]);
        }
        juce::String o; const double beat = 60.0 / bpm;
        for (int q = 0; q < 3; ++q)
        {
            double mean = 0, sd = 0; for (auto v : fb[q]) mean += v; mean /= (double) fb[q].size();
            for (auto v : fb[q]) sd += (v - mean) * (v - mean); sd = std::sqrt (sd / (double) fb[q].size());
            int hist[48] = {}; int total = 0;
            for (size_t i = 2; i + 2 < fb[q].size(); ++i)
                if (fb[q][i] > mean + 2.0 * sd && fb[q][i] >= fb[q][i - 1] && fb[q][i] > fb[q][i + 1])
                {
                    const double t = from + (double) i / fps, ph = std::fmod ((t - t0) / beat, 4.0);
                    hist[((int) std::floor ((ph < 0 ? ph + 4.0 : ph) * 12.0 + 0.5)) % 48]++; ++total;
                }
            o << (q == 0 ? "low  " : q == 1 ? "mid  " : "high ") << "(" << total << ") ";
            for (int k = 0; k < 48; ++k) { o << (hist[k] > 35 ? 9 : hist[k] / 4 > 9 ? 9 : hist[k] / 4 > 0 ? hist[k] / 4 : (hist[k] > 0 ? 1 : 0)); if (k % 12 == 11) o << "|"; }
            o << "\n";
        }
        return o;
    }
}
