#pragma once

#include "Installer.h"
#include <atomic>

/** "Plugin suchen…": findet Faderhaus-Produkte, die schon irgendwo liegen (z.B. früher von der Website geladen),
    damit nichts doppelt installiert wird. Sucht rekursiv in einem Ordner nach den Namen aus dem Katalog:
    VST3-Bundles (auch frühere Namen wie "PB Gain.vst3") und Programme (.exe von App/Standalone, auch frühere Orte).
    Läuft im Hintergrund; Verknüpfungen (Junctions/Symlinks) und System-Ordner werden übersprungen. */
namespace PluginFinder
{
    struct Found
    {
        juce::String productId;
        Installer::PartKind kind = Installer::PartKind::vst3;
        juce::File location;        // Bundle-Ordner bzw. .exe
        juce::String version;       // aus der Versions-Ressource, sonst moduleinfo.json; leer = unbekannt
        bool oldName = false;       // früherer Name (PB …, alter Programmname)
    };

    struct Control
    {
        std::atomic<bool> cancel { false };
        std::atomic<int> foldersScanned { 0 };
    };

    /** Durchsucht root bis maxDepth Ebenen tief (höchstens maxFolders Ordner). Nicht auf dem Message-Thread. */
    std::vector<Found> search (const juce::File& root, const std::vector<Product>& products, Control& control,
                               int maxDepth = 10, int maxFolders = 300000);

    /** Version eines gefundenen Teils: Versions-Ressource der DLL/.exe, bei VST3 sonst Contents/Resources/moduleinfo.json. */
    juce::String versionOf (Installer::PartKind, const juce::File& location);

    /** Ordner, die nie durchsucht werden (Windows, Papierkorb, …). */
    bool isSkippedFolder (const juce::File& folder);
}
