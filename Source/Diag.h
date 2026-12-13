#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include <atomic>
#include "Instance.h"
#if JUCE_WINDOWS
 #include <windows.h>
 #include <psapi.h>
#endif

namespace tk
{
// Trouble log: writes to tracker.log when the window stops responding or the audio device stops asking for sound, with where both
// threads were at that moment (module + offset; the linker's .map file of the same version turns the offsets into function names),
// plus every start / stop / error of the audio device and a status line each minute. It never touches the sound itself.
class Diag : private juce::Thread, public juce::AudioIODeviceCallback
{
public:
    Diag() : juce::Thread ("diag")
    {
       #if JUCE_WINDOWS
        uiThread = GetCurrentThreadId(); uiTid().store (uiThread);
       #endif
        uiBeat.store (juce::Time::getMillisecondCounter());
        startThread (juce::Thread::Priority::normal);
    }
    ~Diag() override { signalThreadShouldExit(); notify(); stopThread (2000); }

    void beat() { uiBeat.store (juce::Time::getMillisecondCounter()); }   // message thread, 10 times a second

    // Message thread, 10 times a second: one status line a minute.
    void status (juce::AudioDeviceManager& dm, const juce::String& extra)
    {
        const auto now = juce::Time::getMillisecondCounter();
        if (now - lastStatus < 60000) return;
        lastStatus = now;
        juce::String s = "status: ";
        if (auto* d = dm.getCurrentAudioDevice())
            s << d->getTypeName() << " / " << d->getName() << ", " << (int) d->getCurrentSampleRate() << " Hz, buffer " << d->getCurrentBufferSizeSamples()
              << ", cpu " << juce::roundToInt (dm.getCpuUsage() * 100.0) << "%" << (d->getXRunCount() >= 0 ? ", dropouts " + juce::String (d->getXRunCount()) : juce::String());
        else s << "no audio device";
        s << ", longest audio gap " << (int) maxGap.exchange (0) << " ms";
       #if JUCE_WINDOWS
        PROCESS_MEMORY_COUNTERS pmc {};
        if (GetProcessMemoryInfo (GetCurrentProcess(), &pmc, sizeof (pmc))) s << ", memory " << (int) (pmc.WorkingSetSize / 1048576) << " MB";
       #endif
        if (extra.isNotEmpty()) s << ", " << extra;
        juce::Logger::writeToLog (stamp() + s);
    }

    static void note (const juce::String& s) { juce::Logger::writeToLog (stamp() + s); }

    // Once at startup, after the log file exists: a crash writes itself into the log (what, in which module, and the way there),
    // and a marker file tells the next start that the session before it did not close normally (also when Windows killed it).
    static void sessionStart (const juce::File& logFile)
    {
        if (marker().existsAsFile()) juce::Logger::writeToLog ("(the session before this one did not close normally: it crashed or was killed)");
        marker().replaceWithText ("running");
       #if JUCE_WINDOWS
        wcsncpy_s (crashPath(), MAX_PATH, logFile.getFullPathName().toWideCharPointer(), _TRUNCATE);
        AddVectoredExceptionHandler (1, vectored);
        SetUnhandledExceptionFilter (unhandled);
       #else
        juce::ignoreUnused (logFile);
       #endif
    }
    static void sessionEnd() { juce::Logger::writeToLog (stamp() + "closed normally"); marker().deleteFile(); }


    //==============================================================================
    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const* out, int numOut, int n, const juce::AudioIODeviceCallbackContext&) override
    {
        for (int c = 0; c < numOut; ++c) if (out[c] != nullptr) juce::FloatVectorOperations::clear (out[c], n);
       #if JUCE_WINDOWS
        audioThread.store (GetCurrentThreadId()); audioTid().store (GetCurrentThreadId());
       #endif
        const auto now = juce::Time::getMillisecondCounter();
        const auto last = audioBeat.exchange (now);
        if (last != 0 && now - last > maxGap.load()) maxGap.store (now - last);
    }
    void audioDeviceAboutToStart (juce::AudioIODevice* d) override
    {
        audioBeat.store (0);
        audioOpen.store (true);
        if (d != nullptr)
            juce::Logger::writeToLog (stamp() + "audio started: " + d->getTypeName() + " / " + d->getName() + ", " + juce::String ((int) d->getCurrentSampleRate())
                                      + " Hz, buffer " + juce::String (d->getCurrentBufferSizeSamples()) + ", latency " + juce::String (d->getOutputLatencyInSamples()));
    }
    void audioDeviceStopped() override { audioOpen.store (false); juce::Logger::writeToLog (stamp() + "audio stopped"); }
    void audioDeviceError (const juce::String& m) override { juce::Logger::writeToLog (stamp() + "AUDIO DEVICE ERROR: " + m); }

private:
    static juce::String stamp() { return juce::Time::getCurrentTime().formatted ("%H:%M:%S ") ; }
    static juce::File marker() { return instance::dataDir().getChildFile ("running" + instance::suffix() + ".flag"); }   // (one per copy of the program: see Instance.h)

    void run() override
    {
        bool uiStuck = false, audioStuck = false, second = false;
        juce::uint32 uiSince = 0, audioSince = 0;
        while (! threadShouldExit())
        {
            wait (250);
            const auto now = juce::Time::getMillisecondCounter();
            const auto ub = uiBeat.load(), ab = audioBeat.load();
            const juce::uint32 uiAge = now - ub, audioAge = ab != 0 ? now - ab : 0;
            if (! uiStuck && uiAge > 1500 && uiAge < 0x80000000u)
            {
                uiStuck = true; second = false; uiSince = ub;
                juce::Logger::writeToLog (stamp() + "WINDOW NOT RESPONDING for " + juce::String (uiAge) + " ms (audio thread last ran " + juce::String (audioAge) + " ms ago)");
                dumpThreads();
            }
            else if (uiStuck && ! second && uiAge > 5000 && uiAge < 0x80000000u) { second = true; juce::Logger::writeToLog (stamp() + "still not responding after 5 s"); dumpThreads(); }
            else if (uiStuck && uiAge < 1000)
            {
                uiStuck = false;
                juce::Logger::writeToLog (stamp() + "window responds again, it was stuck for " + juce::String ((ub - uiSince) / 1000.0, 1) + " s");
            }
            if (! audioStuck && audioOpen.load() && ab != 0 && audioAge > 1000 && audioAge < 0x80000000u)
            {
                audioStuck = true; audioSince = ab;
                juce::Logger::writeToLog (stamp() + "AUDIO STOPPED RUNNING: the device has not asked for sound for " + juce::String (audioAge) + " ms");
                if (! uiStuck) dumpThreads();
            }
            else if (audioStuck && (audioAge < 500 || ! audioOpen.load()))
            {
                audioStuck = false;
                juce::Logger::writeToLog (stamp() + (audioOpen.load() ? "audio runs again after " + juce::String ((ab - audioSince) / 1000.0, 1) + " s" : juce::String ("(the audio device was closed)")));
            }
        }
    }

    void dumpThreads()
    {
       #if JUCE_WINDOWS
        juce::Logger::writeToLog ("  window thread: " + stackOf (uiThread));
        if (const auto a = audioThread.load()) juce::Logger::writeToLog ("  audio thread:  " + stackOf (a));
       #endif
    }

   #if JUCE_WINDOWS
    // Where a thread is right now. While it is suspended nothing here may allocate (it could hold the heap lock).
    static int capture (DWORD tid, DWORD64* frames, int maxFrames)
    {
        HANDLE th = OpenThread (THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, tid);
        if (th == nullptr) return 0;
        int n = 0;
        quietTid().store (GetCurrentThreadId());   // a fault while walking the other thread's stack is not a crash
        if (SuspendThread (th) != (DWORD) -1)
        {
            CONTEXT ctx; memset (&ctx, 0, sizeof (ctx));
            ctx.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
            if (GetThreadContext (th, &ctx))
                __try
                {
                    while (n < maxFrames && ctx.Rip != 0)
                    {
                        frames[n++] = ctx.Rip;
                        DWORD64 base = 0;
                        if (auto* fn = RtlLookupFunctionEntry (ctx.Rip, &base, nullptr))
                        {
                            void* hd = nullptr; DWORD64 ef = 0;
                            RtlVirtualUnwind (UNW_FLAG_NHANDLER, base, ctx.Rip, fn, &ctx, &hd, &ef, nullptr);
                        }
                        else { ctx.Rip = *(DWORD64*) ctx.Rsp; ctx.Rsp += 8; }   // leaf function
                    }
                }
                __except (EXCEPTION_EXECUTE_HANDLER) {}
            ResumeThread (th);
        }
        CloseHandle (th);
        quietTid().store (0);
        return n;
    }

    //==============================================================================
    // Crash log. Runs inside the crashing thread, so: no heap, no JUCE, straight to the file.
    static wchar_t* crashPath() { static wchar_t p[MAX_PATH] {}; return p; }
    static std::atomic<DWORD>& quietTid() { static std::atomic<DWORD> t { 0 }; return t; }
    static std::atomic<DWORD>& uiTid()    { static std::atomic<DWORD> t { 0 }; return t; }
    static std::atomic<DWORD>& audioTid() { static std::atomic<DWORD> t { 0 }; return t; }
    static std::atomic<int>& faults()     { static std::atomic<int> n { 0 }; return n; }

    static int moduleAt (DWORD64 addr, char* out)   // "name.dll+offset" or "?address"
    {
        HMODULE mod = nullptr;
        if (GetModuleHandleExW (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR) addr, &mod) && mod != nullptr)
        {
            char path[MAX_PATH] {};
            GetModuleFileNameA (mod, path, MAX_PATH);
            const char* name = path;
            for (const char* c = path; *c != 0; ++c) if (*c == '\\' || *c == '/') name = c + 1;
            return wsprintfA (out, "%s+%I64x", name, addr - (DWORD64) mod);
        }
        return wsprintfA (out, "?%I64x", addr);
    }

    static void crashWrite (EXCEPTION_POINTERS* ep, const char* what)
    {
        HANDLE f = CreateFileW (crashPath(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE) return;
        static char buf[8192];   // (static: the stack may be the thing that is broken)
        int n = 0;
        const auto* er = ep->ExceptionRecord;
        const DWORD tid = GetCurrentThreadId();
        SYSTEMTIME st; GetLocalTime (&st);
        n += wsprintfA (buf + n, "%02d:%02d:%02d %s: exception %08x in the %s at ", (int) st.wHour, (int) st.wMinute, (int) st.wSecond, what, (unsigned) er->ExceptionCode,
                        tid == uiTid().load() ? "window thread" : tid == audioTid().load() ? "audio thread" : "a background thread");
        n += moduleAt ((DWORD64) er->ExceptionAddress, buf + n);
        if (er->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && er->NumberParameters >= 2)
            n += wsprintfA (buf + n, " (%s address %I64x)", er->ExceptionInformation[0] == 0 ? "reading" : er->ExceptionInformation[0] == 1 ? "writing" : "running",
                            (DWORD64) er->ExceptionInformation[1]);
        n += wsprintfA (buf + n, "\r\n  stack: ");
        if (er->ExceptionCode != EXCEPTION_STACK_OVERFLOW)
        {
            CONTEXT ctx = *ep->ContextRecord;
            __try
            {
                for (int i = 0; i < 40 && ctx.Rip != 0 && n < 7600; ++i)
                {
                    if (i > 0) { buf[n++] = ' '; buf[n++] = '<'; buf[n++] = ' '; }
                    n += moduleAt (ctx.Rip, buf + n);
                    DWORD64 base = 0;
                    if (auto* fn = RtlLookupFunctionEntry (ctx.Rip, &base, nullptr))
                    {
                        void* hd = nullptr; DWORD64 ef = 0;
                        RtlVirtualUnwind (UNW_FLAG_NHANDLER, base, ctx.Rip, fn, &ctx, &hd, &ef, nullptr);
                    }
                    else { ctx.Rip = *(DWORD64*) ctx.Rsp; ctx.Rsp += 8; }
                }
            }
            __except (EXCEPTION_EXECUTE_HANDLER) {}
        }
        buf[n++] = '\r'; buf[n++] = '\n';
        DWORD done = 0;
        WriteFile (f, buf, (DWORD) n, &done, nullptr);
        FlushFileBuffers (f);
        CloseHandle (f);
    }

    // Sees every fault first, also the ones a plug-in catches itself; the first few are written down, because Windows ends
    // some crashes (a broken stack, a corrupt heap) without asking anybody.
    static LONG CALLBACK vectored (EXCEPTION_POINTERS* ep)
    {
        const DWORD c = ep->ExceptionRecord->ExceptionCode;
        if ((c == EXCEPTION_ACCESS_VIOLATION || c == EXCEPTION_STACK_OVERFLOW || c == EXCEPTION_ILLEGAL_INSTRUCTION || c == EXCEPTION_PRIV_INSTRUCTION
             || c == EXCEPTION_INT_DIVIDE_BY_ZERO || c == EXCEPTION_IN_PAGE_ERROR || c == 0xC0000374 || c == 0xC0000409)
            && quietTid().load() != GetCurrentThreadId() && faults().fetch_add (1) < 8)
            crashWrite (ep, "FAULT (the app crashes here, unless a plug-in catches it itself)");
        return EXCEPTION_CONTINUE_SEARCH;
    }
    static LONG WINAPI unhandled (EXCEPTION_POINTERS* ep)
    {
        crashWrite (ep, "CRASH");
        return EXCEPTION_CONTINUE_SEARCH;   // Windows goes on with its own crash handling (event log, crash dump)
    }

    static juce::String stackOf (DWORD tid)
    {
        DWORD64 frames[40];
        const int n = capture (tid, frames, 40);
        if (n == 0) return "(unknown)";
        juce::StringArray out;
        for (int i = 0; i < n; ++i)
        {
            HMODULE mod = nullptr;
            if (GetModuleHandleExW (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR) frames[i], &mod) && mod != nullptr)
            {
                wchar_t path[MAX_PATH] {};
                GetModuleFileNameW (mod, path, MAX_PATH);
                out.add (juce::File (juce::String (path)).getFileName() + "+" + juce::String::toHexString ((juce::int64) (frames[i] - (DWORD64) mod)));
            }
            else out.add ("?" + juce::String::toHexString ((juce::int64) frames[i]));
        }
        return out.joinIntoString (" < ");
    }

    DWORD uiThread = 0;
    std::atomic<DWORD> audioThread { 0 };
   #endif
    std::atomic<juce::uint32> uiBeat { 0 }, audioBeat { 0 }, maxGap { 0 };
    std::atomic<bool> audioOpen { false };
    juce::uint32 lastStatus = 0;
};
}
