## M-Track3r 0.3.263

Better synth filters. Every synth engine now runs its filters through models of analog circuits.

### What's new
- **Ladder low-pass.** The 24 dB low-pass of every engine is now a transistor ladder. Each of its four stages bends like the transistors in the hardware, and the feedback around them is solved exactly. In practice:
  - the resonance rises cleanly and stays in tune at any cutoff;
  - the bass thins a little as the resonance goes up;
  - a loud signal or a tall resonance peak rounds off smoothly instead of clipping.
- **It sings.** At the top of the resonance knob, the ladder of the Analog engine now oscillates by itself and plays a tone at the cutoff. The other engines stop just short of that.
- **State-variable filters.** The 12 dB filters (low-pass, high-pass, band-pass, notch, peak, morph) and filter 2 now saturate like the circuits they model. At normal levels they sound as before. Pushed hard, they get warmer and their peaks round off.
- **Filter Drive drives the filter.** The Drive knob of the filter now pushes the filter circuit itself, not only the signal going into it. Turn it up for a thicker, more compressed resonance.

### Fixes
- **Analog engine, band-pass:** at a high resonance the band-pass lost almost all its level (down to −25 dB). It now keeps its peak.
- **Analog engine, notch:** the notch stopped notching once the resonance was turned up. It now notches at every resonance.
- **Analog engine, low-pass:** a resonant low-pass no longer flattens its own resonance peak.
- **AN1x import:** very loud imported sounds could come out a few dB too loud. Their level is now measured again until it is right.

### Your sounds
- The factory presets were measured again, so they stay at their usual loudness.
- Presets of the Analog engine sound fuller, especially with resonance.
- Most presets of the other engines sound almost the same, with more character when the filter is pushed.
- Your own songs and saved presets keep their settings. Sounds with a lot of resonance may come out a little louder or quieter than before.

### Install
- **Windows:** run `M-Track3r-0.3.263-Setup.exe`. Your settings and songs carry over. Windows may show "Unknown publisher" because the installer isn't code-signed yet: click **More info → Run anyway**.
- **Linux (experimental):** unpack `M-Track3r-0.3.263-linux-x64.tar.xz` and run `./M-Track3r`, or `./install.sh` for a menu entry.
