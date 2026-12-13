#pragma once
#include <juce_video/juce_video.h>
#include <atomic>
#include <vector>

// 0.3.234: the live camera (webcam) as a picture for the Visual synth.
// The camera is only ever opened by `start`, which the "Turn camera on" button calls: a song or a preset that uses the Camera scene shows
// "camera off" until then. It is closed again with `stop` (the button, or when the visual windows are closed).
// `start`, `stop` and `devices` are for the message thread; `fetch` and `active` for any thread.
namespace tk
{
// (Linux: JUCE has no camera there; `devices` is empty and `start` says so)
class VisCamera
   #if JUCE_USE_CAMERA
    : private juce::CameraDevice::Listener
   #endif
{
public:
    static VisCamera& get() { static VisCamera c; return c; }

   #if JUCE_USE_CAMERA
    static juce::StringArray devices() { return juce::CameraDevice::getAvailableDevices(); }
   #else
    static juce::StringArray devices() { return {}; }
   #endif

   #if ! JUCE_USE_CAMERA
    bool start (int) { error = "The camera is not available in this version (only on Windows)."; return false; }
    bool isOn() const { return false; }
    void stop()
    {
        const juce::ScopedLock sl (lock);
        if (! testing) { pixels.clear(); width = height = 0; }
    }
   #else
    bool start (int index)
    {
        stop();
        const auto names = devices();
        if (names.isEmpty()) { error = "No camera was found on this computer."; return false; }
        index = juce::jlimit (0, names.size() - 1, index);
        device.reset (juce::CameraDevice::openDevice (index, 640, 360, 1280, 720, true));
        if (device == nullptr)
        {
            error = "The camera could not be opened. Another program may be using it, or Windows does not allow apps to use the camera.";
            return false;
        }
        error.clear();
        chosen = index;
        device->onErrorOccurred = [this] (const juce::String& e) { error = e; };
        device->addListener (this);
        return true;
    }
    void stop()
    {
        if (device != nullptr) { device->removeListener (this); device.reset(); }
        const juce::ScopedLock sl (lock);
        if (! testing) { pixels.clear(); width = height = 0; }
    }

    bool isOn() const { return device != nullptr; }
   #endif
    int getChosen() const { return chosen; }
    juce::String getError() const { return error; }
    // True when there is a picture to draw
    bool active() const { const juce::ScopedLock sl (lock); return width > 0 && height > 0; }
    bool isTest() const { return testing; }

    // Copies the newest picture (RGBA, the bottom line first) when it is newer than `serial`
    bool fetch (juce::uint32& serial, std::vector<juce::uint8>& to, int& w, int& h) const
    {
        const juce::ScopedLock sl (lock);
        if (serial == count || width <= 0) return false;
        serial = count; to = pixels; w = width; h = height;
        return true;
    }

    // For the checks: a made-up picture in place of the camera (no camera is opened). An empty image ends it
    void setTestImage (const juce::Image& img)
    {
        testing = false;
        { const juce::ScopedLock sl (lock); pixels.clear(); width = height = 0; ++count; }
        if (! img.isValid()) return;
        store (img);
        testing = true;
    }

private:
    VisCamera() = default;
   #if JUCE_USE_CAMERA
    void imageReceived (const juce::Image& img) override { if (! testing) store (img); }
    std::unique_ptr<juce::CameraDevice> device;
   #endif
    void store (const juce::Image& img)
    {
        const int w = img.getWidth(), h = img.getHeight();
        if (w < 2 || h < 2) return;
        std::vector<juce::uint8> px ((size_t) w * (size_t) h * 4);
        {
            const juce::Image::BitmapData bits (img, juce::Image::BitmapData::readOnly);
            for (int y = 0; y < h; ++y)
            {
                auto* dst = px.data() + (size_t) (h - 1 - y) * (size_t) w * 4;   // (OpenGL counts the lines from the bottom)
                const auto* src = bits.getLinePointer (y);
                const bool grey = bits.pixelFormat == juce::Image::SingleChannel;
                for (int x = 0; x < w; ++x, src += bits.pixelStride)   // (in memory: blue, green, red)
                {
                    dst[x * 4 + 0] = src[grey ? 0 : 2]; dst[x * 4 + 1] = src[grey ? 0 : 1]; dst[x * 4 + 2] = src[0]; dst[x * 4 + 3] = 255;
                }
            }
        }
        const juce::ScopedLock sl (lock);
        pixels.swap (px); width = w; height = h; ++count;
    }

    mutable juce::CriticalSection lock;
    std::vector<juce::uint8> pixels;
    int width = 0, height = 0, chosen = 0;
    juce::uint32 count = 1;
    std::atomic<bool> testing { false };
    juce::String error;
};
} // namespace tk
