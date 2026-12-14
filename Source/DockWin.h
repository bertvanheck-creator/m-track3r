#pragma once
#include "FloatWin.h"
#include "Look.h"

// Views of the main window in windows of their own (0.3.220): the Mixer, Automation, Lanes and Session views can be taken out of the main window
// (the undock button at the right of the view tabs, a right-click on a tab, or the Window menu) and put back with the "Dock in main window" button
// at the top of their window. Closing such a window docks the view back too, so nothing is ever lost.
namespace tk
{
// The small "pop out" picture: a window with an arrow leaving it at the top right. Used on the undock button and on the tab of a view that is in its own window.
inline void drawPopOutIcon (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, float stroke = 1.4f)
{
    const float s = juce::jmin (r.getWidth(), r.getHeight());
    auto b = juce::Rectangle<float> (s, s).withCentre (r.getCentre());
    g.setColour (c);
    juce::Path box;   // the window, open at the top right where the arrow leaves it
    const float x0 = b.getX(), y0 = b.getY() + s * 0.22f, x1 = b.getRight() - s * 0.22f, y1 = b.getBottom();
    box.startNewSubPath (x0 + s * 0.42f, y0);
    box.lineTo (x0, y0); box.lineTo (x0, y1); box.lineTo (x1, y1); box.lineTo (x1, y1 - (y1 - y0) * 0.58f);
    g.strokePath (box, juce::PathStrokeType (stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    juce::Path arrow;
    const float ax = b.getRight(), ay = b.getY();
    arrow.startNewSubPath (x0 + s * 0.40f, y1 - s * 0.40f); arrow.lineTo (ax, ay);
    arrow.startNewSubPath (ax - s * 0.40f, ay); arrow.lineTo (ax, ay); arrow.lineTo (ax, ay + s * 0.40f);
    g.strokePath (arrow, juce::PathStrokeType (stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// The undock button at the right end of the view tabs: takes the view that is showing out of the main window.
class UndockButton : public juce::Button
{
public:
    UndockButton() : juce::Button ("Undock") { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto th = Config::get().theme();
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        if (over || down)
        {
            g.setColour (th.text.withAlpha (down ? 0.16f : 0.08f));
            g.fillRoundedRectangle (r, 6.0f);
        }
        drawPopOutIcon (g, r.reduced (r.getHeight() * 0.27f), over ? th.text : th.textDim, 1.5f);
    }
};

// 0.3.264: folds the order / song / instruments panels away, so the view below gets their room (and brings them back)
class FoldButton : public juce::Button
{
public:
    FoldButton() : juce::Button ("Fold the top panels") { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto th = Config::get().theme();
        const auto r = getLocalBounds().toFloat().reduced (1.0f);
        if (over || down) { g.setColour (th.text.withAlpha (down ? 0.16f : 0.08f)); g.fillRoundedRectangle (r, 6.0f); }
        const float s = r.getHeight() * 0.2f, cx = r.getCentreX(), cy = r.getCentreY(), d = Config::get().topHidden ? 1.0f : -1.0f;
        g.setColour (over ? th.text : th.textDim);
        for (const float o : { -s * 0.55f, s * 0.55f })
        {
            juce::Path p; p.startNewSubPath (cx - s * 1.2f, cy + o - d * s * 0.5f); p.lineTo (cx, cy + o + d * s * 0.5f); p.lineTo (cx + s * 1.2f, cy + o - d * s * 0.5f);
            g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }
};

// What a view's own window holds: a bar with the name of the view and the "Dock in main window" button, the view (not owned) below it.
class DockFrame : public juce::Component
{
public:
    static constexpr int kBarH = 40;

    DockFrame (juce::Component& c, juce::String title) : content (c), caption (std::move (title))
    {
        setOpaque (true);
        redock.setButtonText ("Dock in main window");
        redock.setTooltip ("Put the " + caption + " back in the main window (closing this window does the same)");
        redock.onClick = [this] { if (onRedock) onRedock(); };
        addAndMakeVisible (redock);
        addAndMakeVisible (content);
    }
    ~DockFrame() override { removeChildComponent (&content); }   // (the view belongs to the main window)

    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        g.fillAll (th.card);
        auto bar = getLocalBounds().removeFromTop (kBarH);
        g.setColour (th.window);
        g.fillRect (bar);
        g.setColour (th.border);
        g.fillRect (bar.removeFromBottom (1));
        drawPopOutIcon (g, juce::Rectangle<float> (14.0f, (kBarH - 14) * 0.5f, 14.0f, 14.0f), th.accent, 1.5f);
        g.setColour (th.text);
        g.setFont (uiFont (13.0f, true));
        g.drawText (caption, 38, 0, getWidth() - 260, kBarH - 1, juce::Justification::centredLeft, true);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        auto bar = r.removeFromTop (kBarH);
        redock.setBounds (bar.removeFromRight (190).reduced (8, 6));
        content.setBounds (r);
    }

    std::function<void()> onRedock;
    juce::TextButton redock;

private:
    juce::Component& content;
    juce::String caption;
};

// The window of an undocked view. Docking back (the button or the close button) is asked for with `onRedock`, which the main window runs a moment later
// (it deletes this window, which must not happen inside its own click).
class DockWindow : public juce::DocumentWindow
{
public:
    DockWindow (juce::Component& content, const juce::String& title, std::function<bool (const juce::KeyPress&)> onKey, std::function<void()> onRedock)
        : juce::DocumentWindow ("M-Track3r  -  " + title, Config::get().theme().window,
                                juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton | juce::DocumentWindow::maximiseButton),
          keyFn (std::move (onKey)), redockFn (std::move (onRedock))
    {
        setUsingNativeTitleBar (true);
        frame = new DockFrame (content, title);
        frame->onRedock = [this] { askRedock(); };
        setContentOwned (frame, false);
        setResizable (true, false);
        setResizeLimits (520, 320, 16384, 16384);
        addKeyListener (&floatwin::keys());
    }

    // Where it was last time (`saved`, "x y w h") when that is still on a screen, else `fallback` (the place of the view in the main window, a little lower).
    void showAt (const juce::String& saved, juce::Rectangle<int> fallback)
    {
        auto b = juce::Rectangle<int>::fromString (saved);
        const auto area = juce::Desktop::getInstance().getDisplays().getTotalBounds (true);
        if (b.getWidth() < 520 || b.getHeight() < 320 || ! area.intersects (b.reduced (40, 40)))
            b = fallback.getWidth() >= 520 ? fallback : juce::Rectangle<int> (1100, 640).withCentre (area.getCentre());
        if (const auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (b))
            b = screenfit::fitted (b, screenfit::titleBarHeight (*this), d->userArea);
        setBounds (b);
        setVisible (true);
        toFront (true);
    }

    // The normal (not full-screen) place and size, for the configuration.
    juce::String stateString() const
    {
        if (isFullScreen() || isMinimised()) return lastNormal;
        return getBounds().toString();
    }

    void closeButtonPressed() override { askRedock(); }
    bool keyPressed (const juce::KeyPress& k) override { return keyFn != nullptr && keyFn (k); }
    void moved() override { juce::DocumentWindow::moved(); keepNormal(); }
    void resized() override { juce::DocumentWindow::resized(); keepNormal(); }
    void applyTheme() { setBackgroundColour (Config::get().theme().window); if (frame != nullptr) frame->repaint(); }

    DockFrame* getFrame() const { return frame; }

private:
    void keepNormal() { if (isOnDesktop() && ! isFullScreen() && ! isMinimised() && getWidth() >= 520) lastNormal = getBounds().toString(); }
    void askRedock()
    {
        if (redockFn == nullptr) return;
        auto fn = redockFn;
        juce::MessageManager::callAsync (fn);
    }

    std::function<bool (const juce::KeyPress&)> keyFn;
    std::function<void()> redockFn;
    DockFrame* frame = nullptr;   // (owned by the window as its content)
    juce::String lastNormal;
};
} // namespace tk
