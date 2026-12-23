#include "SampleArt.h"
#include "SampleLibrary.h"
#include "UiCommon.h"
#include "GenreCover.h"
#include "BinaryData.h"

using namespace juce;

namespace SampleArt
{
    namespace
    {
        /** Icon in 20er-Koordinaten zeichnen: Pfad wird auf 'area' skaliert, Strich 1,5 px bei 20 px. */
        struct Pen
        {
            Graphics& g;
            Rectangle<float> area;
            Colour colour;

            float scale() const { return area.getWidth() / 20.0f; }

            void stroke (Path p) const
            {
                p.applyTransform (AffineTransform::scale (scale()).translated (area.getX(), area.getY()));
                g.setColour (colour);
                g.strokePath (p, PathStrokeType (1.5f * scale(), PathStrokeType::curved, PathStrokeType::rounded));
            }

            void fill (Path p) const
            {
                p.applyTransform (AffineTransform::scale (scale()).translated (area.getX(), area.getY()));
                g.setColour (colour);
                g.fillPath (p);
            }
        };

        Path ellipse (float cx, float cy, float rx, float ry)
        {
            Path p;
            p.addEllipse (cx - rx, cy - ry, 2 * rx, 2 * ry);
            return p;
        }

        Path line (float x1, float y1, float x2, float y2)
        {
            Path p;
            p.startNewSubPath (x1, y1);
            p.lineTo (x2, y2);
            return p;
        }

        Path wave (float x0, float x1, float y, float amp, float periods, float decay)
        {
            Path p;
            for (int i = 0; i <= 60; ++i)
            {
                const float t = (float) i / 60.0f;
                const float a = amp * std::pow (1.0f - t, decay);
                const float yy = y - a * std::sin (t * periods * MathConstants<float>::twoPi);
                if (i == 0) p.startNewSubPath (x0, yy); else p.lineTo (x0 + t * (x1 - x0), yy);
            }
            return p;
        }

        /** Becken mit Ständer (Hi Hat geschlossen/offen, Crash). */
        void cymbalStand (const Pen& pen, std::initializer_list<float> cymbalYs, float tilt = 0.0f)
        {
            for (auto y : cymbalYs)
            {
                Path c = ellipse (10.0f, y, 7.5f, 1.6f);
                c.applyTransform (AffineTransform::rotation (tilt, 10.0f, y));
                pen.stroke (c);
            }
            pen.stroke (line (10.0f, *cymbalYs.begin() - 2.0f, 10.0f, 17.0f));
            Path base;
            base.startNewSubPath (6.0f, 18.0f);
            base.lineTo (10.0f, 15.5f);
            base.lineTo (14.0f, 18.0f);
            pen.stroke (base);
        }
    }

    void drawAreaIcon (Graphics& g, const String& areaName, Rectangle<float> area, Colour colour)
    {
        const Pen pen { g, area.withSizeKeepingCentre (jmin (area.getWidth(), area.getHeight()), jmin (area.getWidth(), area.getHeight())),
                        colour };
        const auto kind = SampleLibrary::standardAreaFor (areaName);

        if (kind == "Kicks")
        {
            pen.stroke (ellipse (10, 10, 7.5f, 7.5f));
            pen.stroke (ellipse (10, 10, 3.0f, 3.0f));
            pen.fill (ellipse (10, 10, 0.9f, 0.9f));
        }
        else if (kind == "808s")
        {
            pen.stroke (wave (2.5f, 17.5f, 10.0f, 6.0f, 2.5f, 1.6f));
        }
        else if (kind == "Snares")
        {
            pen.stroke (ellipse (10, 7.5f, 7.0f, 2.2f));
            Path body;
            body.startNewSubPath (3.0f, 7.5f);
            body.lineTo (3.0f, 13.5f);
            body.addCentredArc (10.0f, 13.5f, 7.0f, 2.2f, 0.0f, -MathConstants<float>::halfPi, MathConstants<float>::halfPi, false);
            body.lineTo (17.0f, 7.5f);
            pen.stroke (body);
            pen.stroke (line (6.0f, 2.0f, 9.5f, 6.0f));
            pen.stroke (line (14.0f, 2.0f, 10.5f, 6.0f));
        }
        else if (kind == "Claps")
        {
            for (float side : { -1.0f, 1.0f })
            {
                Path palm;
                palm.addRoundedRectangle (-2.4f, -5.0f, 4.8f, 10.0f, 2.4f);
                palm.applyTransform (AffineTransform::rotation (side * 0.38f).translated (10.0f + side * 2.6f, 12.0f));
                pen.stroke (palm);
            }
            pen.stroke (line (10.0f, 2.0f, 10.0f, 3.6f));
            pen.stroke (line (5.5f, 3.2f, 6.6f, 4.6f));
            pen.stroke (line (14.5f, 3.2f, 13.4f, 4.6f));
        }
        else if (kind == "Hi Hats")
        {
            cymbalStand (pen, { 6.5f, 8.6f });
        }
        else if (kind == "Open Hats")
        {
            cymbalStand (pen, { 4.5f, 9.5f });
            pen.stroke (line (4.0f, 7.0f, 2.5f, 7.0f));
            pen.stroke (line (16.0f, 7.0f, 17.5f, 7.0f));
        }
        else if (kind == "Cymbals")
        {
            cymbalStand (pen, { 6.0f }, -0.25f);
        }
        else if (kind == "Percussion")
        {
            for (float x : { 6.0f, 14.0f })
            {
                Path drum;
                drum.startNewSubPath (x - 3.6f, 5.0f);
                drum.lineTo (x - 2.4f, 17.0f);
                drum.lineTo (x + 2.4f, 17.0f);
                drum.lineTo (x + 3.6f, 5.0f);
                pen.stroke (drum);
                pen.stroke (ellipse (x, 5.0f, 3.6f, 1.3f));
            }
        }
        else if (kind == "Rims")
        {
            pen.stroke (ellipse (10, 12, 7.5f, 4.5f));
            pen.stroke (line (3.0f, 3.0f, 15.0f, 11.0f));
        }
        else if (kind == "Snaps")
        {
            pen.stroke (ellipse (8.0f, 12.0f, 3.5f, 3.5f));
            pen.stroke (line (13.5f, 6.5f, 16.0f, 4.0f));
            pen.stroke (line (14.5f, 9.5f, 18.0f, 9.0f));
            pen.stroke (line (11.0f, 5.5f, 11.5f, 2.0f));
        }
        else if (kind == "Cowbells")
        {
            Path bell;
            bell.startNewSubPath (7.5f, 5.0f);
            bell.lineTo (12.5f, 5.0f);
            bell.lineTo (15.5f, 16.0f);
            bell.lineTo (4.5f, 16.0f);
            bell.closeSubPath();
            pen.stroke (bell);
            pen.stroke (line (10.0f, 5.0f, 10.0f, 2.5f));
        }
        else if (kind == "Fills")
        {
            for (int i = 0; i < 4; ++i)
            {
                const float x = 3.5f + (float) i * 4.3f, h = 3.0f + (float) i * 3.0f;
                pen.stroke (line (x, 17.0f, x, 17.0f - h));
            }
        }
        else if (kind == "FX")
        {
            Path star;
            star.addStar ({ 9.0f, 11.0f }, 4, 2.0f, 7.0f, 0.0f);
            pen.stroke (star);
            Path small;
            small.addStar ({ 16.0f, 4.5f }, 4, 0.9f, 2.6f, 0.0f);
            pen.stroke (small);
        }
        else if (kind == "Textures")
        {
            pen.stroke (wave (2.5f, 17.5f, 5.5f, 1.4f, 2.0f, 0.0f));
            pen.stroke (wave (2.5f, 17.5f, 10.0f, 1.4f, 2.0f, 0.0f));
            pen.stroke (wave (2.5f, 17.5f, 14.5f, 1.4f, 2.0f, 0.0f));
        }
        else if (kind == "Vocals")
        {
            Path capsule;
            capsule.addRoundedRectangle (7.0f, 2.0f, 6.0f, 9.5f, 3.0f);
            pen.stroke (capsule);
            Path holder;
            holder.addCentredArc (10.0f, 9.0f, 5.0f, 4.5f, 0.0f, MathConstants<float>::halfPi, MathConstants<float>::halfPi * 3.0f, true);
            pen.stroke (holder);
            pen.stroke (line (10.0f, 13.5f, 10.0f, 17.5f));
            pen.stroke (line (7.0f, 17.5f, 13.0f, 17.5f));
        }
        else if (kind == "Bass")
        {
            pen.stroke (wave (2.5f, 17.5f, 10.0f, 5.5f, 1.5f, 0.0f));
        }
        else if (kind == "Melodies")
        {
            pen.fill (ellipse (6.5f, 15.0f, 2.6f, 2.0f));
            pen.fill (ellipse (14.5f, 13.0f, 2.6f, 2.0f));
            Path beam;
            beam.startNewSubPath (9.0f, 15.0f);
            beam.lineTo (9.0f, 4.5f);
            beam.lineTo (17.0f, 2.5f);
            beam.lineTo (17.0f, 13.0f);
            pen.stroke (beam);
        }
        else if (kind == "Loops")
        {
            ds::drawIcon (g, ds::Icon::refresh, pen.area, colour);
        }
        else if (kind == "One Shots")
        {
            Path env;
            env.startNewSubPath (3.0f, 16.5f);
            env.lineTo (5.0f, 3.5f);
            env.quadraticTo (6.5f, 15.0f, 17.0f, 16.5f);
            pen.stroke (env);
        }
        else if (kind == "MIDI")
        {
            Path keys;
            keys.addRoundedRectangle (2.5f, 4.0f, 15.0f, 12.0f, 2.0f);
            pen.stroke (keys);
            for (float x : { 7.5f, 12.5f })
                pen.stroke (line (x, 10.5f, x, 16.0f));
            for (float x : { 7.5f, 12.5f })
            {
                Path k;
                k.addRectangle (x - 1.3f, 4.0f, 2.6f, 6.5f);
                pen.fill (k);
            }
        }
        else
        {
            ds::drawIcon (g, ds::Icon::folder, pen.area, colour);
        }
    }

    //==============================================================================
    namespace
    {
        String genreKey (const String& genre)
        {
            String key;
            for (auto c : genre.toLowerCase().replace ("&", "n"))   // "R&B" -> "rnb", "Drum & Bass" -> "drumnbass"
                if (CharacterFunctions::isLetterOrDigit (c))
                    key << String::charToString (c);
            return key;
        }

        /** Bildmotiv eines Genres - passend zum Klang, damit jedes Cover anders aussieht. */
        enum class Motif { rings, slashes, shards, retroGrid, eqBars, dotGrid, pulse, waves, scanlines, zigzag, bubbles, sunset, bolts };

        Motif motifFor (const String& key)
        {
            static const std::map<String, Motif> known = {
                { "hiphop", Motif::rings },       { "boombap", Motif::rings },       { "rnb", Motif::rings },
                { "drill", Motif::slashes },      { "ukdrill", Motif::slashes },     { "grime", Motif::slashes },
                { "trap", Motif::shards },        { "rage", Motif::shards },         { "plugg", Motif::bubbles },
                { "pluggnb", Motif::bubbles },    { "cloudrap", Motif::sunset },     { "detroit", Motif::slashes },
                { "synthwave", Motif::retroGrid },{ "synthpop", Motif::retroGrid },  { "cyber", Motif::retroGrid },
                { "hyperpop", Motif::bubbles },   { "edm", Motif::eqBars },          { "dubstep", Motif::eqBars },
                { "hardstyle", Motif::eqBars },   { "techno", Motif::dotGrid },      { "techhouse", Motif::dotGrid },
                { "house", Motif::pulse },        { "deephouse", Motif::pulse },     { "ukgarage", Motif::pulse },
                { "afrobeats", Motif::waves },    { "afro", Motif::waves },          { "amapiano", Motif::waves },
                { "reggaeton", Motif::waves },    { "dancehall", Motif::waves },     { "latin", Motif::waves },
                { "brazilianfunk", Motif::zigzag },{ "jerseyclub", Motif::zigzag },  { "phonk", Motif::scanlines },
                { "pop", Motif::bubbles },        { "lofi", Motif::sunset },         { "vintage", Motif::sunset },
                { "vintagetyler", Motif::sunset },{ "drumbass", Motif::bolts },      { "drumandbass", Motif::bolts },
                { "dnb", Motif::bolts },          { "drumnbass", Motif::bolts },     { "extras", Motif::dotGrid },
            };

            if (auto it = known.find (key); it != known.end())
                return it->second;

            return (Motif) ((uint32) key.hashCode() % 13u);
        }
    }

    Colour genreColour (const String& genre)
    {
        static const std::map<String, uint32> known = {
            { "drill", 0xff3d6bff },     { "ukdrill", 0xff2f56d6 },   { "hiphop", 0xffe0a020 },   { "boombap", 0xffc0782f },
            { "trap", 0xffe8453c },      { "rnb", 0xffc2378f },       { "jerseyclub", 0xffff4fa3 },{ "phonk", 0xff8a2fd0 },
            { "rage", 0xffd8263a },      { "techno", 0xff1fb88a },    { "techhouse", 0xff17a37e }, { "house", 0xff22a7d8 },
            { "deephouse", 0xff1c6fb8 }, { "ukgarage", 0xff3fb8c9 },  { "cyber", 0xff17c3d6 },     { "synthpop", 0xffe957c4 },
            { "synthwave", 0xffd94ad6 }, { "vintage", 0xffc8843c },   { "vintagetyler", 0xffc8843c },{ "extras", 0xff6a6ff0 },
            { "afro", 0xfff08a24 },      { "afrobeats", 0xfff08a24 }, { "amapiano", 0xffe0b42a },  { "reggaeton", 0xffff7a3d },
            { "dancehall", 0xff2fbf5a }, { "latin", 0xffff5a4f },     { "brazilianfunk", 0xff20b45a },{ "pop", 0xffff6f91 },
            { "hyperpop", 0xffff3fd2 },  { "lofi", 0xff9b8cff },      { "cloudrap", 0xff7fa8ff },  { "plugg", 0xff9d6bff },
            { "pluggnb", 0xffb07cff },   { "detroit", 0xff5a7cff },   { "grime", 0xff6f8f2f },     { "edm", 0xff00b8ff },
            { "dubstep", 0xff7a3cff },   { "hardstyle", 0xffff3b3b }, { "drumbass", 0xffffb000 },  { "drumandbass", 0xffffb000 },
            { "dnb", 0xffffb000 },       { "drumnbass", 0xffffb000 },
        };

        if (auto it = known.find (genreKey (genre)); it != known.end())
            return Colour (it->second);

        const float hue = (float) ((uint32) genre.hashCode() % 360u) / 360.0f;
        return Colour::fromHSV (hue, 0.7f, 0.9f, 1.0f);
    }

    namespace
    {
        /** Dateiname eines bekannten Genres ohne Bindestriche: "Drum & Bass" -> "drumundbass", "R&B" -> "rundb". */
        String coverKey (const String& genre)
        {
            auto s = genre.trim().toLowerCase().replace ("&", " und ").replace (" and ", " und ").replace (" n ", " und ");
            String key;
            for (auto c : s)
                if (CharacterFunctions::isLetterOrDigit (c))
                    key << String::charToString (c);
            // übliche Schreibweisen
            static const std::map<String, String> alias {
                { "dnb", "drumundbass" }, { "drumnbass", "drumundbass" }, { "drumbass", "drumundbass" },
                { "rnb", "rundb" }, { "randb", "rundb" }, { "ukg", "ukgarage" },
                { "brazilfunk", "brazilianfunk" }, { "funkbrasileiro", "brazilianfunk" },
            };
            if (auto it = alias.find (key); it != alias.end())
                return it->second;
            return key;
        }

        /** Die 33 Cover aus dem Handoff (Resources/genre-cover/*.svg als BinaryData), nach coverKey. */
        const std::map<String, std::unique_ptr<Drawable>>& knownCovers()
        {
            static const auto covers = []
            {
                std::map<String, std::unique_ptr<Drawable>> m;
                for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
                {
                    const String file (BinaryData::originalFilenames[i]);
                    if (! file.endsWithIgnoreCase (".svg") || file.startsWith ("faderhaus-"))
                        continue;
                    int size = 0;
                    const auto* data = BinaryData::getNamedResource (BinaryData::namedResourceList[i], size);
                    if (data == nullptr)
                        continue;
                    if (auto d = Drawable::createFromImageData (data, (size_t) size))
                        m[file.upToLastOccurrenceOf (".", false, false).removeCharacters ("-")] = std::move (d);
                }
                return m;
            }();
            return covers;
        }
    }

    const Drawable* knownGenreCover (const String& genre)
    {
        const auto& covers = knownCovers();
        if (auto it = covers.find (coverKey (genre)); it != covers.end())
            return it->second.get();
        return nullptr;
    }

    int knownGenreCoverCount()
    {
        return (int) knownCovers().size();
    }

    Image genreCover (const String& genre, int width, int height)
    {
        // Handoff Genre-Cover (05.12.): bekanntes Genre -> eigenes SVG, sonst aus dem Namen erzeugt;
        // im Raum 520 x 208 gezeichnet und mittig zugeschnitten (object-fit: cover). Ecken rundet die Kachel.
        Image img (Image::ARGB, jmax (1, width), jmax (1, height), true, SoftwareImageType());
        Graphics g (img);
        fh::genrecover::paintCover (g, img.getBounds().toFloat(), genre, knownGenreCover (genre), 0.0f);
        return img;
    }
}
