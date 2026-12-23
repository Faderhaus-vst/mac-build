#pragma once

#include "Shell.h"

/** "Wie kann ich helfen?": typische Probleme mit Lösung als Akkordeon-Karten, durchsuchbar.
    Als Kind::licenses dieselbe Seite für Lizenzen und Datenschutz. */
class HelpPage : public juce::Component
{
public:
    enum class Kind { help, licenses };
    explicit HelpPage (Kind = Kind::help);

    /** Lizenz-Seite: Nummer der Karte "Datenschutz" (zum direkten Aufklappen). */
    static constexpr int privacyItem = 4;

    void setFilter (const juce::String& text);
    std::function<void()> onLayoutChanged, onOpenSettings, onOpenLicenses;
    std::function<void (const juce::String& url)> onOpenUrl;
    int getIdealHeight (int width) const;

    /** Seitenbild: diese Frage aufklappen. */
    void openItem (int index);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    struct Action { juce::String text; ds::Icon icon; std::function<void()> run; };

    struct Item
    {
        juce::String question, answer, topic;
        std::vector<Action> actions;
        bool open = false;
        juce::Rectangle<int> bounds;   // zuletzt gelegt
    };

    int layoutItems (int width, bool apply);
    int answerHeight (const Item&, int width) const;

    const Kind kind;
    std::vector<Item> items;
    juce::OwnedArray<juce::TextButton> actionButtons;
    juce::TextButton reportLink;
    juce::Rectangle<int> reportBox;
    juce::String filter;
    int hovered = -1;
};

//==============================================================================
/** Inhalt des Glocken-Fensters: verfügbare Updates und neue Releases/Pushes. */
class NotificationsPanel : public juce::Component
{
public:
    struct Entry
    {
        juce::String title, text, url, productId, oldVersion, newVersion;
        juce::Time date;
        juce::Colour colour;
        bool isUpdate = false, isNew = false;
        int productIndex = -1;
    };

    NotificationsPanel (std::vector<Entry>, int updateCount);

    std::function<void()> onUpdateAll, onRefresh, onOpenProducts, onMarkRead, onOpenGitHub;
    std::function<void (int productIndex)> onUpdate;
    std::function<void (const juce::String& url)> onOpenUrl;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    int layout (bool apply);

    std::vector<Entry> entries;
    std::vector<juce::Rectangle<int>> rows;
    juce::Rectangle<int> updatesLabel, newsLabel, footer;
    int updates = 0, hovered = -1;
    juce::TextButton updateAllButton, markReadLink, gitHubLink;
    juce::OwnedArray<juce::TextButton> rowButtons;
};
