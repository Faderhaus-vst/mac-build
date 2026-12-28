#pragma once

#include "PresetsPage.h"
#include "SoundAnalysis.h"
#include <atomic>

/**
    Klangkarte: alle Sounds aus Sample Packs und alle Presets aus Preset Packs auf einer Karte.

    Jeder Bereich (Kicks, Bass, Pads ...) ist eine Insel, jeder Punkt ein Klang (Kreis = Sound, Raute = Preset). Was ähnlich
    klingt, liegt nebeneinander. Klick spielt, Ziehen legt den Klang in die DAW oder das Preset ins Plugin.

    Sounds werden im Hintergrund gelesen (einmal je Datei, SoundAnalysis::Cache). Presets müssen dafür einmal über ihr Plugin
    aufgenommen werden; das startet erst auf Knopfdruck, weil es bei großen Sammlungen dauert.
*/
class SoundMapPage : public juce::Component,
                     public juce::SettableTooltipClient,
                     private juce::Timer
{
public:
    explicit SoundMapPage (PresetSounds&);
    ~SoundMapPage() override;

    void setDataFolder (const juce::File&);
    /** Woher die Klänge kommen. Liest beim nächsten Anzeigen neu ein (oder gleich, wenn die Seite offen ist). */
    void setSampleRoot (const juce::File&);
    std::function<const std::vector<PresetsPage::Loaded>&()> instruments;
    void sourcesChanged();

    void setSearch (const juce::String&);
    /** Zeigt die Presets eines Instruments, herangezoomt auf den Bereich. */
    void focusOn (const juce::String& instrumentId, const juce::String& area);

    std::function<void()> onOpenSamples, onOpenPresets;      // Knöpfe der leeren Seite

    bool isBusy() const { return busy; }
    int numSounds() const { return (int) items.size(); }
    /** Test und Seitenbilder: "area:<Name>", "select:<Name>", "record". */
    void openForTest (const juce::String&);

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;
    void lookAndFeelChanged() override { layerDirty = true; }
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent&, float) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct Item
    {
        juce::File file, sound;             // Sound oder Preset; sound = was gespielt und gemessen wird
        juce::String name, source, sourceId, area;
        bool preset = false;
    };
    struct Result
    {
        std::vector<Item> items;
        std::vector<juce::String> areas;    // Name je Gruppe
        SoundAnalysis::Layout layout;
        int unreadable = 0;
    };

    void rebuild();
    void take (std::shared_ptr<Result>);
    void record();
    void countMissing();

    bool shown (int item) const;
    void refilter();
    void showSourceMenu();
    juce::String sourceName() const;

    // Karte: Fensterkoordinaten <-> Kartenkoordinaten
    juce::Rectangle<float> mapArea() const, panelArea() const, nearRow (int) const, dragArea() const, waveArea() const, noticeArea() const;
    float baseScale() const;
    float scale() const { return baseScale() * zoom; }
    juce::Point<float> toScreen (SoundAnalysis::Point) const;
    SoundAnalysis::Point toMap (juce::Point<float>) const;
    float dotRadius() const;
    int itemAt (juce::Point<float>) const;
    int islandAt (juce::Point<float>) const;
    void clampView();
    void zoomBy (float factor, juce::Point<float> anchor);
    void glideTo (SoundAnalysis::Point, float newZoom);
    void focusIsland (int);

    void select (int item, bool play);
    void togglePlay();
    void startDrag (int item);
    void updateButtons();
    void paintLayer (juce::Graphics&);
    void paintPanel (juce::Graphics&);
    void paintDot (juce::Graphics&, int item, float size, float alpha) const;
    void timerCallback() override;

    PresetSounds& sounds;
    PreviewPlayer player;
    WaveformCache waves;
    SoundAnalysis::Cache cache;
    juce::File sampleRoot, favouritesFile;
    juce::StringArray favourites;

    std::vector<Item> items;
    std::vector<juce::String> areas;
    SoundAnalysis::Layout layout;
    std::vector<char> visible;              // je Klang: vom Filter gezeigt
    std::vector<int> visibleInIsland, near;
    int numVisible = 0, unreadable = 0;

    // Einlesen
    std::unique_ptr<juce::Thread> worker;
    bool dirty = true, busy = false;
    std::atomic<int> done { 0 }, total { 0 };
    int missing = 0, recordTotal = 0, recordDone = 0, recordFailed = 0, sinceRebuild = 0;
    bool recording = false;

    // Ansicht
    juce::String source = "all", search;    // all | sounds | presets | g:<Genre> | i:<Instrument>
    bool favouritesOnly = false;
    float zoom = 1.0f;
    SoundAnalysis::Point centre;
    int selected = -1, hovered = -1, hoveredIsland = -1, focused = -1;
    juce::Point<float> mouse;
    juce::String pendingInstrument, pendingArea;

    // Bewegung
    bool gliding = false, panning = false, dragging = false;
    float fromZoom = 1.0f, toZoom = 1.0f;
    SoundAnalysis::Point fromCentre, toCentre, panCentre;
    double glideStart = 0.0;
    int pressed = -1;
    juce::File playing;

    juce::Image layer;
    bool layerDirty = true;

    juce::TextButton sourceButton, favouritesButton, playButton, recordButton, samplesButton, presetsButton;
    IconButton zoomOut { L ("Kleiner", "Zoom out"), ds::Icon::close }, zoomIn { L ("Größer", "Zoom in"), ds::Icon::plus },
               fitButton { L ("Ganze Karte", "Whole map"), ds::Icon::refresh }, heart { L ("Favorit", "Favourite"), ds::Icon::close };

    JUCE_DECLARE_WEAK_REFERENCEABLE (SoundMapPage)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SoundMapPage)
};
