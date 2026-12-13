#pragma once
#include <juce_events/juce_events.h>
#include <memory>

// Several copies of M-Track3r may run at the same time (0.3.175). Each copy owns a slot while it runs (a named lock that Windows lets go of when the
// copy ends, also after a crash): slot 0 for the first copy, 1, 2, ... for copies opened next to it. The slot keeps the autosave, the crash marker and
// the trouble log of one copy apart from the others. Before this, a second copy asked to "restore your work" from the first one's autosave and
// deleted that autosave when it closed. A run with dev flags (tests, exports, screenshots) gets slot -1 and never touches a real session's files.
namespace tk
{
namespace instance
{
inline int slot()
{
    static const int s = []
    {
        if (juce::JUCEApplicationBase::getCommandLineParameters().contains ("--")) return -1;
        static std::unique_ptr<juce::InterProcessLock> held;   // (held until the program ends)
        for (int k = 0; k < 16; ++k)
        {
            auto lock = std::make_unique<juce::InterProcessLock> ("M-Track3r-copy-" + juce::String (k));
            if (lock->enter (0)) { held = std::move (lock); return k; }
        }
        return 16;   // (more than 16 copies at once: the rest share one slot)
    }();
    return s;
}

// "" for the first copy, "-2", "-3", ... for the copies next to it, "-dev" for a dev run: goes into the names of the copy's own files
inline juce::String suffix()
{
    const int s = slot();
    return s == 0 ? juce::String() : s < 0 ? juce::String ("-dev") : "-" + juce::String (s + 1);
}

inline juce::File dataDir() { return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("TrackerDAW"); }
inline juce::String logName() { return "tracker" + suffix() + ".log"; }
} // namespace instance
} // namespace tk
