## M-Track3r 0.3.262

A security update. Please update, especially if you open songs or SoundFonts that other people send you.

### Fixes
- **Plug-ins named in a song file.** Before this version, a song file could name any DLL as one of its plug-ins, also one on another computer of the network, and M-Track3r would load and run it when the song was opened. Now a plug-in path from a song is only used when it is a plug-in from your own plug-in list (the ones the plug-in scan found on this computer). Any other plug-in is matched by its identity to one you have installed, or it stays a silent placeholder, as before for plug-ins you don't have.
- **Samples on other computers.** A song, MadTracker module or SFZ file could point to a sample on another computer of the network. Just looking at such a path makes Windows log in to that computer with your account. Network paths are now only used when they are on the same server as the file you opened, so a song kept on your NAS with its samples next to it still works. M-Track3r tells you when a song's samples were not opened because of this.
- **Co-op.** A co-op partner can no longer make your computer open a SoundFont or SFZ file by its path. A multisample now travels as its audio, like other samples already did.
- **Damaged files.** Damaged values in a song file (loop points, slices, sample rate, notes, instruments, effect settings) are brought back into their normal range. The sampler can no longer read outside its sample. A damaged SoundFont is refused instead of closing the program.

### Install
- **Windows:** run `M-Track3r-0.3.262-Setup.exe`. Your settings and songs carry over. Windows may show "Unknown publisher" because the installer isn't code-signed yet: click **More info → Run anyway**.
- **Linux (experimental):** unpack `M-Track3r-0.3.262-linux-x64.tar.xz` and run `./M-Track3r`, or `./install.sh` for a menu entry.
