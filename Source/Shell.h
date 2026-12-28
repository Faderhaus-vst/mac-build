#pragma once

#include <juce_gui_extra/juce_gui_extra.h>
#include "GitHub.h"
#include "UiCommon.h"

//==============================================================================
/** Ein Eintrag im Neuigkeiten-Feed: ein Release oder ein Push auf GitHub. */
struct FeedItem
{
    enum class Kind { release, push, news };   // news: news.json (öffentlicher Modus)

    Kind kind = Kind::release;
    int productIndex = -1;                 // -1 = der Launcher selbst
    juce::String productId, productName, version, title, text, url, author;
    juce::Colour colour;
    juce::Time date;
};

namespace feed
{
    /** "heute", "gestern", "vor 3 Tagen", sonst "11.11.2026". */
    juce::String relativeDate (juce::Time);

    /** Release-Text von GitHub (Markdown) als ruhiger Fließtext. */
    juce::String plainText (const juce::String& markdown);
}

//==============================================================================
/** Hält eine Seite im Scrollbereich: volle Breite (Scrollbalken am Fensterrand). Seit 2.1.4 nutzt die Seite
    die ganze Breite; Raster bekommen bei breiten Fenstern mehr Spalten. */
class PageHolder : public juce::Component
{
public:
    explicit PageHolder (juce::Component& p) : page (p) { setInterceptsMouseClicks (false, true); }
    void attach() { addAndMakeVisible (page); }
    /** Breite, die die Seite bei dieser Fensterbreite bekommt */
    static int pageWidthFor (int fullW) { return fullW; }   // seit 2.1.4 volle Breite
    /** Linker Versatz der Seite: bei breiten Fenstern mittig in der Fläche rechts der Leiste (bis 1280 px Fenster: 0) */
    static int pageOffsetFor (int fullW) { return (fullW - pageWidthFor (fullW)) / 2; }
    /** Seite (schon auf Höhe gebracht) mittig setzen, Halter auf volle Breite; die Kopfzeile folgt derselben Mitte */
    void layout (int fullW)
    {
        setSize (fullW, page.getHeight());
        page.setTopLeftPosition (pageOffsetFor (fullW), 0);
    }
private:
    juce::Component& page;
};

//==============================================================================
/** Eintrag in der linken Leiste: 36 hoch, Icon 18 + Text 14 SemiBold; hover tint, gewählt tintStrong + Bold + Icon accent. */
class SidebarItem : public juce::Button
{
public:
    SidebarItem (const juce::String& text, ds::Icon icon);
    SidebarItem (const juce::String& text, const char* svgIcon) : SidebarItem (text, ds::Icon::music) { svg = svgIcon; }

    void setSelected (bool b) { selected = b; repaint(); }
    void paintButton (juce::Graphics&, bool over, bool down) override;

private:
    ds::Icon icon;
    const char* svg = nullptr;
    bool selected = false;
};

//==============================================================================
/** Suchleiste oben: Text-Mulde 36 hoch, Lupe, Platzhalter mit "…", rechts Tastenhinweis STRG K. */
class SearchField : public juce::Component
{
public:
    SearchField();

    std::function<void (const juce::String&)> onChange;
    juce::String getText() const { return editor.getText(); }
    void clear() { editor.clear(); }
    void setPlaceholder (const juce::String& s) { placeholder = s; repaint(); }
    void focus() { editor.grabKeyboardFocus(); editor.selectAll(); }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::TextEditor editor;
    juce::String placeholder { L ("Plugins und Apps durchsuchen", "Search plugins and apps") };
};

//==============================================================================
/** Icon-Knopf mit Zähler-Punkt (Glocke). */
using BadgeButton = pb::IconButton;

//==============================================================================
/** Filter als Pille (32 hoch, Radius 7): Filter-Icon, Label, Chevron; gesetzt = selBg + Label + Wert in textLabel. */
class FilterPill : public juce::Button
{
public:
    /** options[0] ist "alles" (z. B. "Alle Hersteller"); label steht vor einem gesetzten Wert (z. B. "Hersteller"). */
    explicit FilterPill (juce::StringArray options, juce::String label = {});

    std::function<void()> onChanged;

    void setOptions (const juce::StringArray&);
    /** Zähler je Option (rechts im Menü, leer = keiner). */
    void setCounts (const juce::StringArray& countsPerOption) { counts = countsPerOption; }
    int getSelected() const          { return selected; }
    juce::String getValue() const    { return options[selected]; }
    void setValue (const juce::String& v) { selected = juce::jmax (0, options.indexOf (v)); repaint(); }
    void reset()                     { selected = 0; repaint(); }
    int getIdealWidth() const;

    void paintButton (juce::Graphics&, bool over, bool down) override;
    void showMenu();

private:
    juce::StringArray options, counts;
    juce::String label;
    int selected = 0;
    bool open = false;
};

//==============================================================================
/** Banner über einer Seite (46 hoch, glatte Fläche): Punkt · fetter Satz · Zusatz · Knöpfe · Schließen. */
class PageBanner : public juce::Component
{
public:
    PageBanner();

    void set (juce::Colour dot, const juce::String& title, const juce::String& detail);
    /** Knöpfe von rechts nach links; primary = Hauptaktion. */
    void setButtons (const juce::String& primaryText, std::function<void()> primaryAction,
                     const juce::String& secondaryText = {}, std::function<void()> secondaryAction = nullptr,
                     bool primaryIsMain = true);
    void setClosable (bool b) { close.setVisible (b); resized(); }
    std::function<void()> onClose;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::Colour dot;
    juce::String title, detail;
    juce::TextButton first, second;
    std::function<void()> firstAction, secondAction;
    IconButton close { L ("Schließen", "Close"), ds::Icon::close };
};

//==============================================================================
/** "Spenden" in der Kopfleiste: Pille wie die Icon-Knöpfe (gleiche Höhe, Füllung, Hover, Fokus),
    etwas auffälliger durch ein Herz in dezentem Rosé und eine feine Rosé-Kontur. */
class DonateButton : public juce::Button
{
public:
    DonateButton();
    int idealWidth() const;
    void paintButton (juce::Graphics&, bool over, bool down) override;
    static juce::Colour rose();   // hell #B83A60 (4,9:1 auf der Füllung), dunkel #F08BA9 (5,9:1), gemessen
};

//==============================================================================
/** Seltener Hinweis "Projekt unterstützen" unten rechts im Fenster: kein Dialog, kein Overlay, nimmt keinen Fokus,
    kein Ton. Schließt sich nach support::autoHideSeconds von selbst (pausiert, solange die Maus darüber ist). */
class SupportToast : public juce::Component, private juce::Timer
{
public:
    SupportToast();

    /** Einblenden; animate = false für Bilder (Snapshot). */
    void show (bool animate);
    /** Ausblenden (sofort, ohne Rückfrage). */
    void dismiss();

    std::function<void()> onSupport;

    static constexpr int width = 340, height = 112;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    juce::TextButton supportButton, laterButton;
    IconButton close { L ("Schließen", "Close"), ds::Icon::close };
    int remainingMs = 0;
};
