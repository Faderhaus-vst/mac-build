#pragma once

#include "Shell.h"
#include <set>

/**
    Studio Elements: Übersicht über alle VST-Plugins auf diesem PC - auch fremde.

    Quellen:
      - VST3-Ordner (eigener, Programme, Common Files): Bundles mit moduleinfo.json (Hersteller, Kategorie)
        und, falls vorhanden, dem Vorschaubild aus Contents/Resources/Snapshots
      - die Plugin-Liste von Vocal Chain (kennt auch VST2-Plugins mit Hersteller)
*/
class StudioPage : public juce::Component,
                   public juce::SettableTooltipClient,
                   private juce::Thread
{
public:
    struct Plugin
    {
        juce::String name, vendor, format, category;
        juce::File file;
        juce::Image icon;          // Vorschaubild des Herstellers, falls vorhanden
        juce::String ourProductId; // eigenes Produkt -> unser Logo
    };

    StudioPage();
    ~StudioPage() override;

    /** Neu einlesen (im Hintergrund). ourBundles: Bundle-/Dateiname -> Produkt-id. */
    void rescan (std::map<juce::String, juce::String> ourBundles);
    /** VST2-Ordner, die beim Scan mit durchsucht werden (*.dll). */
    void setVst2Folders (const juce::Array<juce::File>& folders) { vst2Folders = folders; }
    bool isScanning() const { return scanning; }
    bool hasScanned() const { return scannedOnce; }
    int countFormat (const juce::String& format) const;
    /** Dateien aller gefundenen Plugins (.vst3-Bundles, VST2-.dll). */
    juce::Array<juce::File> getPluginFiles() const
    {
        juce::Array<juce::File> files;
        for (auto& p : plugins)
            files.add (p.file);
        return files;
    }
    std::function<void()> onScanFinished;
    void setLogos (const std::map<juce::String, std::shared_ptr<juce::Drawable>>* l) { logos = l; repaint(); }
    /** Farben der eigenen Produkte (für die Mini-Vorschau). */
    void setProductColours (std::map<juce::String, juce::Colour> c) { ourColours = std::move (c); repaint(); }
    void setSearch (const juce::String&);
    /** Seitenbilder: Hersteller-Filter setzen. */
    void setVendorFilter (const juce::String& vendor) { vendorFilter.setValue (vendor); filtersChanged(); }
    std::function<void()> onLayoutChanged;

    int getIdealHeight (int width) const;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    void run() override;
    void filtersChanged();
    std::vector<int> visible() const;
    void layoutTiles();

    std::vector<Plugin> plugins;
    std::map<juce::String, juce::String> ours;
    const std::map<juce::String, std::shared_ptr<juce::Drawable>>* logos = nullptr;
    juce::String search;
    bool scanning = false, scannedOnce = false;
    juce::Array<juce::File> vst2Folders;

    FilterPill formatFilter { { L ("Alle Formate", "All formats"), "VST3", "VST2" }, "Format" },
               vendorFilter { { L ("Alle Hersteller", "All vendors") }, L ("Hersteller", "Vendor") };
    juce::TextButton rescanButton { L ("Neu einlesen", "Rescan") }, resetLink { L ("Filter zurücksetzen", "Reset filters") };

    std::map<juce::String, juce::Colour> ourColours;
    juce::Rectangle<int> countsArea;
    std::vector<juce::Rectangle<int>> tileBounds;
    std::vector<int> tileIndex;
    int hovered = -1;
};
