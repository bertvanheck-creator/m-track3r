// TechnoFilm.inc - included at the end of MainComponent.cpp after LessonFilm.inc (dev only)
// `--shot-techno <dir> --techno-script <file.json>`: the raw material of the tutorial "Minimal techno from scratch" (tutorial-techno/film.py puts it together). One take without
// a cut, as --shot-lesson, but what is done is read from a script (tutorial-techno/take.py writes it): new synths, dials that turn, notes, effects, lanes. What the engine
// plays meanwhile is written down, so what is heard is what is done.
//   * take.wav (48 kHz), techno.json (the mouse, the clicks, the keys, the places of what is used), song.tkr
//   * plate_<from>.mp4 with --techno-range a,b (s); stills with --techno-stills a,b,c (still_<t>.png)
// --techno-scale f, --techno-fps n; --techno-vj a,b: the looks of the Visual synth over a finished song instead

void MainComponent::makeTechno (const juce::File& dir, const juce::File& script)
{
    dir.createDirectory();
    const auto args = juce::JUCEApplication::getCommandLineParameterArray();
    auto arg = [args] (const char* name) { const int i = args.indexOf (name); return i >= 0 && i + 1 < args.size() ? args[i + 1].unquoted().trim() : juce::String(); };
    juce::StringArray said;
    auto log = [dir, &said] (const juce::String& s) { if (said.contains (s)) return; said.add (s); dir.getChildFile ("techno.txt").appendText (s + "\n"); };
    if (arg ("--techno-vj").isNotEmpty())   // the Visual synth over the finished song: --techno-script <song.tkr> --techno-vj 24,4 [--techno-vj-size 1920x1080]
    {
        loadFile (script); deviceManager.removeAudioCallback (&diag); deviceManager.removeAudioCallback (&player);
        auto looks = std::make_shared<std::vector<int>>(); for (const auto& n : juce::StringArray::fromTokens (arg ("--techno-vj"), ",", "")) looks->push_back (n.getIntValue());
        auto& vs = visualSynth(); vs.showWindow (false);
        const int offX = juce::Desktop::getInstance().getDisplays().getTotalBounds (true).getRight() + 200;
        if (auto* win = vs.getWindow()) win->setBounds (offX, 40, 1500, 900);
        vs.showExport (false); auto* ex = vs.getExport();
        if (ex == nullptr) { log ("no export window"); juce::JUCEApplication::getInstance()->quit(); return; }
        ex->setBounds (offX, 60, 1240, 760);
        auto chain = std::make_shared<std::function<void (int)>>(); std::weak_ptr<std::function<void (int)>> weak = chain;
        *chain = [this, ex, dir, looks, weak] (int k)
        {
            auto self = weak.lock();
            if (k >= (int) looks->size() || self == nullptr)
            { dir.getChildFile ("techno.txt").appendText ("looks done\n"); juce::Timer::callAfterDelay (800, [this] { visuals.reset(); juce::JUCEApplication::getInstance()->quit(); }); return; }
            {
                const juce::ScopedLock sl (song.lock);
                song.visualRig = {}; song.visualRig.mode = 0; song.visualRig.text = {};
                auto v = visPreset ((*looks)[(size_t) k]); v.set (vpQuality, 2.0f); v.set (vpAuto, 0.0f); v.set (vpFlash, 0.0f); song.visual = v;
            }
            auto s = ex->getSettings(); s.format = 0; s.fps = 60; s.quality = 2; s.part = 0; s.sound = false; s.text = {}; s.width = 1920; s.height = 1080;
            s.file = dir.getChildFile ("vj_" + juce::String ((*looks)[(size_t) k]) + ".mp4"); ex->setSettings (s);
            juce::Timer::callAfterDelay (k == 0 ? 3000 : 500, [ex, dir, self, k]
            {
                ex->startExport ([dir, self, k] (bool ok, juce::String say) { dir.getChildFile ("techno.txt").appendText ("look " + juce::String (ok ? "ok " : "FAILED ") + say + "\n"); juce::Timer::callAfterDelay (300, [self, k] { (*self) (k + 1); }); });
            });
        };
        promoChain = chain; (*chain) (0); return;
    }
    const auto plan = juce::JSON::parse (script);
    const auto* todo = plan["acts"].getArray();
    if (todo == nullptr) { log ("no script"); juce::JUCEApplication::getInstance()->quit(); return; }
    static constexpr double sr = 48000.0;
    const double total = (double) plan["total"];
    const int SW = plan.hasProperty ("w") ? (int) plan["w"] : 1440, SH = plan.hasProperty ("h") ? (int) plan["h"] : 664;
    const int laneH = plan.hasProperty ("laneH") ? (int) plan["laneH"] : 44;
    const int fps = arg ("--techno-fps").isNotEmpty() ? arg ("--techno-fps").getIntValue() : 60;
    const float scale = arg ("--techno-scale").isNotEmpty() ? arg ("--techno-scale").getFloatValue() : 2.0f;
    const auto range = juce::StringArray::fromTokens (arg ("--techno-range"), ",", "");
    const double from = range.size() == 2 ? range[0].getDoubleValue() : 0.0, to = range.size() == 2 ? range[1].getDoubleValue() : 0.0;   // (no range: the sound only)
    std::vector<double> stills;
    for (const auto& s : juce::StringArray::fromTokens (arg ("--techno-stills"), ",", "")) if (s.isNotEmpty()) stills.push_back (s.getDoubleValue());

    auto& cfg = Config::get();   // (in memory only: a run with --shot... never saves)
    cfg.smoothScroll = true; grid.smooth = true; cfg.keyLayout = 0; cfg.topHidden = false; cfg.keyjazz = true; cfg.startupTemplate = {}; cfg.recordVelocity = false;
    cfg.scheme = "Prism"; cfg.patternBg = 0; cfg.chordColour = 0; applyConfig(); synfx::refreshSkin(); sampleView.refresh();
    if (auto* w = getTopLevelComponent()) w->setSize (SW, SH + 31);
    setSize (SW, SH); resized();
    deviceManager.removeAudioCallback (&diag); deviceManager.removeAudioCallback (&player);
    loadDemo (5); engine.stop(); engine.endOnWrap = true; markClean();
    juce::Random::getSystemRandom().setSeed (20);
    engine.filmClock = true; live.prepareToPlay (200, sr);
    sampleView.setLookAndFeel (&laf);
    grid.follow = false; followToggle.setToggleState (false, juce::dontSendNotification);
    const auto strike = grid.onKeyStrike; int soft = -1;
    grid.onKeyStrike = [&soft] (int) { return soft; };   // (notes that are put in while the loop plays are hardly heard by themselves)

    juce::Array<juce::var> jClicks, jKeys, jRects, jMouse;
    auto num = [] (std::initializer_list<double> v) { juce::Array<juce::var> a; for (double d : v) a.add (std::round (d * 1000.0) / 1000.0); return juce::var (a); };

    // ---- the tool windows over the main window
    struct Win { juce::Component* c = nullptr; juce::String title; juce::Point<int> at; double t0 = 0.0, t1 = 1.0e9; };
    std::vector<Win> wins;
    std::vector<std::unique_ptr<juce::Component>> made;
    static constexpr int kTitle = 30;
    const int synthW = plan.hasProperty ("synthW") ? (int) plan["synthW"] : 1180, synthH = plan.hasProperty ("synthH") ? (int) plan["synthH"] : SH - kTitle - 8;
    auto openWin = [&] (juce::Component* c, const juce::String& title, double t, juce::Point<int> at) { Win w; w.c = c; w.title = title; w.at = at; w.t0 = t; wins.push_back (w); };
    auto topWin = [&] () -> juce::Component* { for (size_t i = wins.size(); i-- > 0;) if (wins[i].t1 > 1.0e8) return wins[i].c; return nullptr; };
    auto shutTop = [&] (double t) { for (size_t i = wins.size(); i-- > 0;) if (wins[i].t1 > 1.0e8) { wins[i].t1 = t; return; } };

    // ---- places on the virtual screen
    auto place = [&] (juce::Component* c) -> juce::Rectangle<double>
    {
        if (c == nullptr) { log ("a place is missing"); return { 700.0, 400.0, 10.0, 10.0 }; }
        for (auto& w : wins) if (w.t1 > 1.0e8 && (w.c == c || w.c->isParentOf (c))) return (w.c->getLocalArea (c, c->getLocalBounds()) + w.at).toDouble();
        return getLocalArea (c, c->getLocalBounds()).toDouble();
    };
    std::function<void (juce::Component&, const std::function<bool (juce::Component&)>&)> each = [&] (juce::Component& root, const std::function<bool (juce::Component&)>& f)
    { for (auto* k : root.getChildren()) if (k->isVisible()) { if (! f (*k)) return; each (*k, f); } };
    auto rootOf = [&] (const juce::String& n) -> juce::Component*
    {
        if (n == "inst") return &instList;
        if (n == "order") return &orderList;
        if (n == "info") return &info;
        if (n == "synth") return &sampleView;
        if (n == "mixer") return &mixer;
        if (n == "auto") return &autoView;
        if (n == "lanes") return &laneView;
        if (n == "grid") return &grid;
        if (n == "win") return topWin();
        if (n.startsWith ("strip:")) return mixer.stripOf (n.fromFirstOccurrenceOf (":", false, false).getIntValue());
        return this;
    };
    auto button = [&] (juce::Component* root, const juce::String& text) -> juce::Button*
    {
        juce::Button* hit = nullptr; juce::StringArray have;
        if (root != nullptr) each (*root, [&] (juce::Component& c) { if (auto* b = dynamic_cast<juce::Button*> (&c)) { have.add (b->getButtonText()); if (hit == nullptr && b->getButtonText() == text) hit = b; } return hit == nullptr; });
        if (hit == nullptr) log ("no button " + text + " (" + have.joinIntoString (", ") + ")");
        return hit;
    };
    auto nth = [&] (juce::Component* root, int n, bool box) -> juce::Component*   // the n-th slider or choice box in the order they were made
    {
        juce::Component* hit = nullptr; int k = 0;
        if (root != nullptr) each (*root, [&] (juce::Component& c) { if (box ? dynamic_cast<juce::ComboBox*> (&c) != nullptr : dynamic_cast<juce::Slider*> (&c) != nullptr) if (k++ == n) hit = &c; return hit == nullptr; });
        if (hit == nullptr) log ("no " + juce::String (box ? "box " : "slider ") + juce::String (n));
        return hit;
    };
    auto strip = [&] (const juce::String& name) -> juce::Slider*   // a slider of the strip under the cards
    {
        juce::Slider* hit = nullptr;
        each (sampleView, [&] (juce::Component& c) { if (dynamic_cast<QuickStrip*> (c.getParentComponent()) != nullptr) if (auto* s = dynamic_cast<juce::Slider*> (&c)) if (s->getName() == name) hit = s; return hit == nullptr; });
        if (hit == nullptr) log ("no strip " + name);
        return hit;
    };
    auto control = [&] (const juce::var& a) -> juce::Component*   // what an action works on
    {
        if (a.hasProperty ("strip")) return strip (a["strip"].toString());
        if (a.hasProperty ("key")) { auto* c = sampleView.filmCtl (a["key"].toString()); if (c == nullptr) log ("no control " + a["key"].toString()); return c; }
        if (a["root"].toString() == "master")   // the fader of the master
        { juce::Component* hit = nullptr; each (mixer, [&] (juce::Component& c) { if (dynamic_cast<juce::Slider*> (&c) != nullptr && c.findParentComponentOfClass<MixerStrip>() == nullptr) hit = &c; return hit == nullptr; }); return hit; }
        if (a.hasProperty ("slider")) return nth (rootOf (a["root"].toString()), (int) a["slider"], false);
        if (a.hasProperty ("box")) return nth (rootOf (a["root"].toString()), (int) a["box"], true);
        return button (rootOf (a["root"].toString()), a["text"].toString());
    };

    // ---- the script
    struct Act { double t; std::function<void()> f; };
    struct Turn { double t0, t1; std::function<void (double)> f; bool done = false; };
    std::vector<Act> acts;
    std::vector<std::shared_ptr<Turn>> turns;
    double now = 0.0;
    auto at = [&] (double t, std::function<void()> f) { acts.push_back ({ t, std::move (f) }); };
    juce::Point<double> mouse { 900.0, 420.0 }, mFrom, mTo;
    double m0 = -1.0, m1 = -1.0;
    bool down = false;
    auto tween = [] (double q) { q = juce::jlimit (0.0, 1.0, q); return q * q * q * (q * (q * 6.0 - 15.0) + 10.0); };
    using Where = std::function<juce::Point<double>()>;
    using Area = std::function<juce::Rectangle<double>()>;
    auto move = [&] (double t0, double t1, Where target) { at (t0, [&, t0, t1, target] { mFrom = mouse; mTo = target(); m0 = t0; m1 = t1; }); };
    auto press = [&] (double t) { at (t, [&, t] { down = true; jClicks.add (num ({ t, mouse.x, mouse.y })); }); };
    auto release = [&] (double t) { at (t, [&] { down = false; }); };
    auto click = [&] (double t, Where target, std::function<void()> f, double travel)
    { move (t - travel - 0.06, t - 0.06, target); press (t); at (t + 0.02, std::move (f)); release (t + 0.12); };
    auto note = [&] (double t, const juce::String& name, Area r, const juce::String& val = {})   // a place that is used (the film can light it)
    {
        at (t, [&, t, name, r, val]
        {
            const auto q = r(); auto* o = new juce::DynamicObject();
            o->setProperty ("t", t); o->setProperty ("name", name); o->setProperty ("r", num ({ q.getX(), q.getY(), q.getWidth(), q.getHeight() }));
            if (val.isNotEmpty()) o->setProperty ("v", val);
            jRects.add (juce::var (o));
        });
    };
    auto key = [&] (double t, const juce::String& name, double secs) { at (t, [&, t, name, secs] { juce::Array<juce::var> a; a.add (t); a.add (name); a.add (secs); jKeys.add (juce::var (a)); }); };
    auto turn = [&] (double t0, double t1, std::function<void (double)> f) { auto k = std::make_shared<Turn>(); k->t0 = t0; k->t1 = t1; k->f = std::move (f); turns.push_back (k); };
    auto mouseOn = [&] (juce::Component* c, juce::Point<double> p, juce::Point<double> downAt, bool drag, int mods = 0)
    {
        const auto o = place (c).getPosition(); const auto tm = juce::Time::getCurrentTime();
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), (p - o).toFloat(), juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | mods),
                                 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, c, c, tm, (downAt - o).toFloat(), tm, 1, drag);
    };
    auto onSlider = [&] (juce::Slider* s, double v)
    {
        const auto r = place (s); const double pos = s->getPositionOfValue (v);
        return s->getSliderStyle() == juce::Slider::LinearVertical ? juce::Point<double> (r.getCentreX(), r.getY() + pos) : juce::Point<double> (r.getX() + pos, r.getCentreY());
    };
    auto slotButton = [&] (int tr, int k) -> juce::Button*
    {
        std::vector<juce::Button*> v; FxRack* rk = nullptr;
        if (tr >= 0) { if (auto* m = mixer.stripOf (tr)) rk = &m->fxRack(); }
        else each (mixer, [&] (juce::Component& c) { if (auto* r = dynamic_cast<FxRack*> (&c)) if (c.findParentComponentOfClass<MixerStrip>() == nullptr) rk = r; return rk == nullptr; });
        if (rk != nullptr) each (*rk, [&] (juce::Component& c) { if (auto* b = dynamic_cast<juce::Button*> (&c)) v.push_back (b); return true; });
        if (k >= (int) v.size()) log ("no slot " + juce::String (tr) + "/" + juce::String (k));
        return k < (int) v.size() ? v[(size_t) k] : nullptr;
    };
    auto rackOf = [&] (int tr) -> EffectSlot* { return tr < 0 ? song.masterFx : song.tracks[tr].fx; };
    auto canvas = [&] () -> EnvelopeCanvas* { EnvelopeCanvas* c = nullptr; each (autoView, [&] (juce::Component& k) { if (c == nullptr) c = dynamic_cast<EnvelopeCanvas*> (&k); return c == nullptr; }); return c; };
    auto trackArea = [&] (int tr) { return (grid.filmTrack (tr) + getLocalPoint (&grid, juce::Point<int>())).toDouble(); };
    auto bpmBox = [&] () -> juce::Slider* { juce::Slider* s = nullptr; each (info, [&] (juce::Component& c) { if (s == nullptr) s = dynamic_cast<juce::Slider*> (&c); return s == nullptr; }); return s; };
    auto chipsNow = [&] () -> GrooveTrackChips* { GrooveTrackChips* g = nullptr; if (auto* w = topWin()) each (*w, [&] (juce::Component& c) { if (g == nullptr) g = dynamic_cast<GrooveTrackChips*> (&c); return g == nullptr; }); return g; };
    auto midBlock = [&] (int s, int l) { const auto r = laneView.filmBlock (s, l); const auto o = place (&laneView).getPosition(); return juce::Point<double> (o.x + r.getCentreX(), o.y + r.getCentreY()); };
    auto fxCell = [&] (int n)
    {
        auto* f = dynamic_cast<FxPanel*> (topWin());
        if (f == nullptr) { log ("no effect window"); return juce::Rectangle<double> (700.0, 400.0, 10.0, 10.0); }
        const auto r = place (f);
        for (const auto& c : f->controls()) if (n < 0 ? c.kind == FxPanel::Kind::Extra : (c.prm == n && c.kind != FxPanel::Kind::Extra)) return c.cell.toDouble() + r.getPosition();
        log ("no setting " + juce::String (n)); return r;
    };

    for (const auto& a : *todo)
    {
        const double t = (double) a["t"]; const auto op = a["op"].toString(); const double secs = a.hasProperty ("secs") ? (double) a["secs"] : 0.5;
        const double travel = a.hasProperty ("travel") ? (double) a["travel"] : 0.35;
        const auto name = a.hasProperty ("as") ? a["as"].toString() : a.hasProperty ("key") ? a["key"].toString() : a.hasProperty ("strip") ? a["strip"].toString() : a["text"].toString();
        if (op == "key") key (t, a["k"].toString(), a.hasProperty ("secs") ? secs : 0.0);
        else if (op == "cmd") { if (a.hasProperty ("k")) key (t, a["k"].toString(), 0.0); at (t, [&, id = a["id"].toString()] { if (! runCommand (id)) log ("no command " + id); }); }
        else if (op == "new")   // a plain synth
        {
            click (t, [&] { return place (button (&instList, "New synth")).getCentre(); }, [&] { if (auto* b = button (&instList, "New synth"); b != nullptr && b->onClick) b->onClick(); }, travel);
            note (t, "new", [&] { return place (button (&instList, "New synth")); });
        }
        else if (op == "click")
        {
            click (t, [&, a] { return place (control (a)).getCentre(); }, [&, a]
            {
                if (auto* b = dynamic_cast<juce::Button*> (control (a))) { if (b->getClickingTogglesState()) b->setToggleState (! b->getToggleState(), juce::dontSendNotification); if (b->onClick) b->onClick(); }
            }, travel);
            note (t, name, [&, a] { return place (control (a)); });
        }
        else if (op == "pick")   // a choice box
        {
            click (t, [&, a] { return place (control (a)).getCentre(); }, [&, a]
            {
                auto* b = dynamic_cast<juce::ComboBox*> (control (a)); const auto want = a["item"].toString(); juce::StringArray have;
                if (b == nullptr) return;
                for (int k = 0; k < b->getNumItems(); ++k) { if (b->getItemText (k).containsIgnoreCase (want)) { b->setSelectedItemIndex (k, juce::sendNotificationSync); return; } have.add (b->getItemText (k)); }
                log ("not in the box: " + want + " (" + have.joinIntoString (", ") + ")");
            }, travel);
            note (t, a["item"].toString(), [&, a] { return place (control (a)); }, a["item"].toString());
        }
        else if (op == "name")   // the instrument and its track get a name
        {
            const auto text = a["text"].toString(); const int tr = (int) a["track"];
            for (int k = 1; k <= text.length(); ++k)
                at (t + 0.045 * k, [&, text, tr, k]
                {
                    { const juce::ScopedLock sl (song.lock); const auto s = text.substring (0, k); if (tr >= 0) song.tracks[tr].name = s; if (grid.currentInst < (int) song.instruments.size()) song.instruments[(size_t) grid.currentInst].name = s; }
                    instList.refresh (grid.currentInst); sampleView.refresh(); grid.repaint();
                });
        }
        else if (op == "open")
        {
            click (t, [&] { return place (button (&instList, "Edit...")).getCentre(); }, [&, t, synthW, synthH]
            {
                sampleView.setInstrument (grid.currentInst); sampleView.setBounds (0, 0, synthW, synthH); sampleView.setStage (0); sampleView.setStageTab (0); sampleView.resized();
                openWin (&sampleView, "Synth", t + 0.02, { 4, kTitle + 4 });
            }, travel);
        }
        else if (op == "shut")
        {
            click (t, [&] { for (size_t i = wins.size(); i-- > 0;) if (wins[i].t1 > 1.0e8) return juce::Point<double> (wins[i].at.x + wins[i].c->getWidth() - 18.0, wins[i].at.y - 15.0); return mouse; },
                   [&, t] { shutTop (t + 0.03); }, travel);
        }
        else if (op == "stage")
        {
            const int s = a.hasProperty ("s") ? (int) a["s"] : -1, tab = a.hasProperty ("tab") ? (int) a["tab"] : 0;
            if (s >= 0) click (t, [&, s] { return place (sampleView.filmStage (s)).getCentre(); }, [&, s, tab] { sampleView.setStage (s); sampleView.setStageTab (tab); }, travel);
            else click (t, [&, a] { return place (button (&sampleView, a["text"].toString())).getCentre(); }, [&, tab] { sampleView.setStageTab (tab); }, travel);
        }
        else if (op == "sel")
        {
            const int i = (int) a["i"];
            click (t, [&, a, i]
            {
                auto* s = dynamic_cast<vaui::Selector*> (control (a)); if (s == nullptr) return mouse;
                const auto r = place (s); const double q = (i + 0.5) / juce::jmax (1, s->numItems());
                return r.getHeight() > r.getWidth() ? juce::Point<double> (r.getCentreX(), r.getY() + r.getHeight() * q) : juce::Point<double> (r.getX() + r.getWidth() * q, r.getCentreY());
            }, [&, a, i] { if (auto* s = dynamic_cast<vaui::Selector*> (control (a))) s->choose (i); }, travel);
            note (t, name, [&, a] { return place (control (a)); }, a["say"].toString());
        }
        else if (op == "turn")   // a dial or a slider goes to a value
        {
            const double v = (double) a["v"], t1 = t + travel, t2 = t1 + secs;
            auto p0 = std::make_shared<double> (0.0);
            move (t, t1 - 0.04, [&, a] { auto* s = dynamic_cast<juce::Slider*> (control (a)); if (s == nullptr) return mouse; return s->isRotary() ? place (s).getCentre().translated (0.0, -4.0) : onSlider (s, s->getValue()); });
            at (t1, [&, a, p0] { if (auto* s = dynamic_cast<juce::Slider*> (control (a))) *p0 = s->valueToProportionOfLength (s->getValue()); });
            press (t1);
            move (t1 + 0.02, t2, [&, a, v, p0]
            {
                auto* s = dynamic_cast<juce::Slider*> (control (a)); if (s == nullptr) return mouse;
                return s->isRotary() ? mouse.translated (0.0, juce::jlimit (-110.0, 110.0, -150.0 * (s->valueToProportionOfLength (v) - *p0))) : onSlider (s, v);
            });
            turn (t1 + 0.02, t2, [&, a, v, p0] (double q)
            { if (auto* s = dynamic_cast<juce::Slider*> (control (a))) s->setValue (q >= 1.0 ? v : s->proportionOfLengthToValue (*p0 + (s->valueToProportionOfLength (v) - *p0) * q), juce::sendNotificationSync); });
            release (t2 + 0.04);
            note (t1, name, [&, a] { return place (control (a)); }, a["say"].toString());
        }
        else if (op == "track")
        {
            const int tr = (int) a["track"];
            click (t, [&, tr] { const auto r = trackArea (tr); return juce::Point<double> (r.getX() + r.getWidth() * 0.28, r.getY() + r.getHeight() * 0.45); }, [&, a, tr]
            {
                grid.cursorTrack = tr; grid.field = 0; grid.cursorRow = (int) a["row"]; grid.octave = (int) a["octave"]; octaveSpin.setValue (grid.octave, juce::dontSendNotification);
                assignTrackInstrument (tr, grid.currentInst); grid.repaint();
            }, travel);
            note (t, "track", [&, tr] { return trackArea (tr); });
        }
        else if (op == "add")   // the Add box
        {
            const int v = (int) a["v"];
            click (t, [&] { const auto r = place (&stepSpin); return juce::Point<double> (r.getRight() - 12.0, r.getCentreY()); }, [&, v] { stepSpin.setValue (v, juce::dontSendNotification); grid.editStep = v; grid.repaint(); }, travel);
            note (t, "add", [&] { return place (&stepSpin).getUnion (place (&stepLbl)); }, juce::String (v));
        }
        else if (op == "edit") { key (t, "Space", 0.0); at (t, [&, a] { grid.setEditMode ((bool) a["on"]); }); }
        else if (op == "row") at (t, [&, a] { grid.cursorRow = (int) a["row"]; grid.repaint(); });
        else if (op == "notes")   // keys, each on its row (rows), or one key held down (n)
        {
            static const juce::String low ("zsxdcvgbhnjm"), high ("q2w3er5t6y7u");
            const auto chars = a["keys"].toString(); const auto* rows = a["rows"].getArray();
            const int n = rows != nullptr ? rows->size() : (int) a["n"], oct = (int) a["octave"], loud = a.hasProperty ("loud") ? (int) a["loud"] : 4;
            const double one = secs / juce::jmax (1, n);
            for (int k = 0; k < n; ++k)
            {
                const auto c = chars[k % chars.length()]; const int off = low.containsChar (c) ? low.indexOfChar (c) : 12 + high.indexOfChar (c); const int row = rows != nullptr ? (int) (*rows)[k] : -1;
                at (t + one * k, [&, c, off, oct, row, loud] { if (row >= 0) grid.cursorRow = row; soft = loud; grid.keyNote ((int) c, (oct + 1) * 12 + off, -1); soft = -1; });
                at (t + one * k + juce::jmin (one * 0.8, 0.2), [&, c] { grid.filmKeyUp ((int) c); });
                if (rows != nullptr) key (t + one * k, juce::String::charToString (juce::CharacterFunctions::toUpperCase (c)), one * 0.8);
            }
            if (rows == nullptr) key (t, juce::String::charToString (juce::CharacterFunctions::toUpperCase (chars[0])), secs);
        }
        else if (op == "off")   // a note-off
        {
            key (t, "1", 0.0);
            at (t, [&, a] { { const juce::ScopedLock sl (song.lock); if (auto* p = grid.pat()) p->at ((int) a["row"], (int) a["track"]).note = kNoteOff; } grid.cursorRow = (int) a["row"]; grid.repaint(); });
        }
        else if (op == "bpm")
        {
            click (t, [&] { const auto r = place (bpmBox()); return juce::Point<double> (r.getX() + r.getWidth() * 0.28, r.getCentreY()); }, [] {}, 0.6);
            note (t, "bpm", [&] { return place (bpmBox()); });
            const auto v = a["v"].toString();
            for (int k = 0; k < v.length(); ++k) key (t + 0.25 + 0.15 * k, v.substring (k, k + 1), 0.0);
            at (t + 0.3 + 0.15 * v.length(), [&, v] { if (auto* s = bpmBox()) s->setValue (v.getDoubleValue(), juce::sendNotificationSync); });
        }
        else if (op == "view")
        {
            const auto w = a["v"].toString();
            auto b = [&, w] () -> juce::TextButton* { return w == "mixer" ? &viewMixer : w == "lanes" ? &viewLanes : w == "auto" ? &viewAuto : &viewPattern; };
            click (t, [&, b] { return place (b()).getCentre(); }, [&, b, w, laneH]
            { b()->onClick(); if (w == "mixer") mixer.refresh(); if (w == "lanes") { laneView.refresh(); laneView.testFit(); laneView.filmLaneHeight (laneH); } }, travel);
            note (t, "view " + w, [&, b] { return place (b()); });
        }
        else if (op == "fit") at (t, [&, laneH] { laneView.refresh(); laneView.testFit(); laneView.filmLaneHeight (laneH); });
        else if (op == "panel")
        {
            const auto w = a["v"].toString(); if (a.hasProperty ("k")) key (t, a["k"].toString(), 0.0);
            at (t, [&, w, a, t, SW, SH]
            {
                std::unique_ptr<juce::Component> c; juce::String title;
                if (w == "notefx") { auto d = std::make_unique<NoteFxDialog> (song, grid, grid.cursorTrack); d->changed = [this] { refreshStructure(); }; title = "Note effects"; c = std::move (d); }
                else if (w == "groove") { auto d = std::make_unique<GrooveDialog> (song); d->setSize (1120, juce::jmin (640, SH - kTitle - 24)); title = "Groove pool"; c = std::move (d); }
                else if (w == "matrix") { c = std::make_unique<ModMatrixPanel> (song); c->setSize (860, 420); title = "Modulation matrix"; }
                else if (w == "fx")
                {
                    const int tr = (int) a["track"], sl = (int) a["slot"]; auto d = std::make_unique<FxPanel> (rackOf (tr)[sl].type);
                    d->get = [&, tr, sl] (int n) { return rackOf (tr)[sl].p[n]; };
                    d->set = [&, tr, sl] (int n, float v) { const juce::ScopedLock lk (song.lock); rackOf (tr)[sl].p[n] = v; };
                    d->bpm = [this] { return song.bpm; };
                    d->scope = [tr, sl] () -> const FxScope* { return fxLiveHook() != nullptr ? fxLiveHook() (tr, sl) : nullptr; };
                    d->extraText = [&, tr, sl]() -> juce::String { const int s = rackOf (tr)[sl].side; return s >= 0 ? "Side chain: " + song.tracks[s].name : juce::String ("Side chain: none"); };
                    title = a["title"].toString() + "  -  " + (tr < 0 ? juce::String ("Master") : song.tracks[tr].name); c = std::move (d);
                }
                if (c == nullptr) { log ("no panel " + w); return; }
                c->setLookAndFeel (&laf); c->setVisible (true);
                if (auto* f = dynamic_cast<FxPanel*> (c.get())) f->refresh();
                const juce::Point<int> p ((SW - c->getWidth()) / 2 + (int) a["dx"], (SH - c->getHeight() + kTitle) / 2 + (int) a["dy"]);
                openWin (c.get(), title, t, p); made.push_back (std::move (c));
            });
            note (t + 0.3, "panel " + w, [&] { return place (topWin()); });
        }
        else if (op == "closepanel") at (t, [&, t] { shutTop (t); });
        else if (op == "groove")
        {
            const int k = (int) a["i"];
            click (t, [&] { const auto r = place (topWin()); return juce::Point<double> (r.getX() + 130.0, r.getY() + 165.0); }, [&, k] { if (auto* g = dynamic_cast<GrooveDialog*> (topWin())) g->testPickBuiltIn (k); }, travel);
        }
        else if (op == "chip")   // a track of the groove pool
        {
            const int n = (int) a["track"];
            click (t, [&, n] { auto* g = chipsNow(); if (g == nullptr) { log ("no chips"); return mouse; } const auto r = place (g); const auto q = g->filmChip (n).toDouble(); return juce::Point<double> (r.getX() + q.getCentreX(), r.getY() + q.getCentreY()); },
                   [&] { if (auto* g = chipsNow()) g->mouseDown (mouseOn (g, mouse, mouse, false)); }, travel);
        }
        else if (op == "slot")   // an effect in the mixer
        {
            const int tr = (int) a["track"], sl = (int) a["slot"], type = (int) a["type"];
            click (t, [&, tr, sl] { return place (slotButton (tr, sl)).getCentre(); }, [&, a, tr, sl, type]
            {
                {
                    const juce::ScopedLock lk (song.lock); auto& s = rackOf (tr)[sl]; resetSlot (s, type);
                    if (const auto* p = a["p"].getArray()) for (int k = 0; k < p->size(); ++k) s.p[k] = (float) (double) (*p)[k];
                    if (a.hasProperty ("side")) s.side = (int) a["side"];
                }
                mixer.refresh();
            }, travel);
            note (t, "slot", [&, tr, sl] { return place (slotButton (tr, sl)); });
        }
        else if (op == "fx")   // a setting of the effect in the open window
        {
            const int tr = (int) a["track"], sl = (int) a["slot"], n = (int) a["n"]; const double v = (double) a["v"], t1 = t + travel, t2 = t1 + secs; auto v0 = std::make_shared<double> (0.0);
            move (t, t1 - 0.04, [&, n] { return fxCell (n).getCentre().translated (0.0, -8.0); }); press (t1);
            at (t1, [&, tr, sl, n, v0] { *v0 = rackOf (tr)[sl].p[n]; });
            move (t1 + 0.02, t2, [&, v, v0] { return mouse.translated (0.0, v >= *v0 ? -40.0 : 40.0); });
            turn (t1 + 0.02, t2, [&, tr, sl, n, v, v0] (double q)
            { { const juce::ScopedLock lk (song.lock); rackOf (tr)[sl].p[n] = (float) (q >= 1.0 ? v : *v0 + (v - *v0) * q); } if (auto* f = dynamic_cast<FxPanel*> (topWin())) f->refresh(); });
            release (t2 + 0.04); note (t1, "fx", [&, n] { return fxCell (n); }, a["say"].toString());
        }
        else if (op == "sidechain")
        {
            const int tr = (int) a["track"], sl = (int) a["slot"], s = (int) a["side"];
            click (t, [&] { return fxCell (-1).getCentre(); }, [&, tr, sl, s] { { const juce::ScopedLock lk (song.lock); rackOf (tr)[sl].side = s; } if (auto* f = dynamic_cast<FxPanel*> (topWin())) f->refresh(); mixer.refresh(); }, travel);
            note (t, "sidechain", [&] { return fxCell (-1); });
        }
        else if (op == "blocks")   // Shift + drag a box over blocks in the lanes, then Delete
        {
            const int s0 = (int) a["s0"], l0 = (int) a["l0"], s1 = (int) a["s1"], l1 = (int) a["l1"]; auto p0 = std::make_shared<juce::Point<double>>();
            const double t1 = t + travel, t2 = t1 + secs; key (t1 - 0.05, "Shift", secs + 0.1);
            move (t, t1 - 0.04, [&, s0, l0] { return midBlock (s0, l0); }); press (t1);
            at (t1 + 0.01, [&, p0] { *p0 = mouse; laneView.mouseDown (mouseOn (&laneView, mouse, mouse, false, juce::ModifierKeys::shiftModifier)); });
            move (t1 + 0.03, t2, [&, s1, l1] { return midBlock (s1, l1).translated (6.0, 3.0); });
            turn (t1 + 0.04, t2, [&, p0] (double) { laneView.mouseDrag (mouseOn (&laneView, mouse, *p0, true, juce::ModifierKeys::shiftModifier)); });
            at (t2 + 0.05, [&, p0] { laneView.mouseUp (mouseOn (&laneView, mouse, *p0, true, juce::ModifierKeys::shiftModifier)); }); release (t2 + 0.05);
            key (t2 + 0.16, "Del", 0.0); at (t2 + 0.16, [&] { laneView.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)); });
        }
        else if (op == "goto") { const int s = (int) a["slot"]; at (t, [&, s] { orderList.onSelect (s); orderList.refresh(); laneView.refresh(); grid.repaint(); }); }
        else if (op == "curve")   // the envelope of a setting in the automation view: points
        {
            const int tr = (int) a["track"], pr = (int) a["param"]; const auto* pts = a["points"].getArray();
            at (t, [&, tr, pr] { showView (View::Auto); autoView.refresh(); autoView.showParam (tr, pr); });
            if (pts != nullptr) for (int k = 0; k < pts->size(); ++k)
            {
                // a point that is there is dragged to its new place
                const double r0 = (double) (*pts)[k][0], v0 = (double) (*pts)[k][1], t1 = t + 0.6 + travel + (travel + secs + 0.15) * k, t2 = t1 + secs; auto p0 = std::make_shared<juce::Point<double>>();
                auto spot = [&] (double r, double v) { const auto q = place (canvas()); return juce::Point<double> (q.getX() + 74.0 + (q.getWidth() - 84.0) * r / 64.0, q.getBottom() - 20.0 - (q.getHeight() - 28.0) * v); };
                move (t1 - travel, t1 - 0.04, [&, spot, r0, tr, pr]
                {
                    if (auto* p = grid.pat()) for (auto& l : p->lanes) if (l.track == tr && l.param == pr) for (auto& q : l.points) if (std::abs ((double) q.row - r0) < 1.5) return spot (q.row, q.value);
                    log ("no point to drag"); return spot (r0, 0.5);
                });
                press (t1); at (t1 + 0.01, [&, p0] { *p0 = mouse; if (auto* c = canvas()) c->mouseDown (mouseOn (c, mouse, mouse, false)); });
                move (t1 + 0.03, t2, [spot, r0, v0] { return spot (r0, v0); });
                turn (t1 + 0.04, t2 + 0.02, [&, p0] (double) { if (auto* c = canvas()) c->mouseDrag (mouseOn (c, mouse, *p0, true)); });
                at (t2 + 0.05, [&, p0] { if (auto* c = canvas()) { const auto e = mouseOn (c, mouse, *p0, true); c->mouseDrag (e); c->mouseUp (e); } }); release (t2 + 0.05);
            }
            note (t + 0.3, "curve", [&] { return place (canvas()); });
        }
        else if (op == "wipe")   // the notes of a track between two rows: selected with the keys, then Delete
        {
            const int tr = (int) a["track"], r0 = (int) a["r0"], r1 = (int) a["r1"];
            at (t, [&, tr, r0] { grid.cursorTrack = tr; grid.cursorRow = r0; grid.field = 0; grid.repaint(); }); key (t, "Ctrl+Shift+Down", secs);
            turn (t, t + secs, [&, tr, r0, r1] (double q) { grid.devSelect (r0, r0 + juce::roundToInt ((r1 - r0) * q), tr, tr); grid.repaint(); });
            key (t + secs + 0.25, "Del", 0.0); at (t + secs + 0.25, [&] { grid.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)); grid.repaint(); });
        }
        else if (op == "patname")
            at (t, [&, a] { { const juce::ScopedLock sl (song.lock); const int k = (int) a["slot"]; if (k < (int) song.order.size()) song.patterns[(size_t) song.order[(size_t) k]].name = a["text"].toString(); } orderList.refresh(); laneView.refresh(); });
        else if (op == "title")
        {
            const auto text = a["text"].toString();
            for (int k = 1; k <= text.length(); ++k)
                at (t + 0.06 * k, [&, text, k]
                {
                    juce::TextEditor* e = nullptr; each (info, [&] (juce::Component& c) { if (e == nullptr) e = dynamic_cast<juce::TextEditor*> (&c); return e == nullptr; });
                    if (e != nullptr) e->setText (text.substring (0, k), false);
                    const juce::ScopedLock sl (song.lock); song.title = text.substring (0, k);
                });
        }
        else if (op == "play") { if (a.hasProperty ("k")) key (t, a["k"].toString(), 0.0); at (t, [&, a] { if ((bool) a["song"]) orderList.onSelect (0); runCommand ((bool) a["song"] ? "play.song" : "play.loop"); orderList.refresh(); }); }
        else if (op == "stop") at (t, [&] { engine.stop(); });
        else if (op == "follow") at (t, [&, a] { grid.follow = (bool) a["on"]; followToggle.setToggleState (grid.follow, juce::dontSendNotification); });
        else if (op == "mark") note (t, a["name"].toString(), [&, a] { return place (rootOf (a["root"].toString())); });
        else if (op == "dump")   // what there is to turn on this card
            at (t, [&, t]
            {
                juce::String s;
                each (sampleView, [&] (juce::Component& c)
                {
                    if (auto* b = dynamic_cast<juce::Button*> (&c)) s << "[" << b->getButtonText() << "] ";
                    else if (dynamic_cast<juce::Slider*> (&c) != nullptr || dynamic_cast<vaui::Selector*> (&c) != nullptr || dynamic_cast<juce::ComboBox*> (&c) != nullptr) s << c.getName() << ", ";
                    return true;
                });
                log (juce::String (t, 1) + " keys: " + sampleView.filmKeys().joinIntoString (" ") + "  | " + s);
            });
        else log ("no op " + op);
    }
    std::stable_sort (acts.begin(), acts.end(), [] (const Act& a, const Act& b) { return a.t < b.t; });

    // ---- the take
    const bool film = to > from, paint = film || ! stills.empty();
    const int W = juce::roundToInt (SW * scale) & ~1, H = juce::roundToInt (SH * scale) & ~1;
    VideoEncoder enc; juce::String err;
    if (film)
    {
        const auto file = dir.getChildFile ("plate_" + juce::String (juce::roundToInt (from * 10.0)).paddedLeft ('0', 5) + ".mp4"); file.deleteFile();
        VideoEncoder::Options o; o.width = W; o.height = H; o.fps = fps; o.videoKbps = juce::jmax (12000, (int) (90000.0 * W * H / (3840.0 * 2160.0))); o.audio = false;
        if (! enc.open (file, o, err)) { log (err); juce::JUCEApplication::getInstance()->quit(); return; }
    }
    if (paint) grid.testImageScale (scale);
    juce::Image img (juce::Image::ARGB, paint ? W : 8, paint ? H : 8, true, juce::SoftwareImageType()), tiny (juce::Image::ARGB, 32, 18, true, juce::SoftwareImageType());
    std::vector<juce::uint8> bgra ((size_t) img.getWidth() * (size_t) img.getHeight() * 4);
    juce::AudioBuffer<float> sound (2, (int) (total * sr) + 4800), pb (2, 200); sound.clear();
    juce::int64 pumped = 0; size_t next = 0, still = 0; int pf = 0;
    const int frames = (int) (total * fps);
    const double last = film ? to : paint ? stills.back() + 0.1 : total;
    for (int f = 0; f < frames; ++f)
    {
        const double t = (double) f / fps;
        if (paint && t >= last) break;
        const auto upTo = (juce::int64) (t * sr);   // the sound and the actions up to this picture, the actions in step with the sound (blocks of 200 samples)
        while (pumped <= upTo)
        {
            now = (double) pumped / sr;
            while (next < acts.size() && acts[next].t <= now) { auto fn = std::move (acts[next].f); ++next; if (fn) fn(); }
            if (m1 > m0 && now >= m0) { mouse = mFrom + (mTo - mFrom) * tween ((now - m0) / (m1 - m0)); if (now >= m1) { mouse = mTo; m0 = m1 = -1.0; } }
            if ((pumped % 800) == 0)
                for (auto& k : turns)
                    if (! k->done && now >= k->t0) { const double q = (now - k->t0) / juce::jmax (0.001, k->t1 - k->t0); if (q >= 1.0) k->done = true; k->f (q >= 1.0 ? 1.0 : tween (q)); }
            pb.clear(); juce::AudioSourceChannelInfo inf (&pb, 0, 200); live.getNextAudioBlock (inf);
            for (int c = 0; c < 2; ++c) if (pumped + 200 <= sound.getNumSamples()) sound.copyFrom (c, (int) pumped, pb, c, 0, 200);
            pumped += 200;
        }
        const bool shoot = ! film && still < stills.size() && t >= stills[still];
        const bool soon = film ? t >= from - 1.5 : still < stills.size() && t >= stills[still] - 1.5;
        timerCallback(); grid.vblank();
        if (paint && soon) for (auto& w : wins) if (w.c == &sampleView && t < w.t1) { sampleView.testWave().pollNow(); sampleView.testPollCards(); }
        if (view == View::Pattern)   // (the grid learns from its painting which row is playing)
        { juce::Graphics g (tiny); g.addTransform (juce::AffineTransform::scale (32.0f / (float) SW)); g.setOrigin (getLocalPoint (&grid, juce::Point<int>())); grid.paint (g); }
        jMouse.add (std::round (mouse.x * 10.0) / 10.0); jMouse.add (std::round (mouse.y * 10.0) / 10.0); jMouse.add (down ? 1 : 0);
        if (! (shoot || (film && t >= from))) continue;
        {
            juce::Graphics g (img); g.setImageResamplingQuality (juce::Graphics::highResamplingQuality); g.fillAll (cfg.theme().card);
            g.addTransform (juce::AffineTransform::scale (scale));
            paintEntireComponent (g, true);
            for (auto& w : wins)
            {
                if (t < w.t0 || t > w.t1 + 0.18) continue;
                const float a = (float) (tween ((t - w.t0) / 0.22) * (1.0 - tween ((t - w.t1) / 0.16)));
                if (a <= 0.004f) continue;
                juce::Graphics::ScopedSaveState ss (g);
                const juce::Rectangle<int> box (w.at.x, w.at.y - kTitle, w.c->getWidth(), w.c->getHeight() + kTitle);
                g.setColour (juce::Colours::black.withAlpha (0.5f * a)); g.fillRect (0, 0, SW, SH);
                const float z = 0.94f + 0.06f * a; g.addTransform (juce::AffineTransform::scale (z, z, (float) box.getCentreX(), (float) box.getCentreY()));
                for (int k = 10; k >= 1; --k) { g.setColour (juce::Colours::black.withAlpha (0.05f * a)); g.fillRoundedRectangle (box.toFloat().expanded (3.0f * (float) k).translated (0.0f, 10.0f), 10.0f + 3.0f * (float) k); }
                if (a < 0.996f) g.beginTransparencyLayer (a);
                juce::Path clip; clip.addRoundedRectangle (box.toFloat(), 9.0f);
                {
                    juce::Graphics::ScopedSaveState s2 (g); g.reduceClipRegion (clip);
                    g.setColour (cfg.theme().panel.darker (0.35f)); g.fillRect (box.withHeight (kTitle));
                    g.setColour (cfg.theme().text); g.setFont (uiFont (13.5f, true));
                    g.drawText (w.c == &sampleView && grid.currentInst < (int) song.instruments.size() ? "Synth  -  " + song.instruments[(size_t) grid.currentInst].name : w.title, box.withHeight (kTitle).reduced (14, 0), juce::Justification::centredLeft);
                    const float cx = (float) box.getRight() - 18.0f, cy = (float) box.getY() + 15.0f; g.drawLine (cx - 4.5f, cy - 4.5f, cx + 4.5f, cy + 4.5f, 1.3f); g.drawLine (cx - 4.5f, cy + 4.5f, cx + 4.5f, cy - 4.5f, 1.3f);
                    g.setOrigin (w.at); g.reduceClipRegion (w.c->getLocalBounds()); g.setColour (cfg.theme().panel); g.fillRect (w.c->getLocalBounds()); w.c->paintEntireComponent (g, true);
                }
                g.setColour (cfg.theme().border.brighter (0.3f)); g.strokePath (clip, juce::PathStrokeType (1.0f));
                if (a < 0.996f) g.endTransparencyLayer();
            }
        }
        if (shoot)
        {
            const auto file = dir.getChildFile ("still_" + juce::String (juce::roundToInt (stills[still] * 10.0)).paddedLeft ('0', 5) + ".png"); file.deleteFile(); ++still;
            if (auto os = file.createOutputStream()) { juce::PNGImageFormat png; png.writeImageToStream (img, *os); }
            continue;
        }
        juce::Image::BitmapData bd (img, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < H; ++y) { auto* dst = bgra.data() + (size_t) (H - 1 - y) * (size_t) W * 4; std::memcpy (dst, bd.getLinePointer (y), (size_t) W * 4); for (int x = 0; x < W; ++x) dst[x * 4 + 3] = 255; }
        if (! enc.writeFrame (bgra.data(), pf++)) { log ("frame " + juce::String (f)); break; }
        if (pf % 600 == 0) log (juce::String (from, 1) + ": " + juce::String (t, 1) + " s");
    }
    engine.stop(); sampleView.setLookAndFeel (nullptr); grid.onKeyStrike = strike;
    for (auto& c : made) c->setLookAndFeel (nullptr);
    if (film) { if (! enc.close (err)) log (err); log ("painted " + juce::String (from, 1) + " to " + juce::String (to, 1)); }
    if (! paint)
    {   // the sound, and the list of what happened
        const auto wavFile = dir.getChildFile ("take.wav"); wavFile.deleteFile();
        juce::WavAudioFormat wav;
        if (auto os = wavFile.createOutputStream()) if (std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.release(), sr, 2, 24, {}, 0)); w != nullptr) w->writeFromAudioSampleBuffer (sound, 0, sound.getNumSamples());
        auto* o = new juce::DynamicObject(); o->setProperty ("fps", fps); o->setProperty ("clicks", jClicks); o->setProperty ("keys", jKeys); o->setProperty ("rects", jRects); o->setProperty ("mouse", jMouse);
        dir.getChildFile ("techno.json").replaceWithText (juce::JSON::toString (juce::var (o), true));
        writeSong (dir.getChildFile ("song.tkr"));
        log ("take: peak " + juce::String (sound.getMagnitude (0, sound.getNumSamples()), 3) + ", acts " + juce::String ((int) next) + "/" + juce::String ((int) acts.size()));
    }
    juce::JUCEApplication::getInstance()->quit();
}
