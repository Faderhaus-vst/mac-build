#include "HomePage.h"

using namespace juce;
using namespace pb;

namespace
{
    // Rückmeldung 05.12.: mehr Luft - höherer Hero, 40 zwischen Abschnitten, größere Karten, höchstens 3 je Reihe
    constexpr int heroH = 268, sectionGap = M::sectionGap, headerH = 24, headerGap = 20, panelH = 84,
                  newsImageH = 160, newsCardH = 276, newsMinW = 300, newsGap = 24, newsMaxColumns = 8;

    String u (const char* s) { return String::fromUTF8 (s); }
}

//==============================================================================
/** Hero in dunkler Mulde: laufende Reihe aller Produkt-Kacheln (Rand ausgeblendet), Titel, Satz, "Zu GitHub". */
class HomePage::Hero : public Component
{
public:
    explicit Hero (HomePage& o) : owner (o)
    {
        button.setButtonText (L ("Zu GitHub", "Go to GitHub"));
        pb::setIcon (button, ds::Icon::external);
        pb::makeOnDark (button);   // Hero ist in beiden Modi dunkel
        button.onClick = [this] { if (owner.onOpenGitHub) owner.onOpenGitHub(); };
        addAndMakeVisible (button);
    }

    void resized() override
    {
        const int w = pb::idealButtonWidth (button) + 8;
        button.setBounds (Rectangle<int> (w, M::btnH).withCentre ({ getWidth() / 2, 214 }));
    }

    void paint (Graphics& g) override
    {
        const auto& t = T();
        auto r = getLocalBounds().toFloat();
        paint::well (g, r, 12.0f);

        Graphics::ScopedSaveState s (g);
        Path clip;
        clip.addRoundedRectangle (r, 12.0f);
        g.reduceClipRegion (clip);

        // Licht in accent unten
        {
            const auto c = Point<float> (r.getCentreX(), r.getBottom() + r.getHeight() * 0.2f);
            Graphics::ScopedSaveState st (g);
            g.addTransform (AffineTransform::scale (1.0f, (r.getHeight() * 0.7f) / (r.getWidth() * 0.5f), c.x, c.y));
            g.setGradientFill (ColourGradient (t.accent.withAlpha (0.12f), c, t.accent.withAlpha (0.0f), c.translated (r.getWidth() * 0.5f * 0.7f, 0.0f), true));
            g.fillRect (r.expanded (r.getWidth()));
        }

        // Kachelreihe: zentriert, nur so viele, wie mit Rand hineinpassen (ruhiger als eine volle Reihe)
        const auto* entries = owner.data.entries;
        const float size = 52.0f, step = 72.0f, y = 32.0f;
        const int n = entries != nullptr ? jmin ((int) entries->size(), jmax (1, (int) ((r.getWidth() - 96.0f + (step - size)) / step))) : 0;
        if (n > 0)
        {
            float x = r.getCentreX() - ((float) n * step - (step - size)) * 0.5f;
            for (int i = 0; i < n; ++i, x += step)
            {
                const auto& e = (*entries)[(size_t) i];
                const auto cell = Rectangle<float> (x, y, size, size);
                if (cell.getRight() < r.getX() || cell.getX() > r.getRight())
                    continue;
                g.setColour (t.alu.cellFill);
                g.fillRoundedRectangle (cell, 10.0f);
                g.setColour (t.alu.gridStrong);
                g.drawRoundedRectangle (cell.reduced (0.5f), 10.0f, 1.0f);
                if (const auto& gp = pb::productGlyph (e.product.id); ! gp.isEmpty())
                    paint::glyph (g, gp, Rectangle<float> (24.0f, 24.0f).withCentre (cell.getCentre()), e.product.colour, 1.8f);
                else
                {
                    g.setColour (e.product.colour);
                    g.setFont (Font (sans (18.0f, ds::Weight::extraBold)));
                    g.drawText (shortProductName (e.product.name).substring (0, 1),
                                cell, Justification::centred);
                }
            }

        }

        g.setColour (t.alu.readout);
        g.setFont (Font (sans (28.0f, ds::Weight::extraBold)));
        g.drawText (L ("Alle Plugins und Apps auf GitHub", "All plugins and apps on GitHub"), Rectangle<float> (r.getX() + 32.0f, 114.0f, r.getWidth() - 64.0f, 36.0f),
                    Justification::centred, true);

        g.setColour (t.alu.readout.withAlpha (0.78f));
        g.setFont (Font (sans (14.5f)));
        g.drawText (L ("Jedes Plugin und jede App hat ein eigenes Repo – mit Code, Versionen und allen Änderungen.", "Every plugin and app has its own repo – with code, versions and every change."),
                    Rectangle<float> (r.getX() + 32.0f, 158.0f, r.getWidth() - 64.0f, 22.0f), Justification::centred, true);
    }

private:
    HomePage& owner;
    TextButton button;
};

//==============================================================================
/** "Installiert": Satz, Status als Text mit Punkten, rechts die installierten Produkte als Kachelreihe. */
class HomePage::ProductsPanel : public Component
{
public:
    explicit ProductsPanel (HomePage& o) : owner (o) { setMouseCursor (MouseCursor::PointingHandCursor); }

    void paint (Graphics& g) override
    {
        const auto& t = T();
        const auto& d = owner.data;
        auto r = getLocalBounds().toFloat();
        paint::card (g, r, isMouseOver (true));

        int installed = 0, updates = 0;
        std::vector<int> shown;
        if (d.entries != nullptr)
            for (int i = 0; i < (int) d.entries->size(); ++i)
            {
                const auto& e = (*d.entries)[(size_t) i];
                if (e.installed.any()) { ++installed; shown.push_back (i); }
                if (e.hasUpdate()) ++updates;
            }

        auto content = r.reduced (18.0f, 0.0f);

        // rechts: Kachelreihe in einer Mulde
        if (! shown.empty())
        {
            const float step = 31.0f, h = 40.0f;
            const int fit = jmax (1, (int) ((content.getWidth() * 0.42f - 9.0f) / step));
            const int count = jmin ((int) shown.size(), fit);
            const float w = (float) count * step + 9.0f;
            auto strip = content.removeFromRight (w).withSizeKeepingCentre (w, h);
            paint::well (g, strip, 10.0f);
            float x = strip.getX() + 4.5f;
            for (int k = 0; k < count; ++k, x += step)
            {
                const auto& e = (*d.entries)[(size_t) shown[(size_t) k]];
                const auto cell = Rectangle<float> (x, strip.getY(), step, h);
                {
                    Graphics::ScopedSaveState s (g);
                    g.setGradientFill (ColourGradient (e.product.colour.withAlpha (0.13f), cell.getCentre(), e.product.colour.withAlpha (0.0f),
                                                       cell.getCentre().translated (step * 0.6f, 0.0f), true));
                    g.fillEllipse (cell.expanded (4.0f, 0.0f));
                }
                if (const auto& gp = pb::productGlyph (e.product.id); ! gp.isEmpty())
                    paint::glyph (g, gp, Rectangle<float> (18.0f, 18.0f).withCentre (cell.getCentre()), e.product.colour, 1.8f);
            }
            content.removeFromRight (18.0f);
        }

        g.setColour (t.alu.textTitle);
        g.setFont (Font (sans (14.5f, ds::Weight::semiBold)));
        g.drawText (L ("Installiere und aktualisiere deine Plugins und Apps – alles an einem Ort.", "Install and update your plugins and apps – all in one place."),
                    content.withHeight (22.0f).withY (r.getY() + 14.0f), Justification::centredLeft, true);

        // Status als Text: ● 27 installiert ● 3 Updates
        auto status = content.withHeight (20.0f).withY (r.getY() + 40.0f);
        const auto sf = sans (13.0f, ds::Weight::semiBold, true);
        g.setFont (Font (sf));
        const auto item = [&] (Colour dot, const String& text)
        {
            paint::statusDot (g, { status.getX() + 3.0f, status.getCentreY() + 1.0f }, dot);
            status.removeFromLeft (11.0f);
            g.setColour (t.textBody);
            const float w = textWidth (sf, text) + 2.0f;
            g.drawText (text, status.removeFromLeft (w), Justification::centredLeft);
            status.removeFromLeft (12.0f);
        };
        item (t.statusOk, String (installed) + L (" installiert", " installed"));
        if (updates > 0)
            item (t.statusUpd, String (updates) + (updates == 1 ? L (" Update", " update") : L (" Updates", " updates")));
    }

    void mouseEnter (const MouseEvent&) override { repaint(); }
    void mouseExit (const MouseEvent&) override  { repaint(); }
    void mouseUp (const MouseEvent& e) override
    {
        if (e.mouseWasClicked() && owner.onOpenProducts)
            owner.onOpenProducts();
    }

private:
    HomePage& owner;
};

//==============================================================================
/** Neuigkeit: Bild (dunkle Mulde mit Glyph), Titel, Art · Datum · Autor, Text (2 Zeilen). Klick öffnet sie auf GitHub. */
class HomePage::NewsCard : public Component, public SettableTooltipClient
{
public:
    NewsCard (HomePage& o, FeedItem i) : owner (o), item (std::move (i))
    {
        setMouseCursor (MouseCursor::PointingHandCursor);
    }

    void paint (Graphics& g) override
    {
        const auto& t = T();
        auto r = getLocalBounds().toFloat();
        paint::card (g, r, hover);

        auto image = r.removeFromTop ((float) newsImageH).reduced (1.0f, 0.0f).withTrimmedTop (1.0f);
        if (item.productId == "plugin-launcher")
        {
            paint::well (g, image, M::cardRadius - 1.0f, true);
            {
                Graphics::ScopedSaveState s (g);
                g.reduceClipRegion (image.toNearestInt());
                const auto c = Point<float> (image.getCentreX(), image.getBottom());
                g.addTransform (AffineTransform::scale (1.0f, 1.5f, c.x, c.y));
                g.setGradientFill (ColourGradient (t.accent.withAlpha (0.16f), c, t.accent.withAlpha (0.0f), c.translated (image.getWidth() * 0.42f, 0.0f), true));
                g.fillRect (image.expanded (0.0f, image.getHeight()));
            }
            paint::faderhausMark (g, Rectangle<float> (48.0f, 48.0f).withCentre (image.getCentre()), t.alu.readout.withAlpha (0.92f), false);
        }
        else
        {
            const auto shots = paint::shotsFor (owner.data.previews, item.productId);
            paint::productImage (g, image, item.colour, item.productId, item.productName, {}, true, M::cardRadius - 1.0f, 40.0f,
                                 paint::currentShot (shots, item.productId));
            if (shots.both())
                paint::shotDots (g, image, paint::showsDarkShot (shots, item.productId));
        }

        auto body = r.reduced ((float) M::cardPadX + 8.0f, 0.0f).withTrimmedTop (12.0f);
        pb::drawProductName (g, item.title, body.removeFromTop (20.0f), sans (15.0f, ds::Weight::bold), t.alu.textTitle);
        body.removeFromTop (4.0f);

        String meta = item.kind == FeedItem::Kind::release ? String ("Release") : item.kind == FeedItem::Kind::news ? String (L ("Neuigkeit", "News")) : String ("Push");
        meta << String::fromUTF8 (" · ") << feed::relativeDate (item.date).upToFirstOccurrenceOf (",", false, false);
        if (item.author.isNotEmpty())
            meta << String::fromUTF8 (" · ") << item.author;
        g.setColour (t.textMuted);
        g.setFont (Font (sans (12.5f)));
        g.drawText (meta, body.removeFromTop (18.0f), Justification::centredLeft, true);
        body.removeFromTop (8.0f);

        pb::drawWrapped (g, item.text.isEmpty() ? String (L ("Keine Beschreibung.", "No description.")) : item.text.replace ("\n", "  "),
                         sans (13.5f), t.textBody, body, 2, 1.33f);
    }

    void mouseEnter (const MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const MouseEvent&) override  { hover = false; repaint(); }
    void mouseUp (const MouseEvent& e) override
    {
        if (! e.mouseWasClicked())
            return;
        if (const int dot = shotDot (e.position); dot >= 0)
        {
            paint::chooseShot (item.productId, dot == 1);
            repaint();
            return;
        }
        if (owner.onOpenUrl)
            owner.onOpenUrl (item.url);
    }

    void mouseMove (const MouseEvent& e) override
    {
        const int dot = shotDot (e.position);
        setTooltip (dot == 0 ? L ("Hell", "Light") : dot == 1 ? L ("Dunkel", "Dark") : String());
    }

private:
    Rectangle<float> imageArea() const
    {
        return getLocalBounds().toFloat().removeFromTop ((float) newsImageH).reduced (1.0f, 0.0f).withTrimmedTop (1.0f);
    }

    int shotDot (Point<float> p) const
    {
        if (item.productId == "plugin-launcher" || ! paint::shotsFor (owner.data.previews, item.productId).both())
            return -1;
        return paint::shotDotAt (imageArea(), p);
    }

    HomePage& owner;
    FeedItem item;
    bool hover = false;
};

//==============================================================================
HomePage::HomePage()
    : hero (std::make_unique<Hero> (*this)), productsPanel (std::make_unique<ProductsPanel> (*this))
{
    addAndMakeVisible (*hero);
    addAndMakeVisible (*productsPanel);

    for (auto* b : { &productsLink, &newsLink })
    {
        addAndMakeVisible (b);
        pb::makeLink (*b);
        b->setMouseCursor (MouseCursor::PointingHandCursor);
    }

    productsLink.setButtonText (L ("Zu allen Produkten", "Go to all products"));
    pb::setTrailingIcon (productsLink, ds::Icon::chevronRight);
    productsLink.onClick = [this] { if (onOpenProducts) onOpenProducts(); };
    newsLink.setButtonText (L ("Alles auf GitHub", "Everything on GitHub"));
    pb::setTrailingIcon (newsLink, ds::Icon::external);
    newsLink.onClick = [this] { if (onOpenGitHub) onOpenGitHub(); };
}

HomePage::~HomePage() = default;

void HomePage::setData (Data d)
{
    data = std::move (d);
    rebuildCards();
    hero->repaint();
    productsPanel->repaint();
}

void HomePage::rebuildCards()
{
    cards.clear();

    for (int i = 0; i < jmin (maxNews, (int) data.feed.size()); ++i)
        addAndMakeVisible (cards.add (new NewsCard (*this, data.feed[(size_t) i])));

    resized();
    repaint();
}

int HomePage::layout (int width, bool apply)
{
    auto r = Rectangle<int> (0, 0, width, 100000).withTrimmedLeft (M::pagePadX).withTrimmedRight (M::pagePadX).withTrimmedTop (M::pagePadTop);

    const auto h = r.removeFromTop (heroH);
    if (apply) hero->setBounds (h);
    r.removeFromTop (sectionGap + 6);

    const auto header = [&] (TextButton& link, Rectangle<int>& area)
    {
        area = r.removeFromTop (headerH);
        if (apply)
        {
            const int w = pb::idealButtonWidth (link) + 2;
            link.setBounds (area.withTrimmedLeft (area.getWidth() - w).withSizeKeepingCentre (w, 24));
        }
        r.removeFromTop (headerGap);
    };

    header (productsLink, productsHeader);
    const auto p = r.removeFromTop (panelH);
    if (apply) productsPanel->setBounds (p);
    r.removeFromTop (sectionGap + 8);

    header (newsLink, newsHeader);

    const int columns = jlimit (1, newsMaxColumns, (r.getWidth() + newsGap) / (newsMinW + newsGap));
    const int cw = (r.getWidth() - (columns - 1) * newsGap) / columns;

    if (apply)
    {
        skeletons.clear();
        emptyArea = {};
    }

    int shown = cards.size();
    if (shown == 0)
    {
        if (data.loading)
        {
            // Laden: Karten als Platzhalter
            if (apply)
                for (int i = 0; i < columns; ++i)
                    skeletons.push_back ({ r.getX() + i * (cw + newsGap), r.getY(), cw, newsCardH });
            r.removeFromTop (newsCardH);
        }
        else
        {
            const auto e = r.removeFromTop (92);
            if (apply) emptyArea = e;
        }
    }
    else
    {
        const int rows = (shown + columns - 1) / columns;
        if (apply)
            for (int i = 0; i < shown; ++i)
                cards[i]->setBounds (r.getX() + (i % columns) * (cw + newsGap), r.getY() + (i / columns) * (newsCardH + newsGap), cw, newsCardH);
        r.removeFromTop (rows * newsCardH + (rows - 1) * newsGap);
    }

    return r.getY() + M::pagePadBottom;
}

int HomePage::getIdealHeight (int width) const
{
    return const_cast<HomePage*> (this)->layout (width, false);
}

void HomePage::resized()
{
    layout (getWidth(), true);
}

void HomePage::paint (Graphics& g)
{
    const auto& t = T();
    g.setColour (t.alu.textTitle);
    g.setFont (Font (sans (17.0f, ds::Weight::bold)));
    g.drawText (L ("Installiert", "Installed"), productsHeader, Justification::centredLeft);
    g.drawText (L ("Neuigkeiten", "News"), newsHeader, Justification::centredLeft);

    for (auto& s : skeletons)
    {
        paint::card (g, s.toFloat());
        auto r = s.toFloat();
        paint::well (g, r.removeFromTop ((float) newsImageH).reduced (1.0f, 0.0f).withTrimmedTop (1.0f), M::cardRadius - 1.0f, true);
        auto body = r.reduced (22.0f, 14.0f);
        paint::skeleton (g, body.removeFromTop (16.0f).withWidth (body.getWidth() * 0.6f));
        body.removeFromTop (10.0f);
        paint::skeleton (g, body.removeFromTop (12.0f).withWidth (body.getWidth() * 0.4f));
        body.removeFromTop (14.0f);
        paint::skeleton (g, body.removeFromTop (12.0f));
        body.removeFromTop (8.0f);
        paint::skeleton (g, body.removeFromTop (12.0f).withWidth (body.getWidth() * 0.8f));
    }

    if (! emptyArea.isEmpty())
    {
        // Leer: gestrichelte Kachel + Satz
        auto e = emptyArea.toFloat();
        paint::dashed (g, e, M::cardRadius, t.alu.textDisabled);
        g.setColour (t.textMuted);
        g.setFont (Font (sans (13.5f, ds::Weight::semiBold)));
        g.drawText (L ("Noch keine Neuigkeiten – sobald ein Release oder Push kommt, steht er hier.", "No news yet – new releases and pushes will show up here."), e.reduced (20.0f, 0.0f),
                    Justification::centred, true);
    }
}
