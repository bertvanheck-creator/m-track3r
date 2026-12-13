#include "VideoEncoder.h"
#include "LinuxExport.h"

#include <cmath>
#if JUCE_WINDOWS
 #include <windows.h>
 #include <mfapi.h>
 #include <mfidl.h>
 #include <mfreadwrite.h>
 #include <mferror.h>
 #include <codecapi.h>
 #pragma comment (lib, "mfplat.lib")
 #pragma comment (lib, "mfreadwrite.lib")
 #pragma comment (lib, "mfuuid.lib")
 #pragma comment (lib, "ole32.lib")
#endif

namespace tk
{
#if JUCE_WINDOWS
namespace
{
template <typename T> void releaseCom (T*& p) { if (p != nullptr) { p->Release(); p = nullptr; } }
juce::String hr (const juce::String& what, HRESULT h) { return what + " (error 0x" + juce::String::toHexString ((int) h).toUpperCase() + ")"; }

// COM and Media Foundation for the calling thread, for as long as the object lives
struct MfScope
{
    bool com = false, mf = false;
    MfScope()
    {
        const HRESULT c = CoInitializeEx (nullptr, COINIT_MULTITHREADED);
        com = SUCCEEDED (c);   // (RPC_E_CHANGED_MODE: COM is already there in the other mode, which is fine for Media Foundation)
        mf = SUCCEEDED (MFStartup (MF_VERSION, MFSTARTUP_FULL));
    }
    ~MfScope()
    {
        if (mf) MFShutdown();
        if (com) CoUninitialize();
    }
};
} // namespace

struct VideoEncoder::Impl
{
    std::unique_ptr<MfScope> scope;
    IMFSinkWriter* writer = nullptr;
    DWORD video = 0, sound = 0;
    Options o;
    std::vector<juce::int16> pcm;
    ~Impl() { releaseCom (writer); }
};

VideoEncoder::VideoEncoder() : impl (std::make_unique<Impl>()) {}
VideoEncoder::~VideoEncoder() { juce::String e; if (isOpen()) close (e); }
bool VideoEncoder::isOpen() const { return impl->writer != nullptr; }

bool VideoEncoder::open (const juce::File& file, const Options& o, juce::String& error)
{
    impl->o = o;
    impl->scope = std::make_unique<MfScope>();
    if (! impl->scope->mf) { error = "Media Foundation is not available on this computer (Windows N editions need the Media Feature Pack)"; return false; }
    file.deleteFile();
    file.getParentDirectory().createDirectory();

    IMFAttributes* attr = nullptr;
    MFCreateAttributes (&attr, 2);
    attr->SetUINT32 (MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);   // (throttled: a write waits while the encoder is behind, so the memory stays small)
    attr->SetGUID (MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_MPEG4);
    HRESULT h = MFCreateSinkWriterFromURL (file.getFullPathName().toWideCharPointer(), nullptr, attr, &impl->writer);
    releaseCom (attr);
    if (FAILED (h)) { error = hr ("Could not create " + file.getFileName(), h); return false; }

    auto fail = [&] (const char* what, HRESULT code) { error = hr (what, code); releaseCom (impl->writer); return false; };
    // ---- the picture: H.264 out, 32-bit RGB in
    IMFMediaType* out = nullptr;
    MFCreateMediaType (&out);
    out->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Video);
    out->SetGUID (MF_MT_SUBTYPE, MFVideoFormat_H264);
    out->SetUINT32 (MF_MT_AVG_BITRATE, (UINT32) juce::jmax (500, o.videoKbps) * 1000u);
    out->SetUINT32 (MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    out->SetUINT32 (MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High);
    MFSetAttributeSize (out, MF_MT_FRAME_SIZE, (UINT32) o.width, (UINT32) o.height);
    MFSetAttributeRatio (out, MF_MT_FRAME_RATE, (UINT32) o.fps, 1);
    MFSetAttributeRatio (out, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
    h = impl->writer->AddStream (out, &impl->video);
    releaseCom (out);
    if (FAILED (h)) return fail ("The H.264 encoder does not take this picture size", h);

    IMFMediaType* in = nullptr;
    MFCreateMediaType (&in);
    in->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Video);
    in->SetGUID (MF_MT_SUBTYPE, MFVideoFormat_RGB32);
    in->SetUINT32 (MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    in->SetUINT32 (MF_MT_DEFAULT_STRIDE, (UINT32) (-(LONG) (o.width * 4)));   // (bottom row first)
    MFSetAttributeSize (in, MF_MT_FRAME_SIZE, (UINT32) o.width, (UINT32) o.height);
    MFSetAttributeRatio (in, MF_MT_FRAME_RATE, (UINT32) o.fps, 1);
    MFSetAttributeRatio (in, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
    h = impl->writer->SetInputMediaType (impl->video, in, nullptr);
    releaseCom (in);
    if (FAILED (h)) return fail ("The picture could not be handed to the H.264 encoder", h);

    // ---- the sound: AAC out, 16-bit PCM in
    if (o.audio)
    {
        IMFMediaType* aout = nullptr;
        MFCreateMediaType (&aout);
        aout->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        aout->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_AAC);
        aout->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        aout->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, (UINT32) o.sampleRate);
        aout->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, 2);
        aout->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, (UINT32) o.audioBytesPerSecond);
        h = impl->writer->AddStream (aout, &impl->sound);
        releaseCom (aout);
        if (FAILED (h)) return fail ("The AAC encoder does not take this sound", h);
        IMFMediaType* ain = nullptr;
        MFCreateMediaType (&ain);
        ain->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        ain->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_PCM);
        ain->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        ain->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, (UINT32) o.sampleRate);
        ain->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, 2);
        ain->SetUINT32 (MF_MT_AUDIO_BLOCK_ALIGNMENT, 4);
        ain->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, (UINT32) o.sampleRate * 4u);
        h = impl->writer->SetInputMediaType (impl->sound, ain, nullptr);
        releaseCom (ain);
        if (FAILED (h)) return fail ("The sound could not be handed to the AAC encoder", h);
    }
    h = impl->writer->BeginWriting();
    if (FAILED (h)) return fail ("The video file could not be started", h);
    return true;
}

static bool writeBuffer (IMFSinkWriter* w, DWORD stream, const void* data, DWORD bytes, LONGLONG time, LONGLONG duration)
{
    IMFMediaBuffer* buf = nullptr;
    if (FAILED (MFCreateMemoryBuffer (bytes, &buf))) return false;
    BYTE* dst = nullptr;
    bool ok = SUCCEEDED (buf->Lock (&dst, nullptr, nullptr));
    if (ok) { std::memcpy (dst, data, bytes); buf->Unlock(); buf->SetCurrentLength (bytes); }
    IMFSample* s = nullptr;
    ok = ok && SUCCEEDED (MFCreateSample (&s));
    ok = ok && SUCCEEDED (s->AddBuffer (buf));
    ok = ok && SUCCEEDED (s->SetSampleTime (time));
    ok = ok && SUCCEEDED (s->SetSampleDuration (duration));
    ok = ok && SUCCEEDED (w->WriteSample (stream, s));
    releaseCom (s);
    releaseCom (buf);
    return ok;
}

bool VideoEncoder::writeFrame (const juce::uint8* bgra, juce::int64 frame)
{
    if (impl->writer == nullptr) return false;
    const LONGLONG dur = 10000000LL / impl->o.fps;
    return writeBuffer (impl->writer, impl->video, bgra, (DWORD) (impl->o.width * impl->o.height * 4), frame * 10000000LL / impl->o.fps, dur);
}

bool VideoEncoder::writeAudio (const float* l, const float* r, int n, juce::int64 start)
{
    if (impl->writer == nullptr || ! impl->o.audio || n <= 0) return impl->writer != nullptr;
    auto& pcm = impl->pcm;
    pcm.resize ((size_t) n * 2);
    for (int i = 0; i < n; ++i)
    {
        pcm[(size_t) i * 2]     = (juce::int16) juce::jlimit (-32767, 32767, juce::roundToInt (l[i] * 32767.0f));
        pcm[(size_t) i * 2 + 1] = (juce::int16) juce::jlimit (-32767, 32767, juce::roundToInt (r[i] * 32767.0f));
    }
    const double sr = impl->o.sampleRate;
    return writeBuffer (impl->writer, impl->sound, pcm.data(), (DWORD) (n * 4), (LONGLONG) (start * 10000000.0 / sr), (LONGLONG) (n * 10000000.0 / sr));
}

bool VideoEncoder::close (juce::String& error)
{
    if (impl->writer == nullptr) return false;
    const HRESULT h = impl->writer->Finalize();
    releaseCom (impl->writer);
    impl->scope.reset();
    if (FAILED (h)) { error = hr ("The video file could not be finished", h); return false; }
    return true;
}

bool VideoEncoder::readBack (const juce::File& file, int& w, int& h, std::vector<juce::uint8>& px, double& seconds, bool& hasAudio, juce::String& error)
{
    MfScope scope;
    if (! scope.mf) { error = "no Media Foundation"; return false; }
    IMFAttributes* attr = nullptr;
    MFCreateAttributes (&attr, 1);
    attr->SetUINT32 (MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
    IMFSourceReader* reader = nullptr;
    HRESULT r = MFCreateSourceReaderFromURL (file.getFullPathName().toWideCharPointer(), attr, &reader);
    releaseCom (attr);
    if (FAILED (r)) { error = hr ("cannot open", r); return false; }
    IMFMediaType* want = nullptr;
    MFCreateMediaType (&want);
    want->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Video);
    want->SetGUID (MF_MT_SUBTYPE, MFVideoFormat_RGB32);
    r = reader->SetCurrentMediaType ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, want);
    releaseCom (want);
    IMFMediaType* got = nullptr;
    if (SUCCEEDED (r)) r = reader->GetCurrentMediaType ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, &got);
    UINT32 W = 0, H = 0;
    if (SUCCEEDED (r)) MFGetAttributeSize (got, MF_MT_FRAME_SIZE, &W, &H);
    LONG stride = (LONG) W * 4;
    if (got != nullptr) { UINT32 st = 0; if (SUCCEEDED (got->GetUINT32 (MF_MT_DEFAULT_STRIDE, &st))) stride = (LONG) st; }
    releaseCom (got);
    PROPVARIANT dur; PropVariantInit (&dur);
    seconds = 0.0;
    if (SUCCEEDED (reader->GetPresentationAttribute ((DWORD) MF_SOURCE_READER_MEDIASOURCE, MF_PD_DURATION, &dur))) seconds = (double) dur.uhVal.QuadPart / 1.0e7;
    PropVariantClear (&dur);
    IMFMediaType* au = nullptr;
    hasAudio = SUCCEEDED (reader->GetCurrentMediaType ((DWORD) MF_SOURCE_READER_FIRST_AUDIO_STREAM, &au));
    releaseCom (au);
    bool ok = false;
    for (int tries = 0; tries < 30 && SUCCEEDED (r) && ! ok; ++tries)
    {
        DWORD flags = 0; IMFSample* s = nullptr;
        r = reader->ReadSample ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr, &flags, nullptr, &s);
        if (s == nullptr) continue;
        IMFMediaBuffer* buf = nullptr;
        if (SUCCEEDED (s->ConvertToContiguousBuffer (&buf)))
        {
            BYTE* data = nullptr; DWORD len = 0;
            if (SUCCEEDED (buf->Lock (&data, nullptr, &len)))
            {
                w = (int) W; h = (int) H;
                px.assign ((size_t) (w * h * 4), 0);
                const bool up = stride < 0;
                const LONG pitch = std::abs (stride);
                for (int y = 0; y < h && (DWORD) ((y + 1) * pitch) <= len; ++y)
                    std::memcpy (px.data() + (size_t) (y * w * 4), data + (up ? (h - 1 - y) : y) * pitch, (size_t) w * 4);
                buf->Unlock();
                ok = true;
            }
            releaseCom (buf);
        }
        releaseCom (s);
    }
    releaseCom (reader);
    if (! ok) error = "no picture could be read";
    return ok;
}

struct VideoReader::Impl
{
    std::unique_ptr<MfScope> scope;
    IMFSourceReader* reader = nullptr;
    LONG stride = 0;
    ~Impl() { releaseCom (reader); }
};
VideoReader::VideoReader() : impl (std::make_unique<Impl>()) {}
VideoReader::~VideoReader() { impl.reset(); }
bool VideoReader::open (const juce::File& file, juce::String& error)
{
    impl = std::make_unique<Impl>();
    impl->scope = std::make_unique<MfScope>();
    if (! impl->scope->mf) { error = "no Media Foundation"; return false; }
    IMFAttributes* attr = nullptr;
    MFCreateAttributes (&attr, 1);
    attr->SetUINT32 (MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
    HRESULT r = MFCreateSourceReaderFromURL (file.getFullPathName().toWideCharPointer(), attr, &impl->reader);
    releaseCom (attr);
    if (FAILED (r)) { error = hr ("cannot open", r); return false; }
    IMFMediaType* want = nullptr;
    MFCreateMediaType (&want);
    want->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Video);
    want->SetGUID (MF_MT_SUBTYPE, MFVideoFormat_RGB32);
    r = impl->reader->SetCurrentMediaType ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, want);
    releaseCom (want);
    impl->reader->SetStreamSelection ((DWORD) MF_SOURCE_READER_ALL_STREAMS, FALSE);
    impl->reader->SetStreamSelection ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE);
    IMFMediaType* got = nullptr;
    if (SUCCEEDED (r)) r = impl->reader->GetCurrentMediaType ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, &got);
    if (FAILED (r)) { releaseCom (got); error = hr ("no RGB pictures", r); return false; }
    UINT32 W = 0, H = 0;
    MFGetAttributeSize (got, MF_MT_FRAME_SIZE, &W, &H);
    impl->stride = (LONG) W * 4;
    { UINT32 st = 0; if (SUCCEEDED (got->GetUINT32 (MF_MT_DEFAULT_STRIDE, &st))) impl->stride = (LONG) st; }
    releaseCom (got);
    w = (int) W; h = (int) H;
    return w > 0 && h > 0;
}
bool VideoReader::readAudio (const juce::File& file, std::vector<float>& left, std::vector<float>& right, double& rate, juce::String& error)
{
    MfScope scope;
    if (! scope.mf) { error = "no Media Foundation"; return false; }
    IMFSourceReader* reader = nullptr;
    HRESULT r = MFCreateSourceReaderFromURL (file.getFullPathName().toWideCharPointer(), nullptr, &reader);
    if (FAILED (r)) { error = hr ("cannot open", r); return false; }
    reader->SetStreamSelection ((DWORD) MF_SOURCE_READER_ALL_STREAMS, FALSE);
    reader->SetStreamSelection ((DWORD) MF_SOURCE_READER_FIRST_AUDIO_STREAM, TRUE);
    IMFMediaType* want = nullptr;
    MFCreateMediaType (&want);
    want->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    want->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_Float);
    r = reader->SetCurrentMediaType ((DWORD) MF_SOURCE_READER_FIRST_AUDIO_STREAM, nullptr, want);
    releaseCom (want);
    IMFMediaType* got = nullptr;
    if (SUCCEEDED (r)) r = reader->GetCurrentMediaType ((DWORD) MF_SOURCE_READER_FIRST_AUDIO_STREAM, &got);
    if (FAILED (r)) { releaseCom (got); releaseCom (reader); error = hr ("no float sound", r); return false; }
    UINT32 ch = 0, sr = 0;
    got->GetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, &ch);
    got->GetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, &sr);
    releaseCom (got);
    if (ch == 0 || sr == 0) { releaseCom (reader); error = "no channels"; return false; }
    rate = (double) sr;
    left.clear(); right.clear();
    for (;;)
    {
        DWORD flags = 0; IMFSample* s = nullptr;
        r = reader->ReadSample ((DWORD) MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, nullptr, &flags, nullptr, &s);
        if (FAILED (r) || (flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0) { releaseCom (s); break; }
        if (s == nullptr) continue;
        IMFMediaBuffer* buf = nullptr;
        if (SUCCEEDED (s->ConvertToContiguousBuffer (&buf)))
        {
            BYTE* data = nullptr; DWORD len = 0;
            if (SUCCEEDED (buf->Lock (&data, nullptr, &len)))
            {
                const auto* f = reinterpret_cast<const float*> (data);
                const size_t frames = len / (sizeof (float) * ch);
                for (size_t i = 0; i < frames; ++i) { left.push_back (f[i * ch]); right.push_back (f[i * ch + (ch > 1 ? 1 : 0)]); }
                buf->Unlock();
            }
            releaseCom (buf);
        }
        releaseCom (s);
    }
    releaseCom (reader);
    if (left.empty()) { error = "no sound in the file"; return false; }
    return true;
}
bool VideoReader::next (std::vector<juce::uint8>& px, double& seconds)
{
    if (impl == nullptr || impl->reader == nullptr) return false;
    for (int tries = 0; tries < 64; ++tries)
    {
        DWORD flags = 0; LONGLONG ts = 0; IMFSample* s = nullptr;
        const HRESULT r = impl->reader->ReadSample ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr, &flags, &ts, &s);
        if (FAILED (r) || (flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0) { releaseCom (s); return false; }
        if (s == nullptr) continue;
        bool ok = false;
        IMFMediaBuffer* buf = nullptr;
        if (SUCCEEDED (s->ConvertToContiguousBuffer (&buf)))
        {
            BYTE* data = nullptr; DWORD len = 0;
            if (SUCCEEDED (buf->Lock (&data, nullptr, &len)))
            {
                px.assign ((size_t) (w * h * 4), 0);
                const bool up = impl->stride < 0;
                const LONG pitch = std::abs (impl->stride);
                for (int y = 0; y < h && (DWORD) ((y + 1) * pitch) <= len; ++y)
                    std::memcpy (px.data() + (size_t) (y * w * 4), data + (up ? (h - 1 - y) : y) * pitch, (size_t) w * 4);
                buf->Unlock();
                ok = true;
            }
            releaseCom (buf);
        }
        releaseCom (s);
        if (ok) { seconds = (double) ts / 1.0e7; return true; }
    }
    return false;
}
#else
// Linux: ffmpeg (LinuxExport.h)
struct VideoEncoder::Impl { sysenc::Mp4File mp4; };
VideoEncoder::VideoEncoder() : impl (std::make_unique<Impl>()) {}
VideoEncoder::~VideoEncoder() {}
bool VideoEncoder::isOpen() const { return impl->mp4.isOpen(); }
bool VideoEncoder::open (const juce::File& f, const Options& o, juce::String& e) { return impl->mp4.open (f, o, e); }
bool VideoEncoder::writeFrame (const juce::uint8* px, juce::int64) { return impl->mp4.writeFrame (px); }   // (the frames always come one after the other)
bool VideoEncoder::writeAudio (const float* l, const float* r, int n, juce::int64) { return impl->mp4.writeAudio (l, r, n); }
bool VideoEncoder::close (juce::String& e) { return impl->mp4.close (e); }
bool VideoEncoder::readBack (const juce::File&, int&, int&, std::vector<juce::uint8>&, double&, bool&, juce::String& e) { e = "Windows only"; return false; }
struct VideoReader::Impl {};
VideoReader::VideoReader() : impl (std::make_unique<Impl>()) {}
VideoReader::~VideoReader() {}
bool VideoReader::open (const juce::File&, juce::String& e) { e = "Windows only"; return false; }
bool VideoReader::next (std::vector<juce::uint8>&, double&) { return false; }
bool VideoReader::readAudio (const juce::File&, std::vector<float>&, std::vector<float>&, double&, juce::String& e) { e = "Windows only"; return false; }
#endif

//==============================================================================
juce::String testLinuxExport (const juce::File& folder, const juce::String& ffmpeg, const juce::String& lame)
{
    juce::String log;
    auto check = [&log] (const juce::String& what, bool ok, const juce::String& detail) { log << what << " (" << detail << ")" << (ok ? "  ok" : "  FAIL") << juce::newLine; };
   #if JUCE_WINDOWS
    AllocConsole();   // (a window program has no pipes to other programs without one)
   #endif
    folder.createDirectory();
    // ---- the sound: 3 s, 440 Hz left, 660 Hz right, in blocks of 512
    const int rate = 48000, total = rate * 3;
    std::vector<float> l ((size_t) total), r ((size_t) total);
    for (int i = 0; i < total; ++i) { l[(size_t) i] = 0.5f * (float) std::sin (6.283185307 * 440.0 * i / rate); r[(size_t) i] = 0.5f * (float) std::sin (6.283185307 * 660.0 * i / rate); }
    auto mp3Test = [&] (const juce::String& name, int kbps)
    {
        const auto f = folder.getChildFile (name);
        juce::String err, detail;
        bool ok = false;
        {
            sysenc::Mp3File m;
            ok = m.open (f, rate, kbps, err);
            for (int i = 0; ok && i < total; i += 512) ok = m.write (l.data() + i, r.data() + i, juce::jmin (512, total - i));
            ok = m.close() && ok;
        }
        detail << (int) f.getSize() << " bytes" << (err.isEmpty() ? "" : ", " + err);
        ok = ok && std::abs ((double) f.getSize() / (kbps * 1000.0 / 8.0 * 3.0) - 1.0) < 0.06;
       #if JUCE_WINDOWS
        std::vector<float> a, b; double sr = 0.0;
        if (VideoReader::readAudio (f, a, b, sr, err) && a.size() > (size_t) rate * 2)
        {
            auto crossings = [&] (const std::vector<float>& x) { int n = 0; for (size_t i = (size_t) rate / 2; i < (size_t) rate * 3 / 2; ++i) if (x[i] <= 0.0f && x[i + 1] > 0.0f) ++n; return n; };
            float peak = 0.0f; for (auto v : a) peak = juce::jmax (peak, std::abs (v));
            const int cl = crossings (a), cr = crossings (b);
            detail << ", " << juce::String (a.size() / sr, 2) << " s at " << (int) sr << " Hz, left " << cl << " Hz, right " << cr << " Hz, peak " << juce::String (peak, 2);
            ok = ok && (int) sr == rate && std::abs (cl - 440) < 3 && std::abs (cr - 660) < 3 && std::abs (peak - 0.5f) < 0.06f && std::abs (a.size() / sr - 3.0) < 0.12;
        }
        else { ok = false; detail << ", cannot be read: " << err; }
       #endif
        check ("MP3 " + name, ok, detail);
    };
    const juce::String wantedFfmpeg = ffmpeg.isEmpty() ? sysenc::ffmpegProgram() : ffmpeg;
    sysenc::ffmpegProgram() = "no-such-ffmpeg";
    if (lame.isNotEmpty()) sysenc::lameLibraries() = juce::StringArray { lame };
    mp3Test ("lame 320.mp3", 320);
    mp3Test ("lame 128.mp3", 128);
    const auto libs = sysenc::lameLibraries();
    sysenc::lameLibraries() = juce::StringArray { "no-such-lame" };
    {
        sysenc::Mp3File m; juce::String err;
        const bool opened = m.open (folder.getChildFile ("none.mp3"), rate, 192, err);
        check ("MP3 without LAME and ffmpeg says what to install", ! opened && err.contains ("libmp3lame0"), err.upToFirstOccurrenceOf (".", false, false));
        sysenc::Mp4File v; VideoEncoder::Options o; err.clear();
        const bool vo = v.open (folder.getChildFile ("none.mp4"), o, err);
        check ("video without ffmpeg says what to install", ! vo && err.contains ("apt install ffmpeg"), err.upToFirstOccurrenceOf (".", false, false));
    }
    sysenc::ffmpegProgram() = wantedFfmpeg;
    mp3Test ("ffmpeg it's 192.mp3", 192);
    sysenc::lameLibraries() = libs;
    // ---- the video: the upper half red, the lower half blue, a white square in the upper left corner
    for (int run = 0; run < 3; ++run)
    {
        VideoEncoder::Options o; o.width = run == 2 ? 720 : 640; o.height = run == 2 ? 1280 : 360; o.fps = run == 0 ? 60 : 30; o.videoKbps = 4000; o.audio = run != 1; o.sampleRate = rate;
        const auto f = folder.getChildFile (run == 0 ? "it's a video.mp4" : run == 1 ? "silent.mp4" : "tall.mp4");
        std::vector<juce::uint8> px ((size_t) (o.width * o.height * 4));
        for (int y = 0; y < o.height; ++y)
            for (int x = 0; x < o.width; ++x)
            {
                auto* p = px.data() + (size_t) ((y * o.width + x) * 4);
                const bool lower = y < o.height / 2, white = y >= o.height - 60 && x < 60;
                p[0] = white ? 255 : lower ? 230 : 20; p[1] = white ? 255 : 20; p[2] = white ? 255 : lower ? 20 : 230; p[3] = 255;
            }
        juce::String err;
        sysenc::Mp4File v;
        bool ok = v.open (f, o, err);
        const int per = rate / o.fps;
        for (int k = 0; ok && k < o.fps * 3; ++k) ok = v.writeFrame (px.data()) && v.writeAudio (l.data() + k * per, r.data() + k * per, per);
        ok = v.close (err) && ok;
        juce::String detail; detail << (int) (f.getSize() / 1024) << " KB" << (err.isEmpty() ? "" : ", " + err);
       #if JUCE_WINDOWS
        int w = 0, h = 0; std::vector<juce::uint8> first; double seconds = 0.0; bool hasAudio = false;
        const bool read = ok && VideoEncoder::readBack (f, w, h, first, seconds, hasAudio, err);
        bool upright = false;
        if (read && w >= o.width && h >= o.height)
        {
            auto at = [&] (int x, int y) { return first.data() + (size_t) ((y * w + x) * 4); };
            const auto *top = at (o.width / 2, 100), *bottom = at (o.width / 2, o.height - 20), *corner = at (30, 30);
            upright = top[2] > 180 && top[0] < 70 && bottom[0] > 180 && bottom[2] < 70 && corner[0] > 220 && corner[1] > 220 && corner[2] > 220;
            detail << ", red " << (int) top[2] << " " << (int) top[1] << " " << (int) top[0] << ", blue " << (int) bottom[2] << " " << (int) bottom[1] << " " << (int) bottom[0];
        }
        detail << ", " << w << " x " << h << ", " << juce::String (seconds, 2) << " s, sound " << (hasAudio ? "yes" : "no");
        ok = read && upright && hasAudio == o.audio && std::abs (seconds - 3.0) < 0.1;
       #endif
        const bool tidy = ! f.getSiblingFile ("." + f.getFileNameWithoutExtension() + ".picture.mp4").exists() && ! f.getSiblingFile ("." + f.getFileNameWithoutExtension() + ".sound.raw").exists();
        check ("video " + f.getFileName(), ok && tidy, detail);
    }
    return log;
}
} // namespace tk
