#include "PbPaint.h"
#include "BinaryData.h"
#include <map>

using namespace juce;

namespace pb
{
//==============================================================================
FontOptions sans (float size, ds::Weight weight, bool tabular, float tracking)
{
    // Faderhaus: keine gesperrten Labels mehr. Gesperrt war nur, was früher GROSS stand -> normal, mind. 12 px SemiBold
    if (tracking > 0.0f)
        return ds::alu::font (jmax (12.0f, size), weight == ds::Weight::bold ? ds::Weight::semiBold : weight, tabular, 0.0f);
    return ds::alu::font (size, weight, tabular, tracking);
}

float textWidth (const FontOptions& f, const String& s)
{
    return GlyphArrangement::getStringWidth (Font (f), s);
}

void drawEllipsized (Graphics& g, const String& text, Rectangle<float> r, Justification j)
{
    g.drawText (text, r, j, true);
}

namespace
{
    /** Zeilenhöhe wie im Web: Schriftgröße × line-height (die Schrift ist mit withPointHeight gesetzt). */
    float lineHeightOf (const FontOptions& f, float lineHeight)
    {
        return (f.getPointHeight() > 0.0f ? f.getPointHeight() : Font (f).getHeight()) * lineHeight;
    }

    TextLayout makeLayout (const String& text, const FontOptions& f, Colour c, float width, float lineHeight)
    {
        AttributedString s;
        s.setWordWrap (AttributedString::byWord);
        s.setLineSpacing (jmax (0.0f, lineHeightOf (f, lineHeight) - Font (f).getHeight()));
        s.append (text, Font (f), c);
        TextLayout layout;
        layout.createLayout (s, jmax (1.0f, width));
        return layout;
    }
}

float wrappedHeight (const String& text, const FontOptions& f, float width, int maxLines, float lineHeight)
{
    if (text.isEmpty())
        return 0.0f;
    auto layout = makeLayout (text, f, Colours::black, width, lineHeight);
    const int lines = maxLines > 0 ? jmin (maxLines, layout.getNumLines()) : layout.getNumLines();
    return (float) lines * lineHeightOf (f, lineHeight);
}

float drawWrapped (Graphics& g, const String& text, const FontOptions& f, Colour c, Rectangle<float> r,
                   int maxLines, float lineHeight, Justification j)
{
    if (text.isEmpty())
        return 0.0f;

    auto layout = makeLayout (text, f, c, r.getWidth(), lineHeight);
    const float lineH = lineHeightOf (f, lineHeight);

    if (maxLines <= 0 || layout.getNumLines() <= maxLines)
    {
        const float h = (float) layout.getNumLines() * lineH;
        auto area = r.withHeight (h + 4.0f);
        if (j.testFlags (Justification::verticallyCentred))
            area = area.withY (r.getCentreY() - h * 0.5f);
        layout.draw (g, area);
        return h;
    }

    // Zeilen einzeln: die letzte mit "…" abschneiden
    float y = r.getY();
    g.setFont (Font (f));
    g.setColour (c);
    for (int i = 0; i < maxLines; ++i)
    {
        const auto& line = layout.getLine (i);
        const auto start = line.stringRange.getStart();
        auto end = line.stringRange.getEnd();
        if (i == maxLines - 1)
            end = text.length();
        auto part = text.substring (start, end).trim();
        g.drawText (part, Rectangle<float> (r.getX(), y, r.getWidth(), lineH), Justification::centredLeft, true);
        y += lineH;
    }
    return (float) maxLines * lineH;
}

String productPrefix (const String& name)
{
    for (auto* p : { "FH ", "PB " })
        if (name.startsWith (p))
            return String (p).trimEnd();
    return {};
}

String shortProductName (const String& name)
{
    const auto prefix = productPrefix (name);
    return prefix.isEmpty() ? name : name.substring (prefix.length() + 1);
}

float drawProductName (Graphics& g, const String& name, Rectangle<float> r, const FontOptions& f, Colour c, Justification j)
{
    g.setFont (Font (f));
    const auto prefix = productPrefix (name);   // "FH" (bzw. noch "PB") gedämpft vor dem Namen
    const auto rest = shortProductName (name);
    if (prefix.isEmpty() || textWidth (f, name) > r.getWidth())
    {
        if (prefix.isNotEmpty())
        {
            // Präfix gedämpft, Rest mit "…"
            const float pw = textWidth (f, prefix + " ");
            g.setColour (c.withMultipliedAlpha (0.55f));
            g.drawText (prefix, r.withWidth (pw), j);
            g.setColour (c);
            g.drawText (rest, r.withTrimmedLeft (pw), j, true);
            return r.getWidth();
        }
        g.setColour (c);
        g.drawText (name, r, j, true);
        return jmin (r.getWidth(), textWidth (f, name));
    }

    const float total = textWidth (f, name), pw = textWidth (f, prefix + " ");
    float x = r.getX();
    if (j.testFlags (Justification::horizontallyCentred)) x = r.getCentreX() - total * 0.5f;
    g.setColour (c.withMultipliedAlpha (0.55f));
    g.drawText (prefix, Rectangle<float> (x, r.getY(), pw, r.getHeight()), Justification::centredLeft);
    g.setColour (c);
    g.drawText (rest, Rectangle<float> (x + pw, r.getY(), total - pw + 2.0f, r.getHeight()), Justification::centredLeft);
    return total;
}

//==============================================================================
namespace paint
{
    namespace { void ringInside (Graphics&, Rectangle<float>, float); }   // weiter unten bei focusRing
    namespace
    {
        float scaleOf (Graphics& g)
        {
            return ds::alu::pixelScale (g);
        }

        void shadow (Graphics& g, const Path& p, Colour c, int radius, Point<int> offset)
        {
            cachedShadow (g, p, c, radius, offset);
        }

        Path rounded (Rectangle<float> r, float radius, bool topOnly = false)
        {
            Path p;
            p.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), radius, radius, true, true, ! topOnly, ! topOnly);
            return p;
        }
    }


    //--------------------------------------------------------------------------
    void cachedShadow (Graphics& g, const Path& path, Colour colour, int radius, Point<int> offset)
    {
        if (bypassShadowCache || path.isEmpty())
        {
            DropShadow (colour, radius, offset).drawForPath (g, path);
            return;
        }

        const float scale = ds::alu::pixelScale (g);
        const auto b = path.getBounds();
        if (b.isEmpty() || b.getWidth() * b.getHeight() > 4.0e6f)   // riesige Flächen nicht zwischenspeichern
        {
            DropShadow (colour, radius, offset).drawForPath (g, path);
            return;
        }

        // Form relativ zur eigenen Ecke: gleiche Form an anderer Stelle (Scrollen) trifft denselben Eintrag
        Path local (path);
        local.applyTransform (AffineTransform::translation (-b.getX(), -b.getY()));
        const int margin = radius + 2 + jmax (std::abs (offset.x), std::abs (offset.y));

        struct Entry { Image image; int64 bytes = 0; };
        static std::map<String, Entry> cache;
        static int64 cachedBytes = 0;

        const auto key = String::toHexString (local.toString().hashCode64()) + "|" + colour.toString() + "|" + String (radius) + "|"
                       + offset.toString() + "|" + String (scale, 3);

        auto it = cache.find (key);
        if (it == cache.end())
        {
            if (cachedBytes > (int64) 96 * 1024 * 1024)   // Obergrenze: dann von vorn (z.B. nach vielen Fenstergrößen)
            {
                cache.clear();
                cachedBytes = 0;
            }

            const int w = (int) std::ceil (b.getWidth()) + 2 * margin, h = (int) std::ceil (b.getHeight()) + 2 * margin;
            Image img (Image::ARGB, jmax (1, roundToInt ((float) w * scale)), jmax (1, roundToInt ((float) h * scale)), true);
            {
                Graphics ig (img);
                ig.addTransform (AffineTransform::scale (scale));
                Path shifted (local);
                shifted.applyTransform (AffineTransform::translation ((float) margin, (float) margin));
                DropShadow (colour, radius, offset).drawForPath (ig, shifted);
            }
            const int64 bytes = (int64) img.getWidth() * img.getHeight() * 4;
            cachedBytes += bytes;
            it = cache.emplace (key, Entry { img, bytes }).first;
        }

        const auto& img = it->second.image;
        g.drawImage (img, Rectangle<float> (b.getX() - (float) margin, b.getY() - (float) margin,
                                            (float) img.getWidth() / scale, (float) img.getHeight() / scale));
    }
    //--------------------------------------------------------------------------
    void plate (Graphics& g, Rectangle<int> bounds)
    {
        // Faderhaus: flach. Kopfzeile + Inhalt sind eine Fläche, die Leiste links eine eigene mit 1-px-Linie innen.
        const auto& f = T().fh;
        g.setColour (f.contentBg);
        g.fillRect (bounds);
        const auto side = bounds.withWidth (M::sidebarW).toFloat();
        g.setColour (f.sidebarBg);
        g.fillRect (side);
        g.setColour (f.sidebarLine);
        g.fillRect (side.getRight() - 1.0f, side.getY(), 1.0f, side.getHeight());
    }

    void engraved (Graphics& g, const String& text, Rectangle<float> r, Justification j, Colour c)
    {
        // Keine Gravur mehr (Faderhaus): nur der Text
        g.setColour (c);
        g.drawText (text, r, j, true);
    }

    void plateLabel (Graphics& g, const String& text, Rectangle<float> r, Justification j)
    {
        // „Bibliothek“: 12 px SemiBold, normale Schreibweise, ohne Sperrung
        g.setFont (Font (sans (12.0f, ds::Weight::semiBold)));
        engraved (g, text, r, j, T().fh.textLabel);
    }

    //--------------------------------------------------------------------------
    void field (Graphics& g, Rectangle<float> r)
    {
        // Inhalt: nur Fläche, keine Kante, kein Radius (steckt schon in plate)
        g.setColour (T().fh.contentBg);
        g.fillRect (r);
    }

    void card (Graphics& g, Rectangle<float> r, bool hover, float radius)
    {
        // Karte: nur Füllung, Radius 14; Hover = weicher Schatten 0/4/14, 8 % Schwarz
        const auto& t = T();
        const auto p = rounded (r, radius);
        if (hover)
            shadow (g, p, Colours::black.withAlpha (0.08f), 14, { 0, 4 });
        g.setColour (t.fh.cardBg);
        g.fillPath (p);
    }

    namespace
    {
        /** Pille: Radius höchstens Höhe / 2 (alle Bedienelemente, Handoff 3.5) */
        Path pill (Rectangle<float> r, float radius) { return rounded (r, jmin (radius, r.getHeight() * 0.5f)); }
    }

    void ctl (Graphics& g, Rectangle<float> r, float radius, State s, bool selected)
    {
        // Eine Regel für alle: Form nur durch Füllung, kein Rahmen, kein Schatten. Gewählt/an = primary.
        const auto& t = T();
        if (selected)
        {
            primary (g, r, radius, s);
            return;
        }
        g.setColour (s == State::pressed ? t.fh.fillPress : s == State::hover ? t.fh.fillHover : t.fh.fill);
        g.fillPath (pill (r, radius));
    }

    void primary (Graphics& g, Rectangle<float> r, float radius, State s)
    {
        const auto& t = T();
        g.setColour (s == State::pressed ? t.primaryPress : s == State::hover ? t.primaryHover : t.primary);
        g.fillPath (pill (r, radius));
    }

    void inset (Graphics& g, Rectangle<float> r, float radius, bool focused, bool error)
    {
        // Suche / Eingabe: gefüllt, ohne Rahmen und Innenschatten; Fehler = 1-px-Ring dangerInk
        const auto& t = T();
        const auto p = rounded (r, radius);
        g.setColour (t.fh.fill);
        g.fillPath (p);
        if (error)
        {
            g.setColour (t.dangerInk);
            g.strokePath (rounded (r.reduced (0.5f), radius), PathStrokeType (1.0f));
        }
        if (focused)
            ringInside (g, r, radius);   // Eingabefeld: Fokus auch nach Mausklick zeigen
    }

    void well (Graphics& g, Rectangle<float> r, float radius, bool topOnly)
    {
        // Dunkles Display (in beiden Modi dunkel): nur der Verlauf wellTop -> wellBottom
        const auto& f = T().fh;
        g.setGradientFill (ColourGradient (f.wellTop, 0.0f, r.getY(), f.wellBottom, 0.0f, r.getBottom(), false));
        g.fillPath (rounded (r, radius, topOnly));
    }

    void glyph (Graphics& g, const Path& path, Rectangle<float> area, Colour c, float strokeAt24, float viewBoxSize, bool glow)
    {
        if (path.isEmpty())
            return;

        const float scale = area.getWidth() / viewBoxSize;
        auto p = path;
        p.applyTransform (AffineTransform::scale (scale).translated (area.getX(), area.getY()));
        const float w = strokeAt24 * jmax (0.75f, scale);
        const PathStrokeType stroke (w, PathStrokeType::curved, PathStrokeType::rounded);

        if (glow)
        {
            Path stroked;
            stroke.createStrokedPath (stroked, p);
            cachedShadow (g, stroked, c.withAlpha (0.55f), 3, {});
        }

        g.setColour (c);
        g.strokePath (p, stroke);
    }

    bool previewCover = false;

    namespace
    {
        std::map<String, bool>& shotChoices() { static std::map<String, bool> m; return m; }
        Rectangle<float> dotRect (Rectangle<float> image, int i)
        {
            return Rectangle<float> (14.0f, 14.0f).withPosition (image.getX() + 8.0f + (float) i * 14.0f, image.getBottom() - 21.0f);
        }
    }

    Shots shotsFor (const std::map<String, Image>* previews, const String& id)
    {
        Shots s;
        if (previews != nullptr)
        {
            if (auto it = previews->find (id); it != previews->end() && it->second.isValid())           s.light = &it->second;
            if (auto it = previews->find (id + "-dark"); it != previews->end() && it->second.isValid())  s.dark = &it->second;
        }
        if ((s.light == nullptr || s.dark == nullptr) && onPreviewMissing)
            onPreviewMissing (id);
        return s;
    }

    bool showsDarkShot (const Shots& s, const String& id)
    {
        if (! s.both())
            return s.light == nullptr && s.dark != nullptr;
        if (auto it = shotChoices().find (id); it != shotChoices().end())
            return it->second;
        return ds::isDark();
    }

    const Image* currentShot (const Shots& s, const String& id)
    {
        return showsDarkShot (s, id) ? s.dark : s.light;
    }

    void chooseShot (const String& id, bool dark) { shotChoices()[id] = dark; }

    void shotDots (Graphics& g, Rectangle<float> image, bool darkActive)
    {
        for (int i = 0; i < 2; ++i)
        {
            const auto d = dotRect (image, i).withSizeKeepingCentre (7.0f, 7.0f);
            const bool on = (i == 1) == darkActive;
            g.setColour (Colours::black.withAlpha (0.35f));
            g.fillEllipse (d.expanded (1.5f));
            g.setColour (Colours::white.withAlpha (on ? 0.95f : 0.0f));
            g.fillEllipse (d);
            g.setColour (Colours::white.withAlpha (on ? 0.95f : 0.7f));
            g.drawEllipse (d, 1.2f);
        }
    }

    int shotDotAt (Rectangle<float> image, Point<float> p)
    {
        for (int i = 0; i < 2; ++i)
            if (dotRect (image, i).expanded (2.0f).contains (p))
                return i;
        return -1;
    }

    void productImage (Graphics& g, Rectangle<float> r, Colour pc, const String& id, const String& name,
                       const StringArray& formats, bool topOnly, float radius, float glyphSize, const Image* preview)
    {
        well (g, r, radius, topOnly);

        Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (rounded (r, radius, topOnly));

        // radiale Produktfarbe, Ellipse 60 % × 90 %, Mitte unten
        {
            const auto c = Point<float> (r.getCentreX(), r.getBottom());
            ColourGradient grad (pc.withAlpha (0.16f), c, pc.withAlpha (0.0f), c.translated (r.getWidth() * 0.42f, 0.0f), true);
            Graphics::ScopedSaveState st (g);
            g.addTransform (AffineTransform::scale (1.0f, (r.getHeight() * 0.9f) / (r.getWidth() * 0.6f), c.x, c.y));
            g.setGradientFill (grad);
            g.fillRect (r.expanded (r.getWidth(), r.getHeight() * 2.0f));
        }

        const bool hasShot = preview != nullptr && preview->isValid();
        if (hasShot)
        {
            // Screenshot ganz eingepasst (keine Verzerrung, nichts abgeschnitten): breite Plugins füllen die Breite,
            // hohe Apps die Höhe; oben Platz für Kennstreifen/Formate, rundum schmaler dunkler Rand
            const float pad = jlimit (8.0f, 22.0f, r.getHeight() * 0.07f);
            auto target = r.reduced (pad * 1.4f, 0.0f).withTrimmedTop (pad + 18.0f).withTrimmedBottom (pad + 14.0f);   // unten Platz für die Punkte
            if (previewCover)   // Variante "füllt": ganzer Bildbereich, zugeschnitten
                target = r;
            const float sc = previewCover ? jmax (target.getWidth() / (float) preview->getWidth(), target.getHeight() / (float) preview->getHeight())
                                          : jmin (target.getWidth() / (float) preview->getWidth(), target.getHeight() / (float) preview->getHeight());
            auto shot = Rectangle<float> ((float) preview->getWidth() * sc, (float) preview->getHeight() * sc).withCentre (target.getCentre());
            const float shotRadius = previewCover ? 0.0f : jmin (8.0f, radius * 0.6f);
            Path shotClip;
            shotClip.addRoundedRectangle (shot, shotRadius);
            cachedShadow (g, shotClip, Colours::black.withAlpha (0.45f), 12, { 0, 4 });
            Graphics::ScopedSaveState s2 (g);
            g.reduceClipRegion (shotClip);
            g.setImageResamplingQuality (Graphics::highResamplingQuality);
            g.setOpacity (1.0f);
            g.drawImage (*preview, shot);
        }
        else if (const auto& gp = productGlyph (id); ! gp.isEmpty())
        {
            glyph (g, gp, Rectangle<float> (glyphSize, glyphSize).withCentre (r.getCentre()), pc, 1.7f);
        }
        else
        {
            g.setColour (pc);
            g.setFont (Font (sans (glyphSize * 0.78f, ds::Weight::extraBold)));
            g.drawText (shortProductName (name).substring (0, 1), r, Justification::centred);
        }

        // Kennstreifen 4 × 16 bei (10, 10); mit Screenshot daneben das Produktsymbol klein als Abzeichen
        g.setColour (pc);
        g.fillRoundedRectangle (r.getX() + 10.0f, r.getY() + 10.0f, (float) M::tagW, (float) M::tagH, 2.0f);
        if (hasShot)
            if (const auto& gp = productGlyph (id); ! gp.isEmpty())
                glyph (g, gp, Rectangle<float> (r.getX() + 10.0f + (float) M::tagW + 6.0f, r.getY() + 8.0f, 20.0f, 20.0f), pc, 1.7f);

        // Formate oben rechts als Text
        if (! formats.isEmpty())
        {
            const auto f = sans (9.5f, ds::Weight::bold, false, 0.07f);
            g.setFont (Font (f));
            g.setColour (T().alu.scale);
            float x = r.getRight() - 10.0f;
            for (int i = formats.size(); --i >= 0;)
            {
                const auto text = upper (formats[i]);
                const float w = textWidth (f, text) + 1.0f;
                g.drawText (text, Rectangle<float> (x - w, r.getY() + 9.0f, w, 12.0f), Justification::centredRight);
                x -= w + 8.0f;
            }
        }
    }

    void tile (Graphics& g, Rectangle<float> r, float radius, Colour pc, const String& id, const String& name, float glyphFraction)
    {
        well (g, r, radius);

        {
            Graphics::ScopedSaveState s (g);
            g.reduceClipRegion (rounded (r, radius));
            const auto c = Point<float> (r.getCentreX(), r.getY() + r.getHeight() * 0.6f);
            Graphics::ScopedSaveState st (g);
            g.addTransform (AffineTransform::scale (1.0f, 0.8f / 0.7f, c.x, c.y));
            g.setGradientFill (ColourGradient (pc.withAlpha (0.13f), c, pc.withAlpha (0.0f), c.translated (r.getWidth() * 0.5f, 0.0f), true));
            g.fillRect (r.expanded (r.getWidth()));
        }

        const float side = r.getWidth() * glyphFraction;
        if (id == "plugin-launcher")
            faderhausMark (g, Rectangle<float> (side, side).withCentre (r.getCentre()), pc);
        else if (const auto& gp = productGlyph (id); ! gp.isEmpty())
            glyph (g, gp, Rectangle<float> (side, side).withCentre (r.getCentre()), pc, 1.8f);
        else
        {
            g.setColour (pc);
            g.setFont (Font (sans (side * 0.9f, ds::Weight::extraBold)));
            g.drawText (shortProductName (name).substring (0, 1), r, Justification::centred);
        }
    }

    void statusDot (Graphics& g, Point<float> c, Colour colour, bool on, float size)
    {
        // 6-px-Punkt, kein Glühen mehr
        g.setColour (on ? colour : T().fh.textLabel.withMultipliedAlpha (0.35f));
        g.fillEllipse (Rectangle<float> (size, size).withCentre (c));
    }

    void surface (Graphics& g, Rectangle<float> r, float radius, Elevation e)
    {
        const auto& f = T().fh;
        const auto p = rounded (r, radius);
        if (e == Elevation::banner)
        {
            // Update-Banner: noticeBg, 1-px-Linie, leichter Schatten 0/1/1
            shadow (g, p, Colours::black.withAlpha (0.06f), 1, { 0, 1 });
            g.setColour (f.noticeBg);
            g.fillPath (p);
            g.setColour (f.line);
            g.strokePath (rounded (r.reduced (0.5f), radius), PathStrokeType (1.0f));
            return;
        }
        // Menü, Glocken-Fenster, Dialog: 0,5-px-Ring + Schatten 0/12/32
        shadow (g, p, f.surfaceShadow, 32, { 0, 12 });
        g.setColour (f.surface);
        g.fillPath (p);
        g.setColour (f.surfaceRing);
        g.strokePath (rounded (r.reduced (0.25f), radius), PathStrokeType (0.5f));
    }

    namespace
    {
        AttributedString hintText (const String& bold, const String& text, float size)
        {
            const auto& t = T();
            AttributedString s;
            s.setWordWrap (AttributedString::byWord);
            s.setLineSpacing (jmax (0.0f, size * 1.45f - Font (sans (size)).getHeight()));
            if (bold.isNotEmpty())
                s.append (bold + " ", Font (sans (size, ds::Weight::bold)), t.alu.textTitle);
            s.append (text, Font (sans (size)), t.textBody);
            return s;
        }
    }

    float hintHeight (float width, const String& bold, const String& text, float size)
    {
        TextLayout l;
        l.createLayout (hintText (bold, text, size), jmax (1.0f, width - 2.0f * (float) M::hintPadX - 16.0f));
        return std::ceil (l.getHeight()) + 2.0f * (float) M::hintPadY + 1.0f;
    }

    float hint (Graphics& g, Rectangle<float> r, Colour dot, const String& bold, const String& text, float size)
    {
        const auto& t = T();
        const float h = hintHeight (r.getWidth(), bold, text, size);
        r = r.withHeight (h);
        const auto p = rounded (r.reduced (0.5f), M::hintRadius);
        g.setColour (t.hintBg);
        g.fillPath (p);

        auto inner = r.reduced ((float) M::hintPadX, (float) M::hintPadY);
        statusDot (g, { inner.getX() + 3.0f, inner.getY() + size * 0.72f }, dot);
        inner.removeFromLeft (16.0f);

        TextLayout l;
        l.createLayout (hintText (bold, text, size), inner.getWidth());
        l.draw (g, inner.withHeight (l.getHeight() + 2.0f));
        return h;
    }

    void hair (Graphics& g, float x0, float x1, float y)
    {
        // Trennlinie: 1 px line
        g.setColour (T().fh.line);
        g.fillRect (x0, y, x1 - x0, 1.0f);
    }

    void meter (Graphics& g, Rectangle<float> r, float fraction, Colour c)
    {
        g.setColour (T().tintStrong);
        g.fillRoundedRectangle (r, M::meterRadius);
        if (fraction > 0.0f)
        {
            g.setColour (c);
            g.fillRoundedRectangle (r.withWidth (jmax (r.getHeight(), r.getWidth() * jlimit (0.0f, 1.0f, fraction))), M::meterRadius);
        }
    }

    void segmentTrack (Graphics& g, Rectangle<float> r)
    {
        g.setColour (T().fh.fill);
        g.fillRoundedRectangle (r, M::segTrackRadius);
    }

    void segmentTab (Graphics& g, Rectangle<float> r, bool selected, bool over, bool down)
    {
        const auto& f = T().fh;
        if (selected)
        {
            const auto p = rounded (r, M::segTabRadius);
            if (! ds::isDark())
                shadow (g, p, f.segSelectedShadow, 3, { 0, 1 });
            g.setColour (f.segSelected);
            g.fillPath (p);
            if (! ds::isDark())
            {
                g.setColour (Colours::black.withAlpha (0.06f));
                g.strokePath (rounded (r.reduced (0.25f), M::segTabRadius), PathStrokeType (0.5f));
            }
        }
        else if (over || down)
        {
            g.setColour (down ? f.fill : f.fillSoft);
            g.fillRoundedRectangle (r, M::segTabRadius);
        }
    }

    namespace
    {
        /** Wurde der Fokus zuletzt per Tastatur (Tab) gesetzt? Ein Mausklick gibt Knöpfen auch den Fokus - dann
            soll kein Ring erscheinen. Fokuswechsel kurz nach einem Mausdruck zählen als Maus. */
        struct FocusMode : FocusChangeListener
        {
            bool keyboard = false;

            void globalFocusChanged (Component*) override
            {
                const auto& mouse = Desktop::getInstance().getMainMouseSource();
                const bool byMouse = ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown()
                                     || Time::getCurrentTime() - mouse.getLastMouseDownTime() < RelativeTime::milliseconds (600);
                keyboard = ! byMouse;
            }
        };

        FocusMode& focusMode()
        {
            static FocusMode* mode = []
            {
                auto* m = new FocusMode();   // lebt bis zum Programmende (Desktop hält nur einen Zeiger)
                Desktop::getInstance().addFocusChangeListener (m);
                return m;
            }();
            return *mode;
        }

        /** Ring ganz innerhalb der Form: wird nie vom Rand des Bauteils abgeschnitten (keine Ecken oder Punkte). */
        void ringInside (Graphics& g, Rectangle<float> r, float radius)
        {
            const float rad = jmax (0.0f, jmin (radius, r.getHeight() * 0.5f) - 1.0f);
            g.setColour (T().primary.withAlpha (0.75f));
            g.drawRoundedRectangle (r.reduced (1.0f), rad, 1.5f);
        }
    }

    void initFocusMode()
    {
        focusMode();
    }

    void focusRing (Graphics& g, Rectangle<float> r, float radius)
    {
        // Seit 2.1.4: nur bei Tastaturbedienung, dezent und vollständig innen (vorher 3 px außen -> am Rand abgeschnitten)
        if (focusMode().keyboard)
            ringInside (g, r, radius);
    }

    void icon (Graphics& g, ds::Icon i, Rectangle<float> area, Colour c)
    {
        ds::drawIcon (g, i, area, c);
    }

    void svgIcon (Graphics& g, const char* d, Rectangle<float> area, Colour c, float stroke)
    {
        const auto& p = svgPath (d);
        auto copy = p;
        const float scale = area.getWidth() / 20.0f;
        copy.applyTransform (AffineTransform::scale (scale).translated (area.getX(), area.getY()));
        g.setColour (c);
        g.strokePath (copy, PathStrokeType (stroke * jmax (0.75f, scale), PathStrokeType::curved, PathStrokeType::rounded));
    }

    void faderhausMark (Graphics& g, Rectangle<float> area, Colour c, bool /*glow*/)
    {
        // Faderhaus-Bildmarke (Kappe als Haus), einfarbig; bei 16/20/24/32 px die Pixelfassungen (LOGO.md)
        struct Mark { const char* data; int size; int grid; };
        static const Mark marks[] = {
            { BinaryData::faderhausmark16_svg, BinaryData::faderhausmark16_svgSize, 16 },
            { BinaryData::faderhausmark20_svg, BinaryData::faderhausmark20_svgSize, 20 },
            { BinaryData::faderhausmark24_svg, BinaryData::faderhausmark24_svgSize, 24 },
            { BinaryData::faderhausmark32_svg, BinaryData::faderhausmark32_svgSize, 32 },
            { BinaryData::faderhausmark_svg,   BinaryData::faderhausmark_svgSize,   256 },
        };
        static std::map<int, Path> paths;
        const float side = jmin (area.getWidth(), area.getHeight());
        int pick = 256;
        for (auto& m : marks)
            if (m.grid != 256 && std::abs (side - (float) m.grid) < 0.5f) { pick = m.grid; break; }

        auto it = paths.find (pick);
        if (it == paths.end())
        {
            Path p;
            for (auto& m : marks)
                if (m.grid == pick)
                    if (auto xml = parseXML (String::fromUTF8 (m.data, m.size)))
                        if (auto* el = xml->getChildByName ("path"))
                            p = Drawable::parseSVGPath (el->getStringAttribute ("d"));
            it = paths.emplace (pick, p).first;
        }

        const auto box = Rectangle<float> (side, side).withCentre (area.getCentre());
        auto p = it->second;
        p.applyTransform (AffineTransform::scale (side / (float) pick).translated (box.getX(), box.getY()));
        g.setColour (c);
        g.fillPath (p);
    }

    void dashed (Graphics& g, Rectangle<float> r, float radius, Colour c, float thickness)
    {
        Path outline;
        outline.addRoundedRectangle (r.reduced (thickness * 0.5f), radius);
        const float dashes[] = { 5.0f, 4.0f };
        Path d;
        PathStrokeType (thickness).createDashedStroke (d, outline, dashes, 2);
        g.setColour (c);
        g.fillPath (d);
    }

    void skeleton (Graphics& g, Rectangle<float> r, float radius)
    {
        g.setColour (T().hintBg);
        g.fillRoundedRectangle (r, radius);
    }
}

//==============================================================================
const Path& svgPath (const char* d)
{
    static std::map<const char*, Path> cache;
    auto it = cache.find (d);
    if (it == cache.end())
        it = cache.emplace (d, Drawable::parseSVGPath (String (d))).first;
    return it->second;
}

const Path& productGlyph (const String& id)
{
    // Strichsymbole aus dem Entwurf (mockup-html), viewBox 24
    static const std::map<String, const char*> glyphs {
        { "audio-splitter",       "M3 12h6 M9 12l5.5-5.5H21 M9 12l5.5 5.5H21" },
        { "hummingbird",          "M3 14c5 0 8-3 10-8 1 4 4 6 8 6-4 1-7 4-8 8-1-3-5-5-10-6z" },
        { "microwave",            "M3 5.5h18v13H3z M6 8.5h9v7H6z M18 9v.01 M18 12v.01 M18 15v.01" },
        { "vocal-chain",          "M12 3.5a3 3 0 0 0-3 3v5.5a3 3 0 0 0 6 0V6.5a3 3 0 0 0-3-3z M6 11.5a6 6 0 0 0 12 0 M12 17.5v3" },
        { "shufflefx",            "M3 7h4l10 10h4 M3 17h4l3-3 M14 10l3-3h4 M18.5 4.5L21 7l-2.5 2.5 M18.5 14.5L21 17l-2.5 2.5" },
        { "vocal-compressor",     "M3 18h5l4.5-8L21 7.5" },
        { "noise-gate",           "M2 17h4V7h5v10h3V7h5v10h3" },
        { "vocal-limiter",        "M2 18c3-7.5 6-11 9-11h11 M2 4.5h20" },
        { "vocal-denoise",        "M2 12h2l1.5-4 2 8 2-6 1.5 2H22" },
        { "pb-trance-gate",       "M2.5 16h3V8h3v8h3V8h3v8h3V8h3v8" },
        { "pb-delay",             "M4 6v12 M9.5 8.5v7 M14.5 10v4 M19 11.2v1.6" },
        { "pb-dual-delay",        "M3 7v10 M7.5 9v6 M11.5 10.5v3 M13.5 7v10 M17.5 9v6 M21 10.5v3" },
        { "pb-chorus",            "M2 9.5c3-4.5 6-4.5 10 0s7 4.5 10 0 M2 15c3-4.5 6-4.5 10 0s7 4.5 10 0" },
        { "pb-tape-stop",         "M3.5 6h17v12h-17z M8.5 12m-2.5 0a2.5 2.5 0 1 0 5 0a2.5 2.5 0 1 0-5 0 M15.5 12m-2.5 0a2.5 2.5 0 1 0 5 0a2.5 2.5 0 1 0-5 0" },
        { "pb-eq",                "M2 14c3.5 0 4.5-7 8-7s3.5 9 7 9 3-5 5-5" },
        { "pb-reverb",            "M3 18c4-9 14-9 18 0 M6.5 18c3-5.5 8-5.5 11 0 M10 18c1-2 3-2 4 0" },
        { "pb-ring-mod",          "M12 12m-8 0a8 8 0 1 0 16 0a8 8 0 1 0-16 0 M12 12m-3.5 0a3.5 3.5 0 1 0 7 0a3.5 3.5 0 1 0-7 0" },
        { "pb-flanger",           "M2 12c2 0 2.5-6 5-6s3 12 5 12 3-12 5-12 2.5 6 5 6" },
        { "pb-phaser",            "M2 12c1.5-4 3-4 4.5 0s3 4 4.5 0 3-4 4.5 0 3 4 4.5 0 M2 18h20 M2 6h20" },
        { "pb-frequency-shifter", "M2.5 13c2-6 4-6 6 0s4 6 6 0 M15 8h6 M18 5l3 3-3 3" },
        { "pb-ensemble",          "M2 12c2.5-6 5-6 7.5 0s5 6 7.5 0 3.5-3 5-3 M2 16c2.5-4 5-4 7.5 0 M2 8c2.5 4 5 4 7.5 0" },
        { "pb-stereo",            "M3 9.5c3-2 15-2 18 0 M3 12c3 2 15 2 18 0 M12 4v16" },
        { "pb-haas",              "M5 19l6-14 M13 19l6-14 M3 12h18" },
        { "pb-channel-mixer",     "M4 7h9 M17 7h3 M4 17h3 M11 17h9 M15 5v4 M9 15v4" },
        { "pb-filter",            "M2 9h9c3 0 4 2 5 5s2 5 6 5" },
        { "pb-gain",              "M4 18h16 M7 18v-5 M12 18V9 M17 18V5" },
        { "pb-pitch-shifter",     "M7 19V5 M3 9l4-4 4 4 M17 5v14 M13 15l4 4 4-4" },
        { "pb-reverser",          "M20 12H5 M9 8l-4 4 4 4 M20 7v10" },
        // seit dem Faderhaus-Go-live im Katalog (FH-Plugins mit neuem Rahmen)
        { "pb-leveler",           "M3 9h18 M3 15h18 M8 5v14 M16 7v10" },
        { "pb-compressor",        "M3 18h6l4-7 8-4" },
        { "pb-dynamics",          "M3 20l5-6h5l8-10" },
        { "pb-gate",              "M2 17h5V7h10v10h5" },
        { "pb-limiter",           "M2 18c3-7 6-11 9-11h11 M2 4.5h20" },
        { "pb-transient-shaper",  "M3 18V6l5 7h13" },
        { "pb-kick-duck",         "M3 5c2 10 6 13 18 13" },
        { "pb-bass-control",      "M2 14c3-7 5-7 7 0s4 7 7 0 3-4 6-4" },
        { "pb-low-end",           "M3 16c4-8 8-9 18-9 M3 20h18" },
        { "pb-tape",              "M3.5 6h17v12h-17z M8.5 12m-2.5 0a2.5 2.5 0 1 0 5 0a2.5 2.5 0 1 0-5 0 M15.5 12m-2.5 0a2.5 2.5 0 1 0 5 0a2.5 2.5 0 1 0-5 0 M8.5 18l2-3h3l2 3" },
        { "pb-vintage-comp",      "M12 12m-8 0a8 8 0 1 0 16 0a8 8 0 1 0-16 0 M12 12l4-4" },
        { "pb-vintage-eq",        "M5 4v16 M12 4v16 M19 4v16 M3 9h4 M10 15h4 M17 7h4" },
        { "pb-vintage-limiter",   "M4 17a8 8 0 0 1 16 0 M12 17l5-5" },
        { "pb-comb-filter",       "M2 12c1-5 2-5 3 0s2 5 3 0 2-5 3 0 2 5 3 0 2-5 3 0 2 5 3 0" },
        { "pb-ladder-filter",     "M2 8h9c3 0 4 3 5 6s2 6 6 6 M4 14h4 M4 18h4" },
        { "pb-nonlinear-filter",  "M2 9h8c2 0 3-3 5-3s2 13 7 13" },
        { "pb-formant-filter",    "M2 15c3-8 5-8 7 0s4-8 6-4 4 6 7 2" },
        { "pb-resonator",         "M5 4v16 M10 4v16 M15 4v16 M20 4v16 M3 12h19" },
        { "pb-bitcrush",          "M3 18h4v-4h4v-4h4V6h6" },
        { "pb-distortion",        "M3 12h4l2-7 3 14 3-14 2 7h4" },
        { "pb-phase-distortion",  "M3 12c4-8 6-8 9 0s5 8 9 0 M12 4v16" },
        { "pb-shaper",            "M3 20l6-10 6 4 6-10" },
        { "pb-saturation",        "M3 16c3 0 4-8 9-8s6 8 9 8" },
        { "pb-clipper",           "M2 12c2-6 4-6 5-6h10c1 0 3 0 5 6 M2 12c2 6 4 6 5 6h10c1 0 3 0 5-6" },
        { "pb-unlimiter",         "M2 5h20 M2 19c3-8 6-11 9-11 M15 8l3-4 3 4 M18 4v10" },
    };

    static std::map<String, Path> cache;
    static const Path empty;

    if (auto c = cache.find (id); c != cache.end())
        return c->second;

    auto it = glyphs.find (id);
    if (it == glyphs.end())
    {
        // Ähnliche ids (Nachfolger wie pb-delay-2) nehmen das Symbol des Vorgängers
        for (auto& [key, d] : glyphs)
            if (id.startsWith (key + "-"))
                return cache.emplace (id, Drawable::parseSVGPath (String (d))).first->second;
        return empty;
    }

    return cache.emplace (id, Drawable::parseSVGPath (String (it->second))).first->second;
}

//==============================================================================
int idealButtonWidth (Button& b)
{
    const bool small = (bool) b.getProperties()[smallProperty];
    const auto v = b.getProperties()[ds::variantProperty].toString();
    const auto f = sans (small ? 12.5f : 13.0f, v == "primary" ? ds::Weight::bold : ds::Weight::semiBold);
    const bool link = v == "link";
    float w = textWidth (link ? sans (13.5f, ds::Weight::semiBold) : f, b.getButtonText())
            + (link ? 0.0f : 2.0f * (small ? (float) M::btnSmallPadX : (float) M::btnPadX));
    if (b.getProperties().contains (iconProperty) || b.getProperties().contains (svgIconProperty) || b.getProperties().contains (dotProperty))
        w += (float) M::btnIcon + (float) M::btnGap;
    if ((bool) b.getProperties()[chevronProperty])
        w += 12.0f + 6.0f;
    if (b.getProperties().contains (trailingIconProperty))
        w += 14.0f + 6.0f;
    return (int) std::ceil (w) + 2;
}

//==============================================================================
IconButton::IconButton (const String& tooltip, ds::Icon i) : Button (tooltip), icon (i)
{
    setTooltip (tooltip);
    setMouseCursor (MouseCursor::PointingHandCursor);
}

void IconButton::paintButton (Graphics& g, bool over, bool down)
{
    const auto& t = T();
    auto r = getLocalBounds().toFloat();
    const bool on = getToggleState();
    const float side = jmin (r.getWidth(), r.getHeight());
    auto box = Rectangle<float> (side, side).withCentre (r.getCentre());

    // Icon-Knopf: rund, gefüllt wie alle Bedienelemente (Handoff 3.5)
    paint::ctl (g, box, side * 0.5f, down || on ? paint::State::pressed : over ? paint::State::hover : paint::State::normal);

    auto ink = t.fh.textTitle;
    if (! isEnabled())
        ink = ink.withMultipliedAlpha (0.45f);

    const float s = jmin (iconSize, side - 8.0f);
    const auto ia = Rectangle<float> (s, s).withCentre (box.getCentre());
    if (svg != nullptr) paint::svgIcon (g, svg, ia, ink);
    else                paint::icon (g, icon, ia, ink);

    if (count > 0)
    {
        const auto label = count > 9 ? String ("9+") : String (count);
        const auto f = sans (10.0f, ds::Weight::bold, true);
        const float w = jmax ((float) M::badgeMinW, textWidth (f, label) + 6.0f);
        const auto badge = Rectangle<float> (w, (float) M::badgeH).withPosition (box.getRight() - w + 1.0f - 1.0f, box.getY() + 2.0f - 4.0f);
        g.setColour (t.primary);
        g.fillRoundedRectangle (badge, (float) M::badgeH * 0.5f);
        g.setColour (t.onPrimary);
        g.setFont (Font (f));
        g.drawText (label, badge, Justification::centred);
    }

    if (hasKeyboardFocus (false) && isShowing())
        paint::focusRing (g, box, side * 0.5f);
}

//==============================================================================
void MenuIcon::draw (Graphics& g, Rectangle<float> area, Colour c) const
{
    if (svg != nullptr) paint::svgIcon (g, svg, area, c);
    else                paint::icon (g, icon, area, c);
}

void addMenuItem (PopupMenu& m, int id, const String& text, ds::Icon i, bool enabled, bool ticked, const String& extra, bool danger)
{
    PopupMenu::Item item (text);
    item.itemID = id;
    item.isEnabled = enabled;
    item.isTicked = ticked;
    item.image = std::make_unique<MenuIcon> (i, danger);
    item.shortcutKeyDescription = extra;
    m.addItem (std::move (item));
}

void addMenuItem (PopupMenu& m, int id, const String& text, const char* svgIcon, bool enabled, bool ticked, const String& extra, bool danger)
{
    PopupMenu::Item item (text);
    item.itemID = id;
    item.isEnabled = enabled;
    item.isTicked = ticked;
    item.image = std::make_unique<MenuIcon> (svgIcon, danger);
    item.shortcutKeyDescription = extra;
    m.addItem (std::move (item));
}

void showMenu (PopupMenu& m, Component* target, std::function<void (int)> done, int minWidth)
{
    auto options = PopupMenu::Options().withMinimumWidth (minWidth).withPreferredPopupDirection (PopupMenu::Options::PopupDirection::downwards);
    if (target != nullptr)
    {
        options = options.withTargetComponent (target);
        if (overlayHost != nullptr && overlayHost->isParentOf (target))
            options = options.withParentComponent (overlayHost);
    }

    m.showMenuAsync (options, [done = std::move (done)] (int r) { if (done) done (r); });
}
}
