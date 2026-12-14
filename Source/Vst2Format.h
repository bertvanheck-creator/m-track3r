#pragma once
// Minimal VST 2.4 plug-in host. JUCE 8's own VST2 support needs Steinberg's VST2 SDK headers (no longer distributed),
// so this talks to the plug-in DLLs through the documented binary interface (AEffect + dispatcher opcodes) directly.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "Transport.h"
#include "BridgeProto.h"
#include <atomic>
#include <cstdint>
#include <set>

#if JUCE_WINDOWS
 #include <windows.h>
#endif

namespace tk::vst2
{
inline std::atomic<double>& hostTempoRef() { return hostTransport.bpm; }

struct AEffect;
using HostCallback = intptr_t (__cdecl*) (AEffect*, int32_t opcode, int32_t index, intptr_t value, void* ptr, float opt);
using Dispatcher = intptr_t (__cdecl*) (AEffect*, int32_t opcode, int32_t index, intptr_t value, void* ptr, float opt);
using ProcessFn = void (__cdecl*) (AEffect*, float** in, float** out, int32_t frames);
using SetParamFn = void (__cdecl*) (AEffect*, int32_t index, float value);
using GetParamFn = float (__cdecl*) (AEffect*, int32_t index);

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

struct ERect { int16_t top, left, bottom, right; };

struct MidiEvent
{
    int32_t type, byteSize, deltaFrames, flags, noteLength, noteOffset;
    char midiData[4];
    char detune, noteOffVelocity, reserved1, reserved2;
};

struct Events
{
    int32_t numEvents;
    intptr_t reserved;
    void* events[1024];
};

struct TimeInfo
{
    double samplePos, sampleRate, nanoSeconds, ppqPos, tempo, barStartPos, cycleStartPos, cycleEndPos;
    int32_t timeSigNumerator, timeSigDenominator, smpteOffset, smpteFrameRate, samplesToNextClock, flags;
};

// dispatcher opcodes
enum : int32_t
{
    effOpen = 0, effClose = 1, effSetProgram = 2, effGetProgram = 3, effGetProgramName = 5, effGetParamLabel = 6,
    effGetParamDisplay = 7, effGetParamName = 8, effSetSampleRate = 10, effSetBlockSize = 11, effMainsChanged = 12,
    effEditGetRect = 13, effEditOpen = 14, effEditClose = 15, effEditIdle = 19, effGetChunk = 23, effSetChunk = 24,
    effProcessEvents = 25, effGetProgramNameIndexed = 29, effGetPlugCategory = 35, effGetEffectName = 45,
    effGetVendorString = 47, effGetProductString = 48, effCanDo = 51, effGetTailSize = 52
};
enum : int32_t
{
    audioMasterAutomate = 0, audioMasterVersion = 1, audioMasterCurrentId = 2, audioMasterIdle = 3, audioMasterGetTime = 7,
    audioMasterProcessEvents = 8, audioMasterIOChanged = 13, audioMasterSizeWindow = 15, audioMasterGetSampleRate = 16,
    audioMasterGetBlockSize = 17, audioMasterGetCurrentProcessLevel = 23, audioMasterGetVendorString = 32,
    audioMasterGetProductString = 33, audioMasterGetVendorVersion = 34, audioMasterCanDo = 37, audioMasterGetLanguage = 38,
    audioMasterUpdateDisplay = 42, audioMasterBeginEdit = 43, audioMasterEndEdit = 44
};
enum : int32_t { flagHasEditor = 1, flagCanReplacing = 16, flagProgramChunks = 32, flagIsSynth = 256 };


#if JUCE_WINDOWS
//==============================================================================
// 32-bit plug-ins cannot be loaded into this 64-bit program. They run in M-Track3r-Bridge32.exe (a small 32-bit helper next to the
// program); audio, MIDI and all plug-in calls travel through shared memory + events (see BridgeProto.h). The shadow AEffect makes the
// plug-in look like a normal local one to the rest of this file.
// Reads the export table of a DLL straight from the file (nothing is loaded or run). Returns 64 or 32 (the DLL's bitness) when it exports
// VSTPluginMain or main, else 0.
inline int dllBits (const juce::File& f, const juce::StringArray& entries);
inline int vstDllBits (const juce::File& f) { return f.hasFileExtension ("dll") ? dllBits (f, { "VSTPluginMain", "main" }) : 0; }
inline int dllBits (const juce::File& f, const juce::StringArray& entries)   // (entries: one of these functions has to be in it)
{
    if (f.isDirectory()) return 0;
    juce::FileInputStream in (f);
    if (! in.openedOk() || in.getTotalLength() < 512) return 0;
    auto u16 = [&] (juce::int64 at) { in.setPosition (at); return (juce::uint32) (juce::uint16) in.readShort(); };
    auto u32 = [&] (juce::int64 at) { in.setPosition (at); return (juce::uint32) in.readInt(); };
    if (u16 (0) != 0x5a4d) return 0;
    const juce::int64 pe = u32 (0x3c);
    if (pe <= 0 || pe > in.getTotalLength() - 256 || u32 (pe) != 0x00004550) return 0;
    const auto machine = u16 (pe + 4);
    const int nSec = (int) u16 (pe + 6), optSize = (int) u16 (pe + 20);
    const auto magic = u16 (pe + 24);
    const bool is64 = magic == 0x20b;
    if (magic != 0x20b && magic != 0x10b) return 0;
    if (is64 && machine != 0x8664 && machine != 0xaa64) return 0;
    if (! is64 && machine != 0x14c) return 0;
    const juce::uint32 expRva = u32 (pe + 24 + (is64 ? 112 : 96));
    if (expRva == 0 || nSec <= 0 || nSec > 96) return 0;
    const juce::int64 secs = pe + 24 + optSize;
    auto toFile = [&] (juce::uint32 rva) -> juce::int64
    {
        for (int i = 0; i < nSec; ++i)
        {
            const auto at = secs + i * 40;
            const auto vsz = u32 (at + 8), va = u32 (at + 12), rawSz = u32 (at + 16), raw = u32 (at + 20);
            if (rva >= va && rva < va + juce::jmax (vsz, rawSz)) return (juce::int64) raw + (rva - va);
        }
        return -1;
    };
    const auto exp = toFile (expRva);
    if (exp < 0) return 0;
    const auto nNames = u32 (exp + 24);
    const auto namesRva = u32 (exp + 32);
    const auto names = toFile (namesRva);
    if (names < 0 || nNames == 0 || nNames > 100000) return 0;
    for (juce::uint32 i = 0; i < nNames; ++i)
    {
        const auto nm = toFile (u32 (names + (juce::int64) i * 4));
        if (nm < 0) continue;
        in.setPosition (nm);
        char buf[24] = {};
        in.read (buf, 23);
        const juce::String s (buf);
        if (entries.contains (s)) return is64 ? 64 : 32;
    }
    return 0;
}

class RemoteBridge
{
public:
    AEffect shadow {};

    ~RemoteBridge() { stop(); }

    static juce::File bridgeExe() { return juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile ("M-Track3r-Bridge32.exe"); }

    bool start (const juce::File& dll, HostCallback cb, juce::String& err)
    {
        hostCb = cb;
        const auto exe = bridgeExe();
        if (! exe.existsAsFile()) { err = "M-Track3r-Bridge32.exe is missing (it is needed for 32-bit plug-ins)"; return false; }
        static std::atomic<int> counter { 0 };
        tag = juce::String::toHexString ((int) GetCurrentProcessId()) + "_" + juce::String (counter++) + "_" + juce::String::toHexString ((int) juce::Time::getMillisecondCounter());
        auto nm = [this] (const char* s) { return (juce::String ("Local\\mtrk_") + tag + "_" + s); };
        map = CreateFileMappingW (INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, (DWORD) sizeof (bridgeproto::Shm), nm ("shm").toWideCharPointer());
        if (map == nullptr) { err = "Could not create shared memory"; return false; }
        shm = (bridgeproto::Shm*) MapViewOfFile (map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof (bridgeproto::Shm));
        evCtlGo = CreateEventW (nullptr, FALSE, FALSE, nm ("ctlGo").toWideCharPointer()); evCtlDone = CreateEventW (nullptr, FALSE, FALSE, nm ("ctlDone").toWideCharPointer());
        evProcGo = CreateEventW (nullptr, FALSE, FALSE, nm ("procGo").toWideCharPointer()); evProcDone = CreateEventW (nullptr, FALSE, FALSE, nm ("procDone").toWideCharPointer());
        if (shm == nullptr || ! evCtlGo || ! evCtlDone || ! evProcGo || ! evProcDone) { err = "Could not create the bridge objects"; stop(); return false; }

        juce::String cmd = "\"" + exe.getFullPathName() + "\" \"" + dll.getFullPathName() + "\" " + tag + " " + juce::String ((int) GetCurrentProcessId());
        STARTUPINFOW si {}; si.cb = sizeof si;
        PROCESS_INFORMATION pi {};
        juce::Array<wchar_t> buf; buf.addArray (cmd.toWideCharPointer(), cmd.length()); buf.add (0);
        if (! CreateProcessW (nullptr, buf.getRawDataPointer(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, exe.getParentDirectory().getFullPathName().toWideCharPointer(), &si, &pi))
        { err = "Could not start M-Track3r-Bridge32.exe"; stop(); return false; }
        CloseHandle (pi.hThread);
        proc = pi.hProcess;

        const auto t0 = juce::Time::getMillisecondCounter();
        for (;;)
        {
            if (shm->ready == 1) break;
            if (shm->ready == 2) { err = juce::String (shm->errorText); stop(); return false; }
            if (WaitForSingleObject (proc, 0) == WAIT_OBJECT_0) { err = "The 32-bit bridge program stopped while loading the plug-in"; stop(); return false; }
            if (juce::Time::getMillisecondCounter() - t0 > 20000) { err = "Loading the 32-bit plug-in took too long"; stop(); return false; }
            juce::Thread::sleep (4);
        }
        shadow.magic = 0x56737450;
        shadow.dispatcher = &tDispatch; shadow.processReplacing = &tProcess; shadow.setParameter = &tSet; shadow.getParameter = &tGet;
        shadow.object = this;
        refreshInfo();
        return true;
    }

    void stop()
    {
        if (shm != nullptr && proc != nullptr)
        {
            shm->quit = 1;
            SetEvent (evCtlGo);
            if (WaitForSingleObject (proc, 1500) != WAIT_OBJECT_0) TerminateProcess (proc, 0);
        }
        dead = true;
        for (auto* h : { &proc, &evCtlGo, &evCtlDone, &evProcGo, &evProcDone, &map }) if (*h != nullptr) { CloseHandle (*h); *h = nullptr; }
        if (shm != nullptr) { UnmapViewOfFile (shm); shm = nullptr; }
    }

private:
    bool waitFor (HANDLE ev, DWORD ms, bool pump)
    {
        HANDLE h[2] = { ev, proc };
        const auto end = GetTickCount64() + ms;
        for (;;)
        {
            const auto now = GetTickCount64();
            if (now >= end) return false;
            const DWORD left = (DWORD) (end - now);
            // the message thread keeps answering sent messages (the plug-in's window is a child of ours), otherwise both sides would wait for each other
            const DWORD r = pump ? MsgWaitForMultipleObjects (2, h, FALSE, left, QS_SENDMESSAGE) : WaitForMultipleObjects (2, h, FALSE, left);
            if (r == WAIT_OBJECT_0) return true;
            if (r == WAIT_OBJECT_0 + 1) { dead = true; return false; }
            if (r == WAIT_OBJECT_0 + 2) { MSG m; PeekMessage (&m, nullptr, 0, 0, PM_NOREMOVE); continue; }
            return false;
        }
    }

    void refreshInfo()
    {
        shadow.numParams = shm->numParams; shadow.numPrograms = shm->numPrograms; shadow.numInputs = shm->numInputs; shadow.numOutputs = shm->numOutputs;
        shadow.flags = shm->flags; shadow.initialDelay = shm->initialDelay; shadow.uniqueID = shm->uniqueID; shadow.version = shm->version;
    }

    void drainCallbacks()
    {
        const juce::SpinLock::ScopedTryLockType tl (drainLock);
        if (! tl.isLocked() || hostCb == nullptr) return;
        while (shm->ringR != shm->ringW)
        {
            const auto c = shm->ring[shm->ringR % bridgeproto::kRing];
            shm->ringR = shm->ringR + 1;
            hostCb (&shadow, c.op, c.index, (intptr_t) c.value, nullptr, c.opt);
        }
    }

    static bool isStringOp (int32_t op)
    {
        return op == effGetProgramName || op == effGetParamLabel || op == effGetParamDisplay || op == effGetParamName
            || op == effGetProgramNameIndexed || op == effGetEffectName || op == effGetVendorString || op == effGetProductString || op == effCanDo;
    }

    intptr_t dispatch (int32_t op, int32_t index, intptr_t value, void* ptr, float opt)
    {
        if (op == effEditIdle) { if (! dead) drainCallbacks(); return 0; }
        if (op == effProcessEvents)
        {
            if (auto* ev = (Events*) ptr)
            {
                pendingMidi = 0;
                for (int i = 0; i < ev->numEvents && pendingMidi < bridgeproto::kMaxMidi; ++i)
                {
                    auto* e = (MidiEvent*) ev->events[i];
                    if (e == nullptr) continue;
                    auto& m = midiQueue[pendingMidi++];
                    m.delta = e->deltaFrames;
                    for (int k = 0; k < 4; ++k) m.d[k] = (uint8_t) e->midiData[k];
                }
            }
            return 1;
        }
        if (dead) return 0;
        const juce::ScopedLock sl (ctlLock);
        if (op == effSetSampleRate) shm->sampleRate = opt;
        if (op == effSetBlockSize) shm->blockSize = (int32_t) value;
        shm->op = op; shm->index = index; shm->value = (int64_t) value; shm->opt = opt; shm->dataSize = 0;
        const bool str = isStringOp (op);
        if (str)
        {
            memset (shm->data, 0, 512);
            if (op == effCanDo && ptr != nullptr) strncpy (shm->data, (const char*) ptr, 255);
        }
        if (op == effSetChunk && ptr != nullptr) memcpy (shm->data, ptr, (size_t) juce::jlimit<intptr_t> (0, bridgeproto::kCtlData, value));
        if (op == effEditOpen) shm->value = (int64_t) (intptr_t) ptr;
        SetEvent (evCtlGo);
        if (! waitFor (evCtlDone, 20000, true)) { dead = true; return 0; }
        const auto result = (intptr_t) shm->result;
        if (str && op != effCanDo && ptr != nullptr) { shm->data[255] = 0; strncpy ((char*) ptr, shm->data, 255); ((char*) ptr)[255] = 0; }
        else if (op == effEditGetRect && ptr != nullptr)
        {
            if (shm->dataSize == 8) { memcpy (&rect, shm->data, 8); *(ERect**) ptr = &rect; } else *(ERect**) ptr = nullptr;
        }
        else if (op == effGetChunk && ptr != nullptr)
        {
            if (result > 0 && shm->dataSize == (int32_t) result) { chunk.setSize ((size_t) result); chunk.copyFrom (shm->data, 0, (size_t) result); *(void**) ptr = chunk.getData(); }
            else *(void**) ptr = nullptr;
        }
        if (op == effClose) dead = true;
        refreshInfo();
        return result;
    }

    void process (float** in, float** out, int32_t frames)
    {
        const int nIn = juce::jmin (shadow.numInputs, bridgeproto::kMaxCh), nOut = juce::jmin (shadow.numOutputs, bridgeproto::kMaxCh);
        auto silence = [&] (int from) { for (int c = 0; c < shadow.numOutputs; ++c) if (out[c] != nullptr) juce::FloatVectorOperations::clear (out[c] + from, frames - from); };
        if (dead) { silence (0); return; }
        shm->samplePos = (double) hostTransport.samples.load();
        shm->tempo = hostTransport.bpm.load();
        shm->ppq = hostTransport.ppq.load();
        shm->sigNum = hostTransport.sigNum.load(); shm->sigDen = hostTransport.sigDen.load();
        shm->playing = hostTransport.playing.load() ? 1 : 0; shm->looping = hostTransport.looping.load() ? 1 : 0;
        int off = 0;
        while (off < frames)
        {
            const int n = juce::jmin (bridgeproto::kMaxBlock, frames - off);
            for (int c = 0; c < nIn; ++c) if (in[c] != nullptr) memcpy (shm->in[c], in[c] + off, (size_t) n * 4);
            shm->numMidi = off == 0 ? pendingMidi : 0;
            if (off == 0 && pendingMidi > 0) memcpy (shm->midi, midiQueue, sizeof (bridgeproto::MidiEv) * (size_t) pendingMidi);
            shm->frames = n;
            SetEvent (evProcGo);
            if (! waitFor (evProcDone, 300, false))
            {
                if (++timeouts > 4) dead = true;
                silence (off);
                pendingMidi = 0;
                return;
            }
            timeouts = 0;
            for (int c = 0; c < nOut; ++c) if (out[c] != nullptr) memcpy (out[c] + off, shm->out[c], (size_t) n * 4);
            off += n;
        }
        pendingMidi = 0;
    }

    static intptr_t __cdecl tDispatch (AEffect* e, int32_t op, int32_t index, intptr_t value, void* ptr, float opt) { return ((RemoteBridge*) e->object)->dispatch (op, index, value, ptr, opt); }
    static void __cdecl tProcess (AEffect* e, float** in, float** out, int32_t frames) { ((RemoteBridge*) e->object)->process (in, out, frames); }
    static void __cdecl tSet (AEffect* e, int32_t index, float v) { ((RemoteBridge*) e->object)->dispatch (bridgeproto::opSetParam, index, 0, nullptr, v); }
    static float __cdecl tGet (AEffect* e, int32_t index)
    {
        const auto bits = (int32_t) ((RemoteBridge*) e->object)->dispatch (bridgeproto::opGetParam, index, 0, nullptr, 0.0f);
        float f; memcpy (&f, &bits, 4); return f;
    }

    HostCallback hostCb = nullptr;
    juce::String tag;
    HANDLE map = nullptr, proc = nullptr, evCtlGo = nullptr, evCtlDone = nullptr, evProcGo = nullptr, evProcDone = nullptr;
    bridgeproto::Shm* shm = nullptr;
    juce::CriticalSection ctlLock;
    juce::SpinLock drainLock;
    std::atomic<bool> dead { false };
    int timeouts = 0, pendingMidi = 0;
    bridgeproto::MidiEv midiQueue[bridgeproto::kMaxMidi] {};
    ERect rect {};
    juce::MemoryBlock chunk;
};
#endif

//==============================================================================
// One loaded DLL + its AEffect.
class Module
{
public:
    ~Module() { close(); }

    // Loads the DLL and creates the effect. `owner` receives host callbacks (may be null while scanning).
    bool open (const juce::File& file, HostCallback cb, juce::String& error)
    {
#if JUCE_WINDOWS
        if (vstDllBits (file) == 32 && sizeof (void*) == 8)
        {
            remote = std::make_unique<RemoteBridge>();
            if (! remote->start (file, cb, error)) { remote.reset(); return false; }
            fx = &remote->shadow;
            return true;
        }
        const auto dir = file.getParentDirectory().getFullPathName();
        SetDllDirectoryW (dir.toWideCharPointer());          // plug-ins often load sibling DLLs
        lib = LoadLibraryW (file.getFullPathName().toWideCharPointer());
        SetDllDirectoryW (nullptr);
        if (lib == nullptr)
        {
            error = "Could not load the DLL (error " + juce::String ((int) GetLastError()) + ")";
            return false;
        }
        using Entry = AEffect* (__cdecl*) (HostCallback);
        auto entry = (Entry) GetProcAddress (lib, "VSTPluginMain");
        if (entry == nullptr) entry = (Entry) GetProcAddress (lib, "main");
        if (entry == nullptr) { error = "Not a VST2 plug-in (no VSTPluginMain)"; close(); return false; }
        fx = entry (cb);
        if (fx == nullptr || fx->magic != 0x56737450 /* 'VstP' */) { error = "The plug-in did not create an effect"; fx = nullptr; close(); return false; }
        if ((fx->flags & flagCanReplacing) == 0 || fx->processReplacing == nullptr) { error = "Old plug-in without processReplacing"; call (effClose); fx = nullptr; close(); return false; }
        return true;
#else
        juce::ignoreUnused (file, cb);
        error = "VST2 hosting is only implemented on Windows";
        return false;
#endif
    }

    intptr_t call (int32_t op, int32_t index = 0, intptr_t value = 0, void* ptr = nullptr, float opt = 0.0f) const
    {
        return fx != nullptr ? fx->dispatcher (fx, op, index, value, ptr, opt) : 0;
    }

    void close()
    {
#if JUCE_WINDOWS
        remote.reset();
        if (lib != nullptr) { FreeLibrary (lib); lib = nullptr; }
#endif
        fx = nullptr;
    }

    AEffect* fx = nullptr;
    bool isBridged() const
    {
#if JUCE_WINDOWS
        return remote != nullptr;
#else
        return false;
#endif
    }

private:
#if JUCE_WINDOWS
    std::unique_ptr<RemoteBridge> remote;
    HMODULE lib = nullptr;
#else
    void* lib = nullptr;
#endif
};

inline juce::String queryString (const Module& m, int32_t op, int32_t index = 0)
{
    char buf[512] = {};
    m.call (op, index, 0, buf);
    buf[511] = 0;
    return juce::String::fromUTF8 (buf).trim();
}

//==============================================================================
class Instance;

class Param : public juce::AudioProcessorParameter
{
public:
    Param (Instance& o, int i) : owner (o), index (i) {}
    float getValue() const override;
    void setValue (float v) override;
    float getDefaultValue() const override { return 0.0f; }
    juce::String getName (int maxLen) const override;
    juce::String getLabel() const override;
    juce::String getText (float, int maxLen) const override;
    float getValueForText (const juce::String& s) const override { return s.getFloatValue(); }
    bool isAutomatable() const override { return true; }
    int getNumSteps() const override { return 0x7fffffff; }

private:
    Instance& owner;
    int index;
};

class Instance : public juce::AudioPluginInstance
{
public:
    Instance (std::unique_ptr<Module> m, const juce::PluginDescription& d)
        : juce::AudioPluginInstance (busesFor (*m)), mod (std::move (m)), desc (d)
    {
        mod->fx->resvd2 = (intptr_t) this;
        { const juce::ScopedLock rl (liveLock()); live().insert (this); }
        mod->call (effOpen);
        isSynth = (mod->fx->flags & flagIsSynth) != 0;
        displayName = queryString (*mod, effGetEffectName);
        if (displayName.isEmpty()) displayName = desc.name;
        char can[] = "receiveVstMidiEvent";
        takesMidi = isSynth || mod->call (effCanDo, 0, 0, can) > 0;
        const int n = juce::jmin (mod->fx->numParams, 4096);
        for (int i = 0; i < n; ++i) juce::AudioProcessor::addParameter (new Param (*this, i));
    }

    ~Instance() override
    {
        { const juce::ScopedLock rl (liveLock()); live().erase (this); }
        const juce::ScopedLock sl (getCallbackLock());
        if (mod->fx != nullptr)
        {
            if (active) mod->call (effMainsChanged, 0, 0);
            mod->call (effClose);
        }
        mod->fx = nullptr;
    }

    // Instances that may receive host callbacks (a plug-in can call back before its resvd2 is set up).
    static juce::CriticalSection& liveLock() { static juce::CriticalSection c; return c; }
    static std::set<Instance*>& live() { static std::set<Instance*> s; return s; }
    static Instance* lookup (Instance* p)
    {
        const juce::ScopedLock rl (liveLock());
        return live().count (p) != 0 ? p : nullptr;
    }

    static intptr_t __cdecl hostCallback (AEffect* e, int32_t op, int32_t index, intptr_t value, void* ptr, float opt)
    {
        auto* self = e != nullptr ? lookup ((Instance*) e->resvd2) : nullptr;
        switch (op)
        {
            case audioMasterVersion: return 2400;
            case audioMasterCurrentId: return 0;
            case audioMasterIdle: case audioMasterUpdateDisplay: return 0;
            case audioMasterIOChanged: case audioMasterProcessEvents: return 1;
            case audioMasterGetVendorString: if (ptr) juce::String ("Tracker").copyToUTF8 ((char*) ptr, 63); return 1;
            case audioMasterGetProductString: if (ptr) juce::String ("M-Track3r").copyToUTF8 ((char*) ptr, 63); return 1;
            case audioMasterGetVendorVersion: return 1000;
            case audioMasterGetLanguage: return 1;
            case audioMasterGetCurrentProcessLevel: return juce::MessageManager::getInstance()->isThisTheMessageThread() ? 1 : 2;
            case audioMasterGetSampleRate: return self ? (intptr_t) self->sampleRate : 44100;
            case audioMasterGetBlockSize: return self ? self->blockSize : 512;
            case audioMasterCanDo:
            {
                const juce::String what ((const char*) ptr);
                static const char* yes[] = { "sendVstEvents", "sendVstMidiEvent", "receiveVstTimeInfo", "sizeWindow", "startStopProcess" };
                for (auto* y : yes) if (what == y) return 1;
                return 0;
            }
            case audioMasterGetTime:
            {
                if (self == nullptr) return 0;
                hostTimeQueries.fetch_add (1);
                auto& t = self->timeInfo;
                t = {};
                t.sampleRate = self->sampleRate;
                const double ppq = hostTransport.ppq.load();
                const int num = hostTransport.sigNum.load(), den = hostTransport.sigDen.load();
                const double beatsPerBar = num * 4.0 / (double) juce::jmax (1, den);
                t.samplePos = (double) hostTransport.samples.load();
                t.tempo = hostTransport.bpm.load();
                t.ppqPos = ppq;
                t.barStartPos = std::floor (ppq / beatsPerBar) * beatsPerBar;
                t.timeSigNumerator = num;
                t.timeSigDenominator = den;
                t.nanoSeconds = (double) juce::Time::getHighResolutionTicks() * 1.0e9 / (double) juce::Time::getHighResolutionTicksPerSecond();
                // transport changed, playing, ppq / tempo / bars / time signature valid
                t.flags = (1 << 0) | (hostTransport.playing.load() ? (1 << 1) : 0) | (hostTransport.looping.load() ? (1 << 2) : 0)
                          | (1 << 9) | (1 << 10) | (1 << 11) | (1 << 13);
                return (intptr_t) &t;
            }
            case audioMasterAutomate:
                if (self != nullptr && index >= 0 && index < self->getParameters().size())
                    self->getParameters()[index]->sendValueChangedMessageToListeners (opt);
                return 1;
            case audioMasterBeginEdit: case audioMasterEndEdit:
                if (self != nullptr && index >= 0 && index < self->getParameters().size())
                {
                    auto* p = self->getParameters()[index];
                    const bool begin = op == audioMasterBeginEdit;
                    if (juce::MessageManager::getInstance()->isThisTheMessageThread()) { if (begin) p->beginChangeGesture(); else p->endChangeGesture(); }
                }
                return 1;
            case audioMasterSizeWindow:
                if (self != nullptr && self->onResizeRequest) self->onResizeRequest (index, (int) value);
                return 1;
            default: return 0;
        }
    }

    // --- AudioPluginInstance
    void fillInPluginDescription (juce::PluginDescription& d) const override { d = desc; }
    const juce::String getName() const override { return displayName; }
    double getTailLengthSeconds() const override { return 0.0; }
    bool acceptsMidi() const override { return takesMidi; }
    bool producesMidi() const override { return false; }

    void prepareToPlay (double sr, int bs) override
    {
        const juce::ScopedLock sl (getCallbackLock());
        sampleRate = sr;
        blockSize = juce::jmax (16, bs);
        if (active) mod->call (effMainsChanged, 0, 0);
        mod->call (effSetSampleRate, 0, 0, nullptr, (float) sr);
        mod->call (effSetBlockSize, 0, blockSize);
        mod->call (effMainsChanged, 0, 1);
        active = true;
        const int ins = juce::jmax (1, mod->fx->numInputs), outs = juce::jmax (1, mod->fx->numOutputs);
        inScratch.setSize (ins, blockSize, false, true, false);
        outScratch.setSize (outs, blockSize, false, true, false);
    }

    void releaseResources() override
    {
        const juce::ScopedLock sl (getCallbackLock());
        if (active) { mod->call (effMainsChanged, 0, 0); active = false; }
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        juce::ScopedNoDenormals nd;
        auto* fx = mod->fx;
        const int n = buffer.getNumSamples();
        if (fx == nullptr || ! active || n > blockSize || n <= 0) { buffer.clear(); midi.clear(); return; }

        // MIDI in
        int count = 0;
        for (const auto meta : midi)
        {
            const auto& m = meta.getMessage();
            if (count >= 1024 || m.getRawDataSize() > 3 || m.getRawDataSize() < 1) continue;
            auto& e = midiEvents[count];
            e = {};
            e.type = 1; // kVstMidiType
            e.byteSize = (int32_t) sizeof (MidiEvent);
            e.deltaFrames = juce::jlimit (0, n - 1, meta.samplePosition);
            for (int i = 0; i < m.getRawDataSize(); ++i) e.midiData[i] = (char) m.getRawData()[i];
            events.events[count++] = &e;
        }
        events.numEvents = count;
        events.reserved = 0;
        if (count > 0) mod->call (effProcessEvents, 0, 0, &events);
        midi.clear();

        // audio: inputs are copied so the plug-in may write outputs freely
        const int nIn = fx->numInputs, nOut = fx->numOutputs;
        float* ins[64] = {};
        float* outs[64] = {};
        for (int c = 0; c < juce::jmin (nIn, 64); ++c)
        {
            auto* dst = inScratch.getWritePointer (c);
            if (c < buffer.getNumChannels()) juce::FloatVectorOperations::copy (dst, buffer.getReadPointer (c), n);
            else if (c > 0) juce::FloatVectorOperations::copy (dst, buffer.getReadPointer (0), n);
            else juce::FloatVectorOperations::clear (dst, n);
            ins[c] = dst;
        }
        for (int c = 0; c < juce::jmin (nOut, 64); ++c)
        {
            auto* dst = c < buffer.getNumChannels() && c < nOut ? buffer.getWritePointer (c) : outScratch.getWritePointer (juce::jmin (c, outScratch.getNumChannels() - 1));
            juce::FloatVectorOperations::clear (dst, n);
            outs[c] = dst;
        }
        if (nIn > 0 || nOut > 0) fx->processReplacing (fx, ins, outs, n);
        if (nOut == 1 && buffer.getNumChannels() > 1) buffer.copyFrom (1, 0, buffer, 0, 0, n); // mono plug-in on a stereo bus
    }

    bool hasEditor() const override { return (mod->fx->flags & flagHasEditor) != 0; }
    juce::AudioProcessorEditor* createEditor() override;

    // --- programs
    int getNumPrograms() override { return juce::jmax (1, mod->fx->numPrograms); }
    int getCurrentProgram() override { return (int) mod->call (effGetProgram); }
    void setCurrentProgram (int i) override { mod->call (effSetProgram, 0, i); }
    const juce::String getProgramName (int i) override
    {
        char buf[256] = {};
        if (mod->call (effGetProgramNameIndexed, i, 0, buf) == 0 && i == getCurrentProgram()) mod->call (effGetProgramName, 0, 0, buf);
        buf[255] = 0;
        return juce::String::fromUTF8 (buf);
    }
    void changeProgramName (int, const juce::String&) override {}

    // --- state: a chunk when the plug-in has one, else the parameter values
    void getStateInformation (juce::MemoryBlock& dest) override
    {
        const juce::ScopedLock sl (getCallbackLock());
        auto* fx = mod->fx;
        if (fx == nullptr) return;
        juce::MemoryOutputStream out (dest, false);
        if (fx->flags & flagProgramChunks)
        {
            void* data = nullptr;
            const auto size = mod->call (effGetChunk, 0, 0, &data);
            if (data != nullptr && size > 0)
            {
                out.writeByte (1);
                out.write (data, (size_t) size);
                return;
            }
        }
        out.writeByte (2);
        out.writeInt (fx->numParams);
        for (int i = 0; i < fx->numParams; ++i) out.writeFloat (fx->getParameter (fx, i));
    }

    void setStateInformation (const void* data, int size) override
    {
        if (size < 1) return;
        const juce::ScopedLock sl (getCallbackLock());
        auto* fx = mod->fx;
        if (fx == nullptr) return;
        const auto* p = (const juce::uint8*) data;
        if (p[0] == 1 && (fx->flags & flagProgramChunks))
            mod->call (effSetChunk, 0, size - 1, (void*) (p + 1));
        else if (p[0] == 3 && (fx->flags & flagProgramChunks))
            mod->call (effSetChunk, 1, size - 1, (void*) (p + 1));    // a program chunk, as MadTracker saves it in its songs (see Import.cpp)
        else if (p[0] == 2 && size >= 5)
        {
            juce::MemoryInputStream in (p + 1, (size_t) size - 1, false);
            const int n = in.readInt();
            for (int i = 0; i < juce::jmin (n, fx->numParams) && ! in.isExhausted(); ++i) fx->setParameter (fx, i, in.readFloat());
        }
    }

    Module& module() { return *mod; }
    std::function<void (int, int)> onResizeRequest;

private:
    friend class Param;

    static BusesProperties busesFor (const Module& m)
    {
        BusesProperties b;
        auto set = [] (int n) { return n <= 1 ? juce::AudioChannelSet::mono() : n == 2 ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::discreteChannels (n); };
        if (m.fx->numInputs > 0) b = b.withInput ("Input", set (m.fx->numInputs), true);
        if (m.fx->numOutputs > 0) b = b.withOutput ("Output", set (m.fx->numOutputs), true);
        return b;
    }

    std::unique_ptr<Module> mod;
    juce::PluginDescription desc;
    juce::String displayName;
    bool isSynth = false, takesMidi = false, active = false;
    double sampleRate = 44100.0;
    int blockSize = 512;
    TimeInfo timeInfo {};
    Events events {};
    MidiEvent midiEvents[1024] {};
    juce::AudioBuffer<float> inScratch, outScratch;
};

inline float Param::getValue() const { auto* fx = owner.mod->fx; return fx ? juce::jlimit (0.0f, 1.0f, fx->getParameter (fx, index)) : 0.0f; }
inline void Param::setValue (float v) { if (auto* fx = owner.mod->fx) fx->setParameter (fx, index, v); }
inline juce::String Param::getName (int maxLen) const
{
    auto s = queryString (*owner.mod, effGetParamName, index);
    if (s.isEmpty()) s = "Param " + juce::String (index + 1);
    return maxLen > 0 ? s.substring (0, maxLen) : s;
}
inline juce::String Param::getLabel() const { return queryString (*owner.mod, effGetParamLabel, index); }
inline juce::String Param::getText (float, int maxLen) const
{
    auto s = (queryString (*owner.mod, effGetParamDisplay, index) + " " + getLabel()).trim();
    return maxLen > 0 ? s.substring (0, maxLen) : s;
}

//==============================================================================
// The plug-in's own window content: a native child window the plug-in draws into.
#if JUCE_WINDOWS
class Editor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Editor (Instance& i) : juce::AudioProcessorEditor (i), inst (i)
    {
        ERect* r = nullptr;
        inst.module().call (effEditGetRect, 0, 0, &r);
        int w = r ? r->right - r->left : 600, h = r ? r->bottom - r->top : 400;
        w = juce::jmax (80, w); h = juce::jmax (60, h);
        container = CreateWindowExW (0, L"STATIC", L"", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, w, h, GetDesktopWindow(), nullptr, nullptr, nullptr);
        inst.module().call (effEditOpen, 0, 0, container);
        r = nullptr;
        inst.module().call (effEditGetRect, 0, 0, &r);
        if (r != nullptr && r->right > r->left && r->bottom > r->top) { w = r->right - r->left; h = r->bottom - r->top; }
        physW = lastRectW = w; physH = lastRectH = h;
        addAndMakeVisible (holder);
        holder.setHWND (container);
        if (const auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) scale = juce::jmax (0.5, (double) d->scale);   // (a first guess: the real scale is measured once the window is up)
        applySize();
        inst.onResizeRequest = [ref = juce::Component::SafePointer<Editor> (this)] (int nw, int nh)
        {
            juce::MessageManager::callAsync ([ref, nw, nh] { if (ref != nullptr) ref->pluginResized (nw, nh); });
        };
        startTimerHz (30);
    }

    ~Editor() override
    {
        stopTimer();
        inst.onResizeRequest = nullptr;
        inst.module().call (effEditClose);
        holder.setHWND (nullptr);
        if (container != nullptr) DestroyWindow (container);
    }

    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
    void resized() override { holder.setBounds (getLocalBounds()); }

private:
    // The plug-in speaks in real screen pixels, a JUCE component in scaled units: on a display at 125 % a plug-in of 900 pixels is 720 units wide.
    // The size of the window follows the plug-in: when it is opened, when the user scales its interface (it asks the host for a new size) and
    // when the window goes to a display with another scale.
    void applySize()
    {
        setSize (juce::jmax (1, (int) std::ceil ((double) physW / scale - 0.01)), juce::jmax (1, (int) std::ceil ((double) physH / scale - 0.01)));
        keepOnScreen();
    }

    void pluginResized (int nw, int nh)
    {
        if (nw < 16 || nh < 16) return;
        physW = nw; physH = nh;
        applySize();
    }

    // A bigger interface must not grow out of the screen
    void keepOnScreen()
    {
        auto* top = getTopLevelComponent();
        if (top == nullptr || top == this || ! top->isOnDesktop()) return;
        const auto* disp = juce::Desktop::getInstance().getDisplays().getDisplayForRect (top->getScreenBounds());
        if (disp == nullptr) return;
        const auto area = disp->userArea;
        const auto b = top->getBounds();
        const int x = juce::jlimit (area.getX(), juce::jmax (area.getX(), area.getRight() - b.getWidth()), b.getX());
        const int y = juce::jlimit (area.getY(), juce::jmax (area.getY(), area.getBottom() - b.getHeight()), b.getY());
        if (x != b.getX() || y != b.getY()) top->setTopLeftPosition (x, y);
    }

    // The real scale of the display the window is on: the size in pixels of the native window next to its size in units
    void checkScale()
    {
        RECT rc;
        if (container == nullptr || ! isShowing() || holder.getWidth() <= 0 || ! GetWindowRect (container, &rc)) return;
        const int pw = (int) (rc.right - rc.left);
        if (pw <= 0) return;
        const double measured = (double) pw / (double) holder.getWidth();
        if (measured > 0.5 && measured < 6.0 && std::abs (measured - scale) > 0.02) { scale = measured; applySize(); }
    }

    void timerCallback() override
    {
        inst.module().call (effEditIdle);
        checkScale();
        if (++tick % 15 == 0)   // twice a second: a plug-in that resizes itself without asking the host (only a change of what it reports counts)
        {
            ERect* r = nullptr;
            inst.module().call (effEditGetRect, 0, 0, &r);
            if (r != nullptr)
            {
                const int nw = r->right - r->left, nh = r->bottom - r->top;
                if (nw >= 16 && nh >= 16 && (nw != lastRectW || nh != lastRectH)) { lastRectW = nw; lastRectH = nh; pluginResized (nw, nh); }
            }
        }
    }

    Instance& inst;
    HWND container = nullptr;
    juce::HWNDComponent holder;
    int physW = 600, physH = 400, lastRectW = 600, lastRectH = 400, tick = 0;
    double scale = 1.0;   // screen pixels per unit of this component
};

inline juce::AudioProcessorEditor* Instance::createEditor() { return new Editor (*this); }
#else
inline juce::AudioProcessorEditor* Instance::createEditor() { return nullptr; }
#endif

//==============================================================================
class Format : public juce::AudioPluginFormat
{
public:
    juce::String getName() const override { return "VST"; }

    // Reads the export table of a DLL straight from the file (nothing is loaded or run), so scanning folders full of ordinary DLLs is safe.
    // True when it is a DLL of this program's bitness that exports VSTPluginMain or main.
    static bool exportsEntry (const juce::File& f)
    {
#if JUCE_WINDOWS
        const int bits = vstDllBits (f);
        if (bits == 64) return sizeof (void*) == 8;
        return bits == 32 && sizeof (void*) == 8 && RemoteBridge::bridgeExe().existsAsFile();   // 32-bit plug-ins go through the bridge program
#else
        juce::ignoreUnused (f);
        return false;
#endif
    }

    void findAllTypesForFile (juce::OwnedArray<juce::PluginDescription>& results, const juce::String& fileOrId) override
    {
        const juce::File file (fileOrId);
        if (! file.existsAsFile()) return;
        auto m = std::make_unique<Module>();
        juce::String err;
        if (! m->open (file, &Instance::hostCallback, err)) return;
        m->call (effOpen);
        auto d = std::make_unique<juce::PluginDescription>();
        const int category = (int) m->call (effGetPlugCategory);
        if (category == 10) { m->call (effClose); return; } // shell plug-ins (multiple plug-ins in one DLL) are not supported
        d->name = queryString (*m, effGetEffectName);
        if (d->name.isEmpty()) d->name = queryString (*m, effGetProductString);
        if (d->name.isEmpty()) d->name = file.getFileNameWithoutExtension();
        d->descriptiveName = d->name + (m->isBridged() ? " (32-bit)" : "");
        d->pluginFormatName = "VST";
        d->category = (m->fx->flags & flagIsSynth) ? "Synth" : "Effect";
        d->manufacturerName = queryString (*m, effGetVendorString);
        d->version = juce::String (m->fx->version);
        d->fileOrIdentifier = file.getFullPathName();
        d->lastFileModTime = file.getLastModificationTime();
        d->lastInfoUpdateTime = juce::Time::getCurrentTime();
        d->uniqueId = d->deprecatedUid = m->fx->uniqueID;
        d->isInstrument = (m->fx->flags & flagIsSynth) != 0;
        d->numInputChannels = m->fx->numInputs;
        d->numOutputChannels = m->fx->numOutputs;
        m->call (effClose);
        m->fx = nullptr;
        results.add (d.release());
    }

    bool fileMightContainThisPluginType (const juce::String& f) override { return exportsEntry (juce::File (f)); }
    juce::String getNameOfPluginFromIdentifier (const juce::String& f) override { return juce::File (f).getFileNameWithoutExtension(); }
    bool pluginNeedsRescanning (const juce::PluginDescription& d) override { return juce::File (d.fileOrIdentifier).getLastModificationTime() != d.lastFileModTime; }
    bool doesPluginStillExist (const juce::PluginDescription& d) override { return juce::File (d.fileOrIdentifier).existsAsFile(); }
    bool canScanForPlugins() const override { return true; }
    bool isTrivialToScan() const override { return false; }

    juce::StringArray searchPathsForPlugins (const juce::FileSearchPath& dirs, bool recursive, bool) override
    {
        juce::StringArray out;
        for (int i = 0; i < dirs.getNumPaths(); ++i)
        {
            juce::Array<juce::File> found;
            dirs[i].findChildFiles (found, juce::File::findFiles, recursive, "*.dll");
            for (auto& f : found)
                if (exportsEntry (f)) out.addIfNotAlreadyThere (f.getFullPathName());
        }
        return out;
    }

    juce::FileSearchPath getDefaultLocationsToSearch() override
    {
        juce::FileSearchPath p;
#if JUCE_WINDOWS
        for (auto key : { "HKEY_LOCAL_MACHINE\\SOFTWARE\\VST\\VSTPluginsPath", "HKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\VST\\VSTPluginsPath",
                          "HKEY_CURRENT_USER\\SOFTWARE\\VST\\VSTPluginsPath", "HKEY_LOCAL_MACHINE\\SOFTWARE\\Steinberg\\VSTPlugins" })
        {
            const auto reg = juce::WindowsRegistry::getValue (key);
            if (reg.isNotEmpty() && juce::File::isAbsolutePath (reg)) p.addIfNotAlreadyThere (juce::File (reg));
        }
        for (auto var : { "ProgramFiles", "ProgramFiles(x86)", "ProgramW6432", "CommonProgramFiles", "CommonProgramFiles(x86)" })
        {
            const auto base = juce::SystemStats::getEnvironmentVariable (var, {});
            if (base.isEmpty()) continue;
            for (auto sub : { "Steinberg\\VSTPlugins", "Steinberg\\VST2", "VSTPlugins", "VstPlugins", "VST2", "VST", "Plugins\\VST", "VSTPlugIns", "Native Instruments\\VSTPlugins 64 bit", "Cakewalk\\VstPlugins" })
                p.addIfNotAlreadyThere (juce::File (base).getChildFile (sub));
        }
        p.addIfNotAlreadyThere (juce::File ("C:\\VstPlugins"));
        p.addIfNotAlreadyThere (juce::File ("C:\\VSTPlugins"));
        p.addIfNotAlreadyThere (juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("VSTPlugins"));
        const auto pf = juce::File::getSpecialLocation (juce::File::globalApplicationsDirectory);
        p.add (pf.getChildFile ("Steinberg").getChildFile ("VSTPlugins"));
        p.add (pf.getChildFile ("VSTPlugins"));
        p.add (pf.getChildFile ("Common Files").getChildFile ("VST2"));
        p.add (pf.getChildFile ("Common Files").getChildFile ("Steinberg").getChildFile ("VST2"));
        p.add (pf.getChildFile ("Common Files").getChildFile ("VSTPlugins"));
#endif
        return p;
    }

    bool requiresUnblockedMessageThreadDuringCreation (const juce::PluginDescription&) const override { return false; }

private:
    void createPluginInstance (const juce::PluginDescription& d, double sr, int bs, PluginCreationCallback callback) override
    {
        auto m = std::make_unique<Module>();
        juce::String err;
        if (! m->open (juce::File (d.fileOrIdentifier), &Instance::hostCallback, err))
        {
            callback (nullptr, err);
            return;
        }
        auto inst = std::make_unique<Instance> (std::move (m), d);
        inst->setRateAndBufferSizeDetails (sr, bs);
        callback (std::move (inst), {});
    }
};
} // namespace tk::vst2
