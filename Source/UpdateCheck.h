#pragma once
// Is there a newer version? (0.3.266) Asks GitHub for the number of the newest release of M-Track3r, and nothing else: no name, no song, no setting of this computer goes
// along (GitHub sees the network address, as every website does). It only runs when the user asks for it, or once a week when they switched that on (Help menu).
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace tk
{
class UpdateCheck : private juce::Thread
{
public:
    struct Result
    {
        bool reached = false;      // the page answered with a release
        int status = 0;            // what the server said (0: no answer at all)
        juce::String version, page;
    };
    static juce::String releasePage() { return "https://github.com/bertvanheck-creator/m-track3r/releases"; }

    // The Linux build has no secure web connection of its own (JUCE needs libcurl for it): there the menu opens the page in the browser.
   #if JUCE_LINUX || JUCE_BSD
    static constexpr bool canAsk = false;
   #else
    static constexpr bool canAsk = true;
   #endif

    UpdateCheck() : juce::Thread ("version check") {}
    ~UpdateCheck() override { *alive = false; signalThreadShouldExit(); { const juce::ScopedLock sl (lock); if (stream != nullptr) stream->cancel(); } stopThread (8000); }
    bool busy() const { return isThreadRunning(); }
    void ask (std::function<void (Result)> then) { if (busy()) return; done = std::move (then); startThread(); }

    // 0.3.9 < 0.3.10 < 0.4; anything behind the numbers is ignored
    static bool newer (const juce::String& a, const juce::String& thanB)
    {
        auto parts = [] (const juce::String& s) { auto t = juce::StringArray::fromTokens (s.trim().trimCharactersAtStart ("vV").initialSectionContainingOnly ("0123456789."), ".", {}); std::vector<int> v; for (auto& x : t) v.push_back (x.getIntValue()); v.resize (4, 0); return v; };
        return parts (a) > parts (thanB);
    }
    // What the server answered. Only a release of this very project counts, and only its own page is ever opened.
    static Result read (int status, const juce::String& text)
    {
        Result r; r.status = status;
        if (status != 200) return r;
        const auto v = juce::JSON::parse (text);
        const auto tag = v["tag_name"].toString().trim().trimCharactersAtStart ("vV"), page = v["html_url"].toString();
        if (tag.isEmpty() || tag.length() > 20 || ! tag.containsOnly ("0123456789.") || (bool) v["draft"] || (bool) v["prerelease"]) return r;
        r.reached = true; r.version = tag; r.page = page.startsWith (releasePage() + "/") && page.length() < 200 && ! page.containsAnyOf (" \"'<>\\") ? page : releasePage();
        return r;
    }

private:
    void run() override
    {
        Result r;
        {
            auto s = std::make_shared<juce::WebInputStream> (juce::URL ("https://api.github.com/repos/bertvanheck-creator/m-track3r/releases/latest"), false);
            s->withExtraHeaders ("User-Agent: M-Track3r\r\nAccept: application/vnd.github+json").withConnectionTimeout (6000).withNumRedirectsToFollow (2);
            { const juce::ScopedLock sl (lock); stream = s; }
            if (! threadShouldExit() && s->connect (nullptr))
            {
                juce::MemoryBlock mb; char buf[4096];
                while (! threadShouldExit() && mb.getSize() < 400000) { const int n = s->read (buf, (int) sizeof (buf)); if (n <= 0) break; mb.append (buf, (size_t) n); }
                r = read (s->getStatusCode(), mb.toString());
            }
            const juce::ScopedLock sl (lock); stream.reset();
        }
        if (threadShouldExit()) return;
        juce::MessageManager::callAsync ([r, f = done, ok = alive] { if (*ok && f) f (r); });
    }
    std::function<void (Result)> done;
    juce::CriticalSection lock;
    std::shared_ptr<juce::WebInputStream> stream;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};
}
