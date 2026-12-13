#pragma once
#include <juce_core/juce_core.h>
#include <juce_cryptography/juce_cryptography.h>
#include <array>
#include <cstring>

#if JUCE_WINDOWS
 extern "C" unsigned char __stdcall SystemFunction036 (void* buffer, unsigned long length); // RtlGenRandom (advapi32)
 #pragma comment (lib, "advapi32.lib")
#endif

namespace tk::crypto
{
using Bytes = std::vector<juce::uint8>;

// Cryptographically secure random bytes from the operating system.
inline Bytes randomBytes (size_t n)
{
    Bytes b (n);
   #if JUCE_WINDOWS
    if (! SystemFunction036 (b.data(), (unsigned long) n)) jassertfalse;
   #else   // (not juce::Random: its numbers can be guessed, and these become keys)
    juce::FileInputStream in (juce::File ("/dev/urandom"));
    size_t got = 0;
    while (in.openedOk() && got < n) { const int k = in.read (b.data() + got, (int) (n - got)); if (k <= 0) break; got += (size_t) k; }
    if (got < n) std::abort();   // (no secure numbers: better no program than keys that can be guessed)
   #endif
    return b;
}

inline Bytes sha256 (const void* data, size_t n)
{
    const juce::SHA256 h (data, n);
    const auto mb = h.getRawData();
    return Bytes (static_cast<const juce::uint8*> (mb.getData()), static_cast<const juce::uint8*> (mb.getData()) + mb.getSize());
}

inline Bytes hmacSha256 (const Bytes& key, const void* data, size_t n)
{
    Bytes k = key;
    if (k.size() > 64) k = sha256 (k.data(), k.size());
    k.resize (64, 0);
    Bytes inner (64 + n), outer (64 + 32);
    for (size_t i = 0; i < 64; ++i) { inner[i] = k[i] ^ 0x36; outer[i] = k[i] ^ 0x5c; }
    if (n > 0) std::memcpy (inner.data() + 64, data, n);
    const auto ih = sha256 (inner.data(), inner.size());
    std::memcpy (outer.data() + 64, ih.data(), 32);
    return sha256 (outer.data(), outer.size());
}

inline Bytes hmacSha256 (const Bytes& key, const Bytes& data) { return hmacSha256 (key, data.data(), data.size()); }

// PBKDF2-HMAC-SHA256 producing 32 bytes (one block).
inline Bytes pbkdf2 (const juce::String& password, const Bytes& salt, int iterations)
{
    const auto pw = password.toUTF8();
    const Bytes key (reinterpret_cast<const juce::uint8*> (pw.getAddress()), reinterpret_cast<const juce::uint8*> (pw.getAddress()) + pw.sizeInBytes() - 1);
    Bytes s = salt; s.push_back (0); s.push_back (0); s.push_back (0); s.push_back (1);
    Bytes u = hmacSha256 (key, s), t = u;
    for (int i = 1; i < iterations; ++i)
    {
        u = hmacSha256 (key, u);
        for (size_t k = 0; k < 32; ++k) t[k] ^= u[k];
    }
    return t;
}

// ChaCha20 (RFC 8439): XORs the keystream into data. nonce is 12 bytes, the block counter starts at 0.
inline void chacha20Xor (const Bytes& key, const std::array<juce::uint8, 12>& nonce, juce::uint32 counter, juce::uint8* data, size_t n)
{
    auto rotl = [] (juce::uint32 v, int c) { return (v << c) | (v >> (32 - c)); };
    auto load = [] (const juce::uint8* p) { return (juce::uint32) p[0] | ((juce::uint32) p[1] << 8) | ((juce::uint32) p[2] << 16) | ((juce::uint32) p[3] << 24); };
    juce::uint32 st[16] = { 0x61707865, 0x3320646e, 0x79622d32, 0x6b206574 };
    for (int i = 0; i < 8; ++i) st[4 + i] = load (key.data() + 4 * i);
    st[12] = counter;
    for (int i = 0; i < 3; ++i) st[13 + i] = load (nonce.data() + 4 * i);
    size_t pos = 0;
    while (pos < n)
    {
        juce::uint32 x[16];
        std::memcpy (x, st, sizeof (x));
        auto qr = [&] (int a, int b, int c, int d)
        {
            x[a] += x[b]; x[d] = rotl (x[d] ^ x[a], 16);
            x[c] += x[d]; x[b] = rotl (x[b] ^ x[c], 12);
            x[a] += x[b]; x[d] = rotl (x[d] ^ x[a], 8);
            x[c] += x[d]; x[b] = rotl (x[b] ^ x[c], 7);
        };
        for (int r = 0; r < 10; ++r)
        {
            qr (0, 4, 8, 12); qr (1, 5, 9, 13); qr (2, 6, 10, 14); qr (3, 7, 11, 15);
            qr (0, 5, 10, 15); qr (1, 6, 11, 12); qr (2, 7, 8, 13); qr (3, 4, 9, 14);
        }
        juce::uint8 block[64];
        for (int i = 0; i < 16; ++i)
        {
            const juce::uint32 v = x[i] + st[i];
            block[4 * i] = (juce::uint8) v; block[4 * i + 1] = (juce::uint8) (v >> 8); block[4 * i + 2] = (juce::uint8) (v >> 16); block[4 * i + 3] = (juce::uint8) (v >> 24);
        }
        const size_t take = juce::jmin ((size_t) 64, n - pos);
        for (size_t i = 0; i < take; ++i) data[pos + i] ^= block[i];
        pos += take;
        ++st[12];
    }
}

inline bool constantTimeEqual (const Bytes& a, const Bytes& b)
{
    if (a.size() != b.size()) return false;
    juce::uint8 d = 0;
    for (size_t i = 0; i < a.size(); ++i) d |= (juce::uint8) (a[i] ^ b[i]);
    return d == 0;
}

inline juce::String toHex (const Bytes& b)
{
    return juce::String::toHexString (b.data(), (int) b.size(), 0);
}

inline Bytes fromHex (const juce::String& s)
{
    juce::MemoryBlock mb;
    mb.loadFromHexString (s);
    return Bytes (static_cast<const juce::uint8*> (mb.getData()), static_cast<const juce::uint8*> (mb.getData()) + mb.getSize());
}

inline Bytes cat (std::initializer_list<Bytes> parts)
{
    Bytes out;
    for (auto& p : parts) out.insert (out.end(), p.begin(), p.end());
    return out;
}
inline Bytes bytesOf (const juce::String& s) { const auto u = s.toUTF8(); return Bytes (reinterpret_cast<const juce::uint8*> (u.getAddress()), reinterpret_cast<const juce::uint8*> (u.getAddress()) + u.sizeInBytes() - 1); }

// One direction of an encrypted channel: ChaCha20 for secrecy, HMAC-SHA256 over (counter | ciphertext) for integrity, and a strictly
// increasing counter against replays and reordering. Frame = counter (8, little endian) | ciphertext | tag (32).
struct Channel
{
    Bytes encKey, macKey;
    juce::uint64 counter = 0;

    static std::array<juce::uint8, 12> nonceFor (juce::uint64 ctr)
    {
        std::array<juce::uint8, 12> n {};
        for (int i = 0; i < 8; ++i) n[(size_t) (4 + i)] = (juce::uint8) (ctr >> (8 * i));
        return n;
    }

    juce::MemoryBlock seal (const juce::MemoryBlock& plain)
    {
        const juce::uint64 ctr = counter++;
        Bytes frame (8 + plain.getSize());
        for (int i = 0; i < 8; ++i) frame[(size_t) i] = (juce::uint8) (ctr >> (8 * i));
        if (plain.getSize() > 0) std::memcpy (frame.data() + 8, plain.getData(), plain.getSize());
        chacha20Xor (encKey, nonceFor (ctr), 0, frame.data() + 8, plain.getSize());
        const auto tag = hmacSha256 (macKey, frame);
        juce::MemoryBlock out (frame.data(), frame.size());
        out.append (tag.data(), tag.size());
        return out;
    }

    // Returns false if the frame is forged, damaged, replayed or out of order.
    bool open (const juce::MemoryBlock& frame, juce::MemoryBlock& plain)
    {
        if (frame.getSize() < 8 + 32) return false;
        const auto* d = static_cast<const juce::uint8*> (frame.getData());
        const size_t bodyLen = frame.getSize() - 32;
        const Bytes tag (d + bodyLen, d + frame.getSize());
        if (! constantTimeEqual (tag, hmacSha256 (macKey, d, bodyLen))) return false;
        juce::uint64 ctr = 0;
        for (int i = 0; i < 8; ++i) ctr |= (juce::uint64) d[i] << (8 * i);
        if (ctr != counter) return false;
        ++counter;
        plain.setSize (bodyLen - 8);
        if (bodyLen > 8) std::memcpy (plain.getData(), d + 8, bodyLen - 8);
        chacha20Xor (encKey, nonceFor (ctr), 0, static_cast<juce::uint8*> (plain.getData()), bodyLen - 8);
        return true;
    }
};

// Known-answer tests (RFC 4231 HMAC test case 1, RFC 7914 PBKDF2 vector, RFC 8439 block function) plus channel round trips.
inline juce::String selfTest()
{
    juce::String log;
    auto ok = [&] (const char* what, bool pass) { log << what << ": " << (pass ? "ok" : "FAILED") << "\n"; };
    {
        const Bytes key (20, 0x0b);
        const auto mac = hmacSha256 (key, bytesOf ("Hi There"));
        ok ("HMAC-SHA256 RFC 4231 #1", toHex (mac) == "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7");
    }
    {
        const auto dk = pbkdf2 ("passwd", bytesOf ("salt"), 1);
        ok ("PBKDF2-HMAC-SHA256 RFC 7914 (c=1)", toHex (dk) == "55ac046e56e3089fec1691c22544b605f94185216dde0465e68b9d57c20dacbc");
    }
    {
        Bytes key (32); for (int i = 0; i < 32; ++i) key[(size_t) i] = (juce::uint8) i;
        const std::array<juce::uint8, 12> nonce = { 0, 0, 0, 9, 0, 0, 0, 0x4a, 0, 0, 0, 0 };
        juce::uint8 zeros[16] = {};
        chacha20Xor (key, nonce, 1, zeros, 16);
        ok ("ChaCha20 RFC 8439 2.3.2 block", toHex (Bytes (zeros, zeros + 16)) == "10f1e7e4d13b5915500fdd1fa32071c4");
    }
    {
        Channel a, b;
        a.encKey = b.encKey = randomBytes (32); a.macKey = b.macKey = randomBytes (32);
        juce::MemoryBlock p1 ("hello co-op, this is a test message", 35), out;
        const auto f1 = a.seal (p1), f2 = a.seal (p1);
        ok ("channel: ciphertext differs from plaintext", f1.getSize() == p1.getSize() + 40 && std::memcmp (static_cast<const char*> (f1.getData()) + 8, p1.getData(), 35) != 0);
        ok ("channel: same plaintext, different frames", f1 != f2);
        ok ("channel: opens in order", b.open (f1, out) && out == p1 && b.open (f2, out) && out == p1);
        ok ("channel: replay rejected", ! b.open (f1, out));
        Channel c; c.encKey = a.encKey; c.macKey = a.macKey;
        auto f3 = a.seal (p1); auto f4 = f3;
        static_cast<char*> (f4.getData())[12] ^= 1;
        c.counter = a.counter - 1;
        ok ("channel: tampering rejected", ! c.open (f4, out));
        ok ("channel: untampered frame still opens", c.open (f3, out) && out == p1);
        Channel wrong; wrong.encKey = randomBytes (32); wrong.macKey = randomBytes (32); wrong.counter = 0;
        ok ("channel: wrong key rejected", ! wrong.open (f1, out));
    }
    return log;
}
} // namespace tk::crypto
