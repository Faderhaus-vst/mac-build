#pragma once

#include "Shell.h"

/**
    Ebenen über dem Fenster (Alu-Look): Glocken-Fenster und Dialog liegen als Kinder im Fenster statt als eigene
    Fenster - so kommen sie auch mit ins Seitenbild (--snapshot) und folgen Hell/Dunkel ohne Umwege.
*/

//==============================================================================
/** Durchsichtige Fläche über dem ganzen Fenster: Klick daneben schließt; optional Scrim (Dialog). */
class OverlayLayer : public juce::Component
{
public:
    OverlayLayer (std::unique_ptr<juce::Component> content, bool withScrim);

    std::function<void()> onDismiss;
    void dismiss();

    /** Inhalt platzieren (in Koordinaten dieser Ebene). Ohne Angabe: zentriert. */
    void setContentBounds (juce::Rectangle<int> b) { contentBounds = b; resized(); }

    juce::Component* getContent() const { return content.get(); }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    std::unique_ptr<juce::Component> content;
    juce::Rectangle<int> contentBounds;
    bool scrim = false;
};

//==============================================================================
/** Rückfrage (460 breit): Kopf mit Kennstreifen + Titel + Schließen, Text, optional Pfade in dunkler Mulde,
    Hinweis, Knöpfe rechts. Der Fokus liegt auf der sicheren Aktion. */
class ConfirmDialog : public juce::Component
{
public:
    struct Options
    {
        juce::String title, message, note;
        std::vector<std::pair<juce::String, juce::String>> paths;   // Label, Pfad
        juce::String confirmText, cancelText { L ("Abbrechen", "Cancel") };
        bool dangerous = true;
        bool bodyIsList = false;   // Versionshinweise: Zeilen mit "•" als Liste
        juce::String checkText;    // optional: Häkchen unter dem Text (z.B. Desktop-Verknüpfung)
        bool checked = false;
        bool focusConfirm = false; // Fokus auf der Hauptaktion statt auf Abbrechen (Installieren)
    };

    explicit ConfirmDialog (Options);

    std::function<void (bool confirmed)> onResult;
    std::function<void()> onClose;   // Schließen-Knopf; ohne: wie Abbrechen
    bool isChecked() const { return checkBox.getToggleState(); }

    int getIdealHeight() const;
    void paint (juce::Graphics&) override;
    void resized() override;
    void parentHierarchyChanged() override;

private:
    Options options;
    IconButton closeButton { L ("Schließen", "Close"), ds::Icon::close };
    juce::TextButton cancelButton, confirmButton;
    juce::ToggleButton checkBox;
};

//==============================================================================
/** Ergebnis von "Plugin suchen…": eine Zeile je Fund (Name, Version/Hinweis, Pfad) mit einer Wahl rechts
    (Übernehmen, Hier übernehmen, Ignorieren, In den Papierkorb …). Das angeklickte Produkt steht oben, darunter
    "Außerdem gefunden" (der Aufrufer ordnet: angeklickte zuerst; onResult liefert die Wahl je Zeile in dieser
    Reihenfolge). Viele Funde: die Liste scrollt. */
class FoundPluginsDialog : public juce::Component
{
public:
    struct Row
    {
        juce::String title, detail, path;
        juce::StringArray choices;
        int choice = 0;
        bool warning = false;   // Hinweis in Warnfarbe (doppelt vorhanden)
        bool clicked = false;   // gehört zum angeklickten Produkt (steht oben)
    };

    FoundPluginsDialog (juce::String title, juce::String message, std::vector<Row> rows, juce::String confirmText, int maxHeight);
    ~FoundPluginsDialog() override;

    std::function<void (bool confirmed, std::vector<int> choices)> onResult;

    void paint (juce::Graphics&) override;
    void resized() override;
    void parentHierarchyChanged() override;

    static constexpr int width = 640;

private:
    class ChoicePill;
    class List;

    juce::String title, message;
    std::vector<Row> rows;
    IconButton closeButton { L ("Schließen", "Close"), ds::Icon::close };
    juce::TextButton cancelButton, confirmButton;
    std::unique_ptr<List> list;
    juce::Viewport viewport;
    int messageH = 0;
};
