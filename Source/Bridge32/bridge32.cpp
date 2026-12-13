// M-Track3r-Bridge32.exe - hosts ONE 32-bit VST2 plug-in for the 64-bit M-Track3r. Built as a 32-bit program without JUCE.
// Usage: M-Track3r-Bridge32.exe <plug-in.dll> <tag> <parentPid>
// The host creates the shared memory "Local\mtrk_<tag>_shm" and the events "Local\mtrk_<tag>_ctlGo/ctlDone/procGo/procDone".
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <cmath>
#include "../BridgeProto.h"

using namespace bridgeproto;

struct AEffect;
typedef intptr_t (__cdecl* HostCallback) (AEffect*, int32_t, int32_t, intptr_t, void*, float);
typedef intptr_t (__cdecl* Dispatcher) (AEffect*, int32_t, int32_t, intptr_t, void*, float);
typedef void (__cdecl* ProcessFn) (AEffect*, float**, float**, int32_t);
typedef void (__cdecl* SetParamFn) (AEffect*, int32_t, float);
typedef float (__cdecl* GetParamFn) (AEffect*, int32_t);

struct AEffect
{
    int32_t magic;
    Dispatcher dispatcher;
    ProcessFn process;
    SetParamFn setParameter;
    GetParamFn getParameter;
    int32_t numPrograms, numParams, numInputs, numOutputs;
    int32_t flags;
    intptr_t resvd1, resvd2;
    int32_t initialDelay;
    int32_t realQualities, offQualities;
    float ioRatio;
    void* object;
    void* user;
    int32_t uniqueID;
    int32_t version;
    ProcessFn processReplacing;
    void* processDoubleReplacing;
    char future[56];
};

struct MidiEvent
{
    int32_t type, byteSize, deltaFrames, flags, noteLength, noteOffset;
    char midiData[4];
    char detune, noteOffVelocity, reserved1, reserved2;
};
struct Events { int32_t numEvents; intptr_t reserved; void* events[kMaxMidi]; };
struct TimeInfo
{
    double samplePos, sampleRate, nanoSeconds, ppqPos, tempo, barStartPos, cycleStartPos, cycleEndPos;
    int32_t timeSigNumerator, timeSigDenominator, smpteOffset, smpteFrameRate, samplesToNextClock, flags;
};

enum { effOpen = 0, effClose = 1, effGetProgramName = 5, effGetParamLabel = 6, effGetParamDisplay = 7, effGetParamName = 8,
       effEditGetRect = 13, effEditOpen = 14, effEditClose = 15, effEditIdle = 19, effGetChunk = 23, effSetChunk = 24,
       effProcessEvents = 25, effGetProgramNameIndexed = 29, effGetEffectName = 45, effGetVendorString = 47,
       effGetProductString = 48, effCanDo = 51 };
enum { audioMasterAutomate = 0, audioMasterVersion = 1, audioMasterCurrentId = 2, audioMasterIdle = 3, audioMasterGetTime = 7,
       audioMasterProcessEvents = 8, audioMasterIOChanged = 13, audioMasterSizeWindow = 15, audioMasterGetSampleRate = 16,
       audioMasterGetBlockSize = 17, audioMasterGetCurrentProcessLevel = 23, audioMasterGetVendorString = 32,
       audioMasterGetProductString = 33, audioMasterGetVendorVersion = 34, audioMasterCanDo = 37, audioMasterGetLanguage = 38,
       audioMasterUpdateDisplay = 42, audioMasterBeginEdit = 43, audioMasterEndEdit = 44 };

static Shm* shm = nullptr;
static HANDLE evCtlGo, evCtlDone, evProcGo, evProcDone;
static AEffect* fx = nullptr;
static DWORD mainThread = 0;
static CRITICAL_SECTION ringLock;
static volatile bool running = true;

static void pushCb (int32_t op, int32_t index, int64_t value, float opt)
{
    EnterCriticalSection (&ringLock);
    const int32_t w = shm->ringW;
    if (w - shm->ringR < kRing)
    {
        Cb& c = shm->ring[w % kRing];
        c.op = op; c.index = index; c.value = value; c.opt = opt;
        MemoryBarrier();
        shm->ringW = w + 1;
    }
    LeaveCriticalSection (&ringLock);
}

static void publishInfo()
{
    if (fx == nullptr) return;
    shm->numParams = fx->numParams; shm->numPrograms = fx->numPrograms; shm->numInputs = fx->numInputs; shm->numOutputs = fx->numOutputs;
    shm->flags = fx->flags; shm->initialDelay = fx->initialDelay; shm->uniqueID = fx->uniqueID; shm->version = fx->version;
}

static TimeInfo timeInfo;

static intptr_t __cdecl hostCb (AEffect*, int32_t op, int32_t index, intptr_t value, void* ptr, float opt)
{
    switch (op)
    {
        case audioMasterVersion: return 2400;
        case audioMasterCurrentId: return 0;
        case audioMasterIdle: case audioMasterUpdateDisplay: return 0;
        case audioMasterIOChanged: case audioMasterProcessEvents: return 1;
        case audioMasterGetVendorString: if (ptr) strcpy_s ((char*) ptr, 64, "Tracker"); return 1;
        case audioMasterGetProductString: if (ptr) strcpy_s ((char*) ptr, 64, "M-Track3r"); return 1;
        case audioMasterGetVendorVersion: return 1000;
        case audioMasterGetLanguage: return 1;
        case audioMasterGetCurrentProcessLevel: return GetCurrentThreadId() == mainThread ? 1 : 2;
        case audioMasterGetSampleRate: return (intptr_t) shm->sampleRate;
        case audioMasterGetBlockSize: return shm->blockSize;
        case audioMasterCanDo:
        {
            static const char* yes[] = { "sendVstEvents", "sendVstMidiEvent", "receiveVstTimeInfo", "sizeWindow", "startStopProcess" };
            for (auto* y : yes) if (ptr && strcmp ((const char*) ptr, y) == 0) return 1;
            return 0;
        }
        case audioMasterGetTime:
        {
            TimeInfo& t = timeInfo;
            memset (&t, 0, sizeof t);
            const int num = shm->sigNum > 0 ? shm->sigNum : 4, den = shm->sigDen > 0 ? shm->sigDen : 4;
            const double beatsPerBar = num * 4.0 / (double) den;
            t.sampleRate = shm->sampleRate;
            t.samplePos = shm->samplePos;
            t.tempo = shm->tempo;
            t.ppqPos = shm->ppq;
            t.barStartPos = floor (shm->ppq / beatsPerBar) * beatsPerBar;
            t.timeSigNumerator = num; t.timeSigDenominator = den;
            t.nanoSeconds = (double) GetTickCount64() * 1.0e6;
            t.flags = (1 << 0) | (shm->playing ? (1 << 1) : 0) | (shm->looping ? (1 << 2) : 0) | (1 << 9) | (1 << 10) | (1 << 11) | (1 << 13);
            return (intptr_t) &t;
        }
        case audioMasterAutomate: case audioMasterBeginEdit: case audioMasterEndEdit: case audioMasterSizeWindow:
            pushCb (op, index, (int64_t) value, opt);
            return 1;
        default: return 0;
    }
}

static bool isStringOp (int32_t op)
{
    return op == effGetProgramName || op == effGetParamLabel || op == effGetParamDisplay || op == effGetParamName
        || op == effGetProgramNameIndexed || op == effGetEffectName || op == effGetVendorString || op == effGetProductString || op == effCanDo;
}

static void doControl()
{
    const int32_t op = shm->op, index = shm->index;
    const int64_t value = shm->value;
    int64_t result = 0;
    shm->dataSize = 0;
    if (fx != nullptr)
    {
        if (op == opSetParam) fx->setParameter (fx, index, shm->opt);
        else if (op == opGetParam) { const float f = fx->getParameter (fx, index); int32_t bits; memcpy (&bits, &f, 4); result = bits; }
        else if (isStringOp (op))
        {
            shm->data[511] = 0;
            result = (int64_t) fx->dispatcher (fx, op, index, (intptr_t) value, shm->data, shm->opt);
            shm->data[511] = 0;
        }
        else if (op == effEditGetRect)
        {
            void* rp = nullptr;
            result = (int64_t) fx->dispatcher (fx, op, index, 0, &rp, 0.0f);
            if (rp != nullptr) { memcpy (shm->data, rp, 8); shm->dataSize = 8; }
        }
        else if (op == effEditOpen)
            result = (int64_t) fx->dispatcher (fx, op, index, 0, (void*) (intptr_t) (int32_t) value, 0.0f);
        else if (op == effGetChunk)
        {
            void* p = nullptr;
            result = (int64_t) fx->dispatcher (fx, op, index, 0, &p, 0.0f);
            if (p != nullptr && result > 0 && result <= kCtlData) { memcpy (shm->data, p, (size_t) result); shm->dataSize = (int32_t) result; }
            else result = 0;
        }
        else if (op == effSetChunk)
            result = (int64_t) fx->dispatcher (fx, op, index, (intptr_t) value, shm->data, 0.0f);
        else
            result = (int64_t) fx->dispatcher (fx, op, index, (intptr_t) value, nullptr, shm->opt);
        publishInfo();
    }
    shm->result = result;
    if (op == effClose) { fx = nullptr; running = false; }
}

static DWORD WINAPI audioThread (LPVOID)
{
    SetThreadPriority (GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    static Events ev;
    static MidiEvent me[kMaxMidi];
    while (running)
    {
        if (WaitForSingleObject (evProcGo, 500) != WAIT_OBJECT_0) continue;
        if (fx != nullptr && fx->processReplacing != nullptr)
        {
            const int n = shm->frames;
            float* ins[kMaxCh]; float* outs[kMaxCh];
            for (int c = 0; c < kMaxCh; ++c) { ins[c] = shm->in[c]; outs[c] = shm->out[c]; }
            const int nm = shm->numMidi < kMaxMidi ? shm->numMidi : kMaxMidi;
            for (int i = 0; i < nm; ++i)
            {
                MidiEvent& e = me[i];
                memset (&e, 0, sizeof e);
                e.type = 1; e.byteSize = (int32_t) sizeof (MidiEvent); e.deltaFrames = shm->midi[i].delta;
                for (int k = 0; k < 3; ++k) e.midiData[k] = (char) shm->midi[i].d[k];
                ev.events[i] = &e;
            }
            ev.numEvents = nm; ev.reserved = 0;
            if (nm > 0) fx->dispatcher (fx, effProcessEvents, 0, 0, &ev, 0.0f);
            fx->processReplacing (fx, ins, outs, n);
        }
        SetEvent (evProcDone);
    }
    return 0;
}

static HANDLE openEvent (const char* tag, const char* name)
{
    char buf[128];
    sprintf_s (buf, "Local\\mtrk_%s_%s", tag, name);
    return OpenEventA (EVENT_ALL_ACCESS, FALSE, buf);
}

int WINAPI WinMain (HINSTANCE, HINSTANCE, LPSTR, int)
{
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW (GetCommandLineW(), &argc);
    if (argv == nullptr || argc < 4) return 2;
    char tag[64] = {};
    WideCharToMultiByte (CP_ACP, 0, argv[2], -1, tag, 63, nullptr, nullptr);
    const DWORD parentPid = (DWORD) _wtoi (argv[3]);
    mainThread = GetCurrentThreadId();
    InitializeCriticalSection (&ringLock);
    SetProcessDPIAware();

    char name[128];
    sprintf_s (name, "Local\\mtrk_%s_shm", tag);
    HANDLE map = OpenFileMappingA (FILE_MAP_ALL_ACCESS, FALSE, name);
    if (map == nullptr) return 3;
    shm = (Shm*) MapViewOfFile (map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof (Shm));
    evCtlGo = openEvent (tag, "ctlGo"); evCtlDone = openEvent (tag, "ctlDone");
    evProcGo = openEvent (tag, "procGo"); evProcDone = openEvent (tag, "procDone");
    if (shm == nullptr || ! evCtlGo || ! evCtlDone || ! evProcGo || ! evProcDone) return 3;
    HANDLE parent = OpenProcess (SYNCHRONIZE, FALSE, parentPid);

    auto fail = [] (const char* msg) { strncpy_s (shm->errorText, msg, _TRUNCATE); shm->ready = 2; };

    {
        wchar_t dir[MAX_PATH];
        wcsncpy_s (dir, argv[1], _TRUNCATE);
        wchar_t* slash = wcsrchr (dir, L'\\');
        if (slash != nullptr) { *slash = 0; SetDllDirectoryW (dir); }
    }
    HMODULE lib = LoadLibraryW (argv[1]);
    SetDllDirectoryW (nullptr);
    if (lib == nullptr) { char m[96]; sprintf_s (m, "Could not load the 32-bit DLL (error %lu)", GetLastError()); fail (m); return 4; }
    typedef AEffect* (__cdecl* Entry) (HostCallback);
    Entry entry = (Entry) GetProcAddress (lib, "VSTPluginMain");
    if (entry == nullptr) entry = (Entry) GetProcAddress (lib, "main");
    if (entry == nullptr) { fail ("Not a VST2 plug-in (no VSTPluginMain)"); return 4; }
    fx = entry (hostCb);
    if (fx == nullptr || fx->magic != 0x56737450) { fail ("The plug-in did not create an effect"); return 4; }
    if ((fx->flags & 16) == 0 || fx->processReplacing == nullptr) { fail ("Old plug-in without processReplacing"); return 4; }
    publishInfo();
    shm->ready = 1;

    HANDLE at = CreateThread (nullptr, 0, audioThread, nullptr, 0, nullptr);
    bool editorOpen = false;
    HANDLE waits[2] = { evCtlGo, parent };
    const DWORD nWaits = parent != nullptr ? 2 : 1;
    while (running)
    {
        const DWORD r = MsgWaitForMultipleObjects (nWaits, waits, FALSE, editorOpen ? 30 : 250, QS_ALLINPUT);
        if (r == WAIT_OBJECT_0)
        {
            if (shm->quit) break;
            const int op = shm->op;
            doControl();
            if (op == effEditOpen) editorOpen = true;
            if (op == effEditClose) editorOpen = false;
            SetEvent (evCtlDone);
        }
        else if (r == WAIT_OBJECT_0 + 1 && nWaits == 2) break;     // the host is gone
        MSG msg;
        while (PeekMessage (&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage (&msg); DispatchMessage (&msg); }
        if (editorOpen && fx != nullptr) fx->dispatcher (fx, effEditIdle, 0, 0, nullptr, 0.0f);
        if (shm->quit) break;
    }
    running = false;
    WaitForSingleObject (at, 500);
    ExitProcess (0);
}
