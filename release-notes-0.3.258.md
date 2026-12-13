## M-Track3r 0.3.258

### New: modulate any synth setting
Every setting of the built-in synth that you can automate can now also be **modulated**: LFOs, envelopes, velocity, key, random and macros can move it.

- **Right-click any knob or slider → "Modulate with"** and pick a source. Click a ticked source again to remove it.
- **Works on every engine.** That includes the **VA Synth**, which can now use its own LFO 1 and LFO 2 on any of its settings, even with the LFO's own depth at 0. It also works on every layer of a stack.
- **The MOD page:** its destination list now contains every setting, not just the fixed set from before.
- **How it moves:** the modulation swings around the value of the knob, and the knob keeps its value. A purple range bar and a label such as "LFO 1 +60%" show what moves it.
- **Automation still works:** automation and modulation can be used on the same setting at once.

### Fixes
- Modulation shown on the VA Synth page used to do nothing (that engine ignored the modulation matrix). It works now.

### Install
- **Windows:** run `M-Track3r-0.3.258-Setup.exe`. Your settings and songs carry over. Windows may show "Unknown publisher" because the installer isn't code-signed yet: click **More info → Run anyway**.
- **Linux (experimental):** unpack `M-Track3r-0.3.258-linux-x64.tar.xz` and run `./M-Track3r`, or `./install.sh` for a menu entry.
  - Needs glibc 2.30 or newer (Ubuntu 20.04 or later).
  - Not available on Linux yet: webcam input, VST2 plug-ins and Steam co-op.
  - The Linux version has not been tested on a real Linux machine yet, so feedback is very welcome.
