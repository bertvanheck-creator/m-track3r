#pragma once
// MP3 and video export of the Linux version (0.3.256). Windows has its own encoders (Media Foundation, see Mp3Writer.h and VideoEncoder.cpp); here
//   MP3:    the LAME library of the system (libmp3lame.so.0, on nearly every desktop), loaded while the program runs; without it: ffmpeg
//   video:  the ffmpeg program of the system: the pictures go to it through a pipe, the sound is added at the end
// Nothing here is Linux only, so that --test-linux-export can try it on Windows too (with the ffmpeg.exe and libmp3lame.dll it is given).
#include <juce_core/juce_core.h>
#include <cstdio>
#include <vector>
#include "VideoEncoder.h"
#if ! JUCE_WINDOWS
 #include <csignal>
 #include <sys/wait.h>
#endif

namespace tk
{
namespace sysenc
{
// What is looked for (the tests give other names)
#if JUCE_MAC
// (a program started from the Finder does not see the PATH of the Terminal: Homebrew's folders are looked in by name)
inline juce::String macTool (const char* name)
{
    for (const char* dir : { "/opt/homebrew/bin/", "/usr/local/bin/", "/opt/local/bin/" })
        if (juce::File (juce::String (dir) + name).existsAsFile()) return juce::String (dir) + name;
    return name;
}
inline juce::String& ffmpegProgram() { static juce::String p (macTool ("ffmpeg")); return p; }
inline juce::StringArray& lameLibraries() { static juce::StringArray p { "/opt/homebrew/lib/libmp3lame.dylib", "/usr/local/lib/libmp3lame.dylib", "/opt/local/lib/libmp3lame.dylib", "libmp3lame.0.dylib", "libmp3lame.dylib" }; return p; }
#else
inline juce::String& ffmpegProgram() { static juce::String p ("ffmpeg"); return p; }
inline juce::StringArray& lameLibraries() { static juce::StringArray p { "libmp3lame.so.0", "libmp3lame.so" }; return p; }
#endif

// One word of a command line, safe for the shell
inline juce::String quoted (const juce::String& s)
{
   #if JUCE_WINDOWS
    return "\"" + s + "\"";
   #else
    return "'" + s.replace ("'", "'\\''") + "'";
   #endif
}
inline juce::String quoted (const juce::File& f) { return quoted (f.getFullPathName()); }

// A program that gets its input from us
class Pipe
{
public:
    ~Pipe() { close(); }
    bool open (const juce::String& command)
    {
        close();
       #if JUCE_WINDOWS
        f = _wpopen (("\"" + command + "\"").toWideCharPointer(), L"wb");   // (cmd.exe takes the outer quotes off)
       #else
        // (a program that stops early must not take us with it: the write fails instead)
        static const bool once = [] { std::signal (SIGPIPE, SIG_IGN); return true; }();
        juce::ignoreUnused (once);
       #if JUCE_MAC
        f = popen (command.toRawUTF8(), "w");    // (macOS knows no "e")
       #else
        f = popen (command.toRawUTF8(), "we");   // (e: other programs that we start do not keep the pipe open)
       #endif
       #endif
        return f != nullptr;
    }
    bool isOpen() const { return f != nullptr; }
    bool write (const void* data, size_t bytes) { return f != nullptr && std::fwrite (data, 1, bytes, f) == bytes; }
    int close()   // the exit code of the program (0 = all went well, 127 = not found)
    {
        if (f == nullptr) return -1;
       #if JUCE_WINDOWS
        const int r = _pclose (f);
        f = nullptr;
        return r;
       #else
        const int r = pclose (f);
        f = nullptr;
        return r == -1 ? 255 : WIFEXITED (r) ? WEXITSTATUS (r) : 255;
       #endif
    }
private:
    FILE* f = nullptr;
};

inline juce::File tempLog() { return juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("m-track3r-ffmpeg", ".txt", false); }

// Runs ffmpeg to its end
inline int runFfmpeg (const juce::String& arguments, const juce::File& log)
{
    Pipe p;
    if (! p.open (quoted (ffmpegProgram()) + " -hide_banner -loglevel error -nostdin -y " + arguments + " 2> " + quoted (log))) return 127;
    return p.close();
}

// Can this ffmpeg make that? (really tried: a listed encoder may still miss its library)
inline bool canEncodeVideo (const juce::String& codec)
{
    const auto log = tempLog();
    const int r = runFfmpeg ("-f lavfi -i color=black:s=320x240:r=30:d=0.2 -pix_fmt yuv420p -c:v " + codec + " -f null -", log);
    log.deleteFile();
    return r == 0;
}
inline bool canEncodeMp3()
{
    const auto log = tempLog();
    const int r = runFfmpeg ("-f lavfi -i anullsrc=r=44100:cl=stereo -t 0.2 -c:a libmp3lame -f null -", log);
    log.deleteFile();
    return r == 0;
}
inline bool hasFfmpeg()
{
    const auto log = tempLog();
    const int r = runFfmpeg ("-f lavfi -i anullsrc=r=44100:cl=stereo -t 0.1 -f null -", log);
    log.deleteFile();
    return r == 0;
}

// The last line ffmpeg complained with
inline juce::String complaint (const juce::File& log)
{
    auto lines = juce::StringArray::fromLines (log.loadFileAsString());
    lines.trim();
    lines.removeEmptyStrings();
    return lines.isEmpty() ? juce::String() : lines[lines.size() - 1].substring (0, 300);
}

//==============================================================================
// An MP3 file made by LAME (or ffmpeg)
class Mp3File
{
public:
    ~Mp3File() { close(); }
    bool open (const juce::File& file, int sampleRate, int kbps, juce::String& err)
    {
        close();
        failed = false;
        file.deleteFile();
        if (openLame (file, sampleRate, kbps)) return true;
        if (failed) { err = "Could not create " + file.getFullPathName(); return false; }
        if (canEncodeMp3())
        {
            log = tempLog();
            if (pipe.open (quoted (ffmpegProgram()) + " -hide_banner -loglevel error -y -f f32le -ar " + juce::String (sampleRate) + " -ac 2 -i pipe:0 -c:a libmp3lame -b:a "
                           + juce::String (kbps) + "k -f mp3 " + quoted (file) + " 2> " + quoted (log)))
                return true;
        }
        err = "MP3 export needs the LAME library, which is not on this computer. Install it and try again:\n\n"
              "Ubuntu, Debian, Mint:  sudo apt install libmp3lame0\nFedora:  sudo dnf install lame-libs\nArch:  sudo pacman -S lame\n\nOr choose WAV in the export settings.";
        return false;
    }
    bool write (const float* l, const float* r, int n)
    {
        if (n <= 0 || failed) return false;
        both.resize ((size_t) n * 2);
        if (lame != nullptr)
        {
            for (int i = 0; i < n; ++i) { both[(size_t) i] = juce::jlimit (-1.0f, 1.0f, l[i]); both[(size_t) (n + i)] = juce::jlimit (-1.0f, 1.0f, r[i]); }
            packet.resize ((size_t) (n + n / 4 + 7200));
            const int bytes = api.encode (lame, both.data(), both.data() + n, n, packet.data(), (int) packet.size());
            if (bytes < 0 || (bytes > 0 && ! out->write (packet.data(), (size_t) bytes))) failed = true;
            return ! failed;
        }
        if (! pipe.isOpen()) return false;
        for (int i = 0; i < n; ++i) { both[(size_t) i * 2] = juce::jlimit (-1.0f, 1.0f, l[i]); both[(size_t) i * 2 + 1] = juce::jlimit (-1.0f, 1.0f, r[i]); }
        if (! pipe.write (both.data(), both.size() * sizeof (float))) failed = true;
        return ! failed;
    }
    bool close()
    {
        bool ok = ! failed;
        if (lame != nullptr)
        {
            packet.resize (7200);
            int bytes = api.flush (lame, packet.data(), (int) packet.size());
            ok = ok && bytes >= 0 && (bytes == 0 || out->write (packet.data(), (size_t) bytes));
            // the first frame tells the exact length; LAME left room for it at the start of the file
            const size_t need = api.tagFrame (lame, nullptr, 0);
            if (ok && need > 0 && need < 65536)
            {
                packet.resize (need);
                const size_t got = api.tagFrame (lame, packet.data(), packet.size());
                if (got > 0 && got <= packet.size() && out->setPosition (0)) ok = out->write (packet.data(), got);
            }
            out->flush();
            ok = ok && out->getStatus().wasOk();
            out.reset();
            api.closeFn (lame);
            lame = nullptr;
            library.close();
        }
        if (pipe.isOpen())
        {
            ok = pipe.close() == 0 && ok;
            log.deleteFile();
        }
        failed = false;
        return ok;
    }

private:
    using Lame = void*;
    struct Api
    {
        Lame (*init)() = nullptr;
        int (*setInRate) (Lame, int) = nullptr;
        int (*setOutRate) (Lame, int) = nullptr;
        int (*setChannels) (Lame, int) = nullptr;
        int (*setBitrate) (Lame, int) = nullptr;
        int (*setQuality) (Lame, int) = nullptr;
        int (*setMode) (Lame, int) = nullptr;
        int (*initParams) (Lame) = nullptr;
        int (*encode) (Lame, const float*, const float*, int, unsigned char*, int) = nullptr;   // (floats of -1 .. 1; LAME 3.99, 2011, and later)
        int (*flush) (Lame, unsigned char*, int) = nullptr;
        size_t (*tagFrame) (Lame, unsigned char*, size_t) = nullptr;
        int (*closeFn) (Lame) = nullptr;
    };
    template <typename F> bool find (F& f, const char* name) { f = reinterpret_cast<F> (library.getFunction (name)); return f != nullptr; }

    bool openLame (const juce::File& file, int sampleRate, int kbps)
    {
        bool loaded = false;
        for (auto& name : lameLibraries()) if (library.open (name)) { loaded = true; break; }
        if (! loaded) return false;
        if (! (find (api.init, "lame_init") && find (api.setInRate, "lame_set_in_samplerate") && find (api.setOutRate, "lame_set_out_samplerate")
               && find (api.setChannels, "lame_set_num_channels") && find (api.setBitrate, "lame_set_brate") && find (api.setQuality, "lame_set_quality")
               && find (api.setMode, "lame_set_mode") && find (api.initParams, "lame_init_params") && find (api.encode, "lame_encode_buffer_ieee_float")
               && find (api.flush, "lame_encode_flush") && find (api.tagFrame, "lame_get_lametag_frame") && find (api.closeFn, "lame_close")))
        { library.close(); return false; }
        lame = api.init();
        if (lame == nullptr) { library.close(); return false; }
        api.setInRate (lame, sampleRate);
        api.setOutRate (lame, sampleRate);
        api.setChannels (lame, 2);
        api.setBitrate (lame, kbps);
        api.setQuality (lame, 2);
        api.setMode (lame, 1);   // joint stereo
        if (api.initParams (lame) < 0) { api.closeFn (lame); lame = nullptr; library.close(); return false; }
        out = std::make_unique<juce::FileOutputStream> (file);
        if (out->failedToOpen()) { out.reset(); api.closeFn (lame); lame = nullptr; library.close(); failed = true; return false; }
        return true;
    }

    juce::DynamicLibrary library;
    Api api;
    Lame lame = nullptr;
    std::unique_ptr<juce::FileOutputStream> out;
    Pipe pipe;
    juce::File log;
    std::vector<float> both;
    std::vector<unsigned char> packet;
    bool failed = false;
};

//==============================================================================
// An MP4 file (H.264 + AAC) made by ffmpeg. The pictures are 32-bit BGRA, bottom row first, one after the other; the sound waits in a file next to the
// video until the last picture is in.
class Mp4File
{
public:
    ~Mp4File() { if (isOpen()) { juce::String e; close (e); } }
    bool isOpen() const { return pipe.isOpen(); }
    bool open (const juce::File& f, const VideoEncoder::Options& options, juce::String& error)
    {
        o = options;
        file = f;
        if (! hasFfmpeg())
        {
            error = "Video export needs the program ffmpeg, which is not on this computer. Install it and try again:\n\n"
                    "Ubuntu, Debian, Mint:  sudo apt install ffmpeg\nFedora:  sudo dnf install ffmpeg-free\nArch:  sudo pacman -S ffmpeg";
            return false;
        }
        juce::String codec;
        for (auto* c : { "libx264", "libopenh264", "mpeg4" }) if (canEncodeVideo (c)) { codec = c; break; }
        if (codec.isEmpty()) { error = "The ffmpeg of this computer has no encoder for MP4 video"; return false; }

        file.getParentDirectory().createDirectory();
        file.deleteFile();
        picture = file.getSiblingFile ("." + file.getFileNameWithoutExtension() + ".picture.mp4");
        sound = file.getSiblingFile ("." + file.getFileNameWithoutExtension() + ".sound.raw");
        picture.deleteFile();
        sound.deleteFile();
        if (o.audio)
        {
            pcmOut = std::make_unique<juce::FileOutputStream> (sound);
            if (pcmOut->failedToOpen()) { pcmOut.reset(); error = "Cannot write to " + file.getParentDirectory().getFullPathName(); return false; }
        }
        log = tempLog();
        const int kbps = juce::jmax (500, o.videoKbps);
        juce::String cmd = quoted (ffmpegProgram()) + " -hide_banner -loglevel error -y -f rawvideo -pixel_format bgra -video_size " + juce::String (o.width) + "x" + juce::String (o.height)
                         + " -framerate " + juce::String (o.fps) + " -i pipe:0 -an -vf vflip,scale=out_color_matrix=bt709:out_range=tv,format=yuv420p"
                         + " -colorspace bt709 -color_primaries bt709 -color_trc bt709 -color_range tv -c:v " + codec;
        if (codec == "libx264") cmd << " -preset fast -profile:v high";
        cmd << " -b:v " << kbps << "k -maxrate " << kbps * 3 / 2 << "k -bufsize " << kbps * 2 << "k -g " << o.fps * 2 << " -f mp4 " << quoted (picture) << " 2> " << quoted (log);
        if (! pipe.open (cmd)) { pcmOut.reset(); tidy(); error = "ffmpeg could not be started"; return false; }
        return true;
    }
    bool writeFrame (const juce::uint8* bgra) { return pipe.write (bgra, (size_t) o.width * (size_t) o.height * 4); }
    bool writeAudio (const float* l, const float* r, int n)
    {
        if (! isOpen()) return false;
        if (pcmOut == nullptr || n <= 0) return true;
        pcm.resize ((size_t) n * 2);
        for (int i = 0; i < n; ++i)
        {
            pcm[(size_t) i * 2]     = (juce::int16) juce::jlimit (-32767, 32767, juce::roundToInt (l[i] * 32767.0f));
            pcm[(size_t) i * 2 + 1] = (juce::int16) juce::jlimit (-32767, 32767, juce::roundToInt (r[i] * 32767.0f));
        }
        return pcmOut->write (pcm.data(), pcm.size() * sizeof (juce::int16));
    }
    bool close (juce::String& error)
    {
        if (! isOpen()) return false;
        bool soundOk = true, anySound = false;
        if (pcmOut != nullptr)
        {
            pcmOut->flush();
            soundOk = pcmOut->getStatus().wasOk();
            anySound = pcmOut->getPosition() > 0;
            pcmOut.reset();
        }
        bool ok = pipe.close() == 0 && picture.getSize() > 0;
        if (ok && ! soundOk) { ok = false; error = "The sound of the video could not be written (is the disk full?)"; }
        else if (ok)
        {
            const juce::String in = anySound ? " -f s16le -ar " + juce::String (o.sampleRate) + " -ac 2 -i " + quoted (sound) + " -map 0:v -map 1:a -c:v copy -c:a aac -b:a "
                                                   + juce::String (o.audioBytesPerSecond * 8 / 1000) + "k"
                                             : juce::String (" -map 0:v -c:v copy");
            ok = runFfmpeg ("-i " + quoted (picture) + in + " -movflags +faststart -f mp4 " + quoted (file), log) == 0 && file.getSize() > 0;
        }
        if (! ok && error.isEmpty())
        {
            const auto why = complaint (log);
            error = "The video file could not be finished" + (why.isEmpty() ? juce::String() : ": " + why);
        }
        if (! ok) file.deleteFile();
        tidy();
        return ok;
    }

private:
    void tidy() { picture.deleteFile(); sound.deleteFile(); log.deleteFile(); }
    VideoEncoder::Options o;
    juce::File file, picture, sound, log;
    Pipe pipe;
    std::unique_ptr<juce::FileOutputStream> pcmOut;
    std::vector<juce::int16> pcm;
};
} // namespace sysenc

// dev (--test-linux-export): both exporters above, tried on this computer
juce::String testLinuxExport (const juce::File& folder, const juce::String& ffmpeg, const juce::String& lame);
} // namespace tk
