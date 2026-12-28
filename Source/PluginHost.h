#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

/** Lädt ein VST3 und macht Klang- und Bildaufnahmen davon. Läuft nur im Helfer-Prozess (PluginHelper), auf dem Message-Thread.
    Rückmeldung: leerer Text = fertig, sonst der Fehler. */
class PluginHost
{
public:
    using Done = std::function<void (const juce::String& error)>;

    PluginHost();
    ~PluginHost();

    void render (const juce::File& plugin, const juce::File& preset, const juce::String& area, const juce::File& target, Done);
    void takePicture (const juce::File& plugin, const juce::File& target, Done);

private:
    juce::String open (const juce::File&);
    void close();
    void warmUp (int stepsLeft, std::function<void()> then);
    juce::AudioBuffer<float> play (const juce::String& area, double seconds);
    void tryPicture (int attempt, juce::File target, Done);

    struct Playhead;
    class Window;
    juce::AudioPluginFormatManager formats;
    std::unique_ptr<Playhead> playhead;
    std::unique_ptr<juce::AudioPluginInstance> plugin;
    std::unique_ptr<Window> window;
    juce::File loaded;

    JUCE_DECLARE_WEAK_REFERENCEABLE (PluginHost)
};
