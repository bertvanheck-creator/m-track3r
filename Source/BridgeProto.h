#pragma once
// Shared-memory protocol between M-Track3r (64-bit) and M-Track3r-Bridge32.exe (32-bit), which hosts one 32-bit VST2 plug-in.
// Plain fixed-size types only: this header is compiled by both sides.
#include <cstdint>

namespace bridgeproto
{
constexpr int kMaxCh = 16;
constexpr int kMaxBlock = 8192;
constexpr int kMaxMidi = 512;
constexpr int kCtlData = 16 * 1024 * 1024;   // chunk / string transfer area
constexpr int kRing = 128;

enum : int32_t { opSetParam = 1000, opGetParam = 1001 };

struct MidiEv { int32_t delta; uint8_t d[4]; };
struct Cb { int32_t op, index; int64_t value; float opt; int32_t pad; };

struct Shm
{
    // handshake / plug-in info (the bridge fills it; refreshed after every control call)
    volatile int32_t ready;       // 1 = plug-in loaded, 2 = failed
    volatile int32_t quit;
    char errorText[256];
    int32_t numParams, numPrograms, numInputs, numOutputs, flags, initialDelay, uniqueID, version;

    // control calls (VST dispatcher)
    int32_t op, index;
    int64_t value;
    float opt;
    int32_t dataSize;
    int64_t result;

    // audio block
    int32_t frames, numMidi;
    double sampleRate;
    int32_t blockSize, pad0;
    double samplePos, tempo, ppq;
    int32_t sigNum, sigDen, playing, looping;
    MidiEv midi[kMaxMidi];

    // callbacks from the plug-in to the host (automation, window size...)
    Cb ring[kRing];
    volatile int32_t ringW, ringR;

    char data[kCtlData];
    float in[kMaxCh][kMaxBlock];
    float out[kMaxCh][kMaxBlock];
};
}
