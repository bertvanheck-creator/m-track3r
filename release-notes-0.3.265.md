## M-Track3r 0.3.265

CLAP plug-ins. M-Track3r now runs them next to VST2 and VST3.

### What's new
- **CLAP instruments and effects.** They work like your other plug-ins: their own window, automation of every setting, sounds saved with the song, side chain and extra outputs.
- **Found by themselves.** The usual CLAP folders are filled in already. Choose **Instrument > Scan for new plug-ins** once and they appear in the plug-in list, marked [CLAP]. Other folders can be added in **Config > General > CLAP folders**.

### Fixed
- Scanning for plug-ins with no VST folders filled in no longer empties your plug-in list. The plug-ins found earlier stay in it.

### Good to know
- If you have the same plug-in as VST3 and as CLAP, you see both. Your songs keep using the one they were made with.
- CLAP plug-ins that only make notes, such as some arpeggiators, are left out of the list.
- On Linux and macOS a CLAP plug-in shows a list of its settings instead of its own window.

### Your songs
- Nothing changes in your existing songs. A song with a CLAP plug-in needs 0.3.265 or newer.

### Install
- **Windows:** run `M-Track3r-0.3.265-Setup.exe`. Your settings and songs carry over. Windows may show "Unknown publisher" because the installer isn't code-signed yet: click **More info → Run anyway**.
- **Linux (experimental):** unpack `M-Track3r-0.3.265-linux-x64.tar.xz` and run `./M-Track3r`, or `./install.sh` for a menu entry.
- **macOS (untested):** unpack `M-Track3r-0.3.265-macos-source.tar.gz` on a Mac and run `bash mac/build_mac.sh`, which builds the program there.
