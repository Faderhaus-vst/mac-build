#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <array>

/**
    Klangkarte: aus jedem Klang werden 32 Zahlen (Klangfarbe, Helligkeit, Rauschen, Verlauf). Ähnliche Zahlen = ähnlicher Klang.
    Gerechnet wird mit den ersten drei Sekunden, das dauert je Klang ein paar Millisekunden.
*/
namespace SoundAnalysis
{
    constexpr int numFeatures = 32;
    using Features = std::array<float, numFeatures>;

    /** False, wenn die Datei nicht lesbar oder stumm ist. Darf auf mehreren Threads zugleich laufen. */
    bool analyse (juce::AudioFormatManager&, const juce::File&, Features&);
    /** Dasselbe für Samples im Speicher (mono, 44,1 kHz). */
    bool analyse (std::vector<float> mono, Features&);

    /** Zwischenspeicher auf der Platte: jeder Klang wird nur einmal gerechnet (Pfad, Größe, Änderungszeit). */
    class Cache
    {
    public:
        void setFile (const juce::File& f) { file = f; }
        /** Liest die Datei beim ersten Aufruf. */
        void load();
        void save();
        bool find (const juce::String& key, Features&) const;
        void add (const juce::String& key, const Features&);
        static juce::String keyFor (const juce::File&);

    private:
        juce::File file;
        std::map<juce::String, Features> values;
        bool dirty = false, loaded = false;
        juce::CriticalSection lock;
    };

    //==============================================================================
    struct Point { float x = 0.0f, y = 0.0f; };
    struct Island { int group = 0; int count = 0; Point centre; float radius = 0.0f; };

    struct Layout
    {
        float width = 1000.0f, height = 1000.0f;
        std::vector<Island> islands;
        std::vector<Point> points;          // je Klang, gleiche Reihenfolge wie die Eingabe
        std::vector<Features> scaled;       // für nearest()
        std::vector<int> groups;
        float penalty = 0.0f;               // Aufschlag auf den Abstand, wenn der Bereich ein anderer ist
    };

    /** Ordnet Klänge an: jeder Bereich (group) wird eine Insel, ähnliche Bereiche liegen beieinander, in jeder Insel ähnliche Klänge.
        aspect = Breite / Höhe der Karte. Blockierend - im Hintergrund aufrufen. */
    Layout arrange (const std::vector<Features>&, const std::vector<int>& groups, float aspect, const std::function<bool()>& shouldStop = {});

    /** Die n ähnlichsten Klänge (nur solche, für die allowed wahr ist). */
    std::vector<int> nearest (const Layout&, int index, int n, const std::function<bool (int)>& allowed = {});
}
