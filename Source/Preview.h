#pragma once

#include "PluginHelper.h"
#include "UiCommon.h"
#include <juce_audio_utils/juce_audio_utils.h>

/** Vorhören und Wellenformen für Preset Packs und Klangkarte (Sample Packs hat beides schon selbst). */
struct Waveform
{
    std::vector<float> peaks;       // 0..1
    double seconds = 0.0;
    bool ready = false;

    /** Balken; played 0..1 = Anteil in Farbe, darunter 0 = alles in Farbe. */
    void draw (juce::Graphics&, juce::Rectangle<float>, juce::Colour, float played, juce::Colour rest) const;
};

/** Liest Wellenformen im Hintergrund und behält sie. */
class WaveformCache
{
public:
    WaveformCache();
    ~WaveformCache();

    const Waveform& get (const juce::File&);
    void forget (const juce::File& f) { waves.erase (f.getFullPathName()); }
    std::function<void()> onReady;

private:
    juce::AudioFormatManager formats;
    std::map<juce::String, Waveform> waves;
    juce::ThreadPool pool { juce::ThreadPoolOptions().withThreadName ("Wellenform").withNumberOfThreads (1) };
    JUCE_DECLARE_WEAK_REFERENCEABLE (WaveformCache)
};

/** Spielt eine Datei über den Standardausgang. */
class PreviewPlayer : private juce::Timer
{
public:
    PreviewPlayer();
    ~PreviewPlayer() override;

    /** Leer = läuft, sonst Fehlertext. */
    juce::String play (const juce::File&);
    void stop();
    juce::File current() const { return file; }
    /** 0..1, unter 0 = spielt nicht. */
    float position() const;
    std::function<void()> onChange;

private:
    void timerCallback() override;

    juce::AudioDeviceManager device;
    juce::AudioFormatManager formats;
    juce::AudioSourcePlayer player;
    juce::AudioTransportSource transport;
    std::unique_ptr<juce::AudioFormatReaderSource> source;
    bool open = false;
    juce::File file;
};

/** Klänge der Presets: einmal über das Plugin aufgenommen, dann als .ogg im Zwischenspeicher (App-Daten, nicht im Preset-Ordner). */
class PresetSounds
{
public:
    explicit PresetSounds (PluginHelper& h) : helper (h) {}

    void setFolder (const juce::File& f) { folder = f; }

    enum class State { none, waiting, ready, failed };
    State stateOf (const juce::File& preset) const;
    juce::String errorOf (const juce::File& preset) const;
    /** Aufnahme zu einem Preset (vorhanden, wenn stateOf == ready). Geändertes Preset = neue Aufnahme. */
    juce::File soundFor (const juce::File& preset) const;

    /** Aufnehmen, wenn nötig. done kommt immer (auch sofort). */
    void request (const juce::File& preset, const juce::File& plugin, const juce::String& area, bool urgent, std::function<void (bool ok)> done = {});
    void cancelBackground();

    std::function<void()> onChange;

private:
    juce::String keyOf (const juce::File& preset) const;

    PluginHelper& helper;
    juce::File folder;
    std::set<juce::String> waiting;
    std::map<juce::String, juce::String> failed;
    mutable std::map<juce::String, std::pair<juce::int64, juce::String>> keys;   // Pfad -> (Änderungszeit, Schlüssel)
    JUCE_DECLARE_WEAK_REFERENCEABLE (PresetSounds)
};
