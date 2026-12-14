#pragma once
#include "Look.h"
#include "SamplePreview.h"

namespace tk
{
// The sample browser, laid out like the Windows file explorer: a navigation pane (quick access and drives), a back / up / address / search
// bar, and a details list with the columns Name, Date modified, Type and Size (click a column heading to sort by it, again to reverse).
// The pre-listen panel is on the right. It has a dark and a light look (the button at the top right: Auto follows the theme).
// It covers its parent (the main window or a dialog) with a dimmed backdrop, so it can never end up on another screen or behind a
// window. Click outside it or press Escape to cancel.
class SampleBrowser : public juce::Component, private juce::ListBoxModel
{
public:
    SampleBrowser (const juce::String& title, const juce::File& startDir, juce::AudioDeviceManager* previewDevices,
                   std::function<void (const juce::File&)> done, std::function<void()> library = {})
        : heading (title), onDone (std::move (done)), onLibrary (std::move (library)), nav (*this), header (*this)
    {
        setWantsKeyboardFocus (true);
        auto setupBtn = [this] (juce::Button& b, const juce::String& text, const juce::String& tip = {})
        { b.setButtonText (text); b.setTooltip (tip); b.setWantsKeyboardFocus (false); addAndMakeVisible (b); };
        setupBtn (backBtn, juce::String::fromUTF8 ("\xe2\x86\x90"), "Back to the previous folder");
        setupBtn (upBtn, juce::String::fromUTF8 ("\xe2\x86\x91"), "Up to the folder above this one");
        setupBtn (modeBtn, "", "Colours: Auto (follows the theme), Dark or Light");
        setupBtn (openBtn, "Open"); setupBtn (cancelBtn, "Cancel");
        if (onLibrary) setupBtn (libBtn, "Library", "Switch to the indexed sample library: every sample of a folder, filterable by kind, key and BPM");
        libBtn.onClick = [this] { auto f = onLibrary; onDone = {}; finish ({}); if (f) juce::MessageManager::callAsync (f); };
        backBtn.onClick = [this] { goBack(); };
        upBtn.onClick = [this] { goUp(); };
        modeBtn.onClick = [this]
        {
            auto& c = Config::get();
            c.browserMode = (c.browserMode + 1) % 3; c.save();
            applyLook();
        };
        openBtn.onClick = [this] { activate (list.getSelectedRow()); };
        cancelBtn.onClick = [this] { finish ({}); };

        addressEd.setMultiLine (false); addressEd.setReturnKeyStartsNewLine (false);
        addressEd.onReturnKey = [this]
        {
            juce::File f (addressEd.getText().trim());
            if (f.isDirectory()) setDir (f, true); else setDir (dir, false);
            list.grabKeyboardFocus();
        };
        addressEd.onEscapeKey = [this] { setDir (dir, false); list.grabKeyboardFocus(); };
        addAndMakeVisible (addressEd);
        searchEd.setMultiLine (false); searchEd.setReturnKeyStartsNewLine (false);
        searchEd.onTextChange = [this] { refilter(); };
        searchEd.onEscapeKey = [this] { searchEd.clear(); list.grabKeyboardFocus(); };
        addAndMakeVisible (searchEd);

        buildNav();
        navList.setModel (&nav);
        navList.setRowHeight (26);
        addAndMakeVisible (navList);
        addAndMakeVisible (header);
        list.setModel (this);
        list.setRowHeight (26);
        list.addMouseListener (this, true);
        addAndMakeVisible (list);
        if (previewDevices != nullptr) { preview = std::make_unique<SamplePreview> (*previewDevices); addAndMakeVisible (*preview); }
        applyLook();
        setDir (startDir.isDirectory() ? startDir : juce::File::getSpecialLocation (juce::File::userMusicDirectory), false);
    }

    // Shows the browser on top of `parent`; it deletes itself when a file is chosen or it is cancelled.
    static void show (juce::Component& parent, const juce::String& title, const juce::File& startDir, juce::AudioDeviceManager* previewDevices,
                      std::function<void (const juce::File&)> done, std::function<void()> library = {})
    {
        auto* b = new SampleBrowser (title, startDir, previewDevices, std::move (done), std::move (library));
        parent.addAndMakeVisible (b);
        b->setBounds (parent.getLocalBounds());
        b->toFront (true);
        b->grabKeyboardFocus();
    }

    void paint (juce::Graphics& g) override
    {
        const auto p = pal();
        g.fillAll (juce::Colours::black.withAlpha (0.55f));
        g.setColour (p.window); g.fillRoundedRectangle (box.toFloat(), 8.0f);
        g.setColour (p.line); g.drawRoundedRectangle (box.toFloat().reduced (0.5f), 8.0f, 1.0f);
        g.setColour (p.text);
        g.setFont (uiFont (14.0f, true));
        g.drawText (heading, box.getX() + 16, box.getY() + 8, box.getWidth() - 32, 22, juce::Justification::centredLeft);
        // the panes
        g.setColour (p.panel); g.fillRect (navArea);
        g.setColour (p.list);  g.fillRect (listArea);
        g.setColour (p.line);  g.drawRect (navArea.getUnion (listArea).expanded (0), 1);
        g.fillRect (navArea.getRight(), navArea.getY(), 1, navArea.getHeight());
        // the status line under the list: how many items
        g.setColour (p.dim); g.setFont (uiFont (12.0f));
        g.drawText (juce::String ((int) shown.size()) + (shown.size() == 1 ? " item" : " items") + (search().isNotEmpty() ? "  (filtered)" : ""),
                    listArea.getX() + 8, listArea.getBottom() + 4, 220, 20, juce::Justification::centredLeft);
    }

    void resized() override
    {
        box = getLocalBounds().withSizeKeepingCentre (juce::jmin (980, getWidth() - 16), juce::jmin (600, getHeight() - 16));
        auto r = box.reduced (14, 8);
        r.removeFromTop (26);
        auto top = r.removeFromTop (30);
        backBtn.setBounds (top.removeFromLeft (34)); top.removeFromLeft (4);
        upBtn.setBounds (top.removeFromLeft (34)); top.removeFromLeft (8);
        modeBtn.setBounds (top.removeFromRight (64)); top.removeFromRight (8);
        if (onLibrary) { libBtn.setBounds (top.removeFromRight (80)); top.removeFromRight (8); }
        searchEd.setBounds (top.removeFromRight (juce::jmin (220, top.getWidth() / 3))); top.removeFromRight (8);
        addressEd.setBounds (top);
        r.removeFromTop (8);
        auto bottom = r.removeFromBottom (30);
        cancelBtn.setBounds (bottom.removeFromRight (90)); bottom.removeFromRight (8);
        openBtn.setBounds (bottom.removeFromRight (90));
        r.removeFromBottom (4);
        if (preview != nullptr) { preview->setBounds (r.removeFromRight (170)); r.removeFromRight (8); }
        r.removeFromBottom (24);   // the item count
        navArea = r.removeFromLeft (170);
        navList.setBounds (navArea.reduced (0, 4));
        listArea = r;
        header.setBounds (listArea.removeFromTop (headerH));
        list.setBounds (listArea);
        listArea = r;
    }

    void closeAfterDrag() { finish ({}); }
    void mouseDown (const juce::MouseEvent& e) override { if (e.eventComponent == this && ! box.contains (e.getPosition())) finish ({}); }
    void parentSizeChanged() override { if (auto* p = getParentComponent()) setBounds (p->getLocalBounds()); }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto le = e.getEventRelativeTo (&list);
        const int row = list.getBounds().contains (le.getPosition() + list.getPosition()) || (le.x >= 0 && le.x < list.getWidth() && le.y >= 0 && le.y < list.getHeight())
                          ? list.getRowContainingPosition (le.x, le.y) : -1;
        if (row != hoverRow) { hoverRow = row; list.repaint(); }
    }
    void mouseExit (const juce::MouseEvent&) override { if (hoverRow != -1) { hoverRow = -1; list.repaint(); } }

    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::escapeKey) { finish ({}); return true; }
        if (k == juce::KeyPress::returnKey) { activate (list.getSelectedRow()); return true; }
        if (k == juce::KeyPress::backspaceKey) { goUp(); return true; }
        if (k == juce::KeyPress ('f', juce::ModifierKeys::ctrlModifier, 0)) { searchEd.grabKeyboardFocus(); return true; }
        if (k == juce::KeyPress ('l', juce::ModifierKeys::ctrlModifier, 0)) { addressEd.grabKeyboardFocus(); addressEd.selectAll(); return true; }
        if (k == juce::KeyPress (juce::KeyPress::leftKey, juce::ModifierKeys::altModifier, 0)) { goBack(); return true; }
        if (k == juce::KeyPress (juce::KeyPress::upKey, juce::ModifierKeys::altModifier, 0)) { goUp(); return true; }
        return list.keyPressed (k);
    }

private:
    //==========================================================================
    struct Pal { juce::Colour window, panel, list, text, dim, sel, hover, line, accent, folder; };
    bool darkLook() const { const auto m = Config::get().browserMode; return m == 1 || (m == 0 && Config::get().theme().dark); }
    Pal pal() const
    {
        Pal p;
        if (darkLook())
        {
            p.window = juce::Colour (0xff202020); p.panel = juce::Colour (0xff191919); p.list = juce::Colour (0xff191919);
            p.text = juce::Colour (0xfff2f2f2); p.dim = juce::Colour (0xff9d9d9d); p.sel = juce::Colour (0xff383838); p.hover = juce::Colour (0xff2a2a2a);
            p.line = juce::Colour (0xff3a3a3a); p.accent = juce::Colour (0xff4cc2ff); p.folder = juce::Colour (0xffe8b94a);
        }
        else
        {
            p.window = juce::Colour (0xfff3f3f3); p.panel = juce::Colour (0xfff9f9f9); p.list = juce::Colours::white;
            p.text = juce::Colour (0xff1a1a1a); p.dim = juce::Colour (0xff5f5f5f); p.sel = juce::Colour (0xffcce8ff); p.hover = juce::Colour (0xffe5f3ff);
            p.line = juce::Colour (0xffdcdcdc); p.accent = juce::Colour (0xff0067c0); p.folder = juce::Colour (0xffdcb04a);
        }
        return p;
    }

    void applyLook()
    {
        const auto p = pal();
        const int m = Config::get().browserMode;
        modeBtn.setButtonText (m == 0 ? "Auto" : m == 1 ? "Dark" : "Light");
        for (auto* b : { &backBtn, &upBtn, &modeBtn, &libBtn, &openBtn, &cancelBtn }) b->repaint();
        for (auto* e : { &addressEd, &searchEd })
        {
            e->setColour (juce::TextEditor::backgroundColourId, darkLook() ? juce::Colour (0xff2d2d2d) : juce::Colours::white);
            e->setColour (juce::TextEditor::textColourId, p.text);
            e->setColour (juce::TextEditor::outlineColourId, p.line);
            e->setColour (juce::TextEditor::focusedOutlineColourId, p.accent);
            e->setColour (juce::TextEditor::highlightColourId, p.accent.withAlpha (0.35f));
            e->setColour (juce::CaretComponent::caretColourId, p.text);
            e->applyFontToAllText (uiFont (13.0f));
        }
        searchEd.setTextToShowWhenEmpty ("Search", p.dim);
        list.setColour (juce::ListBox::backgroundColourId, p.list);
        navList.setColour (juce::ListBox::backgroundColourId, p.panel);
        if (preview != nullptr) preview->setColour (juce::Label::textColourId, p.text);
        repaint(); list.repaint(); navList.repaint(); header.repaint();
    }

    // a flat button in the explorer colours (the app's own button style would not follow the browser's dark / light choice)
    struct FlatButton : public juce::Button
    {
        explicit FlatButton (SampleBrowser& o) : juce::Button ({}), owner (o) {}
        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            const auto p = owner.pal();
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            const bool dk = owner.darkLook();
            g.setColour (! isEnabled() ? p.panel : down ? p.sel : over ? p.hover : (dk ? juce::Colour (0xff2d2d2d) : juce::Colour (0xfffbfbfb)));
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (p.line); g.drawRoundedRectangle (r, 4.0f, 1.0f);
            g.setColour (isEnabled() ? p.text : p.dim.withAlpha (0.5f));
            g.setFont (uiFont (13.0f, true));
            g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred);
        }
        SampleBrowser& owner;
    };

    //==========================================================================
    struct Item { juce::File file; bool dir = false; juce::Time changed; juce::int64 size = 0; };

    static juce::String typeOf (const Item& it)
    {
        if (it.dir) return it.file.getParentDirectory() == it.file ? juce::String ("Local Disk") : juce::String ("File folder");
        const auto ext = it.file.getFileExtension().toLowerCase();
        if (ext == ".wav") return "WAV Audio File";
        if (ext == ".aif" || ext == ".aiff") return "AIFF Audio File";
        if (ext == ".flac") return "FLAC Audio File";
        if (ext == ".ogg") return "OGG Audio File";
        if (ext == ".mp3") return "MP3 Audio File";
        return ext.trimCharactersAtStart (".").toUpperCase() + " File";
    }

    static juce::String sizeText (juce::int64 bytes)
    {
        auto kb = juce::jmax ((juce::int64) 1, (bytes + 1023) / 1024);
        juce::String s (kb), out;
        for (int i = 0; i < s.length(); ++i) { if (i > 0 && (s.length() - i) % 3 == 0) out += ","; out += s[i]; }
        return out + " KB";
    }

    // ---- the details list
    int getNumRows() override { return (int) shown.size(); }

    static constexpr int headerH = 28, dateW = 150, typeW = 130, sizeW = 90;

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool sel) override
    {
        if (row < 0 || row >= (int) shown.size()) return;
        const auto p = pal();
        const auto& it = items[(size_t) shown[(size_t) row]];
        if (sel || row == hoverRow) { g.setColour (sel ? p.sel : p.hover); g.fillRoundedRectangle (3.0f, 1.0f, (float) w - 6.0f, (float) h - 2.0f, 4.0f); }
        if (sel) { g.setColour (p.accent); g.fillRoundedRectangle (3.0f, (float) h * 0.5f - 7.0f, 3.0f, 14.0f, 1.5f); }
        drawIcon (g, juce::Rectangle<float> (12.0f, (float) h * 0.5f - 8.0f, 18.0f, 16.0f), it, p);
        g.setColour (p.text);
        g.setFont (uiFont (13.5f));
        const auto nm = it.file.getFileName().isEmpty() ? it.file.getFullPathName() : it.file.getFileName();
        g.drawText (nm, 40, 0, w - 40 - dateW - typeW - sizeW - 8, h, juce::Justification::centredLeft, true);
        g.setColour (p.dim);
        g.setFont (uiFont (12.5f));
        int x = w - dateW - typeW - sizeW;
        if (it.changed.toMilliseconds() > 0) g.drawText (it.changed.formatted ("%d/%m/%Y %H:%M"), x + 8, 0, dateW - 8, h, juce::Justification::centredLeft, true);
        x += dateW;
        g.drawText (typeOf (it), x + 8, 0, typeW - 8, h, juce::Justification::centredLeft, true);
        x += typeW;
        if (! it.dir) g.drawText (sizeText (it.size), x, 0, sizeW - 14, h, juce::Justification::centredRight, true);
    }

    static void drawIcon (juce::Graphics& g, juce::Rectangle<float> r, const Item& it, const Pal& p)
    {
        if (it.dir)
        {
            const bool drive = it.file.getParentDirectory() == it.file;
            if (drive)
            {
                g.setColour (p.dim); g.fillRoundedRectangle (r.reduced (0.0f, 3.0f), 2.0f);
                g.setColour (p.list); g.fillRect (r.getX() + 3.0f, r.getBottom() - 6.0f, 3.0f, 1.5f);
                return;
            }
            g.setColour (p.folder.darker (0.15f));
            g.fillRoundedRectangle (r.getX(), r.getY() + 1.0f, r.getWidth() * 0.45f, 5.0f, 1.5f);                         // the tab
            g.setColour (p.folder);
            g.fillRoundedRectangle (r.getX(), r.getY() + 3.5f, r.getWidth(), r.getHeight() - 3.5f, 2.0f);                  // the folder
            g.setColour (p.folder.brighter (0.25f)); g.fillRect (r.getX() + 1.0f, r.getY() + 6.5f, r.getWidth() - 2.0f, 1.0f);
            return;
        }
        const auto page = r.withSizeKeepingCentre (r.getWidth() * 0.72f, r.getHeight() + 1.0f);
        g.setColour (juce::Colour (0xff3fb3a8)); g.fillRoundedRectangle (page, 2.0f);                                  // an audio file: a page with a waveform
        g.setColour (juce::Colours::white.withAlpha (0.95f));
        static const float hs[5] = { 0.25f, 0.6f, 0.9f, 0.5f, 0.3f };
        for (int i = 0; i < 5; ++i)
        {
            const float bx = page.getX() + 2.0f + (float) i * (page.getWidth() - 4.0f) / 5.0f, bh = hs[i] * (page.getHeight() - 5.0f);
            g.fillRect (bx, page.getCentreY() - bh * 0.5f, 1.4f, bh);
        }
    }

    void selectedRowsChanged (int row) override
    {
        if (preview != nullptr)
            preview->selectedFileChanged (row >= 0 && row < (int) shown.size() && ! items[(size_t) shown[(size_t) row]].dir ? items[(size_t) shown[(size_t) row]].file : juce::File());
    }
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override { activate (row); }
    juce::var getDragSourceDescription (const juce::SparseSet<int>& r) override   // a sound can be dragged onto a track
    {
        if (r.size() != 1 || r[0] < 0 || r[0] >= (int) shown.size() || juce::DragAndDropContainer::findParentDragContainerFor (&list) == nullptr) return {};
        const auto& it = items[(size_t) shown[(size_t) r[0]]];
        return it.dir ? juce::var() : sampledrag::describe (it.file.getFullPathName());
    }
    void returnKeyPressed (int row) override { activate (row); }

    // ---- the column headings
    struct Header : public juce::Component
    {
        explicit Header (SampleBrowser& o) : owner (o) {}
        void paint (juce::Graphics& g) override
        {
            const auto p = owner.pal();
            g.fillAll (p.list);
            g.setFont (uiFont (12.5f));
            const int w = getWidth();
            const int xs[4] = { 0, w - dateW - typeW - sizeW, w - typeW - sizeW, w - sizeW };
            const char* names[4] = { "Name", "Date modified", "Type", "Size" };
            const int col = Config::get().browserSort / 2; const bool desc = Config::get().browserSort % 2 == 1;
            for (int c = 0; c < 4; ++c)
            {
                const int x1 = c < 3 ? xs[c + 1] : w;
                const bool on = c == col;
                if (c == hot) { g.setColour (p.hover); g.fillRect (xs[c], 0, x1 - xs[c], getHeight()); }
                g.setColour (on ? p.text : p.dim);
                const bool right = c == 3;
                g.drawText (names[c], xs[c] + (c == 0 ? 40 : 8), 4, x1 - xs[c] - (right ? 22 : 12), getHeight() - 4, right ? juce::Justification::centredRight : juce::Justification::centredLeft, true);
                if (on)   // the sort arrow, centred above the heading
                {
                    juce::Path a; const float cx = (float) (xs[c] + (right ? x1 - 10 : (c == 0 ? 20 : 20 + 0)) ) , cy = 5.0f;
                    if (c == 0) a.addTriangle (cx - 4, desc ? cy : cy + 3, cx + 4, desc ? cy : cy + 3, cx, desc ? cy + 3 : cy);
                    else a.addTriangle (cx - 3.5f, desc ? cy : cy + 3, cx + 3.5f, desc ? cy : cy + 3, cx, desc ? cy + 3 : cy);
                    g.setColour (p.dim); g.fillPath (a);
                }
                if (c > 0) { g.setColour (p.line); g.fillRect (xs[c], 4, 1, getHeight() - 8); }
            }
        }
        int columnAt (int x) const
        {
            const int w = getWidth();
            if (x >= w - sizeW) return 3;
            if (x >= w - typeW - sizeW) return 2;
            if (x >= w - dateW - typeW - sizeW) return 1;
            return 0;
        }
        void mouseDown (const juce::MouseEvent& e) override { owner.sortBy (columnAt (e.x)); }
        void mouseMove (const juce::MouseEvent& e) override { const int c = columnAt (e.x); if (c != hot) { hot = c; repaint(); } }
        void mouseExit (const juce::MouseEvent&) override { hot = -1; repaint(); }
        SampleBrowser& owner;
        int hot = -1;
    };

    void sortBy (int col)
    {
        auto& c = Config::get();
        const int cur = c.browserSort / 2;
        // a new column starts ascending, except Date modified and Size which start with the newest / biggest; the same column again reverses
        c.browserSort = col == cur ? c.browserSort ^ 1 : col * 2 + ((col == 1 || col == 3) ? 1 : 0);
        c.save();
        resort();
    }

    // ---- the navigation pane
    struct NavItem { juce::String label; juce::File file; bool heading = false; bool drive = false; };
    struct NavModel : public juce::ListBoxModel
    {
        explicit NavModel (SampleBrowser& o) : owner (o) {}
        int getNumRows() override { return (int) owner.navItems.size(); }
        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool sel) override
        {
            if (row < 0 || row >= (int) owner.navItems.size()) return;
            const auto p = owner.pal();
            const auto& n = owner.navItems[(size_t) row];
            if (n.heading)
            {
                g.setColour (p.dim); g.setFont (uiFont (11.5f, true));
                g.drawText (n.label, 12, 0, w - 16, h, juce::Justification::bottomLeft, true);
                return;
            }
            const bool current = n.file == owner.dir;
            if (sel || current) { g.setColour (current ? p.sel : p.hover); g.fillRoundedRectangle (4.0f, 1.0f, (float) w - 8.0f, (float) h - 2.0f, 4.0f); }
            if (current) { g.setColour (p.accent); g.fillRoundedRectangle (4.0f, (float) h * 0.5f - 7.0f, 3.0f, 14.0f, 1.5f); }
            Item fake; fake.file = n.file; fake.dir = true;
            if (n.drive) { g.setColour (p.dim); g.fillRoundedRectangle (14.0f, (float) h * 0.5f - 5.0f, 16.0f, 10.0f, 2.0f); }
            else drawIcon (g, juce::Rectangle<float> (14.0f, (float) h * 0.5f - 8.0f, 16.0f, 15.0f), fake, p);
            g.setColour (p.text); g.setFont (uiFont (13.0f));
            g.drawText (n.label, 40, 0, w - 44, h, juce::Justification::centredLeft, true);
        }
        void listBoxItemClicked (int row, const juce::MouseEvent&) override
        {
            if (row >= 0 && row < (int) owner.navItems.size() && ! owner.navItems[(size_t) row].heading) owner.setDir (owner.navItems[(size_t) row].file, true);
        }
        SampleBrowser& owner;
    };

    void buildNav()
    {
        navItems.clear();
        navItems.push_back ({ "Quick access", {}, true });
        auto add = [this] (const juce::String& label, const juce::File& f) { if (f.isDirectory()) navItems.push_back ({ label, f }); };
        const auto samples = juce::File (Config::get().samplePath);
        if (Config::get().samplePath.isNotEmpty()) add ("Samples", samples);
        add ("Desktop", juce::File::getSpecialLocation (juce::File::userDesktopDirectory));
        add ("Music", juce::File::getSpecialLocation (juce::File::userMusicDirectory));
        add ("Documents", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory));
        add ("Downloads", juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads"));
        navItems.push_back ({ "This PC", {}, true });
        juce::Array<juce::File> roots;
        juce::File::findFileSystemRoots (roots);
        for (auto& r : roots)
        {
            auto vol = r.getVolumeLabel();
            navItems.push_back ({ (vol.isNotEmpty() ? vol : juce::String ("Local Disk")) + " (" + r.getFullPathName().trimCharactersAtEnd ("\\/") + ")", r, false, true });
        }
    }

    //==========================================================================
    juce::String search() const { return searchEd.getText().trim(); }

    void activate (int row)
    {
        if (row < 0 || row >= (int) shown.size()) return;
        const auto it = items[(size_t) shown[(size_t) row]];
        if (it.dir) setDir (it.file, true); else finish (it.file);
    }

    void goUp()
    {
        if (dir == juce::File()) return;
        const auto parent = dir.getParentDirectory();
        setDir (parent == dir ? juce::File() : parent, true);   // above a drive: the list of drives
    }

    void goBack()
    {
        if (backStack.empty()) return;
        const auto f = backStack.back();
        backStack.pop_back();
        setDir (f, false);
    }

    void setDir (const juce::File& d, bool remember)
    {
        if (remember && (d != dir || items.empty()) && ! items.empty()) { backStack.push_back (dir); if (backStack.size() > 50) backStack.erase (backStack.begin()); }
        dir = d;
        items.clear();
        searchEd.clear();
        if (d == juce::File())
        {
            juce::Array<juce::File> roots;
            juce::File::findFileSystemRoots (roots);
            for (auto& r : roots) items.push_back ({ r, true, {}, 0 });
            addressEd.setText ("This PC", false);
        }
        else
        {
            for (const auto& e : juce::RangedDirectoryIterator (d, false, "*", juce::File::findFilesAndDirectories | juce::File::ignoreHiddenFiles))
            {
                const auto f = e.getFile();
                const bool isDir = e.isDirectory();
                if (! isDir && ! f.hasFileExtension ("wav;aif;aiff;flac;ogg;mp3")) continue;
                items.push_back ({ f, isDir, e.getModificationTime(), e.getFileSize() });
            }
            addressEd.setText (d.getFullPathName(), false);
        }
        resort();
        list.deselectAllRows();
        list.scrollToEnsureRowIsOnscreen (0);
        upBtn.setEnabled (d != juce::File());
        backBtn.setEnabled (! backStack.empty());
        navList.repaint();
        if (preview != nullptr) preview->selectedFileChanged ({});
    }

    // Folders first; then by the chosen column.
    void resort()
    {
        const int col = Config::get().browserSort / 2; const bool desc = Config::get().browserSort % 2 == 1;
        std::stable_sort (items.begin(), items.end(), [col, desc] (const Item& a, const Item& b)
        {
            if (a.dir != b.dir) return a.dir;
            int c = 0;
            if (col == 1) c = a.changed < b.changed ? -1 : a.changed > b.changed ? 1 : 0;
            else if (col == 2) c = typeOf (a).compareNatural (typeOf (b));
            else if (col == 3) c = a.size < b.size ? -1 : a.size > b.size ? 1 : 0;
            if (c == 0) { c = a.file.getFileName().compareNatural (b.file.getFileName()); if (col != 0) return c < 0; }
            return desc ? c > 0 : c < 0;
        });
        refilter();
        header.repaint();
    }

    void refilter()
    {
        const auto q = search();
        shown.clear();
        for (int i = 0; i < (int) items.size(); ++i)
            if (q.isEmpty() || items[(size_t) i].file.getFileName().containsIgnoreCase (q)) shown.push_back (i);
        list.updateContent();
        list.deselectAllRows();
        list.repaint();
        repaint();
    }

    void finish (const juce::File& f)
    {
        if (done) return;
        done = true;
        preview.reset();   // stops the pre-listen sound
        auto cb = std::move (onDone);
        juce::Component::SafePointer<SampleBrowser> self (this);
        juce::MessageManager::callAsync ([self, cb, f] { if (self != nullptr) delete self.getComponent(); if (cb) cb (f); });
    }

    juce::String heading;
    std::function<void (const juce::File&)> onDone;
    std::function<void()> onLibrary;
    juce::File dir;
    std::vector<Item> items;
    std::vector<int> shown;            // indexes into items that pass the search
    std::vector<NavItem> navItems;
    std::vector<juce::File> backStack;
    juce::Rectangle<int> box, navArea, listArea;
    NavModel nav;
    Header header;
    FlatButton backBtn { *this }, upBtn { *this }, modeBtn { *this }, libBtn { *this }, openBtn { *this }, cancelBtn { *this };
    juce::TextEditor addressEd, searchEd;
    juce::ListBox list, navList;
    std::unique_ptr<SamplePreview> preview;
    int hoverRow = -1;
    bool done = false;
};
}
