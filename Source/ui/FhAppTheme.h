// FhAppTheme.h – App-Tokens (seit 03.12.2026 Faderhaus, flach; Namen aus der Alu-Zeit beibehalten)
// Quelle: Handoff von Claude Design (Faderhaus Alu). Baut auf ds::AluTheme (AluTheme.h) auf und ändert es nicht.
// Faderhaus nutzt eine gedämpfte Kopie davon (alu) plus eigene Tokens für Feld, Karte, Bedienelemente.
// Hell = Silber, Dunkel = Graphit. Gleiche Struktur und Geometrie, nur andere Werte.
#pragma once
#include "AluTheme.h"
#include "FaderhausTheme.h"

namespace pb
{
struct FhAppTheme
{
    // Gedämpfte Kopie des Alu-Themes. Gilt NUR für den Fensterrahmen (Leiste, Kopfzeile, Titelleiste)
    // und für Labels/Gravur darauf. Bedienelemente nutzen nicht mehr raised*/pressed*, sondern ctl*.
    ds::AluTheme alu;

    // Die neuen Faderhaus-Tokens (Leiste, Navigation, Segment, Fenster)
    fh::FaderhausTheme fh;

    // Feld: Inhaltsfläche jeder Seite, ungebürstet, oben links Radius 12 in die Platte eingelassen
    juce::Colour fieldTop, fieldBottom, fieldInner, fieldLine;

    // Karte: Produkt-, Collection-, Studio-, Genre-, Ordner-, News-, Hilfekarten, Sound-Liste
    juce::Colour cardTop, cardBottom, cardBorder, cardBorderHover, cardEdge, cardShadow;

    // Text auf Feld und Karte (ohne Gravur)
    juce::Colour textBody, textMuted, ink, inkHover;

    // Flache Bedienelemente (Knöpfe, Pillen, Chips, LED-Taster, gewählter Reiter)
    juce::Colour ctlBg, ctlHover, ctlPress, ctlBorder;
    juce::Colour tint, tintStrong;                 // Hover/gewählt ohne Fläche (Leiste, Icon-Knöpfe, Menüzeilen), Segment-Spur
    juce::Colour primary, primaryHover, primaryPress, onPrimary;   // Hauptaktion gefüllt
    juce::Colour selBg, selBorder;                 // Chip an, Filter gesetzt, LED-Taster an
    juce::Colour dangerInk, dangerBorder;          // gefährliche Aktion (Text + Rand)

    // Glatte Flächen: Menüs, Banner, Glocken-Fenster, Dialoge
    juce::Colour surface, surfaceBorder, scrim;

    // Text-Mulde (flach eingelassen): Suche, Eingabefelder
    juce::Colour insetTop, insetBottom, insetInner, insetBorder, insetBevel, insetText, insetPlaceholder;

    // Hinweisbox, Haarnaht
    juce::Colour hintBg, hairLo, hairHi;

    // Status-Punkte (gleich in beiden Modi) = meterLow / meterMid / negative aus PbAluTheme
    juce::Colour statusOk   { 0xFF4CC98A };
    juce::Colour statusUpd  { 0xFFF2C94C };
    juce::Colour statusErr  { 0xFFFF5B4F };
    juce::Colour accent     { 0xFF8C93FF };        // Alu-Indigo: läuft, gewählt, Fokus, aktive Icons, Fortschritt
    juce::Colour placeholderOnWell { 0xFF8C949E }; // Platzhalter in dunklen Mulden

    static const FhAppTheme& get (bool isDark)
    {
        static const FhAppTheme light = makeLight(), dark = makeDark();
        return isDark ? dark : light;
    }

private:
    static juce::Colour c (juce::uint32 rgb)              { return juce::Colour (0xFF000000 | rgb); }
    static juce::Colour a (juce::uint32 rgb, float alpha) { return juce::Colour (0xFF000000 | rgb).withAlpha (alpha); }

    // Faderhaus (Handoff 03.12.2026): die alten Feldnamen bleiben, ihre Werte kommen aus fh::FaderhausTheme.
    // Flach: keine Bürstung, keine Gravur, keine Ränder an Bedienelementen, kein Indigo (accent = Textfarbe).
    static FhAppTheme make (bool dark)
    {
        const auto& f = fh::FaderhausTheme::get (dark);
        const auto none = juce::Colours::transparentBlack;
        FhAppTheme t;
        t.fh = f;
        t.alu = ds::AluTheme::get (dark);
        t.alu.plateTop = t.alu.plateBottom = f.contentBg;
        t.alu.brushAmount = 0.0f;           t.alu.plateSheen = none;   t.alu.edgeHi = none;
        t.alu.seamHi = none;                t.alu.seamLo = f.line;
        t.alu.engrave = none;
        t.alu.textTitle = f.textTitle;      t.alu.textLabel = f.textLabel;
        t.alu.textDisabled = f.textLabel.withMultipliedAlpha (0.55f);
        t.alu.wellTop = f.wellTop;          t.alu.wellBottom = f.wellBottom;
        t.alu.wellInner = none;             t.alu.wellBevel = none;     t.alu.glass = none;

        t.fieldTop = t.fieldBottom = f.contentBg;
        t.fieldInner = none;                t.fieldLine = none;
        t.cardTop = t.cardBottom = f.cardBg;
        t.cardBorder = t.cardBorderHover = t.cardEdge = none;
        t.cardShadow = juce::Colours::black.withAlpha (0.08f);
        t.textBody = f.textBody;            t.textMuted = f.textLabel;
        t.ink = f.textTitle;                t.inkHover = f.textBody;
        t.ctlBg = f.fill;                   t.ctlHover = f.fillHover;   t.ctlPress = f.fillPress;   t.ctlBorder = none;
        t.tint = f.fillSoft;                t.tintStrong = f.fill;
        t.primary = f.primary;              t.primaryHover = f.primaryHover; t.primaryPress = f.primaryPress; t.onPrimary = f.onPrimary;
        t.selBg = f.primary;                t.selBorder = none;
        t.dangerInk = f.dangerInk;          t.dangerBorder = none;
        t.surface = f.surface;              t.surfaceBorder = f.surfaceRing; t.scrim = f.scrim;
        t.insetTop = t.insetBottom = f.fill;
        t.insetInner = t.insetBorder = t.insetBevel = none;
        t.insetText = f.textTitle;          t.insetPlaceholder = f.textLabel;
        t.hintBg = f.hintBg;
        t.hairLo = f.line;                  t.hairHi = none;
        t.accent = f.textTitle;
        t.statusOk = f.statusOk;            t.statusUpd = f.statusUpd;  t.statusErr = f.statusErr;
        return t;
    }

    static FhAppTheme makeLight() { return make (false); }
    static FhAppTheme makeDark()  { return make (true); }
};

// Maße in logischen Pixeln (bei 1280 × 860). Hell und Dunkel identisch.
namespace appMetrics
{
    // Fenster
    constexpr int   windowW = 1280, windowH = 860, windowRadius = 12;
    constexpr int   sidebarW = 240, headerH = 88, winBtnW = 46, winBtnH = 32;   // Leiste 240 (Rückmeldung 05.12.: mehr Luft)
    constexpr int   sidebarPadX = 10, sidebarPadTop = 16, sidebarPadBottom = 16;
    constexpr int   logoTop = 44, logoMarkH = 44, logoWordH = 13, logoWordGap = 14, logoBottom = 60;   // Marke groß + Wortmarke darunter, mittig
    constexpr int   headerPadLeft = 32, headerPadRight = 164, headerGap = 12;   // rechts Platz für 3 Fensterknöpfe
    constexpr float fieldCornerRadius = 0.0f;                                  // Faderhaus: Inhalt ohne Kante
    constexpr int   pagePadTop = 28, pagePadX = 32, pagePadBottom = 64, sectionGap = 56;   // noch mehr Luft (2. Rückmeldung 05.12.)
    constexpr int   pageMaxW = 1240;                                           // nicht mehr genutzt: Seiten nehmen seit 2.1.4 die volle Breite

    // Leiste
    constexpr int   navH = 32, navRadius = 7, navIcon = 16, navGap = 12, navPadX = 12;

    // Kopfzeile
    constexpr int   searchH = 40, searchMaxW = 720, iconBtn = 32, iconBtnSmall = 28, iconBtnRadius = 16;   // rund
    constexpr float searchRadius = 10.0f;
    constexpr int   badgeH = 15, badgeMinW = 15;                               // Zähler an der Glocke

    // Bedienelemente
    constexpr int   btnH = 32, btnSmallH = 28, btnPadX = 14, btnSmallPadX = 11, btnIcon = 14, btnGap = 8;
    constexpr float btnRadius = 16.0f, btnSmallRadius = 14.0f;              // Pille: Radius = Höhe / 2
    constexpr int   segTrackH = 34, segPad = 2, segTabH = 30, segTabPadX = 14;
    constexpr float segTrackRadius = 9.0f, segTabRadius = 7.0f;
    constexpr int   pillH = 32, pillPadL = 11, pillPadR = 9;  constexpr float pillRadius = 16.0f;
    constexpr int   chipH = 30, chipPadX = 14;                 // Radius = chipH / 2
    constexpr int   toggleH = 32;                              constexpr float toggleRadius = 16.0f;
    constexpr int   inputH = 34, inputPadX = 12;               constexpr float inputRadius = 9.0f;
    constexpr int   menuPad = 4, menuRowH = 30, menuMinW = 200; constexpr float menuRadius = 12.0f, menuRowRadius = 6.0f;
    constexpr int   statusDot = 6;                             // LED als Statuspunkt

    // Karten und Raster
    constexpr float cardRadius = 14.0f, displayRadius = 10.0f;
    constexpr int   gridGap = 24, productMinW = 260, collectionMinW = 320, studioMinW = 220, collectionGap = 24;
    constexpr int   productImageH = 168, studioImageH = 110, cardPadX = 18, cardPadTop = 16, cardPadBottom = 18;
    constexpr int   collageSize = 96, collageTile = 46, collageGap = 4;  constexpr float collageTileRadius = 7.0f;
    constexpr int   meterH = 6;                                constexpr float meterRadius = 3.0f;
    constexpr int   tagW = 4, tagH = 16;                       // Kennstreifen im Produktbild

    // Meldungen
    constexpr int   bannerH = 46;                              constexpr float bannerRadius = 9.0f;
    constexpr float hintRadius = 12.0f;  constexpr int hintPadX = 14, hintPadY = 11;
    constexpr int   dialogW = 460, dialogHeadH = 52, dialogPad = 18;  constexpr float dialogRadius = 12.0f;
    constexpr int   popoverW = 380;                            constexpr float popoverRadius = 12.0f;

    // Einstellungen
    constexpr int   settingsTitleCol = 240, settingsActionCol = 150, settingsColGap = 28, settingsRowPadY = 22;

    // Sample Packs
    constexpr int   genreTileH = 150, genreCaptionH = 46, folderTileH = 92, soundRowH = 48, waveH = 28;
}
} // namespace pb
