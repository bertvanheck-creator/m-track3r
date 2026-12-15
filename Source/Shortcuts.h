#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

namespace tk
{
// Every user-rebindable command lives here: id, group, label and its default key. Bindings persist to
// %APPDATA%/TrackerDAW/shortcuts.xml (only the ones that differ from the default).
// Keys that stay fixed on purpose (piano keys, hex digits, effect letters) are not listed.
struct ShortcutEntry
{
    juce::String id, group, label;
    juce::KeyPress def, key;
};

class Shortcuts
{
public:
    static Shortcuts& get()
    {
        static Shortcuts s;
        return s;
    }

    const std::vector<ShortcutEntry>& entries() const { return list; }

    // A plain printable binding such as '+' matches by typed character, whatever shift state the layout needs.
    static bool keyMatches (const juce::KeyPress& bound, const juce::KeyPress& k)
    {
        if (! bound.isValid()) return false;
        const auto bm = bound.getModifiers().getRawFlags() & juce::ModifierKeys::allKeyboardModifiers;
        const auto km = k.getModifiers().getRawFlags() & juce::ModifierKeys::allKeyboardModifiers;
        const int bc = bound.getKeyCode(), kc = k.getKeyCode();
        const bool bothLetters = bc < 256 && kc < 256;
        const bool sameCode = bc == kc || (bothLetters && juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) bc) == juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) kc));
        if (sameCode && bm == km) return true;
        if (bm == 0 && bound.getTextCharacter() >= 32 && bc >= 32 && bc < 256 && (km & ~juce::ModifierKeys::shiftModifier) == 0)
            return bound.getTextCharacter() == k.getTextCharacter();
        return false;
    }

    const ShortcutEntry* find (const juce::KeyPress& k) const
    {
        for (auto& e : list)
            if (keyMatches (e.key, k)) return &e;
        return nullptr;
    }

    const ShortcutEntry* byId (const juce::String& id) const
    {
        for (auto& e : list)
            if (e.id == id) return &e;
        return nullptr;
    }

    juce::String text (const juce::String& id) const
    {
        if (auto* e = byId (id)) return e->key.isValid() ? describe (e->key) : juce::String();
        return {};
    }

    // "ctrl + shift + cursor up" -> "Ctrl+Shift+Up"
    static juce::String describe (const juce::KeyPress& k)
    {
        juce::StringArray parts;
        auto rest = k.getTextDescription();
        for (;;)
        {
            const int i = rest.indexOf (" + ");
            if (i < 0) { parts.add (rest); break; }
            parts.add (rest.substring (0, i));
            rest = rest.substring (i + 3);
        }
        for (auto& p : parts)
        {
            if (p.startsWithChar ('#')) { p = juce::String::charToString ((juce::juce_wchar) p.substring (1).getHexValue32()); continue; }
            p = p.replace ("cursor ", "").replace ("spacebar", "space").replace ("escape", "esc");
            if (p.length() > 1) p = p.substring (0, 1).toUpperCase() + p.substring (1);
        }
        return parts.joinIntoString ("+");
    }

    // Gives `key` to `id`; any other command that held it loses it (returned so the UI can say so).
    juce::String assign (const juce::String& id, const juce::KeyPress& key)
    {
        juce::String stolenFrom;
        for (auto& e : list)
            if (e.id != id && key.isValid() && e.key == key) { e.key = juce::KeyPress(); stolenFrom = e.label; }
        if (auto* e = mut (id)) e->key = key;
        save();
        return stolenFrom;
    }

    void clear (const juce::String& id) { if (auto* e = mut (id)) { e->key = juce::KeyPress(); save(); } }

    void reset (const juce::String& id)
    {
        if (auto* e = mut (id))
        {
            for (auto& o : list) if (&o != e && e->def.isValid() && o.key == e->def) o.key = juce::KeyPress();
            e->key = e->def;
            save();
        }
    }

    void resetAll() { for (auto& e : list) e.key = e.def; save(); }

    static juce::File file()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("TrackerDAW").getChildFile ("shortcuts.xml");
    }

    void save() const
    {
        juce::XmlElement root ("Shortcuts");
        for (auto& e : list)
            if (! (e.key == e.def) || e.key.isValid() != e.def.isValid())
            {
                auto* x = root.createNewChildElement ("Key");
                x->setAttribute ("id", e.id);
                x->setAttribute ("key", e.key.isValid() ? e.key.getTextDescription() : juce::String());
            }
        file().getParentDirectory().createDirectory();
        root.writeTo (file());
    }

private:
    std::vector<ShortcutEntry> list;

    ShortcutEntry* mut (const juce::String& id)
    {
        for (auto& e : list)
            if (e.id == id) return &e;
        return nullptr;
    }

    void add (const juce::String& id, const juce::String& group, const juce::String& label, const juce::String& defKey = {})
    {
        ShortcutEntry e { id, group, label, {}, {} };
        if (defKey.isNotEmpty()) e.def = e.key = juce::KeyPress::createFromDescription (defKey);
        list.push_back (std::move (e));
    }

    Shortcuts()
    {
        add ("file.new", "File", "New song", "ctrl + N");
        add ("file.open", "File", "Open...", "ctrl + O");
        add ("file.save", "File", "Save", "ctrl + S");
        add ("file.saveas", "File", "Save as...", "ctrl + shift + S");
        add ("file.export", "File", "Export to WAV...", "ctrl + E");
        add ("file.quit", "File", "Quit", "ctrl + Q");

        add ("edit.undo", "Edit", "Undo", "ctrl + Z");
        add ("edit.redo", "Edit", "Redo", "ctrl + Y");
        add ("edit.cut", "Edit", "Cut", "ctrl + X");
        add ("edit.copy", "Edit", "Copy", "ctrl + C");
        add ("edit.paste", "Edit", "Paste", "ctrl + V");
        add ("edit.selectall", "Edit", "Select all", "ctrl + A");
        add ("edit.clear", "Edit", "Clear field / selection", "delete");
        add ("edit.clearcell", "Edit", "Clear whole cell", "shift + delete");
        add ("edit.clearvolfx", "Edit", "Clear volume + effect", "ctrl + delete");
        add ("edit.clearfx", "Edit", "Clear effect", "alt + delete");
        add ("edit.repeatlast", "Edit", "Repeat last note", "ctrl + cursor up");
        add ("edit.insertnote", "Edit", "Insert note (shift column down)", "insert");
        add ("edit.insertline", "Edit", "Insert line (all tracks)", "shift + insert");
        add ("edit.deletenote", "Edit", "Delete note above", "backspace");
        add ("edit.deleteline", "Edit", "Delete line above", "shift + backspace");
        add ("edit.keyoff", "Edit", "Key off (note field)", "`");
        add ("edit.keyoff2", "Edit", "Key off (alternate)", "<");
        add ("edit.keyoff3", "Edit", "Key off (alternate 2)", "1");
        add ("edit.toggle", "Edit", "Edit mode on / off", "spacebar");

        add ("play.song", "Playback", "Play song", "ctrl + return");
        add ("play.loop", "Playback", "Play / loop pattern", "return");
        add ("play.cursor", "Playback", "Play from cursor", "shift + return");
        add ("play.stop", "Playback", "Stop", "numpad 0");
        add ("play.stop2", "Playback", "Stop (alternate)", "F8");
        add ("play.toggle", "Playback", "Play / stop");
        add ("sound.toggle", "Playback", "Sound on / off", "ctrl + F12");

        add ("nav.up", "Cursor", "Row up", "cursor up");
        add ("nav.down", "Cursor", "Row down", "cursor down");
        add ("nav.left", "Cursor", "Field left", "cursor left");
        add ("nav.right", "Cursor", "Field right", "cursor right");
        add ("nav.pageup", "Cursor", "Up one beat", "page up");
        add ("nav.pagedown", "Cursor", "Down one beat", "page down");
        add ("nav.home", "Cursor", "First line", "home");
        add ("nav.end", "Cursor", "Last line", "end");
        add ("nav.nexttrack", "Cursor", "Next part of the track (note, instrument, volume, effect)", "tab");
        add ("nav.prevtrack", "Cursor", "Previous part of the track", "shift + tab");
        add ("nav.nextpos", "Cursor", "Next song position", "shift + cursor left");
        add ("nav.prevpos", "Cursor", "Previous song position", "shift + cursor right");
        add ("nav.firstpos", "Cursor", "First song position", "shift + cursor up");
        add ("nav.lastpos", "Cursor", "Last song position", "shift + cursor down");
        add ("nav.nextpattern", "Cursor", "Next pattern at this position", "ctrl + cursor left");
        add ("nav.prevpattern", "Cursor", "Previous pattern at this position", "ctrl + cursor right");
        add ("nav.nextpattern2", "Cursor", "Next pattern (alternate)", "ctrl + numpad +");
        add ("nav.prevpattern2", "Cursor", "Previous pattern (alternate)", "ctrl + numpad -");
        add ("sel.up", "Selection", "Extend selection up", "ctrl + shift + cursor up");
        add ("sel.down", "Selection", "Extend selection down", "ctrl + shift + cursor down");
        add ("sel.left", "Selection", "Extend selection left", "ctrl + shift + cursor left");
        add ("sel.right", "Selection", "Extend selection right", "ctrl + shift + cursor right");

        static const char* lowRow = "QWERTYUI";
        static const char* highRow = "ASDFGHJK";
        for (int t = 0; t < 16; ++t)
            add ("track.goto." + juce::String (t), "Tracks", "Go to track " + juce::String (t + 1),
                 "alt + " + juce::String::charToString (t < 8 ? lowRow[t] : highRow[t - 8]));

        for (int o = 1; o <= 7; ++o)
            add ("octave.set." + juce::String (o), "Octave / instrument", "Octave " + juce::String (o - 1) + "-" + juce::String (o), "F" + juce::String (o));
        add ("octave.up", "Octave / instrument", "Octave up");
        add ("octave.down", "Octave / instrument", "Octave down");
        add ("inst.next", "Octave / instrument", "Next instrument", "+");
        add ("inst.prev", "Octave / instrument", "Previous instrument", "-");
        add ("inst.next2", "Octave / instrument", "Next instrument (alternate)", "numpad +");
        add ("inst.prev2", "Octave / instrument", "Previous instrument (alternate)", "numpad -");
        add ("step.up", "Octave / instrument", "Edit step up", juce::String::charToString ((juce::juce_wchar) 0x00b2));
        add ("step.down", "Octave / instrument", "Edit step down", juce::String::charToString ((juce::juce_wchar) 0x00b3));

        struct Scope { const char* id; const char* name; const char* mod; };
        for (auto sc : { Scope { "track", "track", "shift + " }, Scope { "pattern", "pattern", "ctrl + " }, Scope { "block", "block", "alt + " } })
        {
            const juce::String s (sc.id), n (sc.name), m (sc.mod);
            add ("scope." + s + ".instdown", "Block / track / pattern", "Transpose current instrument -1 in " + n, m + "F1");
            add ("scope." + s + ".instup", "Block / track / pattern", "Transpose current instrument +1 in " + n, m + "F2");
            add ("scope." + s + ".cut", "Block / track / pattern", "Cut " + n, m + "F3");
            add ("scope." + s + ".copy", "Block / track / pattern", "Copy " + n, m + "F4");
            add ("scope." + s + ".paste", "Block / track / pattern", "Paste " + n, m + "F5");
            add ("scope." + s + ".alldown", "Block / track / pattern", "Transpose all instruments -1 in " + n, m + "F7");
            add ("scope." + s + ".allup", "Block / track / pattern", "Transpose all instruments +1 in " + n, m + "F8");
        }
        add ("scope.fill", "Block / track / pattern", "Fill selection with copied block", "shift + alt + F5");

        add ("view.pattern", "Windows", "Pattern editor", "F12");
        add ("view.mixer", "Windows", "Mixer", "shift + F11");
        add ("view.sample", "Windows", "Sample / synth editor window", "F10");
        add ("view.instrument", "Windows", "Instrument editor window (again: hide)", "F9");
        add ("view.auto", "Windows", "Automation", "ctrl + F11");
        add ("view.lanes", "Windows", "Lane view", "shift + F12");
        add ("view.session", "Windows", "Session view", "ctrl + shift + F12");
        add ("view.foldtop", "Windows", "Fold the top panels away (order, song, instruments)", "ctrl + alt + F12");
        add ("track.recordhere", "Windows", "Record sound onto this track from the cursor");
        add ("view.fullscreen", "Windows", "Full screen", "alt + F12");
        add ("view.visuals", "Windows", "Visual synth (master output)");
        add ("module.config", "Windows", "Configuration", "ctrl + F");
        add ("module.shortcuts", "Windows", "Keyboard shortcuts settings", "ctrl + shift + K");   // (Ctrl+K until 0.3.220: that is the command palette now)
        add ("view.midi", "Windows", "MIDI controllers: what their knobs move");
        add ("view.palette", "Windows", "Command palette: find and run any command", "ctrl + K");
        add ("view.performance", "Windows", "Performance: CPU per track");
        add ("pattern.groove", "Pattern", "Groove pool");

        add ("module.addtrack", "Module", "Add track");
        add ("module.removetrack", "Module", "Remove last track");
        add ("track.insert", "Module", "Insert a track before the current one", "ctrl + alt + insert");
        add ("track.insertafter", "Module", "Insert a track after the current one");
        add ("track.duplicate", "Module", "Duplicate the current track", "ctrl + alt + D");
        add ("track.moveleft", "Module", "Move the current track one place to the left (up in the lane view)", "ctrl + alt + cursor left");
        add ("track.moveright", "Module", "Move the current track one place to the right (down in the lane view)", "ctrl + alt + cursor right");
        add ("track.delete", "Module", "Delete the current track");
        add ("track.addcolumn", "Module", "Add a note column to the current track (polyphony)", "ctrl + shift + C");
        add ("track.removecolumn", "Module", "Remove the last note column of the current track");
        add ("track.pianoroll", "Module", "Piano roll of the current track", "ctrl + R");
        add ("pat.new", "Pattern", "New pattern", "ctrl + shift + N");
        add ("pat.dup", "Pattern", "Duplicate pattern", "ctrl + shift + D");
        add ("pat.clear", "Pattern", "Clear pattern");
        add ("pat.beat", "Pattern", "Beat generator...", "ctrl + alt + B");
        add ("pat.transpup", "Pattern", "Transpose +1 semitone", "ctrl + shift + numpad +");
        add ("pat.transpdown", "Pattern", "Transpose -1 semitone", "ctrl + shift + numpad -");
        add ("pat.octup", "Pattern", "Transpose +1 octave");
        add ("pat.octdown", "Pattern", "Transpose -1 octave");

        add ("inst.newsynth", "Instrument", "New synth instrument");
        add ("inst.newdrum", "Instrument", "New drum synth instrument");
        add ("inst.loadsample", "Instrument", "Load sample...", "ctrl + L");
        add ("inst.library", "Instrument", "Sample library (indexed)...");
        add ("inst.plugin", "Instrument", "New plug-in instrument...");
        add ("inst.hardware", "Instrument", "New ext.Hardware instrument (MIDI out)...");
        add ("inst.record", "Instrument", "Record audio into a new instrument...", "ctrl + shift + R");
        add ("inst.showplugin", "Instrument", "Show plug-in window");
        add ("inst.pluginlist", "Instrument", "Plug-in list: every VST / VSTi of the song and its track (the VST button)");
        add ("inst.changeplugin", "Instrument", "Change the plug-in of the selected instrument...");
        add ("track.instmenu", "Instrument", "Choose the instrument of the current track...", "ctrl + I");
        add ("module.notes", "Windows", "Song notes (notepad)...", "ctrl + shift + M");
        add ("module.plugins", "Module", "Plug-ins used in this song...", "ctrl + P");
        add ("module.fxrack", "Module", "FX rack (shared effects, track routing)...", "ctrl + shift + X");
        add ("plugins.scan", "Instrument", "Scan for new plug-ins");
        add ("plugins.rescan", "Instrument", "Rescan all plug-ins");

        add ("samp.reverse", "Sample", "Reverse", "shift + R");
        add ("samp.normalize", "Sample", "Normalize", "shift + N");
        add ("samp.fadein", "Sample", "Fade in", "shift + I");
        add ("samp.fadeout", "Sample", "Fade out", "shift + O");
        add ("samp.crop", "Sample", "Crop to selection", "shift + C");
        add ("samp.delete", "Sample", "Delete selection", "delete");
        add ("samp.silence", "Sample", "Silence selection", "shift + S");
        add ("samp.repeat", "Sample", "Repeat selection", "shift + P");
        add ("samp.gainup", "Sample", "Amplify +3 dB", "shift + numpad +");
        add ("samp.gaindown", "Sample", "Amplify -3 dB", "shift + numpad -");
        add ("samp.invert", "Sample", "Invert phase", "shift + V");
        add ("samp.dc", "Sample", "Remove DC offset", "shift + B");
        add ("samp.trim", "Sample", "Trim silence", "shift + T");
        add ("samp.mono", "Sample", "Mix to mono", "shift + M");
        add ("samp.octup", "Sample", "Octave up (resample)", "shift + cursor up");
        add ("samp.octdown", "Sample", "Octave down (resample)", "shift + cursor down");
        add ("samp.loopsel", "Sample", "Loop = selection", "shift + L");
        add ("samp.loopclear", "Sample", "Clear loop", "shift + K");
        add ("samp.effects", "Sample", "Effects...", "shift + E");
        add ("samp.slice", "Sample", "Slice...", "shift + X");
        add ("samp.selectall", "Sample", "Select whole sample", "ctrl + A");
        // These only act while the Sample tab is shown (the plain keys there play notes, so the defaults use Shift).

        if (auto xml = juce::XmlDocument::parse (file()))
            for (auto* x : xml->getChildIterator())
                if (auto* e = mut (x->getStringAttribute ("id")))
                {
                    const auto d = x->getStringAttribute ("key");
                    e->key = d.isEmpty() ? juce::KeyPress() : juce::KeyPress::createFromDescription (d);
                }
    }
};
} // namespace tk
