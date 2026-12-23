#pragma once

#include "Catalog.h"
#include "GitHub.h"
#include "Installer.h"

/** Zustand eines Produkts: Katalogeintrag, Installation, neuestes Release, letzte Pushes. */
struct ProductEntry
{
    Product product;
    Installer::Installed installed;
    std::optional<GitHub::Release> release;
    std::vector<GitHub::Commit> commits;
    juce::String message;            // Status / Fehler
    bool isError = false, busy = false, checking = false;
    bool noAccess = false;           // Token sieht das Repo nicht
    bool otherSystemOnly = false;    // Release gibt es, aber ohne Datei für dieses System (Linux)
    float progress = -1.0f;          // >= 0 während des Downloads

    bool hasUpdate() const;
    bool canInstall() const          { return release.has_value() && ! busy; }

    /** Text und Zustand des Hauptknopfs (Installieren / Aktualisieren / Starten / Aktuell). */
    struct Action { juce::String text; bool enabled = true, primary = false; };
    Action primaryAction() const;
};
