// The two decks of Engine (0.3.267), included by Engine.cpp. See Decks.h for what a mix is, and Engine.h for the controls.

// ---- called by the user (message thread)
void Engine::deckFade (float to, int bars)
{
    deckGlide = juce::jlimit (0, 64, bars);
    deckTarget = juce::jlimit (0.0f, 1.0f, to);
    if (juce::MessageManager::existsAndIsCurrentThread()) prepareDecks();   // (the bar line may be near)
}

void Engine::cueDeck (int d, int slot)
{
    const juce::ScopedLock sl (song.lock);
    const auto& ord = (d & 1) == 0 ? song.order : song.orderB;
    if (slot < 0 || slot >= (int) ord.size()) return;
    deckCue[(size_t) (d & 1)] = slot;
    if (! playing.load()) pubDeckPos[d & 1] = slot;
}

void Engine::playDeck (int d)
{
    const juce::ScopedLock sl (song.lock);
    if (! decksLive()) return;
    d &= 1;
    if (playing.load() && liveMode.load()) { liveToDeck = d; return; }
    if (playing.load() && ! sessionMode.load()) { deckFade ((float) d, 0); return; }   // a deck plays: the other one at the next bar
    deckFade ((float) d, 0);
    play (juce::jmax (0, deckCue[0].load()), 0);
}

void Engine::swapDecks()
{
    const juce::ScopedLock sl (song.lock);
    if (song.orderB.empty() || mixing()) return;   // (half way both decks sound: there is nothing to swap without a jump)
    std::swap (song.order, song.orderB);
    std::swap (orderPos, deckPosB);
    const int c = deckCue[0].load(); deckCue[0] = deckCue[1].load(); deckCue[1] = c;
    deckX = deckX > 0.0f ? 0.0f : 1.0f;
    if (! playing.load()) deckX = 0.0f;
    deckTarget = 1.0f - deckTarget.load(); deckHome = deckX > 0.0f ? 1 : 0; deckShown = playing.load() ? deckX : deckTarget.load();
    deckLate = false;
}

// Playback starts: the deck the fader stands at plays at once. The other deck stands at the same place of its own list, unless it was told where (cueDeck).
void Engine::deckReset()
{
    deckAdv = deckLate = false; deckCur = -1; deckMisses = 0; liveToDeck = -1;
    if (! decksLive()) { deckX = 0.0f; deckHome = 0; if (song.orderB.empty()) { deckTarget = 0.0f; deckShown = 0.0f; deckCue[0] = deckCue[1] = -1; } return; }
    deckX = deckTarget.load(); deckGlide = 0;
    deckHome = deckX >= 0.5f ? 1 : 0;
    const int nb = (int) song.orderB.size();
    const int cb = deckCue[1].load();
    deckPosB = cb >= 0 ? cb % nb : orderPos % nb;
    if (deckX < 1.0f) deckCue[0] = -1;
    if (deckX > 0.0f) deckCue[1] = -1;
    deckShown = deckX;
    if (mixing())
    {
        deckWant = deckX; deckLate = true;
        if (juce::MessageManager::existsAndIsCurrentThread())   // (after a count-in the song starts on the audio thread: there the first rows wait for the mix)
        {
            decks::make (deckMix[0], song, deckPattern (0, orderPos), deckPattern (1, deckPosB), deckX, deckHome);
            deckCur = 0; deckLate = false;
        }
    }
}

// ---- where everything stands after the next bar line / the pattern that plays (both threads, with the lock held)
float Engine::deckNext (float x) const
{
    const float to = deckTarget.load();
    const int bars = deckGlide.load();
    if (bars <= 0) return to;
    const float step = 1.0f / (float) (bars + 1), n = x < to ? x + step : x - step;   // (4 bars: four bars of mix, then the other deck on its own)
    return std::abs (to - x) <= step * 1.01f ? to : n;
}

int Engine::deckNextPos (int d) const
{
    const auto size = [this] (int k) { return juce::jmax (1, (int) (k == 0 ? song.order : song.orderB).size()); };
    if (const int c = deckCue[(size_t) d].load(); c >= 0) return c % size (d);
    const int now = d == 0 ? orderPos : deckPosB;
    if (loopPattern.load()) return now % size (d);
    const bool heard = d == 0 ? deckX < 1.0f : deckX > 0.0f;
    if (! heard) return deckNextPos (1 - d) % size (d);   // a deck that does not sound stands where the other one is
    if (d == 0) if (const int lf = loopFrom.load(), lt = loopTo.load(); lf >= 0 && lt >= lf && now == lt && lt < size (0)) return lf;
    return (now + 1) % size (d);
}

// ---- message thread: the mixes the next row, bar line or pattern can ask for. Nothing is made in the audio callback.
void Engine::prepareDecks()
{
    if (! playing.load() || ! decksLive() || liveMode.load() || sessionMode.load()) return;
    struct Want { int a, b; float x; };
    Want want[3]; int n = 0, home = 0, cur = -1;
    {
        const juce::ScopedLock sl (song.lock);
        if (! playing.load() || song.orderB.empty() || song.patterns.empty()) return;
        const auto add = [&] (int pa, int pb, float x) { if (x > 0.0f && x < 1.0f) want[n++] = { deckPattern (0, pa), deckPattern (1, pb), x }; };
        const float next = deckNext (deckX);
        if (deckLate) add (orderPos, deckPosB, deckWant);
        if (next != deckX) add (orderPos, deckPosB, next);
        add (deckNextPos (0), deckNextPos (1), next);
        home = deckHome; cur = deckCur;
        if (mixing() && cur >= 0 && ++deckAge >= 4)   // an edit of one of the two patterns is heard in the mix that plays as well
        {
            deckAge = 0;
            auto& m = deckMix[cur];
            if (m.a < (int) song.patterns.size() && m.b < (int) song.patterns.size()) { decks::make (m, song, m.a, m.b, m.x, m.home); for (int i = 0; i < 4; ++i) if (i != cur) deckMix[i].a = -1; }
        }
    }
    const auto wanted = [&] (const DeckMix& m) { for (int i = 0; i < n; ++i) if (m.is (want[i].a, want[i].b, want[i].x, home)) return true; return false; };
    for (int i = 0; i < n; ++i)
    {
        bool have = false;
        for (const auto& m : deckMix) have = have || m.is (want[i].a, want[i].b, want[i].x, home);
        if (have) continue;
        const juce::ScopedLock sl (song.lock);   // (one mix at a time: the audio thread waits for the lock no longer than for one pattern)
        int to = -1;
        for (int k = 0; k < 4 && to < 0; ++k) if (k != deckCur && ! wanted (deckMix[k])) to = k;
        if (to >= 0 && want[i].a < (int) song.patterns.size() && want[i].b < (int) song.patterns.size())
            decks::make (deckMix[to], song, want[i].a, want[i].b, want[i].x, home);
    }
}

// ---- audio thread: the row after the one that has just played
void Engine::advanceDecks()
{
    if (song.orderB.empty()) { deckX = 0.0f; advanceSong (song.order, orderPos, true); return; }   // (deck B went away while it was playing)
    const int nA = (int) song.order.size(), nB = (int) song.orderB.size();
    orderPos %= nA; deckPosB %= nB;
    const int was = patternAt();
    const int len = juce::jmax (1, patRef (was).numRows);
    const bool mix = mixing();
    bool wrapped = false;

    if (! mix)   // one deck plays: its order list goes on as a song does (jumps, pattern breaks, loops); the other one keeps pace or waits at its cue
    {
        const bool onB = deckX > 0.0f;
        int& here = onB ? deckPosB : orderPos; int& other = onB ? orderPos : deckPosB;
        const int nOther = onB ? nA : nB;
        auto& cue = deckCue[onB ? 1 : 0];
        const auto pass = passCount;
        advanceSong (onB ? song.orderB : song.order, here, ! onB);
        if (skipTrigger) return;
        wrapped = passCount != pass;
        if (wrapped)
            if (const int c = cue.exchange (-1); c >= 0) { here = c % (onB ? nB : nA); row = 0; clipChase = true; songEnding = false; }
        if (songEnding.load())
        {
            songEnding = false;
            if (deckNext (deckX) == deckX)   // the end of the arrangement (Loop song off), and no change of deck is waiting for this bar line
            {
                playing = false;
                for (int t = 0; t < kMaxTracks; ++t) releaseTrack (t, false);
                hwPanic();
                return;
            }
        }
        if (const int c = deckCue[onB ? 0 : 1].load(); c >= 0) other = c % nOther;
        else if (wrapped) other = here % nOther;
    }
    else
    {
        if (repeatLeft > 0) { --repeatLeft; skipTrigger = true; return; }
        const int goA = deckNextPos (0), goB = deckNextPos (1);
        if (jumpOrder >= 0 || breakRow >= 0)   // (an order jump belongs to one of the lists: during the transition it only ends the pattern)
        {
            row = juce::jmax (0, breakRow); jumpOrder = breakRow = -1; loopJump = false; wrapped = true;
        }
        else if (loopJump) { loopJump = false; clipChase = true; row = juce::jlimit (0, len - 1, loopTarget); }
        else if (++row >= len) { row = 0; wrapped = true; }
        if (wrapped)
        {
            resetLoops(); ++passCount;
            if (loopPattern.load()) clipChase = true;
            orderPos = goA; deckPosB = goB; deckCue[0] = deckCue[1] = -1;
        }
    }

    // the fader moves at a bar line
    const bool bar = wrapped || song.isBarRow (row);
    if (! bar && ! deckLate) return;
    const bool owed = deckLate;
    const float x0 = deckX, want = bar && ! (owed && mix && deckCur < 0) ? deckNext (deckX) : deckWant;
    deckLate = false;
    if (want <= 0.0f || want >= 1.0f)
    {
        if (want == x0) return;
        deckX = want; deckCur = -1;
    }
    else
    {
        const int a = deckPattern (0, orderPos), b = deckPattern (1, deckPosB);
        if (deckCur >= 0 && deckMix[deckCur].is (a, b, want, deckHome)) { if (wrapped) { deckChanged (-1); } return; }
        int got = -1, alike = -1;
        for (int i = 0; i < 4; ++i)
        {
            if (deckMix[i].is (a, b, want, deckHome)) got = i;
            else if (deckMix[i].is (a, b) && deckMix[i].home == deckHome) alike = i;
        }
        deckWant = want;
        if (got >= 0) { deckCur = got; deckX = want; }
        else
        {
            ++deckMisses; deckLate = true;   // not ready (the fader moved a moment ago): the next rows look again
            if (! wrapped && (! mix || deckCur >= 0)) return;                 // what plays goes on
            if (wrapped && ! mix) return;                                     // the one deck goes on
            if (alike >= 0) { deckCur = alike; deckX = deckMix[alike].x; }       // a new pair of patterns, at the place the fader had
            else { deckCur = -1; deckX = want; }                              // (no mix of this pair at all: the deck that has the upper hand, on its own for a moment)
        }
    }
    const bool end = ! mixing();
    if (end) deckHome = deckX > 0.0f ? 1 : 0;
    if (x0 <= 0.0f) deckCue[1] = -1;   // a deck that came in has used its cue
    if (x0 >= 1.0f) deckCue[0] = -1;
    const int n = juce::jmax (1, patRef (patternAt()).numRows);
    if (! wrapped && n != len) row = song.deckInTime ? row % n : juce::jmin (n - 1, row * n / len);
    if (row >= n) row = 0;
    deckChanged (wrapped ? -1 : was);
}

// Another mix (or a deck on its own) plays from this row on. A note that still sounds goes on when the column is holding a note here in the new pattern too, and else until something
// new comes; when the transition is over, what belongs to the deck that left is let go. oldPat -1: a new pattern begins as well.
void Engine::deckChanged (int oldPat)
{
    const int pi = patternAt();
    const auto& p = patRef (pi);
    const bool end = ! mixing();
    const int d = deckX < 0.5f ? 0 : 1, pos = d == 0 ? orderPos : deckPosB;
    for (int t = 0; t < kMaxTracks; ++t)
    {
        auto& f = noteFrom[t];
        if (t >= song.numTracks) { if (f.pat == kDeckPat) f.pat = -1; continue; }
        int r = row - 1;
        while (r >= 0 && p.at (r, t).note == kNone) --r;
        if (r >= 0 && p.at (r, t).note >= 0 && (! end || f.pat < 0 || f.note == p.at (r, t).note)) { if (f.pat >= 0) f = { pi, r, p.at (r, t).note }; continue; }
        if (r < 0)
        {
            if (! end) { if (f.pat == kDeckPat) f.pat = -1; continue; }
            int held = kNone;   // did this deck hold a note from one of its patterns before?
            for (int o = pos - 1; o >= 0 && o >= pos - 8 && held == kNone; --o)
            {
                const auto& q = song.patterns[(size_t) deckPattern (d, o)];
                for (int k = q.numRows; --k >= 0 && held == kNone;) held = q.at (k, t).note;
            }
            if (held >= 0 && (f.pat < 0 || f.note == held)) { f.pat = -1; continue; }
        }
        releaseTrack (t, false);
        f.pat = -1; nfxHold[t].on = false;
    }
    // the audio clips: those of the new pattern go on or come in where they would be now, the ones that are not in it fade out
    for (auto& c : clipVoice)
    {
        if (! c.on || c.fade < 1.0f) continue;
        bool in = false;
        if (pi == kDeckPat)
        {
            const auto& m = deckMix[deckCur];
            if (c.pat != m.a && c.pat != m.b) continue;   // (from an earlier pattern: it plays to its end)
            for (const auto& k : m.clips) in = in || (k.pat == c.pat && k.clip.row == c.clip.row && k.clip.src == c.clip.src && song.leaderOf (k.clip.track) == c.lane);
            in = in || oldPat < 0;
        }
        else
            for (int o = pos; o >= 0 && ! in; --o) in = c.pat == deckPattern (d, o);
        if (! in) endClip (c);
    }
    if (oldPat >= 0 || end) chaseDecks (true);
}

// Engine::chaseClips for the decks: the list of the deck that has the upper hand, with the mix as the pattern that plays now.
void Engine::chaseDecks (bool resync)
{
    if (! resync) for (auto& c : clipVoice) endClip (c);
    const int d = deckX < 0.5f ? 0 : 1, pos = d == 0 ? orderPos : deckPosB, now = patternAt();
    const double spr = 60.0 / juce::jmax (1.0, tempoNow()) / juce::jmax (1, song.lpb);
    bool seen[kMaxTracks] {};
    double back = row * spr;
    for (int o = pos; o >= 0 && back <= 3600.0; --o)
    {
        const bool first = o == pos;
        const int pi = first ? now : deckPattern (d, o);
        const auto& p = patRef (pi);
        if (! first) back += p.numRows * spr;
        const int n = pi == kDeckPat ? (int) deckMix[deckCur].clips.size() : (int) p.clips.size();
        for (int pass = 0; pass < n; ++pass)   // the latest clip of every track first
        {
            const AudioClip* best = nullptr; int bl = 0, br = 0, bp = pi;
            for (int i = 0; i < n; ++i)
            {
                const auto& k = pi == kDeckPat ? deckMix[deckCur].clips[(size_t) i].clip : p.clips[(size_t) i];
                const int kr = pi == kDeckPat ? deckMix[deckCur].clips[(size_t) i].row : k.row;
                const int ld = song.leaderOf (juce::jlimit (0, juce::jmax (0, song.numTracks - 1), k.track));
                if (! seen[ld] && ! p.off[(size_t) ld] && kr < p.numRows && (! first || kr < row) && (best == nullptr || kr > br))
                { best = &k; bl = ld; br = kr; bp = pi == kDeckPat ? deckMix[deckCur].clips[(size_t) i].pat : pi; }
            }
            if (best == nullptr) break;
            seen[bl] = true;
            bool there = false;
            for (const auto& c : clipVoice) there = there || (c.on && c.lane == bl && c.fade >= 1.0f && c.pat == bp && c.clip.row == best->row && c.clip.src == best->src && std::abs (c.clip.from - best->from) < 1.0e-9);
            if ((resync && there) || best->src == nullptr || (back - br * spr) * (best->bpm > 0.0f ? bpmNow() / best->bpm : 1.0) >= best->length) continue;
            startClip (*best, back - br * spr, bp);
        }
    }
}
