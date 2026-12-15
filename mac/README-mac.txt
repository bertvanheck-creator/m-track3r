M-Track3r for macOS (test build)
================================

Install: drag M-Track3r.app onto Applications.

The app is not signed with an Apple developer certificate, so macOS stops it the first time.
Open it with right-click (or Ctrl-click) > Open > Open, or run this in Terminal:

    xattr -dr com.apple.quarantine /Applications/M-Track3r.app

Not in the Mac version: the webcam scene of the visual synth, VST2 plug-ins, Steam co-op and key pressure of a Hall-effect keyboard.
VST3 plug-ins are looked for in ~/Library/Audio/Plug-Ins/VST3 and /Library/Audio/Plug-Ins/VST3
(more folders in the options).

MP3 and video export use programs of the system:
    brew install lame ffmpeg
(M-Track3r looks in /opt/homebrew, /usr/local and /opt/local.)

Settings are kept in ~/Library/TrackerDAW.

This build has not been tested on a Mac yet.
