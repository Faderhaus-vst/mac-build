// GenreCover.h – Cover für die Genre-Kacheln (Sample Packs)
//
// Zwei Wege:
//  1. Bekanntes Genre (33 Stück): SVG aus svg/ als BinaryData einbinden und zeichnen.
//  2. Eigenes Genre (beliebiger Name): Cover wird hier aus dem Namen erzeugt.
//     Gleicher Name -> immer gleiches Bild. Referenz: generator/covers.py, Funktion eigenes().
//
// Beide werden im Entwurfsraum 520 x 208 gezeichnet und mittig zugeschnitten in die Kachel gelegt
// (wie CSS object-fit: cover). Am besten einmal pro Genre und Größe in ein juce::Image cachen.
#pragma once
#include <juce_graphics/juce_graphics.h>

namespace fh::genrecover
{
constexpr float designW = 520.0f, designH = 208.0f;

// ── Hilfen ──────────────────────────────────────────────────────────────
inline juce::uint32 fnv1a (const juce::String& name)
{
    juce::uint32 h = 0x811C9DC5u;
    const juce::String key = name.trim().toLowerCase();   // muss leben, solange gelesen wird
    for (auto* p = key.toRawUTF8(); *p != 0; ++p)
    {
        h ^= (juce::uint8) *p;
        h *= 0x01000193u;
    }
    return h;
}

struct XorShift
{
    juce::uint32 x;
    explicit XorShift (juce::uint32 seed) : x (seed | 1u) {}
    juce::uint32 next() { x ^= x << 13; x ^= x >> 17; x ^= x << 5; return x; }
    float uniform (float a, float b) { return a + (float) (next() / 4294967296.0) * (b - a); }
};

struct Palette { juce::uint32 top, bottom, motif, light; };

inline const Palette palettes[12] = {
    { 0x2B2E7A, 0x5B3FD1, 0xFFB86B, 0xFFFFFF }, { 0x0F4C5C, 0x1C8C8C, 0xFFD166, 0xFFFFFF },
    { 0x5C1A33, 0xB23A48, 0xFFCB77, 0xFFFFFF }, { 0x1E3D2F, 0x3A7D44, 0xF2E86D, 0xFFFFFF },
    { 0x3D1A5C, 0x8E3FBF, 0x7EE8FA, 0xFFFFFF }, { 0x7A2E0E, 0xE0662B, 0xFFE3B3, 0xFFFFFF },
    { 0x0E2A47, 0x2F6FB3, 0x9BF6FF, 0xFFFFFF }, { 0x4A3B2A, 0x9C7A4D, 0xF6E7C8, 0xFFFFFF },
    { 0x1F1F2E, 0x4A4D6B, 0xFF7AA2, 0xFFFFFF }, { 0x06403A, 0x0FA389, 0xFFF3B0, 0xFFFFFF },
    { 0x4B0F3A, 0xC2187A, 0xFFD6EC, 0xFFFFFF }, { 0x232528, 0x4A4D53, 0xE6E8EB, 0xFFFFFF },
};

inline juce::Colour col (juce::uint32 rgb, float a = 1.0f) { return juce::Colour (0xFF000000u | rgb).withAlpha (a); }

inline void fillCircle (juce::Graphics& g, float cx, float cy, float r) { g.fillEllipse (cx - r, cy - r, 2 * r, 2 * r); }

// ── Eigenes Genre: im Raum 520 x 208 zeichnen ──────────────────────────
inline void paintCustom (juce::Graphics& g, const juce::String& name)
{
    const float w = designW, h = designH;
    const auto hsh = fnv1a (name);
    const auto& p  = palettes[hsh % 12];
    const int motif = (int) ((hsh >> 8) % 6);       // 0 ringe, 1 streifen, 2 raster, 3 wellen, 4 kreise, 5 balken
    const juce::uint32 v = (hsh >> 16) & 0xFFFF;

    const float fx = 0.25f + (float) (v & 0xFF) / 255.0f * 0.5f;
    const float fy = 0.30f + (float) ((v >> 8) & 0xFF) / 255.0f * 0.4f;
    const float cx = w * fx, cy = h * fy;
    const auto m = col (p.motif), l = col (p.light);

    // Hintergrund: Diagonale oben links -> unten rechts
    g.setGradientFill ({ col (p.top), 0, 0, col (p.bottom), w, h, false });
    g.fillRect (0.0f, 0.0f, w, h);
    // Leuchten am Schwerpunkt
    g.setGradientFill ({ m.withAlpha (0.35f), cx, cy, m.withAlpha (0.0f), cx + 180, cy, true });
    g.fillRect (0.0f, 0.0f, w, h);
    // große, kaum sichtbare Scheibe gegenüber
    g.setColour (l.withAlpha (0.08f));
    fillCircle (g, w * (1 - fx), h * (1.15f - fy * 0.5f), 120);

    switch (motif)
    {
        case 0: // ringe
            for (int i = 0; i < 7; ++i)
            {
                const float r = 16.0f + i * 18.0f;
                g.setColour (m.withAlpha (1.0f - i * 0.12f));
                g.drawEllipse (cx - r, cy - r, 2 * r, 2 * r, (i % 2 == 0) ? 2.5f : 1.2f);
            }
            g.setColour (l); fillCircle (g, cx, cy, 10);
            break;

        case 1: // streifen
            for (int i = -6; i < 22; ++i)
            {
                const float x = i * 30.0f;
                juce::Path s;
                s.startNewSubPath (x, h); s.lineTo (x + 12, h); s.lineTo (x + 12 + h * 0.6f, 0); s.lineTo (x + h * 0.6f, 0); s.closeSubPath();
                g.setColour (i % 3 == 0 ? m.withAlpha (0.85f) : l.withAlpha (0.12f));
                g.fillPath (s);
            }
            break;

        case 2: // raster
        {
            const float gs = 22.0f;
            for (int yi = 0; yi <= (int) (h / gs); ++yi)
                for (int xi = 0; xi <= (int) (w / gs); ++xi)
                {
                    const float x = xi * gs + gs / 2, y = yi * gs + gs / 2;
                    const float t = juce::jmax (0.0f, 1.0f - std::hypot ((x - cx) / w, (y - cy) / h) * 2.0f);
                    if (t > 0.08f) { g.setColour (m.withAlpha (0.35f + 0.65f * t)); fillCircle (g, x, y, 1.5f + t * 7.0f); }
                }
            break;
        }

        case 3: // wellen
            for (int i = 0; i < 6; ++i)
            {
                const float y0 = h * 0.25f + i * 24.0f, amp = 12.0f + i * 3.0f;
                const float period = 180.0f + (float) (v % 7) * 12.0f, phase = i * 0.7f;
                juce::Path wv;
                for (float x = -10.0f; x <= w + 10.0f + 4.0f; x += 4.0f)
                {
                    const float y = y0 + amp * std::sin (x / period * juce::MathConstants<float>::twoPi + phase);
                    if (x == -10.0f) wv.startNewSubPath (x, y); else wv.lineTo (x, y);
                }
                g.setColour ((i % 2 == 0 ? m : l).withAlpha (0.9f - i * 0.1f));
                g.strokePath (wv, juce::PathStrokeType ((i % 2 == 0) ? 3.0f : 1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            break;

        case 4: // kreise
        {
            XorShift rnd (v);
            for (int i = 0; i < 7; ++i)
            {
                const float r = rnd.uniform (20, 70);   // Reihenfolge r, x, y beibehalten!
                const float x = rnd.uniform (0, w);
                const float y = rnd.uniform (0, h);
                g.setColour (i % 2 == 0 ? m.withAlpha (0.85f) : l.withAlpha (0.18f));
                fillCircle (g, x, y, r);
            }
            break;
        }

        default: // balken
        {
            const int n = 26; const float bw = w / n;
            for (int i = 0; i < n; ++i)
            {
                const float bh = (0.25f + 0.75f * std::abs (std::sin (i * 0.5f + v * 0.01f))) * h * 0.7f;
                g.setColour (i % 4 ? m.withAlpha (0.9f) : l.withAlpha (0.6f));
                g.fillRoundedRectangle (i * bw + 3, h - bh - 14, bw - 6, bh, (bw - 6) / 2);
            }
            break;
        }
    }
}

// ── In die Kachel legen: mittig zuschneiden, Ecken 10 px ───────────────
// svgOrNull: Drawable des bekannten Genres (aus BinaryData), sonst nullptr -> eigenes Cover.
inline void paintCover (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& name,
                        const juce::Drawable* svgOrNull, float cornerRadius = 10.0f)
{
    juce::Graphics::ScopedSaveState ss (g);
    juce::Path clip; clip.addRoundedRectangle (area, cornerRadius);
    g.reduceClipRegion (clip);

    const float scale = juce::jmax (area.getWidth() / designW, area.getHeight() / designH);
    const float ox = area.getCentreX() - designW * scale * 0.5f;
    const float oy = area.getCentreY() - designH * scale * 0.5f;
    g.addTransform (juce::AffineTransform::scale (scale).translated (ox, oy));

    if (svgOrNull != nullptr) svgOrNull->draw (g, 1.0f);
    else                      paintCustom (g, name);
}
} // namespace fh::genrecover
