## M-Track3r 0.3.271

A drum synth: a whole drum kit in one instrument, where every hit is computed when it sounds. No samples.

### New
- **Drum synth.** Use **Instrument > New drum synth instrument**, or choose **Drum Kit** in the model box of a synth. Twelve pads, one for every note of the octave in the General MIDI order: C kick, D snare, F# closed hat, A# open hat, and so on, the same in every octave.
- **Four parts per pad, then one shaping chain.**
  - **Tone:** an oscillator with a pitch drop, punch, FM and shape, or the ringing modes of a drum skin, a bar or a bell.
  - **Noise:** four colours through a sweeping filter, with bursts for claps.
  - **Metal:** six square oscillators at 808 hi-hat ratios, or cowbell, bell and cluster ratios, with ring modulation.
  - **Click:** five kinds of attack.
  - **Shape:** transient shaper, four kinds of drive, bit crush, 3-band EQ, high-pass and low-pass.
- **Playing.** Choke groups (a closed hat stops the open hat). Hits ring out through a note off, or are stopped by it if you choose. Each pad can overlap itself or stop its last hit. Velocity can change level, tone, pitch and decay. A small random change per hit keeps repeated hits alive.
- **69 sounds and 11 kits:** 808, 909, Minimal Techno, Industrial, Electro, Lo-Fi, Trap, Acoustic, Percussion, Hard and FX.
  - **Dice** makes a new sound of a kind, or a whole new kit. **Mutate** changes a sound a little.
  - Sounds from the list, the dice and mutate all come out at about the same loudness for their kind.
- **Melodic mode:** every note plays one pad at the pitch of the note. Use it for an 808 bass line, tuned toms or a bell melody.
- **The drum page.**
  - Pads that light up while they sound.
  - A round screen in the middle shows the start of the hit as a wave. Click it to play the pad, and drag the dot on its ring to set the decay.
  - The settings of the chosen pad in six tabs, on cards in two columns. Every dial shows its value inside it. The Pitch Envelope card draws how the pitch falls.
  - Source Mix, the levels of the four parts, is always at hand.
  - Copy, paste, swap and rename pads.
  - Export and import a kit as a `.m3kit` file.
  - Every change is one step of Undo. The kit is saved with the song.

### Your songs
- Nothing changes in the sound of songs you already have.

### Install
- **Windows:** run `M-Track3r-0.3.271-Setup.exe`. Your settings and songs carry over. Windows may show "Unknown publisher" because the installer isn't code-signed yet: click **More info → Run anyway**.
- **Linux (experimental):** unpack `M-Track3r-0.3.271-linux-x64.tar.xz` and run `./M-Track3r`, or `./install.sh` for a menu entry.
- **macOS (untested):** unpack `M-Track3r-0.3.271-macos-source.tar.gz` on a Mac and run `bash mac/build_mac.sh`, which builds the program there.
