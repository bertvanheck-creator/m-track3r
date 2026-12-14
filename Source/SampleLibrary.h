#pragma once
#include "Look.h"
#include "SampleIndex.h"
#include "SamplePreview.h"
#include <map>
#include <set>

namespace tk
{
// The indexed sample library: an overview of every sample in a folder (and its subfolders) that you can filter and sort by kind (one-shot / loop /
// long), type, style, pack, key and BPM, and pre-listen. It covers its parent like the standard sample browser and hands the chosen file to the same
// kind of callback, so it can be used wherever the standard browser is (the "Library" and "Standard browser" buttons switch between the two).
class SampleLibraryBrowser : public juce::Component, private juce::TableListBoxModel, private juce::Timer
{
public:
    SampleLibraryBrowser (const juce::String& title, SampleIndex& index, juce::AudioDeviceManager* previewDevices, float songBpm, int songRoot, int songScale,
                          std::function<void (const juce::File&)> done, std::function<void()> standard)
        : heading (title), idx (index), onDone (std::move (done)), onStandard (std::move (standard)), bpmSong (songBpm), rootSong (songRoot), scaleSong (songScale)
    {
        setWantsKeyboardFocus (true);
        auto btn = [this] (juce::TextButton& b, const juce::String& text, const juce::String& tip = {}) { b.setButtonText (text); b.setTooltip (tip); b.setWantsKeyboardFocus (false); addAndMakeVisible (b); };
        btn (folderBtn, "Choose folder...", "The folder that holds your samples: it is scanned together with all its subfolders");
        btn (rescanBtn, "Rescan", "Look for new, changed and removed files (files that did not change are not analysed again). Hold Shift to also try the files again that could not be read.");
        btn (standardBtn, "Standard browser", "Switch to the standard file browser");
        btn (resetBtn, "Clear filters", "Remove every filter and the search text: all samples are shown again");
        btn (matchBtn, "Match song", "Set the BPM range around the tempo of this song and the key to the scale of the song");
        btn (addBtn, "Open"); btn (cancelBtn, "Cancel");
        btn (editBtn, "Edit tags...", "Correct the kind (one-shot / loop / long), type or style of the selected samples. Corrections are remembered and survive rescans. (Select several with Ctrl / Shift.)");
        folderBtn.onClick = [this] { chooseFolder(); };
        rescanBtn.onClick = [this] { idx.startScan (juce::ModifierKeys::currentModifiers.isShiftDown()); };
        standardBtn.onClick = [this] { auto f = onStandard; finish ({}, false); if (f) f(); };
        resetBtn.onClick = [this] { resetFilters(); };
        matchBtn.onClick = [this] { matchSong(); };
        addBtn.onClick = [this] { choose (table.getSelectedRow()); };
        cancelBtn.onClick = [this] { finish ({}); };
        editBtn.onClick = [this] { showEditMenu (true); };

        auto combo = [this] (juce::ComboBox& c, const juce::String& all) { c.addItem (all, 1); c.setSelectedId (1, juce::dontSendNotification); c.onChange = [this] { rebuild(); }; addAndMakeVisible (c); };
        combo (kindBox, "Any kind"); kindBox.addItem ("One-shot", 2); kindBox.addItem ("Loop", 3); kindBox.addItem ("Long (pad, texture, vocal, track)", 4);
        combo (typeBox, "Any type"); combo (styleBox, "Any style"); combo (packBox, "Any pack");
        combo (keyBox, "Any key"); for (int i = 0; i < 12; ++i) keyBox.addItem (SampleAnalysis::noteName (i), 2 + i);
        combo (scaleBox, "Any scale"); scaleBox.addItem ("Major", 2); scaleBox.addItem ("Minor", 3);
        keyBox.setTooltip ("One-shots match on their pitch, loops on their key (the relative major / minor counts as the same key)");
        for (auto* e : { &bpmFrom, &bpmTo, &searchEd })
        {
            e->setMultiLine (false); e->setReturnKeyStartsNewLine (false); addAndMakeVisible (*e);
            e->onTextChange = [this] { filterPending = true; lastTyped = juce::Time::getMillisecondCounter(); };   // filtered a moment after the last key (a big library takes a while per pass)
        }
        bpmFrom.setInputRestrictions (4, "0123456789"); bpmTo.setInputRestrictions (4, "0123456789");
        bpmFrom.setTextToShowWhenEmpty ("BPM from", juce::Colours::grey); bpmTo.setTextToShowWhenEmpty ("to", juce::Colours::grey);
        searchEd.setTextToShowWhenEmpty ("Search name, folder, style...", juce::Colours::grey);
        halfBtn.setButtonText ("Half / double time"); halfBtn.setToggleState (true, juce::dontSendNotification); halfBtn.onClick = [this] { rebuild(); };
        halfBtn.setTooltip ("Also show loops that run at half or double the BPM range"); addAndMakeVisible (halfBtn);
        autoBtn.setButtonText ("Play on select"); autoBtn.setToggleState (previewDevices != nullptr, juce::dontSendNotification); addAndMakeVisible (autoBtn);

        table.setModel (this);
        table.setRowHeight (24);
        auto& h = table.getHeader();
        h.addColumn ("Name", 1, 300, 120, 600, juce::TableHeaderComponent::defaultFlags);
        h.addColumn ("Kind", 2, 70, 50, 120, juce::TableHeaderComponent::defaultFlags);
        h.addColumn ("Type", 3, 90, 50, 160, juce::TableHeaderComponent::defaultFlags);
        h.addColumn ("Style", 4, 110, 50, 220, juce::TableHeaderComponent::defaultFlags);
        h.addColumn ("Pack", 5, 150, 50, 300, juce::TableHeaderComponent::defaultFlags);
        h.addColumn ("Key", 6, 70, 40, 120, juce::TableHeaderComponent::defaultFlags);
        h.addColumn ("BPM", 7, 60, 40, 120, juce::TableHeaderComponent::defaultFlags);
        h.addColumn ("Length", 8, 70, 40, 120, juce::TableHeaderComponent::defaultFlags);
        {
            const auto th = Config::get().theme();
            h.setColour (juce::TableHeaderComponent::backgroundColourId, th.raised);
            h.setColour (juce::TableHeaderComponent::textColourId, th.text);
            h.setColour (juce::TableHeaderComponent::outlineColourId, th.border);
            h.setColour (juce::TableHeaderComponent::highlightColourId, th.accent.withAlpha (0.35f));
            table.setColour (juce::ListBox::backgroundColourId, th.card);
            table.setColour (juce::ListBox::outlineColourId, th.border); table.setOutlineThickness (1);
        }
        h.setSortColumnId (1, true);
        table.setMultipleSelectionEnabled (true);
        table.addMouseListener (this, true);
        addAndMakeVisible (table);
        if (previewDevices != nullptr) preview = std::make_unique<SamplePreview> (*previewDevices);

        restoreFilters();
        refreshLists();
        rebuild();
        if (idx.getRoot().isDirectory() && ! idx.hasScanned()) idx.startScan();   // once per program run; after that the Rescan button
        startTimerHz (10);
    }

    ~SampleLibraryBrowser() override { stopTimer(); }

    static void show (juce::Component& parent, const juce::String& title, SampleIndex& index, juce::AudioDeviceManager* previewDevices, float songBpm, int songRoot, int songScale,
                      std::function<void (const juce::File&)> done, std::function<void()> standard)
    {
        auto* b = new SampleLibraryBrowser (title, index, previewDevices, songBpm, songRoot, songScale, std::move (done), std::move (standard));
        parent.addAndMakeVisible (b);
        b->setBounds (parent.getLocalBounds());
        b->toFront (true);
        b->grabKeyboardFocus();
    }

    // for the pictures of the manual: runs `body` (which opens a browser) with these filters; the file with the filters the user remembered is left as it was
    static void withDemoFilters (int kind, const juce::String& from, const juce::String& to, const std::function<void()>& body)
    {
        const auto ff = savedFile(); const bool had = ff.existsAsFile(); const auto old = ff.loadFileAsString();
        auto& sv = saved(); sv = Saved(); sv.loaded = true; sv.kind = kind; sv.from = from; sv.to = to;
        body();
        if (had) ff.replaceWithText (old); else ff.deleteFile();
        sv = Saved();
    }

    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        g.fillAll (juce::Colours::black.withAlpha (0.55f));
        g.setColour (th.card); g.fillRoundedRectangle (box.toFloat(), 8.0f);
        g.setColour (th.border); g.drawRoundedRectangle (box.toFloat().reduced (0.5f), 8.0f, 1.0f);
        g.setColour (th.text); g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        g.drawText (heading, box.getX() + 16, box.getY() + 8, 400, 22, juce::Justification::centredLeft);
        g.setColour (th.textDim); g.setFont (juce::FontOptions (12.0f));
        g.drawText (status, statusArea, juce::Justification::centredLeft);
        g.drawText (juce::String ((int) rows.size()) + " of " + juce::String ((int) all.size()) + " samples", countArea, juce::Justification::centredLeft);
        if (idx.getRoot().isDirectory() == false)
        {
            g.setColour (th.text); g.setFont (juce::FontOptions (14.0f));
            g.drawText ("Choose the folder that holds your samples: it is scanned with all its subfolders.", table.getBounds(), juce::Justification::centred);
        }
    }

    void resized() override
    {
        box = getLocalBounds().withSizeKeepingCentre (juce::jmin (1180, getWidth() - 16), juce::jmin (720, getHeight() - 16));
        auto r = box.reduced (14, 8);
        auto top = r.removeFromTop (30);
        r.removeFromTop (4);
        standardBtn.setBounds (top.removeFromRight (130)); top.removeFromRight (8);
        rescanBtn.setBounds (top.removeFromRight (80)); top.removeFromRight (8);
        folderBtn.setBounds (top.removeFromRight (130)); top.removeFromRight (12);
        statusArea = top.removeFromRight (juce::jmin (420, top.getWidth() - 220));
        auto f1 = r.removeFromTop (28); r.removeFromTop (6);
        searchEd.setBounds (f1.removeFromLeft (260)); f1.removeFromLeft (8);
        kindBox.setBounds (f1.removeFromLeft (170)); f1.removeFromLeft (6);
        typeBox.setBounds (f1.removeFromLeft (120)); f1.removeFromLeft (6);
        styleBox.setBounds (f1.removeFromLeft (120)); f1.removeFromLeft (6);
        packBox.setBounds (f1.removeFromLeft (160));
        auto f2 = r.removeFromTop (28); r.removeFromTop (6);
        keyBox.setBounds (f2.removeFromLeft (100)); f2.removeFromLeft (6);
        scaleBox.setBounds (f2.removeFromLeft (100)); f2.removeFromLeft (14);
        bpmFrom.setBounds (f2.removeFromLeft (72)); f2.removeFromLeft (6);
        bpmTo.setBounds (f2.removeFromLeft (56)); f2.removeFromLeft (10);
        halfBtn.setBounds (f2.removeFromLeft (140)); f2.removeFromLeft (10);
        matchBtn.setBounds (f2.removeFromLeft (100)); f2.removeFromLeft (8);
        resetBtn.setBounds (f2.removeFromLeft (110)); f2.removeFromLeft (14);
        autoBtn.setBounds (f2.removeFromLeft (130));
        auto bottom = r.removeFromBottom (30);
        cancelBtn.setBounds (bottom.removeFromRight (90)); bottom.removeFromRight (8);
        addBtn.setBounds (bottom.removeFromRight (90));
        countArea = bottom.removeFromLeft (190);
        editBtn.setBounds (bottom.removeFromLeft (110));
        r.removeFromBottom (4);
        table.setBounds (r);
    }

    void closeAfterDrag() { finish ({}); }
    void mouseDown (const juce::MouseEvent& e) override { if (e.eventComponent == this && ! box.contains (e.getPosition())) finish ({}); }
    void parentSizeChanged() override { if (auto* p = getParentComponent()) setBounds (p->getLocalBounds()); }

    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::escapeKey) { finish ({}); return true; }
        if (k == juce::KeyPress::returnKey) { choose (table.getSelectedRow()); return true; }
        if (k == juce::KeyPress::spaceKey) { audition (table.getSelectedRow(), true); return true; }
        if (k == juce::KeyPress ('f', juce::ModifierKeys::ctrlModifier, 0)) { searchEd.grabKeyboardFocus(); return true; }
        return table.keyPressed (k);
    }

private:
    //==========================================================================  table model
    int getNumRows() override { return (int) rows.size(); }
    const SampleInfo& at (int row) const { return all[(size_t) rows[(size_t) row]]; }

    void paintRowBackground (juce::Graphics& g, int row, int, int, bool selected) override
    {
        const auto th = Config::get().theme();
        if (selected) g.fillAll (th.accent.withAlpha (0.35f));
        else if (row % 2 == 1) g.fillAll (th.raised.withAlpha (0.5f));
    }

    void paintCell (juce::Graphics& g, int row, int col, int w, int h, bool) override
    {
        if (row < 0 || row >= (int) rows.size()) return;
        const auto th = Config::get().theme();
        const auto& s = at (row);
        juce::String t; juce::Colour c = th.text;
        switch (col)
        {
            case 1: t = names[(size_t) rows[(size_t) row]]; break;
            case 2: t = s.kind == 0 ? "One-shot" : s.kind == 1 ? "Loop" : "Long"; c = s.kind == 0 ? th.accent2 : s.kind == 1 ? th.accent : th.textDim; break;
            case 3: t = s.type; break;
            case 4: t = s.style; c = th.textDim; break;
            case 5: t = s.pack; c = th.textDim; break;
            case 6: t = SampleAnalysis::keyText (s); break;
            case 7: t = s.bpm > 0 ? juce::String (s.bpm, s.bpm == std::floor (s.bpm) ? 0 : 1) : juce::String(); break;
            case 8: t = s.secs < 10 ? juce::String (s.secs, 2) + " s" : juce::String (s.secs, 1) + " s"; c = th.textDim; break;
            default: break;
        }
        int x0 = 6;
        if (col == 1 && s.edited) { g.setColour (th.accent2); g.fillEllipse (5.0f, (float) h * 0.5f - 3.0f, 6.0f, 6.0f); x0 = 16; }   // corrected by hand
        g.setColour (c); g.setFont (juce::FontOptions (13.0f));
        g.drawText (t, x0, 0, w - x0 - 2, h, juce::Justification::centredLeft, true);
    }

    void sortOrderChanged (int col, bool forward) override { sortCol = col; sortFwd = forward; sortRows(); table.updateContent(); table.repaint(); }
    void selectedRowsChanged (int row) override { if (autoBtn.getToggleState() && ! restoringSelection) audition (row, false); }
    void cellDoubleClicked (int row, int, const juce::MouseEvent&) override { choose (row); }
    void returnKeyPressed (int row) override { choose (row); }
    juce::var getDragSourceDescription (const juce::SparseSet<int>& r) override   // a sound can be dragged onto a track
    { return r.isEmpty() || r[0] < 0 || r[0] >= (int) rows.size() || juce::DragAndDropContainer::findParentDragContainerFor (&table) == nullptr ? juce::var() : sampledrag::describe (at (r[0]).path); }

    void cellClicked (int row, int, const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu() || row < 0 || row >= (int) rows.size()) return;
        if (! table.isRowSelected (row)) table.selectRow (row);
        showEditMenu (false);
    }

    //==========================================================================  hand-made corrections
    juce::StringArray selectedPaths() const
    {
        juce::StringArray out;
        const auto sel = table.getSelectedRows();
        for (int i = 0; i < sel.size(); ++i) { const int r = sel[i]; if (r >= 0 && r < (int) rows.size()) out.add (at (r).path); }
        return out;
    }

    void showEditMenu (bool fromButton)
    {
        const auto paths = selectedPaths();
        const int n = paths.size();
        juce::PopupMenu m;
        if (! fromButton) { m.addItem (1, "Open (use this sample)"); m.addItem (2, "Play"); m.addItem (3, "Show in Explorer"); m.addSeparator(); }
        m.addSectionHeader (n == 0 ? "Select samples to edit" : n == 1 ? "Edit this sample" : "Edit " + juce::String (n) + " samples");
        juce::PopupMenu k; k.addItem (10, "One-shot"); k.addItem (11, "Loop"); k.addItem (12, "Long (pad, texture, vocal, track)");
        m.addSubMenu ("Kind", k, n > 0);
        menuTypes.clear();
        for (auto* t : { "kick", "snare", "clap", "hat", "open hat", "perc", "bass", "synth", "pad", "vocal", "fx", "texture", "drum loop", "bass loop", "melody loop", "other" }) menuTypes.add (t);
        for (int i = 1; i < typeBox.getNumItems(); ++i) menuTypes.addIfNotAlreadyThere (typeBox.getItemText (i));
        juce::PopupMenu t;
        for (int i = 0; i < menuTypes.size() && i < 150; ++i) t.addItem (100 + i, menuTypes[i]);
        t.addSeparator(); t.addItem (299, "Other...");
        m.addSubMenu ("Type", t, n > 0);
        menuStyles.clear();
        for (int i = 1; i < styleBox.getNumItems(); ++i) menuStyles.add (styleBox.getItemText (i));
        juce::PopupMenu st;
        for (int i = 0; i < menuStyles.size() && i < 90; ++i) st.addItem (300 + i, menuStyles[i]);
        st.addSeparator(); st.addItem (398, "Type your own..."); st.addItem (399, "No style");
        m.addSubMenu ("Style", st, n > 0);
        bool anyEdited = false; { const auto sel = table.getSelectedRows(); for (int i = 0; i < sel.size() && ! anyEdited; ++i) if (sel[i] >= 0 && sel[i] < (int) rows.size()) anyEdited = at (sel[i]).edited; }
        m.addItem (20, "Back to the automatic values", anyEdited);
        juce::Component::SafePointer<SampleLibraryBrowser> safe (this);
        const int row = table.getSelectedRow();
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (fromButton ? static_cast<juce::Component*> (&editBtn) : static_cast<juce::Component*> (&table)),
                         [safe, paths, row] (int r)
        {
            if (safe == nullptr || r == 0) return;
            if (r == 1) safe->choose (row); else if (r == 2) safe->audition (row, true);
            else if (r == 3 && row >= 0 && row < (int) safe->rows.size()) juce::File (safe->at (row).path).revealToUser();
            else safe->handleEdit (r, paths);
        });
    }

    void handleEdit (int r, const juce::StringArray& paths)
    {
        if (paths.isEmpty()) return;
        if (r >= 10 && r <= 12) applyEdits (paths, r - 10, nullptr, nullptr);
        else if (r >= 100 && r < 299 && r - 100 < menuTypes.size()) { const auto v = menuTypes[r - 100]; applyEdits (paths, -1, &v, nullptr); }
        else if (r == 299) askText ("Type", "Name the type of sound (kick, snare, bass, pad, drum loop...):", [this, paths] (const juce::String& v) { applyEdits (paths, -1, &v, nullptr); });
        else if (r >= 300 && r < 398 && r - 300 < menuStyles.size()) { const auto v = menuStyles[r - 300]; applyEdits (paths, -1, nullptr, &v); }
        else if (r == 398) askText ("Style", "Style words, separated by commas (for example: dnb, jungle):", [this, paths] (const juce::String& v) { applyEdits (paths, -1, nullptr, &v); });
        else if (r == 399) { const juce::String none; applyEdits (paths, -1, nullptr, &none); }
        else if (r == 20) { idx.clearEdits (paths); reloadAll(); }
    }

    void applyEdits (const juce::StringArray& paths, int kind, const juce::String* type, const juce::String* style)
    {
        idx.setEdits (paths, kind, type, style);
        reloadAll();
    }

    void reloadAll() { refreshLists(); rebuild(); lastRefresh = juce::Time::getMillisecondCounter(); }

    void askText (const juce::String& title, const juce::String& message, std::function<void (const juce::String&)> cb)
    {
        auto* aw = new juce::AlertWindow (title, message, juce::MessageBoxIconType::NoIcon, this);
        aw->addTextEditor ("t", {});
        aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<SampleLibraryBrowser> safe (this);
        aw->enterModalState (true, juce::ModalCallbackFunction::create ([aw, safe, cb] (int result)
        {
            if (result == 1 && safe != nullptr) cb (aw->getTextEditorContents ("t").trim().toLowerCase());
        }), true);
    }

    //==========================================================================  filtering and sorting
    void refreshLists()
    {
        all = idx.snapshot();
        lastVersion = idx.getVersion();
        const size_t n = all.size();
        names.resize (n); lowers.resize (n); styleKeys.resize (n);
        std::set<juce::String> types, styles; std::map<juce::String, int> packCount;
        juce::String lastStyle, lastKey = ",";
        for (size_t i = 0; i < n; ++i)
        {
            const auto& s = all[i];
            const juce::File f (s.path);
            auto nm = f.getFileNameWithoutExtension(); if (nm.isEmpty()) nm = f.getFileName();
            lowers[i] = (nm + " " + s.type + " " + s.style + " " + s.pack + " " + f.getParentDirectory().getFileName()).toLowerCase();
            names[i] = nm;
            if (s.style != lastStyle)    // files next to each other mostly share the style: split it only when it changes
            {
                lastStyle = s.style; lastKey = ",";
                for (auto& st : juce::StringArray::fromTokens (s.style, ",", " ")) if (st.isNotEmpty()) { styles.insert (st); lastKey << st << ","; }
            }
            styleKeys[i] = lastKey;
            types.insert (s.type);
            if (s.pack.isNotEmpty()) ++packCount[s.pack];
        }
        // a drop-down with thousands of entries is slow to open: offer the biggest packs only (the search box finds the rest)
        std::vector<std::pair<int, juce::String>> pk;
        for (auto& kv : packCount) pk.push_back ({ kv.second, kv.first });
        std::sort (pk.begin(), pk.end(), [] (const auto& a, const auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
        juce::StringArray packs; for (size_t i = 0; i < pk.size() && i < 150; ++i) packs.add (pk[i].second);
        packs.sort (true);
        juce::StringArray tv, sv; for (auto& t : types) tv.add (t); for (auto& t : styles) sv.add (t);
        auto fill = [] (juce::ComboBox& c, const juce::StringArray& v)
        {
            const auto cur = c.getSelectedId() > 1 ? c.getText() : juce::String();
            const auto first = c.getItemText (0);
            c.clear (juce::dontSendNotification); c.addItem (first, 1);
            int sel = 1;
            for (int i = 0; i < v.size(); ++i) { if (v[i].isEmpty()) continue; c.addItem (v[i], i + 2); if (v[i] == cur) sel = i + 2; }
            c.setSelectedId (sel, juce::dontSendNotification);
        };
        fill (typeBox, tv); fill (styleBox, sv); fill (packBox, packs);
        packBox.setTooltip (pk.size() > 150 ? "The 150 biggest packs; type a pack name in the search box to find the others" : "");
    }

    // the filters are remembered (also after the program is closed)
    struct Saved { int kind = 1, key = 1, scale = 1; juce::String type, style, pack, from, to, search; bool half = true, loaded = false; };
    static Saved& saved() { static Saved s; return s; }
    static juce::File savedFile() { return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("M-Track3r").getChildFile ("library_filters.txt"); }
    void restoreFilters()
    {
        auto& sv = saved();
        if (! sv.loaded)
        {
            sv.loaded = true;
            juce::StringArray l; l.addLines (savedFile().loadFileAsString());
            if (l.size() >= 10) { sv.kind = l[0].getIntValue(); sv.key = l[1].getIntValue(); sv.scale = l[2].getIntValue(); sv.type = l[3]; sv.style = l[4]; sv.pack = l[5]; sv.from = l[6]; sv.to = l[7]; sv.search = l[8]; sv.half = l[9] != "0"; }
        }
        kindBox.setSelectedId (juce::jlimit (1, kindBox.getNumItems(), sv.kind), juce::dontSendNotification);
        keyBox.setSelectedId (juce::jlimit (1, keyBox.getNumItems(), sv.key), juce::dontSendNotification);
        scaleBox.setSelectedId (juce::jlimit (1, scaleBox.getNumItems(), sv.scale), juce::dontSendNotification);
        if (sv.type.isNotEmpty()) { typeBox.addItem (sv.type, 2); typeBox.setSelectedId (2, juce::dontSendNotification); }   // (refreshLists keeps it when it is in the list)
        if (sv.style.isNotEmpty()) { styleBox.addItem (sv.style, 2); styleBox.setSelectedId (2, juce::dontSendNotification); }
        if (sv.pack.isNotEmpty()) { packBox.addItem (sv.pack, 2); packBox.setSelectedId (2, juce::dontSendNotification); }
        bpmFrom.setText (sv.from, juce::dontSendNotification); bpmTo.setText (sv.to, juce::dontSendNotification); searchEd.setText (sv.search, juce::dontSendNotification);
        halfBtn.setToggleState (sv.half, juce::dontSendNotification);
    }
    void saveFilters()
    {
        auto& sv = saved();
        sv.kind = kindBox.getSelectedId(); sv.key = keyBox.getSelectedId(); sv.scale = scaleBox.getSelectedId();
        sv.type = typeBox.getSelectedId() > 1 ? typeBox.getText() : juce::String(); sv.style = styleBox.getSelectedId() > 1 ? styleBox.getText() : juce::String(); sv.pack = packBox.getSelectedId() > 1 ? packBox.getText() : juce::String();
        sv.from = bpmFrom.getText(); sv.to = bpmTo.getText(); sv.search = searchEd.getText().replaceCharacters ("\r\n", "  "); sv.half = halfBtn.getToggleState();
        juce::StringArray out; out.add (juce::String (sv.kind)); out.add (juce::String (sv.key)); out.add (juce::String (sv.scale)); out.add (sv.type); out.add (sv.style); out.add (sv.pack);
        out.add (sv.from); out.add (sv.to); out.add (sv.search); out.add (sv.half ? "1" : "0");
        const auto f = savedFile(); f.getParentDirectory().createDirectory();
        f.replaceWithText (out.joinIntoString ("\n") + "\n");
    }

    void resetFilters()
    {
        for (auto* c : { &kindBox, &typeBox, &styleBox, &packBox, &keyBox, &scaleBox }) c->setSelectedId (1, juce::dontSendNotification);
        bpmFrom.setText ("", juce::dontSendNotification); bpmTo.setText ("", juce::dontSendNotification); searchEd.setText ("", juce::dontSendNotification);
        rebuild();
    }

    void matchSong()
    {
        if (bpmSong > 0) { bpmFrom.setText (juce::String (juce::roundToInt (bpmSong * 0.94f)), juce::dontSendNotification); bpmTo.setText (juce::String (juce::roundToInt (bpmSong * 1.06f)), juce::dontSendNotification); }
        if (rootSong >= 0) { keyBox.setSelectedId (2 + rootSong, juce::dontSendNotification); scaleBox.setSelectedId (scaleSong == 1 ? 3 : scaleSong == 0 ? 2 : 1, juce::dontSendNotification); }
        rebuild();
    }

    bool keyMatches (const SampleInfo& s, int r, int sc) const
    {
        if (s.kind == 0) return s.note >= 0 && s.note % 12 == r;
        if (s.root < 0) return false;
        if (sc < 0) return s.root == r;
        if (s.root == r && s.scale == sc) return true;
        if (sc == 1) return s.scale == 0 && s.root == (r + 3) % 12;    // the relative major of the minor key
        return s.scale == 1 && s.root == (r + 9) % 12;                 // the relative minor of the major key
    }

    void rebuild()
    {
        if (! all.empty()) saveFilters();
        const auto sel = selectedPath();
        rows.clear();
        const int kind = kindBox.getSelectedId() - 2;
        const auto type = typeBox.getSelectedId() > 1 ? typeBox.getText() : juce::String();
        const auto styleKey = styleBox.getSelectedId() > 1 ? "," + styleBox.getText() + "," : juce::String();
        const auto pack = packBox.getSelectedId() > 1 ? packBox.getText() : juce::String();
        const int kr = keyBox.getSelectedId() - 2, ks = scaleBox.getSelectedId() - 2;
        const double b0 = bpmFrom.getText().getDoubleValue(), b1 = bpmTo.getText().getDoubleValue();
        const bool bpmOn = b0 > 0 || b1 > 0, half = halfBtn.getToggleState();
        const auto words = juce::StringArray::fromTokens (searchEd.getText().toLowerCase(), " ", "");
        rows.reserve (all.size());
        for (size_t i = 0; i < all.size(); ++i)
        {
            const auto& s = all[i];
            if (kind >= 0 && s.kind != kind) continue;
            if (type.isNotEmpty() && s.type != type) continue;
            if (styleKey.isNotEmpty() && ! styleKeys[i].contains (styleKey)) continue;
            if (pack.isNotEmpty() && s.pack != pack) continue;
            if (kr >= 0 && ! keyMatches (s, kr, ks)) continue;
            if (kr < 0 && ks >= 0 && (s.kind == 0 || s.scale != ks)) continue;
            if (bpmOn)
            {
                if (s.bpm <= 0) continue;
                auto in = [&] (double v) { return (b0 <= 0 || v >= b0) && (b1 <= 0 || v <= b1); };
                if (! (in (s.bpm) || (half && (in (s.bpm * 2.0) || in (s.bpm * 0.5))))) continue;
            }
            if (words.size() > 0)
            {
                bool ok = true; for (auto& w : words) if (! lowers[i].contains (w)) { ok = false; break; }
                if (! ok) continue;
            }
            rows.push_back ((int) i);
        }
        sortRows();
        table.updateContent(); table.repaint();
        restoringSelection = true;   // (putting the selection back must not play the sample again)
        if (sel.isNotEmpty()) for (size_t i = 0; i < rows.size(); ++i) if (all[(size_t) rows[i]].path == sel) { table.selectRow ((int) i, true, false); break; }
        restoringSelection = false;
        repaint();
    }

    void sortRows()
    {
        const int col = sortCol; const bool fwd = sortFwd;
        const auto* A = &all; const auto* N = &names;
        std::stable_sort (rows.begin(), rows.end(), [col, fwd, A, N] (int ia, int ib)
        {
            const auto& a = (*A)[(size_t) ia]; const auto& b = (*A)[(size_t) ib];
            int c = 0;
            switch (col)
            {
                case 1: c = (*N)[(size_t) ia].compareIgnoreCase ((*N)[(size_t) ib]); break;
                case 2: c = a.kind - b.kind; break;
                case 3: c = a.type.compareIgnoreCase (b.type); break;
                case 4: c = a.style.compareIgnoreCase (b.style); break;
                case 5: c = a.pack.compareIgnoreCase (b.pack); break;
                case 6: { const int ka = a.kind == 0 ? (a.note >= 0 ? a.note % 12 : 99) : (a.root >= 0 ? a.root : 99), kb = b.kind == 0 ? (b.note >= 0 ? b.note % 12 : 99) : (b.root >= 0 ? b.root : 99); c = ka - kb; break; }
                case 7: c = a.bpm < b.bpm ? -1 : a.bpm > b.bpm ? 1 : 0; break;
                case 8: c = a.secs < b.secs ? -1 : a.secs > b.secs ? 1 : 0; break;
                default: break;
            }
            return fwd ? c < 0 : c > 0;
        });
    }

    juce::String selectedPath() const { const int r = table.getSelectedRow(); return r >= 0 && r < (int) rows.size() && (size_t) rows[(size_t) r] < all.size() ? at (r).path : juce::String(); }   // (rows may be older than 'all' for a moment)

    //==========================================================================  actions
    void audition (int row, bool force)
    {
        if (preview == nullptr || row < 0 || row >= (int) rows.size()) return;
        (void) force;
        preview->selectedFileChanged (juce::File (at (row).path));
    }

    void choose (int row)
    {
        if (row < 0 || row >= (int) rows.size()) return;
        finish (juce::File (at (row).path));
    }

    void chooseFolder()
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose the folder with your samples", idx.getRoot().isDirectory() ? idx.getRoot() : juce::File::getSpecialLocation (juce::File::userMusicDirectory));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [safe = juce::Component::SafePointer<SampleLibraryBrowser> (this)] (const juce::FileChooser& fc)
        {
            if (safe == nullptr) return;
            const auto d = fc.getResult();
            if (d.isDirectory()) { safe->idx.setRoot (d); safe->idx.startScan(); safe->refreshLists(); safe->rebuild(); }
        });
    }

    void timerCallback() override
    {
        if (filterPending && juce::Time::getMillisecondCounter() - lastTyped >= 180) { filterPending = false; rebuild(); }
        // while a big scan runs the snapshot changes constantly: refresh at most every 2 s (and once more when it ends), so the window stays responsive
        const bool scanning = idx.isScanning(), changed = idx.getVersion() != lastVersion;
        if (changed && (! scanning || juce::Time::getMillisecondCounter() - lastRefresh > 2000)) { refreshLists(); rebuild(); lastRefresh = juce::Time::getMillisecondCounter(); }
        juce::String s;
        if (idx.isScanning()) s = "Scanning: " + juce::String (idx.getDone()) + " of " + juce::String (idx.getTotal()) + " files (" + juce::String (idx.getAnalysedCount()) + " analysed)";
        else if (idx.getRoot().isDirectory()) s = idx.getRoot().getFullPathName();
        if (s != status) { status = s; repaint (statusArea); }
    }

    void finish (const juce::File& f, bool callDone = true)
    {
        stopTimer();
        if (preview != nullptr) preview.reset();
        auto cb = onDone;
        auto* parent = getParentComponent();
        if (parent != nullptr) parent->removeChildComponent (this);
        juce::MessageManager::callAsync ([this] { delete this; });
        if (callDone && cb) cb (f);
    }

    juce::String heading;
    SampleIndex& idx;
    std::function<void (const juce::File&)> onDone;
    std::function<void()> onStandard;
    float bpmSong; int rootSong, scaleSong;

    juce::TextButton folderBtn, rescanBtn, standardBtn, resetBtn, matchBtn, addBtn, cancelBtn, editBtn;
    juce::ComboBox kindBox, typeBox, styleBox, packBox, keyBox, scaleBox;
    juce::TextEditor bpmFrom, bpmTo, searchEd;
    juce::ToggleButton halfBtn, autoBtn;
    juce::TableListBox table;
    std::unique_ptr<SamplePreview> preview;
    std::unique_ptr<juce::FileChooser> chooser;
    std::vector<SampleInfo> all;
    std::vector<juce::String> names, lowers, styleKeys;   // per sample: display name, lower-case search text, ",style,style,"
    std::vector<int> rows;                                 // indexes into 'all' that pass the filters, in table order
    juce::uint32 lastRefresh = 0;
    juce::StringArray menuTypes, menuStyles;
    bool restoringSelection = false, filterPending = false; juce::uint32 lastTyped = 0;
    juce::Rectangle<int> box, statusArea, countArea;
    juce::String status;
    int lastVersion = -1, sortCol = 1; bool sortFwd = true;
};
}
