#pragma once

#include "Shell.h"

class LauncherComponent;

/**
    Einstellungen (oben rechts) als eigene Seite: Zeilen im Raster 240 · Rest · 150 (Titel + Erklärung, Wert, Aktion),
    durch Haarnähte getrennt.

        GitHub-Token · Plugin-Ordner · Plugin-Formate · FL Studio · Darstellung · Sprache · Sprache der Plugins · Sample Packs ·
        Benachrichtigungen · Faderhaus (Version, GitHub, Versionshinweise) · Alles deinstallieren
*/
class SettingsPage : public juce::Component
{
public:
    explicit SettingsPage (LauncherComponent&);
    ~SettingsPage() override;

    /** Werte neu anzeigen (nach Scan, Update-Prüfung, Installation ...). */
    void refreshValues();

    std::function<void()> onLayoutChanged;

    /** Info-Kasten auf-/zuklappen: "token", "formats", "flstudio" (auch für Snapshots: --open info:formats) */
    void setInfoOpen (const juce::String& key, bool open);
    int getIdealHeight (int width);

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

private:
    class Radio;

    struct Row
    {
        juce::String title, description;
        int top = 0, height = 0;
    };

    enum class Style { title, body, muted, label, danger, ok };

    struct Text
    {
        juce::String text;
        juce::Rectangle<int> bounds;
        Style style = Style::body;
        juce::Colour dot;           // Statuspunkt davor (transparent = keiner)
    };

    struct Hint
    {
        juce::Rectangle<int> bounds;
        juce::Colour dot;
        juce::String bold, text;
    };

    int layout (int width);
    void showTokenStatus (const juce::String&, bool error);
    void saveToken();
    void importFromVocalChain();
    void verifyToken (const juce::String& token, bool fromVocalChain);
    void showFolderMenu();
    void chooseSamplesRoot();
    void uninstallAll();

    LauncherComponent& owner;

    std::vector<Row> rows;
    std::vector<Text> texts;
    std::vector<Hint> hints;
    std::vector<juce::Rectangle<int>> segmentTracks;
    int lastWidth = 0;

    // Token
    juce::TextEditor tokenEditor;
    juce::TextButton saveTokenButton { L ("Speichern", "Save") };
    juce::TextButton createTokenLink, editTokenLink, importTokenLink;
    juce::String tokenStatus;
    bool tokenStatusError = false;
    bool tokenTouched = false;   // in dieser Sitzung gespeichert/übernommen: Zeile stehen lassen
    juce::Time tokenCheckedAt;

    // Plugin-Ordner
    juce::TextButton scanButton { L ("Scannen", "Scan") }, editFoldersButton { L ("Bearbeiten", "Edit") }, moveButton { L ("Jetzt verschieben", "Move now") };

    // Formate
    juce::ToggleButton vst3Toggle { "VST3" }, standaloneToggle { "Standalone" }, auToggle { "Audio Unit" };

    // Info-Knöpfe neben den Abschnittstiteln: Erklär-Kästen erst auf Klick (Rückmeldung 05.12.)
    struct Info
    {
        juce::String key;
        std::unique_ptr<pb::IconButton> button;
        bool open = false;
    };
    std::vector<Info> infos;
    Info& info (const juce::String& key);

    // FL Studio
    juce::ToggleButton flSortToggle { L ("Plugins in FL Studio nach Kategorie einsortieren", "Sort plugins into categories in FL Studio") };
    juce::TextButton flSortNowButton { L ("Jetzt einsortieren", "Sort now") };

    // Darstellung
    std::unique_ptr<Radio> lightRadio, darkRadio, systemRadio;

    // Sprache der App und der Plugins
    std::unique_ptr<Radio> langSystemRadio, langEnglishRadio, langGermanRadio, pluginEnglishRadio, pluginGermanRadio;
    bool pluginLanguageError = false;

    // Sample Packs
    juce::TextButton changeSamplesButton { L ("Ändern", "Change") }, openSamplesButton { L ("Öffnen", "Open") };
    juce::String samplesStatus;

    // Benachrichtigungen
    juce::ToggleButton notificationsToggle { L ("Benachrichtigungen an", "Notifications on") };
    juce::TextButton checkNowButton { L ("Jetzt prüfen", "Check now") };

    // Faderhaus: GitHub, Versionshinweise, Projekt unterstützen, Update
    juce::TextButton gitHubLink, releaseNotesLink, supportLink;
    juce::ToggleButton supportNudgeToggle { L ("Gelegentlich an Unterstützung erinnern", "Occasionally remind me to support") };
    juce::TextButton updateButton { L ("Aktualisieren", "Update") };

    // Verknüpfungen (Desktop, Startmenü) auf diese Faderhaus.exe
    juce::TextButton desktopLinkButton, startMenuLinkButton;
    void toggleShortcut (bool desktop);

    // Lizenzen
    juce::TextButton licensesButton { L ("Lizenzen ansehen", "View licenses") }, privacyLink { L ("Datenschutz", "Privacy policy") };

    // Deinstallieren
    juce::TextButton uninstallAllButton;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SettingsPage)
};
