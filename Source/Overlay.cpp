#include "Overlay.h"

using namespace juce;

//==============================================================================
OverlayLayer::OverlayLayer (std::unique_ptr<Component> c, bool withScrim) : content (std::move (c)), scrim (withScrim)
{
    setWantsKeyboardFocus (true);
    setInterceptsMouseClicks (true, true);
    addAndMakeVisible (*content);
}

void OverlayLayer::dismiss()
{
    if (onDismiss)
    {
        auto fn = onDismiss;   // kann diese Ebene löschen
        fn();
    }
}

void OverlayLayer::paint (Graphics& g)
{
    if (scrim)
        g.fillAll (pb::T().scrim);

    // Schatten und Rand der Fläche (der Inhalt selbst kann nicht über seinen Rand hinaus zeichnen)
    const bool dialog = dynamic_cast<ConfirmDialog*> (content.get()) != nullptr;
    pb::paint::surface (g, content->getBounds().toFloat(), dialog ? pb::M::dialogRadius : pb::M::popoverRadius,
                        dialog ? pb::paint::Elevation::dialog : pb::paint::Elevation::popover);
}

void OverlayLayer::resized()
{
    if (! contentBounds.isEmpty())
        content->setBounds (contentBounds);
    else
        content->setBounds (content->getBounds().withCentre (getLocalBounds().getCentre()));
}

void OverlayLayer::mouseDown (const MouseEvent& e)
{
    if (! content->getBounds().contains (e.getPosition()))
        dismiss();
}

bool OverlayLayer::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::escapeKey)
    {
        dismiss();
        return true;
    }
    return false;
}

//==============================================================================
namespace
{
    constexpr int bodyWidth = pb::M::dialogW - 2 * pb::M::dialogPad;
    const auto messageFont() { return pb::sans (14.0f); }
    constexpr int pathRowH = 20, pathPadY = 9;
}

ConfirmDialog::ConfirmDialog (Options o) : options (std::move (o))
{
    addAndMakeVisible (closeButton);
    closeButton.setIconSize (16.0f);
    closeButton.onClick = [this] { if (onClose) onClose(); else if (onResult) onResult (false); };

    cancelButton.setButtonText (options.cancelText);
    ds::makeSecondary (cancelButton);
    cancelButton.onClick = [this] { if (onResult) onResult (false); };
    cancelButton.setWantsKeyboardFocus (true);
    addAndMakeVisible (cancelButton);

    if (options.confirmText.isNotEmpty())
    {
        confirmButton.setButtonText (options.confirmText);
        if (options.dangerous) ds::makeNegative (confirmButton); else ds::makePrimary (confirmButton);
        confirmButton.onClick = [this] { if (onResult) onResult (true); };
        addAndMakeVisible (confirmButton);
    }

    if (options.checkText.isNotEmpty())
    {
        checkBox.setButtonText (options.checkText);
        checkBox.setToggleState (options.checked, dontSendNotification);
        addAndMakeVisible (checkBox);
    }

    setSize (pb::M::dialogW, getIdealHeight());
}

void ConfirmDialog::parentHierarchyChanged()
{
    // Fokus auf der sicheren Aktion
    if (isShowing())
        MessageManager::callAsync ([sp = SafePointer<ConfirmDialog> (this)] { if (sp != nullptr && sp->isShowing()) (sp->options.focusConfirm && sp->confirmButton.isVisible() ? sp->confirmButton : sp->cancelButton).grabKeyboardFocus(); });
}

int ConfirmDialog::getIdealHeight() const
{
    float h = (float) pb::M::dialogHeadH + 1.0f + 16.0f;
    h += pb::wrappedHeight (options.message, messageFont(), (float) bodyWidth);
    if (! options.paths.empty())
        h += 14.0f + (float) (pathPadY * 2 + pathRowH * (int) options.paths.size());
    if (options.note.isNotEmpty())
        h += 14.0f + pb::wrappedHeight (options.note, messageFont(), (float) bodyWidth);
    if (options.checkText.isNotEmpty())
        h += 14.0f + (float) pb::M::toggleH;
    h += 18.0f + (float) pb::M::btnH + 18.0f;
    return (int) std::ceil (h);
}

void ConfirmDialog::resized()
{
    auto r = getLocalBounds();
    auto head = r.removeFromTop (pb::M::dialogHeadH).reduced (12, 0);
    closeButton.setBounds (head.removeFromRight (pb::M::iconBtnSmall).withSizeKeepingCentre (pb::M::iconBtnSmall, pb::M::iconBtnSmall));

    auto foot = r.removeFromBottom (pb::M::btnH + 18).withTrimmedBottom (18).reduced (pb::M::dialogPad, 0);
    for (auto* b : { &confirmButton, &cancelButton })
        if (b->isVisible())
        {
            const int w = jmax (90, pb::idealButtonWidth (*b) + 12);
            b->setBounds (foot.removeFromRight (w));
            foot.removeFromRight (10);
        }

    if (checkBox.isVisible())
    {
        const int y = foot.getY() - 18 - pb::M::toggleH;
        checkBox.setBounds (pb::M::dialogPad, y, bodyWidth, pb::M::toggleH);
    }
}

void ConfirmDialog::paint (Graphics& g)
{
    const auto& t = pb::T();
    auto r = getLocalBounds().toFloat();
    pb::paint::surface (g, r, pb::M::dialogRadius, pb::paint::Elevation::dialog);

    // Kopf
    auto head = r.removeFromTop ((float) pb::M::dialogHeadH).reduced (16.0f, 0.0f);
    g.setColour (options.dangerous ? t.statusErr : t.accent);
    g.fillRoundedRectangle (head.getX(), head.getCentreY() - 10.0f, 4.0f, 20.0f, 2.0f);
    head.removeFromLeft (16.0f);
    head.removeFromRight ((float) pb::M::iconBtnSmall + 4.0f);
    g.setColour (t.alu.textTitle);
    g.setFont (Font (pb::sans (17.0f, ds::Weight::extraBold)));
    g.drawText (options.title, head, Justification::centredLeft, true);

    g.setColour (t.hairLo);
    g.fillRect (r.removeFromTop (1.0f));

    auto body = r.reduced ((float) pb::M::dialogPad, 0.0f).withTrimmedTop (16.0f);
    body.removeFromTop (pb::drawWrapped (g, options.message, messageFont(), t.alu.textTitle, body));

    if (! options.paths.empty())
    {
        body.removeFromTop (14.0f);
        auto well = body.removeFromTop ((float) (pathPadY * 2 + pathRowH * (int) options.paths.size()));
        pb::paint::well (g, well, 8.0f);
        auto rows = well.reduced (18.0f, (float) pathPadY);
        for (auto& [label, path] : options.paths)
        {
            auto row = rows.removeFromTop ((float) pathRowH);
            g.setColour (t.alu.scale);
            g.setFont (Font (pb::sans (12.5f, ds::Weight::medium, false, 0.02f)));
            g.drawText (pb::upper (label), row.removeFromLeft (110.0f), Justification::centredLeft);
            g.setColour (t.alu.readout);
            g.setFont (Font (pb::sans (13.0f, ds::Weight::medium)));
            g.drawText (path, row, Justification::centredRight, true);
        }
    }

    if (options.note.isNotEmpty())
    {
        body.removeFromTop (14.0f);
        pb::drawWrapped (g, options.note, messageFont(), t.textBody, body);
    }
}

//==============================================================================
namespace
{
    constexpr int foundRowH = 66, foundGroupH = 34, foundPillW = 236;
}

/** Auswahl rechts in einer Zeile: Pille mit Pfeil, Menü mit Häkchen (wie die Filter, aber ohne Filtersymbol und ohne
    "gesetzt"-Füllung - hier ist jede Wahl gleichrangig). */
class FoundPluginsDialog::ChoicePill : public juce::Button
{
public:
    ChoicePill (juce::StringArray opts, int sel) : Button ("Choice"), options (std::move (opts)), selected (sel)
    {
        setMouseCursor (MouseCursor::PointingHandCursor);
        setTitle (options[selected]);
        onClick = [this] { showChoices(); };
    }

    void showChoices()
    {
        PopupMenu menu;
        for (int i = 0; i < options.size(); ++i)
        {
            PopupMenu::Item item (options[i]);
            item.itemID = i + 1;
            item.isTicked = i == selected;
            menu.addItem (std::move (item));
        }
        open = true;
        repaint();
        SafePointer<ChoicePill> sp (this);
        pb::showMenu (menu, this, [sp] (int r)
        {
            if (sp == nullptr) return;
            sp->open = false;
            if (r > 0) { sp->selected = r - 1; sp->setTitle (sp->options[sp->selected]); if (sp->onChange) sp->onChange (sp->selected); }
            sp->repaint();
        });
    }

    std::function<void (int)> onChange;

    void paintButton (Graphics& g, bool over, bool down) override
    {
        const auto& t = pb::T();
        auto r = getLocalBounds().toFloat().withSizeKeepingCentre ((float) getWidth(), (float) pb::M::pillH);
        pb::paint::ctl (g, r, pb::M::pillRadius, down || open ? pb::paint::State::pressed : over ? pb::paint::State::hover : pb::paint::State::normal);
        auto content = r.withTrimmedLeft ((float) pb::M::pillPadL).withTrimmedRight ((float) pb::M::pillPadR);
        pb::paint::icon (g, ds::Icon::chevronDown, content.removeFromRight (12.0f).withSizeKeepingCentre (12.0f, 12.0f), t.fh.textLabel);
        content.removeFromRight (8.0f);
        g.setColour (t.fh.textTitle);
        g.setFont (Font (pb::sans (13.0f, ds::Weight::medium)));
        g.drawText (options[selected], content, Justification::centredLeft, true);
    }

private:
    juce::StringArray options;
    int selected = 0;
    bool open = false;
};

/** Die Zeilen (im Viewport). */
class FoundPluginsDialog::List : public juce::Component
{
public:
    explicit List (std::vector<Row>& r) : rows (r)
    {
        for (size_t i = 0; i < rows.size(); ++i)
        {
            auto* pill = pills.add (new ChoicePill (rows[i].choices, rows[i].choice));
            pill->onChange = [this, i] (int c) { rows[i].choice = c; };
            addAndMakeVisible (pill);
        }
        setSize (width - 2 * pb::M::dialogPad, idealHeight());
    }

    bool hasBothGroups() const
    {
        const auto clicked = std::count_if (rows.begin(), rows.end(), [] (const Row& r) { return r.clicked; });
        return clicked > 0 && clicked < (long long) rows.size();
    }

    int idealHeight() const
    {
        // Gruppenüberschrift nur, wenn es beide Gruppen gibt ("Außerdem gefunden")
        return (int) rows.size() * foundRowH + (hasBothGroups() ? foundGroupH : 0);
    }

    void resized() override
    {
        int y = 0;
        for (size_t i = 0; i < rows.size(); ++i)
        {
            if (hasBothGroups() && i > 0 && rows[i - 1].clicked && ! rows[i].clicked)
                y += foundGroupH;
            pills[(int) i]->setBounds (getWidth() - foundPillW, y + (foundRowH - pb::M::pillH) / 2, foundPillW, pb::M::pillH);
            y += foundRowH;
        }
    }

    void paint (Graphics& g) override
    {
        const auto& t = pb::T();
        float y = 0.0f;
        const float textW = (float) (getWidth() - foundPillW - 16);
        for (size_t i = 0; i < rows.size(); ++i)
        {
            const auto& row = rows[i];
            if (hasBothGroups() && i > 0 && rows[i - 1].clicked && ! row.clicked)
            {
                g.setColour (t.fh.textLabel);
                g.setFont (Font (pb::sans (12.5f, ds::Weight::semiBold)));
                g.drawText (L ("Außerdem gefunden", "Also found"), Rectangle<float> (0.0f, y + 12.0f, textW, 18.0f), Justification::centredLeft);
                y += (float) foundGroupH;
            }

            if (i > 0)
            {
                g.setColour (t.fh.line);
                g.fillRect (0.0f, y, (float) getWidth(), 1.0f);
            }

            g.setColour (t.fh.textTitle);
            g.setFont (Font (pb::sans (14.0f, ds::Weight::semiBold)));
            g.drawText (row.title, Rectangle<float> (0.0f, y + 10.0f, textW, 18.0f), Justification::centredLeft, true);

            g.setColour (row.warning ? t.statusUpd : t.fh.textBody);
            g.setFont (Font (pb::sans (12.5f, ds::Weight::medium)));
            g.drawText (row.detail, Rectangle<float> (0.0f, y + 28.0f, textW, 16.0f), Justification::centredLeft, true);

            g.setColour (t.fh.textLabel);
            g.setFont (Font (pb::sans (12.0f)));
            g.drawFittedText (row.path, Rectangle<int> (0, (int) y + 45, (int) textW, 15), Justification::centredLeft, 1, 1.0f);
            y += (float) foundRowH;
        }
    }

private:
    std::vector<Row>& rows;
    juce::OwnedArray<ChoicePill> pills;
};

FoundPluginsDialog::FoundPluginsDialog (String t, String m, std::vector<Row> r, String confirmText, int maxHeight)
    : title (std::move (t)), message (std::move (m)), rows (std::move (r))
{
    addAndMakeVisible (closeButton);
    closeButton.setIconSize (16.0f);
    closeButton.onClick = [this] { if (onResult) onResult (false, {}); };

    cancelButton.setButtonText (L ("Abbrechen", "Cancel"));
    ds::makeSecondary (cancelButton);
    cancelButton.onClick = [this] { if (onResult) onResult (false, {}); };
    addAndMakeVisible (cancelButton);

    confirmButton.setButtonText (confirmText);
    ds::makePrimary (confirmButton);
    confirmButton.onClick = [this]
    {
        std::vector<int> choices;
        for (auto& row : rows) choices.push_back (row.choice);
        if (onResult) onResult (true, choices);
    };
    addAndMakeVisible (confirmButton);

    list = std::make_unique<List> (rows);
    viewport.setViewedComponent (list.get(), false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (8);
    addAndMakeVisible (viewport);

    const int bodyW = width - 2 * pb::M::dialogPad;
    messageH = message.isEmpty() ? 0 : (int) std::ceil (pb::wrappedHeight (message, pb::sans (14.0f), (float) bodyW)) + 14;
    const int fixed = pb::M::dialogHeadH + 1 + 16 + messageH + 18 + pb::M::btnH + 18;
    setSize (width, jmin (maxHeight, fixed + list->idealHeight()));
}

FoundPluginsDialog::~FoundPluginsDialog()
{
    viewport.setViewedComponent (nullptr, false);
}

void FoundPluginsDialog::parentHierarchyChanged()
{
    if (isShowing())
        MessageManager::callAsync ([sp = SafePointer<FoundPluginsDialog> (this)] { if (sp != nullptr && sp->isShowing()) sp->confirmButton.grabKeyboardFocus(); });
}

void FoundPluginsDialog::resized()
{
    auto r = getLocalBounds();
    auto head = r.removeFromTop (pb::M::dialogHeadH).reduced (12, 0);
    closeButton.setBounds (head.removeFromRight (pb::M::iconBtnSmall).withSizeKeepingCentre (pb::M::iconBtnSmall, pb::M::iconBtnSmall));
    r.removeFromTop (1 + 16 + messageH);

    auto foot = r.removeFromBottom (pb::M::btnH + 18).withTrimmedBottom (18).reduced (pb::M::dialogPad, 0);
    for (auto* b : { &confirmButton, &cancelButton })
    {
        const int w = jmax (90, pb::idealButtonWidth (*b) + 12);
        b->setBounds (foot.removeFromRight (w));
        foot.removeFromRight (10);
    }

    viewport.setBounds (r.withTrimmedBottom (18).reduced (pb::M::dialogPad, 0));
    list->setSize (viewport.getWidth() - (list->idealHeight() > viewport.getHeight() ? 12 : 0), list->idealHeight());
}

void FoundPluginsDialog::paint (Graphics& g)
{
    const auto& t = pb::T();
    auto r = getLocalBounds().toFloat();
    pb::paint::surface (g, r, pb::M::dialogRadius, pb::paint::Elevation::dialog);

    auto head = r.removeFromTop ((float) pb::M::dialogHeadH).reduced (16.0f, 0.0f);
    g.setColour (t.accent);
    g.fillRoundedRectangle (head.getX(), head.getCentreY() - 10.0f, 4.0f, 20.0f, 2.0f);
    head.removeFromLeft (16.0f);
    head.removeFromRight ((float) pb::M::iconBtnSmall + 4.0f);
    g.setColour (t.alu.textTitle);
    g.setFont (Font (pb::sans (17.0f, ds::Weight::extraBold)));
    g.drawText (title, head, Justification::centredLeft, true);

    g.setColour (t.hairLo);
    g.fillRect (r.removeFromTop (1.0f));

    if (message.isNotEmpty())
        pb::drawWrapped (g, message, pb::sans (14.0f), t.alu.textTitle, r.reduced ((float) pb::M::dialogPad, 0.0f).withTrimmedTop (16.0f));
}
