#pragma once
#include "Coop.h"
#include "Config.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace tk
{
// Window for hosting / joining a co-op session.
class CoopDialog : public juce::Component, private juce::Timer
{
public:
    // Joining replaces the local song: the owner asks to save unsaved changes first and then calls proceed.
    std::function<void (std::function<void()> proceed)> confirmReplace;

    explicit CoopDialog (CoopSession& s) : session (s)
    {
        auto& cfg = Config::get();
        auto lbl = [this] (juce::Label& l, const juce::String& t) { l.setText (t, juce::dontSendNotification); addAndMakeVisible (l); };
        lbl (nameL, "Your name"); lbl (portL, "Port"); lbl (pwL, "Host password (IP only)"); lbl (addrL, "Address / code"); lbl (hostH, "Host a session"); lbl (joinH, "Join a session");
        lbl (peersL, "In the session");
        for (auto* h : { &hostH, &joinH, &peersL }) h->setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
        nameE.setText (cfg.coopName.isNotEmpty() ? cfg.coopName : juce::SystemStats::getFullUserName(), false);
        portE.setText (juce::String (cfg.coopPort), false); portE.setInputRestrictions (5, "0123456789");
        addrE.setText (cfg.coopAddress, false); addrE.setTextToShowWhenEmpty ("host address, or the host's Steam code", juce::Colours::grey);
        pwE.setPasswordCharacter ((juce::juce_wchar) 0x2022); pwE.setTextToShowWhenEmpty ("empty = generate one", juce::Colours::grey);
        for (auto* e : { &nameE, &portE, &addrE, &pwE }) addAndMakeVisible (e);
        roBox.setButtonText ("Guests are read-only (they can watch and listen, not edit)");
        roBox.onClick = [this] { session.setReadOnly (roBox.getToggleState()); };
        addAndMakeVisible (roBox);
        mixBox.setButtonText ("My mute / solo is personal (not shared with the others)");
        mixBox.setTooltip ("On: muting or soloing a track only changes what you hear, and what others mute does not affect you");
        mixBox.setToggleState (session.isPersonalMix(), juce::dontSendNotification);
        mixBox.onClick = [this] { session.setPersonalMix (mixBox.getToggleState()); };
        addAndMakeVisible (mixBox);
        hostBtn.onClick = [this] { toggleHost(); };
        joinBtn.onClick = [this] { toggleJoin(); };
        hostSteamBtn.onClick = [this] { toggleHostSteam(); };
        friendsBtn.onClick = [this] { pickFriend(); };
        for (auto* b : { &hostBtn, &hostSteamBtn, &joinBtn, &friendsBtn }) addAndMakeVisible (b);
        statusL.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (statusL);
        peers.setMultiLine (true); peers.setReadOnly (true); peers.setCaretVisible (false); peers.setScrollbarsShown (true);
        addAndMakeVisible (peers);
        juce::StringArray ips;
        for (auto& a : juce::IPAddress::getAllAddresses())
        {
            const auto t = a.toString();
            if (t.contains (".") && t.upToFirstOccurrenceOf (".", false, false).getIntValue() < 224 && ! t.startsWith ("127.") && ! t.startsWith ("169.254.")) ips.add (t);
        }
        hint.setJustificationType (juce::Justification::topLeft);
        hint.setText ("Everyone keeps a full copy of the song, so if the host closes the session the guests simply keep working on their copy "
                      "(and can host it themselves). Changes sync a few times a second; two people editing the very same pattern at the same moment "
                      "means the last change wins. Plug-in instruments / effects are not synced. The connection is password-protected and encrypted; "
                      "five wrong passwords block an address for five minutes.\n"
                      "ONLINE WITHOUT PORT FORWARDING: both of you run Steam, the host clicks \"Host via Steam\" and gives the guest the session code "
                      "(their Steam ID); no password - only people on your Steam friends list can join. The guest pastes the code in the address field - or picks the host with \"Steam friends...\" - and clicks Join.\n"
                      "Your address on this network: " + (ips.isEmpty() ? juce::String ("unknown") : ips.joinIntoString (", ")) +
                      ". For play over the internet the host forwards TCP port " + juce::String (cfg.coopPort) + " on the router (or both use a VPN such as Tailscale / ZeroTier) and shares the public address.",
                      juce::dontSendNotification);
        addAndMakeVisible (hint);
        startTimerHz (3);
        refresh();
        setSize (560, 650);
    }

    ~CoopDialog() override { stopTimer(); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        auto row = [&] (int h = 26) { auto x = r.removeFromTop (h); r.removeFromTop (6); return x; };
        { auto x = row(); nameL.setBounds (x.removeFromLeft (110)); nameE.setBounds (x); }
        r.removeFromTop (4);
        hostH.setBounds (row (22));
        { auto x = row(); portL.setBounds (x.removeFromLeft (110)); portE.setBounds (x.removeFromLeft (90)); x.removeFromLeft (14); pwL.setBounds (x.removeFromLeft (96)); pwE.setBounds (x); }
        { auto x = row(); hostBtn.setBounds (x.removeFromLeft (200)); x.removeFromLeft (10); hostSteamBtn.setBounds (x.removeFromLeft (200)); }
        roBox.setBounds (row());
        mixBox.setBounds (row());
        r.removeFromTop (6);
        joinH.setBounds (row (22));
        { auto x = row(); addrL.setBounds (x.removeFromLeft (110)); addrE.setBounds (x); }
        { auto x = row(); joinBtn.setBounds (x.removeFromLeft (200)); x.removeFromLeft (10); friendsBtn.setBounds (x.removeFromLeft (200)); }
        r.removeFromTop (4);
        statusL.setBounds (r.removeFromTop (62)); r.removeFromTop (4);
        peersL.setBounds (r.removeFromTop (22));
        peers.setBounds (r.removeFromTop (80)); r.removeFromTop (8);
        hint.setBounds (r);
    }

private:
    void saveDefaults()
    {
        auto& c = Config::get();
        c.coopName = nameE.getText().trim(); c.coopAddress = addrE.getText().trim();
        c.coopPort = juce::jlimit (1024, 65535, portE.getText().getIntValue() > 0 ? portE.getText().getIntValue() : 4455);
        c.save();
    }

    void toggleHost()
    {
        if (session.getRole() == CoopSession::Role::Host) { session.stop(); refresh(); return; }
        saveDefaults();
        juce::String err;
        if (! session.host (Config::get().coopPort, nameE.getText().trim(), pwE.getText(), err))
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Co-op", err);
        else session.setReadOnly (roBox.getToggleState());
        refresh();
    }

    void toggleHostSteam()
    {
        if (session.getRole() == CoopSession::Role::Host) { session.stop(); refresh(); return; }
        saveDefaults();
        juce::String err;
        if (! session.hostSteam (nameE.getText().trim(), pwE.getText(), err))
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Co-op via Steam", err);
        else session.setReadOnly (roBox.getToggleState());
        refresh();
    }

    // Steam friends (online first); picking one fills in their Steam ID, which is the code of the session they host.
    void pickFriend()
    {
        juce::String err;
        if (! SteamNet::get().init (err)) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Co-op via Steam", err); return; }
        const auto fr = SteamNet::get().getFriends();
        juce::PopupMenu m;
        if (fr.empty()) m.addItem (1, "No Steam friends found", false);
        for (size_t i = 0; i < fr.size() && i < 200; ++i) m.addItem ((int) i + 10, fr[i].name + (fr[i].online ? "" : "   (offline)"), true, false);
        juce::Component::SafePointer<CoopDialog> self (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&friendsBtn), [self, fr] (int r)
        {
            if (self != nullptr && r >= 10 && (size_t) (r - 10) < fr.size()) self->addrE.setText (juce::String ((juce::int64) fr[(size_t) (r - 10)].id), false);
        });
    }

    void toggleJoin()
    {
        if (session.getRole() == CoopSession::Role::Guest) { session.stop(); refresh(); return; }
        saveDefaults();
        const auto addr = addrE.getText().trim();
        if (addr.isEmpty()) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Co-op", "Enter the address of the host (or its Steam code) first."); return; }
        const bool steamCode = addr.length() >= 15 && addr.containsOnly ("0123456789");
        if (steamCode)                                                        // Steam: friends only, no password
        {
            auto go = [self = juce::Component::SafePointer<CoopDialog> (this), addr, name = nameE.getText().trim()]
            {
                if (self == nullptr) return;
                juce::String err;
                if (! self->session.joinSteam (addr, name, {}, err))
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Co-op", err);
                self->refresh();
            };
            if (confirmReplace) confirmReplace (go); else go();
            return;
        }
        // Join asks for the password in its own box (it is never stored).
        auto* aw = new juce::AlertWindow ("Join session", juce::String (steamCode ? "Password for the Steam session " : "Password for the session at ") + addr + ":", juce::MessageBoxIconType::QuestionIcon);
        aw->addTextEditor ("pw", "", "Password", true);
        aw->addButton ("Join", 1, juce::KeyPress (juce::KeyPress::returnKey));
        aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        if (auto* te = aw->getTextEditor ("pw")) te->setWantsKeyboardFocus (true);
        juce::Component::SafePointer<CoopDialog> self (this);
        const auto name = nameE.getText().trim();
        aw->enterModalState (true, juce::ModalCallbackFunction::create ([self, aw, addr, name, steamCode] (int result)
        {
            const auto pw = aw->getTextEditorContents ("pw");
            if (self == nullptr || result != 1) return;
            auto go = [self, addr, name, pw, steamCode]
            {
                if (self == nullptr) return;
                juce::String err;
                const bool ok = steamCode ? self->session.joinSteam (addr, name, pw, err) : self->session.join (addr, Config::get().coopPort, name, pw, err);
                if (! ok)
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Co-op", err);
                self->refresh();
            };
            if (self->confirmReplace) self->confirmReplace (go); else go();
        }), true);
    }

    void refresh()
    {
        using R = CoopSession::Role;
        const auto role = session.getRole();
        const bool viaSteam = session.isSteam();
        hostBtn.setButtonText (role == R::Host && ! viaSteam ? "Stop hosting" : "Host (IP address)");
        hostSteamBtn.setButtonText (role == R::Host && viaSteam ? "Stop hosting" : "Host via Steam");
        joinBtn.setButtonText (role == R::Guest ? "Leave the session" : "Join");
        hostBtn.setEnabled (role == R::None || (role == R::Host && ! viaSteam));
        hostSteamBtn.setEnabled (role == R::None || (role == R::Host && viaSteam));
        joinBtn.setEnabled (role != R::Host); friendsBtn.setEnabled (role == R::None);
        for (auto* e : { &nameE, &portE, &pwE, &addrE }) e->setEnabled (role == R::None);
        pwE.setEnabled (role == R::None);
        roBox.setEnabled (role != R::Guest);
        if (role == R::Guest) roBox.setToggleState (session.isReadOnly(), juce::dontSendNotification);
        auto st = session.getStatus();
        if (role == R::Host && viaSteam) st << "\nSteam friends only, no password. Friends join with your session code.";
        else if (role == R::Host) st << "\nPassword for guests: " << session.getPassword() << "   (share it privately)";
        statusL.setText (st, juce::dontSendNotification);
        juce::String t;
        for (auto& p : session.getPeers())
            t << (p.me ? "(you) " : "") << p.name << "   pattern " << juce::String (p.cur.pattern + 1).paddedLeft ('0', 2)
              << ", row " << p.cur.row << ", track " << p.cur.track << "\n";
        if (t != peers.getText()) peers.setText (t, false);
    }

    void timerCallback() override { refresh(); }

    CoopSession& session;
    juce::Label nameL, portL, pwL, addrL, hostH, joinH, peersL, statusL, hint;
    juce::TextEditor nameE, portE, addrE, pwE, peers;
    juce::ToggleButton roBox, mixBox;
    juce::TextButton hostBtn { "Host (IP address)" }, hostSteamBtn { "Host via Steam" }, joinBtn { "Join" }, friendsBtn { "Steam friends..." };
};
} // namespace tk
