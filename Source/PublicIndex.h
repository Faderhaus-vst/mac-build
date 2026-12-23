#pragma once

#include "GitHub.h"
#include <map>

/**
    Öffentlicher Versions-Index (versions.json) und Neuigkeiten (news.json) im Repo Faderhaus-vst/faderhaus.
    Ersetzt im öffentlichen Modus die ~80 API-Abfragen pro Start durch zwei Rohdateien.

    versions.json (erzeugt von tools/update-index.ps1):
    {
      "format": 1,
      "generated": "2026-11-23T12:00:00Z",
      "products": [
        { "id": "pb-eq", "repo": "Faderhaus-vst/pb-eq", "version": "1.2.0", "tag": "v1.2.0",
          "date": "2026-11-20T10:00:00Z", "url": "https://github.com/Faderhaus-vst/pb-eq/releases/tag/v1.2.0",
          "notes": "Deutsch", "notes_en": "English",
          "assets": [ { "name": "PB.EQ.vst3.zip", "size": 123456,
                        "url": "https://github.com/Faderhaus-vst/pb-eq/releases/download/v1.2.0/PB.EQ.vst3.zip" } ] }
      ]
    }

    news.json (von Hand, optional):
    { "format": 1, "items": [ { "date": "2026-11-23", "product": "pb-eq", "title": "…", "title_en": "…",
                                "text": "…", "text_en": "…", "url": "https://…" } ] }
*/
namespace PublicIndex
{
    struct Index
    {
        std::map<juce::String, GitHub::Release> releases;   // nach Produkt-id ("faderhaus" = Faderhaus selbst)
        juce::Time generated;

        const GitHub::Release* find (const juce::String& id) const;
    };

    /** Liest versions.json. false + Fehlertext, wenn unbrauchbar. Notizen in beiden Sprachen (notes / notes_en),
        angezeigt wird Release::localNotes(). */
    bool parseVersions (const juce::String& json, Index& out, juce::String* error = nullptr);

    struct News
    {
        juce::String productId, title, titleEn, text, textEn, url;
        juce::Time date;

        /** In der aktuellen App-Sprache (fehlt eine Sprache, gilt die andere). */
        juce::String localTitle() const;
        juce::String localText() const;
    };

    /** Liest news.json (fehlerhafte Einträge werden übersprungen). Beide Sprachen, Auswahl beim Anzeigen. */
    std::vector<News> parseNews (const juce::String& json);
}
