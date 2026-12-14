## M-Track3r 0.3.264

A big one: a cleaner sound you switch on per song, recordings and sound files on the tracks themselves, time signatures, side chains, and an undo that works everywhere.

### What's new

**Sound (the HQ switch)**
- **HQ** beside the song title turns the new sound on. New songs and the demos have it on. Your existing songs open with it off and play exactly as before; switch it on when you want it.
  - Samples play in stereo and stay clean at every pitch.
  - Drives, the filter drive and Distort no longer add false tones on high notes.
  - The Reverb is denser, with a pre-delay. Filter and Delay glide instead of stepping.
  - Effects that look ahead, and plug-ins in the FX racks, are lined up with the rest of the song.
  - A true-peak limiter guards the output and leaves everything below its ceiling alone. Soft or hard clipping can be chosen in **Config > Audio**.
- HQ needs two to three times the processor power. If a busy song starts to crackle, switch it off or freeze a few tracks.

**Audio on the tracks**
- **Audio clips.** Drop a sound file on a lane, or record straight onto a track while the song plays. Move, copy, trim, fade, split and normalize clips in the Lane view. They are saved inside the song.

**Songs and mixing**
- **Time signatures:** 3/4, 7/8 or anything else. The grids, metronome, MIDI and synced plug-ins follow. A MIDI file imported into a new song brings its own.
- **Side chain** on the Compressor, the Gate, and plug-in effects that have a side-chain input.
- **Extra plug-in outputs:** a drum sampler with several outputs can play each one into its own track.
- **More in the effects:** Filter has a Clean, Ladder or OTA model with drive. Delay has tone and low cut. Compress has knee and mix. The Convolver plays your own impulse responses.
- **Undo everywhere:** Ctrl+Z takes back the latest change, in whichever view you made it. A plug-in effect you removed comes back with its sound.

**Interface**
- **Quick strip** in the synth: cutoff, resonance and envelope on every page.
- **Fold away** the top panels for more room (Ctrl+Alt+F12).
- Small text is larger and easier to read, and tracks have the same number in every window.
- Controls now have names for screen readers.

### Fixes
- Closing the program with the Configuration window open could crash it.
- The CPU display showed −1 % before the first reading.

### Your songs
- Songs from older versions sound the same as in 0.3.263 until you switch HQ on.
- A song that uses the new features does not play them in older versions, so keep a copy if you go back.
- In a co-op session, everyone should use 0.3.264.

### Install
- **Windows:** run `M-Track3r-0.3.264-Setup.exe`. Your settings and songs carry over. Windows may show "Unknown publisher" because the installer isn't code-signed yet: click **More info → Run anyway**.
- **Linux (experimental):** unpack `M-Track3r-0.3.264-linux-x64.tar.xz` and run `./M-Track3r`, or `./install.sh` for a menu entry.
- **macOS (untested):** unpack `M-Track3r-0.3.264-macos-source.tar.gz` on a Mac and run `bash mac/build_mac.sh`, which builds the program there.
