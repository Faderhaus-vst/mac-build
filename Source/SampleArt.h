#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** Bilder der Sample-Bibliothek: Icons für die Ordner (Kick, Hi Hat, Mikro ...) und Cover-Bilder für die Genres. */
namespace SampleArt
{
    /** Outline-Icon passend zum Ordnernamen ("Hi Hats", "Kick", "808s" ...), Raster 20 x 20 wie das Designsystem. */
    void drawAreaIcon (juce::Graphics&, const juce::String& areaName, juce::Rectangle<float>, juce::Colour);

    /** Farbe eines Bereichs in Preset Packs und Klangkarte ("Kicks", "Pads" ...); Unbekanntes bekommt eine ruhige eigene. */
    juce::Colour areaColour (const juce::String& areaName);

    /** Icon eines Preset-Bereichs (Keys, Plucks, Leads, Pads ...); andere Namen wie drawAreaIcon. */
    void drawPresetIcon (juce::Graphics&, const juce::String& areaName, juce::Rectangle<float>, juce::Colour);

    /** Grundfarbe eines Genres (bekannte Genres haben feste Farben, sonst aus dem Namen). */
    juce::Colour genreColour (const juce::String& genre);

    /** Cover-Bild eines Genres (Handoff Genre-Cover): 33 bekannte Genres als SVG, eigene aus dem Namen erzeugt.
        Mittig zugeschnitten wie object-fit: cover, ohne runde Ecken (die setzt die Kachel). */
    juce::Image genreCover (const juce::String& genre, int width, int height);

    /** SVG-Cover eines bekannten Genres oder nullptr (dann wird es aus dem Namen erzeugt). */
    const juce::Drawable* knownGenreCover (const juce::String& genre);
    int knownGenreCoverCount();
}
