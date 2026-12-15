## M-Track3r 0.3.269

Your computer keyboard gets aftertouch. If it is a Keychron K10 HE, the note keys now feel how deep you push them.

### Key pressure
- **Pressure for every note on its own**, from the Hall-effect switches of a Keychron K10 HE (ISO). Push a key deeper while the note sounds, and it gets louder or its filter opens.
- **After the strike** leaves ordinary playing alone: pressure starts only when you let a held key up a little and push it down again. **Depth of the key** follows the key from the first moment, for swells.
- **Where it begins and how it grows** are yours to set, with a live meter that shows the key under your finger.
- **Plug-ins and MIDI hardware** get channel aftertouch, or polyphonic aftertouch with a value for each note.
- **Recorded into the pattern** as an automation curve per note, also for chords, so you can redraw it later.

### Velocity from the keyboard
- **How fast a key goes down** can set how loud the note is. Switch on **Record velocity into the volume column** (Config > MIDI) to keep it in the notes you record. Soft, ordinary and hard come out apart, though coarser than on a piano keyboard. A separate switch; with it on, a note starts about 5 ms later (a very slow one up to 14 ms).

### How to switch it on
- **Config > Key pressure.** Everything is off until you do.
- Switch **Rapid Trigger** off for the note keys in the Keychron software. With it on, a key that comes up a little ends its note.

### Your songs
- Nothing changes in the sound of songs you already have.

### Good to know
- Works with the Keychron K10 HE (ISO), on its USB cable, on Windows. Not over Bluetooth or the wireless receiver, and not with other Hall-effect keyboards.
- M-Track3r only reads the keyboard and never changes its settings.
- The choice between volume and filter is shared with MPE controllers.

### Install
- **Windows:** run `M-Track3r-0.3.269-Setup.exe`. Your settings and songs carry over. Windows may show "Unknown publisher" because the installer isn't code-signed yet: click **More info → Run anyway**.
- **Linux (experimental):** unpack `M-Track3r-0.3.269-linux-x64.tar.xz` and run `./M-Track3r`, or `./install.sh` for a menu entry. Key pressure is not in the Linux version yet.
- **macOS (untested):** unpack `M-Track3r-0.3.269-macos-source.tar.gz` on a Mac and run `bash mac/build_mac.sh`, which builds the program there. Key pressure is not in the Mac version yet.
