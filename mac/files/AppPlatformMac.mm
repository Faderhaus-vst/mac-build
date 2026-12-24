#include "Platform.h"

#include <unistd.h>

#ifdef FH_AUDIO_SPLITTER
 #include <juce_audio_devices/juce_audio_devices.h>
 #import <CoreAudio/CoreAudio.h>

namespace
{
    template <typename Value>
    bool read (AudioObjectID object, AudioObjectPropertySelector selector, AudioObjectPropertyScope scope, Value& value)
    {
        const AudioObjectPropertyAddress address { selector, scope, kAudioObjectPropertyElementMain };
        UInt32 size = sizeof (Value);
        return AudioObjectGetPropertyData (object, &address, 0, nullptr, &size, &value) == noErr;
    }

    juce::String nameOf (AudioDeviceID device)
    {
        CFStringRef name = nullptr;
        if (! read (device, kAudioObjectPropertyName, kAudioObjectPropertyScopeGlobal, name) || name == nullptr)
            return {};
        const auto result = juce::String::fromCFString (name);
        CFRelease (name);
        return result;
    }
}
#endif

/** macOS-Gegenstück zu Platform.cpp. Rahmen, Ecken und Verschieben des Fensters macht macOS. */
namespace Platform
{
   #ifdef FH_AUDIO_SPLITTER
    juce::String getDefaultOutputName()
    {
        AudioDeviceID device = 0;
        return read (kAudioObjectSystemObject, kAudioHardwarePropertyDefaultOutputDevice, kAudioObjectPropertyScopeGlobal, device) ? nameOf (device) : juce::String();
    }

    double getDeviceMixRate (const juce::String& name, bool)
    {
        const AudioObjectPropertyAddress address { kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
        UInt32 size = 0;
        if (AudioObjectGetPropertyDataSize (kAudioObjectSystemObject, &address, 0, nullptr, &size) != noErr)
            return 0.0;
        std::vector<AudioDeviceID> devices (size / sizeof (AudioDeviceID));
        if (devices.empty() || AudioObjectGetPropertyData (kAudioObjectSystemObject, &address, 0, nullptr, &size, devices.data()) != noErr)
            return 0.0;
        for (auto d : devices)
        {
            Float64 rate = 0.0;
            if (nameOf (d) == name && read (d, kAudioDevicePropertyNominalSampleRate, kAudioObjectPropertyScopeGlobal, rate))
                return rate;
        }
        return 0.0;
    }

    /** Audio-MIDI-Setup: Standardausgabe und Abtastraten. */
    void openSoundControlPanel()
    {
        juce::ChildProcess p;
        p.start (juce::StringArray { "/usr/bin/open", "-b", "com.apple.audio.AudioMIDISetup" });
        p.waitForProcessToFinish (5000);
    }

    void startWindowDrag (void*) {}
    void setRoundedCorners (void*) {}
   #else
    // Einen Token gibt es nur in alten Windows-Einstellungen; im Klartext speichern wir nichts
    juce::String protectString (const juce::String&)     { return {}; }
    juce::String unprotectString (const juce::String&)   { return {}; }
    int getProcessId()                                   { return (int) getpid(); }
   #endif
}
