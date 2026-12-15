## M-Track3r 0.3.273

This release covers everything since 0.3.261.

### Highlights
- **A drum synth**: a whole drum kit in one instrument, computed when it sounds, no samples.
- **Two decks** to cross over between two arrangements, and **play a synth with your voice**.
- **Audio on the tracks**: clips, recording with takes and a count-in, and an **HQ** sound switch per song.
- **Arranging and MIDI**: multi-select in the lane view, move/insert/duplicate tracks, MIDI learn, sustain pedal and mod wheel.
- **More formats**: CLAP plug-ins, and `.mod`, `.xm` and `.it` modules.
- **Better synth filters**, modelled on analog circuits.
- **Visual synth**: 35 layer blends and a Morph block.
- **Key pressure** from a Keychron K10 HE.
- **A security update** (0.3.262): please update if you open songs or SoundFonts that other people send you.

### Drum synth (0.3.271)
Use **Instrument > New drum synth instrument**, or choose **Drum Kit** in the model box of a synth.
- **Twelve pads**, one for every note of the octave in the General MIDI order (C kick, D snare, F# closed hat, A# open hat, and so on).
- **Four parts per pad, then one shaping chain:** Tone (pitch drop, punch, FM, or the modes of a skin, bar or bell), Noise (four colours, filter sweep, clap bursts), Metal (six square oscillators at 808 hi-hat, cowbell, bell or cluster ratios, ring modulation), Click (five attacks), then Shape (transient shaper, four drives, bit crush, 3-band EQ, high-pass, low-pass).
- **Playing:** choke groups (closed hat stops open hat), note off rings out or stops, pads can overlap or retrigger, velocity can change level, tone, pitch and decay, and a little random change per hit keeps repeats alive.
- **69 sounds and 11 kits:** 808, 909, Minimal Techno, Industrial, Electro, Lo-Fi, Trap, Acoustic, Percussion, Hard and FX. **Dice** makes a new sound or a whole kit, **Mutate** changes a sound a little.
- **Melodic mode:** every note plays one pad at the pitch of the note, for 808 bass lines, tuned toms or bell melodies.
- **The page:** pads that light up, a round screen showing the start of the hit (drag the dot to set the decay), six tabs of settings, copy/paste/swap/rename pads, export and import a kit as `.m3kit`. Every change is one Undo step.

### Two decks and your voice (0.3.267)
- **A second arrangement.** Build the breakdown in deck A and the drop in deck B and cross over while the song plays. The notes themselves turn from one into the other, in time and in tune. A **crossfader** sits in the song map and the live performance grid, with an instant or timed transition.
- **Play with your voice** (Pattern > Play with your voice...): hum, sing or whistle and a synth, sampler or plug-in follows, live. Beatbox drives a kick, snare and hi-hat. You can record into the pattern while it repeats; the delay of your sound card is taken off. Use headphones.
- **Classic modules:** open `.mod`, `.xm` and `.it` files with patterns, samples, loops, envelopes and effects, plus an import report that says what could not come along as it was.
- The sampler has its own **pan** and **vibrato** on the Envelope screen.

### Audio, recording and the HQ sound (0.3.264, 0.3.266)
- **HQ** beside the song title turns on a cleaner sound for that song: stereo samples that stay clean at every pitch, drives without false tones, a denser reverb with pre-delay, gliding filters and delays, lined-up look-ahead effects, and a true-peak limiter. It needs two to three times the processor power. Existing songs open with HQ off and sound as before.
- **Audio clips:** drop a sound file on a lane or record straight onto a track. Move, copy, trim, fade, split and normalize in the lane view. Clips can follow the song tempo (stretched or like a record), crossfade between clips, and keep every recorded take.
- **Recording:** count-in of 1, 2 or 4 bars, repeat the pattern so every round becomes a take, and "Hear yourself" with its own level.
- **Time signatures** such as 3/4 and 7/8 for grids, metronome, MIDI and synced plug-ins.
- **Side chain** on Compressor, Gate and plug-in effects, and **extra plug-in outputs** into their own tracks.
- **Effects:** the Filter has a Clean, Ladder or OTA model with drive, the Delay has tone and low cut, the Compressor has knee and mix, and the Convolver plays your own impulse responses.
- **Undo everywhere:** Ctrl+Z takes back the latest change in whichever view you made it.

### Arranging and MIDI (0.3.266)
- **Lane view:** select several blocks (drag, Shift or Ctrl click, Ctrl+A) and move, copy, delete, nudge or duplicate them together. Double-click an audio clip to edit it while the song plays, and drag sounds from the sample browser straight onto a lane.
- **Tracks:** move, insert, duplicate and delete them, with notes, clips, automation, effects and sends going along, and one Ctrl+Z to take it back.
- **MIDI keyboards and controllers:** sustain pedal and modulation wheel, and **MIDI learn** (right-click a fader, pan, mute, solo, send or a dial and move a knob), including automation recording in edit mode.
- **File > Open recent** with your last twelve songs, and **Help > Check for a new version...** (a weekly check you can switch on; it only asks GitHub for the newest version number).

### CLAP plug-ins (0.3.265)
CLAP instruments and effects run next to VST2 and VST3, with their own window, automation of every setting, side chain and extra outputs. Choose **Instrument > Scan for new plug-ins** once; they show as [CLAP]. A fix keeps your plug-in list when you scan with no VST folders filled in.

### Better synth filters (0.3.263)
Every engine now runs its filters through models of analog circuits: a transistor-ladder 24 dB low-pass (clean resonance that stays in tune, smooth rounding of loud peaks, self-oscillation on the Analog engine), saturating 12 dB state-variable filters, and a Filter Drive that pushes the filter itself. Fixed: the Analog engine's band-pass lost level at high resonance, its notch stopped notching, and its resonant low-pass flattened its own peak. Factory presets were re-measured to keep their loudness; your own sounds keep their settings.

### Visual synth (0.3.261, 0.3.268)
- **Four settings for every scene** (44 scenes), under the scene picker. Drag on the preview to play with them, modulate and automate them, and Random/Mutate turn them too.
- **35 layer blends instead of 5**, in groups: light, colour, bending and morphing, plus a palette per layer.
- **A Morph block:** pick any scene or preset and drag the slider or let it go over 1, 4 or 16 bars. **Keep this mix** makes what you see the current scene.
- **Reset** gives the scene as it was made, upright and in the middle, and **Undo** goes back up to 40 looks.

### Also new
- **Spectral effect** (0.3.261): splits a sound into fundamental, harmonics and noise so you can shape each on its own.
- **Demo song "Bitcrushed Victory"** (0.3.261): a chiptune anthem with its own visual show.
- **Key pressure** (0.3.269, Windows): pressure per note from a Keychron K10 HE (ISO) on USB, plus keyboard velocity recorded into the volume column. Everything is off until you switch it on in Config > Key pressure.
- **Interface:** a quick strip in the synth (cutoff, resonance, envelope), fold-away top panels (Ctrl+Alt+F12), larger small text, and names on controls for screen readers.

### Security (0.3.262)
- A song can no longer make the program load a plug-in or a sample from any path or other computer of the network; only plug-ins from your own scan, and network samples only from the same server as the opened file.
- A co-op partner can no longer make your computer open a SoundFont or SFZ file by its path.
- Damaged values in song files are brought back into range, and a damaged SoundFont is refused instead of closing the program.

### Fixes
- Undo could miss a fader that was moved just before another change.
- Closing the program with the Configuration window open could crash it.
- The CPU display showed −1 % before the first reading.
- The MIX / RING / SYNC choices of oscillator 2 are readable again, and the pictures of the LFO waves Saw down and Smooth random are no longer swapped.
- AN1x import: very loud imported sounds are measured again until their level is right.

### Your songs
- Existing songs sound as before. What changes the sound is only used where you switch it on (HQ, new effect models, new blends).
- A song that uses decks, takes, crossfades, tempo-following clips, new sampler settings, a new layer blend or a CLAP plug-in needs the version that introduced it or newer. In a co-op session, everyone should use the same version.
- This version does not contain the AI bridge that 0.3.272 had.

### Install
- **Windows:** run `M-Track3r-0.3.273-Setup.exe`. Your settings and songs carry over. Windows may show "Unknown publisher" because the installer isn't code-signed yet: click **More info → Run anyway**.
- **Linux (experimental):** unpack `M-Track3r-0.3.273-linux-x64.tar.xz` and run `./M-Track3r`, or `./install.sh` for a menu entry. Needs glibc 2.30 or newer. Not available on Linux yet: webcam input, VST2 plug-ins, Steam co-op and key pressure. It has not been tested on a real Linux machine.
- **macOS (untested, build it yourself):** unpack `M-Track3r-0.3.273-macos-source.tar.gz` on a Mac and run `bash mac/build_mac.sh`. You need the Xcode command line tools and CMake. The app isn't signed: open it the first time with **right-click → Open**. It has not been built or tested on a Mac.
