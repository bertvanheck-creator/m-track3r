// PromoMaker.inc - included at the end of MainComponent.cpp (dev only, 0.3.249 / 0.3.250)
// `--shot-promo <dir> --promo-audio <sound file>`: a promotional film of the app on the given music, 1920 x 1080 at 30 frames, written by the app's own
// video encoder (Media Foundation H.264 + AAC) into <dir>/M-Track3r-promo.mp4, with a log in <dir>/promo.txt and check pictures (still_NNNN.png).
// Nothing is shown on or taken from the screen: the views are painted off the screen.
//   1. The music is read and listened to: its tempo and downbeats (a comb over the kicks), the drops (the biggest jumps of the bass between bars), the
//      breakdown. --promo-bpm, --promo-grid <a downbeat in s>, --promo-drops <a,b> take their place when given.
//   2. The demo song (Trap, or --promo-demo N) is set to that tempo and starts so that its bars fall on the music's bars. The Visual synth exports it to
//      <dir>/vj.mp4 while hearing the music instead of the song (promoAudioHook), so the pictures behind the film move with the music.
//   3. Frame by frame: the app's engine plays the song silently up to the frame's time (the play line, the meters and the synth screens move), the view of
//      the moment is painted, moved by a camera, laid over the visuals with a caption, a spectrum, flashes on the hits, and encoded with the music.
// Story on the bars (0.3.251: two bars a part, a hard cut in each, words slammed in; nine clips of visuals, one look each, cut per bar):
// title - pattern - piano roll - lanes - session - automation - mixer - six engines in quickening cuts - (drop) Vowel - effects - layers -
// automate every layer - (drop) the Visual synth - themes - the end card.

struct PromoMusic
{
    static constexpr double sr = 48000.0;
    std::vector<float> l, r;
    double length = 0.0, bpm = 150.0, beat = 0.4, bar = 1.6, anchor = 0.0, d1 = 0.0, d2 = 0.0, brk = 0.0, offset = 0.0, first = 0.0;
    std::vector<float> kick;   // 100 per second, 0..1: a kick (a jump in the bass), falling away in 0.15 s
    float kickAt (double t) const { const int i = (int) (t * 100.0); return i >= 0 && i < (int) kick.size() ? kick[(size_t) i] : 0.0f; }
    int beatIndex (double t) const { return (int) std::floor ((t - anchor) / beat + 1.0e-6); }

    bool load (const juce::File& f, juce::String& err)
    {
        std::vector<float> a, b; double rate = 0.0;
        if (! VideoReader::readAudio (f, a, b, rate, err)) return false;
        if (a.empty() || rate <= 0.0) { err = "no sound in it"; return false; }
        if (b.size() != a.size()) b = a;
        if (std::abs (rate - sr) < 0.5) { l = std::move (a); r = std::move (b); }
        else   // (linear, enough for a film)
        {
            const auto n = (size_t) ((double) a.size() * sr / rate);
            l.resize (n); r.resize (n);
            for (size_t i = 0; i < n; ++i)
            {
                const double p = (double) i * rate / sr; const auto k = juce::jmin ((size_t) p, a.size() - 1); const float fr = (float) (p - (double) k);
                const auto k1 = juce::jmin (k + 1, a.size() - 1);
                l[i] = a[k] + (a[k1] - a[k]) * fr; r[i] = b[k] + (b[k1] - b[k]) * fr;
            }
        }
        length = (double) l.size() / sr;
        if (length <= 8.0) { err = "shorter than 8 seconds"; return false; }
        return true;
    }

    void analyse (const juce::StringArray& args, const std::function<void (const juce::String&)>& log)
    {
        auto arg = [&] (const char* name) { const int i = args.indexOf (name); return i >= 0 && i + 1 < args.size() ? args[i + 1].unquoted().trim() : juce::String(); };
        const int hop = 480, n = (int) (l.size() / (size_t) hop);
        std::vector<float> fullDb ((size_t) n), lowDb ((size_t) n);
        float lp = 0.0f; const float k = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 120.0f / (float) sr);
        for (int i = 0; i < n; ++i)
        {
            double sf = 0.0, sl = 0.0;
            for (int j = 0; j < hop; ++j)
            {
                const auto s = (size_t) (i * hop + j);
                const float x = 0.5f * (l[s] + r[s]);
                lp += k * (x - lp); sf += (double) x * x; sl += (double) lp * lp;
            }
            fullDb[(size_t) i] = (float) (10.0 * std::log10 (sf / hop + 1.0e-12));
            lowDb[(size_t) i] = (float) (10.0 * std::log10 (sl / hop + 1.0e-12));
        }
        std::vector<float> on ((size_t) n, 0.0f), lon ((size_t) n, 0.0f);
        for (int i = 2; i < n; ++i)
        {
            on[(size_t) i] = juce::jmax (0.0f, fullDb[(size_t) i] - fullDb[(size_t) i - 1]);
            lon[(size_t) i] = lowDb[(size_t) i] < -45.0f ? 0.0f : juce::jmax (0.0f, lowDb[(size_t) i] - lowDb[(size_t) i - 2]);
        }
        {   // the kick envelope (for the pulses)
            std::vector<float> s (lon); std::sort (s.begin(), s.end());
            const float top = juce::jmax (1.0f, s[(size_t) (0.985 * (double) (s.size() - 1))]);
            kick.assign ((size_t) n, 0.0f);
            float e = 0.0f;
            const float fall = std::exp (-0.01f / 0.15f);
            for (int i = 0; i < n; ++i) { e = juce::jmax (juce::jmin (1.0f, lon[(size_t) i] / top), e * fall); kick[(size_t) i] = e; }
        }
        // the tempo: the strongest repeat of the onsets between 100 and 190 BPM, then a fine comb over the kicks for tempo and phase together
        int bestLag = 40; double bestS = -1.0;
        for (int lag = 32; lag <= 60; ++lag)
        {
            double s = 0.0;
            for (int i = 0; i + lag < n; ++i) s += (double) on[(size_t) i] * on[(size_t) (i + lag)];
            s /= (double) juce::jmax (1, n - lag);
            if (s > bestS) { bestS = s; bestLag = lag; }
        }
        auto lonAt = [&] (double t) { const double p = t * 100.0; const int i = (int) p; if (i < 0 || i + 1 >= n) return 0.0f; const float f = (float) (p - i); return lon[(size_t) i] + (lon[(size_t) i + 1] - lon[(size_t) i]) * f; };
        const double bpm0 = 6000.0 / bestLag;
        double phase = 0.0;
        { double bs = -1.0;
          for (double b = bpm0 - 3.0; b <= bpm0 + 3.0; b += 0.02)
          {
              const double bt = 60.0 / b;
              for (double ph = 0.0; ph < bt; ph += 0.005)
              {
                  double s = 0.0;
                  for (double t = ph; t < length; t += bt) s += lonAt (t);
                  if (s > bs) { bs = s; bpm = b; phase = ph; }
              }
          } }
        if (arg ("--promo-bpm").isNotEmpty()) bpm = arg ("--promo-bpm").getDoubleValue();
        beat = 60.0 / bpm; bar = 4.0 * beat;
        // the downbeat and the drops: for each of the four beats as the first of the bar, the bars' bass and the biggest jumps of the bass into a loud part
        // (two bars after against two bars before); a drop falls on a downbeat, so the beat whose best jump is the biggest is the downbeat
        auto meanLow = [&] (double a, double b) { double s = 0.0; int c = 0; for (int i = juce::jmax (0, (int) (a * 100.0)); i < juce::jmin (n, (int) (b * 100.0)); ++i) { s += lowDb[(size_t) i]; ++c; } return c > 0 ? s / c : -90.0; };
        std::vector<double> barT, barLow;
        std::vector<std::pair<double, int>> cand;
        auto grid = [&] (double a0)
        {
            barT.clear(); barLow.clear(); cand.clear();
            for (double t = a0; t + bar <= length; t += bar) { barT.push_back (t); barLow.push_back (meanLow (t, t + bar)); }
            std::vector<double> sorted (barLow); std::sort (sorted.begin(), sorted.end());
            const double median = sorted.empty() ? -30.0 : sorted[sorted.size() / 2];
            for (int j = 2; j + 1 < (int) barT.size(); ++j)
            {
                if (barT[(size_t) j] < 6.0) continue;
                const double after = 0.5 * (barLow[(size_t) j] + barLow[(size_t) j + 1]), before = 0.5 * (barLow[(size_t) j - 1] + barLow[(size_t) j - 2]);
                cand.push_back ({ (after - before) + (after - median), j });
            }
            std::sort (cand.begin(), cand.end(), [] (const auto& x, const auto& y) { return x.first > y.first; });
            return cand.empty() ? -1.0e9 : cand[0].first;
        };
        double bestA = phase, bestJ = -1.0e9;
        for (int q = 0; q < 4; ++q)
        {
            const double a0 = std::fmod (phase + q * beat, bar);
            const double j = grid (a0);
            if (j > bestJ) { bestJ = j; bestA = a0; }
        }
        anchor = bestA;
        if (arg ("--promo-grid").isNotEmpty()) anchor = std::fmod (arg ("--promo-grid").getDoubleValue(), bar);
        grid (anchor);
        int j1 = cand.empty() ? 0 : cand[0].second, j2 = j1;
        for (const auto& c : cand) if (std::abs (c.second - j1) >= 6) { j2 = c.second; break; }
        if (j2 < j1) std::swap (j1, j2);
        d1 = barT.empty() ? 20.0 : barT[(size_t) j1];
        d2 = barT.empty() ? 40.0 : barT[(size_t) j2];
        if (arg ("--promo-drops").isNotEmpty()) { const auto v = juce::StringArray::fromTokens (arg ("--promo-drops"), ",", ""); d1 = v[0].getDoubleValue(); d2 = v[1].getDoubleValue(); }
        // the breakdown: the quietest bar between the drops (not in the first four bars after the first)
        brk = d1 + 4.0 * bar;
        { double lo = 1.0e9;
          for (size_t j = 0; j < barT.size(); ++j) if (barT[j] >= d1 + 4.0 * bar - 0.01 && barT[j] < d2 - 0.01 && barLow[j] < lo) { lo = barLow[j]; brk = barT[j]; } }
        if (d2 - brk > 3.0 * bar) brk = d2 - 2.0 * bar;
        offset = std::fmod (d1, bar);
        first = d1; while (first - 4.0 * bar >= 2.0) first -= 4.0 * bar;
        log ("music: " + juce::String (length, 2) + " s, " + juce::String (bpm, 2) + " BPM (coarse " + juce::String (bpm0, 1) + "), bar " + juce::String (bar, 3) + " s, downbeat "
             + juce::String (anchor, 3) + " s, first phrase " + juce::String (first, 2) + ", drops " + juce::String (d1, 2) + " / " + juce::String (d2, 2) + ", breakdown "
             + juce::String (brk, 2) + ", the song starts at " + juce::String (offset, 3) + " s");
    }
};

namespace promo
{
inline juce::Font font (float h, bool bold) { return juce::Font (juce::FontOptions ("Segoe UI", h, bold ? juce::Font::bold : juce::Font::plain)); }
inline float ease (float x) { x = juce::jlimit (0.0f, 1.0f, x); return x * x * (3.0f - 2.0f * x); }
inline float easeOut (float x) { x = juce::jlimit (0.0f, 1.0f, x); return 1.0f - (1.0f - x) * (1.0f - x) * (1.0f - x); }
inline juce::String dot() { return juce::String (juce::CharPointer_UTF8 ("\xc2\xb7")); }
inline float textWidth (const juce::Font& f, const juce::String& s) { juce::GlyphArrangement ga; ga.addLineOfText (f, s, 0.0f, 0.0f); return ga.getBoundingBox (0, -1, true).getWidth(); }

// a picture of the app on a card, seen through a camera: `zoom` (1 = the whole picture) around `focus` (0..1 of the picture)
inline void card (juce::Graphics& g, const juce::Image& img, juce::Rectangle<float> r, float alpha, float zoom = 1.0f, juce::Point<float> focus = { 0.5f, 0.5f })
{
    if (! img.isValid() || alpha <= 0.002f) return;
    const float rad = 14.0f;
    juce::Path p; p.addRoundedRectangle (r, rad);
    juce::DropShadow (juce::Colours::black.withAlpha (0.55f * alpha), 36, { 0, 16 }).drawForPath (g, p);
    g.saveState();
    g.reduceClipRegion (p);
    g.setOpacity (alpha);
    const float z = juce::jmax (1.0f, zoom);
    const float sw = (float) img.getWidth() / z, sh = (float) img.getHeight() / z;
    const float sx = juce::jlimit (0.0f, (float) img.getWidth() - sw, focus.x * (float) img.getWidth() - sw * 0.5f);
    const float sy = juce::jlimit (0.0f, (float) img.getHeight() - sh, focus.y * (float) img.getHeight() - sh * 0.5f);
    g.drawImage (img, juce::roundToInt (r.getX()), juce::roundToInt (r.getY()), juce::roundToInt (r.getWidth()), juce::roundToInt (r.getHeight()),
                 juce::roundToInt (sx), juce::roundToInt (sy), juce::roundToInt (sw), juce::roundToInt (sh));
    g.restoreState();
    g.setColour (juce::Colours::white.withAlpha (0.12f * alpha));
    g.strokePath (p, juce::PathStrokeType (1.5f));
}

inline juce::Rectangle<float> cardRect (const juce::Image& img, juce::Rectangle<float> area, float scale)
{
    if (! img.isValid()) return area;
    const float s = juce::jmin (area.getWidth() / (float) img.getWidth(), area.getHeight() / (float) img.getHeight()) * scale;
    return juce::Rectangle<float> ((float) img.getWidth() * s, (float) img.getHeight() * s).withCentre (area.getCentre());
}

// a line of words that come in one after the other (each rises and fades in)
inline void words (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> line, const juce::Font& f, juce::Colour c, float since, float out, float stagger)
{
    juce::StringArray w; w.addTokens (text, " ", "");
    w.removeEmptyStrings();
    const float space = textWidth (f, "a b") - textWidth (f, "ab");
    float total = 0.0f;
    std::vector<float> ws;
    for (auto& s : w) { ws.push_back (textWidth (f, s)); total += ws.back(); }
    total += space * (float) juce::jmax (0, w.size() - 1);
    float x = line.getCentreX() - total * 0.5f;
    g.setFont (f);
    for (int i = 0; i < w.size(); ++i)
    {
        const float d = since - (float) i * stagger;
        const float e = easeOut (d / 0.32f);
        const float a = e * out;
        if (a > 0.003f)
        {
            const float dy = (1.0f - e) * 26.0f;
            const juce::Rectangle<float> r (x - 2.0f, line.getY() + dy, ws[(size_t) i] + 12.0f, line.getHeight());
            g.setColour (juce::Colours::black.withAlpha (0.35f * a));
            g.drawText (w[i], r.translated (0.0f, 3.0f), juce::Justification::centredLeft, false);
            g.setColour (c.withMultipliedAlpha (a));
            g.drawText (w[i], r, juce::Justification::centredLeft, false);
        }
        x += ws[(size_t) i] + space;
    }
}

// the caption: an accent bar that grows, the headline word by word, the line under it; `out` fades it all
inline void caption (juce::Graphics& g, const juce::String& head, const juce::String& sub, juce::Rectangle<float> area, float since, float out, juce::Colour accent)
{
    if (out <= 0.002f || since < 0.0f) return;
    const float headH = 66.0f, subH = 30.0f;
    auto block = area.withSizeKeepingCentre (area.getWidth(), headH + 14.0f + subH);
    const float bw = 70.0f * easeOut (since / 0.4f);
    g.setColour (accent.withAlpha (out));
    g.fillRoundedRectangle (juce::Rectangle<float> (bw, 5.0f).withCentre ({ block.getCentreX(), block.getY() - 14.0f }), 2.5f);
    words (g, head, block.removeFromTop (headH), font (headH, true), juce::Colours::white, since, out, 0.07f);
    block.removeFromTop (14.0f);
    g.setFont (font (subH, false));
    const float sa = ease ((since - 0.35f) / 0.4f) * out;
    g.setColour (juce::Colours::white.withAlpha (0.8f * sa));
    g.drawText (sub, block.removeFromTop (subH + 6.0f).translated (0.0f, (1.0f - sa) * 10.0f), juce::Justification::centred, false);
}

// a small label in a pill (the name of an engine, of a theme)
inline void chip (juce::Graphics& g, const juce::String& text, juce::Point<float> topRight, float a, juce::Colour accent)   // (hangs left of topRight)
{
    if (a <= 0.002f) return;
    const auto f = font (24.0f, true).withExtraKerningFactor (0.12f);
    const float w = textWidth (f, text) + 40.0f;
    juce::Rectangle<float> r (topRight.x - w, topRight.y, w, 44.0f);
    g.setColour (juce::Colours::black.withAlpha (0.65f * a)); g.fillRoundedRectangle (r, 22.0f);
    g.setColour (accent.withAlpha (a)); g.drawRoundedRectangle (r.reduced (1.0f), 21.0f, 2.0f);
    g.setFont (f); g.setColour (juce::Colours::white.withAlpha (a));
    g.drawText (text, r, juce::Justification::centred, false);
}

// the name of the app, letter by letter (each comes in big and shrinks to its place), its "3" in the accent colour
inline void wordmark (juce::Graphics& g, juce::Point<float> centre, float h, juce::Colour accent, float since, float alpha, float pulse)
{
    const auto f = font (h, true).withExtraKerningFactor (0.05f);
    juce::GlyphArrangement ga; ga.addLineOfText (f, "M-TRACK3R", 0.0f, 0.0f);
    const auto bb = ga.getBoundingBox (0, -1, true);
    const float ox = centre.x - bb.getCentreX(), oy = centre.y - bb.getCentreY();
    for (int i = 0; i < ga.getNumGlyphs(); ++i)
    {
        const auto& gl = ga.getGlyph (i);
        const float d = since - (float) i * 0.09f;
        const float e = easeOut (d / 0.45f);
        const float a = e * alpha;
        if (a <= 0.003f) continue;
        const float sc = (1.0f + (1.0f - e) * 1.6f) * pulse;
        const auto gb = gl.getBounds().translated (ox, oy);
        juce::Path p; gl.createPath (p);
        p.applyTransform (juce::AffineTransform::translation (ox, oy).scaled (sc, sc, gb.getCentreX(), gb.getCentreY()));
        g.setColour (juce::Colours::black.withAlpha (0.3f * a));
        g.fillPath (p, juce::AffineTransform::translation (0.0f, 5.0f));
        g.setColour ((gl.getCharacter() == '3' ? accent : juce::Colours::white).withAlpha (a));
        g.fillPath (p);
    }
}

// sixteen steps of a sequencer, the one of the beat lit (as on the splash screen)
inline void steps (juce::Graphics& g, juce::Point<float> centre, int lit, juce::Colour accent, float a)
{
    if (a <= 0.002f) return;
    const float sz = 18.0f, gap = 10.0f, w = 16.0f * sz + 15.0f * gap;
    for (int i = 0; i < 16; ++i)
    {
        juce::Rectangle<float> r (centre.x - w * 0.5f + (float) i * (sz + gap), centre.y - sz * 0.5f, sz, sz);
        const bool on = i == lit, beat = i % 4 == 0;
        g.setColour ((on ? accent : juce::Colours::white.withAlpha (beat ? 0.32f : 0.16f)).withMultipliedAlpha (a));
        g.fillRoundedRectangle (on ? r.expanded (2.0f) : r, 4.0f);
    }
}

// an in-place radix-2 FFT (re, im of a power-of-two length)
inline void fft (std::vector<float>& re, std::vector<float>& im)
{
    const size_t n = re.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; (j & bit) != 0; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); }
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = -juce::MathConstants<double>::twoPi / (double) len;
        for (size_t i = 0; i < n; i += len)
            for (size_t k = 0; k < len / 2; ++k)
            {
                const float wr = (float) std::cos (ang * (double) k), wi = (float) std::sin (ang * (double) k);
                const size_t a = i + k, b = i + k + len / 2;
                const float vr = re[b] * wr - im[b] * wi, vi = re[b] * wi + im[b] * wr;
                re[b] = re[a] - vr; im[b] = im[a] - vi; re[a] += vr; im[a] += vi;
            }
    }
}
// a word or two, slammed in: big, from larger to its size, the full stop in the accent colour; pulses on the beat
inline void slam (juce::Graphics& g, const juce::String& text, juce::Point<float> centre, float h, juce::Colour accent, float since, float out, float beatPulse)
{
    if (since < 0.0f || out <= 0.002f || text.isEmpty()) return;
    const auto f = font (h, true).withExtraKerningFactor (0.06f);
    juce::GlyphArrangement ga; ga.addLineOfText (f, text, 0.0f, 0.0f);
    const auto bb = ga.getBoundingBox (0, -1, true);
    const float e = easeOut (since / 0.16f);
    const float sc = (1.0f + 0.4f * (1.0f - e)) * (1.0f + 0.025f * beatPulse);
    const float a = juce::jlimit (0.0f, 1.0f, since / 0.06f) * out;
    const auto tr = juce::AffineTransform::translation (centre.x - bb.getCentreX(), centre.y - bb.getCentreY()).scaled (sc, sc, centre.x, centre.y);
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < ga.getNumGlyphs(); ++i)
        {
            const auto& gl = ga.getGlyph (i);
            if (gl.isWhitespace()) continue;
            juce::Path p; gl.createPath (p);
            p.applyTransform (tr);
            if (pass == 0) { g.setColour (juce::Colours::black.withAlpha (0.45f * a)); g.fillPath (p, juce::AffineTransform::translation (0.0f, h * 0.06f)); }
            else { g.setColour ((gl.getCharacter() == '.' ? accent : juce::Colours::white).withAlpha (a)); g.fillPath (p); }
        }
}
} // namespace promo

void MainComponent::makePromo (const juce::File& dir)
{
    dir.createDirectory();
    auto logFile = dir.getChildFile ("promo.txt");
    logFile.replaceWithText ("M-Track3r promo " + juce::String (JUCE_APPLICATION_VERSION_STRING) + "\n");
    std::function<void (const juce::String&)> log = [logFile] (const juce::String& s) { logFile.appendText (s + "\n"); };
    const auto args = juce::JUCEApplication::getCommandLineParameterArray();
    auto arg = [&] (const char* name) { const int i = args.indexOf (name); return i >= 0 && i + 1 < args.size() ? args[i + 1].unquoted().trim() : juce::String(); };
    const int demo = arg ("--promo-demo").isNotEmpty() ? arg ("--promo-demo").getIntValue() : 4;   // 4: Trap
    auto music = std::make_shared<PromoMusic>();
    {
        juce::String err;
        if (arg ("--promo-audio").isEmpty()) err = "no --promo-audio given";
        else if (music->load (juce::File (arg ("--promo-audio")), err)) err = {};
        if (err.isNotEmpty()) { log ("the music could not be read: " + err); juce::JUCEApplication::getInstance()->quit(); return; }
        music->analyse (args, log);
    }
    Config::get().scheme = "Aurora"; Config::get().patternBg = 0; Config::get().chordColour = 0;   // (in memory only)
    Config::get().smoothScroll = true; grid.smooth = true;
    applyConfig(); synfx::refreshSkin();
    loadDemo (demo);
    { const juce::ScopedLock sl (song.lock); song.bpm = (decltype (song.bpm)) music->bpm; }
    // the Visual synth's export hears the music (from where the song starts in the film on) instead of the song
    promoAudioHook = [music] (VisExportAudio& out)
    {
        const auto off = juce::jmin ((size_t) (music->offset * PromoMusic::sr), music->l.size());
        out.l.assign (music->l.begin() + (std::ptrdiff_t) off, music->l.end());
        out.r.assign (music->r.begin() + (std::ptrdiff_t) off, music->r.end());
        out.sampleRate = PromoMusic::sr;
        out.lead = 0;
    };
    if (auto* w = getTopLevelComponent()) w->setSize (1920, 1080 + 31);
    setSize (1920, 1080);
    {   // the Visual synth: section looks of the song, the bass and the highs moving it, no text, never the camera
        const juce::ScopedLock sl (song.lock);
        auto& r = song.visualRig;
        r.routes.push_back ({ kVisSrcBass, vpZoom, 0.45f, 0.0f, 200.0f, 0 });
        r.routes.push_back ({ kVisSrcHigh, vpGlow, 0.6f, 10.0f, 260.0f, 0 });
        r.routes.push_back ({ kVisSrcBar, vpPalette, 1.0f, 0.0f, 180.0f, 1 });
        r.routes.push_back ({ kVisSrcLfo1, vpHue, 0.25f, 0.0f, 180.0f, 0 });
        const auto map = VisSongMap::build (song);
        const int looks[] = { 3, 9, 14, 21, 5, 11, 17, 25 };
        const int ways[] = { 1, 2, 3, 6, 4, 5, 1, 2 };
        for (int i = 0; i < (int) map.blocks.size() && i < 8; ++i)
        {
            VisSectionLook s; s.section = map.blocks[(size_t) i].name; s.lookName = visPresetName (looks[i]); s.look = visPreset (looks[i], song.visual);
            s.transition = ways[i]; s.length = 1; s.early = false; s.energy = 0.5f + 0.06f * (float) i;
            if (r.sectionLook (s.section) == nullptr) r.sections.push_back (s);
        }
        r.mode = 1;
        r.text = {};
        song.visual.set (vpScene, 0.0f);
    }
    // the clips of visuals: vj0 follows the song's section looks, the others each one look of their own (all hear the same music: the film cuts between them)
    for (int i = 0; i < 16; ++i) dir.getChildFile ("vj" + juce::String (i) + ".mp4").deleteFile();
    std::vector<int> looks { -1, 5, 10, 17, 21, 24, 27, 32, 19 };
    if (arg ("--promo-clips").isNotEmpty()) looks.resize ((size_t) juce::jlimit (1, (int) looks.size(), arg ("--promo-clips").getIntValue()));
    VisualRig rigBase; VisualSettings visBase;
    { const juce::ScopedLock sl (song.lock); rigBase = song.visualRig; visBase = song.visual; }
    auto film = [this, dir, music, log]
    {
        juce::Timer::callAfterDelay (1500, [this, dir, music, log]
        {
            visuals.reset();   // (its windows and graphics are no longer needed)
            promoAudioHook = nullptr;
            makePromoFilm (dir, dir.getChildFile ("vj0.mp4"), music, log);
            juce::JUCEApplication::getInstance()->quit();
        });
    };
    auto& vs = visualSynth();
    vs.showWindow (false);
    const int offX = juce::Desktop::getInstance().getDisplays().getTotalBounds (true).getRight() + 200;
    if (auto* win = vs.getWindow()) win->setBounds (offX, 40, 1500, 900);
    vs.showExport (false);
    auto* ex = vs.getExport();
    if (ex == nullptr) { log ("no export window: no visuals"); film(); return; }
    ex->setBounds (offX, 60, 1240, 760);
    auto next = std::make_shared<std::function<void (int)>>();
    std::weak_ptr<std::function<void (int)>> weakNext = next;
    *next = [this, ex, dir, looks, rigBase, visBase, log, film, weakNext] (int k)
    {
        if (k >= (int) looks.size()) { film(); return; }
        auto self = weakNext.lock();
        bool camera = false;
        {
            const juce::ScopedLock sl (song.lock);
            song.visualRig = rigBase; song.visual = visBase;
            if (looks[(size_t) k] >= 0) { song.visualRig.mode = 0; song.visualRig.sections.clear(); song.visual = visPreset (looks[(size_t) k], visBase); }
            camera = visExportUsesCamera (song.visual, song.visualRig);
        }
        if (camera || self == nullptr) { log ("clip " + juce::String (k) + " would use the camera: skipped"); if (self != nullptr) (*self) (k + 1); else film(); return; }
        auto s = ex->getSettings();
        s.format = 0; s.fps = 30; s.quality = 2; s.part = 0; s.sound = false; s.text = {}; s.file = dir.getChildFile ("vj" + juce::String (k) + ".mp4");
        ex->setSettings (s);
        juce::Timer::callAfterDelay (k == 0 ? 3000 : 600, [ex, log, self, k, looks]
        {
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            ex->startExport ([log, self, k, looks, t0] (bool ok, juce::String say)
            {
                log ("visuals " + juce::String (k) + " (" + (looks[(size_t) k] < 0 ? juce::String ("section looks") : juce::String (visPresetName (looks[(size_t) k]))) + "): "
                     + (ok ? "ok " : "FAILED ") + say + " (" + juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, 1) + " s)");
                juce::Timer::callAfterDelay (400, [self, k] { (*self) (k + 1); });
            });
        });
    };
    promoChain = next;   // (kept alive until the film is made)
    (*next) (0);
}

void MainComponent::makePromoFilm (const juce::File& dir, const juce::File& vjFile, std::shared_ptr<PromoMusic> music, std::function<void (const juce::String&)> log)
{
    using namespace promo;
    juce::ignoreUnused (vjFile);
    constexpr int W = 1920, H = 1080, fps = 30;
    constexpr double sr = 48000.0;
    const double t0 = juce::Time::getMillisecondCounterHiRes();
    if (music == nullptr) { log ("no music"); return; }
    const auto& M = *music;
    const double length = M.length;
    const int frames = (int) std::floor (length * fps);
    const double bar = M.bar, beat = M.beat;
    // ---- the story, on the music's bars
    enum Kind { kTitle, kPattern, kRoll, kLanes, kSession, kAuto, kMixer, kEngines, kVowel, kFx, kLayers, kLayerAuto, kVisual, kThemes, kEnd };
    static const char* kindName[] = { "title", "pattern", "piano roll", "lanes", "session", "automation", "mixer", "engines", "vowel", "fx", "layers", "layer automation", "visuals", "themes", "end" };
    struct Part { int kind; double a, b, unit; };
    std::vector<Part> parts;
    const double d1 = M.d1, d2 = M.d2, tFirst = M.first;
    const double b1 = (d1 - tFirst) / 16.0, b2 = (d2 - d1) / 8.0;
    parts.push_back ({ kTitle, 0.0, tFirst, bar });
    { double x = tFirst;
      for (auto kn : { std::pair<int, int> { kPattern, 2 }, { kRoll, 2 }, { kLanes, 2 }, { kSession, 2 }, { kAuto, 2 }, { kMixer, 2 }, { kEngines, 4 } }) { parts.push_back ({ kn.first, x, x + kn.second * b1, b1 }); x += kn.second * b1; }
      x = d1;
      for (auto kn : { std::pair<int, int> { kVowel, 2 }, { kFx, 2 }, { kLayers, 2 }, { kLayerAuto, 2 } }) { parts.push_back ({ kn.first, x, x + kn.second * b2, b2 }); x += kn.second * b2; } }
    const double tThemes = juce::jmin (d2 + 8.0 * bar, length - 7.0), tEnd = juce::jmin (tThemes + 4.0 * bar, length - 3.2);
    parts.push_back ({ kVisual, d2, tThemes, bar });
    parts.push_back ({ kThemes, tThemes, tEnd, bar });
    parts.push_back ({ kEnd, tEnd, length, bar });
    { juce::String s = "story:"; for (auto& p : parts) s << " " << kindName[p.kind] << " " << juce::String (p.a, 2) << ","; log (s + " length " + juce::String (length, 2)); }
    auto partAt = [&] (double t) { int k = 0; for (int i = 0; i < (int) parts.size(); ++i) if (t >= parts[(size_t) i].a - 1.0e-9) k = i; return k; };
    // ---- the clips of visuals (all from the start of the song in the film; decoded together, the shown one turned into a picture)
    struct Vj { std::unique_ptr<VideoReader> rd; std::vector<juce::uint8> buf; double next = 0.0; bool ok = false, fresh = false; juce::Image img; };
    std::vector<Vj> vjs;
    for (int i = 0; i < 16; ++i)
    {
        const auto f = dir.getChildFile ("vj" + juce::String (i) + ".mp4");
        if (! f.existsAsFile()) continue;
        Vj v; v.rd = std::make_unique<VideoReader>();
        juce::String e;
        v.ok = v.rd->open (f, e);
        if (! v.ok) { log ("clip " + f.getFileName() + ": " + e); continue; }
        vjs.push_back (std::move (v));
    }
    log ("clips of visuals: " + juce::String ((int) vjs.size()));
    auto vjAdvance = [&] (double t)
    {
        for (auto& v : vjs)
            while (v.ok && v.next <= t + 0.001)
            {
                double ts = 0.0;
                if (! v.rd->next (v.buf, ts)) { v.ok = false; break; }
                v.next = ts + 1.0 / fps; v.fresh = true;
            }
    };
    auto vjImage = [&] (int i) -> const juce::Image&
    {
        static const juce::Image none;
        if (vjs.empty()) return none;
        auto& v = vjs[(size_t) (((i % (int) vjs.size()) + (int) vjs.size()) % (int) vjs.size())];
        if (v.fresh && v.rd->width() > 0 && ! v.buf.empty())
        {
            const int w = v.rd->width(), h = v.rd->height();
            if (! v.img.isValid() || v.img.getWidth() != w || v.img.getHeight() != h) v.img = juce::Image (juce::Image::ARGB, w, h, false, juce::SoftwareImageType());
            juce::Image::BitmapData bd (v.img, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < h; ++y)
            {
                auto* d = bd.getLinePointer (y);
                std::memcpy (d, v.buf.data() + (size_t) y * (size_t) w * 4, (size_t) w * 4);
                for (int x = 0; x < w; ++x) d[x * 4 + 3] = 255;
            }
            v.fresh = false;
        }
        return v.img;
    };
    // ---- the app, playing the song without a sound card, from `offset` in the film on
    deviceManager.removeAudioCallback (&diag);
    deviceManager.removeAudioCallback (&player);
    engine.stop();
    engine.prepareToPlay (512, sr);
    bool started = false;
    juce::int64 pumped = 0;
    juce::AudioBuffer<float> pb (2, 512);
    auto pumpTo = [&] (double t)
    {
        const double st = t - M.offset;
        if (st < 0.0) return;
        if (! started) { engine.play (0, 0); started = true; }
        const auto want = (juce::int64) (st * sr);
        while (pumped < want) { pb.clear(); juce::AudioSourceChannelInfo inf (&pb, 0, 512); engine.getNextAudioBlock (inf); pumped += 512; }
    };
    // a synth to show (not played by the song: only its screens move, with a held note)
    int pi = -1;
    { const juce::ScopedLock sl (song.lock); Instrument in = layerDefaultSound (1); in.type = Instrument::Synth; in.name = "Promo"; song.instruments.push_back (in); pi = (int) song.instruments.size() - 1; }
    const int previewTrack = 0;
    int heldNote = -1;
    auto hold = [&] (int note) { if (heldNote >= 0) engine.previewOff (previewTrack, heldNote); heldNote = note; if (note >= 0) engine.previewNote (previewTrack, pi, note, 0.8f); };
    auto setSound = [&] (const Instrument& s, const juce::String& name)
    {
        { const juce::ScopedLock sl (song.lock); auto& in = song.instruments[(size_t) pi]; in = s; in.type = Instrument::Synth; in.name = name; }
        sampleView.setInstrument (pi); sampleView.showAdvancedSynth(); sampleView.setStage (0);
    };
    auto shootSynth = [&] (int w, int h)
    {
        sampleView.setLookAndFeel (&laf);
        sampleView.setBounds (0, 0, w, h);
        sampleView.testWave().pollNow(); sampleView.testPollCards();
        sampleView.resized();
        juce::Image img (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
        { juce::Graphics g (img); g.fillAll (Config::get().theme().card); sampleView.paintEntireComponent (g, true); }
        sampleView.setLookAndFeel (nullptr);
        return img;
    };
    auto shootMain = [&] { resized(); return createComponentSnapshot (getLocalBounds(), true, 1.0f); };
    auto shootComp = [&] (juce::Component& c, int w, int h)
    {
        c.setLookAndFeel (&laf);
        c.setBounds (0, 0, w, h);
        juce::Image img (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
        { juce::Graphics g (img); g.fillAll (Config::get().theme().card); c.paintEntireComponent (g, true); }
        c.setLookAndFeel (nullptr);
        return img;
    };
    // a dial that turns while it is shown (per engine), so the screens move
    auto sweep = [&] (int eng, float x)   // x 0..1
    {
        const juce::ScopedLock sl (song.lock);
        auto& in = song.instruments[(size_t) pi];
        switch (eng)
        {
            case 0: case 4: in.filtType = Instrument::LowPass; in.cutoff = 250.0f * std::pow (32.0f, x); in.reso = 0.55f; break;
            case 1: in.wtPos = x; break;
            case 2: in.grPos = 0.05f + 0.9f * x; break;
            case 3: in.adBright = 0.1f + 0.9f * x; break;
            case 7: in.vwMorph = x; break;
            default: break;
        }
    };
    // the piano roll of a melodic track (made when the film gets there)
    int rollLead = -1;
    for (int t = 0; t < song.numTracks && rollLead < 0; ++t) if (song.tracks[t].name.containsIgnoreCase ("bell") || song.tracks[t].name.containsIgnoreCase ("keys")) rollLead = song.leaderOf (t);
    if (rollLead < 0) rollLead = song.leaderOf (juce::jmin (7, song.numTracks - 1));
    std::unique_ptr<PianoRoll> roll;
    // the automation part: a filter's cutoff (the first Filter of the song, else track 1's volume), its lane drawn while it plays
    int autoTrack = 0, autoParam = 0;
    { bool found = false;
      for (int t = 0; t < song.numTracks && ! found; ++t) for (int s = 0; s < kNumFxSlots && ! found; ++s) if (slotRef (song, t, s).type == 1) { autoTrack = t; autoParam = fxParamId (s, 1); found = true; } }
    // three effects with their pictures, the dials moving
    const int fxTypes[3] = { 1, 5, 9 };   // Filter, Distort, Phaser
    std::unique_ptr<FxPanel> fxp[3];
    float fxVal[3][kMaxFxParams] {};
    const juce::StringArray themes { "Aurora", "Eclipse", "Linen", "Bronze", "Glacier", "Blush", "Graphite", "Porcelain" };
    std::vector<std::pair<juce::Image, juce::Image>> themeShots;
    // ---- the spectrum along the bottom
    constexpr int fftN = 2048, bands = 56;
    std::vector<float> fre (fftN), fim (fftN), spec (bands, 0.0f);
    auto spectrum = [&] (double t)
    {
        const auto s0 = (juce::int64) (t * sr) - fftN / 2;
        for (int i = 0; i < fftN; ++i)
        {
            const auto s = s0 + i;
            const float w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) (fftN - 1));
            fre[(size_t) i] = s >= 0 && s < (juce::int64) M.l.size() ? 0.5f * (M.l[(size_t) s] + M.r[(size_t) s]) * w : 0.0f;
            fim[(size_t) i] = 0.0f;
        }
        fft (fre, fim);
        for (int b = 0; b < bands; ++b)
        {
            const double f0 = 35.0 * std::pow (16000.0 / 35.0, (double) b / bands), f1 = 35.0 * std::pow (16000.0 / 35.0, (double) (b + 1) / bands);
            const int k0 = juce::jmax (1, (int) (f0 * fftN / sr)), k1 = juce::jmax (k0 + 1, (int) (f1 * fftN / sr));
            float m = 0.0f;
            for (int k = k0; k < k1 && k < fftN / 2; ++k) m = juce::jmax (m, fre[(size_t) k] * fre[(size_t) k] + fim[(size_t) k] * fim[(size_t) k]);
            const float db = 10.0f * std::log10 (m + 1.0e-12f) - 20.0f * std::log10 ((float) fftN * 0.25f);
            const float v = juce::jlimit (0.0f, 1.0f, (db + 50.0f + 0.3f * (float) b) / 50.0f);
            spec[(size_t) b] = juce::jmax (v * v, spec[(size_t) b] * 0.8f);
        }
    };
    // ---- the encoder
    const auto outFile = dir.getChildFile ("M-Track3r-promo.mp4");
    outFile.deleteFile();
    VideoEncoder enc;
    VideoEncoder::Options o; o.width = W; o.height = H; o.fps = fps; o.videoKbps = 20000; o.audio = true; o.sampleRate = (int) sr;
    juce::String err;
    if (! enc.open (outFile, o, err)) { log ("encoder: " + err); return; }
    std::vector<float> L (M.l), R (M.r);
    const auto needed = (size_t) std::ceil ((double) frames * sr / fps) + 16;
    if (L.size() < needed) { L.resize (needed, 0.0f); R.resize (needed, 0.0f); }
    juce::Image frame (juce::Image::ARGB, W, H, true, juce::SoftwareImageType());
    std::vector<juce::uint8> bgra ((size_t) W * H * 4);
    const auto th0 = Config::get().theme();
    const auto accent = th0.accent, accent2 = th0.accent2;
    const juce::Rectangle<float> full (0.0f, 0.0f, (float) W, (float) H);
    const juce::Rectangle<float> below (0.0f, 226.0f, (float) W, 800.0f);
    const juce::Point<float> capAt ((float) W * 0.5f, 122.0f);
    int lastPart = -1, lastShot = -1, cutShown = -1, cutEng = 1, lastClip = -1;
    bool voiceTab = false;
    juce::Image cardImg, prevCard;
    juce::Rectangle<float> prevRect;
    float prevZoom = 1.0f, curZoom = 1.0f; juce::Point<float> prevFocus { 0.5f, 0.5f }, curFocus { 0.5f, 0.5f };
    double shotStart = 0.0, glitchAt = -9.0;
    float lastKick = 0.0f;
    const double cutAt[8] = { 0.0, 1.0, 2.0, 2.5, 3.0, 3.25, 3.5, 3.75 };
    const int cutEngine[8] = { 0, 1, 2, 3, 4, 7, 1, 2 };
    const char* cutName[8] = { "CLASSIC", "WAVETABLE", "GRANULAR", "ADDITIVE", "VA SYNTH", "VOWEL", "WAVETABLE", "GRANULAR" };
    std::vector<int> stillsAt;
    for (auto& p : parts) for (double fr : { 0.06, 0.3, 0.75 }) if (p.kind != kTitle || fr > 0.5) stillsAt.push_back ((int) ((p.a + (p.b - p.a) * fr) * fps));
    for (int f = 0; f < frames; ++f)
    {
        const double t = (double) f / fps;
        pumpTo (t);
        vjAdvance (t - M.offset);
        spectrum (t);
        const float kick = M.kickAt (t);
        const double inBeat = std::fmod (t - M.anchor + 100.0 * bar, beat);
        const float beatPulse = (float) std::exp (-inBeat / 0.09);
        const int pIdx = partAt (t);
        const auto& P = parts[(size_t) pIdx];
        const int kind = P.kind;
        const int shot = kind == kEngines || kind == kVisual || kind == kThemes || kind == kTitle || kind == kEnd ? 0 : (int) ((t - P.a) / P.unit);   // a hard cut in the middle of a part
        const bool newPart = pIdx != lastPart, newShot = newPart || shot != lastShot;
        if (newShot)
        {
            if (cardImg.isValid() && lastPart >= 0) { prevCard = cardImg; prevRect = cardRect (cardImg, below, 0.97f); prevZoom = curZoom; prevFocus = curFocus; }
            shotStart = t;
        }
        if (newPart)
        {
            lastPart = pIdx;
            switch (kind)
            {
                case kPattern: showView (View::Pattern); break;
                case kRoll:
                    showView (View::Pattern);
                    roll = std::make_unique<PianoRoll> (song, engine, grid, rollLead);
                    break;
                case kLanes: roll.reset(); showView (View::Lanes); laneView.refresh(); break;
                case kSession: showView (View::Session); sessionView.refresh(); break;
                case kAuto: showView (View::Auto); autoView.refresh(); autoView.showParam (autoTrack, autoParam, 0.5f); break;
                case kMixer: showView (View::Mixer); mixer.refresh(); break;
                case kVowel: { Instrument v = layerDefaultSound (7); v.vwMotion = 0; v.vwMorph = 0.0f; setSound (v, "Vowel"); sampleView.setStageTab (0); hold (52); break; }
                case kFx:
                    for (int i = 0; i < 3; ++i)
                    {
                        const auto& def = effectDef (fxTypes[i]);
                        for (int k = 0; k < def.numParams; ++k) fxVal[i][k] = def.params[k].def;
                        fxp[i] = std::make_unique<FxPanel> (fxTypes[i]);
                        fxp[i]->get = [&fxVal, i] (int k) { return fxVal[i][juce::jlimit (0, kMaxFxParams - 1, k)]; };
                        fxp[i]->set = [&fxVal, i] (int k, float v) { fxVal[i][juce::jlimit (0, kMaxFxParams - 1, k)] = v; };
                        fxp[i]->bpm = [this] { return (float) song.bpm; };
                        fxp[i]->refresh();
                    }
                    break;
                case kLayers:
                {
                    for (auto& p : fxp) p.reset();
                    Instrument st = layerDefaultSound (1);
                    st.type = Instrument::Synth;
                    layers::add (st, layerDefaultSound (2));
                    layers::add (st, layerDefaultSound (7));
                    setSound (st, "Glass Choir"); hold (55);
                    break;
                }
                case kLayerAuto: sampleView.testRack().testClick (LayerRack::Card, 2); sampleView.setStageTab (0); break;
                case kThemes:
                    if (themeShots.empty())
                    {
                        hold (-1);
                        Instrument v = layerDefaultSound (7); v.vwMorph = 0.4f;
                        setSound (v, "Vowel"); sampleView.setStageTab (0); hold (52);
                        const auto keep = Config::get().scheme;
                        showView (View::Pattern);
                        for (const auto& th : themes)
                        {
                            Config::get().scheme = th; applyConfig(); synfx::refreshSkin(); sampleView.refresh();
                            themeShots.push_back ({ shootMain(), shootSynth (1500, 900) });
                        }
                        Config::get().scheme = keep; applyConfig(); synfx::refreshSkin(); sampleView.refresh();
                    }
                    break;
                default: break;
            }
        }
        lastShot = shot;
        const float u = (float) (t - shotStart), up = (float) (t - P.a);
        const float prog = (float) juce::jlimit (0.0, 1.0, (t - P.a) / juce::jmax (0.1, P.b - P.a));
        const float sprog = (float) juce::jlimit (0.0, 1.0, (t - shotStart) / juce::jmax (0.1, P.unit));
        const float out = 1.0f - ease ((float) (t - (P.b - 0.12)) / 0.12f);
        // the hits: a flash on every cut, a big one (with shake and glitch) on the drops; in the drops the kicks shake and tear the picture too
        const bool dropZone = (t >= d1 && t < d1 + 4.0 * b2) || (t >= d2 && t < tThemes);
        const double sinceDrop = t >= d2 ? t - d2 : t >= d1 ? t - d1 : 99.0;
        const bool bigHit = sinceDrop < 0.45;
        if (dropZone && kick > 0.85f && lastKick <= 0.85f) glitchAt = t;
        lastKick = kick;
        juce::Random rnd ((juce::int64) f * 7919 + 13);
        const float shake = bigHit ? (float) std::exp (-sinceDrop / 0.18) * 16.0f : dropZone ? 6.0f * kick : 0.0f;
        // which clip of visuals: one per part before the visuals' part, one per bar in it (one per beat in its last two bars)
        int clip = kind == kTitle ? 0 : pIdx;
        if (kind == kVisual)
        {
            const int barNo = (int) ((t - P.a) / bar), barsIn = (int) std::round ((P.b - P.a) / bar);
            clip = barNo < barsIn - 2 ? 1 + barNo : 1 + barNo + (int) (std::fmod (t - P.a, bar) / beat) * 3;
        }
        if (kind == kThemes || kind == kEnd) clip = 0;
        const bool clipCut = kind == kVisual && clip != lastClip && lastClip >= 0;
        lastClip = clip;
        juce::Graphics g (frame);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.fillAll (juce::Colour (0xff07080d));
        const bool visualPart = kind == kVisual;
        if (const auto& vjImg = vjImage (clip); vjImg.isValid())
        {
            const float va = visualPart ? 1.0f : kind == kTitle || kind == kEnd ? 0.5f : kind == kLayerAuto ? 0.45f : 0.3f;
            g.setOpacity (juce::jlimit (0.0f, 1.0f, va + (visualPart ? 0.0f : 0.25f * kick)));
            const float bz = 1.0f + (visualPart ? 0.07f : 0.035f) * kick;
            g.drawImage (vjImg, full.withSizeKeepingCentre ((float) W * bz, (float) H * bz), juce::RectanglePlacement::fillDestination);
            g.setOpacity (1.0f);
        }
        {   // a vignette and a darker top and bottom for the captions
            juce::ColourGradient vg (juce::Colours::transparentBlack, (float) W * 0.5f, (float) H * 0.52f, juce::Colours::black.withAlpha (0.7f), 0.0f, 0.0f, true);
            g.setGradientFill (vg); g.fillRect (full);
            juce::ColourGradient tb (juce::Colours::black.withAlpha (visualPart ? 0.0f : 0.45f), 0.0f, 0.0f, juce::Colours::transparentBlack, 0.0f, 300.0f, false);
            g.setGradientFill (tb); g.fillRect (full.withHeight (300.0f));
            juce::ColourGradient bb (juce::Colours::transparentBlack, 0.0f, (float) H - 340.0f, juce::Colours::black.withAlpha (visualPart ? 0.5f : 0.35f), 0.0f, (float) H, false);
            g.setGradientFill (bb); g.fillRect (full.withTop ((float) H - 340.0f));
        }
        {   // the spectrum along the bottom edge (behind the cards; not on the title)
            const float sa = kind == kTitle ? 0.0f : kind == kEnd ? 0.5f * (1.0f - ease ((float) (t - (length - 1.2)) / 1.2f)) : visualPart ? 0.8f : 0.55f;
            if (sa > 0.01f)
            {
                const float bw = (float) W / (float) bands;
                for (int b = 0; b < bands; ++b)
                {
                    const float h = 6.0f + spec[(size_t) b] * 170.0f;
                    const auto c = accent.interpolatedWith (accent2, (float) b / (float) (bands - 1));
                    juce::Rectangle<float> r ((float) b * bw + 3.0f, (float) H - h - 8.0f, bw - 6.0f, h);
                    g.setGradientFill (juce::ColourGradient (c.withAlpha (sa), r.getX(), r.getY(), c.withAlpha (sa * 0.15f), r.getX(), r.getBottom(), false));
                    g.fillRoundedRectangle (r, 3.0f);
                }
            }
        }
        g.saveState();
        if (shake > 0.1f) g.addTransform (juce::AffineTransform::translation ((rnd.nextFloat() - 0.5f) * 2.0f * shake, (rnd.nextFloat() - 0.5f) * 2.0f * shake));
        const float pulse = 1.0f + 0.03f * kick;
        // a card slammed in (from a bit bigger, in 0.16 s) over the one before (which blows up and fades in 0.12 s); the camera punches in on the beat
        auto showCard = [&] (const juce::Image& img, float zoom, juce::Point<float> focus, float scale = 0.97f)
        {
            cardImg = img; curZoom = zoom; curFocus = focus;
            const float e = easeOut (u / 0.16f);
            if (prevCard.isValid() && u < 0.12f)
            {
                const float k = u / 0.12f;
                card (g, prevCard, prevRect.withSizeKeepingCentre (prevRect.getWidth() * (1.0f + 0.15f * k), prevRect.getHeight() * (1.0f + 0.15f * k)), 1.0f - k, prevZoom, prevFocus);
            }
            card (g, img, cardRect (img, below, scale * pulse * (1.0f + 0.1f * (1.0f - e))), juce::jlimit (0.0f, 1.0f, 0.3f + e), zoom * (1.0f + 0.025f * beatPulse), focus);
        };
        const juce::String capWords[] = { "", "WRITE.", "DRAW.", "ARRANGE.", "LAUNCH.", "AUTOMATE.", "MIX.", "SIX ENGINES.", "MAKE IT SING.", "SHAPE IT.", "STACK IT.", "MOVE EVERY LAYER.", "", "YOUR COLOURS.", "" };
        switch (kind)
        {
            case kTitle:
            {
                const float a = 1.0f - ease ((float) (t - (P.b - 0.25)) / 0.25f);
                wordmark (g, { (float) W * 0.5f, (float) H * 0.5f - 60.0f }, 168.0f, accent, (float) t - 0.3f, a, 1.0f + 0.03f * kick);
                g.setFont (font (34.0f, false).withExtraKerningFactor (0.3f));
                g.setColour (juce::Colours::white.withAlpha (0.8f * a * ease ((float) (t - 1.4) / 0.6f)));
                g.drawText ("TRACKER  " + dot() + "  SYNTHS  " + dot() + "  VISUALS", full.withSizeKeepingCentre ((float) W, 60.0f).translated (0.0f, 70.0f), juce::Justification::centred, false);
                steps (g, { (float) W * 0.5f, (float) H * 0.5f + 160.0f }, ((M.beatIndex (t) % 16) + 16) % 16, accent, a * ease ((float) (t - 1.8) / 0.6f));
                break;
            }
            case kPattern:   // close on the notes, pulling back; then the whole view
                if (shot == 0) showCard (shootMain(), 2.2f - 0.7f * easeOut (sprog), { 0.64f, 0.64f });
                else showCard (shootMain(), 1.0f, { 0.5f, 0.5f });
                break;
            case kRoll:
            {
                const auto img = shootComp (*roll, 1600, 900);
                if (shot == 0) showCard (img, 1.7f - 0.3f * sprog, { 0.3f + 0.3f * sprog, 0.5f });
                else showCard (img, 1.0f, { 0.5f, 0.5f });
                break;
            }
            case kLanes:
                if (shot == 0) showCard (shootMain(), 1.8f, { 0.2f + 0.5f * sprog, 0.55f });
                else showCard (shootMain(), 1.0f, { 0.5f, 0.5f });
                break;
            case kSession:
                if (shot == 0) showCard (shootMain(), 1.0f, { 0.5f, 0.5f });
                else showCard (shootMain(), 1.7f, { 0.3f + 0.25f * sprog, 0.45f });
                break;
            case kAuto:
            {
                if (auto* pat = grid.pat())   // the lane is drawn as the part goes on: a wave of the cutoff, point by point
                {
                    const juce::ScopedLock sl (song.lock);
                    for (auto& l : pat->lanes)
                        if (l.track == autoTrack && l.param == autoParam)
                        {
                            const int rows = juce::jmax (1, pat->numRows);
                            const float upto = (float) rows * juce::jmin (1.0f, prog * 1.25f);
                            l.points.clear();
                            for (int r = 0; r <= rows && (float) r <= upto; r += 2)
                                l.points.push_back ({ (float) r, 0.5f + 0.4f * std::sin ((float) r * 0.19f) * (0.6f + 0.4f * std::cos ((float) r * 0.043f)), 0.0f });
                        }
                }
                autoView.patternChanged();
                if (shot == 0) showCard (shootMain(), 1.6f, { 0.62f, 0.58f });
                else showCard (shootMain(), 1.0f, { 0.5f, 0.5f });
                break;
            }
            case kMixer:
                if (shot == 0) showCard (shootMain(), 1.75f, { 0.8f - 0.45f * sprog, 0.6f });
                else showCard (shootMain(), 1.0f, { 0.5f, 0.5f });
                break;
            case kEngines:   // the engines, cut quicker and quicker towards the drop
            {
                const double inBars = (t - P.a) / P.unit;
                int k = 0;
                for (int i = 0; i < 8; ++i) if (inBars >= cutAt[i] - 1.0e-6) k = i;
                if (k != cutShown)
                {
                    cutShown = k; cutEng = cutEngine[k];
                    Instrument s = layerDefaultSound (cutEng);
                    if (cutEng == 4) vaApplyPreset (s, vaFindPreset ("Sync Bass"));
                    setSound (s, juce::String (cutName[k]).toLowerCase());
                    hold (k % 2 == 0 ? 48 : 55);
                    if (k > 0) { prevCard = cardImg; prevRect = cardRect (cardImg, below, 0.97f); prevZoom = 1.0f; prevFocus = { 0.5f, 0.5f }; shotStart = t; }
                }
                sweep (cutEng, 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) ((t - P.a) / (2.0 * bar))));
                sampleView.refresh();
                const float uc = (float) (t - shotStart);
                const auto img = shootSynth (1500, 900);
                cardImg = img; curZoom = 1.0f; curFocus = { 0.5f, 0.5f };
                const float e = easeOut (uc / 0.14f);
                if (prevCard.isValid() && uc < 0.1f) card (g, prevCard, prevRect, 1.0f - uc / 0.1f, prevZoom, prevFocus);
                card (g, img, cardRect (img, below, 0.97f * pulse * (1.0f + 0.12f * (1.0f - e))), juce::jlimit (0.0f, 1.0f, 0.3f + e), 1.0f + 0.03f * beatPulse);
                chip (g, cutName[k], cardRect (img, below, 0.97f).getTopRight() + juce::Point<float> (-24.0f, -22.0f), 1.0f, accent);
                if (k > 0 && uc < 0.1f) { g.setColour (juce::Colours::white.withAlpha (0.3f * (1.0f - uc / 0.1f))); g.fillRect (full); }
                break;
            }
            case kVowel:   // the vowel swings with the beat, the camera pushes in on the chart; then the VOICE tab
                sweep (7, 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) ((t - P.a) / (2.0 * beat))));
                if (shot == 1 && ! voiceTab) { voiceTab = true; sampleView.setStageTab (1); }
                sampleView.refresh();
                if (shot == 0) showCard (shootSynth (1500, 900), 1.1f + 0.35f * ease (sprog), { 0.52f, 0.47f });
                else showCard (shootSynth (1500, 900), 1.0f, { 0.5f, 0.5f });
                chip (g, "NEW", cardRect (cardImg, below, 0.97f).getTopRight() + juce::Point<float> (-24.0f, -22.0f), 1.0f, accent);
                break;
            case kFx:   // three effects side by side, their dials moving; the one of the beat punches
            {
                const float x = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) ((t - P.a) / (2.0 * beat)));
                fxVal[0][1] = 150.0f * std::pow (80.0f, x); fxVal[0][2] = 4.0f;               // Filter: cutoff sweeps, resonance up
                fxVal[1][0] = 0.15f + 0.8f * x; fxVal[1][1] = 1500.0f + 9000.0f * (1.0f - x); // Distort: drive, tone
                fxVal[2][2] = 200.0f + 3000.0f * x; fxVal[2][1] = 0.9f;                        // Phaser: centre, depth
                if (f % 3 == 0) for (auto& p : fxp) if (p != nullptr) p->refresh();
                const int beatNo = M.beatIndex (t);
                const float total = 3.0f * (float) FxPanel::kW + 2.0f * 40.0f;
                const float sc = juce::jmin (((float) W - 120.0f) / total, below.getHeight() / (float) juce::jmax (1, fxp[0] != nullptr ? fxp[0]->getHeight() : 400));
                float xx = (float) W * 0.5f - total * sc * 0.5f;
                for (int i = 0; i < 3; ++i)
                {
                    if (fxp[i] == nullptr) continue;
                    const auto img = shootComp (*fxp[i], fxp[i]->getWidth(), fxp[i]->getHeight());
                    if (i == 0) cardImg = img;
                    const float d = up - (float) i * 0.08f;
                    const float e = easeOut (d / 0.16f);
                    const float punch = ((beatNo % 3) + 3) % 3 == i ? 1.0f + 0.05f * beatPulse : 1.0f;
                    juce::Rectangle<float> r (xx, below.getCentreY() - (float) img.getHeight() * sc * 0.5f, (float) img.getWidth() * sc, (float) img.getHeight() * sc);
                    if (d > 0.0f) card (g, img, r.withSizeKeepingCentre (r.getWidth() * punch * (1.0f + 0.12f * (1.0f - e)), r.getHeight() * punch * (1.0f + 0.12f * (1.0f - e))), juce::jlimit (0.0f, 1.0f, 0.3f + e));
                    xx += ((float) FxPanel::kW + 40.0f) * sc;
                }
                curZoom = 1.0f; curFocus = { 0.5f, 0.5f };
                break;
            }
            case kLayers:
                sampleView.refresh();
                if (shot == 0) showCard (shootSynth (1500, 900), 1.75f - 0.3f * sprog, { 0.12f, 0.35f + 0.1f * sprog });
                else showCard (shootSynth (1500, 900), 1.0f, { 0.5f, 0.5f });
                break;
            case kLayerAuto:   // the vowel layer's morph moves as a lane would move it
            {
                {
                    const juce::ScopedLock sl (song.lock);
                    auto& in = song.instruments[(size_t) pi];
                    const float x = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) ((t - P.a) / (2.0 * beat)));
                    layers::edit (in, 2, [x] (Instrument& s) { s.vwMorph = x; });
                }
                sampleView.refresh();
                if (shot == 0) showCard (shootSynth (1500, 900), 1.0f, { 0.5f, 0.5f });
                else showCard (shootSynth (1500, 900), 1.5f, { 0.42f, 0.5f });
                break;
            }
            case kVisual:   // the Visual synth, full screen, a new look every bar (every beat at the end)
            {
                if (up < 0.4f && prevCard.isValid())
                    card (g, prevCard, prevRect.withSizeKeepingCentre (prevRect.getWidth() * (1.0f + 1.5f * up), prevRect.getHeight() * (1.0f + 1.5f * up)), 1.0f - ease (up / 0.4f), prevZoom, prevFocus);
                const double half = P.a + (P.b - P.a) * 0.5;
                const juce::Point<float> c ((float) W * 0.5f, (float) H * 0.5f);
                if (t < half) slam (g, "SEE IT.", c, 150.0f, accent, up - 0.3f, 1.0f - ease ((float) (t - (half - 0.12)) / 0.12f), beatPulse);
                else slam (g, "EXPORT IT.", c, 150.0f, accent, (float) (t - half), out, beatPulse);
                break;
            }
            case kThemes:   // a new theme every half bar, slammed in
            {
                const double per = (P.b - P.a) / (double) themes.size();
                const int k = juce::jlimit (0, themes.size() - 1, (int) (up / per));
                const float into = (float) (up - k * per);
                if (k < (int) themeShots.size())
                {
                    const float e = easeOut (into / 0.14f);
                    const auto r = cardRect (themeShots[(size_t) k].first, below, 0.94f * pulse * (1.0f + 0.1f * (1.0f - e)));
                    card (g, themeShots[(size_t) k].first, r, juce::jlimit (0.0f, 1.0f, 0.3f + e));
                    const auto& syn = themeShots[(size_t) k].second;
                    const float sw = r.getWidth() * 0.42f, shh = sw * (float) syn.getHeight() / (float) syn.getWidth();
                    card (g, syn, { r.getRight() - sw + 40.0f, r.getBottom() - shh + 40.0f + (1.0f - e) * 50.0f, sw, shh }, juce::jlimit (0.0f, 1.0f, 0.3f + e));
                    chip (g, themes[k].toUpperCase(), r.getTopRight() + juce::Point<float> (-24.0f, -22.0f), 1.0f, accent);
                    if (into < 0.08f && k > 0) { g.setColour (juce::Colours::white.withAlpha (0.22f * (1.0f - into / 0.08f))); g.fillRect (full); }
                }
                break;
            }
            default:   // the end card: three lines, one per beat
            {
                const float a = 1.0f - ease ((float) (t - (length - 1.2)) / 1.2f);
                wordmark (g, { (float) W * 0.5f, (float) H * 0.5f - 90.0f }, 150.0f, accent, up * 1.6f, a, 1.0f + 0.04f * kick);
                const char* lines[] = { "WRITE IT.", "SOUND IT.", "SEE IT." };
                for (int i = 0; i < 3; ++i)
                    slam (g, lines[i], { (float) W * 0.5f + ((float) i - 1.0f) * 330.0f, (float) H * 0.5f + 60.0f }, 54.0f, accent, up - 0.4f - (float) i * (float) beat, a, beatPulse);
                g.setFont (font (26.0f, false).withExtraKerningFactor (0.08f));
                g.setColour (juce::Colours::white.withAlpha (0.6f * a * ease ((up - 1.6f) / 0.5f)));
                g.drawText ("M-Track3r " + juce::String (JUCE_APPLICATION_VERSION_STRING) + "  " + dot() + "  for Windows", full.withSizeKeepingCentre ((float) W, 50.0f).translated (0.0f, 150.0f), juce::Justification::centred, false);
                steps (g, { (float) W * 0.5f, (float) H * 0.5f + 240.0f }, ((M.beatIndex (t) % 16) + 16) % 16, accent, a);
                break;
            }
        }
        if (capWords[kind].isNotEmpty()) slam (g, capWords[kind], capAt, 92.0f, accent, up, out, beatPulse);
        g.restoreState();
        // the flash of a cut, a hit or a new look; on the drops (and on the kicks in them) a glitch: strips of the picture pushed sideways
        {
            float fl = 0.0f;
            if (newShot && kind != kTitle) fl = 0.3f;
            const float sinceShot = (float) (t - shotStart);
            if (kind != kTitle && kind != kEngines && sinceShot < 0.2f) fl = juce::jmax (fl, 0.3f * (float) std::exp (-sinceShot / 0.06f));
            if (bigHit) fl = juce::jmax (fl, 0.65f * (float) std::exp (-sinceDrop / 0.12));
            if (clipCut) fl = juce::jmax (fl, 0.35f);
            if (visualPart) fl = juce::jmax (fl, 0.12f * kick);
            if (fl > 0.01f) { g.setColour (juce::Colours::white.withAlpha (juce::jmin (0.8f, fl))); g.fillRect (full); }
        }
        const double sinceGlitch = juce::jmin (bigHit ? sinceDrop : 99.0, t - glitchAt);
        const double glitchLen = bigHit ? 0.35 : 0.12;
        if (sinceGlitch < glitchLen)
        {
            const auto copy = frame.createCopy();
            const float amt = (1.0f - (float) (sinceGlitch / glitchLen)) * (bigHit ? 1.0f : 0.5f);
            for (int s = 0; s < (bigHit ? 10 : 5); ++s)
            {
                const int y = rnd.nextInt (H - 60), hh = 8 + rnd.nextInt (60);
                const int dx = (int) ((rnd.nextFloat() - 0.5f) * 180.0f * amt);
                g.drawImage (copy, dx, y, W, hh, 0, y, W, hh);
                g.setColour ((s % 2 == 0 ? accent : accent2).withAlpha (0.2f * amt));
                g.fillRect (0, y, W, hh);
            }
        }
        if (t < 0.35) { g.setColour (juce::Colours::black.withAlpha (1.0f - ease ((float) t / 0.35f))); g.fillRect (full); }
        // ---- into the file: the picture (bottom row first) and its share of the sound
        {
            juce::Image::BitmapData bd (frame, juce::Image::BitmapData::readOnly);
            for (int y = 0; y < H; ++y)
            {
                auto* dst = bgra.data() + (size_t) (H - 1 - y) * W * 4;
                std::memcpy (dst, bd.getLinePointer (y), (size_t) W * 4);
                for (int x = 0; x < W; ++x) dst[x * 4 + 3] = 255;
            }
        }
        if (! enc.writeFrame (bgra.data(), f)) { log ("frame " + juce::String (f) + " could not be written"); break; }
        const auto a0 = (juce::int64) ((double) f * sr / fps), a1 = (juce::int64) ((double) (f + 1) * sr / fps);
        enc.writeAudio (L.data() + a0, R.data() + a0, (int) (a1 - a0), a0);
        if (f % 150 == 0) log ("frame " + juce::String (f) + " of " + juce::String (frames) + " (" + juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, 1) + " s)");
        if (std::find (stillsAt.begin(), stillsAt.end(), f) != stillsAt.end())
        {
            juce::PNGImageFormat png;
            const auto pf = dir.getChildFile ("still_" + juce::String (f).paddedLeft ('0', 4) + ".png");
            pf.deleteFile();
            if (auto os = pf.createOutputStream()) png.writeImageToStream (frame.rescaled (960, 540, juce::Graphics::highResamplingQuality), *os);
        }
    }
    roll.reset();
    for (auto& p : fxp) p.reset();
    hold (-1);
    engine.stop();
    if (! enc.close (err)) log ("close: " + err);
    for (auto& v : vjs) v.rd.reset();
    for (int i = 0; i < 16; ++i) dir.getChildFile ("vj" + juce::String (i) + ".mp4").deleteFile();   // (only the film stays)
    int rw = 0, rh = 0; std::vector<juce::uint8> first; double secs = 0.0; bool snd = false;
    const bool back = VideoEncoder::readBack (outFile, rw, rh, first, secs, snd, err);
    log ("film: " + outFile.getFullPathName() + ", read back " + (back ? "yes" : "no " + err) + ", " + juce::String (rw) + " x " + juce::String (rh) + ", " + juce::String (secs, 2) + " s, sound "
         + (snd ? "yes" : "no") + ", " + juce::String (outFile.getSize() / 1024) + " KB, made in " + juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, 1) + " s");
}
