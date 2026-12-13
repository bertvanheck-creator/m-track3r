## M-Track3r 0.3.261

This release covers everything since 0.3.258.

### New: every visual scene has four settings of its own
Each of the 44 scenes of the Visual synth now has **four settings that belong to that scene**, such as Horizon, Sun size, Road speed and Mountains on the synthwave road, or Bolt width on the lightning scene.

- **Where:** they sit right under the scene picker in the rack, for Scene A and for Scenes B and C. Their names change with the scene you pick.
- **Drag on the preview** to play with them: left/right moves the first setting, up/down the second. Hold **Shift** for the third and fourth.
- **Modulate and automate them** like any other visual setting: with routes from tracks, LFOs, macros and song lanes. Menus show them by name, for example "Scene A: Bend".
- **The middle position is the scene exactly as before**, so your existing looks don't change. Picking another scene resets its four settings to the middle.
- **Random and Mutate** now sometimes turn these settings too, for more varied looks.

### New: Spectral effect
A new effect that splits a sound into its **fundamental, harmonics and noise**, so you can shape each part on its own.

- Follows the pitch automatically, or from a set note, or from the MIDI notes on the track.
- Odd/even harmonic balance and tilt, separate dynamics for each part, and a generator that adds a sub or extra partials.
- Monitor buttons let you hear only what the effect adds or takes away. It also works in mid/side.
- Drag the lines in its display to set it up.

### New demo song: "Bitcrushed Victory"
**File → Load demo: Bitcrushed Victory**: a chiptune anthem at 150 BPM, about 2.5 minutes, made only with the built-in instruments.

- It comes with its own **Visual synth show**, which tells a story from a console booting up, through a neon arcade, fireworks and a storm, to a "game over" screen.
- Every track moves something in the picture, and the look changes with each section of the song.

### Install
- **Windows:** run `M-Track3r-0.3.261-Setup.exe`. Your settings and songs carry over. Windows may show "Unknown publisher" because the installer isn't code-signed yet: click **More info → Run anyway**.
- **Linux (experimental):** unpack `M-Track3r-0.3.261-linux-x64.tar.xz` and run `./M-Track3r`, or `./install.sh` for a menu entry.
  - Needs glibc 2.30 or newer (Ubuntu 20.04 or later).
  - Not available on Linux yet: webcam input, VST2 plug-ins and Steam co-op.
  - The Linux version has not been tested on a real Linux machine yet, so feedback is very welcome.
- **macOS (experimental, build it yourself):** unpack `M-Track3r-0.3.261-macos-source.tar.gz` on a Mac and run `bash mac/build_mac.sh`.
  - You need the Xcode command line tools (`xcode-select --install`) and CMake (`brew install cmake`).
  - The script builds `M-Track3r.app` and a `.dmg` that runs on Apple silicon and Intel Macs with macOS 11 or later.
  - The app isn't signed with an Apple certificate: open it the first time with **right-click → Open**.
  - Not available on macOS yet: webcam input, VST2 plug-ins and Steam co-op. For MP3 and video export, install `brew install lame ffmpeg`.
  - The Mac version has not been built or tested on a Mac yet.
