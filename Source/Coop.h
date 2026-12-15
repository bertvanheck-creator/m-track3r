#pragma once
#include "Song.h"
#include "Effects.h"
#include "CoopCrypto.h"
#include "CoopStream.h"
#include "SteamNet.h"
#include <juce_core/juce_core.h>
#include <deque>
#include <map>
#include <set>
#include <atomic>

namespace tk
{
// Peer-to-peer co-op over TCP. One peer hosts (listens on a port), up to three others join by address. Every peer keeps a COMPLETE copy
// of the song, so when the host closes the session the guests simply carry on working on their own copy (and can host it themselves).
//
// Synchronisation is by components: the song settings ("meta": tempo, tracks, effects, order list, modulation), every pattern ("p<i>")
// and every instrument ("i<i>"). Each peer polls its song a few times a second, hashes every component and sends the ones that changed
// (instrument sample data only when the sample itself changed). The host relays patches between guests. Concurrent edits of the SAME
// component resolve as last writer wins; edits to different patterns / instruments never collide.
// Not synced: hosted plug-ins (instrument or effect), they stay as they are on every machine.
//
// Security (see CoopCrypto.h): the host always has a password (a random one is generated when the field is empty). The password never
// travels: the host sends a random nonce + salt, the guest proves knowledge with HMAC-SHA256 over a PBKDF2 key, the host proves it back
// (so a fake host is detected), and both derive per-direction session keys. Every later frame is ChaCha20-encrypted, HMAC-authenticated
// and counter-checked (no tampering, replay or reordering). Frames are length-checked before anything is allocated (16 KB before login).
// Repeated wrong passwords lock the sender's address out for 5 minutes. The host can make guests read-only.
// Honest limits: a recorded handshake still allows an offline guess of a weak password (generated passwords are 60 bits), and there is no
// forward secrecy.
class CoopSession : private juce::Timer
{
public:
    enum class Role { None, Host, Guest };
    struct Cursor { int pattern = 0, row = 0, track = 0; };
    struct PeerInfo { int id = 0; juce::String name; Cursor cur; bool me = false; };

    std::function<void (bool wholeSong)> onRemoteChange;   // the song was changed by a peer (wholeSong: it was replaced when joining)
    std::function<void()> onBeforeJoinLoad;                // about to replace the local song with the host's (stop playback)
    std::function<void()> onBeforeCollect;                 // about to read the song for a sync (copy the live plug-in states into it)
    std::function<bool (const std::vector<int>&)> onTrackOp;   // (0.3.266) a peer moved, added or took out tracks (see TrackEdit.h): do the same before the song data of the patch is taken over
    void trackOp (const std::vector<int>& from) { if (role != Role::None) pendingTrackOps.push_back (from); }   // the same was done here
    std::function<void()> onStatus;                        // role, peers or the status text changed
    std::function<void (const juce::String&)> onHostLeft;  // the host went away (or refused); the local copy stays
    std::function<Cursor()> getCursor;                     // where the local user is working

    explicit CoopSession (Song& s) : song (s) {}
    ~CoopSession() override { alive.reset(); stop(); }

    Role getRole() const { return role; }
    bool isActive() const { return role != Role::None; }
    bool isJoined() const { return role == Role::Host || (role == Role::Guest && joined); }
    juce::String getStatus() const { return status; }
    juce::String getName() const { return myName; }
    juce::String getPassword() const { return password; }
    bool isReadOnly() const { return readOnly; }
    // developer self-test hooks (FeatureTest.h): build / apply a sync patch without any connection
    void testSetName (const juce::String& n) { myName = n; }
    void testKnown() { snapshotKnown(); }
    void testTrackOp (const std::vector<int>& from) { pendingTrackOps.push_back (from); }
    juce::var testPatch() { return buildPatch (false, true, "patch"); }
    void testApply (const juce::var& m) { applyPatch (m, false); }
    juce::var testBuildPatch() { return buildPatch (true, false, "welcome"); }
    void testApplyPatch (const juce::var& m) { applyPatch (m, true); }
    int numLinks() const { int n = 0; for (auto& l : links) if (l->ready) ++n; return n; }

    std::vector<PeerInfo> getPeers() const
    {
        std::vector<PeerInfo> v;
        if (role == Role::None) return v;
        v.push_back ({ myId, myName, lastCursor, true });
        for (auto& kv : roster) v.push_back (kv.second);
        return v;
    }

    static juce::String generatePassword()
    {
        static const char* alphabet = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
        const auto r = crypto::randomBytes (12);
        juce::String p;
        for (int i = 0; i < 12; ++i) { if (i > 0 && i % 4 == 0) p << "-"; p << juce::String::charToString ((juce::juce_wchar) alphabet[r[(size_t) i] & 31]); }
        return p;
    }

    //==============================================================================
    // pw empty: a random password is generated (read it back with getPassword()).
    bool host (int port, const juce::String& name, const juce::String& pw, juce::String& err)
    {
        stop();
        myName = name.isEmpty() ? "Host" : name;
        password = pw.isEmpty() ? generatePassword() : pw;
        sessionSalt = crypto::randomBytes (16);
        sessionKey = crypto::pbkdf2 (password, sessionSalt, kIterations);
        myId = 0; nextId = 1; fails.clear();
        stampAllInstruments();     // what the host already has is the host's
        listener = std::make_unique<Listener> (*this);
        if (! listener->begin (port))
        {
            listener.reset();
            err = "Could not listen on port " + juce::String (port) + " (already in use?)";
            return false;
        }
        role = Role::Host;
        snapshotKnown();
        startTimer (250);
        setStatus ("Hosting on port " + juce::String (port) + ". Waiting for guests...");
        return true;
    }

    bool join (const juce::String& address, int port, const juce::String& name, const juce::String& pw, juce::String& err)
    {
        stop();
        if (pw.isEmpty()) { err = "Enter the session password."; return false; }
        myName = name.isEmpty() ? "Guest" : name; password = pw;
        auto sock = std::make_shared<juce::StreamingSocket>();
        if (! sock->connect (address, port, 4000))
        {
            err = "Could not connect to " + address + ":" + juce::String (port);
            return false;
        }
        auto link = std::make_shared<Link> (this, std::weak_ptr<bool> (alive), std::make_shared<TcpStream> (sock));
        link->ip = address;
        links.push_back (link);
        link->start();
        role = Role::Guest;
        joined = false; readOnly = false;
        startTimer (250);
        setStatus ("Connected to " + address + ":" + juce::String (port) + ". Logging in...");
        return true;
    }

    // Online over Steam (no port forwarding): the session code is the host's Steam ID.
    bool hostSteam (const juce::String& name, const juce::String& pw, juce::String& err)
    {
        stop();
        if (! SteamNet::get().init (err)) return false;
        myName = name.isEmpty() ? "Host" : name;
        (void) pw;                                         // no password over Steam: only Steam friends can connect
        password = "steam-friends:" + juce::String ((juce::int64) SteamNet::get().myId());
        sessionSalt = crypto::randomBytes (16);
        sessionKey = crypto::pbkdf2 (password, sessionSalt, kIterations);
        myId = 0; nextId = 1; fails.clear();
        stampAllInstruments();     // what the host already has is the host's
        auto tok = std::weak_ptr<bool> (alive);
        if (! SteamNet::get().listen ([this, tok] (std::shared_ptr<CoopStream> s) { if (tok.lock() != nullptr) accepted (s); }))
        { err = "Steam could not start listening for guests."; return false; }
        usingSteam = true;
        role = Role::Host;
        snapshotKnown();
        startTimer (250);
        setStatus ("Hosting via Steam. Session code: " + getSessionCode() + ". Waiting for guests...");
        return true;
    }

    bool joinSteam (const juce::String& code, const juce::String& name, const juce::String& pw, juce::String& err)
    {
        stop();
        (void) pw;
        const auto hostId = (juce::uint64) code.trim().getLargeIntValue();
        if (hostId == 0) { err = "That is not a valid Steam session code (the host's Steam ID)."; return false; }
        if (! SteamNet::get().init (err)) return false;
        myName = name.isEmpty() ? "Guest" : name; password = "steam-friends:" + juce::String ((juce::int64) hostId);
        role = Role::Guest; joined = false; readOnly = false; usingSteam = true;
        const int ticket = ++joinTicket;
        auto tok = std::weak_ptr<bool> (alive);
        const bool started = SteamNet::get().connect (hostId, [this, tok, ticket] (std::shared_ptr<CoopStream> s, const juce::String& why)
        {
            if (tok.lock() == nullptr) return;
            if (ticket != joinTicket || role != Role::Guest) { if (s) s->close(); return; }
            if (s == nullptr)
            {
                role = Role::None; stopTimer(); usingSteam = false;
                const auto msg = "Could not connect through Steam: " + why;
                setStatus ("Not in a session. " + msg);
                if (onHostLeft) onHostLeft (msg);
                return;
            }
            auto link = std::make_shared<Link> (this, tok, s);
            link->ip = s->peerName();
            links.push_back (link);
            link->start();
            setStatus ("Connected through Steam. Logging in...");
        });
        if (! started) { role = Role::None; usingSteam = false; err = "Steam could not start the connection."; return false; }
        startTimer (250);
        setStatus ("Connecting through Steam...");
        return true;
    }

    juce::String getSessionCode() const { return usingSteam ? juce::String ((juce::int64) SteamNet::get().myId()) : juce::String(); }
    bool isSteam() const { return usingSteam; }
    juce::String getMyName() const { return myName; }

    // Personal mix: every player keeps their own track mute / solo. They are left out of what is sent and kept when a patch arrives.
    void setPersonalMix (bool on) { personalMix = on; }
    bool isPersonalMix() const { return personalMix; }

    // Host: guests can watch and listen but not change the song (their local edits are reverted).
    void setReadOnly (bool ro)
    {
        if (readOnly == ro) return;
        readOnly = ro;
        if (role == Role::Host)
        {
            auto* o = new juce::DynamicObject(); o->setProperty ("t", "mode"); o->setProperty ("ro", readOnly);
            broadcast (encodePlain (juce::var (o)));
        }
        if (onStatus) onStatus();
    }

    // Leaves the session (a host tells its guests first). The local song is untouched.
    void stop()
    {
        stopTimer();
        ++joinTicket;
        if (usingSteam) { SteamNet::get().cancelPending(); SteamNet::get().stopListen(); usingSteam = false; }
        if (role == Role::Host)
        {
            auto* bye = new juce::DynamicObject(); bye->setProperty ("t", "bye");
            broadcast (encodePlain (juce::var (bye)));
            for (auto& l : links) l->flush (400);
        }
        if (listener != nullptr) { listener->stopListening(); listener.reset(); }
        auto old = std::move (links);
        links.clear();
        for (auto& l : old) l->shutdown();
        roster.clear();
        const bool was = role != Role::None;
        role = Role::None;
        joined = false;
        if (was) setStatus ("Not in a session.");
    }

    // Test helpers
    juce::String componentHashes()
    {
        juce::String s;
        for (auto& c : collect (false, false)) s << c.key << "=" << juce::String::toHexString ((juce::int64) c.hash).substring (0, 8) << " ";
        return s;
    }
    juce::uint64 songFingerprint()
    {
        juce::uint64 h = 1469598103934665603ull;
        for (auto& c : collect (false, false)) h = (h ^ c.hash) * 1099511628211ull;
        return h;
    }

private:
    static constexpr int kIterations = 30000;
    static constexpr juce::uint32 kMaxPreAuth = 16 * 1024, kMaxPostAuth = 256u * 1024u * 1024u;
    static constexpr size_t kMaxPreJson = 64 * 1024, kMaxPostJson = 512u * 1024u * 1024u;
    static constexpr int kMaxGuests = 3, kMaxFails = 5, kMaxUnauth = 6;
    static constexpr juce::int64 kLockoutMs = 5 * 60 * 1000;

    //==============================================================================
    // One connection: own framing (4-byte length + payload) with a length cap that depends on the login state, a reader thread and a
    // writer thread (so a slow peer never blocks the UI).
    struct Link : std::enable_shared_from_this<Link>
    {
        Link (CoopSession* o, std::weak_ptr<bool> a, std::shared_ptr<CoopStream> s)
            : owner (o), aliveToken (std::move (a)), socket (std::move (s)), rd (*this), wr (*this) { created = juce::Time::getMillisecondCounter(); }
        ~Link() { shutdown(); }

        void start() { rd.startThread(); wr.startThread(); }

        void enqueue (const juce::MemoryBlock& frame)
        {
            { const juce::ScopedLock sl (qLock); queue.push_back (frame); }
            wr.notify();
        }
        void flush (int ms)
        {
            const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
            while (juce::Time::getMillisecondCounter() < end)
            {
                { const juce::ScopedLock sl (qLock); if (queue.empty() && ! sending) return; }
                juce::Thread::sleep (5);
            }
        }
        void shutdown()
        {
            dead = true;
            socket->close();
            rd.stopThread (2000);
            wr.stopThread (2000);
        }

        bool readExact (void* dst, juce::uint32 n)
        {
            auto* p = static_cast<juce::uint8*> (dst);
            juce::uint32 got = 0;
            while (got < n)
            {
                if (rd.threadShouldExit() || dead) return false;
                if (socket->waitReady (200) != 1) { if (! socket->connected()) return false; continue; }
                const int k = socket->read (p + got, (int) juce::jmin<juce::uint32> (n - got, 1u << 20));
                if (k <= 0) return false;
                got += (juce::uint32) k;
            }
            return true;
        }
        bool writeAll (const void* src, int n)
        {
            auto* p = static_cast<const juce::uint8*> (src);
            while (n > 0)
            {
                if (wr.threadShouldExit() || dead) return false;
                const int k = socket->write (p, juce::jmin (n, 1 << 16));
                if (k <= 0) return false;
                p += k; n -= k;
            }
            return true;
        }

        void readLoop()
        {
            while (! rd.threadShouldExit() && ! dead)
            {
                juce::uint8 hdr[4];
                if (! readExact (hdr, 4)) break;
                const juce::uint32 len = (juce::uint32) hdr[0] | ((juce::uint32) hdr[1] << 8) | ((juce::uint32) hdr[2] << 16) | ((juce::uint32) hdr[3] << 24);
                if (len == 0 || len > (secure.load() ? kMaxPostAuth : kMaxPreAuth)) break;        // nothing is allocated for an oversized claim
                juce::MemoryBlock block;
                block.setSize (len);
                if (! readExact (block.getData(), len)) break;
                auto self = shared_from_this();
                auto tok = aliveToken;
                juce::MessageManager::callAsync ([self, tok, block] { if (tok.lock() != nullptr && ! self->dead) self->owner->linkMessage (self, block); });
            }
            if (! dead)
            {
                auto self = shared_from_this();
                auto tok = aliveToken;
                juce::MessageManager::callAsync ([self, tok] { if (tok.lock() != nullptr && ! self->dead) self->owner->linkLost (self); });
            }
        }

        void writeLoop()
        {
            while (! wr.threadShouldExit() && ! dead)
            {
                juce::MemoryBlock m;
                bool have = false;
                {
                    const juce::ScopedLock sl (qLock);
                    if (! queue.empty()) { m = std::move (queue.front()); queue.pop_front(); have = true; sending = true; }
                }
                if (have)
                {
                    const auto n = (juce::uint32) m.getSize();
                    const juce::uint8 hdr[4] = { (juce::uint8) n, (juce::uint8) (n >> 8), (juce::uint8) (n >> 16), (juce::uint8) (n >> 24) };
                    const bool ok = writeAll (hdr, 4) && writeAll (m.getData(), (int) n);
                    { const juce::ScopedLock sl (qLock); sending = false; }
                    if (! ok) break;
                }
                else wr.wait (200);
            }
        }

        struct Rd : juce::Thread { Link& l; explicit Rd (Link& x) : juce::Thread ("coop read"), l (x) {} void run() override { l.readLoop(); } };
        struct Wr : juce::Thread { Link& l; explicit Wr (Link& x) : juce::Thread ("coop write"), l (x) {} void run() override { l.writeLoop(); } };

        CoopSession* owner;
        std::weak_ptr<bool> aliveToken;
        std::shared_ptr<CoopStream> socket;
        Rd rd; Wr wr;
        juce::CriticalSection qLock;
        std::deque<juce::MemoryBlock> queue;
        bool sending = false;
        std::atomic<bool> secure { false };
        std::atomic<bool> dead { false };
        // session state (message thread only)
        int id = -1;
        juce::String name, ip;
        bool authed = false, ready = false, challenged = false;
        crypto::Bytes nh, ng, key;
        crypto::Channel tx, rx;
        juce::uint32 created = 0;
        juce::uint32 lastResync = 0;
    };

    struct Listener : juce::Thread
    {
        explicit Listener (CoopSession& o) : juce::Thread ("coop listen"), owner (o) {}
        ~Listener() override { stopListening(); }
        bool begin (int port) { if (! sock.createListener (port)) return false; startThread(); return true; }
        void stopListening() { sock.close(); stopThread (2000); }
        void run() override
        {
            while (! threadShouldExit())
            {
                std::unique_ptr<juce::StreamingSocket> c (sock.waitForNextConnection());
                if (c == nullptr) { if (threadShouldExit()) break; wait (50); continue; }
                std::shared_ptr<CoopStream> sp = std::make_shared<TcpStream> (std::shared_ptr<juce::StreamingSocket> (c.release()));
                auto tok = std::weak_ptr<bool> (owner.alive);
                auto* o = &owner;
                juce::MessageManager::callAsync ([tok, o, sp] { if (tok.lock() != nullptr) o->accepted (sp); });
            }
        }
        CoopSession& owner;
        juce::StreamingSocket sock;
    };

    //==============================================================================
    static juce::uint64 hashVar (const juce::var& v)
    {
        return (juce::uint64) juce::JSON::toString (v, true).hashCode64() * 0x9E3779B97F4A7C15ull + 0x1234567ull;
    }

    static juce::uint64 sampleFingerprint (const Instrument& in)
    {
        juce::uint64 h = 1469598103934665603ull;
        auto mix = [&] (juce::uint64 v) { h = (h ^ v) * 1099511628211ull; h ^= h >> 29; };
        const int n = in.sample.getNumSamples(), nc = in.sample.getNumChannels();
        mix ((juce::uint64) n); mix ((juce::uint64) nc); mix ((juce::uint64) in.sampleRate);
        if (n > 0 && nc > 0)
            for (int k = 0; k < 2048; ++k) mix ((juce::uint64) juce::roundToInt (in.sample.getSample (k % nc, (int) ((juce::int64) (n - 1) * k / 2047)) * 32767.0f) + 40000u);
        if (in.zones != nullptr && ! in.zones->empty()) mix ((juce::uint64) Song::zonesId (*in.zones));   // (also a multisample from a file: it is sent as audio)
        return h;
    }

    static juce::MemoryBlock encodePlain (const juce::var& v)
    {
        const auto json = juce::JSON::toString (v, true);
        juce::MemoryBlock raw (json.toRawUTF8(), json.getNumBytesAsUTF8());
        juce::MemoryBlock out;
        if (raw.getSize() > 400)
        {
            juce::MemoryOutputStream mos;
            {
                juce::GZIPCompressorOutputStream gz (mos, 6);
                gz.write (raw.getData(), raw.getSize());
                gz.flush();
            }
            const char flag = 1;
            out.append (&flag, 1);
            out.append (mos.getData(), mos.getDataSize());
        }
        else
        {
            const char flag = 0;
            out.append (&flag, 1);
            out.append (raw.getData(), raw.getSize());
        }
        return out;
    }

    static juce::var decodePlain (const juce::MemoryBlock& m, size_t maxJson)
    {
        if (m.getSize() < 2) return {};
        const char flag = static_cast<const char*> (m.getData())[0];
        juce::String json;
        if (flag == 1)
        {
            juce::MemoryInputStream mis (static_cast<const char*> (m.getData()) + 1, m.getSize() - 1, false);
            juce::GZIPDecompressorInputStream gz (mis);
            juce::MemoryBlock out;
            gz.readIntoMemoryBlock (out, (std::ptrdiff_t) maxJson + 1);
            if (out.getSize() > maxJson) return {};                                 // decompression bomb
            json = juce::String::fromUTF8 (static_cast<const char*> (out.getData()), (int) out.getSize());
        }
        else
        {
            if (m.getSize() - 1 > maxJson) return {};
            json = juce::String::fromUTF8 (static_cast<const char*> (m.getData()) + 1, (int) m.getSize() - 1);
        }
        return juce::JSON::parse (json);
    }

    void setStatus (const juce::String& s) { status = s; if (onStatus) onStatus(); }

    // Sends a message: sealed (encrypted + authenticated) once the link has logged in, plain during the login handshake.
    void sendPayload (Link* l, const juce::MemoryBlock& payload)
    {
        if (l->secure.load()) l->enqueue (l->tx.seal (payload));
        else l->enqueue (payload);
    }
    void sendVar (Link* l, const juce::var& v) { sendPayload (l, encodePlain (v)); }
    void broadcast (const juce::MemoryBlock& payload, Link* except = nullptr)
    {
        for (auto& l : links) if (l.get() != except && l->ready) sendPayload (l.get(), payload);
    }

    //==============================================================================
    // Local component hashes (read under short per-component locks so the audio thread is never blocked for long)
    struct Comp { juce::String key; juce::var v; juce::uint64 hash = 0; juce::uint64 sampleFp = 0; };
    struct PatCache { juce::uint64 raw = 0, hash = 0; juce::var v; bool valid = false; };
    std::vector<PatCache> patCache;
    std::vector<std::vector<int>> pendingTrackOps;   // done here since the last patch

    // Binary hash of everything Song::patternToVar writes (rows, name, cells, automation lanes, chord marks)
    static juce::uint64 rawPatternHash (const Pattern& p)
    {
        juce::uint64 h = 0x9E3779B97F4A7C15ull;
        auto mix = [&h] (juce::uint64 v) { h ^= v + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2); h *= 0xff51afd7ed558ccdull; h ^= h >> 33; };
        auto bits = [] (float f) { juce::uint32 u; std::memcpy (&u, &f, 4); return (juce::uint64) u; };
        mix ((juce::uint64) p.numRows); mix ((juce::uint64) p.name.hashCode64());
        const size_t total = juce::jmin (p.cells.size(), (size_t) p.numRows * (size_t) kMaxTracks);
        for (size_t k = 0; k < total; ++k)
        {
            const auto& c = p.cells[k];
            if (c.isEmpty()) continue;
            mix ((juce::uint64) k);
            mix ((juce::uint64) (juce::uint32) c.note | ((juce::uint64) (juce::uint32) c.inst << 32));
            mix ((juce::uint64) (juce::uint32) c.vol | ((juce::uint64) (juce::uint32) c.fxVal << 32));
            mix ((juce::uint64) (juce::uint8) c.fx | ((juce::uint64) (juce::uint32) c.prob << 8) | ((juce::uint64) (juce::uint32) c.cond << 40));
        }
        mix (0xA1ull + p.lanes.size());
        for (auto& l : p.lanes)
        {
            mix ((juce::uint64) (juce::uint32) l.track | ((juce::uint64) (juce::uint32) l.param << 32)); mix ((juce::uint64) l.points.size());
            for (auto& pt : l.points) { mix (bits (pt.row) | (bits (pt.value) << 32)); mix (bits (pt.curve)); }
        }
        mix (0xE5ull + p.clips.size());
        for (auto& k : p.clips) mix (clipHash (k));
        mix (0xC3ull + p.chords.size());
        for (auto& m : p.chords) { mix ((juce::uint64) (juce::uint32) m.row | ((juce::uint64) (juce::uint32) m.root << 32)); mix ((juce::uint64) (juce::uint32) m.type | ((juce::uint64) (juce::uint32) m.bass << 32)); }
        return h;
    }

    Comp makeComp (const juce::String& key, bool withPcm, bool changedOnly, bool& exists)
    {
        Comp c; c.key = key; exists = true;
        if (key == "meta")
        {
            const juce::ScopedLock sl (song.lock); c.v = song.metaToVar();
            auto tracksVar = c.v["tracks"];                  // (a var array is copied by value; the track objects inside are shared with c.v)
            if (personalMix)
                if (auto* arr = tracksVar.getArray())
                    for (auto& t : *arr)
                        if (auto* o = t.getDynamicObject()) { o->removeProperty ("mute"); o->removeProperty ("solo"); }
            stripImpulses (c.v);   // (their sound goes once, as "r<number>")
        }
        else if (key.startsWithChar ('a') || key.startsWithChar ('r'))   // (0.3.264) the sound of an audio clip / an impulse response: it never changes, so its number is its hash
        {
            const auto id = key.substring (1).getLargeIntValue();
            c.hash = (juce::uint64) id;
            if (! withPcm && (! changedOnly || known.count (key) > 0)) return c;
            std::shared_ptr<const ClipAudio> clip; ImpulseRef imp;
            {
                const juce::ScopedLock sl (song.lock);
                if (key.startsWithChar ('a')) { for (auto& p : song.patterns) for (auto& k : p.clips) k.eachSound ([&] (const std::shared_ptr<const ClipAudio>& s) { if (s->id == id) clip = s; }); }
                else song.eachSlot ([&] (EffectSlot& s) { if (s.impulse != nullptr && s.impulse->id == id) imp = s.impulse; });
            }
            if (clip != nullptr) c.v = Song::clipSoundToVar (*clip); else if (imp != nullptr) c.v = imp->toVar(); else exists = false;
            return c;
        }
        else if (key.startsWithChar ('p'))
        {
            const int i = key.substring (1).getIntValue();
            const juce::ScopedLock sl (song.lock);
            if (i >= (int) song.patterns.size()) { exists = false; return c; }
            // Building the JSON form of a pattern is the expensive part of a poll: a pattern that did not change since it was last
            // looked at (same binary hash of everything that gets sent) reuses the form and hash made then.
            const auto raw = rawPatternHash (song.patterns[(size_t) i]);
            if ((size_t) i >= patCache.size()) patCache.resize ((size_t) i + 1);
            auto& pc = patCache[(size_t) i];
            if (! pc.valid || pc.raw != raw)
            {
                pc.v = Song::patternToVar (song.patterns[(size_t) i]);
                pc.hash = hashVar (pc.v); pc.raw = raw; pc.valid = true;
            }
            c.v = pc.v; c.hash = pc.hash;
            return c;
        }
        else
        {
            const int i = key.substring (1).getIntValue();
            const juce::ScopedLock sl (song.lock);
            if (i >= (int) song.instruments.size()) { exists = false; return c; }
            const auto& in = song.instruments[(size_t) i];
            c.sampleFp = sampleFingerprint (in);
            c.v = Song::instrumentToVar (in, false);
            sanitisePluginVar (c.v, in);
            zonesAsAudio (c.v, in, false);
            c.hash = hashVar (c.v) ^ (c.sampleFp * 31u);
            const bool sampleChanged = i >= (int) knownSampleFp.size() || knownSampleFp[(size_t) i] != c.sampleFp;
            if (withPcm || (changedOnly && sampleChanged)) { c.v = Song::instrumentToVar (in, true, true); sanitisePluginVar (c.v, in); zonesAsAudio (c.v, in, true); }
            return c;
        }
        c.hash = hashVar (c.v);
        return c;
    }

    static void stripImpulses (juce::var& meta)
    {
        auto strip = [] (const juce::var& chain)
        {
            if (auto* a = chain.getArray())
                for (auto& s : *a) if (auto* o = s.getDynamicObject(); o != nullptr && o->hasProperty ("ir"))
                {
                    auto* n = new juce::DynamicObject(); n->setProperty ("id", o->getProperty ("ir")["id"]);
                    o->setProperty ("ir", juce::var (n));
                }
        };
        strip (meta["masterFx"]);
        for (const char* k : { "tracks", "racks" }) if (auto* a = meta[k].getArray()) for (auto& t : *a) strip (t["fx"]);
    }

    // A multisample loaded from a file of this machine (.sf2 / .sfz) goes out as its audio, like an embedded one, never as the file's path:
    // peers do not open paths another player names (0.3.262; before, the path was sent and the peer loaded whatever file it named).
    static void zonesAsAudio (juce::var& v, const Instrument& in, bool withPcm)
    {
        auto* o = v.getDynamicObject();
        if (o == nullptr || ! o->hasProperty ("zsrc") || in.zones == nullptr || in.zones->empty()) return;
        o->removeProperty ("zsrc"); o->removeProperty ("zpre");
        o->setProperty ("zid", juce::String (Song::zonesId (*in.zones)));
        if (withPcm) Song::addZones (*o, in);
    }

    // A hosted plug-in instrument is sent as its identity only (format, id, name, maker, version): never a file path of this machine.
    // The saved plug-in state goes out only from the player who owns the instrument, so a player without the plug-in (or with another
    // copy of it) cannot overwrite the sound of the one who does.
    void sanitisePluginVar (juce::var& v, const Instrument& in) const
    {
        if (in.type != Instrument::Plugin || ! in.plugin.isSet()) return;
        auto* o = v.getDynamicObject();
        if (o == nullptr) return;
        auto* p = new juce::DynamicObject();
        p->setProperty ("desc", pluginSyncDesc (in.plugin));
        p->setProperty ("name", in.plugin.name);
        if (in.owner.isEmpty() || in.owner == myName) p->setProperty ("state", in.plugin.state.toBase64Encoding());
        o->setProperty ("plugin", juce::var (p));
    }

    std::vector<Comp> collect (bool withPcm, bool changedOnly)
    {
        if (onBeforeCollect) onBeforeCollect();
        std::vector<Comp> out;
        int np = 0, ni = 0;
        { const juce::ScopedLock sl (song.lock); np = (int) song.patterns.size(); ni = (int) song.instruments.size(); }
        bool ex = true;
        std::set<juce::int64> clipIds, impulseIds;   // (0.3.264)
        {
            const juce::ScopedLock sl (song.lock);
            for (auto& p : song.patterns) for (auto& k : p.clips) k.eachSound ([&] (const std::shared_ptr<const ClipAudio>& s) { clipIds.insert (s->id); });
            song.eachSlot ([&] (EffectSlot& s) { if (s.type == 13 && s.impulse != nullptr) impulseIds.insert (s.impulse->id); });
        }
        for (auto id : clipIds) { auto c = makeComp ("a" + juce::String (id), withPcm, changedOnly, ex); if (ex) out.push_back (std::move (c)); ex = true; }
        for (auto id : impulseIds) { auto c = makeComp ("r" + juce::String (id), withPcm, changedOnly, ex); if (ex) out.push_back (std::move (c)); ex = true; }
        out.push_back (makeComp ("meta", withPcm, changedOnly, ex));
        for (int i = 0; i < np; ++i) { auto c = makeComp ("p" + juce::String (i), withPcm, changedOnly, ex); if (! ex) break; out.push_back (std::move (c)); }
        for (int i = 0; i < ni; ++i) { auto c = makeComp ("i" + juce::String (i), withPcm, changedOnly, ex); if (! ex) break; out.push_back (std::move (c)); }
        return out;
    }

    void markKnown (const std::vector<juce::String>& keys, int np, int ni)
    {
        for (auto& k : keys)
        {
            bool ex = true;
            auto c = makeComp (k, false, false, ex);
            if (! ex) continue;
            known[k] = c.hash;
            if (k.startsWithChar ('i'))
            {
                const size_t i = (size_t) k.substring (1).getIntValue();
                if (knownSampleFp.size() <= i) knownSampleFp.resize (i + 1, 0);
                knownSampleFp[i] = c.sampleFp;
            }
        }
        knownNp = np; knownNi = ni;
        knownSampleFp.resize ((size_t) ni, 0);
    }

    void snapshotKnown()
    {
        known.clear();
        auto comps = collect (false, false);
        knownSampleFp.clear();
        for (auto& c : comps)
        {
            known[c.key] = c.hash;
            if (c.key.startsWithChar ('i')) knownSampleFp.push_back (c.sampleFp);
        }
        { const juce::ScopedLock sl (song.lock); knownNp = (int) song.patterns.size(); knownNi = (int) song.instruments.size(); }
    }

    // Instruments added here since the last sync belong to this player (shown in the instrument list; kept in the song).
    void stampNewInstruments()
    {
        if (role == Role::None) return;
        const juce::ScopedLock sl (song.lock);
        for (int i = knownNi; i < (int) song.instruments.size(); ++i)
            if (song.instruments[(size_t) i].owner.isEmpty()) song.instruments[(size_t) i].owner = myName;
    }
    void stampAllInstruments()
    {
        const juce::ScopedLock sl (song.lock);
        for (auto& in : song.instruments) if (in.owner.isEmpty()) in.owner = myName;
    }

    // A patch of everything that changed since the last sync (or of everything when full). Invalid var when nothing changed.
    // updateKnown false: used for a patch sent to ONE peer (welcome / resync); the other peers still get the changes in the next poll.
    juce::var buildPatch (bool full, bool updateKnown, const char* type)
    {
        stampNewInstruments();
        auto comps = collect (full, true);
        auto* co = new juce::DynamicObject();
        bool any = false;
        std::map<juce::String, juce::uint64> nowHashes;
        std::vector<juce::uint64> nowFp;
        for (auto& c : comps)
        {
            nowHashes[c.key] = c.hash;
            if (c.key.startsWithChar ('i')) nowFp.push_back (c.sampleFp);
            auto it = known.find (c.key);
            if (full || it == known.end() || it->second != c.hash) { co->setProperty (c.key, c.v); any = true; }
        }
        int np = 0, ni = 0;
        { const juce::ScopedLock sl (song.lock); np = (int) song.patterns.size(); ni = (int) song.instruments.size(); }
        const bool structure = np != knownNp || ni != knownNi;
        if (updateKnown) { known = nowHashes; knownSampleFp = nowFp; knownNp = np; knownNi = ni; }
        if (! any && ! structure && ! full) { delete co; return {}; }
        auto* o = new juce::DynamicObject();
        o->setProperty ("t", type);
        o->setProperty ("comps", juce::var (co));
        o->setProperty ("np", np); o->setProperty ("ni", ni);
        o->setProperty ("from", myId);
        if (updateKnown)
        {
            if (! full && ! pendingTrackOps.empty())
            {
                juce::Array<juce::var> ops; for (auto& op : pendingTrackOps) { juce::Array<juce::var> a; for (int x : op) a.add (x); ops.add (a); }
                o->setProperty ("tops", ops);
            }
            pendingTrackOps.clear();
        }
        return juce::var (o);
    }

    static void keepLocalPluginSlots (Song& s, std::vector<std::pair<EffectSlot*, EffectSlot>>& keep)
    {
        auto grab = [&] (EffectSlot* arr) { for (int k = 0; k < kNumFxSlots; ++k) if (arr[k].type == kPluginFx) keep.push_back ({ &arr[k], arr[k] }); };
        for (int t = 0; t < kMaxTracks; ++t) grab (s.tracks[t].fx);
        grab (s.masterFx);
        for (int r = 0; r < kMaxRacks; ++r) grab (s.racks[r].fx);
    }
    static void dropForeignPluginSlots (Song& s, const std::vector<std::pair<EffectSlot*, EffectSlot>>& keep)
    {
        auto fix = [&] (EffectSlot* arr)
        {
            for (int k = 0; k < kNumFxSlots; ++k)
                if (arr[k].type == kPluginFx)
                {
                    bool mine = false;
                    for (auto& kk : keep) if (kk.first == &arr[k]) mine = true;
                    if (! mine) resetSlot (arr[k], 0);
                }
        };
        for (int t = 0; t < kMaxTracks; ++t) fix (s.tracks[t].fx);
        fix (s.masterFx);
        for (int r = 0; r < kMaxRacks; ++r) fix (s.racks[r].fx);
    }

    // Applies a patch / welcome from a peer. Parsing happens outside the song lock; only the swap is locked.
    // Who sent a patch (by its sender id), for instruments that arrive without an owner.
    juce::String senderName (const juce::var& m) const
    {
        const int id = (int) m["from"];
        if (id == myId) return myName;
        auto it = roster.find (id);
        if (it != roster.end()) return it->second.name;
        return juce::String();
    }

    void applyPatch (const juce::var& m, bool whole)
    {
        stampNewInstruments();      // instruments I added a moment ago are mine, even when this patch arrives before the next poll
        const auto sender = senderName (m);
        const auto comps = m["comps"];
        auto* obj = comps.getDynamicObject();
        if (obj == nullptr) return;
        if (! whole && onTrackOp)
            if (auto* ops = m["tops"].getArray())
                for (int i = 0; i < juce::jmin (64, ops->size()); ++i)
                    if (auto* a = (*ops)[i].getArray(); a != nullptr && a->size() >= 1 && a->size() <= kMaxTracks)
                    { std::vector<int> from; for (auto& x : *a) from.push_back ((int) x); onTrackOp (from); }
        const int np = juce::jlimit (1, 4096, (int) m["np"]), ni = juce::jlimit (1, 1024, (int) m["ni"]);
        std::map<int, Pattern> pats;
        std::map<int, Instrument> insts;
        std::map<int, bool> instHasPcm;
        std::map<int, bool> instKeepsZones;   // zones without their audio: ours are the ones meant
        juce::var meta;
        // the sounds first: the patterns and the effects only name them
        std::vector<std::shared_ptr<const ClipAudio>> sounds; std::vector<ImpulseRef> impulses;
        for (auto& nv : obj->getProperties())
        {
            const auto key = nv.name.toString();
            if (key.startsWithChar ('a')) for (auto& s : Song::clipAudioFromVar (juce::Array<juce::var> { nv.value }, 1800.0)) sounds.push_back (s);
            if (key.startsWithChar ('r')) if (auto i = ImpulseFile::fromVar (nv.value)) impulses.push_back (i);
        }
        for (auto& nv : obj->getProperties())
        {
            const auto key = nv.name.toString();
            if (key == "meta") meta = nv.value;
            else if (key.startsWithChar ('p')) pats.emplace (key.substring (1).getIntValue(), Song::patternFromVar (nv.value));
            else if (key.startsWithChar ('i'))
            {
                // never load files from a path named by a peer
                if (auto* io = nv.value.getDynamicObject())
                {
                    const auto src = io->getProperty ("source").toString();
                    if (src.isNotEmpty() && ! src.startsWith ("builtin:")) io->setProperty ("source", juce::String());
                    io->removeProperty ("zsrc"); io->removeProperty ("zpre");   // (0.3.262: nor a SoundFont / SFZ file)
                }
                const int idx = key.substring (1).getIntValue();
                instHasPcm[idx] = nv.value.hasProperty ("pcm") || nv.value.hasProperty ("pcmf");
                instKeepsZones[idx] = nv.value.hasProperty ("zid") && ! nv.value.hasProperty ("zones");
                insts.emplace (idx, Song::instrumentFromVar (nv.value));
            }
        }
        {
            const juce::ScopedLock sl (song.lock);
            while ((int) song.patterns.size() < np) song.patterns.emplace_back (64);
            while ((int) song.patterns.size() > np) song.patterns.pop_back();
            while ((int) song.instruments.size() < ni) song.instruments.push_back (Instrument {});
            while ((int) song.instruments.size() > ni) song.instruments.pop_back();
            for (auto& kv : pats) if (kv.first >= 0 && kv.first < np) song.patterns[(size_t) kv.first] = std::move (kv.second);
            for (auto& kv : insts)
            {
                if (kv.first < 0 || kv.first >= ni) continue;
                auto& dst = song.instruments[(size_t) kv.first];
                auto& in = kv.second;
                if (in.type == Instrument::Plugin)
                {
                    // A plug-in instrument of a peer: keep our own loaded copy when it is the same plug-in, otherwise a placeholder
                    // (identity + saved state, silent) that MainComponent matches against the installed plug-ins afterwards.
                    if (in.owner.isEmpty()) in.owner = sender;
                    in.plugin.desc = pluginSyncDesc (in.plugin);   // whatever the peer sent: identity only, never a path
                    const bool same = dst.type == Instrument::Plugin && pluginIdent (dst.plugin) == pluginIdent (in.plugin);
                    PluginRef mine = dst.plugin;
                    juce::MemoryBlock newState = in.plugin.state;
                    dst = std::move (in);
                    if (same)
                    {
                        dst.plugin = mine;
                        if (newState.getSize() > 0 && ! (newState == mine.state)) { dst.plugin.state = newState; dst.plugin.stateDirty = true; }
                    }
                    else dst.plugin.remote = true;
                    continue;
                }
                if (dst.type == Instrument::Plugin) continue;
                if (in.owner.isEmpty()) in.owner = sender;      // nobody was recorded as owner: the one who sent it added it
                if (! instHasPcm[kv.first] && in.source.isEmpty() && in.type == Instrument::Sampler && in.sample.getNumSamples() == 0 && dst.sample.getNumSamples() > 0)
                { in.sample = dst.sample; in.sampleRate = dst.sampleRate; }
                if (instKeepsZones[kv.first] && ! in.zones) { in.zones = dst.zones; in.zonesSource = dst.zonesSource; in.zonesPreset = dst.zonesPreset; }   // (ours, and still from our file)
                dst = std::move (in);
            }
            if (meta.isObject())
            {
                std::vector<std::pair<EffectSlot*, EffectSlot>> keep;
                keepLocalPluginSlots (song, keep);
                bool myMute[kMaxTracks], mySolo[kMaxTracks];
                for (int t = 0; t < kMaxTracks; ++t) { myMute[t] = song.tracks[t].mute; mySolo[t] = song.tracks[t].solo; }
                song.applyMeta (meta);
                if (personalMix) for (int t = 0; t < kMaxTracks; ++t) { song.tracks[t].mute = myMute[t]; song.tracks[t].solo = mySolo[t]; }
                for (auto& k : keep) *k.first = k.second;
                dropForeignPluginSlots (song, keep);
            }
            else for (auto* ord : { &song.order, &song.orderB }) for (auto& o : *ord) o = juce::jlimit (0, (int) song.patterns.size() - 1, o);
        }
        // what we now hold is what the network holds: do not echo it back (but keep local edits of other components pending)
        if (whole) snapshotKnown();
        else { std::vector<juce::String> keys; for (auto& nv : obj->getProperties()) keys.push_back (nv.name.toString()); markKnown (keys, np, ni); }
        if (onRemoteChange) onRemoteChange (whole);
    }

    //==============================================================================
    // Connection management
    struct Fail { int count = 0; juce::int64 until = 0; };

    bool isLockedOut (const juce::String& ip)
    {
        auto it = fails.find (ip);
        return it != fails.end() && it->second.until > juce::Time::currentTimeMillis();
    }
    void recordFailure (const juce::String& ip)
    {
        auto& f = fails[ip];
        if (++f.count >= kMaxFails)
        {
            f.count = 0; f.until = juce::Time::currentTimeMillis() + kLockoutMs;
            setStatus ("Blocked " + ip + " for 5 minutes after " + juce::String (kMaxFails) + " wrong passwords.");
        }
    }

    std::shared_ptr<Link> findLink (Link* l)
    {
        for (auto& p : links) if (p.get() == l) return p;
        return nullptr;
    }

    void accepted (std::shared_ptr<CoopStream> sock)
    {
        if (role != Role::Host) { sock->close(); return; }
        const auto ip = sock->peerName();
        int unauth = 0;
        for (auto& l : links) if (! l->authed) ++unauth;
        auto link = std::make_shared<Link> (this, std::weak_ptr<bool> (alive), sock);
        link->ip = ip;
        link->nh = crypto::randomBytes (16);
        links.push_back (link);
        link->start();
        if (isLockedOut (ip) || unauth >= kMaxUnauth)
        {
            auto* o = new juce::DynamicObject(); o->setProperty ("t", "deny");
            o->setProperty ("why", isLockedOut (ip) ? "Too many wrong passwords. Try again in a few minutes." : "The host is busy. Try again in a moment.");
            sendVar (link.get(), juce::var (o));
            closeLater (link);
            return;
        }
        auto* o = new juce::DynamicObject();
        o->setProperty ("t", "challenge"); o->setProperty ("v", 2);
        o->setProperty ("nh", crypto::toHex (link->nh)); o->setProperty ("salt", crypto::toHex (sessionSalt));
        sendVar (link.get(), juce::var (o));
    }

    void closeLater (std::shared_ptr<Link> l)
    {
        auto tok = std::weak_ptr<bool> (alive);
        auto* me = this;
        juce::Timer::callAfterDelay (400, [tok, me, l] { if (tok.lock() != nullptr) me->removeLink (l.get()); });
    }

    // Removes a link; its threads are stopped later (we may be inside one of its own callbacks)
    void removeLink (Link* l)
    {
        auto keep = findLink (l);
        if (keep == nullptr) return;
        for (auto it = links.begin(); it != links.end(); ++it) if (it->get() == l) { links.erase (it); break; }
        const bool wasReady = keep->ready;
        const int id = keep->id;
        const auto nm = keep->name;
        juce::MessageManager::callAsync ([keep] () mutable { keep->shutdown(); keep.reset(); });
        if (role == Role::Host)
        {
            roster.erase (id);
            if (wasReady) { broadcastRoster(); setStatus (nm + " left. " + juce::String (numLinks()) + (numLinks() == 1 ? " guest" : " guests") + " connected."); }
        }
        else if (role == Role::Guest)
        {
            role = Role::None; stopTimer(); roster.clear();
            const auto msg = joined ? juce::String ("The host closed the session. You can keep working on your copy of the song, save it, or host it yourself.")
                                    : juce::String ("The connection to the host was lost before the song arrived.");
            joined = false;
            setStatus ("Not in a session. " + msg);
            if (onHostLeft) onHostLeft (msg);
        }
    }

    void linkLost (std::shared_ptr<Link> l) { removeLink (l.get()); }

    void broadcastRoster()
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("t", "peers");
        juce::Array<juce::var> a;
        { auto* h = new juce::DynamicObject(); h->setProperty ("id", 0); h->setProperty ("name", myName); a.add (juce::var (h)); }
        for (auto& kv : roster) { auto* h = new juce::DynamicObject(); h->setProperty ("id", kv.first); h->setProperty ("name", kv.second.name); a.add (juce::var (h)); }
        o->setProperty ("list", a);
        broadcast (encodePlain (juce::var (o)));
        if (onStatus) onStatus();
    }

    void sendDeny (Link* l, const juce::String& why)
    {
        auto* o = new juce::DynamicObject(); o->setProperty ("t", "deny"); o->setProperty ("why", why);
        sendVar (l, juce::var (o));
    }

    void startSecure (Link* l, bool asHost)
    {
        using namespace crypto;
        const auto c2sEnc = hmacSha256 (l->key, cat ({ bytesOf ("c2s-enc"), l->nh, l->ng }));
        const auto c2sMac = hmacSha256 (l->key, cat ({ bytesOf ("c2s-mac"), l->nh, l->ng }));
        const auto s2cEnc = hmacSha256 (l->key, cat ({ bytesOf ("s2c-enc"), l->nh, l->ng }));
        const auto s2cMac = hmacSha256 (l->key, cat ({ bytesOf ("s2c-mac"), l->nh, l->ng }));
        l->tx = Channel(); l->rx = Channel();
        if (asHost) { l->tx.encKey = s2cEnc; l->tx.macKey = s2cMac; l->rx.encKey = c2sEnc; l->rx.macKey = c2sMac; }
        else        { l->tx.encKey = c2sEnc; l->tx.macKey = c2sMac; l->rx.encKey = s2cEnc; l->rx.macKey = s2cMac; }
        l->secure = true;
    }

    // ---- login handshake (plain frames, 16 KB max)
    void handleHandshake (std::shared_ptr<Link> l, const juce::var& m)
    {
        using namespace crypto;
        const auto t = m["t"].toString();
        if (role == Role::Host && t == "auth")
        {
            if (l->authed || (int) m["v"] != 2) { removeLink (l.get()); return; }
            const auto ng = fromHex (m["ng"].toString()), proof = fromHex (m["proof"].toString());
            auto name = m["name"].toString().trim().substring (0, 32);
            if (ng.size() != 16 || isLockedOut (l->ip)) { removeLink (l.get()); return; }
            const auto expect = hmacSha256 (sessionKey, cat ({ bytesOf ("guest"), l->nh, ng, bytesOf (name) }));
            if (! constantTimeEqual (expect, proof))
            {
                recordFailure (l->ip);
                if (! isLockedOut (l->ip)) setStatus ("A guest at " + l->ip + " used a wrong password.");
                sendDeny (l.get(), "Wrong password.");
                closeLater (l);
                return;
            }
            if (numLinks() >= kMaxGuests) { sendDeny (l.get(), "The session is full."); closeLater (l); return; }
            fails.erase (l->ip);
            l->ng = ng; l->key = sessionKey; l->authed = true;
            l->id = nextId++; l->name = name.isEmpty() ? "Guest " + juce::String (l->id) : name;
            auto* ok = new juce::DynamicObject();
            ok->setProperty ("t", "authok");
            ok->setProperty ("proof", toHex (hmacSha256 (sessionKey, cat ({ bytesOf ("host"), ng, l->nh }))));
            sendVar (l.get(), juce::var (ok));                       // the last plain frame; everything after is encrypted
            startSecure (l.get(), true);
            l->ready = true;
            PeerInfo pi; pi.id = l->id; pi.name = l->name; roster[l->id] = pi;
            auto full = buildPatch (true, false, "welcome");
            if (auto* fo = full.getDynamicObject()) { fo->setProperty ("yourId", l->id); fo->setProperty ("title", song.title); fo->setProperty ("ro", readOnly); }
            sendVar (l.get(), full);
            broadcastRoster();
            setStatus (l->name + " joined. " + juce::String (numLinks()) + (numLinks() == 1 ? " guest" : " guests") + " connected.");
        }
        else if (role == Role::Guest && t == "challenge")
        {
            if (l->challenged || (int) m["v"] != 2) { removeLink (l.get()); return; }
            l->challenged = true;
            l->nh = fromHex (m["nh"].toString());
            const auto salt = fromHex (m["salt"].toString());
            if (l->nh.size() != 16 || salt.size() != 16) { removeLink (l.get()); return; }
            l->key = pbkdf2 (password, salt, kIterations);
            l->ng = randomBytes (16);
            const auto name = myName.trim().substring (0, 32);
            auto* o = new juce::DynamicObject();
            o->setProperty ("t", "auth"); o->setProperty ("v", 2); o->setProperty ("name", name);
            o->setProperty ("ng", toHex (l->ng));
            o->setProperty ("proof", toHex (hmacSha256 (l->key, cat ({ bytesOf ("guest"), l->nh, l->ng, bytesOf (name) }))));
            sendVar (l.get(), juce::var (o));
        }
        else if (role == Role::Guest && t == "authok")
        {
            if (! l->challenged || l->authed) { removeLink (l.get()); return; }
            const auto expect = hmacSha256 (l->key, cat ({ bytesOf ("host"), l->ng, l->nh }));
            if (! constantTimeEqual (expect, fromHex (m["proof"].toString())))
            {
                role = Role::None; stopTimer();
                const juce::String why = "The host did not prove it knows the password - this may not be the host you meant. Connection closed.";
                setStatus (why);
                removeLink (l.get());
                if (onHostLeft) onHostLeft (why);
                return;
            }
            l->authed = true;
            startSecure (l.get(), false);
            setStatus ("Logged in. Waiting for the song...");
        }
        else if (role == Role::Guest && t == "deny")
        {
            const auto why = "The host refused the connection: " + m["why"].toString();
            role = Role::None; stopTimer();
            setStatus (why);
            removeLink (l.get());
            if (onHostLeft) onHostLeft (why);
        }
        else removeLink (l.get()); // anything else before login: not a peer we want
    }

    // ---- encrypted session messages
    void handleSecure (std::shared_ptr<Link> l, const juce::var& m, const juce::MemoryBlock& payload)
    {
        const auto t = m["t"].toString();
        if (role == Role::Host)
        {
            if (! l->ready) return;
            if (t == "patch")
            {
                if (readOnly) return;                                   // read-only guests cannot change the song
                applyPatch (m, false);
                broadcast (payload, l.get());
            }
            else if (t == "resync")
            {
                const auto now = juce::Time::getMillisecondCounter();
                if (now - l->lastResync < 1500) return;
                l->lastResync = now;
                auto p = buildPatch (true, false, "patch");
                sendVar (l.get(), p);
            }
            else if (t == "cur")
            {
                auto it = roster.find (l->id);
                if (it != roster.end()) it->second.cur = { (int) m["p"], (int) m["r"], (int) m["k"] };
                auto* o = new juce::DynamicObject();
                o->setProperty ("t", "curs"); o->setProperty ("id", l->id); o->setProperty ("p", (int) m["p"]); o->setProperty ("r", (int) m["r"]); o->setProperty ("k", (int) m["k"]);
                broadcast (encodePlain (juce::var (o)), l.get());
                if (onStatus) onStatus();
            }
        }
        else if (role == Role::Guest)
        {
            if (t == "welcome")
            {
                myId = (int) m["yourId"];
                readOnly = (bool) m["ro"];
                if (onBeforeJoinLoad) onBeforeJoinLoad();
                applyPatch (m, true);
                { const juce::ScopedLock sl (song.lock); const auto tt = m["title"].toString(); if (tt.isNotEmpty()) song.title = tt; }
                joined = true;
                l->ready = true; l->id = 0;
                lastPollHashes.clear(); stableTicks = 0;
                setStatus ("Connected. You are editing \"" + song.title + "\" together with the host." + (readOnly ? " The host made this session read-only for guests." : ""));
            }
            else if (! joined) return;
            else if (t == "patch") applyPatch (m, false);
            else if (t == "mode")
            {
                readOnly = (bool) m["ro"];
                setStatus ("Connected." + juce::String (readOnly ? " The host made this session read-only: your changes are not kept." : " The host allows guests to edit."));
            }
            else if (t == "peers")
            {
                roster.clear();
                if (auto* a = m["list"].getArray())
                    for (auto& e : *a)
                    {
                        const int id = (int) e["id"];
                        if (id == myId) continue;
                        PeerInfo pi; pi.id = id; pi.name = e["name"].toString().substring (0, 32);
                        roster[id] = pi;
                    }
                if (onStatus) onStatus();
            }
            else if (t == "curs")
            {
                auto it = roster.find ((int) m["id"]);
                if (it != roster.end()) it->second.cur = { (int) m["p"], (int) m["r"], (int) m["k"] };
                if (onStatus) onStatus();
            }
        }
    }

    void linkMessage (std::shared_ptr<Link> l, const juce::MemoryBlock& raw)
    {
        if (l->dead || findLink (l.get()) == nullptr) return;
        if (! l->secure.load())
        {
            const auto m = decodePlain (raw, kMaxPreJson);
            if (m.isObject()) handleHandshake (l, m); else removeLink (l.get());
            return;
        }
        juce::MemoryBlock payload;
        if (! l->rx.open (raw, payload)) // forged, damaged, replayed or out of order: drop the connection
        {
            if (role == Role::Host) setStatus ("Dropped " + (l->name.isNotEmpty() ? l->name : l->ip) + ": a message failed the integrity check.");
            removeLink (l.get());
            return;
        }
        const auto m = decodePlain (payload, kMaxPostJson);
        if (m.isObject()) handleSecure (l, m, payload);
    }

    void timerCallback() override
    {
        // drop connections that have not logged in within 10 seconds
        if (role == Role::Host)
        {
            const auto now = juce::Time::getMillisecondCounter();
            std::vector<Link*> stale;
            for (auto& l : links) if (! l->authed && now - l->created > 10000) stale.push_back (l.get());
            for (auto* l : stale) removeLink (l);
        }
        if (role == Role::Host) stampAllInstruments();         // on the host everything without an owner is the host's (also with no guest connected yet)
        else if (role == Role::Guest) stampNewInstruments();
        if (role == Role::None || numLinks() == 0) return;
        if (role == Role::Guest && ! joined) return;
        if (role == Role::Guest && readOnly)
        {
            // read-only: local edits are not sent; once the user pauses, the host's version is fetched again (the edits vanish)
            std::map<juce::String, juce::uint64> cur;
            for (auto& c : collect (false, false)) cur[c.key] = c.hash;
            if (cur != known && cur == lastPollHashes)
            {
                if (++stableTicks >= 3) { stableTicks = 0; auto* o = new juce::DynamicObject(); o->setProperty ("t", "resync"); broadcast (encodePlain (juce::var (o))); }
            }
            else stableTicks = 0;
            lastPollHashes = cur;
        }
        else
        {
            auto patch = buildPatch (false, true, "patch");
            if (patch.isObject()) broadcast (encodePlain (patch));
        }
        if (getCursor)
        {
            const auto c = getCursor();
            if (c.pattern != lastCursor.pattern || c.row != lastCursor.row || c.track != lastCursor.track)
            {
                lastCursor = c;
                auto* o = new juce::DynamicObject();
                o->setProperty ("t", role == Role::Host ? "curs" : "cur"); o->setProperty ("id", myId);
                o->setProperty ("p", c.pattern); o->setProperty ("r", c.row); o->setProperty ("k", c.track);
                broadcast (encodePlain (juce::var (o)));
            }
        }
    }

    //==============================================================================
    Song& song;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
    Role role = Role::None;
    bool personalMix = true;
    juce::String status = "Not in a session.", myName, password;
    crypto::Bytes sessionSalt, sessionKey;
    int myId = 0, nextId = 1;
    bool joined = false, readOnly = false, usingSteam = false;
    int joinTicket = 0;
    Cursor lastCursor;
    std::unique_ptr<Listener> listener;
    std::vector<std::shared_ptr<Link>> links;
    std::map<int, PeerInfo> roster;
    std::map<juce::String, Fail> fails;
    std::map<juce::String, juce::uint64> known, lastPollHashes;
    std::vector<juce::uint64> knownSampleFp;
    int knownNp = 0, knownNi = 0, stableTicks = 0;
};
} // namespace tk
