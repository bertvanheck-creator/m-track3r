#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <map>

// Windows stay reachable on every screen (0.3.175). A window that is taller than the screen, or centred on a small one, opens with its title bar above the
// top edge: no close button, nothing to drag it by. With a laptop screen at 125 % or 150 % Windows scaling that happened to the main window (900 high)
// and to the synth editor. Everything here keeps the title bar below the top of the screen and the window no bigger than the usable part of it.
namespace tk
{
namespace screenfit
{
static constexpr int kTitleBar = 31;   // a native Windows title bar, when the window cannot tell yet

// Where the inside of a window (without its native title bar, `titleBar` high) may be on a screen whose usable part is `area`.
// A window that is already fine comes back unchanged.
inline juce::Rectangle<int> fitted (juce::Rectangle<int> client, int titleBar, juce::Rectangle<int> area)
{
    const auto room = area.withTrimmedTop (titleBar);
    if (room.isEmpty() || client.isEmpty()) return client;
    client.setSize (juce::jmin (client.getWidth(), room.getWidth()), juce::jmin (client.getHeight(), room.getHeight()));
    return client.constrainedWithin (room);
}

inline int titleBarHeight (juce::TopLevelWindow& w)
{
    if (! w.isUsingNativeTitleBar()) return 0;   // (JUCE draws the title bar inside the window)
    if (auto* peer = w.getPeer())
        if (const auto frame = peer->getFrameSizeIfPresent())
            if (frame->getTop() > 0) return frame->getTop();
    return kTitleBar;
}

inline bool onAnyScreen (juce::Point<int> p)
{
    for (const auto& d : juce::Desktop::getInstance().getDisplays().displays)
        if (d.userArea.contains (p)) return true;
    return false;
}

// Can the title bar be reached: is some part of it (the close button, or a place to drag it by) on a screen?
inline bool titleBarReachable (juce::TopLevelWindow& w)
{
    const auto b = w.getBounds();
    const int title = titleBarHeight (w);
    const int y = title > 0 ? b.getY() - title / 2 : b.getY() + 10;   // (without a native title bar the window draws its own at the top)
    for (const int x : { b.getRight() - 24, b.getX() + 40, b.getX() + b.getWidth() / 4, b.getCentreX(), b.getX() + b.getWidth() * 3 / 4 })
        if (onAnyScreen ({ x, y })) return true;
    return false;
}

// Moves / shrinks a window whose title bar is off every screen, or that is bigger than the usable part of its screen. Returns true when it had to.
// A window that is only partly off a screen (parked at the side by the user) stays where it is; full-screen and minimised windows are left alone.
inline bool keepOnScreen (juce::TopLevelWindow& w)
{
    auto* peer = w.getPeer();
    if (peer == nullptr || ! w.isVisible() || peer->isFullScreen() || peer->isMinimised()) return false;
    const auto& displays = juce::Desktop::getInstance().getDisplays();
    const auto now = w.getBounds();
    const auto* d = displays.getDisplayForRect (now);
    if (d == nullptr) d = displays.getPrimaryDisplay();
    if (d == nullptr) return false;
    const int title = titleBarHeight (w);
    const auto room = d->userArea.withTrimmedTop (title);
    const bool tooBig = now.getWidth() > room.getWidth() || now.getHeight() > room.getHeight();
    const int top = now.getY() - title;
    const bool topCut = top < d->userArea.getY() && ! onAnyScreen ({ now.getCentreX(), top + 1 });   // (the title bar runs over the top edge, with no screen above)
    if (! tooBig && ! topCut && titleBarReachable (w)) return false;
    auto* rw = dynamic_cast<juce::ResizableWindow*> (&w);
    juce::Rectangle<int> want;
    if (rw != nullptr && rw->isResizable())
    {
        if (auto* c = rw->getConstrainer())   // a smallest size that is bigger than this screen would keep it too big: here it may be smaller
            if (c->getMinimumWidth() > room.getWidth() || c->getMinimumHeight() > room.getHeight())
                c->setMinimumSize (juce::jmin (c->getMinimumWidth(), room.getWidth()), juce::jmin (c->getMinimumHeight(), room.getHeight()));
        want = fitted (now, title, d->userArea);
    }
    else   // a window of a fixed size (a plug-in's own editor, a message box): only moved, so that its title bar is on the screen; never made smaller
        want = now.withPosition (juce::jlimit (room.getX(), juce::jmax (room.getX(), room.getRight() - now.getWidth()), now.getX()),
                                 juce::jlimit (room.getY(), juce::jmax (room.getY(), room.getBottom() - now.getHeight()), now.getY()));
    if (want == now) return false;
    w.setBounds (want);
    return true;
}

// Looks at every window once when it appears (and again when it is shown anew): the dialogs, the editors, the plug-in windows. A window that the user
// moves afterwards stays where it is put.
class Watcher : private juce::Timer
{
public:
    Watcher() { startTimer (150); }

private:
    void timerCallback() override
    {
        auto& desk = juce::Desktop::getInstance();
        std::map<juce::TopLevelWindow*, juce::Component::SafePointer<juce::Component>> now;
        for (int i = 0; i < desk.getNumComponents(); ++i)
            if (auto* w = dynamic_cast<juce::TopLevelWindow*> (desk.getComponent (i)))
                if (w->isVisible() && w->getPeer() != nullptr)
                {
                    const auto old = seen.find (w);
                    if (old == seen.end() || old->second.getComponent() != w) keepOnScreen (*w);
                    now[w] = w;
                }
        seen.swap (now);
    }

    std::map<juce::TopLevelWindow*, juce::Component::SafePointer<juce::Component>> seen;
};
} // namespace screenfit
} // namespace tk
