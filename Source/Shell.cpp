#include "Platform.h"
#include "Shell.h"
#include "SupportNudge.h"

using namespace juce;

//==============================================================================
namespace feed
{
    String relativeDate (Time t)
    {
        if (t == Time())
            return {};

        const auto now = Time::getCurrentTime();
        const auto startOfDay = [] (Time x) { return Time (x.getYear(), x.getMonth(), x.getDayOfMonth(), 0, 0); };
        const auto days = (int) std::round ((startOfDay (now) - startOfDay (t)).inDays());

        if (lang::isGerman())
        {
            if (days <= 0) return "heute, " + t.formatted ("%H:%M");
            if (days == 1) return "gestern, " + t.formatted ("%H:%M");
            if (days < 7)  return "vor " + String (days) + " Tagen";
            return t.formatted ("%d.%m.%Y");
        }

        if (days <= 0) return "today, " + t.formatted ("%H:%M");
        if (days == 1) return "yesterday, " + t.formatted ("%H:%M");
        if (days < 7)  return String (days) + " days ago";
        return t.formatted ("%d %b %Y");
    }

    String plainText (const String& markdown)
    {
        StringArray out;

        for (auto line : StringArray::fromLines (markdown))
        {
            line = line.trim();

            if (line.isEmpty() || line.startsWith ("Co-Authored-By") || line.startsWith ("Full Changelog"))
                continue;

            while (line.startsWithChar ('#'))
                line = line.substring (1).trim();

            if (line.startsWith ("- ") || line.startsWith ("* "))
                line = String::fromUTF8 ("\xe2\x80\xa2 ") + line.substring (2).trim();

            line = line.replace ("**", "").replace ("`", "");
            out.add (line);
        }

        return out.joinIntoString ("\n");
    }
}

//==============================================================================
SidebarItem::SidebarItem (const String& text, ds::Icon i) : Button (text), icon (i)
{
    setMouseCursor (MouseCursor::PointingHandCursor);
}

void SidebarItem::paintButton (Graphics& g, bool over, bool down)
{
    const auto& t = pb::T();
    auto r = getLocalBounds().toFloat().withSizeKeepingCentre ((float) getWidth(), (float) pb::M::navH);

    // Leisten-Eintrag (Handoff 3.2): gewählt navSelected, gedrückt fill, hover fillSoft
    if (selected || down || over)
    {
        g.setColour (selected ? t.fh.navSelected : down ? t.fh.fill : t.fh.fillSoft);
        g.fillRoundedRectangle (r, (float) pb::M::navRadius);
    }

    auto content = r.reduced ((float) pb::M::navPadX, 0.0f);
    const auto iconArea = content.removeFromLeft ((float) pb::M::navIcon).withSizeKeepingCentre ((float) pb::M::navIcon, (float) pb::M::navIcon);
    const auto iconColour = selected ? t.fh.textTitle : t.fh.textLabel;
    if (svg != nullptr) pb::paint::svgIcon (g, svg, iconArea, iconColour);
    else                pb::paint::icon (g, icon, iconArea, iconColour);
    content.removeFromLeft ((float) pb::M::navGap);

    g.setColour (t.alu.textTitle);
    g.setFont (Font (pb::sans (13.5f, selected ? ds::Weight::semiBold : ds::Weight::medium)));   // ruhiger (2. Rückmeldung 05.12.)
    // Handoff §4: Home -> Start, Products -> Produkte (auf Deutsch)
    const auto name = getButtonText();
    const String label = name == "Home" ? String (L ("Start", "Home")) : name == "Products" ? String (L ("Produkte", "Products"))
                       : name == "Sound Map" ? String (L ("Klangkarte", "Sound Map")) : name;
    g.drawText (label, content, Justification::centredLeft, true);

    if (hasKeyboardFocus (false))
        pb::paint::focusRing (g, r, (float) pb::M::navRadius);
}

//==============================================================================
SearchField::SearchField()
{
    addAndMakeVisible (editor);
    editor.getProperties().set ("pb-bare", true);
    editor.setFont (Font (pb::sans (14.0f)));
    editor.setIndents (0, 0);
    editor.setJustification (Justification::centredLeft);
    editor.setColour (TextEditor::backgroundColourId, Colours::transparentBlack);
    editor.setColour (TextEditor::outlineColourId, Colours::transparentBlack);
    editor.setColour (TextEditor::focusedOutlineColourId, Colours::transparentBlack);
    editor.onTextChange = [this] { repaint(); if (onChange) onChange (editor.getText()); };
    editor.onEscapeKey = [this] { editor.clear(); repaint(); if (onChange) onChange ({}); };
    editor.onFocusLost = [this] { repaint(); };
    editor.onReturnKey = [this] { repaint(); };
}

void SearchField::paint (Graphics& g)
{
    const auto& t = pb::T();
    auto r = getLocalBounds().toFloat();
    const bool focused = editor.hasKeyboardFocus (true);

    pb::paint::inset (g, r, pb::M::searchRadius, focused);

    pb::paint::icon (g, ds::Icon::search, Rectangle<float> (18.0f, 18.0f).withPosition (r.getX() + 16.0f, r.getCentreY() - 9.0f),
                     t.insetPlaceholder);

    // Tastenhinweis
    const auto f = pb::sans (11.0f, ds::Weight::semiBold, false, 0.06f);
    const String kbd ((Platform::isMac ? String::fromUTF8 ("⌘ K") : L ("STRG K", "CTRL K")));
    const float kw = pb::textWidth (f, kbd) + 14.0f;
    const auto k = Rectangle<float> (kw, 22.0f).withPosition (r.getRight() - 10.0f - kw, r.getCentreY() - 11.0f);
    g.setColour (t.fh.fill);
    g.fillRoundedRectangle (k, 5.0f);
    g.setColour (t.insetPlaceholder);
    g.setFont (Font (f));
    g.drawText (kbd, k, Justification::centred);

    // Platzhalter (mit "…", wenn er nicht passt)
    if (editor.isEmpty())
    {
        g.setColour (t.insetPlaceholder);
        g.setFont (Font (pb::sans (14.0f)));
        g.drawText (placeholder, editor.getBounds().toFloat().translated (1.0f, 0.0f), Justification::centredLeft, true);
    }
}

void SearchField::resized()
{
    const float kw = pb::textWidth (pb::sans (11.0f, ds::Weight::semiBold, false, 0.06f), (Platform::isMac ? String::fromUTF8 ("⌘ K") : L ("STRG K", "CTRL K"))) + 14.0f;
    editor.setBounds (getLocalBounds().withTrimmedLeft (16 + 18 + 12).withTrimmedRight ((int) kw + 10 + 12));
}

//==============================================================================
FilterPill::FilterPill (StringArray opts, String l) : Button ("Filter"), options (std::move (opts)), label (std::move (l))
{
    setMouseCursor (MouseCursor::PointingHandCursor);
    onClick = [this] { showMenu(); };
}

void FilterPill::showMenu()
{
    PopupMenu menu;
    for (int i = 0; i < options.size(); ++i)
    {
        PopupMenu::Item item (options[i]);
        item.itemID = i + 1;
        item.isTicked = i == selected;
        item.isEnabled = counts.isEmpty() || i == 0 || counts[i] != "0";
        item.shortcutKeyDescription = counts[i];
        menu.addItem (std::move (item));
        if (i == 0 && options.size() > 1)
            menu.addSeparator();
    }

    open = true;
    repaint();
    SafePointer<FilterPill> sp (this);
    pb::showMenu (menu, this, [sp] (int r)
    {
        if (sp == nullptr) return;
        sp->open = false;
        sp->repaint();
        if (r <= 0) return;
        sp->selected = r - 1;
        if (sp->onChanged) sp->onChanged();
    }, jmax (pb::M::menuMinW, getWidth()));
}

void FilterPill::setOptions (const StringArray& opts)
{
    const auto current = getValue();
    options = opts;
    selected = jmax (0, options.indexOf (current));
    repaint();
}

int FilterPill::getIdealWidth() const
{
    const auto f = pb::sans (13.0f, ds::Weight::medium);
    float w = (float) pb::M::pillPadL + 14.0f + 8.0f + 8.0f + 12.0f + (float) pb::M::pillPadR;
    if (selected > 0 && label.isNotEmpty())
        w += pb::textWidth (f, label) + 8.0f + pb::textWidth (pb::sans (13.0f, ds::Weight::medium), getValue());
    else
        w += pb::textWidth (f, getValue());
    return (int) std::ceil (w) + 2;
}

void FilterPill::paintButton (Graphics& g, bool over, bool down)
{
    const auto& t = pb::T();
    auto r = getLocalBounds().toFloat().withSizeKeepingCentre ((float) getWidth(), (float) pb::M::pillH);
    const bool set = selected > 0;

    pb::paint::ctl (g, r, pb::M::pillRadius, down || open ? pb::paint::State::pressed : over ? pb::paint::State::hover : pb::paint::State::normal, set);

    auto content = r.withTrimmedLeft ((float) pb::M::pillPadL).withTrimmedRight ((float) pb::M::pillPadR);
    // Gesetzter Filter = an (primary), Schrift dann onPrimary
    const auto ink = set ? t.onPrimary : t.fh.textTitle;
    const auto soft = set ? t.onPrimary.withAlpha (0.75f) : t.fh.textLabel;
    pb::paint::icon (g, ds::Icon::filter, content.removeFromLeft (14.0f).withSizeKeepingCentre (14.0f, 14.0f), soft);
    content.removeFromLeft (8.0f);
    pb::paint::icon (g, ds::Icon::chevronDown, content.removeFromRight (12.0f).withSizeKeepingCentre (12.0f, 12.0f), soft);
    content.removeFromRight (8.0f);

    const auto f = pb::sans (13.0f, ds::Weight::medium);
    g.setFont (Font (f));
    g.setColour (ink);

    if (set && label.isNotEmpty())
    {
        const float lw = pb::textWidth (f, label) + 1.0f;
        g.drawText (label, content.removeFromLeft (lw), Justification::centredLeft);
        content.removeFromLeft (8.0f);
        g.setColour (soft);
        g.setFont (Font (pb::sans (13.0f, ds::Weight::medium)));
        g.drawText (getValue(), content, Justification::centredLeft, true);
    }
    else
        g.drawText (getValue(), content, Justification::centredLeft, true);

    if (hasKeyboardFocus (false))
        pb::paint::focusRing (g, r, pb::M::pillRadius);
}

//==============================================================================
PageBanner::PageBanner()
{
    for (auto* b : { &first, &second })
        addChildComponent (b);
    first.onClick = [this] { if (firstAction) firstAction(); };
    second.onClick = [this] { if (secondAction) secondAction(); };
    addChildComponent (close);
    close.setIconSize (14.0f);
    close.onClick = [this] { if (onClose) onClose(); };
}

void PageBanner::set (Colour d, const String& t, const String& x)
{
    dot = d;
    title = t;
    detail = x;
    repaint();
}

void PageBanner::setButtons (const String& primaryText, std::function<void()> primaryAction,
                             const String& secondaryText, std::function<void()> secondaryAction, bool primaryIsMain)
{
    first.setButtonText (primaryText);
    firstAction = std::move (primaryAction);
    first.setVisible (primaryText.isNotEmpty());
    if (primaryIsMain) ds::makePrimary (first); else ds::makeSecondary (first);

    second.setButtonText (secondaryText);
    secondAction = std::move (secondaryAction);
    second.setVisible (secondaryText.isNotEmpty());
    ds::makeSecondary (second);
    resized();
    repaint();
}

void PageBanner::resized()
{
    auto r = getLocalBounds().reduced (8, 0);
    if (close.isVisible())
    {
        close.setBounds (r.removeFromRight (pb::M::iconBtnSmall).withSizeKeepingCentre (pb::M::iconBtnSmall, pb::M::iconBtnSmall));
        r.removeFromRight (10);
    }
    for (auto* b : { &first, &second })
        if (b->isVisible())
        {
            const int w = pb::idealButtonWidth (*b);
            b->setBounds (r.removeFromRight (w).withSizeKeepingCentre (w, pb::M::btnH));
            r.removeFromRight (10);
        }
}

void PageBanner::paint (Graphics& g)
{
    const auto& t = pb::T();
    auto r = getLocalBounds().toFloat();
    pb::paint::surface (g, r, pb::M::bannerRadius, pb::paint::Elevation::banner);

    auto content = r.withTrimmedLeft (16.0f);
    float right = r.getRight() - 16.0f;
    for (auto* b : { &first, &second })
        if (b->isVisible()) right = jmin (right, (float) b->getX() - 12.0f);
    content.setRight (right);

    pb::paint::statusDot (g, { content.getX() + 3.0f, content.getCentreY() }, dot);
    content.removeFromLeft (18.0f);

    const auto tf = pb::sans (13.5f, ds::Weight::semiBold);
    const float tw = jmin (content.getWidth(), pb::textWidth (tf, title) + 2.0f);
    g.setColour (t.alu.textTitle);
    g.setFont (Font (tf));
    g.drawText (title, content.removeFromLeft (tw), Justification::centredLeft, true);
    content.removeFromLeft (12.0f);

    if (detail.isNotEmpty() && content.getWidth() > 40.0f)
    {
        g.setColour (t.alu.textLabel);
        g.setFont (Font (pb::sans (13.0f, ds::Weight::medium)));
        g.drawText (detail, content, Justification::centredLeft, true);
    }
}

//==============================================================================
SupportToast::SupportToast()
{
    setWantsKeyboardFocus (false);
    setMouseClickGrabsKeyboardFocus (false);

    supportButton.setButtonText (L ("Unterstützen", "Support"));
    ds::makeSecondary (supportButton);
    supportButton.onClick = [this] { dismiss(); if (onSupport) onSupport(); };

    laterButton.setButtonText (L ("Nicht jetzt", "Not now"));
    pb::makeLink (laterButton);
    laterButton.onClick = [this] { dismiss(); };

    close.setIconSize (14.0f);
    close.onClick = [this] { dismiss(); };

    for (auto* b : std::initializer_list<Button*> { &supportButton, &laterButton, &close })
    {
        addAndMakeVisible (b);
        b->setWantsKeyboardFocus (false);
        b->setMouseClickGrabsKeyboardFocus (false);
    }
}

void SupportToast::show (bool animate)
{
    remainingMs = support::autoHideSeconds * 1000;
    toFront (false);   // nach vorn, ohne Fokus
    if (animate)
    {
        setAlpha (0.0f);
        setVisible (true);
        Desktop::getInstance().getAnimator().animateComponent (this, getBounds(), 1.0f, 220, false, 1.0, 0.0);
    }
    else
    {
        setAlpha (1.0f);
        setVisible (true);
    }
    startTimer (250);
}

void SupportToast::dismiss()
{
    stopTimer();
    if (isVisible())
        Desktop::getInstance().getAnimator().fadeOut (this, 160);
    setVisible (false);
}

void SupportToast::timerCallback()
{
    if (isMouseOverOrDragging (true))
        return;   // beim Lesen nicht wegziehen
    remainingMs -= getTimerInterval();
    if (remainingMs <= 0)
        dismiss();
}

void SupportToast::resized()
{
    auto r = getLocalBounds().reduced (16, 14);
    close.setBounds (getWidth() - 8 - pb::M::iconBtnSmall, 8, pb::M::iconBtnSmall, pb::M::iconBtnSmall);
    auto row = r.removeFromBottom (pb::M::btnH);
    const int sw = pb::idealButtonWidth (supportButton);
    supportButton.setBounds (row.removeFromRight (sw));
    row.removeFromRight (12);
    const int lw = pb::idealButtonWidth (laterButton);
    laterButton.setBounds (row.removeFromRight (lw).withSizeKeepingCentre (lw, 22));
}

void SupportToast::paint (Graphics& g)
{
    const auto& t = pb::T();
    auto r = getLocalBounds().toFloat();
    pb::paint::surface (g, r, pb::M::bannerRadius, pb::paint::Elevation::popover);

    pb::paint::svgIcon (g, pb::icons::heart, { 16.0f, 15.0f, 18.0f, 18.0f }, t.alu.textLabel);

    const float x = 42.0f, w = r.getWidth() - x - 16.0f - (float) pb::M::iconBtnSmall;
    g.setColour (t.alu.textTitle);
    g.setFont (Font (pb::sans (13.5f, ds::Weight::semiBold)));
    g.drawText (L ("Faderhaus ist kostenlos.", "Faderhaus is free."), Rectangle<float> (x, 14.0f, w, 20.0f), Justification::centredLeft, true);

    g.setColour (t.alu.textLabel);
    g.setFont (Font (pb::sans (13.0f, ds::Weight::medium)));
    g.drawFittedText (L ("Wenn es dir hilft, kannst du das Projekt unterstützen.", "If it helps you, you can support the project."),
                      Rectangle<int> ((int) x, 34, (int) (r.getWidth() - x - 16.0f), 34), Justification::topLeft, 2, 1.0f);
}

//==============================================================================
DonateButton::DonateButton() : Button (L ("Spenden", "Donate"))
{
    setTooltip (L ("Projekt unterstützen", "Support the project"));
    setWantsKeyboardFocus (true);
}

Colour DonateButton::rose()
{
    return ds::isDark() ? Colour (0xfff08ba9) : Colour (0xffb83a60);
}

int DonateButton::idealWidth() const
{
    return (int) std::ceil (pb::textWidth (pb::sans (13.0f, ds::Weight::semiBold), getButtonText())) + 2 * 14 + 16 + 7;
}

void DonateButton::paintButton (Graphics& g, bool over, bool down)
{
    const auto& t = pb::T();
    auto r = getLocalBounds().toFloat();
    const float radius = r.getHeight() * 0.5f;
    pb::paint::ctl (g, r, radius, down ? pb::paint::State::pressed : over ? pb::paint::State::hover : pb::paint::State::normal);

    g.setColour (rose().withAlpha (0.45f));
    g.drawRoundedRectangle (r.reduced (0.5f), radius - 0.5f, 1.0f);

    auto content = r.reduced (14.0f, 0.0f);
    pb::paint::svgIcon (g, pb::icons::heart, content.removeFromLeft (16.0f).withSizeKeepingCentre (16.0f, 16.0f), rose(), 1.7f);
    content.removeFromLeft (7.0f);
    g.setColour (t.fh.textTitle);
    g.setFont (Font (pb::sans (13.0f, ds::Weight::semiBold)));
    g.drawText (getButtonText(), content, Justification::centredLeft, false);

    if (hasKeyboardFocus (false) && isShowing())
        pb::paint::focusRing (g, r, radius);
}
