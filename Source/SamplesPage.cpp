#include "SamplesPage.h"
#include "SampleArt.h"

using namespace juce;
using namespace pb;

namespace
{
    String u (const char* s) { return String::fromUTF8 (s); }

    constexpr int pad = M::pagePadX, bodyTop = 22;
    constexpr int genreMinW = 240, packMinW = 320, genreTileH = M::genreTileH, folderMinW = 260, folderTileH = M::folderTileH, gap = M::gridGap, maxColumns = 12;
    constexpr int dropH = 110, listHeadH = 46, rowH = M::soundRowH, importRowH = 52;
    constexpr int maxSearchRows = 2000;

    String countText (int n, const String& one, const String& many)
    {
        return String (n) + " " + (n == 1 ? one : many);
    }

    /** Ordner-Icon als Bild für Menüeinträge ("Kicks" -> Trommel), in der Farbe der Menü-Icons. */
    std::unique_ptr<Drawable> areaMenuIcon (const String& areaName)
    {
        Image img (Image::ARGB, 40, 40, true);
        {
            Graphics g (img);
            SampleArt::drawAreaIcon (g, areaName, { 2.0f, 2.0f, 36.0f, 36.0f }, T().alu.textLabel);
        }
        auto d = std::make_unique<DrawableImage>();
        d->setImage (img);
        return d;
    }

    /** Tonart aus dem Dateinamen ("808 Glide F#" -> "F#", "pad_Am_120" -> "Am"). */
    String keyFromName (const String& name)
    {
        auto tokens = StringArray::fromTokens (name.replaceCharacters ("_-.()[]", "       "), " ", {});
        for (int i = tokens.size(); --i >= 0;)
        {
            const auto t = tokens[i];
            if (t.length() < 1 || t.length() > 4)
                continue;
            const auto c = t[0];
            if (c < 'A' || c > 'G')
                continue;
            auto rest = t.substring (1);
            if (rest.startsWith ("#") || rest.startsWith ("b")) rest = rest.substring (1);
            if (rest.isEmpty() || rest == "m" || rest == "min" || rest == "maj")
                return t.replace ("min", "m").replace ("maj", "");
        }
        return {};
    }

    /** Wellenform und Länge eines Sounds (im Hintergrund gelesen, gecacht). */
    struct WaveInfo { std::vector<float> peaks; double seconds = 0.0; bool ready = false; };
}

//==============================================================================
/** Ein fertiges Soundpack: Cover, Hörprobe, Laden/Aktualisieren/Entfernen. */
class SamplesPage::PackCard : public Component
{
public:
    static constexpr int coverH = 132, height = 312;

    PackCard (SamplesPage& o, const String& packId) : owner (o), id (packId)
    {
        for (auto* b : std::initializer_list<Button*> { &playButton, &mainButton, &openButton, &removeButton })
            addAndMakeVisible (b);

        pb::makeOnDark (playButton);
        playButton.onClick   = [this] { owner.togglePackPreview (id); };
        openButton.onClick   = [this] { owner.openInstalledPack (id); };
        removeButton.onClick = [this] { owner.removePack (id); };
        mainButton.onClick   = [this]
        {
            if (auto* p = owner.packById (id))
            {
                if (p->progress >= 0.0f) { if (p->cancel != nullptr) p->cancel->store (true); }
                else                     owner.installPack (id);
            }
        };
        update();
    }

    void update()
    {
        const auto* p = owner.packById (id);
        if (p == nullptr)
            return;

        const bool busy = p->progress >= 0.0f, has = p->installed.isNotEmpty();
        const bool newer = has && GitHub::compareVersions (p->installed, p->pack.version) < 0;
        const bool playingNow = p->preview != File() && p->preview == owner.playing;

        playButton.setVisible (p->pack.preview.isNotEmpty());
        playButton.setButtonText (p->previewLoading ? L ("Lädt …", "Loading …") : playingNow ? L ("Stopp", "Stop") : L ("Anhören", "Listen"));
        if (playingNow) pb::setSvgIcon (playButton, pb::icons::pause);
        else            { pb::clearIcon (playButton); pb::setIcon (playButton, ds::Icon::play); }

        pb::setProgress (mainButton, busy ? p->progress : -1.0f);
        if (busy)
            mainButton.setButtonText (L ("Abbrechen", "Cancel") + u ("  ·  ") + String (roundToInt (p->progress * 100.0f)) + u (" %"));
        else
        {
            mainButton.setButtonText (newer ? L ("Aktualisieren", "Update") : L ("In die App laden", "Add to the app"));
            pb::setIcon (mainButton, ds::Icon::download);
            ds::makePrimary (mainButton);
        }
        mainButton.setVisible (busy || newer || ! has);
        mainButton.setEnabled (! p->removing);

        openButton.setButtonText (L ("Sounds zeigen", "Show sounds"));
        openButton.setVisible (has && ! busy);
        removeButton.setVisible (has && ! busy);
        removeButton.setEnabled (! p->removing);
        const auto name = p->pack.name;
        playButton.setTitle (name + ": " + playButton.getButtonText());
        mainButton.setTitle (name + ": " + mainButton.getButtonText());
        openButton.setTitle (name + ": " + openButton.getButtonText());
        removeButton.setTitle (name + ": " + removeButton.getTooltip());
        resized();
        repaint();
    }

    void resized() override
    {
        playButton.setBounds (14, coverH - M::btnH - 12, pb::idealButtonWidth (playButton) + 18, M::btnH);

        auto row = getLocalBounds().removeFromBottom (M::btnH + 16).withTrimmedBottom (16).reduced (16, 0);
        if (removeButton.isVisible())
        {
            removeButton.setBounds (row.removeFromRight (M::iconBtn));
            row.removeFromRight (8);
        }
        if (mainButton.isVisible())
        {
            const int w = jmin (row.getWidth(), jmax (150, pb::idealButtonWidth (mainButton) + 24));
            mainButton.setBounds (row.removeFromLeft (w));
            row.removeFromLeft (8);
        }
        if (openButton.isVisible())
            openButton.setBounds (row.removeFromLeft (jmin (row.getWidth(), pb::idealButtonWidth (openButton) + 14)));
    }

    void paint (Graphics& g) override
    {
        const auto* p = owner.packById (id);
        if (p == nullptr)
            return;

        const auto& t = T();
        const auto r = getLocalBounds().toFloat();
        paint::card (g, r, false);

        const auto art = r.withHeight ((float) coverH).reduced (1.0f, 0.0f).withTrimmedTop (1.0f);
        const int cw = roundToInt (art.getWidth() * 2.0f), ch = roundToInt (art.getHeight() * 2.0f);
        if (cover.getWidth() != cw || cover.getHeight() != ch)
            cover = SampleArt::genreCover (p->pack.genre, cw, ch);
        {
            Graphics::ScopedSaveState s (g);
            Path clip;
            clip.addRoundedRectangle (art.getX(), art.getY(), art.getWidth(), art.getHeight(), 9.0f, 9.0f, true, true, false, false);
            g.reduceClipRegion (clip);
            g.setOpacity (1.0f);
            g.drawImage (cover, art, RectanglePlacement::stretchToFit);
            // unten dunkler, damit "Anhören" auf jedem Cover lesbar ist
            g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.0f), 0.0f, art.getCentreY() - 10.0f, Colours::black.withAlpha (0.62f), 0.0f, art.getBottom(), false));
            g.fillRect (art);
        }

        auto text = r.withTrimmedTop ((float) coverH + 14.0f).reduced (16.0f, 0.0f);
        g.setColour (t.alu.textTitle);
        g.setFont (Font (sans (16.0f, ds::Weight::bold)));
        g.drawText (p->pack.name, text.removeFromTop (22.0f), Justification::centredLeft, true);
        g.setColour (t.textMuted);
        g.setFont (Font (sans (12.5f)));
        g.drawText (p->pack.genre + u (" · ") + countText (p->pack.sounds, L ("Sound", "sound"), L ("Sounds", "sounds")) + u (" · ") + sizeText (p->pack.size)
                        + (p->pack.license.startsWith ("CC0") ? L (" · lizenzfrei", " · royalty-free") : String()),
                    text.removeFromTop (19.0f), Justification::centredLeft, true);
        text.removeFromTop (6.0f);
        if (p->error.isNotEmpty())
            drawWrapped (g, p->error, sans (13.0f, ds::Weight::semiBold), t.dangerInk, text.withHeight (58.0f), 3, 1.4f);
        else
            drawWrapped (g, p->pack.localDescription(), sans (13.0f), t.textBody, text.withHeight (58.0f), 3, 1.4f);
    }

    static String sizeText (int64 bytes) { return String (jmax (1, roundToInt ((double) bytes / 1.0e6))) + " MB"; }

    const String& getId() const { return id; }

private:
    SamplesPage& owner;
    const String id;
    Image cover;
    TextButton playButton, mainButton, openButton;
    IconButton removeButton { L ("Pack entfernen", "Remove pack"), ds::Icon::trash };
};

//==============================================================================
/** Inhalt unter der Kopfzeile (im Viewport): Kacheln, Sound-Liste oder Import-Liste. */
class SamplesPage::Body : public Component
{
public:
    explicit Body (SamplesPage& o) : owner (o) {}
    ~Body() override { pool.removeAllJobs (true, 2000); }

    struct Hit { Rectangle<int> bounds; int index; };   // index -1 = "Genre anlegen"

    bool showsList() const
    {
        return owner.view == View::area || (owner.search.isNotEmpty() && owner.view != View::import && owner.view != View::packs);
    }

    int columnsFor (int width, int minW) const { return jlimit (1, maxColumns, (width - 2 * pad + gap) / (minW + gap)); }

    /** Karten der Soundpacks passend zu Liste und Suche. */
    void updatePackCards()
    {
        StringArray wanted;
        if (owner.view == View::packs)
            for (auto& p : owner.packs)
                if (owner.search.isEmpty() || (p.pack.name + " " + p.pack.genre).containsIgnoreCase (owner.search))
                    wanted.add (p.pack.id);

        StringArray shown;
        for (auto& c : packCards)
            shown.add (c->getId());
        if (shown != wanted)
        {
            packCards.clear();
            for (auto& id : wanted)
            {
                packCards.push_back (std::make_unique<PackCard> (owner, id));
                addAndMakeVisible (*packCards.back());
            }
        }
        else
            for (auto& c : packCards)
                c->update();
    }

    int getIdealHeight (int width)
    {
        if (owner.view == View::packs)
        {
            const int cols = columnsFor (width, packMinW), n = (int) packCards.size();
            return bodyTop + jmax (1, (n + cols - 1) / cols) * (PackCard::height + gap) + pad;
        }

        if (owner.view == View::import)
            return bodyTop + jmax (1, (int) importVisible().size()) * importRowH + 16 + pad;

        if (showsList())
            return bodyTop + listHeadH + jmax (1, (int) owner.rows.size()) * rowH + 12 + pad + 30;

        if (owner.view == View::genres)
        {
            const int n = (int) owner.genres.size() + 1;
            const int cols = columnsFor (width, genreMinW);
            return bodyTop + ((n + cols - 1) / cols) * (genreTileH + gap) + 16 + dropH + pad;
        }

        const int n = owner.genreIndex >= 0 ? (int) owner.genres[(size_t) owner.genreIndex].areas.size() : 0;
        const int cols = columnsFor (width, folderMinW);
        return bodyTop + jmax (1, (n + cols - 1) / cols) * (folderTileH + gap) + pad;
    }

    void layout()
    {
        hits.clear();
        dropArea = {};
        if (owner.view == View::packs)
        {
            const int cols = columnsFor (getWidth(), packMinW);
            const int w = jmin (420, (getWidth() - 2 * pad - (cols - 1) * gap) / cols);
            for (int k = 0; k < (int) packCards.size(); ++k)
                packCards[(size_t) k]->setBounds (pad + (k % cols) * (w + gap), bodyTop + (k / cols) * (PackCard::height + gap), w, PackCard::height);
            return;
        }

        if (owner.view == View::import || showsList())
            return;

        const bool genresView = owner.view == View::genres;
        const int minW = genresView ? genreMinW : folderMinW, tileH = genresView ? genreTileH : folderTileH;
        const int cols = columnsFor (getWidth(), minW);
        const int w = (getWidth() - 2 * pad - (cols - 1) * gap) / cols;
        const int n = genresView ? (int) owner.genres.size()
                                 : (owner.genreIndex >= 0 ? (int) owner.genres[(size_t) owner.genreIndex].areas.size() : 0);
        const int total = genresView ? n + 1 : n;   // Genres: dazu "Genre anlegen"

        for (int k = 0; k < total; ++k)
            hits.push_back ({ { pad + (k % cols) * (w + gap), bodyTop + (k / cols) * (tileH + gap), w, tileH }, k < n ? k : -1 });

        if (genresView)
        {
            const int rows = (total + cols - 1) / cols;
            dropArea = { pad, bodyTop + rows * (tileH + gap) + 16, getWidth() - 2 * pad, dropH };
        }
    }

    // --- Import -----------------------------------------------------------------------------------
    std::vector<int> importVisible() const
    {
        std::vector<int> v;
        for (int i = 0; i < (int) owner.importItems.size(); ++i)
            if (! owner.importOnlyUnknown || ! owner.importItems[(size_t) i].automatic)
                v.push_back (i);
        return v;
    }

    // --- Wellenform -------------------------------------------------------------------------------
    const WaveInfo& infoFor (const File& f)
    {
        const auto key = f.getFullPathName();
        auto it = waves.find (key);
        if (it != waves.end())
            return it->second;

        auto& info = waves[key];
        if (! SampleLibrary::isMidi (f))
            pool.addJob ([sp = SafePointer<Body> (this), f, key, fm = &owner.formats]
            {
                WaveInfo w;
                if (std::unique_ptr<AudioFormatReader> reader (fm->createReaderFor (f)); reader != nullptr && reader->sampleRate > 0)
                {
                    w.seconds = (double) reader->lengthInSamples / reader->sampleRate;
                    const int bars = 64;
                    const auto len = jmin<int64> (reader->lengthInSamples, (int64) (reader->sampleRate * 30.0));   // höchstens 30 s lesen
                    for (int b = 0; b < bars; ++b)
                    {
                        Range<float> ranges[2];
                        const auto start = len * b / bars, n = jmax<int64> (1, len / bars);
                        reader->readMaxLevels (start, n, ranges, (int) jmin (2u, reader->numChannels));
                        w.peaks.push_back (jmax (std::abs (ranges[0].getStart()), std::abs (ranges[0].getEnd())));
                    }
                    const float mx = *std::max_element (w.peaks.begin(), w.peaks.end());
                    if (mx > 0.0f)
                        for (auto& p : w.peaks) p /= mx;
                }
                w.ready = true;
                MessageManager::callAsync ([sp, key, w]
                {
                    if (sp == nullptr) return;
                    sp->waves[key] = w;
                    sp->repaint();
                });
            });
        return info;
    }

    // --- Zeichnen ---------------------------------------------------------------------------------
    void paint (Graphics& g) override
    {
        const auto& t = T();
        const auto clip = g.getClipBounds();

        if (owner.view == View::packs)
        {
            if (packCards.empty())
            {
                const auto e = Rectangle<float> ((float) pad, (float) bodyTop, (float) (getWidth() - 2 * pad), 92.0f);
                paint::dashed (g, e, M::cardRadius, t.alu.textDisabled);
                g.setColour (t.textMuted);
                g.setFont (Font (sans (13.5f, ds::Weight::semiBold)));
                g.drawText (owner.packsLoading           ? L ("Lade die Liste der Soundpacks …", "Loading the list of sound packs …")
                            : owner.packsError.isNotEmpty() ? owner.packsError + L (" „Neu einlesen“ oben rechts versucht es noch einmal.", " “Rescan” at the top right tries again.")
                            : owner.packs.empty()        ? L ("Noch keine Soundpacks. Schau bald wieder vorbei.", "No sound packs yet. Check back soon.")
                                                         : L ("Kein Soundpack gefunden.", "No sound pack found."),
                            e.reduced (20.0f, 0.0f), Justification::centred, true);
            }
            return;
        }

        if (owner.view == View::import)
        {
            paintImport (g, clip);
            return;
        }

        if (showsList())
        {
            paintList (g, clip);
            return;
        }

        for (size_t k = 0; k < hits.size(); ++k)
        {
            if (! hits[k].bounds.intersects (clip))
                continue;

            if (hits[k].index < 0)
                paintAddTile (g, hits[k].bounds.toFloat(), (int) k == hovered);
            else if (owner.view == View::genres)
                paintGenreTile (g, hits[k].bounds.toFloat(), owner.genres[(size_t) hits[k].index], (int) k == hovered);
            else
                paintAreaTile (g, hits[k].bounds.toFloat(), owner.genres[(size_t) owner.genreIndex],
                               owner.genres[(size_t) owner.genreIndex].areas[(size_t) hits[k].index], (int) k == hovered);
        }

        if (owner.view == View::genre && owner.genreIndex >= 0 && owner.genres[(size_t) owner.genreIndex].areas.empty())
        {
            const auto e = Rectangle<float> ((float) pad, (float) bodyTop, (float) (getWidth() - 2 * pad), 92.0f);
            paint::dashed (g, e, M::cardRadius, t.alu.textDisabled);
            g.setColour (t.textMuted);
            g.setFont (Font (sans (13.5f, ds::Weight::semiBold)));
            g.drawText (L ("Noch keine Ordner. Ziehe Sounds hierher – passende Ordner wie Kicks oder 808s entstehen dabei von selbst.", "No folders yet. Drag sounds here – matching folders like Kicks or 808s appear on their own."),
                        e.reduced (20.0f, 0.0f), Justification::centred, true);
        }

        if (! dropArea.isEmpty())
            paintDropArea (g, dropArea.toFloat());
    }

    Image coverFor (const String& genre, int w, int h)
    {
        const auto key = genre + "@" + String (w) + "x" + String (h);
        if (auto it = covers.find (key); it != covers.end())
            return it->second;

        Image img;
        const auto custom = owner.coverFile (genre);
        if (custom.existsAsFile())
        {
            auto src = ImageFileFormat::loadFrom (custom);
            if (src.isValid())
            {
                // wie "cover": füllen und mittig zuschneiden
                img = Image (Image::ARGB, w, h, true);
                Graphics cg (img);
                const float s = jmax ((float) w / (float) src.getWidth(), (float) h / (float) src.getHeight());
                cg.setImageResamplingQuality (Graphics::highResamplingQuality);
                cg.drawImageTransformed (src, AffineTransform::scale (s).translated (((float) w - (float) src.getWidth() * s) * 0.5f,
                                                                                    ((float) h - (float) src.getHeight() * s) * 0.5f));
            }
        }

        if (! img.isValid())
            img = SampleArt::genreCover (genre, w, h);   // Cover aus dem Handoff (bekannt) bzw. aus dem Namen

        covers[key] = img;
        return img;
    }

    /** Standardbild eines Genres: dunkle Mulde, Welle und Ringe in der Genre-Farbe. */
    static void drawGenreArt (Graphics& g, Rectangle<float> r, Colour c, const String& name)
    {
        paint::well (g, r, 9.0f, true);
        Graphics::ScopedSaveState s (g);
        Path clip;
        clip.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), 9.0f, 9.0f, true, true, false, false);
        g.reduceClipRegion (clip);

        // Farbe von unten
        g.setGradientFill (ColourGradient (c.withAlpha (0.0f), 0.0f, r.getY(), c.withAlpha (0.18f), 0.0f, r.getBottom(), false));
        g.fillRect (r);

        // Ringe unten Mitte
        const auto centre = Point<float> (r.getCentreX(), r.getBottom() + 6.0f);
        for (int i = 1; i <= 4; ++i)
        {
            const float rad = 14.0f * (float) i;
            g.setColour (c.withAlpha (0.55f - 0.1f * (float) i));
            g.drawEllipse (Rectangle<float> (rad * 2.0f, rad * 2.0f).withCentre (centre), 1.5f);
        }

        // Welle (aus dem Namen, jedes Genre etwas anders)
        Random rng ((int64) name.hashCode());
        const float f1 = 2.0f + rng.nextFloat() * 2.0f, f2 = 5.0f + rng.nextFloat() * 3.0f, ph = rng.nextFloat() * 6.0f;
        Path wave;
        for (float x = 0.0f; x <= r.getWidth(); x += 2.0f)
        {
            const float p = x / r.getWidth();
            const float y = r.getY() + r.getHeight() * 0.48f
                          + std::sin (p * MathConstants<float>::twoPi * f1 + ph) * r.getHeight() * 0.16f
                          + std::sin (p * MathConstants<float>::twoPi * f2) * r.getHeight() * 0.06f;
            if (x == 0.0f) wave.startNewSubPath (r.getX() + x, y); else wave.lineTo (r.getX() + x, y);
        }
        paint::glyph (g, wave, Rectangle<float> (24.0f, 24.0f).withPosition (0.0f, 0.0f), c, 2.0f, 24.0f, true);
    }

    void paintGenreTile (Graphics& g, Rectangle<float> r, const SampleLibrary::Genre& genre, bool hover)
    {
        const auto& t = T();
        paint::card (g, r, hover);

        auto art = r.withTrimmedBottom ((float) M::genreCaptionH).reduced (1.0f, 0.0f).withTrimmedTop (1.0f);
        const auto colour = SampleArt::genreColour (genre.name);
        auto img = coverFor (genre.name, roundToInt (art.getWidth() * 2.0f), roundToInt (art.getHeight() * 2.0f));
        if (img.isValid())
        {
            Graphics::ScopedSaveState s (g);
            Path clip;
            clip.addRoundedRectangle (art.getX(), art.getY(), art.getWidth(), art.getHeight(), 9.0f, 9.0f, true, true, false, false);
            g.reduceClipRegion (clip);
            g.setOpacity (1.0f);
            g.drawImage (img, art, RectanglePlacement::stretchToFit);
        }
        else
            drawGenreArt (g, art, colour, genre.name);

        auto cap = r.removeFromBottom ((float) M::genreCaptionH).reduced (12.0f, 0.0f);
        moreIcon (g, cap.removeFromRight (24.0f));
        g.setColour (t.alu.textTitle);
        g.setFont (Font (sans (15.0f, ds::Weight::bold)));
        g.drawText (genre.name, cap.withHeight (20.0f).withY (cap.getY() + 3.0f), Justification::centredLeft, true);
        g.setColour (t.textMuted);
        g.setFont (Font (sans (12.5f)));
        g.drawText (countText ((int) genre.areas.size(), L ("Ordner", "folder"), L ("Ordner", "folders")) + u (" · ") + countText (genre.sounds, L ("Sound", "sound"), L ("Sounds", "sounds")),
                    cap.withTrimmedTop (24.0f).withHeight (17.0f), Justification::centredLeft, true);
    }

    void moreIcon (Graphics& g, Rectangle<float> r)
    {
        paint::icon (g, ds::Icon::more, r.withSizeKeepingCentre (18.0f, 18.0f), T().alu.textLabel);
    }

    void paintAreaTile (Graphics& g, Rectangle<float> r, const SampleLibrary::Genre& genre, const SampleLibrary::Area& area, bool hover)
    {
        const auto& t = T();
        const bool empty = area.sounds == 0;
        paint::card (g, r, hover);

        const auto colour = SampleArt::genreColour (genre.name);
        auto inner = r.reduced (22.0f, 0.0f);
        const auto tile = inner.removeFromLeft (46.0f).withSizeKeepingCentre (46.0f, 46.0f);

        if (empty)
            g.beginTransparencyLayer (0.55f);

        paint::well (g, tile, 10.0f);
        {
            Graphics::ScopedSaveState s (g);
            g.setGradientFill (ColourGradient (colour.withAlpha (0.13f), tile.getCentre(), colour.withAlpha (0.0f), tile.getCentre().translated (30.0f, 0.0f), true));
            g.fillEllipse (tile.reduced (2.0f));
        }
        SampleArt::drawAreaIcon (g, area.name, tile.withSizeKeepingCentre (22.0f, 22.0f), colour);

        inner.removeFromLeft (16.0f);
        moreIcon (g, inner.removeFromRight (24.0f));
        g.setColour (t.alu.textTitle);
        g.setFont (Font (sans (15.0f, ds::Weight::bold)));
        g.drawText (area.name, inner.withHeight (20.0f).withY (r.getCentreY() - 19.0f), Justification::centredLeft, true);
        g.setColour (t.textMuted);
        g.setFont (Font (sans (12.5f)));
        g.drawText (empty ? String (L ("Leer", "Empty")) : countText (area.sounds, L ("Sound", "sound"), L ("Sounds", "sounds")), inner.withHeight (18.0f).withY (r.getCentreY() + 2.0f),
                    Justification::centredLeft, true);

        if (empty)
            g.endTransparencyLayer();
    }

    void paintAddTile (Graphics& g, Rectangle<float> r, bool hover)
    {
        const auto& t = T();
        if (hover)
        {
            g.setColour (t.tint);
            g.fillRoundedRectangle (r, M::cardRadius);
        }
        paint::dashed (g, r, M::cardRadius, t.alu.textDisabled);
        auto c = r.withSizeKeepingCentre (r.getWidth(), 56.0f);
        paint::icon (g, ds::Icon::plus, c.removeFromTop (26.0f).withSizeKeepingCentre (20.0f, 20.0f), t.textMuted);
        g.setColour (t.textMuted);
        g.setFont (Font (sans (13.5f, ds::Weight::semiBold)));
        g.drawText (L ("Genre anlegen", "Create genre"), c, Justification::centred);
    }

    void paintDropArea (Graphics& g, Rectangle<float> r)
    {
        const auto& t = T();
        g.setColour (t.accent.withAlpha (owner.dropHover ? 0.16f : 0.08f));
        g.fillRoundedRectangle (r, M::cardRadius);
        paint::dashed (g, r, M::cardRadius, t.accent);

        const auto title = L ("Sounds, Ordner oder ZIP hier ablegen", "Drop sounds, folders or a ZIP here");
        const auto text = L ("Faderhaus sortiert sie nach Genre und Ordner. Was nicht erkannt wird, ordnest du danach zu.", "Faderhaus sorts them by genre and folder. Anything it doesn't recognize, you assign afterwards.");
        const auto tf = sans (15.5f, ds::Weight::bold), xf = sans (13.5f);
        const float w = jmin (r.getWidth() - 60.0f, jmax (textWidth (tf, title), textWidth (xf, text)) + 40.0f + 16.0f);
        auto c = r.withSizeKeepingCentre (w, 44.0f);
        paint::svgIcon (g, icons::upload, c.removeFromLeft (26.0f).withSizeKeepingCentre (24.0f, 24.0f), t.accent, 1.6f);
        c.removeFromLeft (16.0f);
        g.setColour (t.alu.textTitle);
        g.setFont (Font (tf));
        g.drawText (title, c.removeFromTop (22.0f), Justification::centredLeft, true);
        g.setColour (t.textMuted);
        g.setFont (Font (xf));
        g.drawText (text, c, Justification::centredLeft, true);
    }

    /** Wellenform: Balken in der Genre-Farbe; beim Abspielen der gespielte Teil farbig, der Rest grau. */
    void drawWave (Graphics& g, Rectangle<float> r, const WaveInfo& w, Colour c, float played)
    {
        const auto& t = T();
        if (! w.ready || w.peaks.empty())
        {
            g.setColour (t.hairLo);
            g.fillRect (r.withSizeKeepingCentre (r.getWidth(), 1.0f));
            return;
        }

        const int n = (int) w.peaks.size();
        const float step = r.getWidth() / (float) n;
        for (int i = 0; i < n; ++i)
        {
            const float x = r.getX() + (float) i * step;
            const float h = jmax (1.5f, w.peaks[(size_t) i] * r.getHeight());
            const bool done = played < 0.0f || (float) i / (float) n <= played;
            g.setColour (done ? c : t.alu.textDisabled);
            g.fillRoundedRectangle (Rectangle<float> (x + step * 0.22f, r.getCentreY() - h * 0.5f, jmax (1.0f, step * 0.56f), h), 1.0f);
        }
    }

    struct Columns { Rectangle<float> play, name, wave, length, key, grip; };

    Columns columnsOf (Rectangle<float> row) const
    {
        // 34 | 1,2fr | 2fr | 64 | 70 | 34, Lücke 14, Innenabstand 12
        Columns c;
        auto r = row.reduced (12.0f, 0.0f);
        c.play = r.removeFromLeft (34.0f); r.removeFromLeft (14.0f);
        c.grip = r.removeFromRight (34.0f); r.removeFromRight (14.0f);
        c.key = r.removeFromRight (70.0f); r.removeFromRight (14.0f);
        c.length = r.removeFromRight (64.0f); r.removeFromRight (14.0f);
        const float rest = r.getWidth() - 14.0f;
        c.name = r.removeFromLeft (rest * 1.2f / 3.2f); r.removeFromLeft (14.0f);
        c.wave = r;
        return c;
    }

    Rectangle<float> listCard() const
    {
        return { (float) pad, (float) bodyTop, (float) (getWidth() - 2 * pad),
                 (float) (listHeadH + jmax (1, (int) owner.rows.size()) * rowH + 12) };
    }

    void paintList (Graphics& g, Rectangle<int> clip)
    {
        const auto& t = T();
        const auto card = listCard();
        paint::card (g, card);

        // Kopf
        const auto head = card.withHeight ((float) listHeadH);
        const auto hc = columnsOf (head.reduced (12.0f, 0.0f));
        g.setColour (t.textMuted);
        g.setFont (Font (sans (11.0f, ds::Weight::semiBold, false, 0.08f)));
        g.drawText ("NAME", hc.name, Justification::centredLeft);
        g.drawText (L ("WELLENFORM", "WAVEFORM"), hc.wave, Justification::centredLeft);
        g.drawText (L ("LÄNGE", "LENGTH"), hc.length, Justification::centredLeft);
        g.drawText (L ("TONART", "KEY"), hc.key, Justification::centredLeft);

        if (owner.rows.empty())
        {
            g.setColour (t.textMuted);
            g.setFont (Font (sans (13.5f)));
            g.drawText (owner.search.isNotEmpty() ? L ("Keine Sounds gefunden.", "No sounds found.")
                                                  : L ("Dieser Ordner ist leer. Ziehe Sounds hierher oder nutze „Hinzufügen“.", "This folder is empty. Drag sounds here or use “Add”."),
                        card.withTrimmedTop ((float) listHeadH).reduced (24.0f, 0.0f).withHeight ((float) rowH), Justification::centredLeft);
            return;
        }

        const int top = bodyTop + listHeadH;
        const int first = jmax (0, (clip.getY() - top) / rowH);
        const int last = jmin ((int) owner.rows.size() - 1, (clip.getBottom() - top) / rowH);

        for (int i = first; i <= last; ++i)
        {
            const auto& row = owner.rows[(size_t) i];
            auto r = Rectangle<float> (card.getX() + 12.0f, (float) (top + i * rowH), card.getWidth() - 24.0f, (float) rowH);
            const bool isPlaying = row.file == owner.playing;
            const auto colour = SampleArt::genreColour (row.genre >= 0 ? owner.genres[(size_t) row.genre].name : String());

            g.setColour (t.hairLo);
            g.fillRect (r.getX(), r.getY(), r.getWidth(), 1.0f);

            if (isPlaying || i == hovered)
            {
                g.setColour (t.tint);
                g.fillRoundedRectangle (r.reduced (-6.0f, 1.0f), 8.0f);
            }

            const auto c = columnsOf (r.reduced (-12.0f, 0.0f).withTrimmedLeft (0.0f));
            const bool midi = SampleLibrary::isMidi (row.file);
            const auto play = c.play.withSizeKeepingCentre (34.0f, 34.0f);
            if (isPlaying)
            {
                g.setColour (t.tintStrong);
                g.fillRoundedRectangle (play, 8.0f);
                paint::svgIcon (g, icons::pause, play.withSizeKeepingCentre (16.0f, 16.0f), colour, 2.0f);
            }
            else if (midi)
                SampleArt::drawAreaIcon (g, "MIDI", play.withSizeKeepingCentre (16.0f, 16.0f), t.alu.textLabel);
            else
                paint::icon (g, ds::Icon::play, play.withSizeKeepingCentre (16.0f, 16.0f), t.alu.textTitle);

            // Name (+ Ort bei Suchtreffern)
            g.setColour (t.alu.textTitle);
            g.setFont (Font (sans (14.5f, ds::Weight::semiBold)));
            if (row.sub.isNotEmpty())
            {
                g.drawText (row.file.getFileNameWithoutExtension(), c.name.withTrimmedBottom (18.0f).withTrimmedTop (6.0f), Justification::centredLeft, true);
                g.setColour (t.textMuted);
                g.setFont (Font (sans (12.0f)));
                g.drawText (row.sub, c.name.withTrimmedTop (26.0f).withTrimmedBottom (4.0f), Justification::centredLeft, true);
            }
            else
                g.drawText (row.file.getFileNameWithoutExtension(), c.name, Justification::centredLeft, true);

            const auto& info = infoFor (row.file);
            float played = -1.0f;
            if (isPlaying && owner.transport.getLengthInSeconds() > 0.0)
                played = (float) (owner.transport.getCurrentPosition() / owner.transport.getLengthInSeconds());
            drawWave (g, c.wave.withSizeKeepingCentre (c.wave.getWidth(), (float) M::waveH), info, colour, played);

            g.setColour (t.textBody);
            g.setFont (Font (sans (13.0f, ds::Weight::semiBold, true)));
            g.drawText (info.ready && info.seconds > 0.0 ? String (info.seconds, 1).replace (".", ",") + " s" : (midi ? String ("MIDI") : String()),
                        c.length, Justification::centredLeft);
            g.setColour (t.textMuted);
            g.setFont (Font (sans (13.0f)));
            g.drawText (keyFromName (row.file.getFileNameWithoutExtension()), c.key, Justification::centredLeft);

            paint::svgIcon (g, icons::grip, c.grip.withSizeKeepingCentre (16.0f, 16.0f), t.alu.textLabel, 2.6f);
        }

        if ((int) owner.rows.size() >= maxSearchRows)
        {
            g.setColour (t.textMuted);
            g.setFont (Font (sans (12.5f)));
            g.drawText (L ("Nur die ersten ", "Only the first ") + String (maxSearchRows) + L (" Treffer – Suche genauer eingeben.", " matches – refine your search."),
                        Rectangle<float> (card.getX(), card.getBottom() + 6.0f, card.getWidth(), 22.0f), Justification::centredLeft);
        }
    }

    Rectangle<float> importCard() const
    {
        return { (float) pad, (float) bodyTop, (float) (getWidth() - 2 * pad), (float) (jmax (1, (int) importVisible().size()) * importRowH + 16) };
    }

    Rectangle<float> importRow (int k) const
    {
        const auto card = importCard();
        return { card.getX() + 22.0f, card.getY() + 8.0f + (float) (k * importRowH), card.getWidth() - 44.0f, (float) importRowH };
    }

    /** Spalten der Import-Zeile: Play | Name | Welle | Zuordnung. */
    void importColumns (Rectangle<float> r, Rectangle<float>& play, Rectangle<float>& name, Rectangle<float>& wave, Rectangle<float>& target) const
    {
        play = r.removeFromLeft (34.0f);
        r.removeFromLeft (14.0f);
        target = r.removeFromRight (jmin (310.0f, r.getWidth() * 0.32f));
        r.removeFromRight (20.0f);
        name = r.removeFromLeft (r.getWidth() * 0.45f);
        r.removeFromLeft (14.0f);
        wave = r;
    }

    Rectangle<float> importChipBounds (int k) const
    {
        Rectangle<float> play, name, wave, target;
        importColumns (importRow (k), play, name, wave, target);
        return target.withSizeKeepingCentre (target.getWidth(), (float) M::btnH).withWidth (jmin (target.getWidth(), 232.0f));
    }

    void paintImport (Graphics& g, Rectangle<int> clip)
    {
        const auto& t = T();
        const auto visible = importVisible();
        const auto card = importCard();
        paint::card (g, card);

        if (visible.empty())
        {
            paint::hint (g, card.reduced (12.0f).withHeight (44.0f), t.statusOk, L ("Alle Sounds wurden erkannt.", "All sounds were recognized."),
                         L ("„Alle Sounds“ zeigt die Zuordnung, „Importieren“ kopiert sie.", "“All sounds” shows the assignment, “Import” copies them."), 13.5f);
            return;
        }

        const int first = jmax (0, (clip.getY() - bodyTop - 8) / importRowH);
        const int last = jmin ((int) visible.size() - 1, (clip.getBottom() - bodyTop) / importRowH);

        for (int k = first; k <= last; ++k)
        {
            const int i = visible[(size_t) k];
            const auto& item = owner.importItems[(size_t) i];
            const bool skip = owner.importSkip[(size_t) i];
            const auto r = importRow (k);
            const auto colour = SampleArt::genreColour (owner.importGenre);

            if (k > 0)
            {
                g.setColour (t.hairLo);
                g.fillRect (r.getX(), r.getY(), r.getWidth(), 1.0f);
            }
            if (k == hovered)
            {
                g.setColour (t.tint);
                g.fillRoundedRectangle (r.reduced (-8.0f, 1.0f), 8.0f);
            }

            Rectangle<float> play, name, wave, target;
            importColumns (r, play, name, wave, target);
            const bool isPlaying = item.source == owner.playing;
            if (isPlaying)
            {
                g.setColour (t.tintStrong);
                g.fillRoundedRectangle (play.withSizeKeepingCentre (34.0f, 34.0f), 8.0f);
                paint::svgIcon (g, icons::pause, play.withSizeKeepingCentre (16.0f, 16.0f), colour, 2.0f);
            }
            else
                paint::icon (g, ds::Icon::play, play.withSizeKeepingCentre (16.0f, 16.0f), t.alu.textTitle);

            g.setColour (skip ? t.textMuted : t.alu.textTitle);
            g.setFont (Font (sans (14.5f, ds::Weight::semiBold)));
            g.drawText (item.source.getFileName(), name, Justification::centredLeft, true);

            drawWave (g, wave.withSizeKeepingCentre (wave.getWidth(), (float) M::waveH), infoFor (item.source), colour, -1.0f);

            if (skip)
            {
                g.setColour (t.textMuted);
                g.setFont (Font (sans (13.0f, ds::Weight::semiBold)));
                g.drawText (L ("Nicht übernehmen", "Skip"), target, Justification::centredLeft, true);
            }
            else if (item.area.isEmpty())
            {
                // Ordner wählen: Pille
                const auto pill = importChipBounds (k);
                paint::ctl (g, pill, M::pillRadius, k == hovered && pill.contains (lastMouse.toFloat()) ? paint::State::hover : paint::State::normal);
                auto pc = pill.reduced ((float) M::pillPadL, 0.0f);
                paint::icon (g, ds::Icon::folder, pc.removeFromLeft (16.0f).withSizeKeepingCentre (16.0f, 16.0f), t.alu.textLabel);
                pc.removeFromLeft (8.0f);
                paint::icon (g, ds::Icon::chevronDown, pc.removeFromRight (12.0f).withSizeKeepingCentre (12.0f, 12.0f), t.alu.textLabel);
                g.setColour (t.alu.textTitle);
                g.setFont (Font (sans (13.0f, ds::Weight::semiBold)));
                g.drawText (L ("Ordner wählen", "Choose folder"), pc, Justification::centredLeft, true);
            }
            else
            {
                auto tr = target;
                paint::statusDot (g, { tr.getX() + 3.0f, tr.getCentreY() }, item.automatic ? t.statusOk : t.accent);
                tr.removeFromLeft (14.0f);
                const auto af = sans (13.0f, ds::Weight::semiBold);
                g.setColour (t.alu.textTitle);
                g.setFont (Font (af));
                const float aw = jmin (tr.getWidth() - 60.0f, textWidth (af, item.area) + 2.0f);
                g.drawText (item.area, tr.removeFromLeft (aw), Justification::centredLeft, true);
                tr.removeFromLeft (10.0f);
                g.setColour (t.textMuted);
                g.setFont (Font (sans (13.0f)));
                g.drawText (item.automatic ? String (L ("erkannt", "recognized")) : L ("gewählt", "chosen"), tr, Justification::centredLeft, true);
            }
        }
    }

    // --- Maus -------------------------------------------------------------------------------------
    int indexAt (Point<int> pos) const
    {
        if (owner.view == View::import)
        {
            const auto v = importVisible();
            for (int k = 0; k < (int) v.size(); ++k)
                if (importRow (k).contains (pos.toFloat()))
                    return k;
            return -1;
        }

        if (showsList())
        {
            const int top = bodyTop + listHeadH;
            const int k = (pos.y - top) / rowH;
            return pos.y >= top && k < (int) owner.rows.size() && pos.x >= pad && pos.x < getWidth() - pad ? k : -1;
        }

        for (size_t k = 0; k < hits.size(); ++k)
            if (hits[k].bounds.contains (pos))
                return (int) k;
        return -1;
    }

    void mouseMove (const MouseEvent& e) override
    {
        lastMouse = e.getPosition();
        const int now = indexAt (e.getPosition());
        if (now != hovered || owner.view == View::import)
        {
            hovered = now;
            setMouseCursor (now >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);

            if (showsList() && now >= 0)
                owner.setTooltip (owner.rows[(size_t) now].file.getFullPathName()
                                  + L ("\nKlick: anhören  ·  Ziehen: in die DAW  ·  Doppelklick: im Ordner zeigen  ·  Rechtsklick: verschieben", "\nClick: listen  ·  Drag: into your DAW  ·  Double-click: show in folder  ·  Right-click: move"));
            else
                owner.setTooltip ({});
            repaint();
        }
    }

    void mouseExit (const MouseEvent&) override
    {
        hovered = -1;
        repaint();
    }

    void mouseDown (const MouseEvent& e) override
    {
        dragStarted = false;
        const int k = indexAt (e.getPosition());

        if (k < 0)
            return;

        // Rechtsklick oder "⋯" auf einer Kachel: Menü
        const bool onMore = ! showsList() && owner.view != View::import && hits[(size_t) k].index >= 0
                            && e.x > hits[(size_t) k].bounds.getRight() - 46;
        if (! e.mods.isPopupMenu() && ! onMore)
            return;

        if (showsList())
            owner.showRowMenu (k);
        else if (owner.view == View::genres && hits[(size_t) k].index >= 0)
            owner.showGenreMenu (hits[(size_t) k].index);
        else if (owner.view == View::genre && hits[(size_t) k].index >= 0)
            owner.showAreaMenu (hits[(size_t) k].index);
        menuShown = true;
    }

    void mouseDrag (const MouseEvent& e) override
    {
        // Sound in die DAW ziehen (FL Studio, Ableton ...)
        if (dragStarted || ! showsList() || e.getDistanceFromDragStart() < 6)
            return;

        const int k = indexAt (e.getMouseDownPosition());
        if (k < 0)
            return;

        dragStarted = true;
        DragAndDropContainer::performExternalDragDropOfFiles ({ owner.rows[(size_t) k].file.getFullPathName() }, false, this);
    }

    void mouseUp (const MouseEvent& e) override
    {
        if (menuShown) { menuShown = false; return; }
        if (dragStarted || ! e.mouseWasClicked() || e.mods.isPopupMenu())
            return;

        if (! dropArea.isEmpty() && dropArea.contains (e.getPosition()))
        {
            owner.showAddMenu();
            return;
        }

        const int k = indexAt (e.getPosition());
        if (k < 0)
            return;

        if (owner.view == View::import)
        {
            const int i = importVisible()[(size_t) k];
            Rectangle<float> play, name, wave, target;
            importColumns (importRow (k), play, name, wave, target);
            if (play.contains (e.position))
            {
                const auto file = owner.importItems[(size_t) i].source;
                if (file == owner.playing) owner.stopPreview(); else owner.play (file);
            }
            else if (target.contains (e.position))
                owner.showImportAreaMenu (i);
            return;
        }

        if (showsList())
        {
            const auto file = owner.rows[(size_t) k].file;
            if (file == owner.playing) owner.stopPreview(); else owner.play (file);
            return;
        }

        const int index = hits[(size_t) k].index;
        if (owner.view == View::genres)
        {
            if (index < 0) owner.addGenre(); else owner.show (View::genre, index);
        }
        else if (index >= 0)
            owner.show (View::area, owner.genreIndex, index);
    }

    void mouseDoubleClick (const MouseEvent& e) override
    {
        if (showsList())
            if (const int k = indexAt (e.getPosition()); k >= 0)
                owner.rows[(size_t) k].file.revealToUser();
    }

    void clearCovers() { covers.clear(); }

    /** Unsichtbarer Anker für Menüs an einer Zeile (Import: Ordner wählen). */
    Component* anchorForImport (int item)
    {
        const auto v = importVisible();
        for (int k = 0; k < (int) v.size(); ++k)
            if (v[(size_t) k] == item)
            {
                if (anchor.getParentComponent() == nullptr)
                {
                    addAndMakeVisible (anchor);
                    anchor.setInterceptsMouseClicks (false, false);
                }
                anchor.setBounds (importChipBounds (k).toNearestInt());
                return &anchor;
            }
        return this;
    }

    int hovered = -1;

private:
    SamplesPage& owner;
    std::vector<Hit> hits;
    Rectangle<int> dropArea;
    Point<int> lastMouse;
    bool dragStarted = false, menuShown = false;
    std::map<String, Image> covers;
    std::map<String, WaveInfo> waves;
    std::vector<std::unique_ptr<PackCard>> packCards;
    Component anchor;
    ThreadPool pool { ThreadPoolOptions().withThreadName ("Wellenform").withNumberOfThreads (1) };
};

//==============================================================================
SamplesPage::SamplesPage() : Thread ("Sample Packs")
{
    body = std::make_unique<Body> (*this);
    viewport.setViewedComponent (body.get(), false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (14);
    addAndMakeVisible (viewport);

    pb::setSvgIcon (addButton, pb::icons::upload);
    pb::setChevron (addButton);
    addButton.onClick = [this] { showAddMenu(); };

    pb::setIcon (newFolderButton, ds::Icon::plus);
    pb::setChevron (newFolderButton);
    newFolderButton.onClick = [this] { addArea(); };
    pb::setSvgIcon (tidyButton, pb::icons::broom);
    tidyButton.onClick = [this] { if (genreIndex >= 0) removeEmptyAreas (genreIndex); };
    addChildComponent (newFolderButton);
    addChildComponent (tidyButton);

    ds::makeQuiet (backButton);
    backButton.onClick = [this]
    {
        stopPreview();
        if (view == View::area) show (View::genre, genreIndex);
        else                    show (View::genres);
    };

    pb::setIcon (packsButton, ds::Icon::download);
    packsButton.setTooltip (L ("Fertige Soundpacks von Faderhaus laden", "Get ready-made sound packs from Faderhaus"));
    packsButton.onClick = [this] { stopPreview(); openPacks(); };
    addChildComponent (packsButton);

    openFolderButton.onClick = [this]
    {
        auto target = root;
        if (view == View::genre && genreIndex >= 0) target = genres[(size_t) genreIndex].folder;
        if (view == View::area && genreIndex >= 0 && areaIndex >= 0) target = genres[(size_t) genreIndex].areas[(size_t) areaIndex].folder;
        if (target.isDirectory())
            target.startAsProcess();
    };
    rescanButton.onClick = [this] { if (view == View::packs) loadPacks(); else rescan(); };
    deleteButton.onClick = [this]
    {
        if (view == View::genre && genreIndex >= 0)
            deleteFolder (genres[(size_t) genreIndex].folder, true);
        else if (view == View::area && genreIndex >= 0 && areaIndex >= 0)
            deleteFolder (genres[(size_t) genreIndex].areas[(size_t) areaIndex].folder, false);
    };

    ds::makePrimary (importButton);
    importButton.onClick = [this] { runImport(); };
    cancelButton.onClick = [this] { cancelImport(); };
    assignAllButton.setButtonText (L ("Alle ohne Ordner zuordnen …", "Assign all without folder …"));
    pb::makeLink (assignAllButton);
    for (auto* b : { &unknownTab, &allTab })
        pb::makeSmall (*b);
    assignAllButton.onClick = [this] { assignAllUnknown(); };

    for (auto* tab : { &unknownTab, &allTab })
    {
        tab->setClickingTogglesState (false);
        tab->onClick = [this, tab]
        {
            importOnlyUnknown = tab == &unknownTab;
            updateHeader();
            resized();
            repaint();
        };
    }

    genreLabel.setText (L ("Genre", "genre"), dontSendNotification);
    genreLabel.setFont (Font (sans (11.0f, ds::Weight::semiBold, false, 0.08f)));
    genreLabel.setText ("GENRE", dontSendNotification);
    ds::setTextRole (genreLabel, ds::TextRole::subdued, 11.0f, ds::Weight::semiBold);
    genreBox.onChange = [this]
    {
        if (genreBox.getSelectedId() == 9999)
        {
            genreBox.setText (importGenre, dontSendNotification);
            askName (L ("Neues Genre", "New genre"), L ("Name des Genres, z.B. Drill", "Genre name, e.g. Drill"), [this] (const String& name)
            {
                if (root.getChildFile (File::createLegalFileName (name)).createDirectory().wasOk())
                {
                    SampleLibrary::Genre g { File::createLegalFileName (name), root.getChildFile (File::createLegalFileName (name)), 0, {} };
                    genres.push_back (g);
                    setImportGenre (g.name);
                }
            });
            return;
        }

        if (genreBox.getSelectedId() > 0)
            setImportGenre (genreBox.getText());
    };

    for (auto* c : std::initializer_list<Component*> { &backButton, &addButton, &openFolderButton, &rescanButton, &deleteButton, &importButton,
                                                       &cancelButton, &assignAllButton, &unknownTab, &allTab, &genreBox, &genreLabel })
        addChildComponent (c);

    formats.registerBasicFormats();
    updateHeader();
}

SamplesPage::~SamplesPage()
{
    for (auto& p : packs)
        if (p.cancel != nullptr)
            p.cancel->store (true);
    stopThread (5000);
    stopTimer();
    transport.setSource (nullptr);
    player.setSource (nullptr);
    if (deviceOpen)
        deviceManager.removeAudioCallback (&player);
    deviceManager.closeAudioDevice();
    if (importTemp != File())
        importTemp.deleteRecursively();
}

//==============================================================================
void SamplesPage::setRoot (const File& newRoot)
{
    if (newRoot == root && scannedOnce)
        return;

    root = newRoot;
    genreIndex = areaIndex = -1;
    if (view != View::packs)
        view = View::genres;
    for (auto& p : packs)
        p.installed = SoundPacks::installedVersion (root, p.pack.id);
    rescan();
}

void SamplesPage::setCoverFolder (const File& folder)
{
    coverFolder = folder;
}

File SamplesPage::coverFile (const String& genre) const
{
    return coverFolder == File() ? File() : coverFolder.getChildFile (File::createLegalFileName (genre) + ".png");
}

void SamplesPage::rescan()
{
    scannedOnce = true;
    if (isThreadRunning())
        stopThread (3000);

    scanning = true;
    updateHeader();
    repaint();
    startThread (Thread::Priority::low);
}

void SamplesPage::run()
{
    auto found = SampleLibrary::scan (root, [this] { return threadShouldExit(); });
    if (threadShouldExit())
        return;

    MessageManager::callAsync ([sp = SafePointer<SamplesPage> (this), found = std::move (found)]() mutable
    {
        if (sp == nullptr)
            return;

        // Ansicht behalten (per Name, die Indizes können sich verschieben)
        const auto genreName = sp->genreIndex >= 0 && sp->genreIndex < (int) sp->genres.size() ? sp->genres[(size_t) sp->genreIndex].name : String();
        const auto areaName = sp->areaNameFor (sp->genreIndex, sp->areaIndex);

        sp->genres = std::move (found);
        sp->scanning = false;
        sp->body->clearCovers();

        auto wantGenre = sp->pendingPath.isNotEmpty() ? sp->pendingPath.upToFirstOccurrenceOf ("/", false, false) : genreName;
        auto wantArea = sp->pendingPath.isNotEmpty() ? sp->pendingPath.fromFirstOccurrenceOf ("/", false, false) : areaName;
        auto wantView = sp->pendingPath.isNotEmpty() ? (wantArea.isNotEmpty() ? View::area : View::genre) : sp->view;
        sp->pendingPath.clear();

        int g = -1, a = -1;
        for (int i = 0; i < (int) sp->genres.size(); ++i)
            if (sp->genres[(size_t) i].name == wantGenre)
                g = i;
        if (g >= 0)
            for (int i = 0; i < (int) sp->genres[(size_t) g].areas.size(); ++i)
                if (sp->genres[(size_t) g].areas[(size_t) i].name == wantArea)
                    a = i;

        if (wantView == View::import)
            sp->show (View::import);
        else if (wantView == View::packs)
            sp->packChanged();
        else if (wantView == View::area && a >= 0)
            sp->show (View::area, g, a);
        else if ((wantView == View::genre || wantView == View::area) && g >= 0)
            sp->show (View::genre, g);
        else
            sp->show (View::genres);

        if (sp->onScanned) sp->onScanned();
    });
}

void SamplesPage::openPath (const String& genreSlashArea)
{
    pendingPath = genreSlashArea;
    if (! scanning)
        rescan();
}

void SamplesPage::setSearch (const String& text)
{
    search = text.trim();
    rebuildRows();
    updateHeader();
    resized();
    repaint();
}

//==============================================================================
void SamplesPage::show (View v, int g, int a)
{
    view = v;
    if (v != View::import)
    {
        genreIndex = v == View::genres || v == View::packs ? -1 : g;
        areaIndex = v == View::area ? a : -1;
    }

    body->hovered = -1;
    rebuildRows();
    updateHeader();
    resized();
    viewport.setViewPosition (0, 0);
    repaint();
}

String SamplesPage::areaNameFor (int g, int a) const
{
    if (g < 0 || g >= (int) genres.size() || a < 0 || a >= (int) genres[(size_t) g].areas.size())
        return {};
    return genres[(size_t) g].areas[(size_t) a].name;
}

StringArray SamplesPage::areaNames (int g) const
{
    StringArray names;
    if (g >= 0 && g < (int) genres.size())
        for (auto& a : genres[(size_t) g].areas)
            names.add (a.name);
    return names;
}

void SamplesPage::rebuildRows()
{
    rows.clear();

    const auto addArea = [this] (int g, int a, bool withGenre)
    {
        const auto& area = genres[(size_t) g].areas[(size_t) a];
        for (auto& f : area.files)
        {
            if ((int) rows.size() >= maxSearchRows)
                return;

            if (search.isNotEmpty() && ! (f.getFileName() + " " + area.name).containsIgnoreCase (search))
                continue;

            String sub;
            if (withGenre)
                sub = genres[(size_t) g].name + u (" › ") + area.name;
            else if (f.getParentDirectory() != area.folder)
                sub = f.getParentDirectory().getRelativePathFrom (area.folder).replace ("\\", u (" › "));

            rows.push_back ({ f, sub, g, a });
        }
    };

    if (view == View::area && genreIndex >= 0 && areaIndex >= 0)
        addArea (genreIndex, areaIndex, false);
    else if (search.isNotEmpty() && view == View::genre && genreIndex >= 0)
        for (int a = 0; a < (int) genres[(size_t) genreIndex].areas.size(); ++a)
            addArea (genreIndex, a, true);
    else if (search.isNotEmpty() && view == View::genres)
        for (int g = 0; g < (int) genres.size(); ++g)
            for (int a = 0; a < (int) genres[(size_t) g].areas.size(); ++a)
                addArea (g, a, true);
}

void SamplesPage::updateHeader()
{
    int total = 0;
    for (auto& g : genres)
        total += g.sounds;

    const bool importing = view == View::import;

    if (importing)
    {
        int unknown = 0, automatic = 0;
        for (size_t i = 0; i < importItems.size(); ++i)
        {
            if (importItems[i].automatic) ++automatic;
            else if (importItems[i].area.isEmpty() && ! importSkip[i]) ++unknown;
        }

        title = countText ((int) importItems.size(), L ("Sound", "sound"), L ("Sounds", "sounds")) + (pendingSource.isNotEmpty() ? L (" aus ", " from ") + pendingSource : String());
        subtitle = importBusy ? status : String();

        unknownTab.setButtonText (L ("Nicht erkannt (", "Not recognized (") + String ((int) importItems.size() - automatic) + ")");
        allTab.setButtonText (L ("Alle Sounds (", "All sounds (") + String ((int) importItems.size()) + ")");
        unknownTab.setToggleState (importOnlyUnknown, dontSendNotification);
        allTab.setToggleState (! importOnlyUnknown, dontSendNotification);
        for (auto* tab : { &unknownTab, &allTab })
        {
            if (tab->getToggleState()) ds::makeSecondary (*tab); else ds::makeQuiet (*tab);
            tab->repaint();
        }

        int toCopy = 0;
        for (size_t i = 0; i < importItems.size(); ++i)
            if (! importSkip[i]) ++toCopy;
        importButton.setButtonText (L ("Importieren", "Import"));
        importButton.setEnabled (! importBusy && importGenre.isNotEmpty() && toCopy > 0);
        assignAllButton.setVisible (unknown > 0);

        genreBox.clear (dontSendNotification);
        for (int i = 0; i < (int) genres.size(); ++i)
            genreBox.addItem (genres[(size_t) i].name, i + 1);
        genreBox.addSeparator();
        genreBox.addItem (L ("Neues Genre …", "New genre …"), 9999);
        genreBox.setTextWhenNothingSelected (L ("Genre wählen", "Choose genre"));
        for (int i = 0; i < (int) genres.size(); ++i)
            if (genres[(size_t) i].name == importGenre)
                genreBox.setSelectedId (i + 1, dontSendNotification);
    }
    else if (view == View::area && genreIndex >= 0 && areaIndex >= 0)
    {
        const auto& a = genres[(size_t) genreIndex].areas[(size_t) areaIndex];
        title = a.name;
        subtitle = search.isNotEmpty() ? countText ((int) rows.size(), L ("Treffer", "match"), L ("Treffer", "matches")) + L (" für „", " for “") + search + L ("“ in ", "” in ") + a.name
                                       : countText (a.sounds, L ("Sound", "sound"), L ("Sounds", "sounds")) + L (" · Ziehen legt den Sound direkt in die DAW", " · Drag a sound straight into your DAW");
    }
    else if (view == View::genre && genreIndex >= 0)
    {
        const auto& g = genres[(size_t) genreIndex];
        title = g.name;
        subtitle = search.isNotEmpty() ? countText ((int) rows.size(), L ("Treffer", "match"), L ("Treffer", "matches")) + L (" für „", " for “") + search + L ("“ in ", "” in ") + g.name
                                       : countText ((int) g.areas.size(), L ("Ordner", "folder"), L ("Ordner", "folders")) + u (" · ") + countText (g.sounds, L ("Sound", "sound"), L ("Sounds", "sounds"))
                                             + u (" · ") + g.folder.getFullPathName();
    }
    else if (view == View::packs)
    {
        title = "Soundpacks";
        subtitle = L ("Fertige Sounds von Faderhaus. Sie landen in deinen Genre-Ordnern und dürfen in jeden Song, auch kommerziell.",
                      "Ready-made sounds from Faderhaus. They go into your genre folders and may be used in any song, commercial too.");
    }
    else
    {
        title = "Sample Packs";
        if (scanning)
            subtitle = L ("Lese deine Sounds ein …", "Reading your sounds …");
        else if (! root.isDirectory())
            subtitle = L ("Noch kein Speicherort – in den Einstellungen (oben rechts) einrichten", "No location yet – set one up in Settings (top right)");
        else if (search.isNotEmpty())
            subtitle = countText ((int) rows.size(), L ("Treffer", "match"), L ("Treffer", "matches")) + L (" für „", " for “") + search + L ("“ in allen Genres", "” in all genres");
        else
            subtitle = countText (total, L ("Sound", "sound"), L ("Sounds", "sounds")) + u (" in ") + countText ((int) genres.size(), L ("Genre", "genre"), L ("Genres", "genres"))
                     + u (" · ") + root.getFullPathName();
    }

    if (status.isNotEmpty() && ! importing)
        subtitle = status;

    backButton.setVisible (false);   // ersetzt durch die Brotkrumen
    addButton.setVisible (! importing && view != View::packs);
    packsButton.setVisible (view == View::genres);
    openFolderButton.setVisible (! importing && view != View::packs);
    rescanButton.setVisible (! importing);
    deleteButton.setVisible (! importing && search.isEmpty() && (view == View::genre || view == View::area));
    deleteButton.setTooltip (view == View::genre ? L ("Genre löschen (Papierkorb)", "Delete genre (recycle bin)") : L ("Ordner löschen (Papierkorb)", "Delete folder (recycle bin)"));
    addButton.setEnabled (! importBusy);
    newFolderButton.setVisible (! importing && view == View::genre && search.isEmpty());
    tidyButton.setVisible (newFolderButton.isVisible());
    tidyButton.setEnabled (genreIndex >= 0 && ! SampleLibrary::emptyAreas (genres[(size_t) genreIndex]).isEmpty());
    for (auto* c : std::initializer_list<Component*> { &importButton, &cancelButton, &unknownTab, &allTab, &genreBox, &genreLabel })
        c->setVisible (importing);
    if (! importing)
        assignAllButton.setVisible (false);
}

int SamplesPage::headerHeight() const
{
    if (view == View::import)  return 216;
    if (view == View::genres || view == View::packs)  return 98;
    if (view == View::genre && search.isEmpty())  return 172;
    return 118;
}

//==============================================================================
void SamplesPage::resized()
{
    const auto bar = Rectangle<int> (pad, 44, getWidth() - 2 * pad, M::btnH);

    if (view == View::import)
    {
        auto b = Rectangle<int> (pad, 64, getWidth() - 2 * pad, M::btnH);
        const int iw = jmax (120, pb::idealButtonWidth (importButton) + 20);
        importButton.setBounds (b.removeFromRight (iw));
        b.removeFromRight (12);
        const int cw = jmax (110, pb::idealButtonWidth (cancelButton) + 20);
        cancelButton.setBounds (b.removeFromRight (cw));

        // Werkzeugzeile unter dem Hinweis: Genre, Ansicht, alle zuordnen
        auto tools = Rectangle<int> (pad, 168, getWidth() - 2 * pad, M::pillH);
        genreLabel.setBounds (tools.removeFromLeft (52));
        genreBox.setBounds (tools.removeFromLeft (190));
        tools.removeFromLeft (20);
        const int uw = pb::idealButtonWidth (unknownTab) + 6, aw = pb::idealButtonWidth (allTab) + 6;
        unknownTab.setBounds (tools.removeFromLeft (uw).withSizeKeepingCentre (uw, M::btnSmallH));
        tools.removeFromLeft (4);
        allTab.setBounds (tools.removeFromLeft (aw).withSizeKeepingCentre (aw, M::btnSmallH));
        tools.removeFromLeft (20);
        const int lw = pb::idealButtonWidth (assignAllButton) + 4;
        assignAllButton.setBounds (tools.removeFromLeft (jmin (tools.getWidth(), lw)).withSizeKeepingCentre (jmin (tools.getWidth(), lw), 24));
    }
    else
    {
        auto b = bar;
        const int aw = pb::idealButtonWidth (addButton) + 18;
        if (view != View::packs)
        {
            addButton.setBounds (b.removeFromRight (aw).withSizeKeepingCentre (aw, M::btnH + 4));
            b.removeFromRight (12);
        }
        if (packsButton.isVisible())
        {
            const int kw = pb::idealButtonWidth (packsButton) + 18;
            packsButton.setBounds (b.removeFromRight (kw).withSizeKeepingCentre (kw, M::btnH + 4));
            b.removeFromRight (12);
        }
        if (view != View::packs)
        {
            openFolderButton.setBounds (b.removeFromRight (M::iconBtn).withSizeKeepingCentre (M::iconBtn, M::iconBtn));
            b.removeFromRight (12);
        }
        rescanButton.setBounds (b.removeFromRight (M::iconBtn).withSizeKeepingCentre (M::iconBtn, M::iconBtn));
        b.removeFromRight (12);
        deleteButton.setBounds (b.removeFromRight (M::iconBtn).withSizeKeepingCentre (M::iconBtn, M::iconBtn));

        auto tools = Rectangle<int> (pad, 138, getWidth() - 2 * pad, M::btnH);
        const int nw = pb::idealButtonWidth (newFolderButton) + 14;
        newFolderButton.setBounds (tools.removeFromLeft (nw));
        tools.removeFromLeft (12);
        const int tw = pb::idealButtonWidth (tidyButton) + 14;
        tidyButton.setBounds (tools.removeFromLeft (tw));
    }

    viewport.setBounds (getLocalBounds().withTrimmedTop (headerHeight()));
    const int w = viewport.getWidth();   // Scrollbalken liegt im rechten Innenabstand
    viewport.setScrollBarsShown (true, false, false, false);
    body->updatePackCards();
    body->setSize (w, jmax (body->getIdealHeight (w), viewport.getMaximumVisibleHeight()));
    body->layout();
}

void SamplesPage::paint (Graphics& g)
{
    const auto& t = T();
    crumbs.clear();

    if (view == View::import)
    {
        g.setColour (t.textMuted);
        g.setFont (Font (sans (13.5f)));
        g.drawText (importGenre.isNotEmpty() ? L ("Import nach ", "Import into ") + importGenre : u ("Import"), Rectangle<int> (pad, 20, getWidth() / 2, 20),
                    Justification::centredLeft, true);

        g.setColour (t.alu.textTitle);
        g.setFont (Font (sans (26.0f, ds::Weight::extraBold, false, -0.005f)));
        g.drawText (title, Rectangle<int> (pad, 40, cancelButton.getX() - pad - 20, 36), Justification::centredLeft, true);

        // ● 19 erkannt ● 4 nicht erkannt
        int automatic = 0;
        for (auto& it : importItems) if (it.automatic) ++automatic;
        const int unknown = (int) importItems.size() - automatic;
        auto row = Rectangle<float> ((float) pad, 80.0f, (float) (getWidth() - 2 * pad), 22.0f);
        const auto sf = sans (13.0f, ds::Weight::semiBold, true);
        g.setFont (Font (sf));
        const auto item = [&] (Colour dot, const String& text)
        {
            paint::statusDot (g, { row.getX() + 3.0f, row.getCentreY() }, dot);
            row.removeFromLeft (11.0f);
            g.setColour (t.textBody);
            const float w = textWidth (sf, text) + 2.0f;
            g.drawText (text, row.removeFromLeft (w), Justification::centredLeft);
            row.removeFromLeft (12.0f);
        };
        item (t.statusOk, String (automatic) + L (" erkannt", " recognized"));
        if (unknown > 0)
            item (t.statusUpd, String (unknown) + L (" nicht erkannt", " not recognized"));
        if (subtitle.isNotEmpty())
        {
            g.setColour (t.textMuted);
            g.setFont (Font (sans (13.0f)));
            g.drawText (subtitle, row, Justification::centredLeft, true);
        }

        // Hinweis
        int open = 0;
        for (size_t i = 0; i < importItems.size(); ++i)
            if (! importItems[i].automatic && importItems[i].area.isEmpty() && ! importSkip[i]) ++open;
        if (open > 0)
            paint::hint (g, Rectangle<float> ((float) pad, 116.0f, (float) (getWidth() - 2 * pad), 44.0f), t.statusUpd,
                         String (open) + (open == 1 ? L (" Sound braucht einen Ordner.", " sound needs a folder.") : L (" Sounds brauchen einen Ordner.", " sounds need a folder.")),
                         L ("Wähle für jeden einen Ordner aus. Ohne Ordner landen sie in „Misc“.", "Choose a folder for each one. Without a folder they end up in “Misc”."), 13.5f);
        else
            paint::hint (g, Rectangle<float> ((float) pad, 116.0f, (float) (getWidth() - 2 * pad), 44.0f), t.statusOk,
                         L ("Alle Sounds haben einen Ordner.", "All sounds have a folder."), L ("„Importieren“ kopiert sie in die Ordner des Genres.", "“Import” copies them into the genre's folders."), 13.5f);
        return;
    }

    // Titel bzw. Brotkrumen: Sample Packs › Trap › 808s
    {
        const auto f = sans (26.0f, ds::Weight::extraBold, false, -0.005f);
        g.setFont (Font (f));
        auto r = Rectangle<float> ((float) pad, 20.0f, (float) (rescanButton.getX() - pad - 60), 34.0f);
        StringArray parts { "Sample Packs" };
        if ((view == View::genre || view == View::area) && genreIndex >= 0) parts.add (genres[(size_t) genreIndex].name);
        if (view == View::packs) parts.add ("Soundpacks");
        if (view == View::area && areaIndex >= 0) parts.add (genres[(size_t) genreIndex].areas[(size_t) areaIndex].name);

        for (int i = 0; i < parts.size(); ++i)
        {
            const bool last = i == parts.size() - 1;
            const float w = jmin (r.getWidth(), textWidth (f, parts[i]) + 2.0f);
            const auto area = r.removeFromLeft (w);
            g.setColour (last ? t.alu.textTitle : t.alu.textLabel);
            g.drawText (parts[i], area, Justification::centredLeft, true);
            if (! last)
            {
                crumbs.push_back ({ area.toNearestInt(), i });
                r.removeFromLeft (14.0f);
                paint::icon (g, ds::Icon::chevronRight, r.removeFromLeft (18.0f).withSizeKeepingCentre (18.0f, 18.0f), t.alu.textLabel);
                r.removeFromLeft (14.0f);
            }
        }
    }

    int leftmost = getWidth() - pad;
    for (auto* b : std::initializer_list<Component*> { &addButton, &packsButton, &deleteButton, &rescanButton, &openFolderButton })
        if (b->isVisible()) leftmost = jmin (leftmost, b->getX());
    auto sub = Rectangle<float> ((float) pad, 60.0f, (float) (leftmost - pad - 16), 22.0f);
    if (scanning)
    {
        // Laden: Statuszeile mit Punkt accent + Meter
        paint::statusDot (g, { sub.getX() + 3.0f, sub.getCentreY() }, t.accent);
        sub.removeFromLeft (14.0f);
    }
    g.setColour (t.textMuted);
    g.setFont (Font (sans (13.5f)));
    const float sw = jmin (sub.getWidth(), textWidth (sans (13.5f), subtitle) + 4.0f);
    g.drawText (subtitle, sub.removeFromLeft (sw), Justification::centredLeft, true);
    if (scanning && sub.getWidth() > 80.0f)
    {
        sub.removeFromLeft (16.0f);
        const float mw = jmin (250.0f, sub.getWidth());
        const float phase = (float) (Time::getMillisecondCounter() % 2000) / 2000.0f;
        paint::meter (g, sub.removeFromLeft (mw).withSizeKeepingCentre (mw, 6.0f), 0.25f + 0.6f * phase, t.accent);
    }

    // Haarnaht unter der Kopfzeile
    const float hairY = view == View::genres || view == View::packs ? 96.0f : 116.0f;
    paint::hair (g, (float) pad, (float) (getWidth() - pad), hairY);

    // Ordner-Ansicht: leere Ordner als Text rechts
    if (view == View::genre && search.isEmpty() && genreIndex >= 0)
    {
        const int empty = SampleLibrary::emptyAreas (genres[(size_t) genreIndex]).size();
        if (empty > 0)
        {
            g.setColour (t.textMuted);
            g.setFont (Font (sans (13.5f)));
            g.drawText (String (empty) + (empty == 1 ? L (" leerer Ordner", " empty folder") : L (" leere Ordner", " empty folders")),
                        Rectangle<int> (getWidth() / 2, 138, getWidth() / 2 - pad, M::btnH), Justification::centredRight);
        }
    }
}

void SamplesPage::mouseUp (const MouseEvent& e)
{
    for (auto& [area, target] : crumbs)
        if (area.contains (e.getPosition()) && e.mouseWasClicked())
        {
            stopPreview();
            if (target == 0) show (View::genres);
            else             show (View::genre, genreIndex);
            return;
        }
}

void SamplesPage::paintOverChildren (Graphics& g)
{
    if (! dropHover)
        return;

    const auto& t = T();
    auto r = getLocalBounds().toFloat().reduced (16.0f);
    g.setColour (t.fieldTop.withAlpha (0.88f));
    g.fillRoundedRectangle (r, 12.0f);
    g.setColour (t.accent.withAlpha (0.08f));
    g.fillRoundedRectangle (r, 12.0f);
    paint::dashed (g, r, 12.0f, t.accent, 2.0f);

    paint::svgIcon (g, icons::upload, r.withSizeKeepingCentre (36.0f, 36.0f).translated (0.0f, -28.0f), t.accent, 1.6f);
    g.setColour (t.alu.textTitle);
    g.setFont (Font (sans (20.0f, ds::Weight::extraBold)));
    g.drawText (L ("Loslassen zum Einsortieren", "Release to sort"), r.withSizeKeepingCentre (r.getWidth(), 30.0f).translated (0.0f, 14.0f), Justification::centred);
}

void SamplesPage::snapshotMenu (const String& which)
{
    if (which == "add")        showAddMenu();
    if (which.startsWith ("packinstall "))
        installPack (which.fromFirstOccurrenceOf (" ", false, false));
    if (which == "area")       addArea();
    if (which == "importarea")
        for (int i = 0; i < (int) importItems.size(); ++i)
            if (! importItems[(size_t) i].automatic && importItems[(size_t) i].area.isEmpty())
            {
                showImportAreaMenu (i);
                break;
            }
}

//==============================================================================
void SamplesPage::askName (const String& dialogTitle, const String& prompt, std::function<void (const String&)> done)
{
    nameDialog = std::make_unique<AlertWindow> (dialogTitle, prompt, MessageBoxIconType::NoIcon, this);
    nameDialog->addTextEditor ("name", {}, {});
    nameDialog->addButton (L ("Anlegen", "Create"), 1, KeyPress (KeyPress::returnKey));
    nameDialog->addButton (L ("Abbrechen", "Cancel"), 0, KeyPress (KeyPress::escapeKey));
    nameDialog->enterModalState (true, ModalCallbackFunction::create ([sp = SafePointer<SamplesPage> (this), done] (int result)
    {
        if (sp == nullptr || sp->nameDialog == nullptr)
            return;

        // Ein selbst gehaltenes AlertWindow schließt sich nicht von allein: ausblenden, später freigeben.
        // (Vorher blieb die Box offen, und weitere Klicks liefen ins Leere, weil sie nicht mehr modal war.)
        const auto name = File::createLegalFileName (sp->nameDialog->getTextEditorContents ("name").trim());
        sp->nameDialog->setVisible (false);
        MessageManager::callAsync ([sp, closed = sp->nameDialog.get()]
        {
            if (sp != nullptr && sp->nameDialog.get() == closed)
                sp->nameDialog.reset();
        });

        if (result == 1 && name.isNotEmpty())
            done (name);
    }), false);

    if (auto* editor = nameDialog->getTextEditor ("name"))
        editor->grabKeyboardFocus();
}

void SamplesPage::selfTestAddFolder (const String& name, std::function<void (const String&)> done)
{
    if (genreIndex < 0)
        return done ("kein Genre offen");

    const auto genreFolder = genres[(size_t) genreIndex].folder;
    askAreaName();

    auto* dialog = nameDialog.get();
    if (dialog == nullptr || ! dialog->isVisible())
        return done ("Box ist nicht aufgegangen");

    dialog->getTextEditor ("name")->setText (name);
    for (int i = 0; i < dialog->getNumButtons(); ++i)
        if (auto* b = dynamic_cast<Button*> (dialog->getButton (i)); b != nullptr && b->getButtonText() == L ("Anlegen", "Create"))
            b->triggerClick();

    // triggerClick und das Schließen laufen asynchron - kurz warten, dann prüfen
    Timer::callAfterDelay (1500, [sp = SafePointer<SamplesPage> (this), genreFolder, name, done]
    {
        if (sp == nullptr)
            return done ("Seite weg");

        StringArray problems;
        if (sp->nameDialog != nullptr && sp->nameDialog->isVisible())
            problems.add ("Box ist noch offen");
        if (! genreFolder.getChildFile (name).isDirectory())
            problems.add ("Ordner wurde nicht angelegt");
        done (problems.joinIntoString (", "));
    });
}

void SamplesPage::addGenre()
{
    if (! root.isDirectory())
    {
        status = L ("Bitte zuerst in den Einstellungen einen Speicherort einrichten.", "Please set up a location in Settings first.");
        updateHeader();
        repaint();
        return;
    }

    // Vorschläge: bekannte Genres, die es hier noch nicht gibt (jedes mit eigener Farbe und eigenem Bild)
    StringArray existing, offered;
    for (auto& gen : genres)
        existing.add (gen.name.toLowerCase());

    PopupMenu m;
    m.addSectionHeader (L ("Genre anlegen", "Create genre"));
    for (auto& name : SampleLibrary::suggestedGenres())
        if (! existing.contains (name.toLowerCase()))
        {
            offered.add (name);
            m.addItem (offered.size(), name);
        }
    m.addSeparator();
    m.addItem (1000, L ("Eigener Name …", "Custom name …"));

    m.showMenuAsync (PopupMenu::Options().withMaximumNumColumns (3), [this, offered] (int r)
    {
        if (r == 1000)
            askName (L ("Neues Genre", "New genre"), L ("Name des Genres, z.B. Drill", "Genre name, e.g. Drill"), [this] (const String& name) { createGenre (name); });
        else if (r > 0 && r <= offered.size())
            createGenre (offered[r - 1]);
    });
}

void SamplesPage::createGenre (const String& name)
{
    // nur der Genre-Ordner: seine Ordner entstehen mit den Sounds oder über die Vorschläge in der Genre-Ansicht
    const auto folder = root.getChildFile (File::createLegalFileName (name));
    folder.createDirectory();

    pendingPath = folder.getFileName();
    rescan();
}

void SamplesPage::showAreaMenu (int a)
{
    if (genreIndex < 0 || ! isPositiveAndBelow (a, (int) genres[(size_t) genreIndex].areas.size()))
        return;

    PopupMenu m;
    m.addItem (1, L ("Öffnen", "Open"));
    m.addItem (2, L ("Im Explorer zeigen", "Show in Explorer"));
    m.addSeparator();
    m.addItem (3, L ("Ordner löschen …", "Delete folder …"));

    m.showMenuAsync (PopupMenu::Options(), [this, g = genreIndex, a, folder = genres[(size_t) genreIndex].areas[(size_t) a].folder] (int r)
    {
        if (g != genreIndex || ! isPositiveAndBelow (a, (int) genres[(size_t) g].areas.size())
            || genres[(size_t) g].areas[(size_t) a].folder != folder)
            return;

        if (r == 1) show (View::area, g, a);
        if (r == 2) folder.revealToUser();
        if (r == 3) deleteFolder (folder, false);
    });
}

void SamplesPage::deleteFolder (const File& folder, bool isGenre)
{
    int sounds = 0;
    for (const auto& entry : RangedDirectoryIterator (folder, true, "*", File::findFiles))
        if (SampleLibrary::isSound (entry.getFile()))
            ++sounds;

    const auto what = (isGenre ? L ("Genre „", "Genre “") : L ("Ordner „", "Folder “")) + folder.getFileName() + u ("“");
    const auto message = (sounds > 0 ? String (sounds) + (sounds == 1 ? L (" Sound wird", " sound will be") : L (" Sounds werden", " sounds will be")) + L (" mitgelöscht. ", " deleted with it. ")
                                     : L ("Der Ordner ist leer. ", "The folder is empty. "))
                       + L ("Alles kommt in den Papierkorb – von dort kannst du es wiederherstellen.", "Everything goes to the recycle bin – you can restore it from there.");

    AlertWindow::showAsync (MessageBoxOptions()
                                .withIconType (MessageBoxIconType::WarningIcon)
                                .withTitle (lang::isGerman() ? what + u (" löschen?") : "Delete " + what + "?")
                                .withMessage (message)
                                .withButton (MessageBoxButtonOptions { L ("In den Papierkorb", "Move to recycle bin"), 1 }.setPreferredAction())
                                .withButton (MessageBoxButtonOptions { L ("Abbrechen", "Cancel"), 0 }.setRole (MessageBoxButtonRole::cancel))
                                .withAssociatedComponent (this),
                            [sp = SafePointer<SamplesPage> (this), folder, isGenre, what] (int result)
                            {
                                if (sp == nullptr || result != 1)
                                    return;

                                if (sp->playing.isAChildOf (folder))
                                    sp->stopPreview();

                                if (! folder.moveToTrash())
                                {
                                    sp->status = what + L (" ließ sich nicht löschen (wird eine Datei gerade benutzt?).", " could not be deleted (is a file in use?).");
                                    sp->updateHeader();
                                    sp->repaint();
                                    return;
                                }

                                // zurück eine Ebene höher: aus dem Genre zur Übersicht, aus dem Ordner zum Genre
                                sp->pendingPath = isGenre ? String() : folder.getParentDirectory().getFileName();
                                if (isGenre)
                                    sp->show (View::genres);
                                sp->status = what + L (" ist im Papierkorb.", " is in the recycle bin.");
                                sp->rescan();
                            });
}

StringArray SamplesPage::missingSuggestions (int g) const
{
    StringArray missing;
    if (g < 0 || g >= (int) genres.size())
        return missing;

    const auto existing = areaNames (g);
    for (auto& s : SampleLibrary::suggestedAreas (genres[(size_t) g].name))
        if (SampleLibrary::matchExistingArea (s, existing).isEmpty())
            missing.add (s);
    return missing;
}

void SamplesPage::addArea()
{
    if (genreIndex < 0)
        return;

    const auto& genre = genres[(size_t) genreIndex];
    const auto suggested = missingSuggestions (genreIndex);

    // alle anderen Standard-Ordner, die es im Genre noch nicht gibt
    StringArray more;
    const auto existing = areaNames (genreIndex);
    for (auto& s : SampleLibrary::standardAreas())
        if (! suggested.contains (s) && SampleLibrary::matchExistingArea (s, existing).isEmpty())
            more.add (s);

    PopupMenu m, moreMenu;
    if (! suggested.isEmpty())
    {
        m.addSectionHeader (L ("Vorschläge für ", "Suggestions for ") + genre.name);
        for (int i = 0; i < suggested.size(); ++i)
            pb::addMenuItem (m, 100 + i, suggested[i], ds::Icon::plus);
    }
    for (int i = 0; i < more.size(); ++i)
        moreMenu.addItem (300 + i, more[i], true, false, areaMenuIcon (more[i]));
    if (! more.isEmpty())
        m.addSubMenu (L ("Weitere Ordner", "More folders"), moreMenu);
    m.addSeparator();
    pb::addMenuItem (m, 1, L ("Eigener Name …", "Custom name …"), ds::Icon::folder);

    const int empty = SampleLibrary::emptyAreas (genre).size();
    if (empty > 0)
    {
        m.addSeparator();
        m.addItem (2, L ("Leere Ordner entfernen (", "Remove empty folders (") + String (empty) + u (") …"));
    }

    pb::showMenu (m, newFolderButton.isShowing() ? (Component*) &newFolderButton : (Component*) &addButton,
                  [this, g = genreIndex, name = genre.name, suggested, more] (int r)
    {
        if (g != genreIndex || g >= (int) genres.size() || genres[(size_t) g].name != name)
            return;

        if (r == 1)                                 askAreaName();
        else if (r == 2)                            removeEmptyAreas (g);
        else if (r >= 300 && r - 300 < more.size()) createArea (more[r - 300]);
        else if (r >= 100 && r - 100 < suggested.size()) createArea (suggested[r - 100]);
    });
}

void SamplesPage::askAreaName()
{
    if (genreIndex < 0)
        return;

    askName (L ("Neuer Ordner", "New folder"), L ("Name des Ordners, z.B. Open Hats", "Folder name, e.g. Open Hats"), [this] (const String& name) { createArea (name); });
}

void SamplesPage::createArea (const String& name)
{
    if (genreIndex < 0 || genreIndex >= (int) genres.size())
        return;

    const auto folder = genres[(size_t) genreIndex].folder.getChildFile (File::createLegalFileName (name));
    if (! folder.createDirectory().wasOk())
    {
        status = L ("Ordner „", "Folder “") + name + L ("“ ließ sich nicht anlegen.", "” could not be created.");
        updateHeader();
        repaint();
        status.clear();
        return;
    }

    pendingPath = genres[(size_t) genreIndex].name;
    rescan();
}

void SamplesPage::removeEmptyAreas (int g)
{
    if (g < 0 || g >= (int) genres.size())
        return;

    const auto empty = SampleLibrary::emptyAreas (genres[(size_t) g]);
    if (empty.isEmpty())
        return;

    StringArray names;
    for (auto& f : empty)
        names.add (f.getFileName());

    AlertWindow::showAsync (MessageBoxOptions()
                                .withIconType (MessageBoxIconType::QuestionIcon)
                                .withTitle (L ("Leere Ordner in „", "Remove empty folders in “") + genres[(size_t) g].name + L ("“ entfernen?", "”?"))
                                .withMessage (names.joinIntoString (", ") + L ("\n\nIn diesen Ordnern liegt keine einzige Datei. Sie kommen in den Papierkorb und entstehen wieder von selbst, sobald du passende Sounds hinzufügst.", "\n\nThese folders don't contain a single file. They go to the recycle bin and reappear on their own as soon as you add matching sounds."))
                                .withButton (MessageBoxButtonOptions { L ("Entfernen", "Remove"), 1 }.setPreferredAction())
                                .withButton (MessageBoxButtonOptions { L ("Abbrechen", "Cancel"), 0 }.setRole (MessageBoxButtonRole::cancel))
                                .withAssociatedComponent (this),
                            [sp = SafePointer<SamplesPage> (this), empty, genreName = genres[(size_t) g].name] (int result)
                            {
                                if (sp == nullptr || result != 1)
                                    return;

                                int removed = 0;
                                for (auto& f : empty)
                                    if (f.isDirectory() && f.moveToTrash())
                                        ++removed;

                                sp->pendingPath = genreName;
                                sp->status = String (removed) + (removed == 1 ? L (" leerer Ordner ist", " empty folder is") : L (" leere Ordner sind", " empty folders are"))
                                           + L (" im Papierkorb.", " in the recycle bin.");
                                sp->rescan();
                            });
}

void SamplesPage::showGenreMenu (int g)
{
    PopupMenu m;
    m.addItem (1, L ("Öffnen", "Open"));
    m.addItem (2, L ("Im Explorer zeigen", "Show in Explorer"));
    m.addSeparator();
    m.addItem (3, L ("Eigenes Bild wählen …", "Choose custom image …"));
    m.addItem (4, L ("Bild zurücksetzen", "Reset image"), coverFile (genres[(size_t) g].name).existsAsFile());
    m.addSeparator();
    const int empty = SampleLibrary::emptyAreas (genres[(size_t) g]).size();
    m.addItem (6, L ("Leere Ordner entfernen", "Remove empty folders") + (empty > 0 ? u (" (") + String (empty) + u (") …") : String()), empty > 0);
    m.addItem (5, L ("Genre löschen …", "Delete genre …"));

    m.showMenuAsync (PopupMenu::Options(), [this, g, name = genres[(size_t) g].name] (int r)
    {
        if (g >= (int) genres.size() || genres[(size_t) g].name != name)
            return;

        if (r == 5) { deleteFolder (genres[(size_t) g].folder, true); return; }
        if (r == 6) { removeEmptyAreas (g); return; }
        if (r == 1) show (View::genre, g);
        if (r == 2) genres[(size_t) g].folder.startAsProcess();
        if (r == 4) { coverFile (name).deleteFile(); body->clearCovers(); repaint(); }
        if (r == 3)
        {
            chooser = std::make_unique<FileChooser> (L ("Bild für ", "Image for ") + name, File(), "*.png;*.jpg;*.jpeg");
            chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this, name] (const FileChooser& fc)
            {
                auto img = ImageFileFormat::loadFrom (fc.getResult());
                if (! img.isValid())
                    return;

                // verkleinert in den Launcher-Daten speichern - der Sound-Ordner bleibt unverändert
                const float s = jmin (1.0f, 900.0f / (float) jmax (img.getWidth(), img.getHeight()));
                if (s < 1.0f)
                    img = img.rescaled (roundToInt ((float) img.getWidth() * s), roundToInt ((float) img.getHeight() * s), Graphics::highResamplingQuality);

                const auto target = coverFile (name);
                target.getParentDirectory().createDirectory();
                target.deleteFile();
                FileOutputStream out (target);
                if (out.openedOk())
                    PNGImageFormat().writeImageToStream (img, out);

                body->clearCovers();
                repaint();
            });
        }
    });
}

void SamplesPage::showRowMenu (int row)
{
    const auto r = rows[(size_t) row];
    PopupMenu m, move;
    m.addItem (1, L ("Anhören", "Listen"), ! SampleLibrary::isMidi (r.file));
    m.addItem (2, L ("Im Ordner zeigen", "Show in folder"));

    const auto names = areaNames (r.genre);
    for (int i = 0; i < names.size(); ++i)
        move.addItem (100 + i, names[i], i != r.area);
    move.addSeparator();
    move.addItem (99, L ("Neuer Ordner …", "New folder …"));
    m.addSubMenu (L ("Verschieben nach", "Move to"), move);

    m.showMenuAsync (PopupMenu::Options(), [this, r, names] (int result)
    {
        if (result == 1) play (r.file);
        if (result == 2) r.file.revealToUser();
        if (result >= 100) moveSound (r.file, r.genre, names[result - 100]);
        if (result == 99)
            askName (L ("Neuer Ordner", "New folder"), L ("Ordner in ", "Folder in ") + genres[(size_t) r.genre].name, [this, r] (const String& name)
            {
                moveSound (r.file, r.genre, name);
            });
    });
}

void SamplesPage::moveSound (const File& file, int g, const String& toArea)
{
    if (g < 0 || g >= (int) genres.size())
        return;

    if (file == playing)
        stopPreview();

    const auto folder = genres[(size_t) g].folder.getChildFile (toArea);
    folder.createDirectory();
    auto target = folder.getChildFile (file.getFileName());
    for (int n = 2; target.exists(); ++n)
        target = folder.getChildFile (file.getFileNameWithoutExtension() + " (" + String (n) + ")" + file.getFileExtension());

    if (! file.moveFileTo (target))
    {
        status = L ("Verschieben ging nicht: ", "Could not move: ") + file.getFileName();
        updateHeader();
        repaint();
        return;
    }

    // Liste sofort anpassen, ohne alles neu einzulesen
    auto& genre = genres[(size_t) g];
    for (auto& a : genre.areas)
        if (a.files.contains (file))
        {
            a.files.removeFirstMatchingValue (file);
            --a.sounds;
        }

    bool found = false;
    for (auto& a : genre.areas)
        if (a.name == toArea)
        {
            a.files.addUsingDefaultSort (target);
            ++a.sounds;
            found = true;
        }

    if (! found)
    {
        // neuer Ordner: einsortieren, der Index des offenen Ordners kann sich dabei verschieben
        const auto openArea = g == genreIndex ? areaNameFor (genreIndex, areaIndex) : String();
        genre.areas.push_back ({ toArea, folder, 1, { target } });
        std::sort (genre.areas.begin(), genre.areas.end(), [] (auto& x, auto& y) { return x.name.compareNatural (y.name) < 0; });
        if (openArea.isNotEmpty())
            for (int i = 0; i < (int) genre.areas.size(); ++i)
                if (genre.areas[(size_t) i].name == openArea)
                    areaIndex = i;
    }

    status = file.getFileName() + u (" → ") + genre.name + u (" › ") + toArea;
    rebuildRows();
    updateHeader();
    resized();
    repaint();
    status.clear();
}

//==============================================================================
void SamplesPage::showAddMenu()
{
    if (! root.isDirectory())
    {
        status = L ("Bitte zuerst in den Einstellungen (oben rechts) einen Speicherort einrichten.", "Please set up a location in Settings (top right) first.");
        updateHeader();
        repaint();
        status.clear();
        return;
    }

    PopupMenu m;
    pb::addMenuItem (m, 1, L ("Sounds …", "Sounds …"), pb::icons::file);
    pb::addMenuItem (m, 2, L ("Ordner …", "Folder …"), ds::Icon::folder);
    pb::addMenuItem (m, 3, L ("ZIP-Datei …", "ZIP file …"), pb::icons::zip);
    m.addSeparator();
    pb::addMenuItem (m, 4, L ("Genre anlegen …", "Create genre …"), ds::Icon::plus);
    if (view == View::genre || view == View::area)
        pb::addMenuItem (m, 5, (lang::isGerman() ? L ("Ordner in ", "Folder in ") + genres[(size_t) genreIndex].name + u (" anlegen …")
                                                     : "Create folder in " + genres[(size_t) genreIndex].name + u (" …")), ds::Icon::plus);
    m.addSeparator();
    m.addSectionHeader (L ("Oder einfach hierher ziehen", "Or just drag them here"));

    pb::showMenu (m, &addButton, [this] (int r)
    {
        if (r == 4) { addGenre(); return; }
        if (r == 5) { addArea(); return; }
        if (r < 1 || r > 3)
            return;

        const auto flags = FileBrowserComponent::openMode
                         | (r == 2 ? FileBrowserComponent::canSelectDirectories : FileBrowserComponent::canSelectFiles)
                         | FileBrowserComponent::canSelectMultipleItems;
        const auto pattern = r == 1 ? "*.wav;*.mp3;*.aif;*.aiff;*.flac;*.ogg;*.m4a;*.mid;*.midi" : r == 3 ? "*.zip" : "*";

        chooser = std::make_unique<FileChooser> (r == 1 ? L ("Sounds hinzufügen", "Add sounds") : r == 2 ? L ("Ordner hinzufügen", "Add folder") : L ("ZIP hinzufügen", "Add ZIP"),
                                                 File::getSpecialLocation (File::userHomeDirectory).getChildFile ("Downloads"), pattern);
        chooser->launchAsync (flags, [this] (const FileChooser& fc)
        {
            if (! fc.getResults().isEmpty())
                startImport (fc.getResults());
        });
    });
}

void SamplesPage::filesDropped (const StringArray& files, int, int)
{
    dropHover = false;
    repaint();

    Array<File> sources;
    for (auto& f : files)
        sources.add (File (f));
    startImport (sources);
}

void SamplesPage::startImport (const Array<File>& sources)
{
    if (importBusy || ! root.isDirectory())
    {
        status = root.isDirectory() ? String() : L ("Bitte zuerst in den Einstellungen (oben rechts) einen Speicherort einrichten.", "Please set up a location in Settings (top right) first.");
        updateHeader();
        repaint();
        status.clear();
        return;
    }

    stopPreview();
    importBusy = true;
    pendingSource = sources.size() == 1 ? sources[0].getFileName() : String (sources.size()) + L (" Quellen", " sources");
    status = L ("Bereite Sounds vor …", "Preparing sounds …");
    updateHeader();
    repaint();

    if (importTemp != File())
        importTemp.deleteRecursively();
    importTemp = File::getSpecialLocation (File::tempDirectory).getChildFile ("PluginLauncher Import " + String (Time::currentTimeMillis()));

    Thread::launch ([sp = SafePointer<SamplesPage> (this), sources, temp = importTemp]
    {
        struct Prepared { File file; String standard, label; };
        std::vector<Prepared> prepared;
        StringArray failedZips;

        for (auto& s : sources)
        {
            auto base = s;
            if (s.hasFileExtension ("zip"))
            {
                base = SampleLibrary::extractZip (s, temp);
                if (base == File()) { failedZips.add (s.getFileName()); continue; }
            }

            const auto importRoot = base.isDirectory() ? base : File();
            for (auto& f : SampleLibrary::collectSounds ({ base }))
            {
                String label;
                if (base.isDirectory())
                    label = (s.hasFileExtension ("zip") ? s.getFileNameWithoutExtension() : base.getFileName())
                          + (f.getParentDirectory() != base ? u (" › ") + f.getParentDirectory().getRelativePathFrom (base).replace ("\\", u (" › ")) : String());
                prepared.push_back ({ f, SampleLibrary::classify (f, importRoot), label });
            }
        }

        MessageManager::callAsync ([sp, prepared, failedZips]
        {
            if (sp == nullptr)
                return;

            sp->importBusy = false;
            sp->status.clear();
            sp->importItems.clear();
            sp->importStandard.clear();
            sp->importSourceLabel.clear();
            sp->importManual.clear();
            sp->importSkip.clear();

            for (auto& p : prepared)
            {
                sp->importItems.push_back ({ p.file, {}, p.standard.isNotEmpty() });
                sp->importStandard.add (p.standard);
                sp->importSourceLabel.add (p.label);
                sp->importManual.push_back (false);
                sp->importSkip.push_back (false);
            }

            if (sp->importItems.empty())
            {
                sp->status = failedZips.isEmpty() ? L ("Keine Sounds gefunden (wav, mp3, aif, flac, ogg, m4a, mid).", "No sounds found (wav, mp3, aif, flac, ogg, m4a, mid).")
                                                  : L ("ZIP konnte nicht entpackt werden: ", "Could not unpack ZIP: ") + failedZips.joinIntoString (", ");
                sp->updateHeader();
                sp->repaint();
                sp->status.clear();
                return;
            }

            sp->returnView = sp->view == View::import ? View::genres : sp->view;
            sp->returnGenre = sp->genreIndex;
            sp->returnArea = sp->areaIndex;

            // Genre vorschlagen: das gerade offene
            const auto current = sp->genreIndex >= 0 && sp->genreIndex < (int) sp->genres.size() ? sp->genres[(size_t) sp->genreIndex].name : String();
            sp->importOnlyUnknown = std::any_of (sp->importItems.begin(), sp->importItems.end(), [] (auto& i) { return ! i.automatic; });
            sp->view = View::import;
            sp->setImportGenre (current);
            sp->show (View::import);
        });
    });
}

void SamplesPage::setImportGenre (const String& genre)
{
    importGenre = genre;

    int g = -1;
    for (int i = 0; i < (int) genres.size(); ++i)
        if (genres[(size_t) i].name == genre)
            g = i;
    const auto existing = areaNames (g);

    // erkannte Sounds auf vorhandene Ordner des Genres verteilen ("Hi Hats" -> "Hat"), sonst Standardname
    for (size_t i = 0; i < importItems.size(); ++i)
    {
        if (importManual[i] || importStandard[(int) i].isEmpty())
            continue;

        const auto match = SampleLibrary::matchExistingArea (importStandard[(int) i], existing, importItems[i].source.getFileName());
        importItems[i].area = match.isNotEmpty() ? match : importStandard[(int) i];
    }

    updateHeader();
    resized();
    repaint();
}

StringArray SamplesPage::importTargets() const
{
    int g = -1;
    for (int i = 0; i < (int) genres.size(); ++i)
        if (genres[(size_t) i].name == importGenre)
            g = i;

    auto targets = areaNames (g);
    const auto existing = targets;
    StringArray order = SampleLibrary::suggestedAreas (importGenre);
    for (auto& s : SampleLibrary::standardAreas())
        order.addIfNotAlreadyThere (s);
    for (auto& s : order)
        if (SampleLibrary::matchExistingArea (s, existing).isEmpty())
            targets.add (s);
    return targets;
}

void SamplesPage::showImportAreaMenu (int item)
{
    const auto targets = importTargets();
    PopupMenu m;
    if (importGenre.isNotEmpty())
        m.addSectionHeader (importGenre);
    for (int i = 0; i < targets.size(); ++i)
        pb::addMenuItem (m, 100 + i, targets[i], ds::Icon::folder, true, importItems[(size_t) item].area == targets[i] && ! importSkip[(size_t) item]);
    m.addSeparator();
    pb::addMenuItem (m, 2, L ("Neuer Ordner …", "New folder …"), ds::Icon::plus);
    pb::addMenuItem (m, 3, L ("Nicht übernehmen", "Skip"), ds::Icon::close, true, importSkip[(size_t) item]);

    pb::showMenu (m, body->anchorForImport (item), [this, item, targets] (int r)
    {
        if (item >= (int) importItems.size())
            return;

        const auto assign = [this, item] (const String& area)
        {
            importItems[(size_t) item].area = area;
            importManual[(size_t) item] = true;
            importSkip[(size_t) item] = false;
            updateHeader();
            resized();
            repaint();
        };

        if (r >= 100) assign (targets[r - 100]);
        if (r == 2)   askName (L ("Neuer Ordner", "New folder"), L ("Ordner in ", "Folder in ") + importGenre, assign);
        if (r == 3)
        {
            importSkip[(size_t) item] = ! importSkip[(size_t) item];
            importManual[(size_t) item] = true;
            updateHeader();
            resized();
            repaint();
        }
    });
}

void SamplesPage::assignAllUnknown()
{
    const auto targets = importTargets();
    PopupMenu m;
    for (int i = 0; i < targets.size(); ++i)
        m.addItem (100 + i, targets[i], true, false, areaMenuIcon (targets[i]));
    m.addSeparator();
    m.addItem (3, L ("Alle nicht übernehmen", "Skip all"));

    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&assignAllButton), [this, targets] (int r)
    {
        for (size_t i = 0; i < importItems.size(); ++i)
        {
            if (importItems[i].automatic || importItems[i].area.isNotEmpty() || importSkip[i])
                continue;
            if (r >= 100) { importItems[i].area = targets[r - 100]; importManual[i] = true; }
            if (r == 3)   importSkip[i] = true;
        }
        updateHeader();
        resized();
        repaint();
    });
}

void SamplesPage::runImport()
{
    if (importBusy || importGenre.isEmpty())
        return;

    std::vector<SampleLibrary::ImportItem> items;
    for (size_t i = 0; i < importItems.size(); ++i)
        if (! importSkip[i])
            items.push_back ({ importItems[i].source, importItems[i].area.isNotEmpty() ? importItems[i].area : String ("Misc"), true });

    importBusy = true;
    status = L ("Kopiere ", "Copying ") + countText ((int) items.size(), L ("Sound", "sound"), L ("Sounds", "sounds")) + L (" nach ", " to ") + importGenre + u (" …");
    updateHeader();
    repaint();

    Thread::launch ([sp = SafePointer<SamplesPage> (this), items, rootDir = root, genre = importGenre, temp = importTemp]
    {
        StringArray errors;
        const int copied = SampleLibrary::import (rootDir, genre, items, errors);
        if (temp != File())
            temp.deleteRecursively();

        MessageManager::callAsync ([sp, copied, errors, genre]
        {
            if (sp == nullptr)
                return;

            sp->importBusy = false;
            sp->importTemp = File();
            sp->importItems.clear();
            sp->status = countText (copied, L ("Sound", "sound"), L ("Sounds", "sounds")) + u (" in ") + genre + L (" einsortiert ✓", " sorted ✓")
                       + (errors.isEmpty() ? String() : u ("  ·  ") + String (errors.size()) + L (" konnten nicht kopiert werden", " could not be copied"));
            sp->pendingPath = genre;
            sp->view = View::genre;
            sp->rescan();

            Timer::callAfterDelay (6000, [sp]
            {
                if (sp != nullptr) { sp->status.clear(); sp->updateHeader(); sp->repaint(); }
            });
        });
    });
}

void SamplesPage::cancelImport()
{
    if (importBusy)
        return;

    if (importTemp != File())
        importTemp.deleteRecursively();
    importTemp = File();
    importItems.clear();
    show (returnView, returnGenre, returnArea);
}

//==============================================================================
void SamplesPage::play (const File& file)
{
    if (SampleLibrary::isMidi (file))
        return;

    if (! deviceOpen)
    {
        const auto error = deviceManager.initialiseWithDefaultDevices (0, 2);
        if (error.isNotEmpty())
        {
            status = L ("Kein Audio-Ausgang: ", "No audio output: ") + error;
            updateHeader();
            repaint();
            status.clear();
            return;
        }
        player.setSource (&transport);
        deviceManager.addAudioCallback (&player);
        deviceOpen = true;
    }

    transport.stop();
    transport.setSource (nullptr);
    readerSource.reset();

    std::unique_ptr<AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr)
    {
        playing = File();
        repaint();
        return;
    }

    const double rate = reader->sampleRate;
    readerSource = std::make_unique<AudioFormatReaderSource> (reader.release(), true);
    transport.setSource (readerSource.get(), 0, nullptr, rate);
    transport.setPosition (0.0);
    transport.start();
    playing = file;
    startTimer (100);
    body->repaint();
}

void SamplesPage::stopPreview()
{
    transport.stop();
    playing = File();
    stopTimer();
    body->repaint();
    if (view == View::packs)
        body->updatePackCards();
}

void SamplesPage::timerCallback()
{
    if (! transport.isPlaying())
        stopPreview();
    else
        body->repaint();   // gespielter Teil der Wellenform
}

//==============================================================================
void SamplesPage::openPacks()
{
    show (View::packs);
    if (! packsLoading)
        loadPacks();
}

SamplesPage::PackState* SamplesPage::packById (const String& id)
{
    for (auto& p : packs)
        if (p.pack.id == id)
            return &p;
    return nullptr;
}

void SamplesPage::packChanged()
{
    if (view != View::packs)
        return;
    updateHeader();
    resized();
    repaint();
}

void SamplesPage::loadPacks()
{
    packsLoading = true;
    packsError.clear();
    packChanged();

    Thread::launch ([sp = SafePointer<SamplesPage> (this), folder = root]
    {
        std::vector<SoundPacks::Pack> found;
        const auto r = SoundPacks::fetch (found);
        StringArray installed;
        for (auto& p : found)
            installed.add (SoundPacks::installedVersion (folder, p.id));

        MessageManager::callAsync ([sp, r, found, installed]
        {
            if (sp == nullptr)
                return;

            sp->packsLoading = false;
            sp->packsError = r.ok ? String() : r.error;
            if (r.ok)
            {
                std::vector<PackState> next;
                for (size_t i = 0; i < found.size(); ++i)
                {
                    PackState s;
                    if (auto* old = sp->packById (found[i].id))
                        s = *old;   // läuft gerade etwas, bleibt es sichtbar
                    s.pack = found[i];
                    if (s.progress < 0.0f && ! s.removing)
                        s.installed = installed[(int) i];
                    next.push_back (s);
                }
                sp->packs = std::move (next);
            }
            sp->packChanged();
        });
    });
}

void SamplesPage::installPack (const String& id)
{
    auto* p = packById (id);
    if (p == nullptr || p->progress >= 0.0f || p->removing)
        return;

    if (! root.isDirectory())
    {
        if (onNeedRoot)
            onNeedRoot();
        return;
    }

    p->progress = 0.0f;
    p->error.clear();
    p->cancel = std::make_shared<std::atomic<bool>> (false);
    packChanged();

    Thread::launch ([sp = SafePointer<SamplesPage> (this), pack = p->pack, folder = root, cancel = p->cancel]
    {
        int lastPercent = -1;
        const auto id = pack.id;
        const std::function<bool (float)> report = [&lastPercent, &cancel, sp, id] (float done)   // ausgeschrieben: MSVC kommt mit [&] hier nicht zurecht
        {
            if (const int percent = roundToInt (done * 100.0f); percent != lastPercent)
            {
                lastPercent = percent;
                MessageManager::callAsync ([sp, id, done]
                {
                    if (sp == nullptr) return;
                    if (auto* s = sp->packById (id); s != nullptr && s->progress >= 0.0f) { s->progress = done; sp->packChanged(); }
                });
            }
            return ! cancel->load();
        };
        const auto r = SoundPacks::install (folder, pack, report);

        MessageManager::callAsync ([sp, id, folder, r, cancelled = cancel->load()]
        {
            if (sp == nullptr) return;
            if (auto* s = sp->packById (id))
            {
                s->progress = -1.0f;
                s->error = r.ok || cancelled ? String() : r.error;
                if (folder == sp->root)
                    s->installed = SoundPacks::installedVersion (sp->root, id);
            }
            sp->packChanged();
            if (r.ok)
                sp->rescan();
        });
    });
}

void SamplesPage::removePack (const String& id)
{
    auto* p = packById (id);
    if (p == nullptr || p->progress >= 0.0f || p->removing)
        return;

    AlertWindow::showAsync (MessageBoxOptions()
                                .withIconType (MessageBoxIconType::WarningIcon)
                                .withTitle (lang::isGerman() ? u ("„") + p->pack.name + u ("“ entfernen?") : "Remove " + p->pack.name + "?")
                                .withMessage (L ("Die Sounds des Packs kommen in den Papierkorb. Eigene und veränderte Dateien bleiben liegen.\nProjekte, die Sounds daraus benutzen, finden sie danach nicht mehr.",
                                                 "The sounds of this pack go to the recycle bin. Your own and edited files stay.\nProjects that use its sounds will no longer find them."))
                                .withButton (MessageBoxButtonOptions { L ("In den Papierkorb", "Move to recycle bin"), 1 }.setPreferredAction())
                                .withButton (MessageBoxButtonOptions { L ("Abbrechen", "Cancel"), 0 }.setRole (MessageBoxButtonRole::cancel))
                                .withAssociatedComponent (this),
                            [sp = SafePointer<SamplesPage> (this), id] (int result)
    {
        auto* s = sp != nullptr && result == 1 ? sp->packById (id) : nullptr;
        if (s == nullptr || s->progress >= 0.0f || s->removing)
            return;

        sp->stopPreview();
        s->removing = true;
        s->error.clear();
        sp->packChanged();

        Thread::launch ([sp, id, folder = sp->root]
        {
            const auto r = SoundPacks::remove (folder, id);
            MessageManager::callAsync ([sp, id, r]
            {
                if (sp == nullptr) return;
                if (auto* now = sp->packById (id))
                {
                    now->removing = false;
                    now->error = r.ok ? String() : r.error;
                    now->installed = SoundPacks::installedVersion (sp->root, id);
                }
                sp->packChanged();
                sp->rescan();
            });
        });
    });
}

void SamplesPage::togglePackPreview (const String& id)
{
    auto* p = packById (id);
    if (p == nullptr || p->previewLoading)
        return;

    if (p->preview.existsAsFile())
    {
        if (playing == p->preview) stopPreview(); else play (p->preview);
        packChanged();
        return;
    }

    p->previewLoading = true;
    p->error.clear();
    packChanged();
    Thread::launch ([sp = SafePointer<SamplesPage> (this), pack = p->pack]
    {
        File file;
        const auto r = SoundPacks::fetchPreview (pack, file);
        MessageManager::callAsync ([sp, id = pack.id, r, file]
        {
            if (sp == nullptr) return;
            auto* s = sp->packById (id);
            if (s == nullptr) return;
            s->previewLoading = false;
            if (r.ok) s->preview = file; else s->error = r.error;
            if (r.ok && sp->view == View::packs && sp->isShowing())
                sp->play (file);
            sp->packChanged();
        });
    });
}

void SamplesPage::openInstalledPack (const String& id)
{
    if (auto* p = packById (id))
    {
        stopPreview();
        for (int i = 0; i < (int) genres.size(); ++i)
            if (genres[(size_t) i].name.equalsIgnoreCase (p->pack.genre))
            {
                show (View::genre, i);
                return;
            }
    }
}
