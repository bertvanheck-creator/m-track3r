// A tiny 32-bit VST2 test plug-in (not shipped): out = in * gain, plus a constant 0.25 while a MIDI note is held.
#include <windows.h>
#include <cstdint>
#include <cstring>
struct AEffect;
typedef intptr_t (__cdecl* HostCallback) (AEffect*, int32_t, int32_t, intptr_t, void*, float);
typedef intptr_t (__cdecl* Dispatcher) (AEffect*, int32_t, int32_t, intptr_t, void*, float);
typedef void (__cdecl* ProcessFn) (AEffect*, float**, float**, int32_t);
typedef void (__cdecl* SetParamFn) (AEffect*, int32_t, float);
typedef float (__cdecl* GetParamFn) (AEffect*, int32_t);
struct AEffect
{
    int32_t magic; Dispatcher dispatcher; ProcessFn process; SetParamFn setParameter; GetParamFn getParameter;
    int32_t numPrograms, numParams, numInputs, numOutputs, flags; intptr_t resvd1, resvd2;
    int32_t initialDelay, realQualities, offQualities; float ioRatio; void* object; void* user;
    int32_t uniqueID, version; ProcessFn processReplacing; void* processDoubleReplacing; char future[56];
};
struct MidiEvent { int32_t type, byteSize, deltaFrames, flags, noteLength, noteOffset; char midiData[4]; char d, o, r1, r2; };
struct Events { int32_t numEvents; intptr_t reserved; void* events[1]; };
static float gain = 0.5f; static bool noteOn = false; static char chunkData[16] = "chunk-ok";
static intptr_t __cdecl disp (AEffect*, int32_t op, int32_t idx, intptr_t value, void* ptr, float)
{
    switch (op)
    {
        case 8: strcpy ((char*) ptr, "Gain"); return 0;
        case 7: strcpy ((char*) ptr, gain > 0.9f ? "full" : "half"); return 0;
        case 6: strcpy ((char*) ptr, "x"); return 0;
        case 45: strcpy ((char*) ptr, "Test32"); return 1;
        case 47: strcpy ((char*) ptr, "Tester"); return 1;
        case 51: return strcmp ((const char*) ptr, "receiveVstMidiEvent") == 0 ? 1 : 0;
        case 23: *(void**) ptr = chunkData; return 16;
        case 24: if (value == 16) memcpy (chunkData, ptr, 16); return 0;
        case 25:
        {
            auto* e = (Events*) ptr;
            for (int i = 0; i < e->numEvents; ++i)
            {
                auto* m = (MidiEvent*) e->events[i];
                const unsigned char st = (unsigned char) m->midiData[0] & 0xf0;
                if (st == 0x90 && m->midiData[2] > 0) noteOn = true; else if (st == 0x80 || st == 0x90) noteOn = false;
            }
            return 1;
        }
        default: return 0;
    }
}
static void __cdecl proc (AEffect*, float** in, float** out, int32_t n)
{
    for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) out[c][i] = in[c][i] * gain + (noteOn ? 0.25f : 0.0f);
}
static void __cdecl setP (AEffect*, int32_t, float v) { gain = v; }
static float __cdecl getP (AEffect*, int32_t) { return gain; }
static AEffect eff;
extern "C" __declspec(dllexport) AEffect* VSTPluginMain (HostCallback)
{
    memset (&eff, 0, sizeof eff);
    eff.magic = 0x56737450; eff.dispatcher = disp; eff.setParameter = setP; eff.getParameter = getP; eff.processReplacing = proc;
    eff.numPrograms = 1; eff.numParams = 1; eff.numInputs = 2; eff.numOutputs = 2; eff.flags = 16 | 32; eff.uniqueID = 0x54333232; eff.version = 1;
    return &eff;
}
