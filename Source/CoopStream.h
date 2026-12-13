#pragma once
#include <juce_core/juce_core.h>

namespace tk
{
// A reliable, ordered byte stream between two co-op peers. The session's framing, login and encryption sit on top of this, so the same
// code runs over plain TCP (direct IP) and over Steam's P2P relay network (see SteamNet.h).
struct CoopStream
{
    virtual ~CoopStream() = default;
    virtual bool connected() = 0;
    virtual int waitReady (int ms) = 0;               // 1: data can be read, 0: timeout / nothing yet, -1: error
    virtual int read (void* dst, int n) = 0;          // returns what is available (at least 1) or <= 0 on failure
    virtual int write (const void* src, int n) = 0;   // returns n or <= 0 on failure
    virtual void close() = 0;
    virtual juce::String peerName() = 0;              // address or "steam:<id>" (used for the wrong-password lockout)
};

struct TcpStream : CoopStream
{
    explicit TcpStream (std::shared_ptr<juce::StreamingSocket> s) : sock (std::move (s)) {}
    bool connected() override { return sock->isConnected(); }
    int waitReady (int ms) override { return sock->waitUntilReady (true, ms); }
    int read (void* dst, int n) override { return sock->read (dst, n, false); }
    int write (const void* src, int n) override { return sock->write (src, n); }
    void close() override { sock->close(); }
    juce::String peerName() override { return sock->getHostName(); }
    std::shared_ptr<juce::StreamingSocket> sock;
};
} // namespace tk
