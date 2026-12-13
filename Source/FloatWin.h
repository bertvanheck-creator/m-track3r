#pragma once
#include "Config.h"
#include "TrackBar.h"
#include "ScreenFit.h"

// Floating windows (0.3.120): full screen for every one of them, and the floating window of the sample / synth editor.
//
// Every floating window gets a maximise button in its title bar (the Windows "full screen" button) and F11 on the keyboard; Esc leaves full screen again.
// A window that was a fixed size before (most tool windows) becomes resizable: it cannot be made smaller than it was, but can grow up to the whole screen.
namespace tk
{
namespace floatwin
{
// F11 turns full screen on / off, Esc turns it off (Esc does nothing else here: a dialog that closes on Esc still does so when it is not full screen).
// One shared listener: it is added to a window with makeFullScreenAble() and keeps no state.
struct FullScreenKeys : public juce::KeyListener
{
    bool keyPressed (const juce::KeyPress& k, juce::Component* origin) override
    {
        auto* w = dynamic_cast<juce::DocumentWindow*> (origin);
        if (w == nullptr || k.getModifiers().isAnyModifierKeyDown()) return false;
        if (k.getKeyCode() == juce::KeyPress::F11Key) { w->setFullScreen (! w->isFullScreen()); return true; }
        if (k.getKeyCode() == juce::KeyPress::escapeKey && w->isFullScreen()) { w->setFullScreen (false); return true; }
        return false;
    }
};
inline FullScreenKeys& keys() { static FullScreenKeys k; return k; }

// Gives a floating window its full-screen button (and the F11 / Esc keys). The minimise button is kept (or added) when `withMinimise` is set. A window that could
// be resized before keeps its smallest size; one that had a fixed size cannot shrink below it (its layout was made for that size).
inline void makeFullScreenAble (juce::DocumentWindow& w, bool withMinimise = false)
{
    int minW = 120, minH = 80;
    if (auto* c = w.getConstrainer())
    {
        minW = juce::jmax (minW, c->getMinimumWidth());
        minH = juce::jmax (minH, c->getMinimumHeight());
    }
    if (! w.isResizable()) { minW = juce::jmax (minW, w.getWidth()); minH = juce::jmax (minH, w.getHeight()); }
    w.setTitleBarButtonsRequired (juce::DocumentWindow::closeButton | juce::DocumentWindow::maximiseButton
                                  | (withMinimise ? juce::DocumentWindow::minimiseButton : 0), false);
    w.setResizeLimits (minW, minH, 16384, 16384);
    if (! w.isResizable()) w.setResizable (true, false);      // (this also re-creates a native window, so the new title bar buttons show)
    else if (w.isOnDesktop() && w.isUsingNativeTitleBar()) w.addToDesktop (w.getDesktopWindowStyleFlags());
    w.removeKeyListener (&keys());
    w.addKeyListener (&keys());
}

// The same for a window made with DialogWindow::LaunchOptions::create(). Returns the window, so it reads like `slot.reset (floatWin (o.create()))`.
inline juce::DialogWindow* floatWin (juce::DialogWindow* w)
{
    if (w != nullptr) makeFullScreenAble (*w, false);
    return w;
}
} // namespace floatwin

//==============================================================================
// What the instrument window holds when it has the Track bar (0.3.132): the bar on top, the editor (not owned) below it.
class InstrumentFrame : public juce::Component
{
public:
    InstrumentFrame (juce::Component& c, PluginTrackBarSpec spec) : content (c), bar (std::move (spec))
    {
        bar.setKeyboardFocusable (false);   // (the computer keys play notes in the editor: picking a track must not take them away)
        addAndMakeVisible (bar);
        addAndMakeVisible (content);
    }
    PluginTrackBar& getBar() { return bar; }
    void resized() override
    {
        auto r = getLocalBounds();
        bar.setBounds (r.removeFromTop (PluginTrackBar::kHeight));
        content.setBounds (r);
    }

private:
    juce::Component& content;
    PluginTrackBar bar;
};

//==============================================================================
// The floating window of the sample editor and the synth editor. It holds the one SampleView of the main window (not owned): the view shows the sampler editor for
// a sampler instrument and the synth panel for a synth. The window remembers a size for each of the two kinds (and where it was), also between runs.
// With a `bar` (0.3.132) the Track bar sits above the editor: where the audio of the shown instrument goes.
class InstrumentWindow : public juce::DocumentWindow
{
public:
    InstrumentWindow (juce::Component& content, std::function<bool (const juce::KeyPress&)> onKey, std::function<void()> onHidden, PluginTrackBarSpec bar = {})
        : juce::DocumentWindow ("Instrument", Config::get().theme().card,
                                juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton | juce::DocumentWindow::maximiseButton),
          keyFn (std::move (onKey)), hiddenFn (std::move (onHidden))
    {
        setUsingNativeTitleBar (true);
        if (bar.isSet())
        {
            auto* f = new InstrumentFrame (content, std::move (bar));
            frame = f;
            setContentOwned (f, false);   // (the frame lets go of the editor again when it goes: the editor belongs to the main window)
        }
        else setContentNonOwned (&content, false);
        setResizable (true, false);
        setResizeLimits (620, 380, 16384, 16384);
        addKeyListener (&floatwin::keys());
        setSize (kDefaultW, kDefaultH);
    }

    // 0 = sampler editor, 1 = synth panel. A change of kind brings the window to the size that kind had last time (the position stays).
    void setKind (int kind)
    {
        if (kind == shownKind) return;
        if (shownKind >= 0) remember();
        shownKind = kind;
        if (isFullScreen() || ! placed) return;
        const auto saved = juce::Rectangle<int>::fromString (kind == 0 ? Config::get().instWinSamp : Config::get().instWinSynth);
        const int w = saved.getWidth() >= 620 ? saved.getWidth() : kDefaultW, h = saved.getHeight() >= 380 ? saved.getHeight() : kDefaultH;
        setBounds (fitted (getBounds().withSize (w, h)));
    }
    int getKind() const { return shownKind; }
    PluginTrackBar* getTrackBar() const { return frame != nullptr ? &frame->getBar() : nullptr; }   // (null without the bar)

    // Shows the window: where it was last time when that is still on a screen, else in the middle of `around`.
    void showAt (juce::Component& around)
    {
        if (! placed)
        {
            const auto saved = juce::Rectangle<int>::fromString (shownKind == 1 ? Config::get().instWinSynth : Config::get().instWinSamp);
            const auto area = juce::Desktop::getInstance().getDisplays().getTotalBounds (true);
            if (saved.getWidth() >= 620 && saved.getHeight() >= 380 && area.intersects (saved.reduced (40, 40)))
                setBounds (fitted (saved));
            else
            {
                centreAroundComponent (&around, kDefaultW, kDefaultH);
                setBounds (fitted (getBounds()));
            }
            placed = true;
        }
        setVisible (true);
        toFront (true);
    }

    // Writes the normal (not full-screen) size and place into the configuration, under the kind that is showing.
    void remember()
    {
        if (shownKind < 0 || ! placed) return;
        auto s = getWindowStateAsString();
        if (s.startsWith ("fs ")) s = s.substring (3);
        (shownKind == 0 ? Config::get().instWinSamp : Config::get().instWinSynth) = s;
    }

    void closeButtonPressed() override
    {
        if (isFullScreen()) setFullScreen (false);
        remember();
        setVisible (false);
        if (hiddenFn) hiddenFn();
    }

    // What the content did not use (the computer keys play the notes, shift+letter edit the sample) goes on to the main window's shortcuts (play, stop, ...).
    bool keyPressed (const juce::KeyPress& k) override { return keyFn != nullptr && keyFn (k); }

    static constexpr int kDefaultW = 1180, kDefaultH = 640 + PluginTrackBar::kHeight;

private:
    juce::Rectangle<int> fitted (juce::Rectangle<int> b)   // on its screen, the title bar included
    {
        const auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (b);
        return d == nullptr ? b : screenfit::fitted (b, screenfit::titleBarHeight (*this), d->userArea);
    }

    std::function<bool (const juce::KeyPress&)> keyFn;
    std::function<void()> hiddenFn;
    InstrumentFrame* frame = nullptr;   // (owned by the window as its content; null without the bar)
    int shownKind = -1;
    bool placed = false;
};
} // namespace tk
