#pragma once

#include <juce_core/juce_core.h>

/** Minimaler GitHub-Client für private Repos (Releases, Dateien, Downloads). Blockierend - nicht auf dem Message-Thread aufrufen. */
namespace GitHub
{
    struct Asset
    {
        juce::String name, apiUrl;
        juce::String downloadUrl;   // öffentlich: direkter Download (github.com/.../releases/download/...), ohne Token
        juce::int64 size = 0;
    };

    struct Release
    {
        juce::String tag, version, name, htmlUrl;
        juce::String notes, notesEn;   // Versionshinweise Deutsch / Englisch (Release-Text an "**Deutsch:**" geteilt)
        juce::Time publishedAt;
        std::vector<Asset> assets;

        const Asset* findAsset (const juce::String& assetName) const;

        /** Versionshinweise in der aktuellen App-Sprache (beim Anzeigen gewählt, damit ein Sprachwechsel sofort greift). */
        juce::String localNotes() const;
    };

    struct Result
    {
        bool ok = false;
        int status = 0;
        juce::String error;   // für Menschen lesbar (Deutsch)

        static Result success()                         { return { true, 200, {} }; }
        static Result failure (const juce::String& e, int s = 0) { return { false, s, e }; }
    };

    /** Release-Text teilen: englischer Teil, dann eine Zeile "**Deutsch:** …" (bis zum Ende).
        Ohne deutschen Teil bekommen beide Sprachen den ganzen Text. Eine Titelzeile mit der Version
        ("FH Bass Control v0.1.0") am Anfang eines Teils fällt weg - Name und Version zeigt die App selbst. */
    void splitNotes (const juce::String& body, const juce::String& version, juce::String& de, juce::String& en);

    /** Neuestes veröffentlichtes Release eines Repos ("besitzer/name"). */
    Result getLatestRelease (const juce::String& repo, const juce::String& token, Release& out);

    /** Prüft einen Token bei GitHub. ok + login (Benutzername) wenn gültig, sonst Fehlertext. */
    Result checkToken (const juce::String& token, juce::String& login);

    /** Ist das Repo mit diesem Token überhaupt sichtbar? (GitHub antwortet bei privaten Repos ohne
        Zugriff genauso mit 404 wie bei fehlendem Release - das hier unterscheidet die beiden Fälle.) */
    bool canSeeRepo (const juce::String& repo, const juce::String& token);

    /** Ein Push (Commit) im Standard-Branch. */
    struct Commit
    {
        juce::String sha, message, author, htmlUrl;
        juce::Time date;
    };

    /** Die letzten Commits eines Repos (neueste zuerst). */
    Result getRecentCommits (const juce::String& repo, const juce::String& token, int count, std::vector<Commit>& out);

    /** Binärdatei im Standard-Branch (z.B. ein Vorschaubild). */
    Result getFileBytes (const juce::String& repo, const juce::String& path, const juce::String& token, juce::MemoryBlock& out);

    /** Inhalt einer Datei im Standard-Branch (z.B. "catalog.json"). */
    Result getFileContent (const juce::String& repo, const juce::String& path, const juce::String& token, juce::String& out);

    /** Öffentliche Datei ohne Token und ohne API (raw.githubusercontent.com, Release-Downloads). */
    Result getPublicText (const juce::String& url, juce::String& out);
    Result getPublicBytes (const juce::String& url, juce::MemoryBlock& out);

    /** Lädt ein Release-Asset (mit downloadUrl: direkt und ohne Token, sonst über die API). progress (0..1) wird regelmäßig gemeldet; gibt es false zurück, wird abgebrochen. */
    Result downloadAsset (const Asset&, const juce::String& token, const juce::File& target,
                          const std::function<bool (float)>& progress);

    /** -1: a < b, 0: gleich, 1: a > b ("1.2.0" vs "1.10.0", führendes "v" erlaubt). */
    int compareVersions (const juce::String& a, const juce::String& b);
}
