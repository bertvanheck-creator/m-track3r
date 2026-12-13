#pragma once
#include <juce_core/juce_core.h>
#include <memory>
#include <vector>

// An MP4 file with H.264 video and AAC sound, written by Windows Media Foundation (0.3.228, the video export of the Visual synth); Linux: by ffmpeg (LinuxExport.h).
// Every call of one encoder must come from the same thread. The frames are 32-bit BGRA, bottom row first (as glReadPixels gives them).
namespace tk
{
class VideoEncoder
{
public:
    struct Options
    {
        int width = 1920, height = 1080, fps = 60;
        int videoKbps = 12000;
        bool audio = true;
        int sampleRate = 48000;
        int audioBytesPerSecond = 24000;   // 24000 = 192 kbit/s, the most the AAC encoder of Windows makes
    };
    VideoEncoder();
    ~VideoEncoder();
    bool open (const juce::File& file, const Options& o, juce::String& error);
    bool writeFrame (const juce::uint8* bgraBottomUp, juce::int64 frameIndex);
    bool writeAudio (const float* l, const float* r, int n, juce::int64 startSample);
    bool close (juce::String& error);
    bool isOpen() const;

    // (tests) The first picture of a video file, decoded again by Media Foundation: BGRA, top row first; and the length in seconds
    static bool readBack (const juce::File& file, int& w, int& h, std::vector<juce::uint8>& firstFrame, double& seconds, bool& hasAudio, juce::String& error);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

// (dev, 0.3.249: the promo film) The pictures of a video file one after the other, decoded by Media Foundation: BGRA, top row first.
class VideoReader
{
public:
    VideoReader();
    ~VideoReader();
    bool open (const juce::File& file, juce::String& error);
    bool next (std::vector<juce::uint8>& bgra, double& seconds);   // false at the end
    int width() const { return w; }
    int height() const { return h; }
    // The sound of any file Windows can play (MP3, AAC, WAV ...), decoded to two channels of floats at its own rate
    static bool readAudio (const juce::File& file, std::vector<float>& left, std::vector<float>& right, double& sampleRate, juce::String& error);
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
    int w = 0, h = 0;
};
} // namespace tk
