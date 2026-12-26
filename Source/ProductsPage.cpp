#include "ProductsPage.h"
#include "Distribution.h"

using namespace juce;
using namespace pb;

namespace
{
    String u (const char* s) { return String::fromUTF8 (s); }

    constexpr int tabsH = M::segTrackH, filterH = M::pillH, chipGap = 12, countH = 32, headerH = 24,
                  productCardH = 307, collectionCardH = 168, updateRowH = 92,
                  controlsGap = 28, titleGap = 20, groupHeaderH = 1 + 18 + 24, productMaxColumns = 12, collectionMaxColumns = 8;   // volle Breite: mehr Spalten   // mehr Luft (05.12.)

    const Image* previewOf (const std::map<String, Image>* previews, const String& id)
    {
        if (previews != nullptr)
            if (auto it = previews->find (id); it != previews->end() && it->second.isValid())
                return &it->second;
        return nullptr;
    }

    bool inLibrary (const std::set<String>& library, const ProductEntry& e)
    {
        return e.installed.any() || library.count (e.product.id) > 0;
    }

    StringArray formatsOf (const Product& p)
    {
        StringArray f;
        if (p.app.isUsed())        f.add ("App");
        if (p.vst3.isUsed())       f.add ("VST3");
        if (p.au.isUsed())         f.add ("AU");
        if (p.standalone.isUsed()) f.add ("Standalone");
        return f;
    }

    String typeOf (const Product& p)
    {
        return p.app.isUsed() ? String ("App") : p.vst3.isUsed() ? String ("Plugin") : String ("Standalone");
    }

    String categoryName (const Catalog::Meta* meta, const Product& p)
    {
        const auto* c = meta != nullptr ? meta->categoryOf (p) : nullptr;
        return c != nullptr ? c->name : p.category;
    }

    /** Versionszeile als Text: "INSTALLIERT 1.0.0 → ● 1.1.0", "NEUESTE 1.0.0", "VERSION –". */
    void drawVersionRow (Graphics& g, Rectangle<float> r, const ProductEntry& e, bool withLabel = true)
    {
        const auto& t = T();
        const auto lf = sans (11.0f, ds::Weight::semiBold, false, 0.08f);
        const auto vf = sans (13.0f, ds::Weight::semiBold, true);

        String label, value;
        if (e.installed.any())        { label = L ("Installiert", "Installed"); value = e.installed.version; }
        else if (e.release.has_value()) { label = L ("Neueste", "Latest");   value = e.release->version; }
        else                          { label = "Version";     value = u ("–"); }

        if (withLabel)
        {
            g.setColour (t.textMuted);
            g.setFont (Font (lf));
            const float lw = textWidth (lf, upper (label)) + 2.0f;
            g.drawText (upper (label), r.removeFromLeft (lw), Justification::centredLeft);
            r.removeFromLeft (8.0f);
        }

        g.setColour (t.textBody);
        g.setFont (Font (vf));
        const float vw = textWidth (vf, value) + 2.0f;
        g.drawText (value, r.removeFromLeft (vw), Justification::centredLeft, true);

        if (e.hasUpdate())
        {
            r.removeFromLeft (8.0f);
            paint::svgIcon (g, icons::arrowRight, r.removeFromLeft (11.0f).withSizeKeepingCentre (11.0f, 11.0f), t.textMuted);
            r.removeFromLeft (9.0f);
            paint::statusDot (g, { r.getX() + 3.0f, r.getCentreY() + 1.0f }, t.statusUpd);
            r.removeFromLeft (11.0f);
            g.setColour (t.textBody);
            g.drawText (e.release->version, r, Justification::centredLeft, true);
        }
    }

    /** Hauptknopf einer Produktkarte je Lage (HANDOFF Abschnitt 6). */
    void configureMainButton (TextButton& b, const ProductEntry& e, bool offerAdd)
    {
        const auto& t = T();
        pb::clearIcon (b);
        b.getProperties().remove (iconColourProperty);
        b.getProperties().remove (dotProperty);
        pb::setProgress (b, -1.0f);
        b.setEnabled (true);

        if (e.busy)
        {
            b.setButtonText (e.progress >= 0.0f ? L ("Installiere … ", "Installing … ") + String (roundToInt (e.progress * 100.0f)) + " %"
                                                : L ("Installiere …", "Installing …"));
            ds::makeSecondary (b);
            pb::setProgress (b, jmax (0.0f, e.progress));
        }
        else if (offerAdd)
        {
            b.setButtonText (L ("Kostenlos hinzufügen", "Add for free"));
            ds::makePrimary (b);
        }
        else if (e.hasUpdate())
        {
            b.setButtonText (L ("Aktualisieren", "Update"));
            ds::makePrimary (b);
        }
        else if (! e.installed.any())
        {
            if (e.release.has_value())      { b.setButtonText (L ("Installieren", "Install")); ds::makePrimary (b); }
            else if (e.otherSystemOnly)     { b.setButtonText (L ("Noch nicht für Linux", "Not on Linux yet")); ds::makeSecondary (b); b.setEnabled (false); }
            else if (e.checking)            { b.setButtonText (L ("Prüfe …", "Checking …")); ds::makeSecondary (b); b.setEnabled (false); }
            else if (e.noAccess)            { b.setButtonText (L ("Nicht verfügbar", "Not available")); pb::makeStatus (b, t.statusErr); }
            else                            { b.setButtonText (L ("Kommt bald", "Coming soon")); ds::makeSecondary (b); b.setEnabled (false); }
        }
        else if (e.installed.launchable != File())
        {
            b.setButtonText (L ("Starten", "Launch"));
            ds::makeSecondary (b);
            pb::setIcon (b, ds::Icon::play);
            pb::setIconColour (b, e.product.colour);
        }
        else
        {
            b.setButtonText (e.release.has_value() ? String (L ("Aktuell", "Up to date")) : String (L ("Installiert", "Installed")));
            pb::makeStatus (b, t.statusOk);
        }
    }

    bool isClickable (const TextButton& b)
    {
        return b.getProperties()[ds::variantProperty].toString() != "status" && ! b.getProperties().contains (progressProperty);
    }
}

//==============================================================================
/** Reiter im Segment: 30 hoch, Radius 6; gewählt ctlBg + Rand + Schatten, Bold. Zähler als Text ("● 3"). */
class ProductsPage::TabButton : public Button
{
public:
    TabButton (const String& text, ds::Icon i) : Button (text), icon (i) { setMouseCursor (MouseCursor::PointingHandCursor); }

    void setSelected (bool b) { selected = b; repaint(); }
    void setCount (int n)     { count = n; repaint(); }

    int getIdealWidth() const
    {
        float w = (float) M::segTabPadX * 2.0f + textWidth (sans (13.5f, ds::Weight::semiBold), getButtonText());
        if (count > 0)
            w += 8.0f + 10.0f + textWidth (sans (12.5f, ds::Weight::semiBold, true), String (count));
        return (int) std::ceil (w);
    }

    void paintButton (Graphics& g, bool over, bool down) override
    {
        const auto& t = T();
        auto r = getLocalBounds().toFloat();

        paint::segmentTab (g, r, selected, over, down);
        auto content = r.reduced ((float) M::segTabPadX, 0.0f);   // ohne Icon (Faderhaus)

        const auto f = sans (13.5f, ds::Weight::semiBold);
        g.setColour (t.fh.textTitle);
        g.setFont (Font (f));
        const float tw = textWidth (f, getButtonText()) + 1.0f;
        g.drawText (getButtonText(), content.removeFromLeft (tw), Justification::centredLeft);

        if (count > 0)
        {
            content.removeFromLeft (9.0f);
            paint::statusDot (g, { content.getX() + 3.0f, content.getCentreY() + 1.0f }, t.statusUpd);
            content.removeFromLeft (10.0f);
            g.setColour (t.textMuted);
            g.setFont (Font (sans (12.5f, ds::Weight::semiBold, true)));
            g.drawText (String (count), content, Justification::centredLeft);
        }

        if (hasKeyboardFocus (false))
            paint::focusRing (g, r, M::segTabRadius);
    }

private:
    ds::Icon icon;
    bool selected = false;
    int count = 0;
};

//==============================================================================
/** Produktkarte: Produktbild in dunkler Mulde, Name, Typ · Kategorie, Versionszeile, Hauptknopf + Mehr. Klick öffnet die Produktseite. */
class ProductsPage::Tile : public Component, public SettableTooltipClient
{
public:
    Tile (ProductsPage& o, int i) : owner (o), index (i)
    {
        setMouseCursor (MouseCursor::PointingHandCursor);
        addAndMakeVisible (action);
        addAndMakeVisible (more);

        const auto& e = entry();
        const bool offerAdd = false;   // seit 2.1.4 gehört alles dazu: der Knopf zeigt nur den Zustand (Installieren, Starten, Update)
        configureMainButton (action, e, offerAdd);
        action.setInterceptsMouseClicks (isClickable (action), false);
        action.onClick = [this, offerAdd]
        {
            if (offerAdd) { if (owner.onAdd) owner.onAdd (index); }
            else if (owner.onPrimary) owner.onPrimary (index);
        };
        more.onClick = [this] { if (owner.onMenu) owner.onMenu (index, &more); };
        more.setEnabled (! e.busy);
    }

    const ProductEntry& entry() const { return (*owner.data.entries)[(size_t) index]; }
    int getIndex() const { return index; }

    void paint (Graphics& g) override
    {
        const auto& t = T();
        const auto& e = entry();
        auto r = getLocalBounds().toFloat();
        paint::card (g, r, hover);

        auto image = r.removeFromTop ((float) M::productImageH).reduced (1.0f, 0.0f).withTrimmedTop (1.0f);
        const auto shots = paint::shotsFor (owner.data.previews, e.product.id);
        paint::productImage (g, image, e.product.colour, e.product.id, e.product.name, formatsOf (e.product), true, M::cardRadius - 1.0f, 46.0f,
                             paint::currentShot (shots, e.product.id));
        if (shots.both())
            paint::shotDots (g, image, paint::showsDarkShot (shots, e.product.id));

        auto body = r.reduced ((float) M::cardPadX, 0.0f).withTrimmedTop ((float) M::cardPadTop);
        pb::drawProductName (g, e.product.name, body.removeFromTop (19.0f), sans (15.0f, ds::Weight::bold), t.alu.textTitle);

        // Typ · Kategorie, oder eine Meldung (Fehler, "bitte neu starten")
        const bool showMessage = e.message.isNotEmpty() && (e.isError || (! e.busy && e.message.contains (L ("neu starten", "restart"))));
        g.setColour (e.isError && showMessage ? t.dangerInk : t.textMuted);
        g.setFont (Font (sans (12.5f)));
        const auto cat = categoryName (owner.data.meta, e.product);
        g.drawText (showMessage ? e.message : typeOf (e.product) + (cat.isNotEmpty() ? String::fromUTF8 (" · ") + cat : String()),
                    body.removeFromTop (16.0f), Justification::centredLeft, true);
        body.removeFromTop (8.0f);

        drawVersionRow (g, body.removeFromTop (18.0f), e);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (M::cardPadX, 0).withTrimmedBottom (M::cardPadBottom);
        auto row = r.removeFromBottom (M::btnH);
        more.setBounds (row.removeFromRight (M::iconBtnSmall).withSizeKeepingCentre (M::iconBtnSmall, M::iconBtnSmall));
        row.removeFromRight (8);
        action.setBounds (row);
    }

    void mouseEnter (const MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const MouseEvent&) override  { hover = isMouseOver (true); repaint(); }
    void mouseUp (const MouseEvent& e) override
    {
        if (! e.mouseWasClicked() || e.eventComponent != this)
            return;
        if (const int dot = shotDot (e.position); dot >= 0)
        {
            paint::chooseShot (entry().product.id, dot == 1);
            owner.repaint();   // andere Karten desselben Produkts mitziehen
            return;
        }
        owner.openProduct (index);
    }

    void mouseMove (const MouseEvent& e) override
    {
        const int dot = shotDot (e.position);
        setTooltip (dot == 0 ? L ("Hell", "Light") : dot == 1 ? L ("Dunkel", "Dark") : String());
    }

private:
    int shotDot (Point<float> p) const
    {
        if (! paint::shotsFor (owner.data.previews, entry().product.id).both())
            return -1;
        auto image = getLocalBounds().toFloat().removeFromTop ((float) M::productImageH).reduced (1.0f, 0.0f).withTrimmedTop (1.0f);
        return paint::shotDotAt (image, p);
    }

    ProductsPage& owner;
    const int index;
    TextButton action;
    IconButton more { L ("Mehr", "More"), ds::Icon::more };
    bool hover = false;
};

//==============================================================================
/** Update als Zeile: Kachel 64, Name, Typ · Kategorie, alt → ● neu, Release · Datum, Hinweistext, Aktualisieren, Versionshinweise. */
class ProductsPage::UpdateRow : public Component
{
public:
    UpdateRow (ProductsPage& o, int i) : owner (o), index (i)
    {
        addAndMakeVisible (action);
        configureMainButton (action, entry(), false);
        action.setInterceptsMouseClicks (isClickable (action), false);
        action.onClick = [this] { if (owner.onPrimary) owner.onPrimary (index); };

        notes.setButtonText (L ("Versionshinweise", "Release notes"));
        pb::makeLink (notes);
        pb::setTrailingIcon (notes, ds::Icon::chevronRight);
        notes.setMouseCursor (MouseCursor::PointingHandCursor);
        notes.onClick = [this] { owner.openProduct (index); };
        addAndMakeVisible (notes);
    }

    const ProductEntry& entry() const { return (*owner.data.entries)[(size_t) index]; }

    void resized() override
    {
        auto r = getLocalBounds().reduced (26, 0);
        const int w = jmax (166, pb::idealButtonWidth (action) + 16);
        action.setBounds (r.getRight() - w, 18, w, M::btnH);
        const int lw = pb::idealButtonWidth (notes) + 4;
        notes.setBounds (r.getRight() - lw, 56, lw, 24);
    }

    void paint (Graphics& g) override
    {
        const auto& t = T();
        const auto& e = entry();
        auto r = getLocalBounds().toFloat();
        paint::card (g, r);

        auto content = r.reduced (16.0f, 0.0f);
        paint::tile (g, content.removeFromLeft (64.0f).withSizeKeepingCentre (64.0f, 64.0f), 12.0f, e.product.colour, e.product.id, e.product.name, 0.45f);
        content.removeFromLeft (16.0f);
        content.setRight ((float) jmin (action.getX(), notes.getX()) - 16.0f);

        // Name + Typ · Kategorie
        auto line1 = content.withY (r.getY() + 14.0f).withHeight (22.0f);
        const auto nf = sans (15.5f, ds::Weight::bold);
        const float nw = jmin (line1.getWidth(), textWidth (nf, e.product.name) + 2.0f);
        pb::drawProductName (g, e.product.name, line1.removeFromLeft (nw), nf, t.alu.textTitle);
        line1.removeFromLeft (10.0f);
        const auto cat = categoryName (owner.data.meta, e.product);
        g.setColour (t.textMuted);
        g.setFont (Font (sans (12.5f)));
        g.drawText (typeOf (e.product) + (cat.isNotEmpty() ? String::fromUTF8 (" · ") + cat : String()), line1, Justification::centredLeft, true);

        // alt -> ● neu, Release · Datum
        auto line2 = content.withY (r.getY() + 38.0f).withHeight (20.0f);
        const auto vf = sans (13.0f, ds::Weight::semiBold, true);
        String versions = e.installed.version + "  ->  " + e.release->version;
        const float vw = textWidth (vf, e.installed.version) + 8.0f + 11.0f + 9.0f + 11.0f + textWidth (vf, e.release->version) + 4.0f;
        drawVersionRow (g, line2.removeFromLeft (vw), e, false);
        line2.removeFromLeft (14.0f);
        g.setColour (t.textMuted);
        g.setFont (Font (sans (12.5f)));
        g.drawText (String ("Release") + String::fromUTF8 (" · ") + feed::relativeDate (e.release->publishedAt).upToFirstOccurrenceOf (",", false, false),
                    line2, Justification::centredLeft, true);

        // erste Zeile der Versionshinweise
        auto firstLine = feed::plainText (e.release->localNotes()).upToFirstOccurrenceOf ("\n", false, false).trim();
        if (firstLine.startsWith (String::fromUTF8 ("\xe2\x80\xa2"))) firstLine = firstLine.substring (1).trim();
        g.setColour (t.textBody);
        g.setFont (Font (sans (13.5f)));
        g.drawText (e.message.isNotEmpty() && e.isError ? e.message : firstLine,
                    content.withY (r.getY() + 60.0f).withHeight (20.0f), Justification::centredLeft, true);
    }

private:
    ProductsPage& owner;
    const int index;
    TextButton action, notes;
};

//==============================================================================
/** Collection-Chip: 28 hoch, Pille; aus ohne Fläche (Rand), an selBg + selBorder + Bold; Zähler als Text. */
class ProductsPage::Chip : public Button
{
public:
    Chip (const String& text, String id, int n) : Button (text), collectionId (std::move (id)), count (n)
    {
        setMouseCursor (MouseCursor::PointingHandCursor);
    }

    const String collectionId;

    void setSelected (bool b) { selected = b; repaint(); }

    int getIdealWidth() const
    {
        float w = (float) M::chipPadX * 2.0f + textWidth (sans (13.0f, ds::Weight::medium), getButtonText());
        if (count > 0)
            w += 8.0f + textWidth (sans (11.5f, ds::Weight::semiBold, true), String (count));
        return (int) std::ceil (w) + 2;
    }

    void paintButton (Graphics& g, bool over, bool down) override
    {
        const auto& t = T();
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        const float rad = r.getHeight() * 0.5f;

        // Collection-Chip (Handoff 3.5): Pille 28, aus = fill, gewählt = primary mit Schrift onPrimary
        paint::ctl (g, r, rad, down ? paint::State::pressed : over ? paint::State::hover : paint::State::normal, selected);

        const auto f = sans (13.0f, ds::Weight::medium);
        auto content = r.reduced ((float) M::chipPadX, 0.0f);
        g.setColour (selected ? t.onPrimary : t.fh.textTitle);
        g.setFont (Font (f));
        const float tw = textWidth (f, getButtonText()) + 1.0f;
        g.drawText (getButtonText(), content.removeFromLeft (tw), Justification::centredLeft);
        if (count > 0)
        {
            content.removeFromLeft (8.0f);
            g.setColour (selected ? t.onPrimary.withAlpha (0.7f) : t.fh.textLabel);
            g.setFont (Font (sans (11.5f, ds::Weight::semiBold, true)));
            g.drawText (String (count), content, Justification::centredLeft);
        }

        if (hasKeyboardFocus (false))
            paint::focusRing (g, r, rad);
    }

private:
    bool selected = false;
    int count = 0;
};

//==============================================================================
/** Collection-Karte: Collage 96 (2 × 2 Kacheln), Name, Anzahl bzw. "x von y installiert" + Meter, Beschreibung, Knopf. */
class ProductsPage::CollectionCard : public Component
{
public:
    CollectionCard (ProductsPage& o, const Collection& c) : collection (c), owner (o)
    {
        addAndMakeVisible (action);
        pb::makeSmall (action);
        setMouseCursor (MouseCursor::PointingHandCursor);
        setTitle (collection.name);

        const auto s = stats();
        if (s.total == 0 || (s.installed == 0 && s.missingInstallable == 0 && s.busy == 0))   // leer oder nur "Kommt bald"
        {
            action.setButtonText (L ("Bald verfügbar", "Available soon"));
            ds::makeSecondary (action);
            action.setEnabled (false);
        }
        else if (s.busy > 0)
        {
            action.setButtonText (L ("Installiere … ", "Installing … ") + String (roundToInt (jmax (0.0f, s.progress) * 100.0f)) + " %");
            pb::setProgress (action, jmax (0.0f, s.progress));
            action.setInterceptsMouseClicks (false, false);
        }
        else if (s.missingInstallable == 0)
        {
            action.setButtonText (L ("Installiert", "Installed"));
            pb::makeStatus (action, T().statusOk);
            action.onClick = [this] { owner.setCollectionFilter (collection.id); };   // nichts zu tun -> zeigt ihre Plugins
        }
        else
        {
            action.setButtonText (s.installed > 0 ? L ("Fehlende installieren", "Install missing") : L ("Alle installieren", "Install all"));
            ds::makePrimary (action);
            action.onClick = [this] { if (owner.onAddCollection) owner.onAddCollection (collection.id); };
        }
    }

    const Collection collection;

    struct Stats { int total = 0, installed = 0, inLibrary = 0, busy = 0, missingInstallable = 0; float progress = -1.0f; };

    Stats stats() const
    {
        Stats s;
        float sum = 0.0f;

        if (owner.data.entries != nullptr)
            for (auto& e : *owner.data.entries)
                if (e.product.collections.contains (collection.id))
                {
                    ++s.total;
                    if (e.installed.any()) ++s.installed;
                    if (inLibrary (owner.data.library, e)) ++s.inLibrary;
                    if (! e.installed.any() && e.release.has_value()) ++s.missingInstallable;
                    if (e.busy)
                    {
                        ++s.busy;
                        sum += jmax (0.0f, e.progress);
                    }
                }

        // Alle wartenden Installationen sind "busy" (die Warteschlange setzt das sofort) -> Mittelwert = Gesamtfortschritt
        if (s.busy > 0)
            s.progress = sum / (float) s.busy;
        return s;
    }

    void paint (Graphics& g) override
    {
        const auto& t = T();
        const auto s = stats();
        const bool selected = owner.collectionFilter == collection.id;
        auto r = getLocalBounds().toFloat();

        paint::card (g, r, hover);
        if (selected)
        {
            g.setColour (t.selBorder);
            g.drawRoundedRectangle (r.reduced (1.0f), M::cardRadius, 1.5f);
        }

        auto content = r.reduced (12.0f);
        drawCollage (g, content.removeFromLeft ((float) M::collageSize).withHeight ((float) M::collageSize));
        content.removeFromLeft (14.0f);

        g.setColour (t.alu.textTitle);
        g.setFont (Font (sans (15.0f, ds::Weight::bold)));
        g.drawText (collection.name, content.removeFromTop (20.0f), Justification::centredLeft, true);
        content.removeFromTop (4.0f);

        String line;
        if (s.busy > 0)                     line = L ("Installiere ", "Installing ") + String (s.busy) + (s.busy == 1 ? " Plugin" : " Plugins") + u (" …");
        else if (s.total == 0)              line = L ("Noch keine Plugins", "No plugins yet");
        else if (s.installed > 0 && s.installed < s.total)
                                            line = String (s.installed) + L (" von ", " of ") + String (s.total) + L (" installiert", " installed");
        else                                line = String (s.total) + (s.total == 1 ? " Plugin" : " Plugins");

        g.setColour (t.textMuted);
        g.setFont (Font (sans (12.5f)));
        g.drawText (line, content.removeFromTop (18.0f), Justification::centredLeft, true);
        content.removeFromTop (4.0f);

        // Meter: Anteil installiert bzw. laufende Installation
        if (s.busy > 0 || (s.total > 0 && s.installed > 0 && s.installed < s.total))
        {
            const float f = s.busy > 0 ? jmax (0.03f, s.progress) : (float) s.installed / (float) s.total;
            paint::meter (g, content.removeFromTop ((float) M::meterH).withTrimmedTop (0.0f), f,
                          s.busy == 0 && s.installed == s.total ? t.statusOk : t.accent);
            content.removeFromTop (5.0f);
        }

        content.removeFromBottom ((float) M::btnSmallH + 6.0f);
        pb::drawWrapped (g, collection.description, sans (12.5f), t.textBody, content, 2, 1.35f);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        r.removeFromLeft (M::collageSize + 14);
        const int w = pb::idealButtonWidth (action) + 6;
        action.setBounds (r.removeFromBottom (M::btnSmallH).removeFromLeft (jmin (r.getWidth(), w)));
    }

    void mouseEnter (const MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const MouseEvent&) override  { hover = isMouseOver (true); repaint(); }

    void mouseUp (const MouseEvent& e) override
    {
        if (e.mouseWasClicked() && e.eventComponent == this)
            owner.setCollectionFilter (owner.collectionFilter == collection.id ? String() : collection.id);
    }

private:
    /** 2 × 2 Kacheln der ersten Plugins; ohne Plugins eine Mulde mit Platzhalter-Icon. */
    void drawCollage (Graphics& g, Rectangle<float> area) const
    {
        const auto& t = T();
        std::vector<const ProductEntry*> items;
        if (owner.data.entries != nullptr)
            for (auto& e : *owner.data.entries)
                if (e.product.collections.contains (collection.id) && items.size() < 4)
                    items.push_back (&e);

        if (items.empty())
        {
            paint::well (g, area, 10.0f);
            paint::icon (g, ds::Icon::layers, area.withSizeKeepingCentre (26.0f, 26.0f), t.placeholderOnWell);
            return;
        }

        const float gap = (float) M::collageGap, cell = (area.getWidth() - gap) * 0.5f;
        for (size_t i = 0; i < 4; ++i)
        {
            const auto tile = Rectangle<float> (area.getX() + (float) (i % 2) * (cell + gap), area.getY() + (float) (i / 2) * (cell + gap), cell, cell);
            if (i < items.size())
                paint::tile (g, tile, M::collageTileRadius, items[i]->product.colour, items[i]->product.id, items[i]->product.name, 20.0f / cell);
            else
                paint::well (g, tile, M::collageTileRadius);
        }
    }

    ProductsPage& owner;
    TextButton action;
    bool hover = false;
};

//==============================================================================
/** Meine Produkte: Karte "N Plugins sind noch nicht in Meine Produkte" mit Kacheln und "Kostenlos hinzufügen". */
class ProductsPage::LibraryBanner : public Component
{
public:
    explicit LibraryBanner (ProductsPage& o) : owner (o)
    {
        button.setButtonText (L ("Kostenlos hinzufügen", "Add for free"));
        ds::makePrimary (button);
        button.onClick = [this]
        {
            if (owner.onAdd)
                for (auto i : missing())
                    owner.onAdd (i);
        };
        addAndMakeVisible (button);
    }

    std::vector<int> missing() const
    {
        std::vector<int> v;
        if (owner.data.entries != nullptr)
            for (int i = 0; i < (int) owner.data.entries->size(); ++i)
                if (! inLibrary (owner.data.library, (*owner.data.entries)[(size_t) i]))
                    v.push_back (i);
        return v;
    }

    void resized() override
    {
        const int w = pb::idealButtonWidth (button) + 10;
        button.setBounds (getWidth() - 26 - w, (getHeight() - M::btnH) / 2, w, M::btnH);
    }

    void paint (Graphics& g) override
    {
        const auto& t = T();
        auto r = getLocalBounds().toFloat();
        paint::card (g, r);

        const auto list = missing();
        auto content = r.reduced (16.0f, 0.0f);
        const int shown = jmin (4, (int) list.size());
        for (int k = 0; k < shown; ++k)
        {
            const auto& e = (*owner.data.entries)[(size_t) list[(size_t) k]];
            paint::tile (g, content.removeFromLeft (40.0f).withSizeKeepingCentre (40.0f, 40.0f), 9.0f, e.product.colour, e.product.id, e.product.name, 0.48f);
            content.removeFromLeft (6.0f);
        }
        content.removeFromLeft (10.0f);
        content.setRight ((float) button.getX() - 20.0f);

        const int n = (int) list.size();
        g.setColour (t.alu.textTitle);
        g.setFont (Font (sans (15.5f, ds::Weight::bold)));
        g.drawText (String (n) + (n == 1 ? L (" Plugin ist noch nicht in Meine Produkte", " plugin is not in My Products yet") : L (" Plugins sind noch nicht in Meine Produkte", " plugins are not in My Products yet")),
                    content.withY (r.getY() + 14.0f).withHeight (22.0f), Justification::centredLeft, true);

        StringArray names;
        for (auto i : list)
            names.add (shortProductName ((*owner.data.entries)[(size_t) i].product.name));
        String text = names.size() > 1 ? names.joinIntoString (", ", 0, names.size() - 1) + L (" und ", " and ") + names[names.size() - 1] : names[0];
        text << L (" – kostenlos, wie alles hier.", " – free, like everything here.");
        g.setColour (t.textMuted);
        g.setFont (Font (sans (13.5f)));
        g.drawText (text, content.withY (r.getY() + 38.0f).withHeight (20.0f), Justification::centredLeft, true);
    }

private:
    ProductsPage& owner;
    TextButton button;
};

//==============================================================================
/** Produktseite: Zurück, großes Produktbild, Typ · Kategorie, Titel, Version, Aktionen + Mehr, Beschreibung,
    Formate / Collection / Kategorie, Karte mit Versionshinweisen. */
class ProductsPage::Detail : public Component, public SettableTooltipClient
{
public:
    explicit Detail (ProductsPage& o) : owner (o)
    {
        back.setButtonText (L ("Alle Produkte", "All Products"));
        pb::makeLink (back);
        pb::setIcon (back, ds::Icon::chevronLeft);
        back.setMouseCursor (MouseCursor::PointingHandCursor);
        back.onClick = [this] { owner.openProduct (-1); };

        action.onClick = [this] { if (owner.onPrimary) owner.onPrimary (index); };
        folder.setButtonText (L ("Ordner öffnen", "Open folder"));
        pb::setIcon (folder, ds::Icon::folder);
        folder.onClick = [this] { if (owner.onOpenFolder) owner.onOpenFolder (index); };
        more.setDrawBackground (true);
        more.onClick = [this] { openMenu(); };

        changelog.setButtonText (L ("Alle Änderungen", "Full Changelog"));
        pb::makeLink (changelog);
        pb::setTrailingIcon (changelog, ds::Icon::external);
        changelog.setMouseCursor (MouseCursor::PointingHandCursor);
        changelog.onClick = [this] { if (owner.onOpenUrl && entry().release.has_value()) owner.onOpenUrl (entry().release->htmlUrl); };

        for (auto* c : std::initializer_list<Component*> { &back, &action, &folder, &more, &changelog })
            addAndMakeVisible (c);
    }

    void setIndex (int i)
    {
        index = i;
        const auto& e = entry();
        const bool offerAdd = false;   // Produktseite: immer der Zustand des Produkts
        configureMainButton (action, e, offerAdd);
        action.setInterceptsMouseClicks (isClickable (action), false);
        folder.setVisible (e.installed.any());
        more.setEnabled (! e.busy);
        changelog.setVisible (e.release.has_value());
        resized();
        repaint();
    }

    void openMenu() { if (owner.onMenu) owner.onMenu (index, &more); }

    const ProductEntry& entry() const { return (*owner.data.entries)[(size_t) index]; }

    static constexpr int colGap = 24;
    /** Produktbild 440 × 260 bei 1280 Breite, schmaler Fenster: kleiner (45 % der Breite). */
    static int imageWFor (int width) { return juce::jmin (640, (width - 2 * M::pagePadX - colGap) * 45 / 100); }
    static int imageHFor (int width) { return imageWFor (width) * 260 / 440; }

    int getIdealHeight (int width) const
    {
        return notesTopFor (width) + notesHeight (width - 2 * M::pagePadX) + M::pagePadBottom;
    }

    /** Oberkante der Versionshinweise: unter dem Bild oder unter der rechten Spalte, was tiefer liegt. */
    int notesTopFor (int width) const
    {
        const int top = M::pagePadTop + 36;
        const auto& e = entry();
        const float colW = (float) (width - M::pagePadX * 2 - imageWFor (width) - colGap);
        const auto body = e.message.isNotEmpty() && (e.isError || e.busy) ? e.message : e.product.description;
        const float column = 2.0f + 18.0f + 4.0f + 36.0f + 10.0f + 20.0f + 14.0f + (float) M::btnH + 16.0f
                           + pb::wrappedHeight (body, pb::sans (14.5f), colW, 3, 1.45f) + 18.0f + 40.0f;
        return top + jmax (imageHFor (width), (int) std::ceil (column)) + M::sectionGap;
    }

    void resized() override
    {
        back.setBounds (M::pagePadX - 2, M::pagePadTop - 2, pb::idealButtonWidth (back) + 6, 26);
        const int imageW = imageWFor (getWidth()), imageH = imageHFor (getWidth());
        const int x = M::pagePadX + imageW + colGap;
        int bx = x;
        const int y = M::pagePadTop + 36 + 108 - M::btnH / 2 + 8;
        const int aw = jmax (getWidth() >= 1000 ? 170 : 130, pb::idealButtonWidth (action) + 16);
        action.setBounds (bx, y, aw, M::btnH);
        bx += aw + 10;
        if (folder.isVisible())
        {
            const int fw = pb::idealButtonWidth (folder) + 12;
            folder.setBounds (bx, y, fw, M::btnH);
            bx += fw + 10;
        }
        more.setBounds (bx, y - 1, M::iconBtn, M::iconBtn);

        const int notesTop = notesTopFor (getWidth());
        juce::ignoreUnused (imageH);
        const int lw = pb::idealButtonWidth (changelog) + 22;
        changelog.setBounds (getWidth() - M::pagePadX - 26 - lw + 22, notesTop + 18, lw, 26);
    }

    int notesHeight (int width) const
    {
        const auto& e = entry();
        const auto text = e.release.has_value() ? feed::plainText (e.release->localNotes()) : e.otherSystemOnly ? L ("Für Linux noch nicht veröffentlicht.", "Not published for Linux yet.") : L ("Noch kein Release veröffentlicht.", "No release published yet.");
        float h = 0;
        for (auto& line : StringArray::fromLines (text))
            h += pb::wrappedHeight (line.isEmpty() ? String (" ") : line, sans (14.5f), (float) width - 2.0f * 28.0f - 28.0f, 0, 1.45f) + 6.0f;
        return 62 + 18 + (int) h + 18;
    }

    void paint (Graphics& g) override
    {
        const auto& t = T();
        const auto& e = entry();
        const int top = M::pagePadTop + 36;

        const int imageW = imageWFor (getWidth()), imageH = imageHFor (getWidth());
        const auto image = Rectangle<float> ((float) M::pagePadX, (float) top, (float) imageW, (float) imageH);
        const auto shots = paint::shotsFor (owner.data.previews, e.product.id);
        paint::productImage (g, image, e.product.colour, e.product.id, e.product.name, formatsOf (e.product), false, 12.0f, 80.0f,
                             paint::currentShot (shots, e.product.id));
        if (shots.both())
            paint::shotDots (g, image, paint::showsDarkShot (shots, e.product.id));

        auto col = Rectangle<float> ((float) (M::pagePadX + imageW + colGap), (float) top + 2.0f,
                                     (float) getWidth() - (float) (M::pagePadX * 2 + imageW + colGap), 1000.0f);

        const auto cat = categoryName (owner.data.meta, e.product);
        g.setColour (t.textMuted);
        g.setFont (Font (sans (12.5f)));
        g.drawText (typeOf (e.product) + (cat.isNotEmpty() ? String::fromUTF8 (" · ") + cat : String()), col.removeFromTop (18.0f),
                    Justification::centredLeft, true);
        col.removeFromTop (4.0f);
        pb::drawProductName (g, e.product.name, col.removeFromTop (36.0f), sans (26.0f, ds::Weight::extraBold, false, -0.005f), t.alu.textTitle);
        col.removeFromTop (10.0f);

        auto vrow = col.removeFromTop (20.0f);
        const auto lf = sans (11.0f, ds::Weight::semiBold, false, 0.08f), vf = sans (13.0f, ds::Weight::semiBold, true);
        String label = e.installed.any() ? L ("Installiert", "Installed") : e.release.has_value() ? L ("Neueste", "Latest") : "Version";
        float vw = textWidth (lf, upper (label)) + 10.0f + textWidth (vf, e.installed.any() ? e.installed.version : e.release.has_value() ? e.release->version : u ("–")) + 4.0f;
        if (e.hasUpdate()) vw += 8.0f + 11.0f + 9.0f + 11.0f + textWidth (vf, e.release->version) + 2.0f;
        drawVersionRow (g, vrow.removeFromLeft (vw), e);
        vrow.removeFromLeft (12.0f);
        g.setColour (t.textMuted);
        g.setFont (Font (sans (13.5f)));
        g.drawText (e.hasUpdate() ? L ("Update verfügbar", "Update available") : e.installed.any() && e.release.has_value() ? String (L ("Aktuell", "Up to date")) : String(),
                    vrow, Justification::centredLeft, true);

        col.removeFromTop (14.0f + (float) M::btnH + 16.0f);

        // Meldung (Fehler, Installation) oder Beschreibung
        const auto body = e.message.isNotEmpty() && (e.isError || e.busy) ? e.message : e.product.description;
        col.removeFromTop (pb::drawWrapped (g, body, sans (14.5f), e.isError ? t.dangerInk : t.textBody, col, 3, 1.45f) + 18.0f);

        // Formate · Collection · Kategorie
        StringArray collections;
        if (owner.data.meta != nullptr)
            for (auto& c : owner.data.meta->collections)
                if (e.product.collections.contains (c.id))
                    collections.add (c.name);

        const std::pair<String, String> facts[] = { { L ("Formate", "Formats"), upper (formatsOf (e.product).joinIntoString ("  ")) },
                                                    { "Collection", collections.joinIntoString (", ") },
                                                    { L ("Kategorie", "Category"), cat } };
        float x = col.getX();
        for (auto& [k, v] : facts)
        {
            if (v.isEmpty()) continue;
            const float w = jmax (110.0f, jmax (textWidth (lf, upper (k)), textWidth (sans (13.0f, ds::Weight::bold), v)) + 34.0f);
            if (x + w > col.getRight() + 34.0f) break;
            g.setColour (t.textMuted);
            g.setFont (Font (lf));
            g.drawText (upper (k), Rectangle<float> (x, col.getY(), w, 16.0f), Justification::centredLeft, true);
            g.setColour (t.textBody);
            g.setFont (Font (k == L ("Formate", "Formats") ? sans (11.5f, ds::Weight::bold, false, 0.07f) : sans (13.0f, ds::Weight::semiBold)));
            g.drawText (v, Rectangle<float> (x, col.getY() + 20.0f, w - 20.0f, 20.0f), Justification::centredLeft, true);
            x += w;
        }

        // Versionshinweise
        const int notesTop = notesTopFor (getWidth());
        auto card = Rectangle<float> ((float) M::pagePadX, (float) notesTop, (float) (getWidth() - 2 * M::pagePadX), (float) notesHeight (getWidth() - 2 * M::pagePadX));
        paint::card (g, card);
        auto head = card.reduced (28.0f, 0.0f).withTrimmedTop (18.0f).withHeight (26.0f);
        const auto hf = sans (17.0f, ds::Weight::bold);
        g.setColour (t.alu.textTitle);
        g.setFont (Font (hf));
        const float hw = textWidth (hf, L ("Versionshinweise", "Release notes")) + 2.0f;
        g.drawText (L ("Versionshinweise", "Release notes"), head.removeFromLeft (hw), Justification::centredLeft);
        if (e.release.has_value())
        {
            head.removeFromLeft (10.0f);
            g.setColour (t.textBody);
            g.setFont (Font (vf));
            const float rw = textWidth (vf, e.release->version) + 2.0f;
            g.drawText (e.release->version, head.removeFromLeft (rw), Justification::centredLeft);
            head.removeFromLeft (10.0f);
            g.setColour (t.textMuted);
            g.setFont (Font (sans (12.5f)));
            g.drawText ("Release" + String::fromUTF8 (" · ") + feed::relativeDate (e.release->publishedAt).upToFirstOccurrenceOf (",", false, false),
                        head.withTrimmedRight ((float) changelog.getWidth() + 10.0f), Justification::centredLeft, true);
        }
        paint::hair (g, card.getX() + 28.0f, card.getRight() - 28.0f, card.getY() + 62.0f);

        auto list = card.reduced (28.0f, 0.0f).withTrimmedTop (62.0f + 18.0f);
        const auto text = e.release.has_value() ? feed::plainText (e.release->localNotes()) : e.otherSystemOnly ? L ("Für Linux noch nicht veröffentlicht.", "Not published for Linux yet.") : L ("Noch kein Release veröffentlicht.", "No release published yet.");
        for (auto line : StringArray::fromLines (text))
        {
            const bool bullet = line.startsWith (String::fromUTF8 ("\xe2\x80\xa2"));
            if (bullet) line = line.substring (1).trim();
            auto row = list.withTrimmedLeft (bullet ? 28.0f : 0.0f);
            if (bullet)
            {
                g.setColour (t.textBody);
                g.fillEllipse (Rectangle<float> (5.0f, 5.0f).withCentre ({ list.getX() + 8.0f, list.getY() + 11.0f }));
            }
            const float h = pb::drawWrapped (g, line, sans (14.5f), t.textBody, row, 0, 1.45f);
            list.removeFromTop (h + 6.0f);
        }
    }

    void mouseUp (const MouseEvent& e) override
    {
        if (const int dot = shotDot (e.position); dot >= 0 && e.mouseWasClicked())
        {
            paint::chooseShot (entry().product.id, dot == 1);
            repaint();
        }
    }

    void mouseMove (const MouseEvent& e) override
    {
        const int dot = shotDot (e.position);
        setTooltip (dot == 0 ? L ("Hell", "Light") : dot == 1 ? L ("Dunkel", "Dark") : String());
        setMouseCursor (dot >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
    }

private:
    int shotDot (Point<float> p) const
    {
        if (! paint::shotsFor (owner.data.previews, entry().product.id).both())
            return -1;
        const int imageW = imageWFor (getWidth()), imageH = imageHFor (getWidth());
        return paint::shotDotAt (Rectangle<float> ((float) M::pagePadX, (float) (M::pagePadTop + 36), (float) imageW, (float) imageH), p);
    }

    ProductsPage& owner;
    int index = 0;
    TextButton back, action, folder, changelog;
    IconButton more { L ("Mehr", "More"), ds::Icon::more };
};

//==============================================================================
ProductsPage::ProductsPage()
    : allTab (std::make_unique<TabButton> (L ("Alle Produkte", "All products"), ds::Icon::grid)),
      collectionsTab (std::make_unique<TabButton> ("Collections", ds::Icon::layers)),
      updatesTab (std::make_unique<TabButton> ("Updates", ds::Icon::refresh)),
      libraryBanner (std::make_unique<LibraryBanner> (*this)),
      detail (std::make_unique<Detail> (*this))
{
    // Seit 2.1.4: "Alle Produkte" (nach Kategorie gruppiert), "Collections" und "Updates"; "Meine Produkte" gibt es nicht mehr
    for (auto [t, target] : { std::pair<TabButton*, Tab> { allTab.get(), Tab::all }, { collectionsTab.get(), Tab::collections },
                              { updatesTab.get(), Tab::updates } })
    {
        addAndMakeVisible (t);
        t->onClick = [this, target = target] { setTab (target); };
    }

    for (auto* f : { &typeFilter, &categoryFilter, &statusFilter })
    {
        addAndMakeVisible (f);
        f->onChanged = [this] { rebuild(); };
    }

    addAndMakeVisible (refreshButton);
    refreshButton.setIconSize (16.0f);
    refreshButton.onClick = [this] { if (onRefresh) onRefresh(); };

    addAndMakeVisible (bulkButton);
    bulkButton.onClick = [this]
    {
        if (onUpdateAll) onUpdateAll();
    };

    addChildComponent (retryButton);
    retryButton.onClick = [this] { if (onRefresh) onRefresh(); };

    addChildComponent (*libraryBanner);
    addChildComponent (*detail);

    setTab (Tab::all);
}

ProductsPage::~ProductsPage() = default;

bool ProductsPage::hasCollections() const
{
    return data.meta != nullptr && ! data.meta->collections.empty();
}

bool ProductsPage::showsCollections() const
{
    return hasCollections() && tab == Tab::collections && openCollection() == nullptr;
}

const Collection* ProductsPage::openCollection() const
{
    if (tab != Tab::collections || collectionFilter.isEmpty() || data.meta == nullptr)
        return nullptr;
    for (auto& c : data.meta->collections)
        if (c.id == collectionFilter)
            return &c;
    return nullptr;
}

void ProductsPage::setData (Data d)
{
    data = std::move (d);

    // Kategorien: feste Reihenfolge aus dem Katalog, danach was Produkte sonst noch angeben
    StringArray categories { L ("Alle Kategorien", "All categories") };
    if (data.meta != nullptr)
        for (auto& c : data.meta->categories)
            categories.add (c.name);
    if (data.entries != nullptr)
        for (auto& e : *data.entries)
            if (e.product.category.isNotEmpty())
                categories.addIfNotAlreadyThere (categoryName (data.meta, e.product));
    categoryFilter.setOptions (categories);

    // Gewählte Collection gibt es nicht mehr -> Filter aus (erst prüfen, wenn der Katalog Collections kennt)
    if (collectionFilter.isNotEmpty() && hasCollections())
    {
        bool known = false;
        if (data.meta != nullptr)
            for (auto& c : data.meta->collections)
                known = known || c.id == collectionFilter;
        if (! known)
            collectionFilter = {};
    }

    if (data.entries == nullptr || ! isPositiveAndBelow (detailIndex, (int) data.entries->size()))
        detailIndex = -1;

    rebuildChips();
    rebuild();
}

void ProductsPage::rebuildChips()
{
    StringArray wanted { "" };
    if (data.meta != nullptr && data.entries != nullptr)
        for (auto& c : data.meta->collections)
            wanted.add (c.id + ":" + String (std::count_if (data.entries->begin(), data.entries->end(),
                                                            [&c] (const ProductEntry& e) { return e.product.collections.contains (c.id); })));

    StringArray existing;
    for (auto* c : chips)
        existing.add (c->getName());

    if (existing != wanted)
    {
        chips.clear();
        if (hasCollections())
        {
            for (int i = 0; i < wanted.size(); ++i)
            {
                const auto id = wanted[i].upToFirstOccurrenceOf (":", false, false);
                const int n = wanted[i].fromFirstOccurrenceOf (":", false, false).getIntValue();
                const auto name = i == 0 ? String (L ("Alle Collections", "All collections")) : data.meta->collections[(size_t) i - 1].name;
                auto* chip = chips.add (new Chip (name, id, n));
                chip->setName (wanted[i]);
                chip->onClick = [this, id] { setCollectionFilter (id); };
                addAndMakeVisible (chip);
            }
        }
    }

    for (auto* c : chips)
        c->setSelected (c->collectionId == collectionFilter);
}

void ProductsPage::setCollectionFilter (const String& id)
{
    collectionFilter = id;
    detailIndex = -1;
    if (id.isNotEmpty() || tab != Tab::collections)
        tab = Tab::collections;   // eine Collection öffnen heißt: Bereich "Collections"
    updateTabButtons();
    for (auto* c : chips)
        c->setSelected (c->collectionId == collectionFilter);
    rebuild();
}

void ProductsPage::setTab (Tab t)
{
    tab = t == Tab::mine ? Tab::all : t;   // alter Seitenname "mine" landet in "Alle Produkte"
    collectionFilter = {};                 // Reiter gewählt: offene Collection schließen (Collections zeigt die Übersicht)
    detailIndex = -1;
    updateTabButtons();
    for (auto* c : chips)
        c->setSelected (c->collectionId == collectionFilter);
    rebuild();
}

void ProductsPage::updateTabButtons()
{
    allTab->setSelected (tab == Tab::all);
    collectionsTab->setSelected (tab == Tab::collections);
    updatesTab->setSelected (tab == Tab::updates);
}

void ProductsPage::showNotInstalled()
{
    typeFilter.setValue (L ("Alle Typen", "All types"));
    categoryFilter.setValue (L ("Alle Kategorien", "All categories"));
    statusFilter.setValue (L ("Nicht installiert", "Not installed"));
    setTab (Tab::all);
    if (onLayoutChanged)
        onLayoutChanged();
}

void ProductsPage::openProduct (int index)
{
    detailIndex = data.entries != nullptr && isPositiveAndBelow (index, (int) data.entries->size()) ? index : -1;
    rebuild();
}

void ProductsPage::openDetailMenu()
{
    if (detail->isVisible())
        detail->openMenu();
}

void ProductsPage::openFilterMenu (const String& which)
{
    if (which == "type")     typeFilter.showMenu();
    if (which == "category") categoryFilter.showMenu();
    if (which == "status")   statusFilter.showMenu();
}

bool ProductsPage::passesFilters (const ProductEntry& e) const
{
    if (tab == Tab::updates && ! e.hasUpdate())               return false;

    const auto& p = e.product;

    switch (typeFilter.getSelected())
    {
        case 1: if (! p.app.isUsed()) return false; break;
        case 2: if (! p.vst3.isUsed()) return false; break;
        case 3: if (! p.standalone.isUsed()) return false; break;
        default: break;
    }

    if (categoryFilter.getSelected() > 0 && categoryName (data.meta, p) != categoryFilter.getValue())
        return false;

    if (tab == Tab::collections && ! p.collections.contains (collectionFilter))
        return false;   // Collections-Übersicht (leerer Filter): keine Produktkacheln

    switch (statusFilter.getSelected())
    {
        case 1: if (! e.installed.any()) return false; break;
        case 2: if (e.installed.any()) return false; break;
        case 3: if (! e.hasUpdate()) return false; break;
        default: break;
    }

    return data.search.isEmpty() || (p.name + " " + p.description + " " + p.category).containsIgnoreCase (data.search);
}

int ProductsPage::visibleCount() const
{
    int n = 0;
    if (data.entries != nullptr)
        for (auto& e : *data.entries)
            if (passesFilters (e)) ++n;
    return n;
}

bool ProductsPage::anyChecking() const
{
    if (data.entries != nullptr)
        for (auto& e : *data.entries)
            if (e.checking) return true;
    return false;
}

bool ProductsPage::allFailed() const
{
    if (data.entries == nullptr || data.entries->empty())
        return false;
    for (auto& e : *data.entries)
        if (e.release.has_value() || e.checking || ! e.isError || e.noAccess)
            return false;
    return true;
}

std::vector<ProductsPage::Group> ProductsPage::buildGroups() const
{
    // Gruppen nach Kategorie, Reihenfolge wie im Katalog (categories[].order); Produkte ohne bekannte Kategorie
    // am Ende unter ihrem eigenen Namen bzw. "Weitere". Leere Gruppen entstehen nicht (Suche/Filter wirken vorher).
    std::vector<Group> result;
    const auto groupFor = [&result] (const String& title) -> Group&
    {
        for (auto& g : result)
            if (g.title == title) return g;
        result.push_back ({ title, 0, {}, {} });
        return result.back();
    };

    if (data.meta != nullptr)
        for (auto& c : data.meta->categories)
            for (int i = 0; i < tiles.size(); ++i)
                if (data.meta->categoryOf ((*data.entries)[(size_t) tiles[i]->getIndex()].product) == &c)
                    groupFor (c.name).tiles.push_back (i);

    for (int i = 0; i < tiles.size(); ++i)
    {
        const auto& p = (*data.entries)[(size_t) tiles[i]->getIndex()].product;
        if (data.meta == nullptr || data.meta->categoryOf (p) == nullptr)
            groupFor (p.category.isNotEmpty() ? p.category : String (L ("Weitere", "Other"))).tiles.push_back (i);
    }

    for (auto& g : result)
        g.count = (int) g.tiles.size();
    return result;
}

void ProductsPage::rebuild()
{
    tiles.clear();
    updateRows.clear();
    collectionCards.clear();

    const bool showDetail = detailIndex >= 0;
    detail->setVisible (showDetail);

    const bool overview = showsCollections();   // Collections-Übersicht: nur Karten, keine Filter
    for (auto* c : std::initializer_list<Component*> { allTab.get(), collectionsTab.get(), updatesTab.get(), &refreshButton, &bulkButton })
        c->setVisible (! showDetail);
    for (auto* c : std::initializer_list<Component*> { &typeFilter, &categoryFilter, &statusFilter })
        c->setVisible (! showDetail && ! overview);
    // Chips zum Wechseln zwischen Collections, nur wenn eine Collection offen ist
    for (auto* c : chips)
        c->setVisible (! showDetail && openCollection() != nullptr);

    // Zähler im Reiter "Updates"
    int updates = 0;
    if (data.entries != nullptr)
        for (auto& e : *data.entries)
            if (e.hasUpdate()) ++updates;
    updatesTab->setCount (updates);

    if (showDetail)
    {
        detail->setIndex (detailIndex);
        libraryBanner->setVisible (false);
        retryButton.setVisible (false);
        resized();
        repaint();
        if (onLayoutChanged) onLayoutChanged();
        return;
    }

    if (data.entries != nullptr)
        for (int i = 0; i < (int) data.entries->size(); ++i)
            if (passesFilters ((*data.entries)[(size_t) i]))
            {
                if (tab == Tab::updates)
                    addAndMakeVisible (updateRows.add (new UpdateRow (*this, i)));
                else
                    addAndMakeVisible (tiles.add (new Tile (*this, i)));
            }

    if (showsCollections())
        for (auto& c : data.meta->collections)
            addAndMakeVisible (collectionCards.add (new CollectionCard (*this, c)));

    libraryBanner->setVisible (false);
    retryButton.setVisible (allFailed());

    // Sammelknopf rechts: "Alle aktualisieren"
    int pending = 0;
    if (data.entries != nullptr)
        for (auto& e : *data.entries)
            if (e.hasUpdate() && ! e.busy) ++pending;

    bulkButton.setButtonText (L ("Alle aktualisieren", "Update all"));
    bulkButton.setVisible (pending > 0 || tab == Tab::updates);
    bulkButton.setEnabled (pending > 0);
    ds::makePrimary (bulkButton);

    resized();
    repaint();

    if (onLayoutChanged)
        onLayoutChanged();
}

int ProductsPage::layoutContent (int width, bool apply)
{
    if (detailIndex >= 0)
    {
        if (apply) detail->setBounds (0, 0, width, detail->getIdealHeight (width));
        return detail->getIdealHeight (width);
    }

    auto r = Rectangle<int> (0, 0, width, 100000).withTrimmedLeft (M::pagePadX).withTrimmedRight (M::pagePadX).withTrimmedTop (M::pagePadTop);

    // Reiter im Segment
    {
        auto track = r.removeFromTop (tabsH);
        int x = track.getX() + M::segPad;
        for (auto* t : { allTab.get(), collectionsTab.get(), updatesTab.get() })
        {
            const int w = t->getIdealWidth();
            if (apply) t->setBounds (x, track.getY() + M::segPad, w, M::segTabH);
            x += w + 2;
        }
        if (apply) tabsTrack = track.withWidth (x - 2 + M::segPad - track.getX());
    }

    // Filter (brechen um); in der Collections-Übersicht keine
    if (! showsCollections())
    {
        r.removeFromTop (controlsGap);
        int x = r.getX(), y = r.getY();
        for (auto* f : { &typeFilter, &categoryFilter, &statusFilter })
        {
            const int w = f->getIdealWidth();
            if (x + w > r.getRight() && x > r.getX()) { x = r.getX(); y += filterH + 10; }
            if (apply) f->setBounds (x, y, w, filterH);
            x += w + 18;
        }
        r.removeFromTop (y + filterH - r.getY());
    }

    // Collection-Chips (brechen um): nur bei offener Collection, zum Wechseln
    if (! chips.isEmpty() && openCollection() != nullptr)
    {
        r.removeFromTop (controlsGap);
        int x = r.getX(), y = r.getY();
        for (auto* c : chips)
        {
            const int w = c->getIdealWidth();
            if (x + w > r.getRight() && x > r.getX()) { x = r.getX(); y += M::chipH + chipGap; }
            if (apply) c->setBounds (x, y, w, M::chipH);
            x += w + chipGap + 4;
        }
        r.removeFromTop (y + M::chipH - r.getY());
    }

    // Zählerzeile
    r.removeFromTop (controlsGap + 8);
    {
        auto count = r.removeFromTop (countH);
        if (apply)
        {
            auto c = count;
            refreshButton.setBounds (c.removeFromLeft (M::iconBtnSmall).withSizeKeepingCentre (M::iconBtnSmall, M::iconBtnSmall));
            c.removeFromLeft (12);
            if (bulkButton.isVisible())
            {
                const int w = pb::idealButtonWidth (bulkButton) + 16;
                bulkButton.setBounds (c.removeFromRight (w).withSizeKeepingCentre (w, M::btnH));
            }
            countArea = c;
        }
    }
    r.removeFromTop (16);
    if (apply) separator = r.withHeight (2);
    r.removeFromTop (2);

    if (apply) { collectionsHeader = {}; emptyArea = {}; upToDateHint = {}; errorCard = {}; productsHeader = {}; }

    // Fehler / offline
    if (retryButton.isVisible())
    {
        r.removeFromTop (M::sectionGap);
        const auto card = r.removeFromTop (150);
        if (apply)
        {
            errorCard = card;
            const int w = pb::idealButtonWidth (retryButton) + 12;
            retryButton.setBounds (card.getX() + 108, card.getBottom() - 22 - M::btnH, w, M::btnH);
        }
    }

    // Meine Produkte: Karte zu allem, was noch fehlt
    if (libraryBanner->isVisible())
    {
        r.removeFromTop (M::sectionGap);
        const auto b = r.removeFromTop (68);
        if (apply) libraryBanner->setBounds (b);
    }

    // Collections
    if (! collectionCards.isEmpty())
    {
        r.removeFromTop (M::sectionGap);
        const auto header = r.removeFromTop (headerH);
        if (apply) collectionsHeader = header;
        r.removeFromTop (titleGap);
        const int gap = M::collectionGap;
        const int columns = jlimit (1, collectionMaxColumns, (r.getWidth() + gap) / (M::collectionMinW + gap));
        const int w = (r.getWidth() - (columns - 1) * gap) / columns;
        const int rows = (collectionCards.size() + columns - 1) / columns;
        for (int i = 0; i < collectionCards.size(); ++i)
            if (apply)
                collectionCards[i]->setBounds (r.getX() + (i % columns) * (w + gap), r.getY() + (i / columns) * (collectionCardH + gap), w, collectionCardH);
        r.removeFromTop (rows * collectionCardH + (rows - 1) * gap);
    }

    // Collections-Übersicht: nur die Karten, keine Produkte darunter
    if (showsCollections())
    {
        if (apply) groups.clear();
        return r.getY() + M::pagePadBottom;
    }

    // Updates als Liste
    if (tab == Tab::updates)
    {
        r.removeFromTop (M::sectionGap);
        for (auto* row : updateRows)
        {
            const auto b = r.removeFromTop (updateRowH);
            if (apply) row->setBounds (b);
            r.removeFromTop (M::gridGap);
        }
        const auto hint = r.removeFromTop (46);
        if (apply) upToDateHint = hint;
        if (apply) groups.clear();
        return r.getY() + M::pagePadBottom;
    }

    // Produkte ("Alle Produkte": die erste Gruppe bringt ihre eigene Linie und ihren Abstand mit)
    r.removeFromTop (tab == Tab::all && ! tiles.isEmpty() ? 20 : M::sectionGap);
    if (tiles.isEmpty())
    {
        const auto b = r.removeFromTop (92);
        if (apply) { emptyArea = b; groups.clear(); }
        return r.getY() + M::pagePadBottom;
    }

    auto newGroups = buildGroups();

    // Offene Collection: Überschrift mit Name + Beschreibung, ein Raster ohne Gruppen (Reihenfolge nach Kategorie)
    if (tab != Tab::all)
    {
        Group single;
        for (auto& g : newGroups)
            single.tiles.insert (single.tiles.end(), g.tiles.begin(), g.tiles.end());
        single.count = (int) single.tiles.size();
        newGroups = { single };

        const auto ph = r.removeFromTop (headerH);
        if (apply) productsHeader = ph;
        r.removeFromTop (titleGap);
    }

    const int gap = M::gridGap;
    const int columns = jlimit (1, productMaxColumns, (r.getWidth() + gap) / (M::productMinW + gap));
    const int w = (r.getWidth() - (columns - 1) * gap) / columns;

    for (size_t gi = 0; gi < newGroups.size(); ++gi)
    {
        auto& g = newGroups[gi];

        // Gruppenkopf: Trennlinie, darunter Kategoriename + Anzahl
        if (g.title.isNotEmpty())
        {
            r.removeFromTop (gi == 0 ? 16 : 44);
            g.header = r.removeFromTop (groupHeaderH);
            r.removeFromTop (titleGap);
        }

        for (size_t i = 0; i < g.tiles.size(); ++i)
            if (apply)
                tiles[g.tiles[i]]->setBounds (r.getX() + (int) (i % (size_t) columns) * (w + gap),
                                              r.getY() + (int) (i / (size_t) columns) * (productCardH + gap), w, productCardH);

        const int rows = ((int) g.tiles.size() + columns - 1) / columns;
        r.removeFromTop (rows * productCardH + (rows - 1) * gap);
    }

    if (apply)
        groups = std::move (newGroups);
    return r.getY() + M::pagePadBottom;
}

int ProductsPage::getIdealHeight (int width) const
{
    return const_cast<ProductsPage*> (this)->layoutContent (width, false);
}

void ProductsPage::paint (Graphics& g)
{
    if (detailIndex >= 0)
        return;

    const auto& t = T();

    // Segment-Spur der Reiter
    paint::segmentTrack (g, tabsTrack.toFloat());

    // Zählerzeile
    const bool overview = showsCollections();
    const int n = tab == Tab::updates ? (int) updateRows.size() : overview ? collectionCards.size() : visibleCount();
    auto count = countArea.toFloat();
    const auto cf = sans (17.0f, ds::Weight::bold, true);
    const String countText = tab == Tab::updates ? String (n) + (n == 1 ? L (" Update", " update") : L (" Updates", " updates"))
                           : overview ? String (n) + " Collections"
                                      : String (n) + (n == 1 ? L (" Produkt", " product") : L (" Produkte", " products"));
    g.setColour (t.alu.textTitle);
    g.setFont (Font (cf));
    const float cw = textWidth (cf, countText) + 2.0f;
    g.drawText (countText, count.removeFromLeft (cw), Justification::centredLeft);

    // Laden: Statuszeile mit Punkt accent + Meter
    if (anyChecking() && data.entries != nullptr)
    {
        int done = 0;
        for (auto& e : *data.entries) if (! e.checking) ++done;
        count.removeFromLeft (20.0f);
        paint::statusDot (g, { count.getX() + 3.0f, count.getCentreY() }, t.accent);
        count.removeFromLeft (14.0f);
        const auto text = L ("Prüfe Versionen … ", "Checking versions … ") + String (done) + L (" von ", " of ") + String ((int) data.entries->size());
        const auto sf = sans (13.0f, ds::Weight::regular, true);
        g.setColour (t.textMuted);
        g.setFont (Font (sf));
        const float sw = textWidth (sf, text) + 2.0f;
        g.drawText (text, count.removeFromLeft (sw), Justification::centredLeft);
        count.removeFromLeft (12.0f);
        if (count.getWidth() > 60.0f)
            paint::meter (g, count.removeFromLeft (jmin (160.0f, count.getWidth() - 20.0f)).withSizeKeepingCentre (jmin (160.0f, count.getWidth() - 20.0f), 6.0f),
                          (float) done / (float) data.entries->size(), t.accent);
    }

    // "Alle Produkte": die Gruppen bringen ihre Trennlinien mit, oben keine zweite Linie
    if (! (tab == Tab::all && ! groups.empty() && groups.front().title.isNotEmpty()))
        paint::hair (g, (float) separator.getX(), (float) separator.getRight(), (float) separator.getY());

    const auto heading = [&] (Rectangle<int> area, const String& title, const String& extra)
    {
        auto a = area.toFloat();
        const auto f = sans (17.0f, ds::Weight::bold);
        g.setColour (t.alu.textTitle);
        g.setFont (Font (f));
        const float tw = textWidth (f, title) + 2.0f;
        g.drawText (title, a.removeFromLeft (tw), Justification::centredLeft);
        if (extra.isNotEmpty())
        {
            a.removeFromLeft (10.0f);
            g.setColour (t.textMuted);
            g.setFont (Font (sans (13.5f)));
            g.drawText (extra, a.translated (0.0f, 1.0f), Justification::centredLeft, true);
        }
    };

    if (! collectionsHeader.isEmpty())
        heading (collectionsHeader, "Collections",
                 L ("Ganze Pakete mit einem Klick installieren", "Install whole bundles in one click"));

    if (! productsHeader.isEmpty())
    {
        if (const auto* c = openCollection())
            heading (productsHeader, c->name, c->description);
        else
            heading (productsHeader, L ("Plugins und Apps", "Plugins and apps"), {});
    }

    // Gruppenköpfe in "Alle Produkte": Trennlinie, darunter Kategoriename und Anzahl
    for (auto& grp : groups)
        if (grp.title.isNotEmpty() && ! grp.header.isEmpty())
        {
            const auto h = grp.header;
            paint::hair (g, (float) h.getX(), (float) h.getRight(), (float) h.getY());
            heading (h.withTrimmedTop (h.getHeight() - headerH),
                     grp.title, String (grp.count) + (grp.count == 1 ? L (" Produkt", " product") : L (" Produkte", " products")));
        }

    // Erfolgs-Hinweis unter den Updates
    if (! upToDateHint.isEmpty())
        paint::hint (g, upToDateHint.toFloat(), t.statusOk, updateRows.isEmpty() ? L ("Alles aktuell.", "Everything is up to date.") : L ("Alles andere ist aktuell.", "Everything else is up to date."),
                     L ("Faderhaus prüft beim Start und alle 6 Stunden auf neue Versionen.", "Faderhaus checks for new versions at startup and every 6 hours."), 13.5f);

    // Leer: gestrichelte Kachel + Satz
    if (! emptyArea.isEmpty())
    {
        paint::dashed (g, emptyArea.toFloat(), M::cardRadius, t.alu.textDisabled);
        g.setColour (t.textMuted);
        g.setFont (Font (sans (13.5f, ds::Weight::semiBold)));
        const auto text = statusFilter.getValue() == L ("Nicht installiert", "Not installed") ? L ("Alles installiert – hier fehlt nichts mehr.", "Everything installed – nothing missing here.")
                                                                           : L ("Keine Produkte für diese Filter.", "No products for these filters.");
        g.drawText (text, emptyArea.toFloat().reduced (20.0f, 0.0f), Justification::centred, true);
    }

    // Fehler / offline: Karte mit Icon in dunkler Mulde, Erklärung, "Nochmal versuchen"
    if (! errorCard.isEmpty())
    {
        auto c = errorCard.toFloat();
        paint::card (g, c);
        auto well = Rectangle<float> (c.getX() + 22.0f, c.getY() + 22.0f, 64.0f, 64.0f);
        paint::well (g, well, 12.0f);
        paint::icon (g, ds::Icon::alert, well.withSizeKeepingCentre (26.0f, 26.0f), t.statusErr);
        auto text = c.withTrimmedLeft (108.0f).withTrimmedRight (22.0f).withTrimmedTop (22.0f);
        g.setColour (t.alu.textTitle);
        g.setFont (Font (sans (15.5f, ds::Weight::bold)));
        g.drawText (L ("Keine Verbindung zu GitHub", "No connection to GitHub"), text.removeFromTop (22.0f), Justification::centredLeft, true);
        pb::drawWrapped (g, dist::isPublic() ? L ("Faderhaus konnte die Versionen nicht laden. Prüfe die Internetverbindung – installierte Plugins funktionieren weiter.", "Faderhaus couldn't load the versions. Check your internet connection – installed plugins keep working.")
                                             : L ("Faderhaus konnte die Versionen nicht laden. Prüfe die Internetverbindung und deinen Token – installierte Plugins funktionieren weiter.", "Faderhaus couldn't load the versions. Check your internet connection and your token – installed plugins keep working."),
                         sans (13.5f), t.textBody, text.withTrimmedTop (4.0f), 2, 1.45f);
    }
}

void ProductsPage::resized()
{
    layoutContent (getWidth(), true);
}
