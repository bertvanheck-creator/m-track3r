## M-Track3r 0.3.266

Arranging, recording and playing with your hands: the lane view, the tracks, MIDI controllers, audio clips and recording all got a big step further.

### Lane view
- **Select several blocks** with a drag, Shift + click, Ctrl + click or Ctrl+A, and move, copy, delete, nudge or duplicate them together.
- **Double-click an audio clip** to edit its sound in the sample editor, while the song plays on. Double-click the instrument of a track to open its editor.
- **Drag sounds** from the sample browser or the sample library straight onto a lane.
- While the song plays, a click on a block only selects it. Click the ruler to let the song go on from there.

### Tracks
- **Move, insert, duplicate and delete tracks.** Notes, clips, automation, effects, sends and everything that points at the track go along, and one Ctrl+Z takes it back. Drag the head of a track in the lane view, or use Ctrl+Alt+Left / Right, Ctrl+Alt+Insert and Ctrl+Alt+D.

### MIDI keyboards and controllers
- **Sustain pedal and modulation wheel** work, live and while recording. The wheel gives vibrato, or whatever you set for it in the modulation matrix.
- **MIDI learn:** right-click a fader, pan, mute, solo, send or a dial of an effect or synth and move a knob on your controller. Controls of plug-ins, Play and record can be learned in **Window > MIDI controllers...**
- In edit mode, the movements are recorded as automation.

### Audio clips
- **Clips can follow the tempo** of the song, stretched (with settings for drums and for voices) or faster and slower like a record. The tempo of a loop is found for you, or you type it.
- **Crossfades** between two clips, from 10 ms to 4 s.
- **Takes:** a clip keeps all the takes you recorded. Choose another one at any time, also for a part of the clip.

### Recording
- **Count-in** of 1, 2 or 4 bars.
- **Repeat the pattern:** every round becomes a take, and you choose the best one afterwards.
- **Hear yourself** while you record, with its own level. It is off every time the window opens; use headphones.

### Also new
- **File > Open recent** with your last twelve songs.
- **Help > Check for a new version...** and, if you switch it on, a weekly check. It only asks GitHub for the newest version number: nothing about you or your songs is sent, and nothing is downloaded by itself.
- The manual has new chapters and pictures for all of this.

### Fixed
- Undo could miss a fader that was moved just before another change, or take the two back in the wrong order.

### Your songs
- Your existing songs sound exactly as before. What changes the sound is only used where you switch it on.
- Songs that use takes, crossfades or clips that follow the tempo need 0.3.266 or newer.

### Install
- **Windows:** run `M-Track3r-0.3.266-Setup.exe`. Your settings and songs carry over. Windows may show "Unknown publisher" because the installer isn't code-signed yet: click **More info → Run anyway**.
- **Linux (experimental):** unpack `M-Track3r-0.3.266-linux-x64.tar.xz` and run `./M-Track3r`, or `./install.sh` for a menu entry.
- **macOS (untested):** unpack `M-Track3r-0.3.266-macos-source.tar.gz` on a Mac and run `bash mac/build_mac.sh`, which builds the program there.
