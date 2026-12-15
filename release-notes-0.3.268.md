## M-Track3r 0.3.268

Thirty new ways to put scenes on top of each other, a morph you can stop anywhere and keep, and a Reset that really resets.

### Layer blends
- **35 blends instead of 5** for the second and third scene of the visual synth, in groups: light, colour, bending and morphing.
- **The layer bends the picture:** Push, Glass, Relief, Outlines and Stencil use one scene to shape the other.
- **Ten morph blends:** Melt, Liquid, Dissolve, Bright first, Weave, Cells, Ripples, Swirl, Blocks and Pulse. The mix goes from the one scene to the other, and every point between is a picture of its own.
- **A palette per layer**, so two scenes can keep their own colours.

### Morph a scene into another
- **A new Morph block in the rack.** Pick any scene or preset, choose how it comes through, and drag the slider or let it go by itself over 1, 4 or 16 bars. Double-click a scene to go there in one bar.
- **Keep this mix** makes what you see the current scene, without a jump. Change it, save it as a preset, or morph on into a third scene.
- The morph on the Presets page works the same way.

### Reset, centre, undo
- **Reset** gives you the scene as it was made, upright and in the middle: all settings, layers, filters, macros and modulation back to normal, and nothing left of earlier turning, sliding or colour change.
- **Right-click Reset** to only centre the scene, or to go back to the start picture.
- **Undo** goes back to the look from before a Reset, preset, Random, Mutate or morph, up to 40 steps.
- A preset that does not turn or slide now always starts centred and in its own colours.

### Your songs
- Nothing changes in the sound. The five old blends look exactly as before.
- Songs that use a new blend or a layer palette need 0.3.268 or newer to look the same.

### Good to know
- Reset keeps the looks of the song parts and the automation curves, because they belong to the song. If curves still move the picture, the app tells you.
- A look has room for three scenes. When both sides of a morph have several layers, the faintest are left out on the way.

### Install
- **Windows:** run `M-Track3r-0.3.268-Setup.exe`. Your settings and songs carry over. Windows may show "Unknown publisher" because the installer isn't code-signed yet: click **More info → Run anyway**.
- **Linux (experimental):** unpack `M-Track3r-0.3.268-linux-x64.tar.xz` and run `./M-Track3r`, or `./install.sh` for a menu entry.
- **macOS (untested):** unpack `M-Track3r-0.3.268-macos-source.tar.gz` on a Mac and run `bash mac/build_mac.sh`, which builds the program there.
