#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>
#include <complex>
#include <map>
#include <regex>
#include <mutex>
#include <thread>
#include <unordered_map>

namespace tk
{
// What the sample library knows about one audio file. Everything is estimated from the audio (and the file / folder names): treat it as a good guess.
struct SampleInfo
{
    juce::String path;                 // full path
    juce::int64 size = 0, mtime = 0;   // to see whether a file changed since the last scan
    float secs = 0.0f; int rate = 0, ch = 0;
    int kind = 0;                      // 0 one-shot, 1 loop, 2 long (pads, textures, vocals, whole tracks); -1 = a file that could not be read (kept
                                       // in the cache so it is not tried again on every scan, never shown)
    float bpm = 0.0f;                  // loops only (0 = unknown)
    int root = -1, scale = -1;         // loops and long samples: key (root 0..11, scale 0 major / 1 minor), -1 = no clear key
    int note = -1;                     // one-shots: the pitch (MIDI note), -1 = unpitched
    float conf = 0.0f;                 // how sure the key / tempo guess is (0..1)
    juce::String type;                 // kick, snare, hat, bass, drum loop, ...
    juce::String style;                // style words found in the folder / file names
    juce::String pack;                 // the first folder below the scanned folder
    bool edited = false;               // kind / type / style were changed by hand (kept across rescans)
};

// A hand-made correction of one file: kind (-1 = as analysed), type and style (only when has...).
struct SampleEdit { int kind = -1; bool hasType = false, hasStyle = false; juce::String type, style; };

namespace SampleAnalysis
{
    // in-place radix-2 FFT (single precision, twiddles cached per thread)
    inline void fft (std::vector<std::complex<float>>& a)
    {
        const size_t n = a.size();
        thread_local std::vector<std::complex<float>> tw; thread_local size_t twN = 0;
        if (twN != n)
        {
            tw.resize (n / 2);
            for (size_t k = 0; k < n / 2; ++k) { const double ang = -2.0 * juce::MathConstants<double>::pi * (double) k / (double) n; tw[k] = { (float) std::cos (ang), (float) std::sin (ang) }; }
            twN = n;
        }
        for (size_t i = 1, j = 0; i < n; ++i)
        {
            size_t bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap (a[i], a[j]);
        }
        for (size_t len = 2; len <= n; len <<= 1)
        {
            const size_t step = n / len;
            for (size_t i = 0; i < n; i += len)
                for (size_t k = 0; k < len / 2; ++k)
                {
                    const auto u = a[i + k], v = a[i + k + len / 2] * tw[k * step];
                    a[i + k] = u + v; a[i + k + len / 2] = u - v;
                }
        }
    }

    inline const char* noteName (int pc) { static const char* n[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; return n[((pc % 12) + 12) % 12]; }

    inline juce::StringArray tokens (const juce::String& s)
    {
        juce::StringArray out; juce::String cur;
        for (auto c : s.toLowerCase())
        {
            if (juce::CharacterFunctions::isLetterOrDigit (c)) cur += juce::String::charToString (c);
            else { if (cur.isNotEmpty()) out.add (cur); cur.clear(); }
        }
        if (cur.isNotEmpty()) out.add (cur);
        return out;
    }

    // a kind of sound named in a file or folder name
    inline juce::String typeFromName (const juce::StringArray& toks)
    {
        struct K { const char* word; const char* type; };
        static const K map[] = {
            { "kick", "kick" }, { "kik", "kick" }, { "bd", "kick" }, { "bassdrum", "kick" }, { "snare", "snare" }, { "snr", "snare" }, { "rimshot", "snare" },
            { "clap", "clap" }, { "clp", "clap" }, { "hihat", "hat" }, { "hat", "hat" }, { "hats", "hat" }, { "hh", "hat" }, { "chh", "hat" }, { "ohh", "open hat" }, { "ohat", "open hat" },
            { "openhat", "open hat" }, { "cymbal", "open hat" }, { "crash", "open hat" }, { "ride", "open hat" }, { "perc", "perc" }, { "percussion", "perc" }, { "tom", "perc" },
            { "conga", "perc" }, { "bongo", "perc" }, { "shaker", "perc" }, { "tambourine", "perc" }, { "tamb", "perc" }, { "rim", "perc" }, { "cowbell", "perc" },
            { "bass", "bass" }, { "808", "bass" }, { "sub", "bass" }, { "reese", "bass" }, { "pad", "pad" }, { "pads", "pad" }, { "atmos", "pad" }, { "ambience", "pad" }, { "drone", "pad" },
            { "lead", "synth" }, { "synth", "synth" }, { "arp", "synth" }, { "pluck", "synth" }, { "chord", "synth" }, { "chords", "synth" }, { "stab", "synth" }, { "keys", "synth" },
            { "piano", "synth" }, { "guitar", "synth" }, { "bell", "synth" }, { "organ", "synth" }, { "strings", "synth" },
            { "vox", "vocal" }, { "vocal", "vocal" }, { "vocals", "vocal" }, { "voice", "vocal" }, { "choir", "vocal" }, { "acapella", "vocal" },
            { "fx", "fx" }, { "sfx", "fx" }, { "riser", "fx" }, { "sweep", "fx" }, { "impact", "fx" }, { "uplifter", "fx" }, { "downlifter", "fx" }, { "whoosh", "fx" }, { "noise", "fx" }, { "transition", "fx" },
            { "break", "drum loop" }, { "breaks", "drum loop" }, { "drum", "drum loop" }, { "drums", "drum loop" }, { "groove", "drum loop" }, { "beat", "drum loop" }, { "fill", "drum loop" } };
        for (int pass = 0; pass < 2; ++pass)   // first the specific words (kick, bass...), then the general drum words; the file name before the folders
            for (int i = 0; i < toks.size(); ++i)
                for (auto& k : map) if (toks[i] == k.word && ((juce::String (k.type) == "drum loop") == (pass == 1))) return k.type;
        return {};
    }

    // "loop" / "one shot" written in a file or folder name: 1 = loop, 0 = one-shot, -1 = not mentioned
    inline int kindHint (const juce::StringArray& toks)
    {
        for (int i = 0; i < toks.size(); ++i)
        {
            const auto& t = toks[i];
            if (t == "loop" || t == "loops" || t == "looped" || t == "looping") return 1;
            if (t == "oneshot" || t == "oneshots" || t == "hit" || t == "hits" || t == "shot" || t == "shots" || t == "single" || t == "singles") return 0;
        }
        return -1;
    }

    inline juce::String styleFromPath (const juce::String& relPath)
    {
        juce::String norm = " ";
        for (auto& t : tokens (relPath)) norm << t << " ";
        struct S { const char* key; const char* name; };
        static const S styles[] = {
            { "deep house", "deep house" }, { "tech house", "tech house" }, { "house", "house" }, { "techno", "techno" }, { "trance", "trance" }, { "psytrance", "psytrance" },
            { "drum and bass", "dnb" }, { "drum n bass", "dnb" }, { "dnb", "dnb" }, { "jungle", "jungle" }, { "liquid", "dnb" }, { "dubstep", "dubstep" }, { "trap", "trap" }, { "phonk", "phonk" },
            { "hip hop", "hip hop" }, { "hiphop", "hip hop" }, { "boom bap", "hip hop" }, { "lofi", "lofi" }, { "lo fi", "lofi" }, { "ambient", "ambient" }, { "chillout", "chill" }, { "chill", "chill" },
            { "edm", "edm" }, { "pop", "pop" }, { "rock", "rock" }, { "funk", "funk" }, { "disco", "disco" }, { "garage", "garage" }, { "breakbeat", "breaks" }, { "breaks", "breaks" },
            { "electro", "electro" }, { "synthwave", "synthwave" }, { "retrowave", "synthwave" }, { "reggae", "reggae" }, { "dub", "dub" }, { "latin", "latin" }, { "jazz", "jazz" },
            { "soul", "soul" }, { "rnb", "rnb" }, { "r b", "rnb" }, { "afro", "afro" }, { "hardstyle", "hardstyle" }, { "hardcore", "hardcore" }, { "industrial", "industrial" },
            { "cinematic", "cinematic" }, { "orchestral", "cinematic" }, { "acoustic", "acoustic" }, { "world", "world" } };
        juce::StringArray found;
        for (auto& s : styles)
            if (norm.contains (" " + juce::String (s.key) + " ") && ! found.contains (s.name))
            {
                if (juce::String (s.name) == "house" && (found.contains ("deep house") || found.contains ("tech house"))) continue;
                found.add (s.name);
            }
        return found.joinIntoString (", ");
    }

    inline std::atomic<bool> ignoreKindHint { false };   // (self-check of the loop / one-shot guess against names that carry the kind)
    inline std::atomic<bool> ignoreNameKey { false };   // (self-check of the key guess against names that carry the key)

    // a key written in a file name: "Am", "G#m", "Emin", "Cmaj" ... (root 0..11, scale 0 major / 1 minor)
    inline bool keyFromName (const juce::String& name, int& root, int& scale)
    {
        static const std::regex re ("(^|[^A-Za-z])([A-G])([#b]?)(major|maj|minor|min|m)($|[^A-Za-z])");
        std::smatch m; const std::string s = name.toStdString();
        if (! std::regex_search (s, m, re)) return false;
        static const int pc[] = { 9, 11, 0, 2, 4, 5, 7 };   // A B C D E F G
        root = pc[m[2].str()[0] - 'A'];
        if (m[3].str() == "#") root = (root + 1) % 12; else if (m[3].str() == "b") root = (root + 11) % 12;
        const auto suf = m[4].str();
        scale = (suf == "m" || suf == "min" || suf == "minor") ? 1 : 0;
        return true;
    }

    // a tempo written in a file name: a number from 60 to 200 ("120", "128bpm")
    inline int bpmFromName (const juce::String& name)
    {
        for (auto& t : tokens (name))
        {
            auto digits = t.endsWith ("bpm") ? t.dropLastCharacters (3) : t;
            if (digits.containsOnly ("0123456789") && digits.length() >= 2 && digits.length() <= 3) { const int v = digits.getIntValue(); if (v >= 60 && v <= 200) return v; }
        }
        return 0;
    }

    // Reads and analyses one file. `root` is the scanned folder (names below it are used for the pack and the style).
    inline bool analyse (const juce::File& fShared, const juce::File& rootShared, SampleInfo& out)
    {
        // The scan runs this on several threads at once, all given the same root File. JUCE's File / String calls (getRelativePathFrom ->
        // String::toWideCharPointer) rewrite the String buffer of the object they are called on, so two threads sharing one buffer free it under
        // each other (heap corruption, 0xC0000374, about 1 scan in 10 under load). Work on private copies that own their own buffers.
        const juce::File f (juce::String::fromUTF8 (fShared.getFullPathName().toRawUTF8()));
        const juce::File root (juce::String::fromUTF8 (rootShared.getFullPathName().toRawUTF8()));
        thread_local juce::AudioFormatManager fm; thread_local bool init = false;
        if (! init) { fm.registerBasicFormats(); init = true; }
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
        if (rd == nullptr || rd->lengthInSamples <= 0 || rd->sampleRate <= 0.0) return false;

        out = SampleInfo {};
        out.path = f.getFullPathName(); out.size = f.getSize(); out.mtime = f.getLastModificationTime().toMilliseconds();
        out.rate = (int) rd->sampleRate; out.ch = (int) rd->numChannels;
        const double secs = (double) rd->lengthInSamples / rd->sampleRate;
        out.secs = (float) secs;

        // the names
        auto rel = f.getRelativePathFrom (root);
        if (rel.startsWith ("..")) rel = f.getFileName();
        juce::StringArray folders = juce::StringArray::fromTokens (rel.replaceCharacter ('\\', '/'), "/", "");
        const auto fileTok = tokens (f.getFileNameWithoutExtension());
        out.pack = folders.size() > 1 ? folders[0] : juce::String();
        out.style = styleFromPath (rel);
        juce::StringArray nameToks = fileTok;
        for (int i = folders.size() - 2; i >= 0; --i) nameToks.addArray (tokens (folders[i]));
        const auto nameType = typeFromName (nameToks);
        const int nameBpm = bpmFromName (f.getFileNameWithoutExtension());
        int nameRoot = -1, nameScale = -1; keyFromName (f.getFileNameWithoutExtension(), nameRoot, nameScale);

        // the audio: up to 20 s, mono, halved in rate for speed
        const int maxLen = (int) juce::jmin<juce::int64> (rd->lengthInSamples, (juce::int64) (rd->sampleRate * 20.0));
        juce::AudioBuffer<float> b ((int) juce::jmin<unsigned> (rd->numChannels, 2u), maxLen);
        rd->read (&b, 0, maxLen, 0, true, true);
        const int dec = rd->sampleRate >= 32000.0 ? 2 : 1;
        const double ra = rd->sampleRate / dec;
        const int n = maxLen / dec;
        if (n < 64) { out.kind = 0; out.type = nameType.isNotEmpty() ? nameType : "perc"; return true; }
        std::vector<float> x ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            float s = 0.0f;
            for (int d = 0; d < dec; ++d) for (int c = 0; c < b.getNumChannels(); ++c) s += b.getSample (c, i * dec + d);
            x[(size_t) i] = s / (float) (dec * b.getNumChannels());
        }

        // spectrum and onset strength
        const int N = 1024, H = 256, bins = N / 2;
        std::vector<std::complex<float>> buf ((size_t) N);
        std::vector<float> win ((size_t) N), prev ((size_t) bins, 0.0f), avg ((size_t) bins, 0.0f), flux;
        for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) N);
        int avgFrames = 0;
        const bool shortFile = secs < 2.0;
        for (int p = 0; p == 0 || p + N <= n; p += H)
        {
            for (int i = 0; i < N; ++i) buf[(size_t) i] = (p + i < n ? x[(size_t) (p + i)] : 0.0f) * win[(size_t) i];
            fft (buf);
            float fl = 0.0f;
            for (int k = 1; k < bins; ++k)
            {
                const float m = std::abs (buf[(size_t) k]);
                const float v = std::log1p (m * 50.0f);
                fl += juce::jmax (0.0f, v - prev[(size_t) k]); prev[(size_t) k] = v;
                if (! shortFile || p < (int) (0.4 * ra)) avg[(size_t) k] += m * m;
            }
            if (! shortFile || p < (int) (0.4 * ra)) ++avgFrames;
            flux.push_back (fl);
        }
        const double fps = ra / H;
        double fm_ = 0, fs = 0;
        for (auto v : flux) fm_ += v; fm_ /= (double) flux.size();
        for (auto v : flux) fs += (v - fm_) * (v - fm_); fs = std::sqrt (fs / (double) flux.size());
        int onsets = 0;
        for (size_t i = 1; i + 1 < flux.size(); ++i)
            if (flux[i] > fm_ + 1.0 * fs && flux[i] >= flux[i - 1] && flux[i] > flux[i + 1]) { ++onsets; i += 5; }

        // band energies, centroid, flatness
        double tot = 1e-12, lo = 0, bass = 0, hi = 0, cen = 0;
        double logSum = 0, linSum = 1e-12; int fn = 0;
        for (int k = 1; k < bins; ++k)
        {
            const double fr = k * ra / N, p = (double) avg[(size_t) k] / juce::jmax (1, avgFrames);
            tot += p; cen += p * fr;
            if (fr < 150) lo += p;
            if (fr < 250) bass += p;
            if (fr > 6000) hi += p;
            if (fr >= 200 && fr <= 8000) { logSum += std::log (p + 1e-12); linSum += p; ++fn; }
        }
        const double centroid = cen / tot, loFrac = lo / tot, bassFrac = bass / tot, hiFrac = hi / tot;
        const double flat = fn > 0 ? std::exp (logSum / fn) / (linSum / fn) : 1.0;
        const bool tonalish = flat < 0.12;
        const bool tonalKey = flat < 0.25;   // enough pitch in it to look for a key

        // loudness envelope (one value per 256 samples): does the sound die away (a hit) or carry on to the end (a loop, a pad)?
        double tail = 1.0;
        {
            const int nf = n / 256;   // (a sound shorter than 256 samples has no envelope: it is a click)
            std::vector<float> env ((size_t) nf);
            float peakE = 1e-9f;
            for (int f = 0; f < nf; ++f)
            {
                float e = 0; for (int i = 0; i < 256; ++i) { const float v = x[(size_t) (f * 256 + i)]; e += v * v; }
                env[(size_t) f] = std::sqrt (e / 256.0f); peakE = juce::jmax (peakE, env[(size_t) f]);
            }
            const int tn = juce::jmax (1, nf / 10); double tm = 0;
            for (int f = juce::jmax (0, nf - tn); f < nf; ++f) tm += env[(size_t) f];
            tail = nf > 0 ? tm / tn / peakE : 0.0;   // loudness of the last tenth against the loudest moment
        }
        const bool single = onsets <= 2 && tail < 0.2 && secs < 12.0;   // one event that dies away: a hit, not a loop

        // tempo: autocorrelation of the onset strength, checked against the length of the file (a loop is a whole number of beats)
        double acBpm = 0, acConf = 0;
        {
            std::vector<double> fl (flux.begin(), flux.end());
            for (auto& v : fl) v -= fm_;
            double ac0 = 1e-9; for (auto v : fl) ac0 += v * v;
            auto acAt = [&] (double lag)
            {
                const int l0 = (int) lag; const double fr = lag - l0; double a = 0;
                for (size_t i = 0; i + (size_t) l0 + 1 < fl.size(); ++i) a += fl[i] * (fl[i + (size_t) l0] * (1.0 - fr) + fl[i + (size_t) l0 + 1] * fr);
                return a;
            };
            if (fl.size() > 40)
            {
                double best = -1e30;
                for (double bpm = 60.0; bpm <= 190.0; bpm += 0.5)
                {
                    const double lag = fps * 60.0 / bpm;
                    double sc = acAt (lag) + 0.5 * acAt (lag * 2.0) + 0.25 * acAt (lag * 4.0);
                    if (sc > best) { best = sc; acBpm = bpm; }
                }
                acConf = juce::jlimit (0.0, 1.0, best / (1.75 * ac0));
            }
        }
        double fitBpm = 0;
        if (secs >= 0.9 && secs <= 90.0)
        {
            double bestD = 1e9;
            for (int beats : { 2, 4, 6, 8, 12, 16, 24, 32, 48, 64, 96, 128 })
            {
                const double bpm = beats * 60.0 / secs;
                if (bpm < 60.0 || bpm > 200.0) continue;
                double d = 1e9;
                for (double mul : { 0.5, 1.0, 2.0 }) d = juce::jmin (d, std::abs (bpm * mul / juce::jmax (1.0, acBpm) - 1.0));
                if (acConf < 0.12) d = std::abs (std::log2 (bpm / 125.0)) * 0.01 + 0.02;   // no useful beat in the audio: only the length speaks, closest to a usual tempo
                if (d < bestD) { bestD = d; fitBpm = bpm; }
            }
            if (bestD > 0.05 && acConf >= 0.12) fitBpm = 0;
        }
        bool nameFits = false;   // the file name gives a tempo and the length is a whole number of beats at that tempo
        if (nameBpm > 0 && secs >= 0.9 && secs <= 90.0 && onsets >= 2)
        {
            const double beats = secs * nameBpm / 60.0;
            nameFits = beats >= 3.5 && std::abs (beats - std::round (beats)) < 0.06 * juce::jmax (1.0, beats / 8.0);
        }
        const bool rhythmic = secs >= 0.9 && secs <= 60.0 && (nameFits || (fitBpm > 0 && onsets >= 3 && (acConf > 0.12 || onsets >= 6)) || (acConf > 0.4 && onsets >= 8));
        int hint = ignoreKindHint.load() ? -1 : kindHint (fileTok);                                   // "loop" / "one shot" in the file name, else in a folder name
        if (hint < 0 && ! ignoreKindHint.load()) for (int i = folders.size() - 2; i >= 0 && hint < 0; --i) hint = kindHint (tokens (folders[i]));
        bool loop = rhythmic;
        if (single && ! nameFits) loop = false;                          // a single decaying hit is never a loop, whatever its length
        if (hint == 0 && onsets < 6 && ! nameFits) loop = false;         // named a one-shot and no busy rhythm in it
        if (hint == 1 && secs >= 0.9 && secs <= 60.0 && ! single) loop = true;   // named a loop (and it is not a lone hit)
        if (nameType == "fx") loop = false;   // risers and impacts are never loops
        out.kind = loop ? 1 : ((hint == 0 || single || (secs < 3.0 && onsets <= 4)) ? 0 : 2);
        if (out.kind == 2 && secs < 6.0 && (nameType == "kick" || nameType == "snare" || nameType == "clap" || nameType == "hat" || nameType == "open hat" || nameType == "perc")) out.kind = 0;
        if (loop)
        {
            double bpm = nameFits ? (double) nameBpm : (fitBpm > 0 ? fitBpm : ((rhythmic || acConf > 0.25) ? acBpm : (double) nameBpm));   // (a pad loop has no beat to measure)
            if (! nameFits) { while (bpm > 190.0) bpm *= 0.5; while (bpm < 75.0 && bpm > 0) bpm *= 2.0; }
            out.bpm = (float) std::round (bpm * 10.0) / 10.0f;
            out.conf = nameFits ? 1.0f : (float) juce::jlimit (0.2, 1.0, fitBpm > 0 ? 0.5 + acConf : acConf);
        }

        // key (loops and long samples) from the chroma, pitch (one-shots) from the strongest partial
        if (out.kind != 0 && tonalKey)
        {
            const int Nf = 8192; std::vector<std::complex<float>> b2 ((size_t) Nf);
            double ch[12] = {}, bassCh[12] = {};
            for (int p = 0; p + Nf <= n; p += Nf)
            {
                for (int i = 0; i < Nf; ++i) b2[(size_t) i] = x[(size_t) (p + i)] * (0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) Nf));
                fft (b2);
                for (int k = 1; k < Nf / 2; ++k)
                {
                    const double fr = k * ra / Nf;
                    if (fr < 38.0 || fr > 2000.0) continue;
                    const int mid = (int) std::round (12.0 * std::log2 (fr / 440.0) + 69.0);
                    const double mg = std::abs (b2[(size_t) k]);
                    if (fr <= 200.0) bassCh[((mid % 12) + 12) % 12] += mg * mg;
                    if (fr >= 55.0) ch[((mid % 12) + 12) % 12] += mg;
                }
            }
            double ct = 0; for (double c : ch) ct += c;
            if (ct > 1e-6)
            {
                static const double maj[] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 }, mnr[] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
                int bassPc = 0; for (int i = 1; i < 12; ++i) if (bassCh[i] > bassCh[bassPc]) bassPc = i;
                if (ignoreNameKey.load()) out.note = bassPc;   // (self-check only)
                double bestC = -2, second = -2; int bestR = -1, bestT = -1;
                for (int r = 0; r < 12; ++r)
                    for (int t = 0; t < 2; ++t)
                    {
                        const double* pr = t ? mnr : maj; double ma = 0, mb = 0;
                        for (int i = 0; i < 12; ++i) { ma += ch[i] / ct; mb += pr[i]; }
                        ma /= 12; mb /= 12; double cv = 0, va = 0, vb = 0;
                        for (int i = 0; i < 12; ++i) { const double a = ch[(i + r) % 12] / ct - ma, c = pr[i] - mb; cv += a * c; va += a * a; vb += c * c; }
                        const double cor = cv / std::sqrt (va * vb + 1e-12) + (r == bassPc ? 0.12 : 0.0);   // the bass note is usually the root
                        if (cor > bestC) { second = bestC; bestC = cor; bestR = r; bestT = t; } else if (cor > second) second = cor;
                    }
                if (bestC >= 0.82) { out.root = bestR; out.scale = bestT; out.conf = juce::jmax (out.conf, (float) juce::jlimit (0.0, 1.0, bestC)); }
            }
        }
        bool hasPitch = false;
        if (out.kind == 0)
        {
            int at = 0; float bestE = 0;
            for (int p = 0; p + 256 <= n; p += 128) { float e = 0; for (int i = 0; i < 256; ++i) e += x[(size_t) (p + i)] * x[(size_t) (p + i)]; if (e > bestE) { bestE = e; at = p; } }
            const int Nf = 16384; std::vector<std::complex<float>> pb ((size_t) Nf, std::complex<float> (0.0f, 0.0f));
            const int start = juce::jmin (n - 256, at + (int) (0.02 * ra)), len = juce::jmin (Nf, n - start);
            if (len > 512)
            {
                for (int i = 0; i < len; ++i) pb[(size_t) i] = x[(size_t) (start + i)] * (0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) len));
                fft (pb);
                std::vector<float> mag ((size_t) Nf / 2);
                for (int k = 0; k < Nf / 2; ++k) mag[(size_t) k] = std::abs (pb[(size_t) k]);
                const int k0 = juce::jmax (2, (int) (30.0 * Nf / ra)), k1 = juce::jmin (Nf / 2 - 2, (int) (2000.0 * Nf / ra));
                int pk = k0; double sum = 0;
                for (int k = k0; k <= k1; ++k) { sum += mag[(size_t) k]; if (mag[(size_t) k] > mag[(size_t) pk]) pk = k; }
                const double meanMag = sum / juce::jmax (1, k1 - k0 + 1);
                if (mag[(size_t) pk] > 25.0 * meanMag && pk > 2)   // a clear peak well above the rest: a pitched sound
                {
                    const double a = mag[(size_t) pk - 1], bb = mag[(size_t) pk], c = mag[(size_t) pk + 1];
                    const double off = (a - 2 * bb + c) != 0 ? 0.5 * (a - c) / (a - 2 * bb + c) : 0.0;
                    const double fr = (pk + juce::jlimit (-0.5, 0.5, off)) * ra / Nf;
                    out.note = (int) std::round (12.0 * std::log2 (fr / 440.0) + 69.0);
                    hasPitch = out.note >= 12 && out.note <= 120;
                    if (! hasPitch) out.note = -1;
                }
            }
        }

        // the kind of sound
        juce::String type;
        const bool drumName = nameType == "kick" || nameType == "snare" || nameType == "clap" || nameType == "hat" || nameType == "open hat" || nameType == "perc" || nameType == "drum loop";
        if (out.kind == 1)
        {
            if (drumName) type = "drum loop";
            else if (nameType == "bass") type = "bass loop";
            else if (nameType == "vocal") type = "vocal";
            else if (nameType == "synth" || nameType == "pad") type = "melody loop";
            else if (bassFrac > 0.6 && tonalish) type = "bass loop";
            else if (tonalish) type = "melody loop";
            else type = "drum loop";
        }
        else if (nameType.isNotEmpty()) type = nameType;
        else if (out.kind == 0)
        {
            if (hiFrac > 0.45) type = secs < 0.3 ? "hat" : "open hat";
            else if (bassFrac > 0.6) type = secs <= 1.0 ? "kick" : "bass";
            else if (flat > 0.2) type = (onsets >= 2 && secs < 0.5) ? "clap" : (secs < 0.8 ? "snare" : "fx");
            else if (hasPitch) type = centroid < 500.0 ? "bass" : "synth";
            else type = "perc";
        }
        else type = tonalish ? "pad" : (flat > 0.3 ? "texture" : "other");
        out.type = type;
        if (nameRoot >= 0 && out.kind != 0 && type != "drum loop" && ! ignoreNameKey.load()) { out.root = nameRoot; out.scale = nameScale; out.conf = 1.0f; }   // a key in the name wins over the guess
        if (type == "drum loop" && out.kind != 0) { out.root = -1; out.scale = -1; }
        (void) loFrac;
        return true;
    }

    inline juce::String keyText (const SampleInfo& s)
    {
        if (s.kind == 0) return s.note >= 0 ? juce::String (noteName (s.note)) + juce::String (s.note / 12 - 1) : juce::String();
        return s.root >= 0 ? juce::String (noteName (s.root)) + (s.scale == 1 ? " min" : " maj") : juce::String();
    }
}

// The index of a folder of samples: scans it with several threads, keeps what it found in a cache file (only new or changed files are analysed on
// the next scan), and hands a snapshot to the window.
class SampleIndex : private juce::Thread
{
public:
    explicit SampleIndex (const juce::File& cache = cacheFile()) : juce::Thread ("Sample scan"), cachePath (cache) { load(); loadEdits(); }
    ~SampleIndex() override { cancel(); }

    static juce::File cacheFile() { return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("TrackerDAW").getChildFile ("SampleLibrary.json"); }

    juce::File getRoot() const { const juce::ScopedLock sl (lock); return root; }
    void setRoot (const juce::File& r) { cancel(); { const juce::ScopedLock sl (lock); root = r; entries.clear(); } ++version; save(); }

    // retryUnreadable: also try the files again that could not be read last time
    void startScan (bool retryUnreadable = false)
    {
        cancel();
        if (! getRoot().isDirectory()) return;
        retryBad = retryUnreadable; scannedOnce = true;
        done = 0; total = 0; analysed = 0; scanning = true;
        startThread();
    }
    void cancel() { stopThread (120000); scanning = false; }   // (the scan stops between two files; a long timeout, because a thread that is killed leaves the workers without their data)
    bool isScanning() const { return scanning.load(); }
    bool hasScanned() const { return scannedOnce.load(); }   // a scan was started since the program started
    int getDone() const { return done.load(); }
    int getTotal() const { return total.load(); }
    int getAnalysedCount() const { return analysed.load(); }
    int getVersion() const { return version.load(); }

    // the entries with the hand-made corrections applied
    std::vector<SampleInfo> snapshot() const
    {
        const juce::ScopedLock sl (lock);
        auto v = entries;
        v.erase (std::remove_if (v.begin(), v.end(), [] (const SampleInfo& s) { return s.kind < 0; }), v.end());   // (files that could not be read)
        if (! edits.empty())
            for (auto& s : v) { auto it = edits.find (s.path); if (it != edits.end()) applyEdit (s, it->second); }
        return v;
    }

    // Hand-made corrections (kept in their own file, so rescans and re-analysis never undo them). null = leave that part as it is.
    void setEdits (const juce::StringArray& paths, int kind, const juce::String* type, const juce::String* style)
    {
        {
            const juce::ScopedLock sl (lock);
            for (auto& p : paths)
            {
                auto& e = edits[p];
                if (kind >= 0) e.kind = kind;
                if (type != nullptr) { e.hasType = true; e.type = *type; }
                if (style != nullptr) { e.hasStyle = true; e.style = *style; }
            }
        }
        saveEdits();
    }
    void clearEdits (const juce::StringArray& paths) { { const juce::ScopedLock sl (lock); for (auto& p : paths) edits.erase (p); } saveEdits(); }
    int getEditCount() const { const juce::ScopedLock sl (lock); return (int) edits.size(); }

    static void applyEdit (SampleInfo& s, const SampleEdit& e)
    {
        if (e.kind >= 0) s.kind = e.kind;
        if (e.hasType) s.type = e.type;
        if (e.hasStyle) s.style = e.style;
        s.edited = true;
    }

    static bool isAudioFile (const juce::File& f)
    {
        const auto e = f.getFileExtension().toLowerCase();
        return e == ".wav" || e == ".aif" || e == ".aiff" || e == ".flac" || e == ".ogg" || e == ".mp3";
    }

    // Scans and waits (used by the self-test).
    void scanBlocking (int timeoutMs)
    {
        startScan();
        const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
        while (scanning.load() && juce::Time::getMillisecondCounter() < end) juce::Thread::sleep (20);
    }

private:
    void run() override
    {
        const auto rootDir = getRoot();
        std::vector<juce::File> files;
        for (const auto& e : juce::RangedDirectoryIterator (rootDir, true, "*", juce::File::findFiles))
        {
            if (threadShouldExit()) { scanning = false; return; }
            if (isAudioFile (e.getFile())) files.push_back (e.getFile());
        }
        total = (int) files.size();

        std::map<juce::String, SampleInfo> old;
        { const juce::ScopedLock sl (lock); for (auto& s : entries) old[s.path] = s; }
        std::vector<SampleInfo> result (files.size());
        std::vector<char> have (files.size(), 0);
        std::vector<size_t> todo;
        for (size_t i = 0; i < files.size(); ++i)
        {
            auto it = old.find (files[i].getFullPathName());
            if (it != old.end() && it->second.size == files[i].getSize() && it->second.mtime == files[i].getLastModificationTime().toMilliseconds()
                && (it->second.kind >= 0 || ! retryBad.load()))
            { result[i] = it->second; have[i] = 1; ++done; }
        }
        for (size_t i = 0; i < files.size(); ++i) if (! have[i]) todo.push_back (i);

        std::mutex mtx;
        // the cached entries show up straight away
        publish (result, have);

        // Plain worker threads that take the next file from a shared counter (one pool job per file made a huge library crawl and, when the scan was
        // stopped, left jobs running on data that no longer existed). They check for a stop request between files and are always joined before this
        // function returns, so nothing outlives the data it works on.
        std::atomic<int> sinceLast { 0 };
        std::atomic<size_t> next { 0 };
        const int nThreads = juce::jlimit (1, 16, juce::SystemStats::getNumCpus() - 2);   // leaves room for the audio and the window
        std::atomic<int> running { nThreads };
        std::vector<std::thread> workers;
        for (int t = 0; t < nThreads; ++t)
            workers.emplace_back ([&]
            {
                for (;;)
                {
                    if (threadShouldExit()) break;
                    const size_t k = next.fetch_add (1);
                    if (k >= todo.size()) break;
                    const size_t idx = todo[k];
                    SampleInfo si;
                    bool ok = false;
                    try { ok = SampleAnalysis::analyse (files[idx], rootDir, si); } catch (...) { ok = false; }
                    if (! ok)   // remember the file as unreadable, so the next scan does not spend time on it again
                    {
                        si = SampleInfo {}; si.kind = -1; si.path = files[idx].getFullPathName();
                        si.size = files[idx].getSize(); si.mtime = files[idx].getLastModificationTime().toMilliseconds();
                    }
                    { std::lock_guard<std::mutex> g (mtx); result[idx] = std::move (si); have[idx] = 1; }
                    ++done; ++analysed; ++sinceLast;
                }
                --running;
            });
        int lastPublished = 0;
        auto lastPubMs = juce::Time::getMillisecondCounter(), lastSaveMs = lastPubMs;
        while (running.load() > 0)
        {
            juce::Thread::sleep (150);
            const auto now = juce::Time::getMillisecondCounter();
            // copying a snapshot of a huge library is not free: publish at most every 2 s, and keep the cache file up to date every 2 minutes
            if (sinceLast.load() - lastPublished >= 40 && now - lastPubMs > 2000)
            { lastPublished = sinceLast.load(); lastPubMs = now; std::lock_guard<std::mutex> g (mtx); publish (result, have); }
            if (now - lastSaveMs > 120000) { lastSaveMs = now; save(); }
        }
        for (auto& w : workers) w.join();
        { std::lock_guard<std::mutex> g (mtx); publish (result, have); }
        save();
        scanning = false;
    }

    void publish (const std::vector<SampleInfo>& result, const std::vector<char>& have)
    {
        std::vector<SampleInfo> v;
        for (size_t i = 0; i < result.size(); ++i) if (have[i] != 0) v.push_back (result[i]);
        { const juce::ScopedLock sl (lock); entries = std::move (v); }
        ++version;
    }

    void save() const
    {
        juce::Array<juce::var> arr;
        juce::File r;
        { const juce::ScopedLock sl (lock);
          r = root;
          for (auto& s : entries)
              arr.add (juce::Array<juce::var> { s.path, juce::String (s.size), juce::String (s.mtime), s.secs, s.rate, s.ch, s.kind, s.bpm, s.root, s.scale, s.note, s.conf, s.type, s.style, s.pack }); }
        auto* o = new juce::DynamicObject();
        o->setProperty ("version", 2); o->setProperty ("root", r.getFullPathName()); o->setProperty ("entries", arr);
        auto f = cachePath; f.getParentDirectory().createDirectory();
        f.replaceWithText (juce::JSON::toString (juce::var (o), true));
    }

    juce::File editsFile() const { return cachePath.getSiblingFile (cachePath.getFileNameWithoutExtension() + "_edits.json"); }

    void saveEdits() const
    {
        juce::Array<juce::var> arr;
        { const juce::ScopedLock sl (lock);
          for (auto& kv : edits)
              arr.add (juce::Array<juce::var> { kv.first, kv.second.kind, kv.second.hasType, kv.second.type, kv.second.hasStyle, kv.second.style }); }
        auto* o = new juce::DynamicObject();
        o->setProperty ("version", 1); o->setProperty ("edits", arr);
        auto f = editsFile(); f.getParentDirectory().createDirectory();
        f.replaceWithText (juce::JSON::toString (juce::var (o), true));
    }

    void loadEdits()
    {
        const auto v = juce::JSON::parse (editsFile());
        if (! v.isObject()) return;
        if (auto* a = v["edits"].getArray())
            for (auto& e : *a)
            {
                auto* r = e.getArray();
                if (r == nullptr || r->size() < 6) continue;
                SampleEdit d; d.kind = (int) (*r)[1]; d.hasType = (bool) (*r)[2]; d.type = (*r)[3].toString(); d.hasStyle = (bool) (*r)[4]; d.style = (*r)[5].toString();
                edits[(*r)[0].toString()] = d;
            }
    }

    void load()
    {
        const auto v = juce::JSON::parse (cachePath);
        if (! v.isObject() || (int) v["version"] != 2) return;   // 2: the loop / one-shot decision changed, so older caches are analysed again
        root = juce::File (v["root"].toString());
        if (auto* a = v["entries"].getArray())
            for (auto& e : *a)
            {
                auto* r = e.getArray();
                if (r == nullptr || r->size() < 15) continue;
                SampleInfo s;
                s.path = (*r)[0].toString(); s.size = (*r)[1].toString().getLargeIntValue(); s.mtime = (*r)[2].toString().getLargeIntValue();
                s.secs = (float) (double) (*r)[3]; s.rate = (int) (*r)[4]; s.ch = (int) (*r)[5]; s.kind = (int) (*r)[6]; s.bpm = (float) (double) (*r)[7];
                s.root = (int) (*r)[8]; s.scale = (int) (*r)[9]; s.note = (int) (*r)[10]; s.conf = (float) (double) (*r)[11];
                s.type = (*r)[12].toString(); s.style = (*r)[13].toString(); s.pack = (*r)[14].toString();
                entries.push_back (std::move (s));
            }
    }

    mutable juce::CriticalSection lock;
    juce::File cachePath, root;
    std::vector<SampleInfo> entries;
    std::unordered_map<juce::String, SampleEdit> edits;   // by path
    std::atomic<int> done { 0 }, total { 0 }, analysed { 0 }, version { 0 };
    std::atomic<bool> scanning { false }, scannedOnce { false }, retryBad { false };
};
}
