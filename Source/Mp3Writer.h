#pragma once
// MP3 export through the Windows Media Foundation encoder that ships with Windows (no extra DLLs to install).
// Usage: open() -> write() any number of blocks -> close(). Windows supports 44.1 / 48 kHz stereo at 128 / 192 / 256 / 320 kbps.
#include <juce_core/juce_core.h>

#if JUCE_WINDOWS
 #include <mfapi.h>
 #include <mfidl.h>
 #include <mfreadwrite.h>
 #include <mferror.h>
 #pragma comment (lib, "mfplat.lib")
 #pragma comment (lib, "mfreadwrite.lib")
 #pragma comment (lib, "mfuuid.lib")
#else
 #include "LinuxExport.h"
#endif

namespace tk
{
class Mp3Writer
{
public:
    ~Mp3Writer() { close(); }

    static bool supported (int sampleRate, int kbps)
    {
        return (sampleRate == 44100 || sampleRate == 48000) && (kbps == 128 || kbps == 192 || kbps == 256 || kbps == 320);
    }

   #if JUCE_WINDOWS
    bool open (const juce::File& file, int sampleRate, int kbps, juce::String& err)
    {
        close();
        if (! supported (sampleRate, kbps)) { err = "MP3 supports 44.1 / 48 kHz and 128 / 192 / 256 / 320 kbps"; return false; }
        rate = sampleRate;
        if (FAILED (MFStartup (MF_VERSION, MFSTARTUP_LITE))) { err = "Windows Media Foundation is not available"; return false; }
        started = true;
        file.deleteFile();

        if (FAILED (MFCreateSinkWriterFromURL (file.getFullPathName().toWideCharPointer(), nullptr, nullptr, &writer)) || writer == nullptr)
            return fail ("Could not create the MP3 file", err);

        IMFMediaType* outType = nullptr;
        IMFMediaType* inType = nullptr;
        bool ok = SUCCEEDED (MFCreateMediaType (&outType)) && SUCCEEDED (MFCreateMediaType (&inType));
        if (ok)
        {
            outType->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
            outType->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_MP3);
            outType->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, (UINT32) sampleRate);
            outType->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, 2);
            outType->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, (UINT32) (kbps * 1000 / 8));
            outType->SetUINT32 (MF_MT_AUDIO_BLOCK_ALIGNMENT, 1);
            ok = SUCCEEDED (writer->AddStream (outType, &stream));

            inType->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
            inType->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_PCM);
            inType->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
            inType->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, (UINT32) sampleRate);
            inType->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, 2);
            inType->SetUINT32 (MF_MT_AUDIO_BLOCK_ALIGNMENT, 4);
            inType->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, (UINT32) (sampleRate * 4));
            ok = ok && SUCCEEDED (writer->SetInputMediaType (stream, inType, nullptr));
        }
        if (outType != nullptr) outType->Release();
        if (inType != nullptr) inType->Release();
        if (! ok || FAILED (writer->BeginWriting())) return fail ("This Windows has no MP3 encoder available", err);
        return true;
    }

    // Writes n frames (clipped to +-1, converted to 16 bit; `dither` adds +-1 LSB triangular noise first).
    bool write (const float* l, const float* r, int n, bool dither = true)
    {
        if (writer == nullptr || n <= 0) return false;
        const DWORD bytes = (DWORD) n * 4;
        IMFMediaBuffer* buf = nullptr;
        IMFSample* sample = nullptr;
        bool ok = SUCCEEDED (MFCreateMemoryBuffer (bytes, &buf));
        BYTE* dst = nullptr;
        ok = ok && SUCCEEDED (buf->Lock (&dst, nullptr, nullptr));
        if (ok)
        {
            auto* out = reinterpret_cast<short*> (dst);
            for (int i = 0; i < n; ++i)
            {
                out[2 * i]     = quantise (l[i], dither);
                out[2 * i + 1] = quantise (r[i], dither);
            }
            buf->Unlock();
            buf->SetCurrentLength (bytes);
            ok = SUCCEEDED (MFCreateSample (&sample));
            if (ok)
            {
                sample->AddBuffer (buf);
                sample->SetSampleTime ((LONGLONG) (written * 10000000.0 / rate));
                sample->SetSampleDuration ((LONGLONG) (n * 10000000.0 / rate));
                ok = SUCCEEDED (writer->WriteSample (stream, sample));
            }
        }
        if (sample != nullptr) sample->Release();
        if (buf != nullptr) buf->Release();
        written += n;
        return ok;
    }

    bool close()
    {
        bool ok = true;
        if (writer != nullptr)
        {
            ok = SUCCEEDED (writer->Finalize());
            writer->Release();
            writer = nullptr;
        }
        if (started) { MFShutdown(); started = false; }
        return ok;
    }

private:
    bool fail (const char* what, juce::String& err)
    {
        err = what;
        close();
        return false;
    }

    short quantise (float x, bool dither)
    {
        float v = x * 32767.0f;
        if (dither) v += (rnd() - rnd()) * 1.0f;
        return (short) juce::jlimit (-32768, 32767, juce::roundToInt (v));
    }
    float rnd() { seed = seed * 1664525u + 1013904223u; return (float) (seed >> 8) / 16777216.0f; }

    IMFSinkWriter* writer = nullptr;
    DWORD stream = 0;
    bool started = false;
    int rate = 44100;
    juce::int64 written = 0;
    juce::uint32 seed = 12345u;
   #else
    // Linux: LAME or ffmpeg (LinuxExport.h)
    bool open (const juce::File& file, int sampleRate, int kbps, juce::String& err)
    {
        if (! supported (sampleRate, kbps)) { err = "MP3 supports 44.1 / 48 kHz and 128 / 192 / 256 / 320 kbps"; return false; }
        return mp3.open (file, sampleRate, kbps, err);
    }
    bool write (const float* l, const float* r, int n, bool = true) { return mp3.write (l, r, n); }
    bool close() { return mp3.close(); }
private:
    sysenc::Mp3File mp3;
   #endif
};
} // namespace tk
