// System-Audio mitschneiden gibt es auf dem Mac noch nicht: das ginge ab macOS 14.2, braucht aber eine Freigabe des
// Benutzers, die der Host (die DAW) in seiner Info.plist ankündigen müsste. Windows: LoopbackCapture.cpp.

#include "LoopbackCapture.h"

namespace fhvis
{
    struct LoopbackCapture::Impl {};
    std::vector<LoopbackCapture::Device> LoopbackCapture::listDevices()   { return {}; }
    LoopbackCapture::LoopbackCapture() = default;
    LoopbackCapture::~LoopbackCapture() = default;
    bool LoopbackCapture::isRunning() const   { return false; }
    void LoopbackCapture::stop() {}
    bool LoopbackCapture::start (const juce::String&, Callback, juce::String& error)
    {
        error = "Recording the system audio is not available on macOS";
        return false;
    }
}
