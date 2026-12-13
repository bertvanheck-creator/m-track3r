#pragma once
#include "VisualPages.h"
#include "VideoEncoder.h"

// The video export of the Visual synth (0.3.228): the song played offline, the picture drawn frame by frame at the size of the video (not on the
// screen's clock), H.264 and AAC into an MP4 file by Windows Media Foundation.
namespace tk
{
//==============================================================================
// The sound of the song, rendered offline for a video, with where the song was at each block of 512 samples
struct VisExportAudio
{
    static constexpr int kBlock = 512;
    struct Pos { bool playing = false; int order = 0, row = 0; double frac = 0.0; std::array<float, kMaxTracks> tracks {}; };
    double sampleRate = 48000.0;
    std::vector<float> l, r;
    std::vector<Pos> blocks;
    int lead = 0;                     // the samples dropped at the start (plug-in delay): sample s of the sound was played in block (s + lead) / 512
    juce::int64 length() const { return (juce::int64) l.size(); }
    const Pos& at (juce::int64 sample) const
    {
        static const Pos none;
        if (blocks.empty()) return none;
        return blocks[(size_t) juce::jlimit<juce::int64> (0, (juce::int64) blocks.size() - 1, (sample + lead) / kBlock)];
    }
};
// (MainComponent) Plays the song offline from `fromOrder` while `keep (order, row, frac)` says so; `tail`: the 3 seconds after the end are kept
using VisRenderAudioFn = std::function<bool (int fromOrder, std::function<bool (int, int, double)> keep, bool tail, VisExportAudio& out, juce::String& error)>;

// A take with the camera (0.3.235): the rendered sound is played aloud and its position is the clock of the recording.
// `start` comes from the OpenGL thread, `detach` (the sound off, the program's own sound back) from the message thread; the clock goes on after it.
struct VisMonitor
{
    virtual ~VisMonitor() = default;
    virtual void start() = 0;
    virtual double seconds() const = 0;   // how far the listener is (0 before `start`)
    virtual void detach() = 0;
};
using VisMonitorFn = std::function<std::unique_ptr<VisMonitor> (std::shared_ptr<const VisExportAudio>)>;
// Without a sound device: the clock of the computer
struct VisSilentMonitor : VisMonitor
{
    std::atomic<double> from { 0.0 };
    void start() override { from = juce::Time::getMillisecondCounterHiRes(); }
    double seconds() const override { const double f = from.load(); return f > 0.0 ? (juce::Time::getMillisecondCounterHiRes() - f) / 1000.0 : 0.0; }
    void detach() override {}
};

// Does the picture of this song use the camera anywhere? Then the video is a live take
inline bool visExportUsesCamera (const VisualSettings& base, const VisualRig& rig)
{
    auto uses = [] (const VisualSettings& s) { return s.choice (vpScene) == kVisCameraScene || s.choice (vpLayer2) == kVisCameraScene + 1 || s.choice (vpLayer3) == kVisCameraScene + 1; };
    if (rig.mode == 2) return uses (rig.live.deckA) || uses (rig.live.deckB);
    if (uses (base)) return true;
    if (rig.mode == 1)
        for (const auto& s : rig.sections)
        {
            if (uses (s.look)) return true;
            for (const auto& v : s.variants) if (uses (v.look)) return true;
        }
    return false;
}

// What a video is made of
struct VisExportSettings
{
    int format = 0;                   // 0 YouTube 1920 x 1080, 1 vertical 1080 x 1920, 2 square 1080, 3 4K 3840 x 2160
    int fps = 60;
    int quality = 1;                  // 0 small, 1 high, 2 best
    int part = 0;                     // 0 the whole song, 1 the selection (the loop brace), 2 a loop of 4 bars from where the song is
    bool sound = true;
    VisText text;
    juce::File file;
    int width = 0, height = 0;        // (tests: another size than the format's)

    static juce::StringArray formatNames() { return { "YouTube", "Vertical", "Square", "4K" }; }
    static juce::StringArray formatSizes() { return { "1920 x 1080", "1080 x 1920", "1080 x 1080", "3840 x 2160" }; }
    juce::Point<int> size() const
    {
        if (width > 0 && height > 0) return { width, height };
        switch (format)
        {
            case 1:  return { 1080, 1920 };
            case 2:  return { 1080, 1080 };
            case 3:  return { 3840, 2160 };
            default: return { 1920, 1080 };
        }
    }
    // The video bit rate: by the pixels per second, from 6 / 12 / 24 Mbit/s for 1080p at 60 frames
    int videoKbps() const
    {
        const auto s = size();
        const double pixels = (double) s.x * s.y / (1920.0 * 1080.0);
        const double base = quality == 0 ? 6000.0 : quality == 2 ? 24000.0 : 12000.0;
        return juce::jlimit (500, 120000, juce::roundToInt (base * pixels * (fps >= 60 ? 1.0 : 0.65)));
    }
};

//==============================================================================
// One export, done on the OpenGL thread of the preview: the brain of its own, the compositor of its own, the encoder
struct VisExportJob
{
    VisExportSettings set;
    VideoEncoder::Options opt;
    std::shared_ptr<VisExportAudio> audio;
    VisualSettings base;
    VisualRig rig;
    VisSongMap map;
    float bpm = 125.0f;
    juce::Image textImage;
    juce::int64 totalFrames = 0;
    VisMonitor* monitor = nullptr;        // set: a live take with the camera, at the pace of this clock (owned by the window)
    static constexpr double kCountdown = 3.0;

    std::atomic<int> countdown { 0 };     // the seconds before the take starts (0: it runs)
    std::atomic<juce::int64> repeated { 0 };   // frames of a take that the computer could not draw in time
    std::atomic<juce::int64> frame { 0 };
    std::atomic<bool> cancel { false }, finished { false };
    juce::String error;                   // (read after `finished`)
    std::function<void()> onFinished;     // called on the message thread

    // (OpenGL thread) Draws the next frames for about `budgetMs`; then shows the newest one in `screen` (the preview's rectangle, in OpenGL pixels).
    // Returns false when it drew nothing on the screen.
    bool work (VisualCompositor& viewComp, int viewW, int viewH, double budgetMs)
    {
        using namespace juce::gl;
        if (finished) return false;
        const auto screenTarget = juce::OpenGLFrameBuffer::getCurrentFrameBufferTarget();
        if (! started)
        {
            started = true;
            auto* ctx = juce::OpenGLContext::getCurrentContext();
            juce::String err;
            if (monitor == nullptr) comp.setOffline();   // (a live take shows the camera)
            if (ctx == nullptr || ! comp.initialise (*ctx)) err = ctx == nullptr ? juce::String ("No OpenGL context") : comp.getError();
            else if (! fbo.initialise (*ctx, opt.width, opt.height)) err = "The graphics driver could not make a picture of " + juce::String (opt.width) + " x " + juce::String (opt.height);
            else if (! enc.open (set.file, opt, err)) {}
            if (err.isNotEmpty()) { finish (err); return false; }
            comp.setText (textImage);
            pixels.resize ((size_t) opt.width * (size_t) opt.height);
            ready = true;
        }
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        juce::String err;
        if (monitor != nullptr) { if (! cancel) takeStep (err); }
        else
            while (! cancel && frame < totalFrames && err.isEmpty())
            {
                if (! drawPicture (frame.load(), 1.0f / (float) opt.fps, err) || ! encode (frame.load(), err)) break;
                ++frame;
                if (juce::Time::getMillisecondCounterHiRes() - t0 > budgetMs) break;
            }
        if (cancel || frame >= totalFrames || err.isNotEmpty()) { finish (cancel ? juce::String ("Stopped") : err); }
        // the newest frame in the preview, letterboxed
        if (! fbo.isValid()) return false;
        glBindFramebuffer (GL_FRAMEBUFFER, screenTarget);
        glViewport (0, 0, viewW, viewH);
        glClearColor (0, 0, 0, 1); glClear (GL_COLOR_BUFFER_BIT);
        const double sc = juce::jmin ((double) viewW / opt.width, (double) viewH / opt.height);
        const int w = juce::roundToInt (opt.width * sc), h = juce::roundToInt (opt.height * sc);
        viewComp.show (fbo.getTextureID(), { (viewW - w) / 2, (viewH - h) / 2, w, h });
        glViewport (0, 0, viewW, viewH);
        return true;
    }
    // (OpenGL thread) The context is going away: whatever was not finished is stopped
    void contextClosing()
    {
        if (! finished) finish ("Stopped (the window was closed)");
        release();
    }

private:
    // One call per screen picture of a live take: first the countdown (the camera is seen, nothing is recorded), then the frame that belongs
    // to what is heard now. Frames that were missed get the same picture, so that picture and sound stay together.
    void takeStep (juce::String& err)
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (! rolling)
        {
            if (waitFrom <= 0.0) waitFrom = lastWarm = now;
            const double waited = (now - waitFrom) / 1000.0;
            const bool seen = VisCamera::get().active();
            if (! seen && waited > 10.0) { err = "The camera gives no picture"; return; }
            countdown = juce::jmax (1, (int) std::ceil (kCountdown - waited));
            std::fill (winL.begin(), winL.end(), 0.0f); std::fill (winR.begin(), winR.end(), 0.0f);
            VisInputs vin;
            vin.l = winL.data(); vin.r = winR.data();
            vin.sampleRate = audio->sampleRate;
            vin.dt = (float) juce::jlimit (0.001, 0.1, (now - lastWarm) / 1000.0);
            vin.bpm = bpm;
            lastWarm = now;
            warm.step (base, rig, map, vin, live);
            render (warm, err);
            if (waited >= kCountdown && seen) { rolling = true; countdown = 0; monitor->start(); }
            return;
        }
        const double at = monitor->seconds() * opt.fps;
        const auto target = juce::jmin ((juce::int64) std::floor (at), totalFrames - 1);
        const auto first = frame.load();
        if (target < first) return;
        if (! drawPicture (target, (float) (target - first + 1) / (float) opt.fps, err)) return;
        for (auto f = first; f <= target; ++f)
        {
            if (! encode (f, err)) return;
            ++frame;
        }
        repeated += target - first;
    }
    bool drawPicture (juce::int64 f, float dt, juce::String& err)
    {
        const auto& a = *audio;
        const double sr = a.sampleRate;
        const auto s0 = (juce::int64) std::llround ((double) f * sr / opt.fps);
        // what the picture hears: the newest 2048 samples at the frame's moment
        constexpr int n = VisualDriver::kSamples;
        for (int i = 0; i < n; ++i)
        {
            const auto s = s0 - n + 1 + i;
            const bool in = s >= 0 && s < a.length();
            winL[(size_t) i] = in ? a.l[(size_t) s] : 0.0f;
            winR[(size_t) i] = in ? a.r[(size_t) s] : 0.0f;
        }
        const auto& pos = a.at (s0);
        VisInputs vin;
        vin.l = winL.data(); vin.r = winR.data();
        vin.sampleRate = sr;
        vin.dt = dt;
        vin.playing = pos.playing; vin.order = pos.order; vin.row = pos.row; vin.frac = pos.frac;
        vin.bpm = bpm;
        vin.tracks = pos.tracks;
        brain.step (base, rig, map, vin, live);
        return render (brain, err);
    }
    bool render (VisualBrain& from, juce::String& err)
    {
        const auto c = from.composite();
        fbo.makeCurrentRenderingTarget();
        const bool ok = comp.draw (c, opt.width, opt.height, 0);
        if (ok) fbo.readPixels (pixels.data(), { 0, 0, opt.width, opt.height }, juce::OpenGLFrameBuffer::RowOrder::fromBottomUp);   // (JUCE 8.0.17: the row order of the old readPixels)
        fbo.releaseAsRenderingTarget();
        if (! ok) err = comp.getError();
        return ok;
    }
    // The newest picture as frame f of the video, with the sound of that frame
    bool encode (juce::int64 f, juce::String& err)
    {
        const auto& a = *audio;
        const double sr = a.sampleRate;
        const auto s0 = (juce::int64) std::llround ((double) f * sr / opt.fps);
        const auto s1 = (juce::int64) std::llround ((double) (f + 1) * sr / opt.fps);
        if (! enc.writeFrame ((const juce::uint8*) pixels.data(), f)) { err = "The video encoder stopped at frame " + juce::String (f); return false; }
        if (opt.audio && s1 > s0 && s0 < a.length())
        {
            const auto end = juce::jmin (s1, a.length());
            if (! enc.writeAudio (a.l.data() + s0, a.r.data() + s0, (int) (end - s0), s0)) { err = "The sound encoder stopped"; return false; }
        }
        return true;
    }
    void finish (const juce::String& why)
    {
        juce::String closeErr;
        const bool closed = enc.isOpen() ? enc.close (closeErr) : true;
        error = why.isNotEmpty() ? (! closed && why != "Stopped" && closeErr.isNotEmpty() ? why + ": " + closeErr : why) : (closed ? juce::String() : closeErr);
        release();
        finished = true;
        juce::MessageManager::callAsync ([cb = onFinished] { if (cb) cb(); });
    }
    void release()
    {
        if (! ready) return;
        ready = false;
        comp.release();
        fbo.release();
    }

    VisualBrain brain, warm;              // (warm: the picture during the countdown of a take)
    VisLiveState live;
    bool rolling = false;
    double waitFrom = 0.0, lastWarm = 0.0;
    VisualCompositor comp;
    juce::OpenGLFrameBuffer fbo;
    VideoEncoder enc;
    std::vector<juce::PixelARGB> pixels;
    std::array<float, VisualDriver::kSamples> winL {}, winR {};
    bool started = false, ready = false;
};

//==============================================================================
// The four formats as cards: a frame of the shape, the name and the size
class VisFormatCards : public juce::Component
{
public:
    std::function<void (int)> onChange;
    void setSelected (int i) { sel = i; repaint(); }
    int getSelected() const { return sel; }
    void paint (juce::Graphics& g) override
    {
        const auto t = visui::th();
        const auto names = VisExportSettings::formatNames(), sizes = VisExportSettings::formatSizes();
        for (int i = 0; i < 4; ++i)
        {
            const auto r = card (i).toFloat();
            const bool on = i == sel, hot = i == hover;
            g.setColour (on ? t.accent.withAlpha (0.16f) : hot ? t.raised : t.field);
            sqFill (g, r, 8.0f);
            g.setColour (on ? t.accent : t.border);
            sqDraw (g, r.reduced (on ? 1.0f : 0.5f), 8.0f, on ? 2.0f : 1.0f);
            // the shape of the picture
            VisExportSettings s; s.format = i;
            const auto sz = s.size();
            auto icon = r.withTrimmedBottom (38.0f).reduced (10.0f, 8.0f);
            const float sc = juce::jmin (icon.getWidth() / sz.x, icon.getHeight() / sz.y);
            const auto shape = juce::Rectangle<float> (sz.x * sc, sz.y * sc).withCentre (icon.getCentre());
            g.setColour (on ? t.accent : t.textDim);
            sqDraw (g, shape, 3.0f, 1.5f);
            g.setColour (on ? t.text : t.text.withAlpha (0.85f));
            g.setFont (uiFont (13.0f, true));
            g.drawText (names[i], r.withTrimmedTop (r.getHeight() - 38.0f).withHeight (18.0f), juce::Justification::centred);
            g.setColour (t.textDim);
            g.setFont (uiFont (11.0f));
            g.drawText (sizes[i], r.withTrimmedTop (r.getHeight() - 20.0f).withHeight (16.0f), juce::Justification::centred);
        }
    }
    void mouseMove (const juce::MouseEvent& e) override { const int h = at (e.getPosition()); if (h != hover) { hover = h; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = at (e.getPosition());
        if (i < 0 || ! isEnabled()) return;
        sel = i; repaint();
        if (onChange) onChange (i);
    }
private:
    juce::Rectangle<int> card (int i) const
    {
        const int gap = 8, w = (getWidth() - gap * 3) / 4;
        return { i * (w + gap), 0, w, getHeight() };
    }
    int at (juce::Point<int> p) const { for (int i = 0; i < 4; ++i) if (card (i).contains (p)) return i; return -1; }
    int sel = 0, hover = -1;
};

//==============================================================================
class VisualExportWindow : public juce::DocumentWindow, private juce::Timer
{
public:
    VisualExportWindow (VisualDirector& d, VisRenderAudioFn renderFn)
        : juce::DocumentWindow ("Export video", Config::get().theme().window, juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton),
          director (d), render (std::move (renderFn))
    {
        setUsingNativeTitleBar (true);
        content = new Content (*this);
        setContentOwned (content, false);
        setResizable (true, false);
        setResizeLimits (980, 640, 4000, 3000);
        addKeyListener (&floatwin::keys());
        centreWithSize (1180, 720);
        startTimerHz (30);
    }
    ~VisualExportWindow() override
    {
        stopTimer();
        clearContentComponent();   // (the preview goes first: its OpenGL thread still asks for the export job)
        endTake();
    }
    VisMonitorFn playMonitor;                 // (set by VisualSynth) plays the sound of a take aloud
    std::function<void()> cameraDone;         // (set by VisualSynth) after a take with a camera that was on already

    void closeButtonPressed() override
    {
        if (isRunning()) { stopExport(); closeWhenDone = true; return; }
        setVisible (false);
    }

    // The settings in the window, and changing them (the tests)
    VisExportSettings getSettings() const { return content->read(); }
    void setSettings (const VisExportSettings& s) { content->write (s); }
    bool isRunning() const { const juce::ScopedLock sl (jobLock); return job != nullptr && ! job->finished; }
    juce::String getStatus() const { return content->status; }
    juce::Component& getContent() { return *content; }
    VisualView& getView() { return content->getView(); }

    // Renders the sound, then the frames. `done (ok, message)` comes on the message thread at the end.
    void startExport (std::function<void (bool, juce::String)> done = nullptr)
    {
        if (isRunning()) return;
        auto s = content->read();
        doneFn = std::move (done);
        if (s.file == juce::File()) { fail ("Choose where the video goes first"); return; }
        if (! s.file.getParentDirectory().createDirectory()) { fail ("Cannot write to " + s.file.getParentDirectory().getFullPathName()); return; }
        if (render == nullptr) { fail ("The sound cannot be rendered here"); return; }
        content->setBusy (true, "Preparing the sound...");
        // (a moment first, so that the status is painted before the sound is rendered on this thread)
        juce::Timer::callAfterDelay (60, [safe = juce::Component::SafePointer<VisualExportWindow> (this), s]
        {
            if (safe != nullptr) safe->run (s);
        });
    }
    void stopExport() { const juce::ScopedLock sl (jobLock); if (job != nullptr) job->cancel = true; }
    double progress() const { const juce::ScopedLock sl (jobLock); return job != nullptr && job->totalFrames > 0 ? (double) job->frame.load() / (double) job->totalFrames : 0.0; }

private:
    //==========================================================================
    class Content : public juce::Component
    {
    public:
        explicit Content (VisualExportWindow& w) : owner (w), view (w.director)
        {
            const auto t = visui::th();
            formats.onChange = [this] (int) { changed(); };
            fps.setItems ({ "30 fps", "60 fps" });
            quality.setItems ({ "Small", "High", "Best" });
            part.setItems ({ "Whole song", "Selection", "4-bar loop" });
            shown.setItems ({ "First 5 s", "Whole video", "Every section" });
            place.setItems ({ "Top", "Middle", "Bottom" });
            for (auto* c : { &fps, &quality, &part, &shown, &place }) { c->onChange = [this] (int) { changed(); }; addAndMakeVisible (*c); }
            sound.setButtonText ("Sound (AAC 192 kbit/s)");
            textOn.setButtonText ("Title and artist over the picture");
            for (auto* b : { &sound, &textOn }) { b->onClick = [this] { changed(); }; addAndMakeVisible (*b); }
            for (auto* e : { &title, &artist, &path })
            {
                e->setFont (uiFont (13.0f));
                e->onTextChange = [this] { changed(); };
                addAndMakeVisible (*e);
            }
            title.setTextToShowWhenEmpty ("Title", t.textDim);
            artist.setTextToShowWhenEmpty ("Artist", t.textDim);
            browse.setButtonText ("Browse...");
            browse.onClick = [this] { choose(); };
            cancel.setButtonText ("Cancel");
            cancel.onClick = [this] { if (owner.isRunning()) owner.stopExport(); else owner.closeButtonPressed(); };
            go.setButtonText ("Render video");
            go.setColour (juce::TextButton::buttonColourId, t.accent);
            go.setColour (juce::TextButton::textColourOffId, t.accentText);
            go.onClick = [this] { owner.startExport(); };
            showFile.setButtonText ("Show the file");
            showFile.onClick = [this] { if (lastFile.existsAsFile()) lastFile.revealToUser(); };
            for (auto* b : { &browse, &cancel, &go, &showFile }) addAndMakeVisible (*b);
            showFile.setVisible (false);   // (until there is a video)
            addAndMakeVisible (formats);

            // the defaults: the song's own text, a file named after the song in the Videos folder
            VisExportSettings s;
            auto& song = w.director.getSong();
            juce::String name;
            {
                const juce::ScopedLock sl (song.lock);
                s.text = song.visualRig.text;
                name = song.title;
            }
            if (s.text.title.isEmpty() && name != "Untitled") s.text.title = name;
            const auto safe = juce::File::createLegalFileName (name.isEmpty() ? juce::String ("M-Track3r video") : name);
            s.file = juce::File::getSpecialLocation (juce::File::userMoviesDirectory).getChildFile (safe + ".mp4");
            write (s);

            // the preview: the picture of now with the text of the video; while exporting, the newest frame of the video
            view.source = [this] (VisComposite& c)
            {
                director().copyComposite (c);
                const double ms = juce::Time::getMillisecondCounterHiRes();
                const float step = lastDraw > 0.0 ? (float) juce::jlimit (0.0, 6.0, (ms - lastDraw) * 0.06) : 1.0f;
                lastDraw = ms;
                if (! c.frozen) { c.a.step = step; c.b.step = step; }
                c.textAlpha = previewText.load() ? 1.0f : 0.0f;
                return true;
            };
            view.glWork = [this] (VisualCompositor& comp, int w, int h)
            {
                std::shared_ptr<VisExportJob> j;
                { const juce::ScopedLock sl (owner.jobLock); j = owner.job; }
                return j != nullptr && j->work (comp, w, h, 60.0);
            };
            view.onGLClosing = [this]
            {
                std::shared_ptr<VisExportJob> j;
                { const juce::ScopedLock sl (owner.jobLock); j = owner.job; }
                if (j != nullptr) j->contextClosing();
            };
            addAndMakeVisible (view);
            changed();
        }

        VisExportSettings read() const
        {
            VisExportSettings s;
            s.format = formats.getSelected();
            s.fps = fps.getSelected() == 0 ? 30 : 60;
            s.quality = quality.getSelected();
            s.part = part.getSelected();
            s.sound = sound.getToggleState();
            s.text.on = textOn.getToggleState();
            s.text.title = title.getText().trim();
            s.text.artist = artist.getText().trim();
            s.text.shown = shown.getSelected();
            s.text.place = place.getSelected();
            s.file = pathFile();
            s.width = testW; s.height = testH;
            return s;
        }
        void write (const VisExportSettings& s)
        {
            formats.setSelected (juce::jlimit (0, 3, s.format));
            fps.setSelected (s.fps >= 60 ? 1 : 0);
            quality.setSelected (juce::jlimit (0, 2, s.quality));
            part.setSelected (juce::jlimit (0, 2, s.part));
            sound.setToggleState (s.sound, juce::dontSendNotification);
            textOn.setToggleState (s.text.on, juce::dontSendNotification);
            title.setText (s.text.title, false);
            artist.setText (s.text.artist, false);
            shown.setSelected (juce::jlimit (0, 2, s.text.shown));
            place.setSelected (juce::jlimit (0, 2, s.text.place));
            path.setText (s.file.getFullPathName(), false);
            testW = s.width; testH = s.height;
            changed();
        }
        void setBusy (bool b, const juce::String& say)
        {
            busy = b;
            status = say;
            for (juce::Component* c : { (juce::Component*) &formats, (juce::Component*) &fps, (juce::Component*) &quality, (juce::Component*) &part,
                                        (juce::Component*) &sound, (juce::Component*) &textOn, (juce::Component*) &title, (juce::Component*) &artist,
                                        (juce::Component*) &shown, (juce::Component*) &place, (juce::Component*) &path, (juce::Component*) &browse, (juce::Component*) &go })
                c->setEnabled (! b);
            cancel.setButtonText (b ? "Stop" : "Cancel");
            if (b) showFile.setVisible (false);
            repaint();
        }
        void finished (bool ok, const juce::String& say, const juce::File& f)
        {
            setBusy (false, say);
            failed = ! ok;
            lastFile = f;
            showFile.setVisible (ok);
            resized();
        }
        void tick()
        {
            // the length and the size, again when the song changed
            if (! busy && ++ticks % 15 == 0) estimate();
            if (busy) { repaint (progressR); repaint (statusR); }
        }

        void paint (juce::Graphics& g) override
        {
            const auto t = visui::th();
            g.fillAll (t.window);
            visui::box (g, left);
            for (auto& c : captions) visui::caption (g, c.first, c.second);
            g.setColour (t.textDim);
            g.setFont (uiFont (12.0f));
            g.drawFittedText (usesCamera ? "The picture uses the camera: after a 3 second countdown the song plays aloud once and is recorded live, with what the camera sees."
                                         : "The sound is rendered offline first, then every frame is drawn at the size of the video: it does not have to keep up with the screen.",
                              noteR, juce::Justification::topLeft, 2, 1.0f);
            // estimate, progress, status
            g.setColour (t.text);
            g.setFont (uiFont (13.0f));
            g.drawText (estimateText, estimateR, juce::Justification::centredLeft, true);
            const auto pr = progressR.toFloat();
            g.setColour (t.field);
            sqFill (g, pr, pr.getHeight() * 0.5f);
            const double p = busy ? owner.progress() : (failed || status.isEmpty() ? 0.0 : 1.0);
            if (p > 0.0)
            {
                g.setColour (failed ? t.danger : t.accent);
                sqFill (g, pr.withWidth (juce::jmax (pr.getHeight(), (float) (pr.getWidth() * p))), pr.getHeight() * 0.5f);
            }
            g.setColour (failed ? t.danger : t.textDim);
            g.setFont (uiFont (12.5f));
            juce::String line = status;
            if (busy && owner.isRunning())
            {
                const auto j = owner.currentJob();
                if (j != nullptr) line = "Frame " + juce::String (j->frame.load()) + " of " + juce::String (j->totalFrames) + "   (" + juce::String (juce::roundToInt (p * 100.0)) + " %)";
                if (j != nullptr && j->monitor != nullptr)
                    line = j->countdown > 0 ? "Get ready: recording starts in " + juce::String (j->countdown.load()) + "..."
                                            : j->frame > 0 ? "RECORDING   " + timeText ((double) j->frame.load() / j->opt.fps) + " of " + timeText ((double) j->totalFrames / j->opt.fps)
                                                           : juce::String ("Get ready...");
            }
            g.drawText (line, statusR, juce::Justification::centredLeft, true);
            // the frame around the preview
            g.setColour (t.border);
            sqDraw (g, view.getBounds().toFloat().expanded (1.5f), 4.0f);
            g.setColour (t.textDim);
            g.setFont (uiFont (12.0f));
            g.drawText (previewNote, previewNoteR, juce::Justification::centred, true);
        }

        void resized() override
        {
            captions.clear();
            auto r = getLocalBounds().reduced (16);
            auto bottom = r.removeFromBottom (36);
            go.setBounds (bottom.removeFromRight (150));
            bottom.removeFromRight (8);
            cancel.setBounds (bottom.removeFromRight (100));
            bottom.removeFromRight (8);
            showFile.setBounds (showFile.isVisible() ? bottom.removeFromRight (130) : juce::Rectangle<int>());
            bottom.removeFromRight (12);
            statusR = bottom.removeFromTop (18);
            progressR = bottom.removeFromBottom (8);
            r.removeFromBottom (14);

            left = r.removeFromLeft (juce::jmin (520, r.getWidth() / 2 - 10));
            r.removeFromLeft (16);
            auto in = left.reduced (16);
            auto cap = [&] (const juce::String& text) { captions.push_back ({ text, in.removeFromTop (18) }); in.removeFromTop (6); };
            cap ("Format");
            formats.setBounds (in.removeFromTop (104)); in.removeFromTop (12);
            auto row = in.removeFromTop (18);
            captions.push_back ({ "Frames", row.removeFromLeft (130) });
            captions.push_back ({ "Quality", row });
            in.removeFromTop (6);
            row = in.removeFromTop (28);
            fps.setBounds (row.removeFromLeft (fps.wantedWidth()));
            row.removeFromLeft (130 - fps.wantedWidth());
            quality.setBounds (row.removeFromLeft (quality.wantedWidth()));
            in.removeFromTop (12);
            cap ("Part of the song");
            part.setBounds (in.removeFromTop (28).withWidth (part.wantedWidth())); in.removeFromTop (8);
            sound.setBounds (in.removeFromTop (24)); in.removeFromTop (12);
            cap ("Text");
            textOn.setBounds (in.removeFromTop (24)); in.removeFromTop (6);
            row = in.removeFromTop (28);
            title.setBounds (row.removeFromLeft (row.getWidth() / 2 - 4));
            row.removeFromLeft (8);
            artist.setBounds (row);
            in.removeFromTop (8);
            row = in.removeFromTop (28);
            shown.setBounds (row.removeFromLeft (shown.wantedWidth()));
            row.removeFromLeft (14);
            place.setBounds (row.removeFromLeft (place.wantedWidth()));
            in.removeFromTop (12);
            cap ("File");
            row = in.removeFromTop (28);
            browse.setBounds (row.removeFromRight (96));
            row.removeFromRight (8);
            path.setBounds (row);
            in.removeFromTop (10);
            estimateR = in.removeFromTop (20);
            in.removeFromTop (6);
            noteR = in.removeFromTop (34);

            // the preview, in the shape of the video
            previewNoteR = r.removeFromBottom (20);
            r.removeFromBottom (6);
            const auto sz = read().size();
            const double sc = juce::jmin ((double) r.getWidth() / sz.x, (double) r.getHeight() / sz.y);
            const int w = juce::roundToInt (sz.x * sc) & ~3, h = juce::roundToInt (sz.y * sc) & ~3;
            view.setBounds (juce::Rectangle<int> (w, h).withCentre (r.getCentre()));
            makeText();
            repaint();
        }

        juce::String status;
        VisualView& getView() { return view; }

    private:
        VisualDirector& director() { return owner.director; }
        juce::File pathFile() const
        {
            const auto p = path.getText().trim();
            if (p.isEmpty() || ! juce::File::isAbsolutePath (p)) return {};
            auto f = juce::File (p);
            return f.hasFileExtension ("mp4") ? f : f.withFileExtension ("mp4");
        }
        void choose()
        {
            chooser = std::make_unique<juce::FileChooser> ("Save the video as", pathFile() != juce::File() ? pathFile() : juce::File::getSpecialLocation (juce::File::userMoviesDirectory), "*.mp4");
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                                  [this] (const juce::FileChooser& fc)
                                  {
                                      const auto f = fc.getResult();
                                      if (f != juce::File()) { path.setText (f.withFileExtension ("mp4").getFullPathName(), false); changed(); }
                                  });
        }
        void changed()
        {
            const auto s = read();
            const bool t = s.text.on && (s.text.title.isNotEmpty() || s.text.artist.isNotEmpty());
            previewText = t;
            for (juce::Component* c : { (juce::Component*) &title, (juce::Component*) &artist, (juce::Component*) &shown, (juce::Component*) &place })
                c->setAlpha (s.text.on ? 1.0f : 0.5f);
            previewNote = "Preview " + juce::String (s.size().x) + " x " + juce::String (s.size().y) + (t ? "  (the text is shown all the time here)" : "");
            estimate();
            resized();
        }
        void makeText()
        {
            const auto s = read();
            if (view.getWidth() < 4) return;
            const auto* disp = juce::Desktop::getInstance().getDisplays().getDisplayForRect (view.getScreenBounds());
            const float scale = disp != nullptr ? (float) disp->scale : 1.0f;
            view.setTextImage (s.text.on ? visTextImage (s.text, juce::roundToInt (view.getWidth() * scale), juce::roundToInt (view.getHeight() * scale)) : juce::Image());
        }
        // How long the part is, and about how big the file gets
        void estimate()
        {
            const auto s = read();
            double seconds = 0.0;
            juce::String what;
            {
                auto& song = director().getSong();
                auto& engine = director().getEngine();
                const juce::ScopedLock sl (song.lock);
                const auto map = VisSongMap::build (song);
                usesCamera = visExportUsesCamera (song.visual, song.visualRig);
                const double spb = 60.0 / juce::jmax (1.0, (double) song.bpm);
                if (s.part == 1)
                {
                    const int a = engine.loopFrom.load(), b = engine.loopTo.load();
                    if (a < 0 || b < a || b >= (int) map.orderBeats.size()) what = "No selection: set the loop brace in the lane view";
                    else { for (int i = a; i <= b; ++i) seconds += map.orderBeats[(size_t) i] * spb; what = "Order " + juce::String (a) + " to " + juce::String (b); }
                }
                else if (s.part == 2)
                {
                    seconds = 16.0 * spb;
                    const int o = juce::jlimit (0, juce::jmax (0, (int) map.orderStart.size() - 1), engine.getOrderPos());
                    what = "4 bars from order " + juce::String (o);
                }
                else { seconds = map.total * spb + 3.0; what = "The whole song"; }
            }
            go.setButtonText (usesCamera ? "Record with camera" : "Render video");
            repaint (noteR);
            if (seconds <= 0.0) { estimateText = what; repaint (estimateR); return; }
            const double mb = ((double) s.videoKbps() + (s.sound ? 192.0 : 0.0)) * seconds / 8.0 / 1000.0;
            estimateText = what + "  -  " + timeText (seconds) + "  -  about " + (mb < 10.0 ? juce::String (mb, 1) : juce::String (juce::roundToInt (mb))) + " MB  ("
                           + juce::String (s.videoKbps() / 1000.0, 1) + " Mbit/s)";
            repaint (estimateR);
        }
        static juce::String timeText (double sec)
        {
            const int s = juce::roundToInt (sec);
            return juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2);
        }

        VisualExportWindow& owner;
        VisFormatCards formats;
        VisChips fps, quality, part, shown, place;
        juce::ToggleButton sound, textOn;
        juce::TextEditor title, artist, path;
        juce::TextButton browse, cancel, go, showFile;
        std::unique_ptr<juce::FileChooser> chooser;
        VisualView view;
        std::vector<std::pair<juce::String, juce::Rectangle<int>>> captions;
        juce::Rectangle<int> left, estimateR, noteR, progressR, statusR, previewNoteR;
        juce::String estimateText, previewNote;
        juce::File lastFile;
        std::atomic<bool> previewText { false };
        double lastDraw = 0.0;              // (OpenGL thread)
        bool busy = false, failed = false, usesCamera = false;
        int ticks = 0, testW = 0, testH = 0;
    };

    //==========================================================================
    std::shared_ptr<VisExportJob> currentJob() const { const juce::ScopedLock sl (jobLock); return job; }
    void timerCallback() override
    {
        director.update();
        content->tick();
        // a take that was stopped or whose song is over gives the sound back, also when the preview is not drawn (minimised)
        if (monitor != nullptr)
            if (const auto j = currentJob(); j != nullptr && ! j->finished && (j->cancel || monitor->seconds() > (double) j->totalFrames / j->opt.fps + 0.5))
                monitor->detach();
    }
    // After a take: the sound back to the program, and the camera off again when the take turned it on
    void endTake()
    {
        if (monitor != nullptr) monitor->detach();
        if (openedCamera) { openedCamera = false; VisCamera::get().stop(); }
        else if (cameraWasUsed && cameraDone) cameraDone();
        cameraWasUsed = false;
    }
    void fail (const juce::String& why)
    {
        endTake();
        content->finished (false, why, {});
        if (doneFn) { auto f = std::move (doneFn); doneFn = nullptr; f (false, why); }
    }

    // (message thread) The sound first, then the frames on the OpenGL thread of the preview
    void run (VisExportSettings s)
    {
        auto& song = director.getSong();
        auto& engine = director.getEngine();
        auto j = std::make_shared<VisExportJob>();
        j->set = s;
        int fromOrder = 0;
        std::function<bool (int, int, double)> keep = [] (int, int, double) { return true; };
        {
            const juce::ScopedLock sl (song.lock);
            j->base = song.visual;
            j->rig = song.visualRig;
            j->map = VisSongMap::build (song);
            j->bpm = (float) song.bpm;
        }
        j->rig.text = s.text;
        const int orders = (int) j->map.orderStart.size();
        if (orders == 0) { fail ("The song has no patterns in its order list"); return; }
        if (s.part == 1)
        {
            const int a = engine.loopFrom.load(), b = engine.loopTo.load();
            if (a < 0 || b < a || b >= orders) { fail ("There is no selection: set the loop brace in the lane view first"); return; }
            fromOrder = a;
            keep = [a, b] (int o, int, double) { return o >= a && o <= b; };
        }
        else if (s.part == 2)
        {
            fromOrder = juce::jlimit (0, orders - 1, engine.getOrderPos());
            const auto map = j->map;
            const double start = map.orderStart[(size_t) fromOrder];
            keep = [map, start, fromOrder] (int o, int r, double f) { return o >= fromOrder && map.beatOf (o, r, f) - start < 16.0; };
        }
        auto audio = std::make_shared<VisExportAudio>();
        juce::String err;
        if (! render (fromOrder, keep, s.part == 0, *audio, err)) { fail (err.isNotEmpty() ? err : "The sound could not be rendered"); return; }
        if (audio->length() < 1) { fail ("The song gave no sound to make a video of"); return; }
        // a cut part ends with a short fade, without a click
        if (s.part != 0)
        {
            const int fadeN = (int) juce::jmin<juce::int64> (audio->length(), (juce::int64) (audio->sampleRate * 0.02));
            for (int i = 0; i < fadeN; ++i)
            {
                const auto k = (size_t) (audio->length() - fadeN + i);
                const float g = 1.0f - (float) (i + 1) / (float) fadeN;
                audio->l[k] *= g; audio->r[k] *= g;
            }
        }
        const bool take = visExportUsesCamera (j->base, j->rig);
        if (take)
        {
            auto& cam = VisCamera::get();
            cameraWasUsed = true;
            if (! cam.active() && ! cam.isOn())   // ("Record with camera" turns it on)
            {
                if (! cam.start (cam.getChosen())) { fail (cam.getError()); return; }
                openedCamera = true;
            }
        }
        const auto sz = s.size();
        j->opt.width = sz.x & ~1; j->opt.height = sz.y & ~1;
        j->opt.fps = s.fps;
        j->opt.videoKbps = s.videoKbps();
        j->opt.audio = s.sound;
        j->opt.sampleRate = (int) audio->sampleRate;
        j->audio = audio;
        j->totalFrames = juce::jmax<juce::int64> (1, (juce::int64) std::ceil ((double) audio->length() / audio->sampleRate * s.fps));
        j->textImage = s.text.on ? visTextImage (s.text, j->opt.width, j->opt.height) : juce::Image();
        if (take)
        {
            monitor = playMonitor != nullptr ? playMonitor (audio) : nullptr;
            if (monitor == nullptr) monitor = std::make_unique<VisSilentMonitor>();
            j->monitor = monitor.get();
        }
        const auto started = juce::Time::getMillisecondCounterHiRes();
        auto* jp = j.get();
        j->onFinished = [safe = juce::Component::SafePointer<VisualExportWindow> (this), jp, started, file = s.file]
        {
            if (safe == nullptr) return;
            auto& w = *safe;
            w.endTake();
            const bool ok = jp->error.isEmpty();
            juce::String say;
            if (ok)
            {
                const double sec = (double) jp->totalFrames / jp->opt.fps;
                say = "Saved " + file.getFileName() + "  -  " + juce::String (jp->opt.width) + " x " + juce::String (jp->opt.height) + ", " + juce::String (jp->opt.fps)
                      + " fps, " + juce::String (sec, 1) + " s, " + juce::String ((double) file.getSize() / 1048576.0, 1) + " MB, made in "
                      + juce::String ((juce::Time::getMillisecondCounterHiRes() - started) / 1000.0, 1) + " s";
                if (jp->monitor != nullptr)
                {
                    say = "Recorded " + file.getFileName() + "  -  " + juce::String (jp->opt.width) + " x " + juce::String (jp->opt.height) + ", " + juce::String (sec, 1) + " s";
                    if (jp->repeated > jp->totalFrames / 10) say << "  (choose 30 fps or a smaller format: " << juce::roundToInt (100.0 * (double) jp->repeated.load() / (double) jp->totalFrames) << " % of the frames were late)";
                }
            }
            else
            {
                say = jp->error;
                if (say.containsChar ('\n'))
                {
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Export video", say);
                    say = say.upToFirstOccurrenceOf ("\n", false, false).trim();
                }
                file.deleteFile();   // (an unfinished video does not play)
            }
            w.content->finished (ok, say, ok ? file : juce::File());
            if (w.doneFn) { auto f = std::move (w.doneFn); w.doneFn = nullptr; f (ok, say); }
            if (w.closeWhenDone) { w.closeWhenDone = false; w.setVisible (false); }
        };
        s.file.deleteFile();
        content->setBusy (true, take ? "Get ready..." : "Drawing the frames...");
        const juce::ScopedLock sl (jobLock);
        job = j;
    }

    VisualDirector& director;
    VisRenderAudioFn render;
    std::unique_ptr<VisMonitor> monitor;      // (before `job`, which points at it)
    bool openedCamera = false, cameraWasUsed = false;
    Content* content = nullptr;
    mutable juce::CriticalSection jobLock;
    std::shared_ptr<VisExportJob> job;
    std::function<void (bool, juce::String)> doneFn;
    bool closeWhenDone = false;
};
} // namespace tk
