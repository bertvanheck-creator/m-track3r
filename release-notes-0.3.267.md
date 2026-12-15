## M-Track3r 0.3.267

Cross over between two arrangements, play a synth with your voice, and open the modules of the classic trackers.

### Two decks in one song
- **A second arrangement.** Build the breakdown in deck A and the drop in deck B, and cross over while the song plays. Nothing is faded in volume: the notes themselves turn from the one into the other, in time and in tune.
- **A crossfader** in the song map and in the live performance grid, with a transition at once or over a number of bars. Hold it halfway and you have a mixture that stays the same every round.
- Patterns of different lengths are stretched to each other, or keep their beat.

### Play with your voice
- **Hum, sing or whistle and an instrument plays along**, live: a synth, a sampler or a plug-in. Exact notes in tune with the song, or with your own slides and vibrato.
- **Beatbox** and a kick, a snare and a hi-hat answer on their own tracks.
- **Record into the pattern** while it repeats. The delay of your sound card is taken off.
- Find it under **Pattern > Play with your voice...** Use headphones.

### Classic modules
- **Open `.mod`, `.xm` and `.it` files** (ProTracker, FastTracker 2 and Impulse Tracker), with their patterns, samples, loops, envelopes and effects, ready to change.
- The commands of Impulse Tracker are translated, its filter becomes automation, and notes that ring on get their own columns.
- **An import report** says what could not come along as it was, and where.
- **Module > The effect column of this song works as in** chooses the rules of the old trackers or those of M-Track3r.

### Also new
- The sampler has its own **pan** and **vibrato** on the Envelope screen.
- The manual has new chapters and pictures for all of this.

### Your songs
- Your existing songs sound exactly as before.
- Deck B, the new sampler settings and opened modules need 0.3.267 or newer.

### Good to know
- A pitch is only recognised after the voice has begun: count on about 30 to 45 ms, plus the delay of your sound card. A small buffer or ASIO helps.
- Exports, stems and videos are made of deck A.

### Install
- **Windows:** run `M-Track3r-0.3.267-Setup.exe`. Your settings and songs carry over. Windows may show "Unknown publisher" because the installer isn't code-signed yet: click **More info → Run anyway**.
- **Linux (experimental):** unpack `M-Track3r-0.3.267-linux-x64.tar.xz` and run `./M-Track3r`, or `./install.sh` for a menu entry.
- **macOS (untested):** unpack `M-Track3r-0.3.267-macos-source.tar.gz` on a Mac and run `bash mac/build_mac.sh`, which builds the program there.
