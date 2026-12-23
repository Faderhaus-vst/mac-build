#pragma once

#include <juce_core/juce_core.h>

struct Product;
struct FeedItem;

/**
    Woher Faderhaus Katalog, Versionen und Downloads holt.

    privat (bis zum Go-live):  wie bisher über die GitHub-API mit dem Token des Benutzers aus den alten privaten Repos.
    öffentlich (Go-live):      ohne Token und ohne API aus der Organisation Faderhaus-vst. Gelesen werden nur
                               Rohdateien (raw.githubusercontent.com) und Release-Downloads (github.com/.../releases/download):
                                 Faderhaus-vst/faderhaus/main/catalog.json   Produkte
                                 Faderhaus-vst/faderhaus/main/versions.json  neueste Version aller Produkte (tools/update-index.ps1)
                                 Faderhaus-vst/faderhaus/main/news.json      Neuigkeiten (von Hand gepflegt, optional)

    DER SCHALTER: CMake-Option FADERHAUS_PUBLIC_SOURCE (CMakeLists.txt, Standard OFF). Siehe docs/go-live.md.
    Tests/Seitenbilder können mit "--source public|private" für einen Start umschalten.
*/
namespace dist
{
    /** Öffentlicher Modus (kein Token, Faderhaus-vst)? */
    bool isPublic();

    /** Nur für Tests/Seitenbilder: 1 = öffentlich, 0 = privat, -1 = wie gebaut. */
    void setPublicOverride (int mode);

    /** Wie gebaut (ohne Override) - für den Selbsttest. */
    constexpr bool builtPublic()
    {
       #if FADERHAUS_PUBLIC_SOURCE
        return true;
       #else
        return false;
       #endif
    }

    constexpr const char* org            = "Faderhaus-vst";
    constexpr const char* publicRepo     = "Faderhaus-vst/faderhaus";
    // altes privates App-Repo (nur private Builds): kommt aus CMake (-DFADERHAUS_PRIVATE_REPO=owner/repo), steht nicht im Code
   #ifndef FADERHAUS_PRIVATE_REPO
    #define FADERHAUS_PRIVATE_REPO ""
   #endif
    constexpr const char* privateRepo    = FADERHAUS_PRIVATE_REPO;
    constexpr const char* publicBranch   = "main";
    constexpr const char* launcherId     = "faderhaus";  // id von Faderhaus selbst in versions.json

    /** Repo von Faderhaus selbst (Katalog, Vorschaubilder, Releases). */
    juce::String launcherRepo();
    /** GitHub-Seite der Organisation bzw. des Kontos. */
    juce::String profileUrl();
    /** "Problem melden". */
    juce::String issuesUrl();
    /** Release-Seite von Faderhaus. */
    juce::String releasesUrl();

    /** "Projekt unterstützen": Ko-fi-Seite von Faderhaus (freiwillig, keine Gegenleistung).
        Nur ein Link in den Standard-Browser: kein eingebettetes Bezahl-Widget, kein Tracking, kein Klickzähler.
        Steht hier keine https-Adresse, zeigt die App den Link nicht. */
    constexpr const char* supportUrl = "https://ko-fi.com/faderhaus";

    /** true, wenn supportUrl eine echte https-Adresse ist (sonst bleibt der Link versteckt). */
    bool hasSupportUrl();

    /** Repo eines Produkts: privat "privateRepo" aus dem Katalog (falls gesetzt), sonst "repo". */
    juce::String repoOf (const Product&);

    /** https://raw.githubusercontent.com/<repo>/main/<path> (Leerzeichen kodiert). */
    juce::String rawUrl (const juce::String& repo, const juce::String& path);
}
