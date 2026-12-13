#pragma once
#include "CoopStream.h"
#include <juce_events/juce_events.h>
#include <deque>
#include <map>
#include <atomic>
// Valve's open-source networking headers (third_party/steam). Only the plain C "flat" functions of the Steam runtime are used, loaded
// from steam_api64.dll at run time, so there is no import library and the app starts fine without Steam.
#include "steam/steamnetworkingtypes.h"

namespace tk
{
// Layout of Valve's SteamNetConnectionStatusChangedCallback_t (declared in isteamnetworkingsockets.h, which is not needed otherwise).
struct SteamNetConnectionStatusChangedCallback_t
{
    HSteamNetConnection m_hConn;
    SteamNetConnectionInfo_t m_info;
    ESteamNetworkingConnectionState m_eOldState;
};

// Online co-op over Steam: peers connect by Steam ID through Steam's relay network (no port forwarding, no VPN). Needs the Steam client
// running and logged in on both machines. Uses App ID 480 ("Spacewar", the shared test ID) until the app has its own.
class SteamNet : private juce::Timer
{
public:
    static SteamNet& get() { static SteamNet s; return s; }

    bool available() const { return ready; }
    juce::uint64 myId() const { return selfId; }
    juce::String myName() { return ready && fnGetPersona ? juce::String::fromUTF8 (fnGetPersona (friends)) : juce::String(); }

    // Loads the runtime and signs in. Safe to call repeatedly.
    bool init (juce::String& err)
    {
        if (ready) return true;
        if (! lib.getNativeHandle())
        {
           #if JUCE_WINDOWS
            const juce::String runtime ("steam_api64.dll");
           #else
           #if JUCE_MAC
            const juce::String runtime ("libsteam_api.dylib");   // (not shipped with the Mac version)
           #else
            const juce::String runtime ("libsteam_api.so");   // (not shipped with the Linux version)
           #endif
           #endif
            const auto dll = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile (runtime);
            if (! dll.existsAsFile() || ! lib.open (dll.getFullPathName()))
            { err = runtime + " is missing next to the program."; return false; }
        }
        auto fn = [this] (const char* n) { return lib.getFunction (n); };
        auto initFlat = (int (*) (char*)) fn ("SteamAPI_InitFlat");
        auto getUser = (void* (*)()) fn ("SteamAPI_SteamUser_v023");
        fnGetId = (juce::uint64 (*) (void*)) fn ("SteamAPI_ISteamUser_GetSteamID");
        auto getSockets = (void* (*)()) fn ("SteamAPI_SteamNetworkingSockets_SteamAPI_v013");
        auto getUtils = (void* (*)()) fn ("SteamAPI_SteamNetworkingUtils_SteamAPI_v004");
        auto getFriends = (void* (*)()) fn ("SteamAPI_SteamFriends_v018");
        fnRunAll = (void (*)()) fn ("SteamAPI_RunCallbacks");
        fnRunNet = (void (*) (void*)) fn ("SteamAPI_ISteamNetworkingSockets_RunCallbacks");
        fnListen = (unsigned (*) (void*, int, int, const void*)) fn ("SteamAPI_ISteamNetworkingSockets_CreateListenSocketP2P");
        fnConnect = (unsigned (*) (void*, const SteamNetworkingIdentity&, int, int, const void*)) fn ("SteamAPI_ISteamNetworkingSockets_ConnectP2P");
        fnAccept = (int (*) (void*, unsigned)) fn ("SteamAPI_ISteamNetworkingSockets_AcceptConnection");
        fnClose = (bool (*) (void*, unsigned, int, const char*, bool)) fn ("SteamAPI_ISteamNetworkingSockets_CloseConnection");
        fnCloseListen = (bool (*) (void*, unsigned)) fn ("SteamAPI_ISteamNetworkingSockets_CloseListenSocket");
        fnSend = (int (*) (void*, unsigned, const void*, juce::uint32, int, juce::int64*)) fn ("SteamAPI_ISteamNetworkingSockets_SendMessageToConnection");
        fnRecv = (int (*) (void*, unsigned, SteamNetworkingMessage_t**, int)) fn ("SteamAPI_ISteamNetworkingSockets_ReceiveMessagesOnConnection");
        fnRelayInit = (void (*) (void*)) fn ("SteamAPI_ISteamNetworkingUtils_InitRelayNetworkAccess");
        fnSetStatusCb = (bool (*) (void*, void*)) fn ("SteamAPI_ISteamNetworkingUtils_SetGlobalCallback_SteamNetConnectionStatusChanged");
        fnGetPersona = (const char* (*) (void*)) fn ("SteamAPI_ISteamFriends_GetPersonaName");
        fnFriendCount = (int (*) (void*, int)) fn ("SteamAPI_ISteamFriends_GetFriendCount");
        fnFriendAt = (juce::uint64 (*) (void*, int, int)) fn ("SteamAPI_ISteamFriends_GetFriendByIndex");
        fnFriendName = (const char* (*) (void*, juce::uint64)) fn ("SteamAPI_ISteamFriends_GetFriendPersonaName");
        fnFriendState = (int (*) (void*, juce::uint64)) fn ("SteamAPI_ISteamFriends_GetFriendPersonaState");
        if (! initFlat || ! getUser || ! fnGetId || ! getSockets || ! getUtils || ! getFriends || ! fnRunNet || ! fnListen || ! fnConnect || ! fnAccept
            || ! fnClose || ! fnSend || ! fnRecv || ! fnSetStatusCb || ! fnFriendCount)
        { err = "This steam_api64.dll is too old for online co-op."; return false; }

       #if JUCE_WINDOWS
        _putenv_s ("SteamAppId", "480"); _putenv_s ("SteamGameId", "480");
       #else
        setenv ("SteamAppId", "480", 1); setenv ("SteamGameId", "480", 1);
       #endif
        char msg[1024] = {};
        if (initFlat (msg) != 0)
        {
            err = "Steam is not running or not logged in. Start Steam and try again.";
            if (msg[0] != 0) err << "\n(" << juce::String::fromUTF8 (msg) << ")";
            return false;
        }
        sockets = getSockets(); utils = getUtils(); friends = getFriends();
        selfId = fnGetId (getUser());
        fnSetStatusCb (utils, (void*) &statusChanged);
        if (fnRelayInit) fnRelayInit (utils);
        ready = true;
        return true;
    }

    //==============================================================================
    // A Steam connection seen as a byte stream. Messages are queued by the pump (message thread); the session's reader thread drains them.
    struct Stream : CoopStream
    {
        Stream (unsigned c, juce::uint64 id) : conn (c), peer (id) {}
        bool connected() override { return ! closed.load(); }
        int waitReady (int ms) override
        {
            { const juce::ScopedLock sl (lock); if (! buf.empty()) return 1; }
            if (closed.load()) return -1;
            ev.wait (ms);
            const juce::ScopedLock sl (lock);
            return buf.empty() ? 0 : 1;
        }
        int read (void* dst, int n) override
        {
            const juce::ScopedLock sl (lock);
            int k = 0;
            auto* p = static_cast<juce::uint8*> (dst);
            while (k < n && ! buf.empty()) { p[k++] = buf.front(); buf.pop_front(); }
            if (buf.empty()) ev.reset();
            return k > 0 ? k : -1;
        }
        int write (const void* src, int n) override
        {
            auto& s = SteamNet::get();
            for (int tries = 0; tries < 6000 && ! closed.load(); ++tries)
            {
                const int r = s.fnSend (s.sockets, conn, src, (juce::uint32) n, 8 /* reliable */, nullptr);
                if (r == 1) return n;                                  // k_EResultOK
                if (r != 25) return -1;                                // anything but k_EResultLimitExceeded is final
                juce::Thread::sleep (5);                               // send buffer full: wait for Steam to drain it
            }
            return -1;
        }
        void close() override
        {
            if (closed.exchange (true)) { ev.signal(); return; }
            ev.signal();
            auto& s = SteamNet::get();
            if (s.ready) { s.fnClose (s.sockets, conn, 0, "bye", true); }
            const auto c = conn;
            juce::MessageManager::callAsync ([c] { SteamNet::get().forget (c); });
        }
        juce::String peerName() override { return "steam:" + juce::String ((juce::int64) peer); }

        void push (const void* d, int n)
        {
            { const juce::ScopedLock sl (lock); auto* p = static_cast<const juce::uint8*> (d); buf.insert (buf.end(), p, p + n); }
            ev.signal();
        }
        void peerClosed() { closed = true; ev.signal(); }

        unsigned conn;
        juce::uint64 peer;
        std::atomic<bool> closed { false };
        juce::CriticalSection lock;
        std::deque<juce::uint8> buf;
        juce::WaitableEvent ev { true };
    };

    using IncomingFn = std::function<void (std::shared_ptr<CoopStream>)>;
    using ConnectFn = std::function<void (std::shared_ptr<CoopStream>, const juce::String& err)>;

    // Host: accept guests on the Steam network. Incoming links are handed over once they are connected.
    bool listen (IncomingFn onIn)
    {
        if (! ready) return false;
        onIncoming = std::move (onIn);
        if (listenSock == 0) listenSock = fnListen (sockets, 0, 0, nullptr);
        startPump();
        return listenSock != 0;
    }
    void stopListen()
    {
        onIncoming = nullptr;
        if (ready && listenSock != 0) { fnCloseListen (sockets, listenSock); listenSock = 0; }
    }

    // Guest: connect to the host with this Steam ID; cb is called once with the stream or with an error text.
    bool connect (juce::uint64 hostId, ConnectFn cb)
    {
        if (! ready) return false;
        SteamNetworkingIdentity id; id.Clear(); id.SetSteamID64 (hostId);
        const unsigned c = fnConnect (sockets, id, 0, 0, nullptr);
        if (c == 0) return false;
        pending[c] = { hostId, std::move (cb) };
        startPump();
        return true;
    }
    void cancelPending()
    {
        for (auto& kv : pending) if (ready) fnClose (sockets, kv.first, 0, "cancelled", false);
        pending.clear();
    }

    struct Friend { juce::uint64 id = 0; juce::String name; bool online = false; };
    std::vector<Friend> getFriends()
    {
        std::vector<Friend> v;
        if (! ready) return v;
        if (fnRunAll) fnRunAll();
        const int n = fnFriendCount (friends, 4 /* k_EFriendFlagImmediate */);
        for (int i = 0; i < n; ++i)
        {
            Friend f; f.id = fnFriendAt (friends, i, 4);
            f.name = juce::String::fromUTF8 (fnFriendName (friends, f.id));
            f.online = fnFriendState (friends, f.id) > 0;
            v.push_back (f);
        }
        std::stable_sort (v.begin(), v.end(), [] (const Friend& a, const Friend& b) { return a.online > b.online; });
        return v;
    }

private:
    SteamNet() = default;

    void startPump() { if (! isTimerRunning()) startTimer (8); }
    void timerCallback() override
    {
        if (! ready) return;
        if (fnRunAll) fnRunAll();
        fnRunNet (sockets);
        std::vector<std::pair<unsigned, std::shared_ptr<Stream>>> live;
        for (auto& kv : streams) live.push_back ({ kv.first, kv.second });
        for (auto& kv : live)
        {
            SteamNetworkingMessage_t* msgs[16];
            int n;
            while ((n = fnRecv (sockets, kv.first, msgs, 16)) > 0)
                for (int i = 0; i < n; ++i) { kv.second->push (msgs[i]->m_pData, msgs[i]->m_cbSize); msgs[i]->Release(); }
        }
        if (streams.empty() && pending.empty() && listenSock == 0) stopTimer();
    }

    void forget (unsigned c) { streams.erase (c); }

    bool isFriend (juce::uint64 id)
    {
        for (auto& f : getFriends()) if (f.id == id) return true;
        return false;
    }

    static void statusChanged (SteamNetConnectionStatusChangedCallback_t* info) { get().onStatus (*info); }

    void onStatus (const SteamNetConnectionStatusChangedCallback_t& info)
    {
        const auto c = info.m_hConn;
        const auto st = info.m_info.m_eState;
        const auto remote = info.m_info.m_identityRemote.GetSteamID64();
        auto pit = pending.find (c);
        if (st == k_ESteamNetworkingConnectionState_Connecting && pit == pending.end() && info.m_eOldState == k_ESteamNetworkingConnectionState_None)
        {
            // Steam sessions are friends-only: anyone who is not on the host's Steam friends list is turned away.
            if (onIncoming && info.m_info.m_hListenSocket == listenSock && listenSock != 0 && isFriend (remote)) fnAccept (sockets, c);
            else fnClose (sockets, c, 0, "not hosting", false);
        }
        else if (st == k_ESteamNetworkingConnectionState_Connected)
        {
            if (pit != pending.end())
            {
                auto s = std::make_shared<Stream> (c, pit->second.first);
                streams[c] = s;
                auto cb = std::move (pit->second.second);
                pending.erase (pit);
                if (cb) cb (s, {});
            }
            else if (onIncoming)
            {
                auto s = std::make_shared<Stream> (c, remote);
                streams[c] = s;
                onIncoming (s);
            }
        }
        else if (st == k_ESteamNetworkingConnectionState_ClosedByPeer || st == k_ESteamNetworkingConnectionState_ProblemDetectedLocally)
        {
            const auto why = juce::String::fromUTF8 (info.m_info.m_szEndDebug);
            fnClose (sockets, c, 0, nullptr, false);
            auto sit = streams.find (c);
            if (sit != streams.end()) { auto s = sit->second; streams.erase (sit); s->peerClosed(); }
            if (pit != pending.end())
            {
                auto cb = std::move (pit->second.second);
                pending.erase (pit);
                if (cb) cb (nullptr, why.isNotEmpty() ? why : juce::String ("Could not reach the host. Is the host running M-Track3r and hosting via Steam?"));
            }
        }
    }

    juce::DynamicLibrary lib;
    bool ready = false;
    juce::uint64 selfId = 0;
    void *sockets = nullptr, *utils = nullptr, *friends = nullptr;
    unsigned listenSock = 0;
    IncomingFn onIncoming;
    std::map<unsigned, std::pair<juce::uint64, ConnectFn>> pending;
    std::map<unsigned, std::shared_ptr<Stream>> streams;

    juce::uint64 (*fnGetId) (void*) = nullptr;
    void (*fnRunAll)() = nullptr;
    void (*fnRunNet) (void*) = nullptr;
    unsigned (*fnListen) (void*, int, int, const void*) = nullptr;
    unsigned (*fnConnect) (void*, const SteamNetworkingIdentity&, int, int, const void*) = nullptr;
    int (*fnAccept) (void*, unsigned) = nullptr;
    bool (*fnClose) (void*, unsigned, int, const char*, bool) = nullptr;
    bool (*fnCloseListen) (void*, unsigned) = nullptr;
    int (*fnSend) (void*, unsigned, const void*, juce::uint32, int, juce::int64*) = nullptr;
    int (*fnRecv) (void*, unsigned, SteamNetworkingMessage_t**, int) = nullptr;
    void (*fnRelayInit) (void*) = nullptr;
    bool (*fnSetStatusCb) (void*, void*) = nullptr;
    const char* (*fnGetPersona) (void*) = nullptr;
    int (*fnFriendCount) (void*, int) = nullptr;
    juce::uint64 (*fnFriendAt) (void*, int, int) = nullptr;
    const char* (*fnFriendName) (void*, juce::uint64) = nullptr;
    int (*fnFriendState) (void*, juce::uint64) = nullptr;
};
} // namespace tk
