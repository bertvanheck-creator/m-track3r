    // Part of LaneView (0.3.264): audio clips.
    //
    // A sound on a track. It belongs to the pattern of its slot, starts on a row and runs on at its own speed, also into the next slots; the next clip of the
    // track ends it.
    //  - drag: another place (whole beats; Alt: rows; Ctrl: a copy)     - the ends: shorter or longer     - the handles in the top corners: fades     - right-click: the rest
    struct AudioHit { int slot = -1, idx = -1, zone = 0; };   // zone: 0 the clip, 1 its start, 2 its end, 3 fade in, 4 fade out
    float absX (double atRow) const { return (float) headW + (float) (atRow * pxPerRow) - (float) scrollX; }
    static double heard (const AudioClip& k) { return k.src == nullptr ? 0.0 : juce::jmax (0.0, juce::jmin (k.length, k.src->seconds() - k.from)); }
    bool audHeld() const { return audPat >= 0 && audPat < (int) song.patterns.size() && audIdx >= 0 && audIdx < (int) song.patterns[(size_t) audPat].clips.size(); }
    const AudioClip& heldClip() const { return song.patterns[(size_t) audPat].clips[(size_t) audIdx]; }

    // where a clip is on the screen; it ends where the next clip of the track begins
    juce::Rectangle<float> audioRect (int slot, int li, const AudioClip& k) const
    {
        const double start = (double) slotX[(size_t) slot] + k.row;
        double end = start + heard (k) / song.secondsPerRow (k);
        for (size_t s = (size_t) slot; s < slotX.size() && (double) slotX[s] < end; ++s)
            for (const auto& o : song.patterns[(size_t) juce::jlimit (0, (int) song.patterns.size() - 1, song.order[s])].clips)
                if (o.row < slotRows[s] && song.leaderOf (o.track) == leaders[(size_t) li] && (double) slotX[s] + o.row > start) end = juce::jmin (end, (double) slotX[s] + o.row);
        const float y = (float) (rulerH + li * laneH - scrollY);
        return { absX (start), y + 2.0f, juce::jmax (3.0f, (float) ((end - start) * pxPerRow)), (float) laneH - 4.0f };
    }

    AudioHit audioAt (juce::Point<int> p) const
    {
        const int li = (p.y - rulerH + scrollY) / juce::jmax (1, laneH);
        if (p.x < headW || p.y < rulerH || li < 0 || li >= (int) leaders.size()) return {};
        for (int s = juce::jmin ((int) slotX.size(), (int) song.order.size()) - 1; s >= 0; --s)
        {
            const int pi = song.order[(size_t) s];
            if (pi < 0 || pi >= (int) song.patterns.size()) continue;
            const auto& cl = song.patterns[(size_t) pi].clips;
            for (int i = (int) cl.size() - 1; i >= 0; --i)
            {
                const auto& k = cl[(size_t) i];
                if (k.row >= slotRows[(size_t) s] || song.leaderOf (k.track) != leaders[(size_t) li]) continue;
                const auto r = audioRect (s, li, k);
                if (! r.contains (p.toFloat())) continue;
                const float px = (float) p.x, edge = juce::jmin (7.0f, r.getWidth() * 0.25f), secPx = (float) (pxPerRow / song.secondsPerRow (k));
                if (r.getWidth() > 36.0f && (float) p.y < r.getY() + 10.0f)
                {
                    if (std::abs (px - juce::jmax (r.getX() + k.fadeIn * secPx, r.getX() + 4.0f)) < 7.0f) return { s, i, 3 };
                    if (std::abs (px - juce::jmin (r.getRight() - k.fadeOut * secPx, r.getRight() - 4.0f)) < 7.0f) return { s, i, 4 };
                }
                return { s, i, px < r.getX() + edge ? 1 : px > r.getRight() - edge ? 2 : 0 };
            }
        }
        return {};
    }

    void drawAudio (juce::Graphics& g, const Theme& th, int li, const juce::Rectangle<int>& area)
    {
        const int lead = leaders[(size_t) li];
        const auto col = th.accent2;
        const auto tagFont = uiFont (11.0f, true);
        for (size_t s = 0; s < slotX.size() && s < song.order.size(); ++s)
        {
            const int pi = song.order[s];
            if (pi < 0 || pi >= (int) song.patterns.size()) continue;
            const auto& p = song.patterns[(size_t) pi];
            for (size_t i = 0; i < p.clips.size(); ++i)
            {
                const auto& k = p.clips[i];
                if (k.src == nullptr || k.row >= slotRows[s] || song.leaderOf (k.track) != lead) continue;
                const auto r = audioRect ((int) s, li, k);
                if (r.getRight() < (float) area.getX() || r.getX() > (float) area.getRight()) continue;
                const bool dim = k.mute || p.off[(size_t) lead] || song.tracks[lead].mute, sel = pi == audPat && (int) i == audIdx;
                g.setColour (th.patBg); g.fillRoundedRectangle (r, 3.0f);
                g.setColour (col.withAlpha (dim ? 0.10f : 0.24f)); g.fillRoundedRectangle (r, 3.0f);
                const float half = r.getHeight() * 0.5f - 2.0f, mid = r.getCentreY();
                const double len = heard (k), secPx = song.secondsPerRow (k) / pxPerRow;
                g.setColour (col.withAlpha (dim ? 0.30f : 0.95f));
                for (float x = juce::jmax (r.getX(), (float) area.getX()); x < juce::jmin (r.getRight(), (float) area.getRight()); x += 1.0f)
                {
                    const double t0 = (double) (x - r.getX()) * secPx, left = juce::jmax (0.0, len - t0);
                    const auto b0 = (size_t) ((k.from + t0) * k.src->rate / 256.0), b1 = juce::jmax (b0 + 1, (size_t) ((k.from + t0 + secPx) * k.src->rate / 256.0));
                    float pk = 0.0f;
                    for (size_t b = b0; b < b1 && b < k.src->peaks.size(); ++b) pk = juce::jmax (pk, k.src->peaks[b]);
                    double gn = k.gain;
                    if (t0 < k.fadeIn) gn *= std::sin (t0 / k.fadeIn * 1.5707963);
                    if (left < k.fadeOut) gn *= std::sin (left / k.fadeOut * 1.5707963);
                    const float h = juce::jmax (0.5f, juce::jmin (1.0f, pk * (float) gn) * half);
                    g.fillRect (x, mid - h, 1.0f, 2.0f * h);
                }
                g.setColour (sel ? th.text : col.withAlpha (dim ? 0.4f : 0.9f)); g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, sel ? 2.0f : 1.0f);
                if (r.getWidth() <= 36.0f) continue;
                g.setColour (th.text);   // the fade handles
                for (float hx : { juce::jmax (r.getX() + 4.0f, r.getX() + (float) (k.fadeIn / secPx)), juce::jmin (r.getRight() - 4.0f, r.getRight() - (float) (k.fadeOut / secPx)) })
                    g.fillRect (hx - 2.5f, r.getY() + 2.0f, 5.0f, 5.0f);
                if (k.cross && k.fadeIn > 0.0f)   // a crossfade: the clip before it goes down while this one comes up
                {
                    const float w = juce::jmin (r.getWidth(), (float) (k.fadeIn / secPx)), top = r.getY() + 1.0f, high = r.getHeight() - 2.0f;
                    juce::Path up, down; up.startNewSubPath (r.getX(), top + high); down.startNewSubPath (r.getX(), top);
                    for (int q = 1; q <= 12; ++q) { const float x = (float) q / 12.0f, a = std::sin (x * 1.5707963f); up.lineTo (r.getX() + w * x, top + high * (1.0f - a)); down.lineTo (r.getX() + w * x, top + high * (1.0f - std::cos (x * 1.5707963f))); }
                    g.setColour (th.text.withAlpha (0.12f)); g.fillRect (r.getX(), top, w, high);
                    g.setColour (th.text.withAlpha (0.8f)); g.strokePath (up, juce::PathStrokeType (1.4f)); g.strokePath (down, juce::PathStrokeType (1.4f));
                }
                const auto nm = (k.mute ? "(muted) " : "") + k.src->name + (k.numTakes() > 1 ? "  (" + juce::String (k.take + 1) + " of " + juce::String (k.numTakes()) + ")" : juce::String()) + (k.bpm > 0.0f ? "   " + tempoText (k.bpm) + " BPM" : juce::String());
                const float x0 = juce::jmax (r.getX(), (float) area.getX()) + 12.0f, room = r.getRight() - 12.0f - x0;
                if (room < 20.0f) continue;
                const juce::Rectangle<float> tag (x0, r.getBottom() - 17.0f, juce::jmin (room, juce::GlyphArrangement::getStringWidth (tagFont, nm) + 9.0f), 15.0f);
                g.setColour (th.patBg.withAlpha (0.78f)); g.fillRoundedRectangle (tag, 3.0f);
                g.setColour (th.text); g.setFont (tagFont); g.drawText (nm, tag.reduced (4.0f, 0.0f), juce::Justification::centredLeft, true);
            }
        }
    }

    void drawAudioDrag (juce::Graphics& g, const Theme& th)   // a clip on its way: where it will land
    {
        if (! dragging || dragKind < 5 || dragKind > 7 || ! audHeld()) return;
        const float x0 = absX (audStart), x1 = absX (audStart + audLen / song.secondsPerRow (heldClip()));
        const juce::Rectangle<float> r (x0, (float) (rulerH + dropLane * laneH - scrollY) + 2.0f, juce::jmax (3.0f, x1 - x0), (float) laneH - 4.0f);
        g.setColour (th.accent2.withAlpha (0.2f)); g.fillRoundedRectangle (r, 3.0f);
        g.setColour (th.accent2); g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 2.0f);
    }

    bool audioDown (const juce::MouseEvent& e, int li, int lead)   // true: the click was on a clip
    {
        audPat = audIdx = -1;
        const auto h = audioAt (e.getPosition());
        if (h.idx < 0) return false;
        sel.clear();
        selSlot = audSlot = h.slot; audPat = song.order[(size_t) h.slot]; audIdx = h.idx;
        const auto k = heldClip();
        jumpTo (e.x, lead, false);
        selSlot = h.slot; selLane = li;
        if (e.mods.isPopupMenu()) { showAudioMenu (e.x); repaint(); return true; }
        audStart0 = audStart = (double) slotX[(size_t) h.slot] + k.row; audFrom0 = audFrom = k.from; audLen0 = audLen = heard (k);
        audFade = h.zone == 3 ? k.fadeIn : k.fadeOut;
        dragKind = 5 + h.zone;   // 5 move, 6 the start, 7 the end, 8 fade in, 9 fade out
        dropLane = dragFromLane = li; dragFromSlot = dropSlot = h.slot;
        repaint();
        return true;
    }

    void audioDrag (const juce::MouseEvent& e)
    {
        if (! audHeld()) return;
        const double spr = song.secondsPerRow (heldClip()), dRows = (double) (e.x - dragStart.x) / pxPerRow;
        const int step = e.mods.isAltDown() ? 1 : juce::jmax (1, song.lpb);
        const auto snap = [step] (double r) { return (double) std::llround (r / step) * step; };
        const auto& k = heldClip();
        if (dragKind == 5)
        {
            audStart = juce::jlimit (0.0, juce::jmax (0.0, (double) totalRows - 1.0), snap (audStart0 + dRows));
            dropLane = juce::jlimit (0, juce::jmax (0, (int) leaders.size() - 1), (e.y - rulerH + scrollY) / juce::jmax (1, laneH));
        }
        else if (dragKind == 6)   // the start: the sound stays where it is, more or less of it plays (inside the slot it starts in)
        {
            const double lo = std::ceil (juce::jmax ((double) slotX[(size_t) audSlot], audStart0 - audFrom0 / spr) - 1.0e-6);
            const double hi = std::floor (juce::jmin ((double) (slotX[(size_t) audSlot] + slotRows[(size_t) audSlot] - 1), audStart0 + (audLen0 - 0.01) / spr));
            audStart = juce::jlimit (lo, juce::jmax (lo, hi), snap (audStart0 + dRows));
            audFrom = juce::jmax (0.0, audFrom0 + (audStart - audStart0) * spr); audLen = audLen0 - (audStart - audStart0) * spr;
        }
        else if (dragKind == 7)
        {
            const double was = audStart0 + audLen0 / spr + dRows, end = e.mods.isAltDown() ? was : snap (was);   // (Alt: anywhere, not only on a beat)
            audLen = juce::jlimit (0.01, juce::jmax (0.01, k.src->seconds() - k.from), (end - audStart0) * spr);
        }
        else
        {
            const float v = (float) juce::jlimit (0.0, audLen0, audFade + dRows * spr * (dragKind == 8 ? 1.0 : -1.0));
            const juce::ScopedLock sl (song.lock);   // (seen and heard while dragging; audioDrop puts the old value back first, so it is one undo step)
            auto& w = song.patterns[(size_t) audPat].clips[(size_t) audIdx];
            (dragKind == 8 ? w.fadeIn : w.fadeOut) = v;
        }
    }

    void audioDrop (int kind, bool copyIt)
    {
        if (! audHeld()) return;
        auto k = heldClip();
        if (kind == 8 || kind == 9)
        {
            const float now = kind == 8 ? k.fadeIn : k.fadeOut;
            { const juce::ScopedLock sl (song.lock); auto& w = song.patterns[(size_t) audPat].clips[(size_t) audIdx]; (kind == 8 ? w.fadeIn : w.fadeOut) = (float) audFade; }
            changeAudio ([now, kind] (AudioClip& c) { (kind == 8 ? c.fadeIn : c.fadeOut) = now; });
            return;
        }
        const int at = (int) std::lround (audStart);
        if (kind == 6) { const int r = at - (int) slotX[(size_t) audSlot]; const double f = audFrom, n = audLen; changeAudio ([=] (AudioClip& c) { c.row = r; c.from = f; c.length = n; }); return; }
        if (kind == 7) { const double n = audLen; changeAudio ([=] (AudioClip& c) { c.length = n; }); return; }
        moveAudio (at, dropLane, copyIt);
    }

    void moveAudio (int at, int li, bool copyIt)   // at: a row of the song
    {
        if (! audHeld() || li < 0 || li >= (int) leaders.size()) return;
        auto k = heldClip();
        const int slot = slotOfRow (at), r = juce::jlimit (0, slotRows[(size_t) slot] - 1, at - (int) slotX[(size_t) slot]), pat = song.order[(size_t) slot];
        if (pat == audPat && r == k.row && leaders[(size_t) li] == song.leaderOf (k.track)) return;
        pushUndo ({ audPat, pat });
        {
            const juce::ScopedLock sl (song.lock);
            if (! copyIt) { auto& c = song.patterns[(size_t) audPat].clips; c.erase (c.begin() + audIdx); }
            k.row = r; k.track = leaders[(size_t) li];
            audPat = pat; audSlot = slot; audIdx = putAudio (song.patterns[(size_t) pat], k);
        }
        selSlot = slot; selLane = li;
        edited();
    }
    int slotOfRow (double at) const { int slot = 0; for (size_t s = 0; s < slotX.size(); ++s) if (at >= (double) slotX[s]) slot = (int) s; return slot; }

    // two clips of a track never start on the same row: the new one takes the place. Returns its index. Call with the song locked.
    int putAudio (Pattern& p, const AudioClip& k) const
    {
        p.clips.erase (std::remove_if (p.clips.begin(), p.clips.end(), [&] (const AudioClip& o) { return o.row == k.row && song.leaderOf (o.track) == song.leaderOf (k.track); }), p.clips.end());
        p.clips.push_back (k);
        return (int) p.clips.size() - 1;
    }

    void placeAudio (AudioClip k, int li, int slot, int atRow)
    {
        if (k.src == nullptr || li < 0 || li >= (int) leaders.size() || slot < 0 || slot >= (int) song.order.size()) return;
        const int pi = song.order[(size_t) slot];
        if (pi < 0 || pi >= (int) song.patterns.size()) return;
        pushUndo ({ pi });
        {
            const juce::ScopedLock sl (song.lock);
            k.track = leaders[(size_t) li]; k.row = juce::jlimit (0, song.patterns[(size_t) pi].numRows - 1, atRow);
            audPat = pi; audSlot = slot; audIdx = putAudio (song.patterns[(size_t) pi], k);
        }
        selSlot = slot; selLane = li;
        edited();
    }

    template <class Fn> void changeAudio (Fn fn)
    {
        if (! audHeld()) return;
        pushUndo ({ audPat });
        { const juce::ScopedLock sl (song.lock); fn (song.patterns[(size_t) audPat].clips[(size_t) audIdx]); }
        edited();
    }

    void deleteAudio()
    {
        if (! audHeld()) return;
        pushUndo ({ audPat });
        { const juce::ScopedLock sl (song.lock); auto& c = song.patterns[(size_t) audPat].clips; c.erase (c.begin() + audIdx); }
        audPat = audIdx = -1;
        edited();
    }

    static juce::String tempoText (float v) { const auto s = juce::String (v, 2); return s.trimCharactersAtEnd ("0").trimCharactersAtEnd ("."); }

    // The clip that plays before the held one on its track and runs up to it: what a crossfade goes out of. (-1, -1: there is none)
    std::pair<int, int> clipBefore() const
    {
        if (! audHeld()) return { -1, -1 };
        const auto& k = heldClip(); const int lead = song.leaderOf (k.track); const double at = (double) slotX[(size_t) audSlot] + k.row;
        std::pair<int, int> best { -1, -1 }; double bestAt = -1.0, bestEnd = 0.0;
        for (size_t s = 0; s < slotX.size() && s < song.order.size(); ++s)
        {
            const int pi = juce::jlimit (0, (int) song.patterns.size() - 1, song.order[s]); const auto& cl = song.patterns[(size_t) pi].clips;
            for (int i = 0; i < (int) cl.size(); ++i)
            {
                const auto& o = cl[(size_t) i]; const double from = (double) slotX[s] + o.row;
                if (o.src == nullptr || o.row >= slotRows[s] || song.leaderOf (o.track) != lead || from >= at || from < bestAt) continue;
                best = { pi, i }; bestAt = from; bestEnd = from + heard (o) / song.secondsPerRow (o);
            }
        }
        return bestEnd > at - 0.01 ? best : std::pair<int, int> { -1, -1 };
    }
    // The fade in becomes a crossfade with the clip before it (or an ordinary fade again). A clip that ended exactly here goes on underneath, so it has no fade out of its own.
    bool crossAudio (bool on, float seconds = 0.0f)
    {
        if (! audHeld()) return false;
        const auto b = clipBefore();
        if (on && b.first < 0) return false;
        pushUndo (b.first >= 0 ? std::vector<int> { audPat, b.first } : std::vector<int> { audPat });
        {
            const juce::ScopedLock sl (song.lock);
            auto& k = song.patterns[(size_t) audPat].clips[(size_t) audIdx]; k.cross = on;
            if (seconds > 0.0f) k.fadeIn = seconds; else if (on && k.fadeIn < 0.02f) k.fadeIn = 0.1f;
            if (! on) k.fadeIn = 0.003f;
            k.fadeIn = juce::jmin (k.fadeIn, (float) heard (k));
            if (b.first >= 0)
            {
                auto& o = song.patterns[(size_t) b.first].clips[(size_t) b.second];
                double at = 0.0; for (size_t s = 0; s < slotX.size() && s < song.order.size(); ++s) if (song.order[s] == b.first && (double) slotX[s] + o.row < (double) slotX[(size_t) audSlot] + k.row) at = (double) slotX[s] + o.row;
                const double left = heard (o) - ((double) slotX[(size_t) audSlot] + k.row - at) * song.secondsPerRow (o);   // what it still has to play when this one starts
                if (on && left < o.fadeOut + 0.001) o.fadeOut = 0.0f; else if (! on && o.fadeOut <= 0.0f) o.fadeOut = 0.01f;
            }
        }
        edited();
        return true;
    }

    // The clip follows the tempo: `bpm` is the tempo of its sound (0: it runs at its own speed again)
    void followTempo (float bpm)
    {
        if (! audHeld()) return;
        const auto k = heldClip();
        if (bpm > 0.0f && k.mode != 1) { const juce::MouseCursor::StandardCursorType c = juce::MouseCursor::WaitCursor; setMouseCursor (c); k.src->hits (k.mode); setMouseCursor (juce::MouseCursor::NormalCursor); }
        changeAudio ([bpm] (AudioClip& c) { c.bpm = bpm > 0.0f ? juce::jlimit (10.0f, 2000.0f, bpm) : 0.0f; });
    }
    float detectTempo() const   // of what is heard of the clip; 0 when it does not sound like something with a beat
    {
        if (! audHeld()) return 0.0f;
        const auto& k = heldClip();
        const int len = k.src->audio.getNumSamples(), a = juce::jlimit (0, len - 1, (int) (k.from * k.src->rate)), n = juce::jlimit (0, len - a, (int) (juce::jmin (60.0, heard (k)) * k.src->rate));
        if (n < (int) k.src->rate) return 0.0f;
        juce::AudioBuffer<float> b (k.src->audio.getNumChannels(), n);
        for (int c = 0; c < b.getNumChannels(); ++c) b.copyFrom (c, 0, k.src->audio, c, a, n);
        const auto r = detectBpm (b, k.src->rate);
        return r.confidence >= 0.4f ? r.bpm : 0.0f;
    }
    void lastRows (int rows) { if (audHeld() && rows > 0) followTempo ((float) (rows * 60.0 / (heard (heldClip()) * juce::jmax (1, song.lpb)))); }   // what is heard of it lasts this many rows
    // The recordings of this place (0.3.266): another one plays, in the same spot; or only the one that plays is kept
    void chooseTake (int i)
    {
        if (! audHeld() || i == heldClip().take) return;
        auto k = heldClip(); const int pat = audPat;
        if (! k.useTake (i, song.secondsPerRow (k)) || k.row >= song.patterns[(size_t) pat].numRows) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Take", "That take has nothing in this place: it was stopped before, or began after it."); return; }
        if (k.bpm > 0.0f && k.mode != 1) k.src->hits (k.mode);
        changeAudio ([k] (AudioClip& c) { c = k; });
    }
    void keepTake() { changeAudio ([] (AudioClip& c) { c.takes.reset(); c.take = 0; }); }
    void askTempo()
    {
        if (! audHeld()) return;
        const auto k = heldClip();
        auto* w = new juce::AlertWindow ("The tempo of the sound", "At how many beats per minute was \"" + k.src->name + "\" made? It is stretched from there to the tempo of the song.", juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("bpm", tempoText (k.bpm > 0.0f ? k.bpm : song.bpm), "BPM"); w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<LaneView> (this), w] (int r)
        {
            const float v = w->getTextEditorContents ("bpm").replaceCharacter (',', '.').getFloatValue();
            if (r == 1 && safe != nullptr && v >= 10.0f && v <= 2000.0f) safe->followTempo (v);
        }), true);
    }

    bool splitAudio (double at)   // at: a row of the song
    {
        if (! audHeld()) return false;
        const auto k = heldClip();
        const double off = (at - ((double) slotX[(size_t) audSlot] + k.row)) * song.secondsPerRow (k);
        const int slot = slotOfRow (at), pi = song.order[(size_t) slot], r = (int) std::lround (at) - (int) slotX[(size_t) slot];
        if (off <= 0.001 || off >= heard (k) - 0.001 || r < 0 || r >= slotRows[(size_t) slot]) return false;
        pushUndo ({ audPat, pi });
        {
            const juce::ScopedLock sl (song.lock);
            auto& a = song.patterns[(size_t) audPat].clips[(size_t) audIdx];
            a.length = off; a.fadeOut = 0.0f;   // (no fades at the cut: the two halves join without a seam, and the engine takes the click away once they are apart)
            auto b = k;
            b.row = r; b.from = k.from + off; b.length = heard (k) - off; b.fadeIn = 0.0f; b.cross = false;
            audPat = pi; audSlot = slot; audIdx = putAudio (song.patterns[(size_t) pi], b);
        }
        edited();
        return true;
    }

    void normalizeAudio()
    {
        if (! audHeld()) return;
        const auto& k = heldClip();
        const int len = k.src->audio.getNumSamples(), a = juce::jlimit (0, len, (int) (k.from * k.src->rate)), n = juce::jlimit (0, len - a, (int) (heard (k) * k.src->rate));
        const float pk = n > 0 ? k.src->audio.getMagnitude (a, n) : 0.0f;
        if (pk > 1.0e-5f) changeAudio ([pk] (AudioClip& c) { c.gain = juce::jlimit (0.0f, 16.0f, 0.966f / pk); });
    }

    void showAudioMenu (int x)
    {
        const double at = std::round (((double) (x - headW) + scrollX) / pxPerRow);
        const auto k = heldClip();
        juce::PopupMenu m, gain;
        m.addSectionHeader (k.src->name + juce::String::formatted ("   (%.1f s, ", heard (k)) + (k.src->audio.getNumChannels() > 1 ? "stereo, " : "mono, ") + juce::String (juce::roundToInt (k.src->rate)) + " Hz)");
        const float db = juce::Decibels::gainToDecibels (k.gain);
        for (int d : { 12, 9, 6, 3, 2, 1, 0, -1, -2, -3, -6, -9, -12, -18, -24 }) gain.addItem (200 + d, (d > 0 ? "+" : "") + juce::String (d) + " dB", true, std::abs (db - (float) d) < 0.05f);
        m.addSubMenu ("Level: " + juce::String (db, 1) + " dB", gain);
        m.addItem (6, "Normalize the level (the loudest peak at -0.3 dB)");
        m.addItem (5, k.mute ? "Unmute the clip" : "Mute the clip");
        const float found = detectTempo();
        juce::PopupMenu tm, as, how;
        tm.addItem (1000, "Own speed (does not follow)", true, k.bpm <= 0.0f);
        tm.addItem (1001, "Follow the song: it fits as it is now (" + tempoText (song.bpm) + " BPM)", true, k.bpm > 0.0f && std::abs (k.bpm - song.bpm) < 0.005f);
        if (found > 0.0f) tm.addItem (1002, "Follow the song: the sound is " + tempoText (found) + " BPM (found by listening to it)", true, k.bpm > 0.0f && std::abs (k.bpm - found) < 0.005f);
        tm.addItem (1003, "Follow the song: the sound is " + (k.bpm > 0.0f ? tempoText (k.bpm) + " BPM" : juce::String ("at another tempo")) + " - type it...");
        const int bar = juce::jmax (1, song.rowsPerBar()), beat = juce::jmax (1, song.lpb);
        const double rows = heard (k) / song.secondsPerRow (k);
        const auto last = [&] (int id, const juce::String& t, int n) { as.addItem (id, t, true, k.bpm > 0.0f && std::abs (rows - n) < 0.01); };
        last (1010, "1 beat", beat); last (1011, "2 beats", 2 * beat); for (int q = 0; q < 6; ++q) last (1012 + q, q == 0 ? juce::String ("1 bar") : juce::String (1 << q) + " bars", bar << q);
        tm.addSubMenu ("Follow the song: make it last", as);
        tm.addSeparator();
        const char* names[4] = { "Stretched (the pitch stays)", "Faster and slower (the pitch moves with it)", "Stretched, for voices and held sounds", "Stretched, for drums" };
        for (int q : { 0, 2, 3, 1 }) how.addItem (1020 + q, names[q], true, k.mode == q);
        tm.addSubMenu ("How", how, k.bpm > 0.0f);
        m.addSubMenu ("Tempo: " + (k.bpm > 0.0f ? "follows the song (" + tempoText (k.bpm) + " BPM)" : juce::String ("own speed")), tm);
        const bool before = clipBefore().first >= 0;
        juce::PopupMenu xf; const int ms[] = { 10, 25, 50, 100, 200, 500, 1000, 2000, 4000 };
        xf.addItem (1100, "Off", true, ! k.cross);
        for (int q = 0; q < 9; ++q) xf.addItem (1101 + q, ms[q] < 1000 ? juce::String (ms[q]) + " ms" : juce::String (ms[q] / 1000) + " s", before && ms[q] * 0.001 < heard (k), k.cross && std::abs (k.fadeIn * 1000.0f - (float) ms[q]) < 0.5f);
        m.addSubMenu (k.cross ? "Crossfade with the clip before it: " + juce::String (juce::roundToInt (k.fadeIn * 1000.0f)) + " ms" : juce::String ("Crossfade with the clip before it"), xf, before || k.cross);
        if (k.numTakes() > 1)
        {
            juce::PopupMenu tk;
            for (int i = 0; i < k.numTakes(); ++i) { const auto& t = (*k.takes)[(size_t) i]; if (t.src != nullptr) tk.addItem (2000 + i, t.src->name + juce::String::formatted ("   (%.1f s)", juce::jmax (0.0, t.src->seconds() - juce::jmax (0.0, t.lead))), true, i == k.take); }
            tk.addSeparator(); tk.addItem (1999, "Keep only this one (the others leave the song)");
            m.addSubMenu ("Take: " + k.src->name + " (" + juce::String (k.take + 1) + " of " + juce::String (k.numTakes()) + ")", tk);
        }
        m.addSeparator();
        m.addItem (8, "Edit the sound in the sample editor...   (double-click)");
        m.addItem (1, "Split the clip here");
        m.addItem (2, "Cut"); m.addItem (3, "Copy"); m.addItem (4, "Delete the clip");
        m.addItem (7, "Play all of the sound again (undo the trimming)", k.from > 0.0 || k.length < k.src->seconds() - 0.001);
        m.showMenuAsync (juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<LaneView> (this), at, found] (int r)
        {
            if (safe == nullptr || r == 0 || ! safe->audHeld()) return;
            auto& v = *safe;
            if (r == 8) { if (v.onEditClip) v.onEditClip(); }
            else if (r == 1) v.splitAudio (at);
            else if (r == 2) v.cut();
            else if (r == 3) v.copy();
            else if (r == 4) v.deleteAudio();
            else if (r == 5) v.changeAudio ([] (AudioClip& c) { c.mute = ! c.mute; });
            else if (r == 6) v.normalizeAudio();
            else if (r == 7) v.changeAudio ([] (AudioClip& c) { c.from = 0.0; c.length = c.src->seconds(); });
            else if (r >= 2000) v.chooseTake (r - 2000);
            else if (r == 1999) v.keepTake();
            else if (r >= 1100) { const int ms2[] = { 0, 10, 25, 50, 100, 200, 500, 1000, 2000, 4000 }; v.crossAudio (r > 1100, (float) ms2[juce::jlimit (0, 9, r - 1100)] * 0.001f); }
            else if (r >= 1020) { const int mode = r - 1020; if (mode != 1) v.heldClip().src->hits (mode); v.changeAudio ([mode] (AudioClip& c) { c.mode = mode; }); }
            else if (r >= 1010) v.lastRows (r == 1010 ? juce::jmax (1, v.song.lpb) : r == 1011 ? 2 * juce::jmax (1, v.song.lpb) : juce::jmax (1, v.song.rowsPerBar()) << (r - 1012));
            else if (r == 1000) v.followTempo (0.0f);
            else if (r == 1001) v.followTempo (v.song.bpm);
            else if (r == 1002) v.followTempo (found);
            else if (r == 1003) v.askTempo();
            else if (r > 100) v.changeAudio ([r] (AudioClip& c) { c.gain = juce::Decibels::decibelsToGain ((float) (r - 200)); });
        });
    }

    void pickSoundFile (int li, int slot, int atRow)
    {
        if (onPickSound) { onPickSound ([safe = juce::Component::SafePointer<LaneView> (this), li, slot, atRow] (const juce::File& f) { if (safe != nullptr && f != juce::File()) safe->addSoundFile (f, li, slot, atRow); }); return; }
        chooser = std::make_unique<juce::FileChooser> ("Put a sound file on the track", juce::File (Config::get().samplePath), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe = juce::Component::SafePointer<LaneView> (this), li, slot, atRow] (const juce::FileChooser& fc)
        { if (safe != nullptr && fc.getResult() != juce::File()) safe->addSoundFile (fc.getResult(), li, slot, atRow); });
    }

public:
    // Reads a sound file and puts it on a track (li: the lane). False when it is not a sound.
    bool addSoundFile (const juce::File& f, int li, int slot, int atRow)
    {
        rebuild (true);
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
        std::shared_ptr<const ClipAudio> a;
        if (rd != nullptr && rd->lengthInSamples > 1 && rd->sampleRate >= 2000.0)
        {
            juce::AudioBuffer<float> b ((int) juce::jmin (rd->numChannels, 2u), (int) juce::jmin (rd->lengthInSamples, (juce::int64) (rd->sampleRate * 3600.0)));
            if (rd->read (&b, 0, b.getNumSamples(), 0, true, true)) a = ClipAudio::make (f.getFileNameWithoutExtension(), std::move (b), rd->sampleRate);
        }
        if (a == nullptr) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Sound file", "Could not read " + f.getFileName()); return false; }
        AudioClip k; k.length = a->seconds(); k.src = a;
        placeAudio (k, li, slot, atRow);
        return true;
    }
    // The takes of the recording window (0.3.266). lead: the second of a take where row `atRow` begins. A clip that was there already stays as one more take to choose from.
    void addTakes (std::vector<ClipTake> t, int chosen, double length, int track, int slot, int atRow, float bpm)
    {
        rebuild (true);
        if (chosen < 0 || chosen >= (int) t.size() || t[(size_t) chosen].src == nullptr || slot < 0 || slot >= (int) song.order.size()) return;
        const int lead = song.leaderOf (track), pi = song.order[(size_t) slot];
        for (int li = 0; li < (int) leaders.size(); ++li)
            if (leaders[(size_t) li] == lead)
            {
                AudioClip k; k.src = t[(size_t) chosen].src; k.take = chosen; k.bpm = bpm;
                k.from = juce::jlimit (0.0, juce::jmax (0.0, k.src->seconds() - 0.01), t[(size_t) chosen].lead); k.length = length > 0.0 ? length : k.src->seconds() - k.from;
                if (pi >= 0 && pi < (int) song.patterns.size())
                    for (const auto& o : song.patterns[(size_t) pi].clips)
                        if (o.row == atRow && song.leaderOf (o.track) == lead && o.src != nullptr)
                        {
                            std::vector<ClipTake> old; if (o.takes != nullptr) old = *o.takes; else old.push_back ({ o.src, o.from });
                            if (o.takes != nullptr && o.take < (int) old.size()) { const double off = o.from - old[(size_t) o.take].lead; for (auto& x : old) x.lead += off; }
                            k.take += (int) old.size(); t.insert (t.begin(), old.begin(), old.end());
                            break;
                        }
                if (t.size() > 1) k.takes = std::make_shared<const std::vector<ClipTake>> (std::move (t)); else k.take = 0;
                if (bpm > 0.0f) k.src->hits (k.mode);
                placeAudio (k, li, slot, atRow);
                return;
            }
    }
    void addSound (std::shared_ptr<const ClipAudio> a, int track, int slot, int atRow, double from) { addTakes ({ { std::move (a), from } }, 0, 0.0, track, slot, atRow, 0.0f); }
    //--------------------------------------------------------------------------
    // The sample editor on the sound of a clip (0.3.266, ClipEditor.h). What is heard of the clip (its trimmed part) is edited; the result is a sound of its own, so
    // nothing else in the song changes - unless `all` is on: then every clip that plays the very same piece of the very same sound changes with it.
    struct SoundLink
    {
        struct Spot { int pat = 0; AudioClip was; };   // a clip as it was when the editor opened (the first one: the clip that was opened)
        std::vector<Spot> spots;
        bool all = false;
        juce::int64 now = 0;     // the sound the clip has now
        int step = 0;            // the undo step these edits go into (one for all of them, as long as nothing else was done since)
    };
    bool linkSound (SoundLink& k, juce::String& name, juce::AudioBuffer<float>& audio, double& rate)
    {
        if (! audHeld() || heldClip().src == nullptr) return false;
        const auto c = heldClip();
        const int len = c.src->audio.getNumSamples(), a = juce::jlimit (0, len - 1, (int) std::llround (c.from * c.src->rate)), n = juce::jlimit (0, len - a, (int) std::llround (heard (c) * c.src->rate));
        if (n < 2) return false;
        k = {}; k.now = c.src->id; k.spots.push_back ({ audPat, c });
        for (int p = 0; p < (int) song.patterns.size(); ++p)
            for (const auto& o : song.patterns[(size_t) p].clips)
                if (o.src != nullptr && o.src->id == c.src->id && std::abs (o.from - c.from) < 1.0e-6 && std::abs (heard (o) - heard (c)) < 1.0e-6 && ! (p == audPat && o.row == c.row && o.track == c.track)) k.spots.push_back ({ p, o });
        audio.setSize (c.src->audio.getNumChannels(), n);
        for (int ch = 0; ch < audio.getNumChannels(); ++ch) audio.copyFrom (ch, 0, c.src->audio, ch, a, n);
        name = c.src->name; rate = c.src->rate;
        return true;
    }
    // The edited sound goes into the clip (null: the clip as it was). False when the clip is not in the song any more.
    bool setSound (SoundLink& k, std::shared_ptr<const ClipAudio> a)
    {
        if (a != nullptr)   // the same sound is kept once
            for (const auto& p : song.patterns) for (const auto& o : p.clips) if (o.src != nullptr && o.src->id == a->id) { a = o.src; break; }
        struct Put { int pat, idx; AudioClip to; };
        std::vector<Put> puts; std::vector<int> pats;
        for (size_t i = 0; i < k.spots.size(); ++i)
        {
            const auto& s = k.spots[i];
            const auto isIt = [&] (const AudioClip& o) { return o.src != nullptr && (o.src->id == k.now || o.src->id == s.was.src->id); };
            int pat = -1, idx = -1;
            if (s.pat < (int) song.patterns.size())
                for (int c = 0; c < (int) song.patterns[(size_t) s.pat].clips.size(); ++c)
                    if (const auto& o = song.patterns[(size_t) s.pat].clips[(size_t) c]; o.row == s.was.row && o.track == s.was.track && isIt (o)) { pat = s.pat; idx = c; }
            if (idx < 0 && i == 0 && k.now != s.was.src->id)   // it was moved meanwhile: the clip with the sound of this editor
                for (int p = 0; p < (int) song.patterns.size() && idx < 0; ++p)
                    for (int c = 0; c < (int) song.patterns[(size_t) p].clips.size(); ++c)
                        if (const auto& o = song.patterns[(size_t) p].clips[(size_t) c]; o.src != nullptr && o.src->id == k.now) { pat = p; idx = c; break; }
            if (idx < 0) { if (i == 0) return false; continue; }
            AudioClip to = song.patterns[(size_t) pat].clips[(size_t) idx];
            if (a != nullptr && (i == 0 || k.all))
            {
                to.src = a; to.from = 0.0; to.length = a->seconds();
                if (s.was.takes != nullptr && s.was.take < (int) s.was.takes->size())   // (the take that was edited changes, the others stay)
                {
                    auto v = std::make_shared<std::vector<ClipTake>> (*s.was.takes); auto& t = (*v)[(size_t) s.was.take]; t = { a, t.lead - s.was.from };
                    to.takes = v; to.take = s.was.take;
                }
                to.fadeIn = juce::jmin (to.fadeIn, (float) to.length); to.fadeOut = juce::jmin (to.fadeOut, (float) to.length);
            }
            else { to.src = s.was.src; to.takes = s.was.takes; to.take = s.was.take; to.from = s.was.from; to.length = s.was.length; to.fadeIn = s.was.fadeIn; to.fadeOut = s.was.fadeOut; }
            if (to.same (song.patterns[(size_t) pat].clips[(size_t) idx])) continue;
            puts.push_back ({ pat, idx, to });
            if (std::find (pats.begin(), pats.end(), pat) == pats.end()) pats.push_back (pat);
        }
        k.now = a != nullptr ? a->id : k.spots[0].was.src->id;
        if (puts.empty()) return true;
        bool ours = ! undoStack.empty() && k.step != 0 && undoStack.back().serial == k.step;
        if (ours) for (int p : pats) { bool in = false; for (auto& u : undoStack.back().pats) in = in || u.first == p; ours = ours && in; }
        if (! ours) { pushUndo (pats); k.step = undoStack.back().serial; }
        { const juce::ScopedLock sl (song.lock); for (auto& p : puts) song.patterns[(size_t) p.pat].clips[(size_t) p.idx] = p.to; }
        edited();
        return true;
    }

    // (the self-test)
    double testSlotStart (int slot) { rebuild (true); return (double) slotX[(size_t) slot]; }
    void testPickAudio (int slot, int idx) { rebuild (true); selSlot = audSlot = slot; selLane = 0; audPat = song.order[(size_t) slot]; audIdx = idx; }
    bool testSplitAudio (double at) { rebuild (true); return splitAudio (at); }
    void testTake (int i) { if (i < 0) keepTake(); else chooseTake (i); }
    bool testCross (bool on, float s) { return crossAudio (on, s); }
    void testTempo (float bpm, int rows = 0) { if (rows > 0) lastRows (rows); else followTempo (bpm); }
    void testMoveAudio (int at, int li, bool copyIt) { rebuild (true); moveAudio (at, li, copyIt); }
    juce::Rectangle<float> testAudioRect (int slot, int li, int idx) { rebuild (true); return audioRect (slot, li, song.patterns[(size_t) song.order[(size_t) slot]].clips[(size_t) idx]); }
    int testAudioZone (juce::Point<int> p) { const auto h = audioAt (p); return h.idx < 0 ? -1 : h.zone; }

private:
    std::unique_ptr<juce::FileChooser> chooser;
    AudioClip audClip;                           // a copied audio clip
    int audPat = -1, audIdx = -1, audSlot = 0;   // the selected audio clip: its pattern, its number there, the slot it was picked in
    double audStart = 0.0, audStart0 = 0.0, audFrom = 0.0, audFrom0 = 0.0, audLen = 0.0, audLen0 = 0.0, audFade = 0.0;
