#pragma once

/*
    Faderhaus im Alu-Look: Zeichen-Helfer nach dem Handoff von Claude Design (HANDOFF.md, Abschnitt 3).

        Alu nur im Fensterrahmen (Platte), Inhalt auf dem Feld, Bedienelemente flach,
        Farbe nur in dunklen Mulden, als Kennstreifen oder als Punkt.

    T() = Tokens des aktuellen Modus (Hell/Dunkel), M = appMetrics.
*/

#include <juce_gui_basics/juce_gui_basics.h>
#include "DesignSystem.h"
#include "AluLookAndFeel.h"
#include "FhAppTheme.h"

namespace pb
{
namespace M = appMetrics;

/** Tokens des aktuellen Modus. */
inline const FhAppTheme& T() { return FhAppTheme::get (ds::isDark()); }

/** Source Sans 3, Tabellenziffern auf Wunsch, Sperrung (0.08 = 8 %). */
juce::FontOptions sans (float size, ds::Weight weight = ds::Weight::regular, bool tabular = false, float tracking = 0.0f);

/** Breite eines Textes in einer Schrift. */
float textWidth (const juce::FontOptions&, const juce::String&);

/** Früher: Großbuchstaben für Labels. Faderhaus: Labels in normaler Schreibweise (Handoff §2) - unverändert zurück. */
inline juce::String upper (const juce::String& s) { return s; }

/** Text einzeilig, endet mit "…", wenn er nicht passt. */
void drawEllipsized (juce::Graphics&, const juce::String&, juce::Rectangle<float>, juce::Justification);

/** Mehrzeilig mit Zeilenhöhe; höchstens maxLines Zeilen, die letzte endet mit "…". Gibt die Höhe zurück. */
float drawWrapped (juce::Graphics&, const juce::String&, const juce::FontOptions&, juce::Colour, juce::Rectangle<float>,
                   int maxLines = 0, float lineHeight = 1.45f, juce::Justification = juce::Justification::topLeft);
/** Höhe, die drawWrapped bräuchte. */
float wrappedHeight (const juce::String&, const juce::FontOptions&, float width, int maxLines = 0, float lineHeight = 1.45f);

/** "FH" bzw. "PB" bei Produktnamen mit Präfix, sonst leer; shortProductName = Name ohne Präfix. */
juce::String productPrefix (const juce::String& name);
juce::String shortProductName (const juce::String& name);

/** Kartentitel: Präfix "FH " (bzw. "PB ") mit 55 % Deckkraft, Rest normal; einzeilig mit "…". Gibt die gezeichnete Breite zurück. */
float drawProductName (juce::Graphics&, const juce::String& name, juce::Rectangle<float>, const juce::FontOptions&, juce::Colour,
                       juce::Justification = juce::Justification::centredLeft);

namespace paint
{
    /** Weicher Schatten (wie juce::DropShadow::drawForPath), aber zwischengespeichert: gleiche Form, Farbe, Radius
        und Skalierung werden nur einmal weichgezeichnet. Spart beim Scrollen das Weichzeichnen in jedem Bild. */
    void cachedShadow (juce::Graphics&, const juce::Path&, juce::Colour, int radius, juce::Point<int> offset = {});
    /** Nur Messung (--perf): Zwischenspeicher umgehen, um mit dem alten Weg zu vergleichen. */
    inline bool bypassShadowCache = false;

    enum class State { normal, hover, pressed };

    /** Platte (Fensterrahmen): Verlauf, Glanz, gedämpfte Bürstung, oben 1 px Licht. Gecacht pro Größe/Modus/Skalierung. */
    void plate (juce::Graphics&, juce::Rectangle<int>);

    /** Label auf der Platte mit Gravur (11 px, GROSS, Sperrung 8 %). */
    void plateLabel (juce::Graphics&, const juce::String&, juce::Rectangle<float>, juce::Justification = juce::Justification::centredLeft);

    /** Text mit Gravur in beliebiger Schrift (nur auf der Platte). */
    void engraved (juce::Graphics&, const juce::String&, juce::Rectangle<float>, juce::Justification, juce::Colour);

    /** Feld: oben links Radius 12 in die Platte eingelassen. */
    void field (juce::Graphics&, juce::Rectangle<float>);

    /** Karte: Radius 10, Verlauf, Rand, Innenlicht oben, Schatten; hover = dunklerer Rand + weicher Schatten. */
    void card (juce::Graphics&, juce::Rectangle<float>, bool hover = false, float radius = M::cardRadius);

    /** Flacher sekundärer Knopf / Pille / Chip aus. */
    void ctl (juce::Graphics&, juce::Rectangle<float>, float radius, State, bool selected = false);

    /** Hauptaktion gefüllt. */
    void primary (juce::Graphics&, juce::Rectangle<float>, float radius, State);

    /** Text-Mulde (Suche, Eingabe). */
    void inset (juce::Graphics&, juce::Rectangle<float>, float radius, bool focused = false, bool error = false);

    /** Dunkle Mulde mit Glas oben (Produktbilder, Hero, Kacheln, Pfade). corners: Rundung nur oben? */
    void well (juce::Graphics&, juce::Rectangle<float>, float radius, bool topOnly = false);

    /** Produktbild: Mulde + radiale Produktfarbe (16 %, unten), Glyph 46 px, Kennstreifen, Formate als Text. */
    //==============================================================================
    // Vorschaubilder hell/dunkel: previews/<id>.png und previews/<id>-dark.png. Zwei Punkte unten links im
    // Bildbereich wechseln (nur wenn es beide gibt). Zuerst: der Modus der App (Einstellungen › Darstellung; "Wie Windows"
    // = Windows-App-Modus) - wechselt mit, solange für das Produkt kein Punkt geklickt wurde.
    struct Shots
    {
        const juce::Image* light = nullptr;
        const juce::Image* dark = nullptr;
        bool both() const { return light != nullptr && dark != nullptr; }
    };
    Shots shotsFor (const std::map<juce::String, juce::Image>* previews, const juce::String& id);
    /** Fehlt in shotsFor ein Bild (noch nicht geladen), bekommt diese Funktion die id: Faderhaus lädt es dann im
        Hintergrund. Gezeichnet wird nur, was sichtbar ist - so kommen nur sichtbare Vorschaubilder in den Speicher. */
    inline std::function<void (const juce::String&)> onPreviewMissing;
    inline const void* previewHookOwner = nullptr;
    /** Gewählte Seite für dieses Produkt: true = dunkel. */
    bool showsDarkShot (const Shots&, const juce::String& id);
    const juce::Image* currentShot (const Shots&, const juce::String& id);
    void chooseShot (const juce::String& id, bool dark);
    /** Punkte zeichnen / Treffer (-1 keiner, 0 hell, 1 dunkel). */
    void shotDots (juce::Graphics&, juce::Rectangle<float> image, bool darkActive);
    int shotDotAt (juce::Rectangle<float> image, juce::Point<float>);

    extern bool previewCover;   // Test/Entwurf: Screenshot füllt den Bildbereich (zugeschnitten) statt eingepasst
    void productImage (juce::Graphics&, juce::Rectangle<float>, juce::Colour pc, const juce::String& productId,
                       const juce::String& name, const juce::StringArray& formats, bool topOnly, float radius = 8.0f,
                       float glyphSize = 46.0f, const juce::Image* preview = nullptr);

    /** Kachel (Collage, Updates, Glocke, Hero): Mulde + radiale Produktfarbe 13 %, Glyph ~45 %. */
    void tile (juce::Graphics&, juce::Rectangle<float>, float radius, juce::Colour pc, const juce::String& productId,
               const juce::String& name, float glyphFraction = 0.45f);

    /** Strich-Glyph aus SVG-Pfaddaten (viewBox viewBoxSize), zentriert in area, mit leichtem Glow. */
    void glyph (juce::Graphics&, const juce::Path&, juce::Rectangle<float> area, juce::Colour, float strokeAt24 = 1.7f,
                float viewBoxSize = 24.0f, bool glow = true);

    /** Statuspunkt (LED, 6 px). on = Farbe mit Glow, sonst ledOff. */
    void statusDot (juce::Graphics&, juce::Point<float> centre, juce::Colour, bool on = true, float size = M::statusDot);

    /** Glatte Fläche (Menü, Banner, Glocken-Fenster, Dialog) mit Schatten. */
    enum class Elevation { banner, menu, popover, dialog };
    void surface (juce::Graphics&, juce::Rectangle<float>, float radius, Elevation);

    /** Hinweisbox: hintBg, Rand hairLo, Punkt oben links; bold = fetter Satzanfang. Gibt die Höhe zurück (für Breite). */
    float hint (juce::Graphics&, juce::Rectangle<float>, juce::Colour dot, const juce::String& bold, const juce::String& text,
                float fontSize = 13.0f);
    float hintHeight (float width, const juce::String& bold, const juce::String& text, float fontSize = 13.0f);

    /** Haarnaht: 1 px hairLo + 1 px hairHi. */
    void hair (juce::Graphics&, float x0, float x1, float y);

    /** Meter: 6 hoch, Spur tintStrong, Füllung Farbe. */
    void meter (juce::Graphics&, juce::Rectangle<float>, float fraction, juce::Colour);

    /** Segment-Umschalter (Handoff 3.6): Spur fill, Radius 9 */
    void segmentTrack (juce::Graphics&, juce::Rectangle<float>);
    /** Reiter im Segment: gewählt segSelected (hell mit Schatten + 0,5-px-Ring), sonst hover fillSoft. */
    void segmentTab (juce::Graphics&, juce::Rectangle<float>, bool selected, bool over, bool down);

    /** Fokusring: nur nach Tastaturbedienung, 1,5 px primary ganz innerhalb der Form (nie abgeschnitten). */
    void focusRing (juce::Graphics&, juce::Rectangle<float> shape, float radius);
    /** Beim Start aufrufen, damit schon der erste Tab-Fokus erkannt wird. */
    void initFocusMode();

    /** Icon aus dem Designsystem (Raster 20) in einer Größe. */
    void icon (juce::Graphics&, ds::Icon, juce::Rectangle<float> area, juce::Colour);

    /** Icon aus SVG-Pfaddaten (viewBox 20, Strich 1,5). */
    void svgIcon (juce::Graphics&, const char* pathData, juce::Rectangle<float> area, juce::Colour, float stroke = 1.5f);

    /** Kleines Faderhaus-Zeichen (Mark), z. B. für Neuigkeiten von Faderhaus selbst. */
    void faderhausMark (juce::Graphics&, juce::Rectangle<float> area, juce::Colour, bool glow = true);

    /** Gestrichelter Rahmen (leere Kachel, Ablagefläche). */
    void dashed (juce::Graphics&, juce::Rectangle<float>, float radius, juce::Colour, float thickness = 1.5f);

    /** Lade-Platzhalter: Balken in hintBg. */
    void skeleton (juce::Graphics&, juce::Rectangle<float>, float radius = 4.0f);
}

//==============================================================================
/** Glyphen je Produkt (schlichte Strichsymbole, viewBox 24). Leer, wenn keins bekannt ist. */
const juce::Path& productGlyph (const juce::String& productId);
/** Glyph aus Pfaddaten (gecacht). */
const juce::Path& svgPath (const char* pathData);

//==============================================================================
// Eigenschaften für TextButtons (Variante über ds::variantProperty: primary / secondary / quiet / negative)

inline const juce::Identifier iconProperty   { "pb-icon" };      // int (ds::Icon) vor dem Text
inline const juce::Identifier svgIconProperty { "pb-svg-icon" }; // String (SVG-Pfad, viewBox 20) vor dem Text
inline const juce::Identifier iconColourProperty { "pb-icon-colour" };   // int ARGB (z. B. Play in Produktfarbe)
inline const juce::Identifier smallProperty  { "pb-small" };     // 28 hoch, 12,5 px
inline const juce::Identifier dotProperty    { "pb-dot" };       // int ARGB: Statuspunkt vor dem Text (Variante "status")
inline const juce::Identifier chevronProperty { "pb-chevron" };  // Chevron nach dem Text (Menü-Knopf)
inline const juce::Identifier progressProperty { "pb-progress" };// float 0..1: Installation läuft (ersetzt den Knopf)
inline const juce::Identifier onDarkProperty { "pb-on-dark" };  // Zweitknopf auf dunklem Display: Weiß 14 %, Schrift Kappe
inline void makeOnDark (juce::Button& b)                      { b.getProperties().set (onDarkProperty, true); b.repaint(); }
inline const juce::Identifier trailingIconProperty { "pb-trailing-icon" };   // int (ds::Icon) nach dem Text (Links: › ↗)
inline void setTrailingIcon (juce::Button& b, ds::Icon i)      { b.getProperties().set (trailingIconProperty, (int) i); b.repaint(); }

inline void setIcon (juce::Button& b, ds::Icon i)              { b.getProperties().set (iconProperty, (int) i); b.repaint(); }
inline void setSvgIcon (juce::Button& b, const char* d)        { b.getProperties().set (svgIconProperty, juce::String (d)); b.repaint(); }
inline void clearIcon (juce::Button& b)                        { b.getProperties().remove (iconProperty); b.getProperties().remove (svgIconProperty); }
inline void setIconColour (juce::Button& b, juce::Colour c)    { b.getProperties().set (iconColourProperty, (int) c.getARGB()); b.repaint(); }
inline void makeSmall (juce::Button& b, bool small = true)     { b.getProperties().set (smallProperty, small); b.repaint(); }
inline void makeLink (juce::Button& b)                         { b.getProperties().set (ds::variantProperty, "link"); b.repaint(); }
inline void makeStatus (juce::Button& b, juce::Colour dot)     { b.getProperties().set (ds::variantProperty, "status");
                                                                 b.getProperties().set (dotProperty, (int) dot.getARGB()); b.repaint(); }
inline void setChevron (juce::Button& b, bool on = true)       { b.getProperties().set (chevronProperty, on); b.repaint(); }
inline void setProgress (juce::Button& b, float p)             { if (p < 0.0f) b.getProperties().remove (progressProperty);
                                                                 else b.getProperties().set (progressProperty, p); b.repaint(); }

/** Ideale Breite eines Knopfs nach Text, Icon und Padding (wird nie schmaler). */
int idealButtonWidth (juce::Button&);

/** Knopfhöhe nach Größe. */
inline int buttonHeight (const juce::Button& b) { return (bool) b.getProperties()[smallProperty] ? M::btnSmallH : M::btnH; }

//==============================================================================
/** Icon-Knopf ohne Fläche (34 × 34, klein 30): hover tint, gedrückt/an tintStrong und Icon in accent. */
class IconButton : public juce::Button
{
public:
    IconButton (const juce::String& tooltip, ds::Icon icon);

    void setIcon (ds::Icon i)                   { icon = i; svg = nullptr; repaint(); }
    void setSvgIcon (const char* d)             { svg = d; repaint(); }
    void setOnColour (juce::Colour)             {}
    void setDrawBackground (bool b)             { drawBackground = b; repaint(); }   // Mehr-Knopf neben dem Hauptknopf
    void setCount (int n)                       { count = n; repaint(); }            // Zähler-Punkt (Glocke)
    void setIconSize (float s)                  { iconSize = s; repaint(); }

    void paintButton (juce::Graphics&, bool over, bool down) override;

private:
    ds::Icon icon;
    const char* svg = nullptr;
    bool drawBackground = false;
    int count = 0;
    float iconSize = 18.0f;
};

//==============================================================================
/** Icon für Menüzeilen (PopupMenu::Item::image): das LookAndFeel zeichnet es in der Zeilenfarbe. */
class MenuIcon : public juce::Drawable
{
public:
    explicit MenuIcon (ds::Icon i, bool dangerous = false) : icon (i), danger (dangerous) {}
    explicit MenuIcon (const char* svgPath, bool dangerous = false) : svg (svgPath), danger (dangerous) {}

    std::unique_ptr<juce::Drawable> createCopy() const override
    {
        return svg != nullptr ? std::make_unique<MenuIcon> (svg, danger) : std::make_unique<MenuIcon> (icon, danger);
    }
    juce::Rectangle<float> getDrawableBoundsUntransformed() const override { return { 0.0f, 0.0f, 20.0f, 20.0f }; }
    juce::Path getOutlineAsPath() const override { return {}; }
    bool hitTest (juce::Point<float>) const override { return false; }
    void paint (juce::Graphics& g) const override { draw (g, getDrawableBoundsUntransformed(), juce::Colours::grey); }

    void draw (juce::Graphics&, juce::Rectangle<float>, juce::Colour) const;
    bool isDangerous() const { return danger; }

private:
    ds::Icon icon = ds::Icon::plus;
    const char* svg = nullptr;
    bool danger = false;
};

/** Menüzeile mit Icon; extra = Wert rechts (z. B. "3 Dateien"). */
void addMenuItem (juce::PopupMenu&, int id, const juce::String& text, ds::Icon, bool enabled = true, bool ticked = false,
                  const juce::String& extra = {}, bool danger = false);
void addMenuItem (juce::PopupMenu&, int id, const juce::String& text, const char* svgIcon, bool enabled = true,
                  bool ticked = false, const juce::String& extra = {}, bool danger = false);

/** Menü im Fenster öffnen (als Kind des Hauptfensters, damit es mit ins Seitenbild kommt). */
void showMenu (juce::PopupMenu&, juce::Component* target, std::function<void (int)> done, int minWidth = M::menuMinW);

/** Hier öffnen Menüs, Glocken-Fenster und Dialoge (der Fensterinhalt). Gesetzt vom LauncherComponent. */
inline juce::Component* overlayHost = nullptr;

//==============================================================================
// Icons aus dem Entwurf, die das Designsystem nicht hat (viewBox 20, Strich 1,5)
namespace icons
{
    inline constexpr const char* upload   = "M10 13V4 M6.5 7.5L10 4l3.5 3.5 M4 13v2.5a1 1 0 0 0 1 1h10a1 1 0 0 0 1-1V13";
    inline constexpr const char* file     = "M6 3h5.5L15 6.5V16a1 1 0 0 1-1 1H6a1 1 0 0 1-1-1V4a1 1 0 0 1 1-1z M11.5 3v3.5H15";
    inline constexpr const char* zip      = "M6 3h8a1 1 0 0 1 1 1v12a1 1 0 0 1-1 1H6a1 1 0 0 1-1-1V4a1 1 0 0 1 1-1z M10 3v2 M10 7v2 M8.8 11h2.4v3H8.8z";
    inline constexpr const char* broom    = "M12.5 3.5l-3 6 M6 10.5h7l1 6H5z M8 13.5v3 M11 13.5v3";
    inline constexpr const char* starOff  = "M10 3.5l1.9 4 4.3.5-3.2 3 .9 4.3L10 13.2l-3.9 2.1.9-4.3-3.2-3 4.3-.5z M3.5 16.5l13-13";
    inline constexpr const char* key      = "M7 10.5a3 3 0 1 1 0-.01 M10 10h7 M14.5 10v2.5 M16.5 10v2";
    inline constexpr const char* reinstall = "M15.5 8A6 6 0 0 0 4.7 6.5 M4.5 3.5v3h3 M4.5 12a6 6 0 0 0 10.8 1.5 M15.5 16.5v-3h-3";
    inline constexpr const char* grip     = "M7.5 5h.01 M12.5 5h.01 M7.5 10h.01 M12.5 10h.01 M7.5 15h.01 M12.5 15h.01";
    inline constexpr const char* pause    = "M7.5 5v10 M12.5 5v10";
    inline constexpr const char* arrowRight = "M4 10h12 M12 6l4 4-4 4";
    inline constexpr const char* sliders  = "M5 3.5v13 M10 3.5v13 M15 3.5v13 M3.2 12.5h3.6 M8.2 7h3.6 M13.2 11h3.6";
    inline constexpr const char* soundMap = "M5 6.2a1.4 1.4 0 1 0 0-.1Z M9 12.2a1.9 1.9 0 1 0 0-.1Z M13 5.2a1.6 1.6 0 1 0 0-.1Z M3.6 15a1.2 1.2 0 1 0 0-.1Z M14.4 15.4a1.2 1.2 0 1 0 0-.1Z";
    inline constexpr const char* minus    = "M4 10h12";
    inline constexpr const char* fitView  = "M4 8V4h4 M12 4h4v4 M16 12v4h-4 M8 16H4v-4";
    inline constexpr const char* camera   = "M3 6.5h3l1.5-2h5l1.5 2h3a1 1 0 0 1 1 1V15a1 1 0 0 1-1 1H3a1 1 0 0 1-1-1V7.5a1 1 0 0 1 1-1Z M13 11a3 3 0 1 1-6 0a3 3 0 1 1 6 0Z";
    inline constexpr const char* picture  = "M4 4h12a1 1 0 0 1 1 1v10a1 1 0 0 1-1 1H4a1 1 0 0 1-1-1V5a1 1 0 0 1 1-1Z M3.5 14l4-4 3 3 2.500-2.500 4 4 M12.8 7.500h.01";
    inline constexpr const char* heart    = "M10 16C10 16 3.5 12.3 3.5 7.9A3.3 3.3 0 0 1 10 6.3 3.3 3.3 0 0 1 16.5 7.9C16.5 12.3 10 16 10 16z";
    // dieselbe Form, mit Linien gefüllt (Icons werden nur als Linie gezeichnet)
    inline constexpr const char* heartFilled = "M10 16C10 16 3.5 12.3 3.5 7.9A3.3 3.3 0 0 1 10 6.3 3.3 3.3 0 0 1 16.5 7.9C16.5 12.3 10 16 10 16z M5 6.7h3.500 M11.500 6.700h3.500 M4.500 7.700h11 M4.500 8.700h11 M5 9.700h10 M5.700 10.700h8.600 M6.500 11.700h7 M7.500 12.700h5 M8.700 13.700h2.600 M9.500 14.700h1";
}
}
