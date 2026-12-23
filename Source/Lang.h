#pragma once

#include <juce_core/juce_core.h>

/**
    Sprache der App: Deutsch oder Englisch.

    Standard ist "system": ein deutsches Windows ergibt Deutsch, jede andere Systemsprache Englisch.
    In den Einstellungen lässt sich die Sprache fest auf Englisch oder Deutsch stellen.
    Texte im Quelltext stehen als L ("Deutsch", "English") nebeneinander.
*/
namespace lang
{
    enum class Mode { system, english, german };

    Mode getMode();
    void setMode (Mode);

    juce::String modeToString (Mode);           // "system" | "en" | "de"
    Mode modeFromString (const juce::String&);

    /** Systemsprache (ISO 639, z. B. "de" oder "en"). Test-Override: setSystemLanguageOverride. */
    juce::String systemLanguage();
    /** Nur für Tests/Seitenbilder: tut so, als wäre das System auf diese Sprache gestellt ("de", "en" ...). */
    void setSystemLanguageOverride (const juce::String&);

    /** Gerade wirksame Sprache. */
    bool isGerman();
    inline bool isEnglish() { return ! isGerman(); }
    inline juce::String code() { return isGerman() ? "de" : "en"; }

    // --- Sprache der Plugins (PB Kit) --------------------------------------------------------------
    // Gemeinsame Datei für alle PB-Plugins: %APPDATA%\Faderhaus\settings.json, Schlüssel "pluginLanguage"
    // ("en" | "de"; fehlt Datei oder Schlüssel, gilt Englisch). Andere Schlüssel bleiben beim Schreiben erhalten.
    juce::File sharedSettingsFile();
    void setSharedSettingsFileOverride (const juce::File&);   // Tests: nie die echte Datei
    juce::String getPluginLanguage();                          // "en" | "de"
    bool setPluginLanguage (const juce::String& code);
}

/** Text in beiden Sprachen (Quelltext ist UTF-8). */
inline juce::String L (const char* german, const char* english)
{
    return juce::String::fromUTF8 (lang::isGerman() ? german : english);
}
