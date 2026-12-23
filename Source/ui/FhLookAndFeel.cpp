#include "FhLookAndFeel.h"

using namespace juce;

namespace pb
{
namespace
{
    String variantOf (const Component& c) { return c.getProperties()[ds::variantProperty].toString(); }

    paint::State stateOf (bool over, bool down)
    {
        return down ? paint::State::pressed : over ? paint::State::hover : paint::State::normal;
    }

    float radiusOf (const Button& b) { return (bool) b.getProperties()[smallProperty] ? M::btnSmallRadius : M::btnRadius; }

    /** Sichtbare Fläche eines Knopfs: volle Breite, Höhe 32 bzw. 28, senkrecht zentriert. */
    Rectangle<float> faceOf (const Button& b)
    {
        auto r = b.getLocalBounds().toFloat();
        const float h = jmin (r.getHeight(), (float) buttonHeight (b));
        return r.withSizeKeepingCentre (r.getWidth(), h);
    }

    void drawButtonContent (Graphics& g, TextButton& b, bool over, bool down)
    {
        const auto& t = T();
        const auto v = variantOf (b);
        const bool small = (bool) b.getProperties()[smallProperty];
        const bool isPrimary = v == "primary" && b.isEnabled();
        auto face = faceOf (b);

        if (b.getProperties().contains (progressProperty))
        {
            g.setColour (t.alu.textTitle);
            g.setFont (Font (sans (12.5f, ds::Weight::semiBold, true)));
            g.drawText (b.getButtonText(), face, Justification::centred, true);
            return;
        }

        const bool onDark = (bool) b.getProperties()[onDarkProperty] && ! isPrimary;
        Colour ink = onDark             ? Colour (fh::FaderhausTheme::kappe | 0xff000000u)
                   : isPrimary          ? t.onPrimary
                   : v == "negative"    ? t.dangerInk
                   : v == "status"      ? t.fh.textLabel
                   : v == "link"        ? (over ? t.inkHover : t.ink)
                                        : t.alu.textTitle;

        if (b.getProperties().contains (ds::toneProperty) && ! isPrimary)
        {
            switch ((ds::TextRole) (int) b.getProperties()[ds::toneProperty])
            {
                case ds::TextRole::accent:   ink = over ? t.inkHover : t.ink; break;
                case ds::TextRole::negative: ink = t.dangerInk; break;
                case ds::TextRole::subdued:  ink = t.textMuted; break;
                default: break;
            }
        }

        const auto f = sans (small ? 12.5f : (v == "link" ? 13.5f : 13.0f), ds::Weight::semiBold);   // Knopf 13/600 (Handoff 3.5)
        const bool hasIcon = b.getProperties().contains (iconProperty) || b.getProperties().contains (svgIconProperty);
        const bool hasDot = b.getProperties().contains (dotProperty);
        const bool chevron = (bool) b.getProperties()[chevronProperty];
        const float pad = v == "link" ? 0.0f : (small ? (float) M::btnSmallPadX : (float) M::btnPadX);
        const float tw = textWidth (f, b.getButtonText());
        const float contentW = tw + (hasIcon || hasDot ? (float) (M::btnIcon + M::btnGap) : 0.0f) + (chevron ? 18.0f : 0.0f);

        auto content = face.reduced (pad, 0.0f);
        const bool leftAligned = v == "link";
        float x = leftAligned ? content.getX() : jmax (content.getX(), content.getCentreX() - contentW * 0.5f);

        if (hasDot)
        {
            paint::statusDot (g, { x + 3.0f, face.getCentreY() }, Colour ((uint32) (int) b.getProperties()[dotProperty]));
            x += (float) (M::btnIcon + M::btnGap) - 6.0f;
        }
        else if (hasIcon)
        {
            auto iconInk = ink;   // Icon wie die Schrift (Handoff 3.5)
            if (b.getProperties().contains (iconColourProperty))
                iconInk = Colour ((uint32) (int) b.getProperties()[iconColourProperty]);
            const auto ia = Rectangle<float> ((float) M::btnIcon, (float) M::btnIcon).withPosition (x, face.getCentreY() - (float) M::btnIcon * 0.5f);
            if (b.getProperties().contains (svgIconProperty))
                paint::svgIcon (g, b.getProperties()[svgIconProperty].toString().toRawUTF8(), ia, iconInk);
            else
                paint::icon (g, (ds::Icon) (int) b.getProperties()[iconProperty], ia, iconInk);
            x += (float) (M::btnIcon + M::btnGap);
        }

        g.setColour (ink);
        g.setFont (Font (f));
        const float textRight = chevron ? content.getRight() - 18.0f : content.getRight();
        const auto textArea = Rectangle<float> (x, face.getY(), jmax (0.0f, textRight - x), face.getHeight());
        g.drawText (b.getButtonText(), textArea, Justification::centredLeft, true);

        if (v == "link")   // Links sind unterstrichen (Handoff 3.12)
            g.fillRect (x, face.getCentreY() + 9.0f, jmin (tw, textArea.getWidth()), 1.0f);

        if (b.getProperties().contains (trailingIconProperty))
            paint::icon (g, (ds::Icon) (int) b.getProperties()[trailingIconProperty],
                         Rectangle<float> (14.0f, 14.0f).withPosition (jmin (x + tw + 6.0f, face.getRight() - 14.0f), face.getCentreY() - 7.0f), ink);

        if (chevron)
        {
            const auto ca = Rectangle<float> (12.0f, 12.0f).withPosition (jmin (x + tw + 6.0f, content.getRight() - 12.0f), face.getCentreY() - 6.0f);
            paint::icon (g, ds::Icon::chevronDown, ca, isPrimary ? t.onPrimary : t.fh.textLabel);
        }
    }
}

//==============================================================================
FhLookAndFeel::FhLookAndFeel()
{
    applyAppColours();
    onThemeChanged = [this] { applyAppColours(); ds::refreshAllWindows(); };
}

void FhLookAndFeel::applyAppColours()
{
    const auto& t = T();
    setColour (TextEditor::textColourId, t.insetText);
    setColour (TextEditor::highlightColourId, t.primary.withAlpha (0.25f));
    setColour (TextEditor::highlightedTextColourId, t.insetText);
    setColour (CaretComponent::caretColourId, t.fh.textTitle);
    setColour (TextEditor::backgroundColourId, Colours::transparentBlack);
    setColour (TextEditor::outlineColourId, Colours::transparentBlack);
    setColour (TextEditor::focusedOutlineColourId, Colours::transparentBlack);
    setColour (PopupMenu::backgroundColourId, t.surface.withAlpha (0.0f));
    setColour (PopupMenu::textColourId, t.alu.textTitle);
    setColour (PopupMenu::headerTextColourId, t.textMuted);
    setColour (PopupMenu::highlightedBackgroundColourId, t.fh.fillSoft);
    setColour (PopupMenu::highlightedTextColourId, t.alu.textTitle);
    setColour (Label::textColourId, t.textBody);
    setColour (ResizableWindow::backgroundColourId, t.alu.plateTop);
    setColour (AlertWindow::backgroundColourId, t.surface);
    setColour (AlertWindow::textColourId, t.textBody);
    setColour (AlertWindow::outlineColourId, t.surfaceBorder);
    setColour (TooltipWindow::backgroundColourId, t.surface);
    setColour (TooltipWindow::textColourId, t.alu.textTitle);
    setColour (ScrollBar::thumbColourId, t.tintStrong);
    setColour (ComboBox::textColourId, t.alu.textTitle);
}

//==============================================================================
void FhLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down)
{
    const auto& t = T();
    const auto v = variantOf (b);
    auto face = faceOf (b);
    const float rad = radiusOf (b);
    b.setPaintingIsUnclipped (true);   // Fokusring liegt 2 px außerhalb

    if (! b.isEnabled())
    {
        // Deaktiviert: alles mit 45 % Deckkraft, ohne Farbe (wie sekundär)
        g.beginTransparencyLayer (0.40f);
        if (v != "link" && v != "quiet")
            paint::ctl (g, face, rad, paint::State::normal);
        if (auto* tb = dynamic_cast<TextButton*> (&b))
        {
            const auto saved = tb->getProperties()[ds::variantProperty];
            tb->getProperties().set (ds::variantProperty, v == "link" ? "link" : "secondary");
            drawButtonContent (g, *tb, false, false);
            tb->getProperties().set (ds::variantProperty, saved);
        }
        g.endTransparencyLayer();
        return;
    }

    if (b.getProperties().contains (progressProperty))
    {
        // Installation läuft: Spur + Füllung von links in primary 28 %
        const float p = jlimit (0.0f, 1.0f, (float) b.getProperties()[progressProperty]);
        const float pr = jmin (rad, face.getHeight() * 0.5f);
        g.setColour (t.fh.fill);
        g.fillRoundedRectangle (face, pr);
        {
            Graphics::ScopedSaveState s (g);
            Path clip;
            clip.addRoundedRectangle (face, pr);
            g.reduceClipRegion (clip);
            g.setColour (t.primary.withAlpha (0.22f));
            g.fillRect (face.withWidth (face.getWidth() * p));
        }
        return;
    }

    const auto st = stateOf (over, down);

    if ((bool) b.getProperties()[onDarkProperty] && v != "primary")
    {
        // Zweitknopf auf dunklem Display (Hero): Weiß 14 %, hover 20 %, gedrückt 10 %
        g.setColour (Colours::white.withAlpha (st == paint::State::pressed ? 0.10f : st == paint::State::hover ? 0.20f : 0.14f));
        g.fillRoundedRectangle (face, jmin (rad, face.getHeight() * 0.5f));
    }
    else if (v == "primary")
        paint::primary (g, face, rad, st);
    else if (v == "negative")
    {
        paint::ctl (g, face, rad, st);   // gefährlich: Füllung wie Zweitaktion, nur die Schrift rot
    }
    else if (v == "status")
    {
        // Status-Anzeige (kein Knopf): fillSoft, Schrift textLabel
        g.setColour (t.fh.fillSoft);
        g.fillRoundedRectangle (face, jmin (rad, face.getHeight() * 0.5f));
    }
    else if (v == "quiet")
    {
        if (over || down)
        {
            g.setColour (down ? t.fh.fill : t.fh.fillSoft);
            g.fillRoundedRectangle (face, jmin (rad, face.getHeight() * 0.5f));
        }
    }
    else if (v == "link")
    {
    }
    else
        paint::ctl (g, face, rad, st, b.getToggleState() && b.getClickingTogglesState());

    if (b.hasKeyboardFocus (false) && b.isShowing() && v != "link")
        paint::focusRing (g, face, rad);
}

void FhLookAndFeel::drawButtonText (Graphics& g, TextButton& b, bool over, bool down)
{
    if (! b.isEnabled())
        return;   // schon in drawButtonBackground (mit Transparenz)
    drawButtonContent (g, b, over, down);
}

Font FhLookAndFeel::getTextButtonFont (TextButton& b, int)
{
    const bool small = (bool) b.getProperties()[smallProperty];
    return Font (sans (small ? 12.5f : 13.0f, ds::Weight::semiBold));
}

//==============================================================================
/** LED-Taster (statt Checkbox): 30 hoch, Radius 7, Punkt + Text. Aus wie sekundärer Knopf, an selBg + selBorder. */
void FhLookAndFeel::drawToggleButton (Graphics& g, ToggleButton& b, bool over, bool down)
{
    const auto& t = T();
    const bool on = b.getToggleState();
    const auto f = sans (13.0f, ds::Weight::semiBold);
    const float w = jmin ((float) b.getWidth(), 12.0f + 6.0f + 9.0f + textWidth (f, b.getButtonText()) + 14.0f);
    auto face = Rectangle<float> (0.0f, 0.0f, w, (float) b.getHeight()).withSizeKeepingCentre (w, jmin ((float) b.getHeight(), (float) M::toggleH));
    face.setX (0.0f);

    if (! b.isEnabled())
        g.beginTransparencyLayer (0.40f);

    // Umschalter: aus = fill, an = primary (Schrift onPrimary)
    paint::ctl (g, face, M::toggleRadius, b.isEnabled() ? stateOf (over, down) : paint::State::normal, on);
    paint::statusDot (g, { face.getX() + 12.0f + 3.0f, face.getCentreY() }, on ? t.onPrimary : t.fh.textLabel, on);

    g.setColour (on ? t.onPrimary : t.fh.textTitle);
    g.setFont (Font (f));
    g.drawText (b.getButtonText(), face.withTrimmedLeft (12.0f + 6.0f + 9.0f).withTrimmedRight (12.0f), Justification::centredLeft, true);

    if (! b.isEnabled())
        g.endTransparencyLayer();

    if (b.hasKeyboardFocus (false) && b.isShowing())
        paint::focusRing (g, face, M::toggleRadius);
}

//==============================================================================
void FhLookAndFeel::drawPopupMenuBackgroundWithOptions (Graphics& g, int width, int height, const PopupMenu::Options&)
{
    g.fillAll (Colours::transparentBlack);
    const auto& t = T();
    auto r = Rectangle<float> (0.0f, 0.0f, (float) width, (float) height);
    g.setColour (t.surface);
    g.fillRoundedRectangle (r, M::menuRadius);
    g.setColour (t.fh.surfaceRing);
    g.drawRoundedRectangle (r.reduced (0.25f), M::menuRadius, 0.5f);
}

int FhLookAndFeel::getPopupMenuBorderSizeWithOptions (const PopupMenu::Options&)
{
    return M::menuPad;
}

Font FhLookAndFeel::getPopupMenuFont()
{
    return Font (sans (13.0f, ds::Weight::medium));
}

void FhLookAndFeel::getIdealPopupMenuItemSizeWithOptions (const String& text, bool isSeparator, int,
                                                                  int& idealWidth, int& idealHeight, const PopupMenu::Options&)
{
    if (isSeparator)
    {
        idealWidth = 50;
        idealHeight = 9;
        return;
    }

    idealHeight = M::menuRowH + 2;   // 2 px Luft zwischen den Zeilen
    idealWidth = (int) textWidth (sans (13.0f, ds::Weight::medium), text) + 10 + 18 + 10 + 10 + 60;
}

void FhLookAndFeel::drawPopupMenuItemWithOptions (Graphics& g, const Rectangle<int>& area, bool isHighlighted,
                                                          const PopupMenu::Item& item, const PopupMenu::Options&)
{
    const auto& t = T();

    if (item.isSeparator)
    {
        g.setColour (t.fh.line);
        g.fillRect ((float) area.getX() + 8.0f, (float) area.getCentreY(), (float) area.getWidth() - 16.0f, 1.0f);
        return;
    }

    auto r = area.toFloat().withSizeKeepingCentre ((float) area.getWidth(), (float) M::menuRowH);

    if (isHighlighted && item.isEnabled)
    {
        g.setColour (t.fh.fillSoft);
        g.fillRoundedRectangle (r, M::menuRowRadius);
    }

    const float alpha = item.isEnabled ? 1.0f : 0.45f;
    auto content = r.reduced (10.0f, 0.0f);

    // gewählte Zeile: Punkt accent davor; sonst Icon (falls vorhanden)
    auto* icon = dynamic_cast<const MenuIcon*> (item.image.get());

    if (icon != nullptr && item.isTicked)
    {
        // gewählter Wert: Häkchen in textTitle
        paint::icon (g, ds::Icon::check, content.removeFromLeft (14.0f).withSizeKeepingCentre (14.0f, 14.0f), t.fh.textTitle);
        content.removeFromLeft (12.0f);
    }
    else if (icon != nullptr)
    {
        auto ia = content.removeFromLeft (14.0f).withSizeKeepingCentre (14.0f, 14.0f);
        icon->draw (g, ia, (icon->isDangerous() ? t.statusErr : t.alu.textLabel).withMultipliedAlpha (alpha));
        content.removeFromLeft (12.0f);
    }
    else if (item.image != nullptr)
    {
        auto ia = content.removeFromLeft (16.0f).withSizeKeepingCentre (16.0f, 16.0f);
        item.image->drawWithin (g, ia, RectanglePlacement::centred, alpha);
        content.removeFromLeft (10.0f);
    }
    else
    {
        const auto dotArea = content.removeFromLeft (14.0f);
        if (item.isTicked)
            paint::icon (g, ds::Icon::check, dotArea.withSizeKeepingCentre (14.0f, 14.0f), t.fh.textTitle);
        content.removeFromLeft (10.0f);
    }

    if (item.shortcutKeyDescription.isNotEmpty())
    {
        const auto f = sans (11.5f, ds::Weight::regular, true);
        const float w = textWidth (f, item.shortcutKeyDescription) + 2.0f;
        g.setColour (t.alu.textLabel.withMultipliedAlpha (alpha));
        g.setFont (Font (f));
        g.drawText (item.shortcutKeyDescription, content.removeFromRight (w), Justification::centredRight);
        content.removeFromRight (10.0f);
    }

    g.setColour ((item.colour.isTransparent() ? t.alu.textTitle : item.colour).withMultipliedAlpha (alpha));
    g.setFont (Font (sans (13.0f, ds::Weight::medium)));
    g.drawText (item.text, content, Justification::centredLeft, true);

    if (item.subMenu != nullptr)
        paint::icon (g, ds::Icon::chevronRight, Rectangle<float> (12.0f, 12.0f).withCentre ({ r.getRight() - 12.0f, r.getCentreY() }), t.alu.textLabel);
}

void FhLookAndFeel::getIdealPopupMenuSectionHeaderSizeWithOptions (const String& text, int, int& idealWidth,
                                                                           int& idealHeight, const PopupMenu::Options&)
{
    idealHeight = 30;
    idealWidth = (int) textWidth (sans (12.0f, ds::Weight::semiBold), text) + 30;
}

void FhLookAndFeel::drawPopupMenuSectionHeaderWithOptions (Graphics& g, const Rectangle<int>& area,
                                                                   const String& name, const PopupMenu::Options&)
{
    g.setColour (T().fh.textLabel);
    g.setFont (Font (sans (12.0f, ds::Weight::semiBold)));
    g.drawText (name, area.toFloat().reduced (10.0f, 0.0f).withTrimmedTop (4.0f), Justification::centredLeft, true);
}

//==============================================================================
void FhLookAndFeel::drawComboBox (Graphics& g, int width, int height, bool down, int, int, int, int, ComboBox& box)
{
    const auto& t = T();
    auto r = Rectangle<float> ((float) width, (float) height).withSizeKeepingCentre ((float) width, jmin ((float) height, (float) M::pillH));
    paint::ctl (g, r, M::pillRadius, down ? paint::State::pressed : box.isMouseOver (true) ? paint::State::hover : paint::State::normal);
    paint::icon (g, ds::Icon::chevronDown, Rectangle<float> (12.0f, 12.0f).withCentre ({ r.getRight() - 9.0f - 6.0f, r.getCentreY() }),
                 t.fh.textLabel);
    if (box.hasKeyboardFocus (true))
        paint::focusRing (g, r, M::pillRadius);
}

Font FhLookAndFeel::getComboBoxFont (ComboBox&)
{
    return Font (sans (13.0f, ds::Weight::semiBold));
}

void FhLookAndFeel::positionComboBoxText (ComboBox& box, Label& label)
{
    label.setBounds (box.getLocalBounds().withTrimmedLeft (M::pillPadL - 2).withTrimmedRight (30));
    label.setFont (getComboBoxFont (box));
    label.setColour (Label::textColourId, T().alu.textTitle);
}

PopupMenu::Options FhLookAndFeel::getOptionsForComboBoxPopupMenu (ComboBox& box, Label& label)
{
    auto o = ds::LookAndFeel::getOptionsForComboBoxPopupMenu (box, label);
    if (overlayHost != nullptr && overlayHost->isParentOf (&box))
        o = o.withParentComponent (overlayHost);
    return o.withMinimumWidth (jmax (box.getWidth(), M::menuMinW));
}

//==============================================================================
void FhLookAndFeel::fillTextEditorBackground (Graphics& g, int width, int height, TextEditor& te)
{
    if (te.getProperties()["pb-bare"])
        return;   // Suche: Mulde zeichnet das Suchfeld selbst
    paint::inset (g, Rectangle<float> ((float) width, (float) height), M::inputRadius, false, (bool) te.getProperties()["pb-error"]);
}

void FhLookAndFeel::drawTextEditorOutline (Graphics& g, int width, int height, TextEditor& te)
{
    if (te.getProperties()["pb-bare"] || ! te.hasKeyboardFocus (true) || te.isReadOnly())
        return;
    // Fokus: Ring innen (außen läge er außerhalb der Komponente)
    g.setColour (T().primary);
    g.drawRoundedRectangle (Rectangle<float> ((float) width, (float) height).reduced (1.0f), M::inputRadius, 2.0f);
}

void FhLookAndFeel::drawLabel (Graphics& g, Label& l)
{
    const auto& t = T();
    auto c = t.textBody;

    if (l.isColourSpecified (Label::textColourId))
        c = l.findColour (Label::textColourId);
    else if (l.getProperties().contains ("ds-role"))
    {
        switch ((ds::TextRole) (int) l.getProperties()["ds-role"])
        {
            case ds::TextRole::heading:  c = t.alu.textTitle; break;
            case ds::TextRole::subdued:  c = t.textMuted; break;
            case ds::TextRole::accent:   c = t.ink; break;
            case ds::TextRole::positive: c = t.textBody; break;
            case ds::TextRole::notice:   c = t.textBody; break;
            case ds::TextRole::negative: c = t.dangerInk; break;
            case ds::TextRole::disabled: c = t.textMuted.withMultipliedAlpha (0.6f); break;
            case ds::TextRole::body:
            default:                     c = t.textBody; break;
        }
    }

    if (! l.isEnabled())
        c = c.withMultipliedAlpha (0.45f);

    if (l.isBeingEdited())
        return;

    const auto f = getLabelFont (l);
    g.setColour (c);
    g.setFont (f);
    const auto area = getLabelBorderSize (l).subtractedFrom (l.getLocalBounds());
    g.drawFittedText (l.getText(), area, l.getJustificationType(), jmax (1, (int) ((float) area.getHeight() / f.getHeight())),
                      l.getMinimumHorizontalScale());
}

//==============================================================================
void FhLookAndFeel::drawScrollbar (Graphics& g, ScrollBar&, int x, int y, int width, int height, bool vertical,
                                           int thumbStart, int thumbSize, bool over, bool down)
{
    const auto& t = T();
    Rectangle<float> thumb;
    if (vertical)
        thumb = { (float) (x + width - 4 - 6), (float) thumbStart + 2.0f, 6.0f, (float) thumbSize - 4.0f };
    else
        thumb = { (float) thumbStart + 2.0f, (float) (y + height - 4 - 6), (float) thumbSize - 4.0f, 6.0f };

    if (thumbSize <= 0)
        return;

    g.setColour (down ? t.alu.textLabel.withAlpha (0.55f) : over ? t.alu.textLabel.withAlpha (0.42f) : t.alu.textLabel.withAlpha (0.28f));
    g.fillRoundedRectangle (thumb, 3.0f);
}

//==============================================================================
Font FhLookAndFeel::getAlertWindowTitleFont()   { return Font (sans (17.0f, ds::Weight::extraBold)); }
Font FhLookAndFeel::getAlertWindowMessageFont() { return Font (sans (14.0f)); }
Font FhLookAndFeel::getAlertWindowFont()        { return Font (sans (13.0f)); }

void FhLookAndFeel::drawAlertBox (Graphics& g, AlertWindow& w, const Rectangle<int>& textArea, TextLayout& layout)
{
    const auto& t = T();
    auto r = w.getLocalBounds().toFloat();
    g.setColour (t.surface);
    g.fillRoundedRectangle (r, M::dialogRadius);
    g.setColour (t.fh.surfaceRing);
    g.drawRoundedRectangle (r.reduced (0.25f), M::dialogRadius, 0.5f);

    g.setColour (t.textBody);
    layout.draw (g, textArea.toFloat());
}

void FhLookAndFeel::drawTooltip (Graphics& g, const String& text, int width, int height)
{
    const auto& t = T();
    auto r = Rectangle<float> ((float) width, (float) height);
    g.setColour (t.surface);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (t.fh.surfaceRing);
    g.drawRoundedRectangle (r.reduced (0.25f), 6.0f, 0.5f);
    g.setColour (t.alu.textTitle);
    g.setFont (Font (sans (12.5f)));
    g.drawFittedText (text, r.reduced (10.0f, 6.0f).toNearestInt(), Justification::centredLeft, 4);
}

void FhLookAndFeel::drawCallOutBoxBackground (CallOutBox& box, Graphics& g, const Path&, Image&)
{
    // Glocken-Fenster: glatte Fläche ohne Pfeil
    paint::surface (g, box.getLocalBounds().toFloat().reduced (12.0f), M::popoverRadius, paint::Elevation::popover);
}
}
