#pragma once

#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>

/**
    Welche Produkte der Launcher kennt. Kommt aus catalog.json (im Launcher-Repo, damit neue Plugins
    ohne neue Launcher-Version dazukommen können); eingebaute Fassung als Rückfallebene.

    Ein Produkt besteht aus bis zu drei Teilen:
      app        - eine .exe (Release-Datei ist die .exe selbst oder eine .zip mit der .exe)
      vst3       - ein VST3-Bundle (Release-Datei: .zip mit "<bundle>.vst3/...")
      standalone - Standalone-Version eines Plugins (.zip mit der .exe)
      au         - nur macOS, aus vst3 abgeleitet: Audio Unit für Logic und GarageBand (.zip mit "<bundle>.component/...")
*/
struct ProductPart
{
    juce::String asset;    // Name der Release-Datei
    juce::String folder;   // app/standalone: Unterordner in %LOCALAPPDATA%\Programs
    juce::String exe;      // app/standalone: Name der .exe
    juce::String bundle;   // vst3: Name des Bundles, z.B. "Microwave.vst3"
    juce::StringArray oldBundles;   // vst3: frühere Bundle-Namen ("PB Gain.vst3", "Noise Gate.vst3"), werden beim Installieren entfernt
    juce::StringArray oldInstalls;  // app/standalone: frühere Orte "Ordner/Name.exe" in %LOCALAPPDATA%\Programs ("Hummingbird/Hummingbird.exe");
                                    // zählen als installiert (Update wird angeboten) und werden nach der Installation entfernt

    bool isUsed() const noexcept { return asset.isNotEmpty(); }
};

struct Product
{
    juce::String id, name, description, repo;
    juce::String privateRepo;   // nur bis zum Go-live: altes privates Repo (altes Konto/...), siehe Distribution.h
    juce::String logo;   // Pfad zum Logo (SVG/PNG) im Repo, z.B. "assets/logo.svg"
    juce::String icon;   // optional: einheitliches Icon im öffentlichen Daten-Repo, z.B. "icons/v1/<id>.svg"; hat Vorrang vor logo
    juce::String category;              // Kategorie (Name oder Schlüssel aus "categories"), z.B. "Dynamik"
    juce::StringArray collections;      // ids aus "collections", z.B. "essentials"
    juce::String publisher { "Faderhaus" };
    juce::Colour colour { 0xff4fc3f7 };
    ProductPart app, vst3, standalone, au;
    bool comingSoon = false;   // "comingSoon": true - wird gezeigt, aber noch nicht geladen (kein Release, keine Updates);
                               // eine vorhandene Installation bleibt erkannt und startbar
};

/** Eine Collection (Paket mehrerer Produkte), z.B. "Essentials". */
struct Collection
{
    juce::String id, name, description;
    int order = 0;
};

/** Eine Kategorie: Überschrift auf der Produktseite und Ordner in FL Studios Plugin-Datenbank. */
struct Category
{
    juce::String key, name, flFolder;   // name: in der App-Sprache
    int order = 0;
    juce::String originalName;          // "name" aus catalog.json (Deutsch), Produkte verweisen darauf
};

namespace Catalog
{
    /** Collections und Kategorien aus catalog.json, nach "order" sortiert (fehlen sie: leer). */
    struct Meta
    {
        std::vector<Collection> collections;
        std::vector<Category> categories;

        /** Kategorie eines Produkts (passt Name oder Schlüssel), sonst nullptr. */
        const Category* categoryOf (const Product&) const;
    };

    Meta parseMeta (const juce::String& json);

    /** Liest catalog.json. Bei Fehler leer, mit Fehlertext in error. */
    std::vector<Product> parse (const juce::String& json, juce::String* error = nullptr);

    /** Eingebaute Fassung (identisch mit catalog.json im Repo zum Zeitpunkt des Builds). */
    juce::String builtInJson();
}
