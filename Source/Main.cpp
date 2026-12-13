#include "MainComponent.h"
#if JUCE_WINDOWS
 #include <timeapi.h>
 #pragma comment (lib, "winmm.lib")
#endif

class TrackerApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "M-Track3r"; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }

    // The logo: a tracker pattern (5 tracks x 6 rows of note cells) in which the lit cells spell an M, with the play row running
    // through it. th = nullptr: the fixed brand colours (app icon / logo files); otherwise the colours of that theme (splash screen).
    static void drawIcon (juce::Graphics& g, juce::Rectangle<float> r, const tk::Theme* th = nullptr)
    {
        auto c1 = juce::Colour (0xff22d3ee), c2 = juce::Colour (0xff8b5cf6), c3 = juce::Colour (0xfff472b6);   // cyan -> violet -> pink
        auto bg1 = juce::Colour (0xff1d1b3a), bg2 = juce::Colour (0xff090b17), ink = juce::Colours::white;
        if (th != nullptr)
        {
            c1 = th->accent2; c2 = th->accent; c3 = th->accent.interpolatedWith (th->cFx, 0.65f);
            bg1 = th->dark ? th->raised : th->card; bg2 = th->dark ? th->window : th->panel; ink = th->dark ? juce::Colours::white : th->text;
        }
        const float W = r.getWidth(), cr = W * 0.23f;
        g.setGradientFill (juce::ColourGradient (bg1, r.getX(), r.getY(), bg2, r.getRight(), r.getBottom(), false));
        g.fillRoundedRectangle (r, cr);
        // a soft light in the top-left corner and a hairline rim
        {
            juce::Graphics::ScopedSaveState ss (g);
            juce::Path clip; clip.addRoundedRectangle (r, cr);
            g.reduceClipRegion (clip);
            g.setGradientFill (juce::ColourGradient (c2.withAlpha (0.38f), r.getX() + W * 0.15f, r.getY() + W * 0.1f, c2.withAlpha (0.0f), r.getX() + W * 0.8f, r.getY() + W * 0.75f, true));
            g.fillRect (r);
        }
        g.setGradientFill (juce::ColourGradient (ink.withAlpha (0.30f), r.getX(), r.getY(), ink.withAlpha (0.05f), r.getRight(), r.getBottom(), false));
        g.drawRoundedRectangle (r.reduced (W * 0.01f), cr, juce::jmax (1.0f, W * 0.014f));

        // the pattern: which cells are lit (an M)
        static const char* rows[6] = { "X...X", "XX.XX", "X.X.X", "X...X", "X...X", "X...X" };
        const auto grid = r.reduced (W * 0.17f, W * 0.155f);
        const float cw = grid.getWidth() / 5.0f, ch = grid.getHeight() / 6.0f, gap = W * 0.022f, rad = juce::jmin (cw, ch) * 0.26f;
        // the play row: a soft bar behind the third row
        g.setColour (ink.withAlpha (th != nullptr && ! th->dark ? 0.07f : 0.10f));
        g.fillRoundedRectangle (r.getX() + W * 0.07f, grid.getY() + 2.0f * ch - gap * 0.2f, W * 0.86f, ch + gap * 0.4f, rad * 1.3f);
        for (int y = 0; y < 6; ++y)
            for (int x = 0; x < 5; ++x)
            {
                const auto cell = juce::Rectangle<float> (grid.getX() + x * cw + gap * 0.5f, grid.getY() + y * ch + gap * 0.5f, cw - gap, ch - gap);
                if (rows[y][x] != 'X') { g.setColour (ink.withAlpha (0.07f)); g.fillRoundedRectangle (cell, rad); continue; }
                const float t = ((float) x + (float) y * 0.35f) / 5.75f;   // colour runs from the top-left to the bottom-right
                const auto col = t < 0.5f ? c1.interpolatedWith (c2, t * 2.0f) : c2.interpolatedWith (c3, (t - 0.5f) * 2.0f);
                g.setGradientFill (juce::ColourGradient (col.brighter (0.25f), cell.getX(), cell.getY(), col.darker (0.10f), cell.getX(), cell.getBottom(), false));
                g.fillRoundedRectangle (cell, rad);
                g.setColour (juce::Colours::white.withAlpha (0.28f));   // a small highlight on top of every lit cell
                g.fillRoundedRectangle (cell.getX() + cell.getWidth() * 0.14f, cell.getY() + cell.getHeight() * 0.10f, cell.getWidth() * 0.72f, juce::jmax (1.0f, cell.getHeight() * 0.13f), rad * 0.4f);
            }
    }

    // "M-Track3r" with the 3 in the accent colour; returns the x where the word ends.
    static float drawWordmark (juce::Graphics& g, float x, float y, float h, juce::Colour text, juce::Colour accent)
    {
        g.setFont (juce::Font (juce::FontOptions (tk::uiFamily(), h, juce::Font::bold)).withExtraKerningFactor (-0.015f));
        const auto font = g.getCurrentFont();
        const char* parts[3] = { "M-Track", "3", "r" };
        for (int i = 0; i < 3; ++i)
        {
            const float w = juce::GlyphArrangement::getStringWidth (font, parts[i]);
            g.setColour (i == 1 ? accent : text);
            g.drawText (parts[i], juce::Rectangle<float> (x, y, w + h, h * 1.2f), juce::Justification::centredLeft, false);
            x += w;
        }
        return x;
    }

    static void makeLogos (const juce::File& dir)
    {
        dir.createDirectory();
        auto save = [&] (const juce::Image& img, const juce::String& name)
        {
            juce::PNGImageFormat png;
            juce::FileOutputStream out (dir.getChildFile (name));
            if (out.openedOk()) { out.setPosition (0); out.truncate(); png.writeImageToStream (img, out); }
        };
        for (int sz : { 256, 512 })
        {
            juce::Image img (juce::Image::ARGB, sz, sz, true, juce::SoftwareImageType());
            juce::Graphics g (img);
            drawIcon (g, juce::Rectangle<float> (0, 0, (float) sz, (float) sz).reduced (sz * 0.03f));
            save (img, "icon" + juce::String (sz) + ".png");
        }
        // wide logo: icon + wordmark
        juce::Image logo (juce::Image::ARGB, 1400, 380, true, juce::SoftwareImageType());
        juce::Graphics g (logo);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff14162a), 0.0f, 0.0f, juce::Colour (0xff090b17), 1400.0f, 380.0f, false));
        g.fillRoundedRectangle (0, 0, 1400, 380, 44.0f);
        drawIcon (g, juce::Rectangle<float> (30, 30, 320, 320));
        drawWordmark (g, 400.0f, 62.0f, 176.0f, juce::Colours::white, juce::Colour (0xff22d3ee));
        g.setFont (juce::Font (juce::FontOptions (tk::uiFamily(), 40.0f, juce::Font::plain)).withExtraKerningFactor (0.16f));
        g.setColour (juce::Colour (0xffa78bfa)); g.drawText (juce::String::fromUTF8 ("TRACKER  \xc2\xb7  SYNTHS  \xc2\xb7  DAW"), juce::Rectangle<float> (408, 268, 950, 60), juce::Justification::centredLeft, false);
        save (logo, "logo.png");
    }

    // Splash screen: logo, wordmark and a row of steps that light up like a sequencer. The main window is created on the third frame
    // (after the splash has painted), and the splash stays visible for a short minimum time so it can be read.
    struct Splash : public juce::Component, private juce::Timer
    {
        std::function<void()> onLoad;
        tk::Theme th;
        Splash()
        {
            tk::Config::get().load(); // the splash is shown before the main window exists: pick up the selected theme now
            th = tk::Config::get().theme();
            setOpaque (true);
            setSize (680, 340);
            setAlwaysOnTop (true);
            addToDesktop (juce::ComponentPeer::windowIsTemporary);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
            toFront (false);
            startTimer (30);
        }
        void paint (juce::Graphics& g) override
        {
            const auto b = getLocalBounds().toFloat();
            const float W = b.getWidth(), H = b.getHeight();
            // background: the theme's surface, a light from the logo's corner, and a faint pattern grid fading in from the right
            if (th.retro) g.fillAll (th.window);
            else
            {
                g.setGradientFill (juce::ColourGradient (th.card, 0.0f, 0.0f, th.window.darker (th.dark ? 0.12f : 0.03f), W, H, false));
                g.fillAll();
                g.setGradientFill (juce::ColourGradient (th.accent.withAlpha (th.dark ? 0.22f : 0.12f), 120.0f, 130.0f, th.accent.withAlpha (0.0f), 460.0f, 130.0f, true));
                g.fillAll();
                g.setGradientFill (juce::ColourGradient (th.accent2.withAlpha (th.dark ? 0.10f : 0.07f), W, H, th.accent2.withAlpha (0.0f), W - 320.0f, H - 60.0f, true));
                g.fillAll();
            }
            for (int y = 0; y < 14; ++y)
                for (int x = 0; x < 12; ++x)
                {
                    const float fade = (float) x / 11.0f;
                    g.setColour (th.text.withAlpha ((y % 4 == 0 ? 0.075f : 0.035f) * fade));
                    g.fillRoundedRectangle (W - 12.0f * 30.0f + x * 30.0f, 14.0f + y * 21.0f, 24.0f, 15.0f, th.retro ? 0.0f : 3.0f);
                }
            g.setColour (th.border); g.drawRect (b, 1.0f);
            g.setColour (th.accent); g.fillRect (0.0f, 0.0f, W, 3.0f);

            drawIcon (g, juce::Rectangle<float> (44, 48, 172, 172), &th);
            const float x0 = 246.0f;
            drawWordmark (g, x0, 62.0f, 68.0f, th.text, th.accent2);
            g.setFont (juce::Font (juce::FontOptions (tk::uiFamily(), 15.0f, juce::Font::plain)).withExtraKerningFactor (0.16f));
            g.setColour (th.accent.interpolatedWith (th.text, th.dark ? 0.35f : 0.15f));
            g.drawText (juce::String::fromUTF8 ("TRACKER  \xc2\xb7  SYNTHS  \xc2\xb7  DAW"), juce::Rectangle<float> (x0 + 4, 146, 400, 22), juce::Justification::centredLeft, false);
            g.setFont (juce::Font (juce::FontOptions (tk::uiFamily(), 13.0f, juce::Font::plain)));
            g.setColour (th.textDim);
            g.drawText ("Version " + juce::String (JUCE_APPLICATION_VERSION_STRING), juce::Rectangle<float> (x0 + 4, 176, 300, 20), juce::Justification::centredLeft, false);

            // 16 steps that light up one after the other, like a pattern playing; the steps already passed stay softly lit
            const float sx = 44.0f, sy = H - 74.0f, sw = (W - 88.0f) / 16.0f;
            const float prog = juce::jlimit (0.0f, 1.0f, (float) frame / (float) kTotal);
            const int lit = (int) (prog * 16.0f);
            for (int i = 0; i < 16; ++i)
            {
                const auto cell = juce::Rectangle<float> (sx + i * sw + 2.0f, sy, sw - 4.0f, 12.0f);
                const auto col = th.accent2.interpolatedWith (th.accent, (float) i / 15.0f);
                const float pulse = i == lit ? 0.75f + 0.25f * std::sin ((float) frame * 0.6f) : 0.0f;
                g.setColour (i < lit ? col.withAlpha (0.85f) : i == lit ? col.withAlpha (pulse) : th.text.withAlpha (i % 4 == 0 ? 0.16f : 0.09f));
                g.fillRoundedRectangle (cell, th.retro ? 0.0f : 3.0f);
            }
            g.setFont (juce::Font (juce::FontOptions (tk::uiFamily(), 14.0f, juce::Font::plain)));
            g.setColour (th.text.withAlpha (0.85f));
            g.drawText (loaded && frame > 6 ? juce::String ("Starting") + juce::String::repeatedString (".", dots) : juce::String ("Loading") + juce::String::repeatedString (".", dots),
                        juce::Rectangle<float> (sx + 2.0f, sy + 20.0f, 300.0f, 22.0f), juce::Justification::centredLeft, false);
            g.setColour (th.textDim);
            g.drawText ("Tracker, synths and effects in one window", juce::Rectangle<float> (W - 44.0f - 400.0f, sy + 20.0f, 400.0f, 22.0f), juce::Justification::centredRight, false);
        }
    private:
        static constexpr int kTotal = 50; // frames of 30 ms the splash is shown (1.5 s)
        int frame = 0, head = 0, dots = 0;
        bool loaded = false;
        void timerCallback() override
        {
            ++frame; head = (head + 1) % 12; dots = (frame / 8) % 4;
            if (frame == 3 && ! loaded) { loaded = true; if (onLoad) onLoad(); }
            if (frame >= kTotal && loaded) { stopTimer(); setVisible (false); return; }
            repaint();
        }
    };

    void initialise (const juce::String& commandLine) override
    {
        // Child mode used by the plug-in scanner: describe one plug-in file, write XML, exit.
        if (commandLine.contains ("--scan-plugin"))
        {
            const auto t = juce::StringArray::fromTokens (commandLine, true);
            const int i = t.indexOf ("--scan-plugin");
            if (i >= 0 && i + 2 < t.size())
                tk::runPluginScan (t[i + 1].unquoted(), juce::File (t[i + 2].unquoted()));
            quit();
            return;
        }

        // Keep the audio thread from being starved by other programs: high process priority and a 1 ms system timer
        juce::Process::setPriority (juce::Process::HighPriority);
        tk::Config::get().load();
        juce::Desktop::getInstance().setGlobalScaleFactor (tk::Config::get().uiScale);   // UI scale from Config > Display
        if (commandLine.contains ("--ui-scale"))   // dev: another zoom for this run only, to try the windows on a small screen (--ui-scale 1.8)
            juce::Desktop::getInstance().setGlobalScaleFactor ((float) juce::jlimit (0.7, 3.0, commandLine.fromFirstOccurrenceOf ("--ui-scale", false, false).trim().getDoubleValue()));
       #if JUCE_WINDOWS
        timeBeginPeriod (1);
       #endif
        // Dev: render the app icon / logo PNGs into the given folder, then exit.
        if (commandLine.contains ("--make-logo"))
        {
            const auto t = juce::StringArray::fromTokens (commandLine, true);
            const int i = t.indexOf ("--make-logo");
            if (i >= 0 && i + 1 < t.size()) makeLogos (juce::File (t[i + 1].unquoted()));
            quit();
            return;
        }
        logger.reset (juce::FileLogger::createDefaultAppLogger ("TrackerDAW", tk::instance::logName(), "M-Track3r log"));
        juce::Logger::setCurrentLogger (logger.get());
        tk::Diag::sessionStart (logger->getLogFile());
        juce::Logger::writeToLog ("M-Track3r " + getApplicationVersion() + ", " + juce::SystemStats::getOperatingSystemName() + ", " + juce::SystemStats::getCpuModel()
                                  + ", " + juce::String (juce::SystemStats::getNumCpus()) + " threads, " + juce::String (juce::SystemStats::getMemorySizeInMegabytes()) + " MB");
        if (commandLine.contains ("--shot-splash")) // dev: render the splash in each theme into the given folder, then exit
        {
            const auto t = juce::StringArray::fromTokens (commandLine, true);
            const juce::File dir (t[t.indexOf ("--shot-splash") + 1].unquoted());
            dir.createDirectory();
            Splash sp;
            sp.onLoad = [] {};
            for (auto& n : tk::themeNames())
            {
                sp.th = tk::themeByName (n);
                auto img = sp.createComponentSnapshot (sp.getLocalBounds());
                juce::PNGImageFormat png;
                juce::FileOutputStream out (dir.getChildFile (n.replace (" ", "") + ".png"));
                if (out.openedOk()) { out.setPosition (0); out.truncate(); png.writeImageToStream (img, out); }
            }
            quit();
            return;
        }
        screenWatcher = std::make_unique<tk::screenfit::Watcher>();   // every window that appears is kept on the screen
        if (commandLine.contains ("--")) // dev / headless flags: no splash
        {
            window = std::make_unique<MainWindow> (getApplicationName());
            return;
        }
        splash = std::make_unique<Splash>();
        splash->onLoad = [this]
        {
            window = std::make_unique<MainWindow> (getApplicationName());
            if (splash != nullptr) splash->toFront (false);
        };
    }
    void shutdown() override { screenWatcher = nullptr; splash = nullptr; window = nullptr; if (logger != nullptr) tk::Diag::sessionEnd(); juce::Logger::setCurrentLogger (nullptr); logger = nullptr; }
    void systemRequestedQuit() override
    {
        // ask to save unsaved changes first
        if (window != nullptr)
            if (auto* mc = dynamic_cast<tk::MainComponent*> (window->getContentComponent())) { mc->requestQuit(); return; }
        quit();
    }

private:
    class MainWindow : public juce::DocumentWindow
    {
    public:
        explicit MainWindow (juce::String name)
            : DocumentWindow (name, juce::Colour (0xff0d0f13), DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new tk::MainComponent(), true);
            setResizable (true, true);
            setResizeLimits (640, 420, 8192, 8192);
            centreWithSize (getWidth(), getHeight());
            const auto wanted = getBounds();
            setVisible (true);
            // a screen too small for the usual size (a laptop at 125 % or 150 %): fill the screen, so that the title bar and its close button are on it
            if (tk::screenfit::keepOnScreen (*this) && (getWidth() < wanted.getWidth() || getHeight() < wanted.getHeight())) setFullScreen (true);
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };

    std::unique_ptr<tk::screenfit::Watcher> screenWatcher;
    std::unique_ptr<Splash> splash;
    std::unique_ptr<MainWindow> window;
    std::unique_ptr<juce::FileLogger> logger;
};

START_JUCE_APPLICATION (TrackerApplication)
