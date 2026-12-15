// The live voice in the engine (0.3.267, see LiveVoice.h). Included in Engine.cpp, inside namespace tk.

// What was sung since the last block: it is played like a key of a keyboard (a preview voice on the track), and the window hears where the song was. The lock is held.
void Engine::playVoice()
{
    VoiceCmd c;
    while (voiceIn.pop (c))
    {
        VoiceMark m; m.e = c.e; m.track = c.track; m.inst = c.inst; m.rate = sr;
        m.playing = playing.load() && ! isLive(); m.loop = loopPattern.load();
        m.order = pubOrder.load(); m.rowSamples = juce::jmax (1.0, samplesPerRow());
        m.row = (double) pubRow.load() + juce::jlimit (0.0, 1.0, 1.0 - samplesToRow / m.rowSamples);
        m.played = (double) playedSamples.load(); m.clock = (double) voiceClock;
        m.back = (double) c.e.behind + (double) voiceLate.load() + (m.playing ? (double) pdcMaxLat.load() : 0.0);
        const bool there = c.track >= 0 && c.track < song.numTracks && c.inst >= 0 && c.inst < (int) song.instruments.size() && c.e.note >= 0 && c.e.note < 120;
        switch (c.e.kind)
        {
            case VoiceEvent::On:
                endVoice();
                if (! there) break;
                if (c.inst != voiceInst && voiceWheel != 8192) { voiceTo = 0.0f; wheelForVoice(); voiceWheel = 8192; }   // (the plug-in of before goes back to the middle)
                voiceTrack = voiceLast = c.track; voiceNote = c.e.note; voiceInst = c.inst; voiceId = c.e.id;
                voiceBend = c.e.from; voiceTo = c.e.bend; voiceAmp = voiceAmpTo = c.e.amp;
                voiceLeft = voiceBend != voiceTo ? juce::jmax (1, (int) (c.e.glide * sr)) : 0;
                wheelForVoice();                                                  // (a plug-in: the wheel stands right before the note comes)
                previewOffLocked (voiceTrack, voiceNote);
                startVoice (voiceTrack, voiceInst, voiceNote, c.e.vel, 0, 0, true);
                bendVoice();
                break;
            case VoiceEvent::Bend:
                if (voiceTrack < 0 || c.e.id != voiceId) break;
                voiceTo = c.e.bend; voiceAmpTo = c.e.amp; voiceLeft = juce::jmax (1, (int) (c.e.glide * sr));
                break;
            case VoiceEvent::Off: if (c.e.id == voiceId) endVoice(); break;
            case VoiceEvent::Silence: endVoice(); voiceTo = 0.0f; wheelForVoice(); for (int& t : voiceDrum) { if (t >= 0) previewOffLocked (t, 60); t = -1; } break;
            case VoiceEvent::Hit:
            {
                if (c.track < 0 || c.track >= song.numTracks || c.inst < 0 || c.inst >= (int) song.instruments.size()) break;
                previewOffLocked (c.track, 60);
                startVoice (c.track, c.inst, 60, c.e.vel, 0, 0, true);
                voiceDrum[juce::jlimit (0, 2, c.e.note)] = c.track;
                break;
            }
        }
        voiceOut.push (m);
    }
    if (voiceLeft > 0) wheelForVoice();
}

// The glide, between the pieces of a block
void Engine::moveVoice (int n)
{
    if (voiceLeft <= 0) return;
    const float k = juce::jmin (1.0f, (float) n / (float) voiceLeft);
    voiceBend += (voiceTo - voiceBend) * k; voiceAmp += (voiceAmpTo - voiceAmp) * k;
    voiceLeft = juce::jmax (0, voiceLeft - n);
    if (voiceLeft == 0) { voiceBend = voiceTo; voiceAmp = voiceAmpTo; }
    bendVoice();
}

void Engine::bendVoice()
{
    const double mul = voiceBend == 0.0f ? 1.0 : std::exp2 ((double) voiceBend / 12.0);
    for (auto& v : voices) if (v.active && v.preview && v.gate && v.track == voiceTrack && v.note == voiceNote) { v.mpeBend = mul; v.mpeAmp = voiceAmp; }
}

// A plug-in bends with the pitch wheel, over the two semitones that plug-ins start with
void Engine::wheelForVoice()
{
    if (voiceInst < 0 || voiceInst >= kMaxInstruments || instPlugin[voiceInst] == nullptr) return;
    const int chan = (song.leaderOf (juce::jlimit (0, juce::jmax (0, song.numTracks - 1), voiceLast)) % 16) + 1;
    const int v = juce::jlimit (0, 16383, 8192 + (int) std::lround (8191.0 * juce::jlimit (-1.0, 1.0, (double) voiceTo / 2.0)));
    if (v == voiceWheel) return;
    voiceWheel = v; instMidi[(size_t) voiceInst].addEvent (juce::MidiMessage::pitchWheel (chan, v), 0);
}

void Engine::endVoice()
{
    if (voiceTrack < 0) return;
    previewOffLocked (voiceTrack, voiceNote);
    voiceTrack = -1; voiceLeft = 0; voiceBend = 0.0f;                             // (the wheel stays: the end of the note still sounds)
}
