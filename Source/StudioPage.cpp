#include "StudioPage.h"
#include "Installer.h"
#include "Platform.h"

using namespace juce;

namespace
{
    String u (const char* s) { return String::fromUTF8 (s); }

    constexpr int pad = pb::M::pagePadX, filterTop = 113, gridTop = 204, tileHeight = 201, gap = pb::M::gridGap, maxColumns = 12;

    /** VST3-Bundle auslesen: Hersteller, Kategorie, Vorschaubild. */
    StudioPage::Plugin readVst3 (const File& bundle)
    {
        StudioPage::Plugin p;
        p.file = bundle;
        p.format = "VST3";
        p.name = bundle.getFileNameWithoutExtension();

        const auto resources = bundle.getChildFile ("Contents").getChildFile ("Resources");
        const auto info = resources.getChildFile ("moduleinfo.json");

        if (info.existsAsFile())
        {
            const auto json = JSON::parse (info.loadFileAsString());
            p.vendor = json["Factory Info"]["Vendor"].toString();

            if (auto* classes = json["Classes"].getArray())
                for (auto& c : *classes)
                    if (c["Category"].toString() == "Audio Module Class")
                    {
                        if (c["Name"].toString().isNotEmpty())   p.name = c["Name"].toString();
                        if (c["Vendor"].toString().isNotEmpty()) p.vendor = c["Vendor"].toString();

                        if (auto* sub = c["Sub Categories"].getArray())
                            for (auto& s : *sub)
                                if (s.toString() != "Fx" && s.toString() != "Instrument")
                                {
                                    p.category = s.toString();
                                    break;
                                }

                        if (p.category.isEmpty())
                            if (auto* sub = c["Sub Categories"].getArray(); sub != nullptr && ! sub->isEmpty())
                                p.category = sub->getFirst().toString();
                        break;
                    }
        }

        // Vorschaubild (VST3-Snapshot), klein gerechnet
        const auto snaps = resources.getChildFile ("Snapshots").findChildFiles (File::findFiles, false, "*.png");
        File best;
        for (auto& f : snaps)
            if (best == File() || ! f.getFileName().containsIgnoreCase ("2.0x"))
                best = f;

        if (best.existsAsFile())
        {
            auto img = ImageFileFormat::loadFrom (best);
            if (img.isValid())
            {
                const float scale = jmin (1.0f, 360.0f / (float) jmax (img.getWidth(), img.getHeight()));
                p.icon = scale < 1.0f ? img.rescaled (jmax (1, roundToInt ((float) img.getWidth() * scale)),
                                                      jmax (1, roundToInt ((float) img.getHeight() * scale)),
                                                      Graphics::highResamplingQuality)
                                      : img;
            }
        }

        return p;
    }

    /** Farbe je Hersteller (aus dem Namen), hell genug für den dunklen Buchstaben darauf. */
    Colour colourFor (const String& vendor)
    {
        const Colour palette[] = { Colour (0xff3fa9ff), Colour (0xfff5a524), Colour (0xffe0569b), Colour (0xff4cc9a6),
                                   Colour (0xff8c93ff), Colour (0xffff7a59), Colour (0xffa3e635), Colour (0xff22b8c8) };
        return palette[(size_t) ((uint32) vendor.hashCode() % std::size (palette))];
    }
}

//==============================================================================
StudioPage::StudioPage() : Thread ("Studio Elements")
{
    addAndMakeVisible (formatFilter);
    addAndMakeVisible (vendorFilter);
    addAndMakeVisible (rescanButton);
    addChildComponent (resetLink);

    formatFilter.onChanged = [this] { filtersChanged(); };
    vendorFilter.onChanged = [this] { filtersChanged(); };
    pb::setIcon (rescanButton, ds::Icon::refresh);
    rescanButton.onClick = [this] { rescan (ours); };
    pb::makeLink (resetLink);
    resetLink.setMouseCursor (MouseCursor::PointingHandCursor);
    resetLink.onClick = [this] { formatFilter.reset(); vendorFilter.reset(); filtersChanged(); };
}

void StudioPage::filtersChanged()
{
    resetLink.setVisible (formatFilter.getSelected() > 0 || vendorFilter.getSelected() > 0);
    resized();
    repaint();
    if (onLayoutChanged) onLayoutChanged();
}

StudioPage::~StudioPage()
{
    stopThread (5000);
}

void StudioPage::rescan (std::map<String, String> ourBundles)
{
    ours = std::move (ourBundles);

    if (isThreadRunning())
        return;

    scanning = true;
    repaint();
    startThread (Thread::Priority::low);
}

void StudioPage::run()
{
    std::vector<Plugin> found;
    std::set<String> seen;

    // 1. VST3-Ordner
    const File folders[] = {
        Installer::getVst3Folder(),                     // wohin Faderhaus installiert (auch ein eigener Ordner)
       #if JUCE_LINUX
        Installer::getDefaultVst3Folder().getParentDirectory(),   // ~/.vst3
        File ("/usr/lib/vst3"), File ("/usr/local/lib/vst3"),
       #elif JUCE_MAC
        Installer::getDefaultVst3Folder().getParentDirectory(),   // ~/Library/Audio/Plug-Ins/VST3
        File ("/Library/Audio/Plug-Ins/VST3"),
       #else
        File ("C:\\Program Files\\Common Files\\VST3"), // Standard aller DAWs, inkl. Unterordner
       #endif
        Installer::getOldVst3Folder(),                  // alte Faderhaus-Installationen
    };

    for (auto& folder : folders)
    {
        if (! folder.isDirectory())
            continue;

        for (const auto& entry : RangedDirectoryIterator (folder, true, "*.vst3", File::findFilesAndDirectories))
        {
            if (threadShouldExit())
                return;

            const auto f = entry.getFile();

            // keine Bundles innerhalb von Bundles (Contents/x86_64-win/...vst3)
            if (f.getFullPathName().containsIgnoreCase (".vst3" + File::getSeparatorString()))
                continue;

            const auto key = f.getFileName().toLowerCase();
            if (seen.count (key) > 0)
                continue;

            seen.insert (key);
            found.push_back (readVst3 (f));
        }
    }

    // 2. VST2-Ordner (*.dll) - der Name ist der Dateiname, Hersteller kommt ggf. aus der Liste von Vocal Chain
    for (auto& folder : vst2Folders)
    {
        if (! folder.isDirectory())
            continue;

        for (const auto& entry : RangedDirectoryIterator (folder, true, Platform::isMac ? "*.vst" : Platform::isLinux ? "*.so" : "*.dll",
                                                            Platform::isMac ? File::findDirectories : File::findFiles))
        {
            if (threadShouldExit())
                return;

            const auto f = entry.getFile();
            const auto key = f.getFileName().toLowerCase();
            if (seen.count (key) > 0)
                continue;

            seen.insert (key);
            Plugin p;
            p.name = f.getFileNameWithoutExtension();
            p.format = "VST2";
            p.file = f;
            found.push_back (p);
        }
    }

    // 3. Plugin-Liste von Vocal Chain (auch VST2, mit Hersteller)
    const auto vcSettings = File::getSpecialLocation (File::userApplicationDataDirectory)
                                .getChildFile ("VocalChainHost").getChildFile ("VocalChainHost.settings");

    if (auto xml = XmlDocument::parse (vcSettings))
        for (auto* v : xml->getChildWithTagNameIterator ("VALUE"))
            if (v->getStringAttribute ("name") == "pluginList")
                if (auto* list = v->getChildElement (0))
                    for (auto* pl : list->getChildWithTagNameIterator ("PLUGIN"))
                    {
                        const File file (pl->getStringAttribute ("file"));
                        const auto format = pl->getStringAttribute ("format");
                        const auto key = file.getFileName().toLowerCase();

                        // VST3-Plugins aus der Liste ergänzen nur den Hersteller
                        bool merged = false;
                        for (auto& p : found)
                            if (p.file.getFileName().equalsIgnoreCase (file.getFileName()))
                            {
                                if (p.vendor.isEmpty()) p.vendor = pl->getStringAttribute ("manufacturer");
                                if (p.category.isEmpty()) p.category = pl->getStringAttribute ("category");
                                merged = true;
                            }

                        if (merged || seen.count (key) > 0 || ! file.exists())
                            continue;

                        seen.insert (key);
                        Plugin p;
                        p.name = pl->getStringAttribute ("name");
                        p.vendor = pl->getStringAttribute ("manufacturer");
                        p.category = pl->getStringAttribute ("category");
                        p.format = format == "VST" ? String ("VST2") : format;
                        p.file = file;

                        if (format == "VST3" && file.isDirectory())
                        {
                            auto rich = readVst3 (file);
                            p.icon = rich.icon;
                            if (p.vendor.isEmpty()) p.vendor = rich.vendor;
                        }

                        found.push_back (p);
                    }

    for (auto& p : found)
    {
        if (p.vendor.isEmpty())
            p.vendor = L ("Unbekannt", "Unknown");

        // "Fx|Pitch Shift" -> "Pitch Shift", "Instrument|Synth" -> "Synth"
        StringArray parts = StringArray::fromTokens (p.category, "|", {});
        parts.trim();
        if (parts.size() > 1)
        {
            parts.removeString ("Fx");
            parts.removeString ("Instrument");
        }
        p.category = parts.joinIntoString (String::fromUTF8 (" · "));

        for (auto& [bundle, id] : ours)
            if (p.file.getFileName().equalsIgnoreCase (bundle))
                p.ourProductId = id;
    }

    std::sort (found.begin(), found.end(), [] (const Plugin& a, const Plugin& b)
    {
        return a.name.compareIgnoreCase (b.name) < 0;
    });

    MessageManager::callAsync ([sp = SafePointer<StudioPage> (this), found]
    {
        if (sp == nullptr)
            return;

        sp->plugins = found;
        sp->scanning = false;

        StringArray v;
        for (auto& p : found)
            v.addIfNotAlreadyThere (p.vendor);
        v.sortNatural();
        v.insert (0, L ("Alle Hersteller", "All vendors"));
        sp->vendorFilter.setOptions (v);

        sp->scannedOnce = true;
        sp->layoutTiles();
        sp->repaint();
        if (sp->onLayoutChanged)
            sp->onLayoutChanged();
        if (sp->onScanFinished)
            sp->onScanFinished();
    });
}

int StudioPage::countFormat (const String& format) const
{
    return (int) std::count_if (plugins.begin(), plugins.end(), [&format] (const Plugin& p) { return p.format == format; });
}

void StudioPage::setSearch (const String& text)
{
    search = text.trim();
    layoutTiles();
    repaint();
}

std::vector<int> StudioPage::visible() const
{
    std::vector<int> v;

    for (int i = 0; i < (int) plugins.size(); ++i)
    {
        const auto& p = plugins[(size_t) i];
        if (formatFilter.getSelected() > 0 && p.format != formatFilter.getValue()) continue;
        if (vendorFilter.getSelected() > 0 && p.vendor != vendorFilter.getValue()) continue;
        if (search.isNotEmpty() && ! (p.name + " " + p.vendor + " " + p.category).containsIgnoreCase (search)) continue;
        v.push_back (i);
    }

    return v;
}

int StudioPage::getIdealHeight (int width) const
{
    const int inner = width - 2 * pad;
    const int columns = jlimit (1, maxColumns, (inner + gap) / (pb::M::studioMinW + gap));
    const int n = scanning && plugins.empty() ? columns * 2 : (int) visible().size();
    const int rows = jmax (1, (n + columns - 1) / columns);
    return gridTop + rows * (tileHeight + gap) - gap + pb::M::pagePadBottom;
}

void StudioPage::layoutTiles()
{
    tileBounds.clear();
    tileIndex = visible();

    const int inner = getWidth() - 2 * pad;
    const int columns = jlimit (1, maxColumns, (inner + gap) / (pb::M::studioMinW + gap));
    const int w = (inner - (columns - 1) * gap) / columns;

    const int n = scanning && plugins.empty() ? columns * 2 : (int) tileIndex.size();   // Laden: Platzhalter
    for (int k = 0; k < n; ++k)
        tileBounds.push_back ({ pad + (k % columns) * (w + gap), gridTop + (k / columns) * (tileHeight + gap), w, tileHeight });
}

void StudioPage::resized()
{
    auto filters = Rectangle<int> (pad, filterTop, getWidth() - 2 * pad, pb::M::pillH);

    const int rw = pb::idealButtonWidth (rescanButton) + 12;
    rescanButton.setBounds (filters.removeFromRight (rw));
    filters.removeFromRight (16);
    countsArea = filters.removeFromRight (jmin (filters.getWidth() / 3, 200));

    formatFilter.setBounds (filters.removeFromLeft (formatFilter.getIdealWidth()));
    filters.removeFromLeft (16);
    vendorFilter.setBounds (filters.removeFromLeft (jmin (filters.getWidth(), vendorFilter.getIdealWidth())));
    filters.removeFromLeft (26);
    if (resetLink.isVisible())
        resetLink.setBounds (filters.removeFromLeft (pb::idealButtonWidth (resetLink) + 4).withSizeKeepingCentre (pb::idealButtonWidth (resetLink) + 4, 24));

    layoutTiles();
}

namespace
{
    /** Mini-Vorschau eines eigenen Plugins: kleines Gehäuse mit Kennstreifen, Display mit Glyph, vier Reglern. */
    void drawMiniPlugin (Graphics& g, Rectangle<float> area, Colour pc, const String& id)
    {
        auto thumb = area.withSizeKeepingCentre (area.getWidth() * 0.70f, area.getHeight() * 0.62f);
        Path p;
        p.addRoundedRectangle (thumb, 6.0f);
        pb::paint::cachedShadow (g, p, Colours::black.withAlpha (0.5f), 14, { 0, 6 });
        g.setGradientFill (ColourGradient (Colour (0xff3a3d42), 0.0f, thumb.getY(), Colour (0xff1e2023), 0.0f, thumb.getBottom(), false));
        g.fillPath (p);
        g.setColour (Colours::white.withAlpha (0.06f));
        g.strokePath (p, PathStrokeType (1.0f));

        g.setColour (pc);
        g.fillRoundedRectangle (thumb.getX() + 7.0f, thumb.getY() + 7.0f, 3.0f, 10.0f, 1.5f);

        auto display = Rectangle<float> (thumb.getX() + thumb.getWidth() * 0.08f, thumb.getY() + thumb.getHeight() * 0.36f,
                                         thumb.getWidth() * 0.84f, thumb.getHeight() * 0.3f);
        g.setColour (Colour (0xff0d0e10));
        g.fillRoundedRectangle (display, 3.0f);
        if (const auto& gp = pb::productGlyph (id); ! gp.isEmpty())
            pb::paint::glyph (g, gp, Rectangle<float> (16.0f, 16.0f).withCentre (display.getCentre()), pc, 1.6f);

        const float knob = jmin (10.0f, thumb.getHeight() * 0.16f), y = thumb.getBottom() - knob * 0.5f - thumb.getHeight() * 0.1f;
        for (int i = 0; i < 4; ++i)
        {
            const float x = thumb.getX() + thumb.getWidth() * (0.18f + 0.213f * (float) i);
            g.setColour (Colour (0xff111214));
            g.fillEllipse (Rectangle<float> (knob, knob).withCentre ({ x, y }));
            g.setColour (Colours::white.withAlpha (0.45f));
            g.drawEllipse (Rectangle<float> (knob, knob).withCentre ({ x, y }).reduced (0.75f), 1.2f);
        }
    }
}

void StudioPage::paint (Graphics& g)
{
    const auto& t = pb::T();

    g.setColour (t.alu.textTitle);
    g.setFont (Font (pb::sans (26.0f, ds::Weight::extraBold, false, -0.005f)));
    g.drawText ("Studio Elements", Rectangle<int> (pad, 20, getWidth() - 2 * pad, 34), Justification::centredLeft, true);

    auto sub = Rectangle<float> ((float) pad, 58.0f, (float) (getWidth() - 2 * pad), 22.0f);
    const auto n = (int) tileIndex.size();
    if (scanning)
    {
        // Laden: Statuszeile mit Punkt accent
        pb::paint::statusDot (g, { sub.getX() + 3.0f, sub.getCentreY() }, t.accent);
        sub.removeFromLeft (14.0f);
    }
    g.setColour (t.textMuted);
    g.setFont (Font (pb::sans (14.0f)));
    g.drawText (scanning ? L ("Lese die Plugins auf diesem PC ein …", "Reading the plugins on this PC …")
                         : String ((int) plugins.size()) + (plugins.size() == 1 ? " Plugin" : " Plugins")
                               + L (" auf diesem PC – VST3-Ordner und die Plugin-Liste von Vocal Chain", " on this PC – VST3 folders and Vocal Chain's plugin list"),
                sub, Justification::centredLeft, true);

    // Zähler als Text
    g.setColour (t.textBody);
    g.setFont (Font (pb::sans (13.0f, ds::Weight::semiBold, true)));
    g.drawText (String (countFormat ("VST3")) + " VST3" + u (" · ") + String (countFormat ("VST2")) + " VST2", countsArea,
                Justification::centredRight, true);

    pb::paint::hair (g, (float) pad, (float) (getWidth() - pad), (float) (gridTop - 22));

    for (int k = 0; k < (int) tileBounds.size(); ++k)
    {
        auto r = tileBounds[(size_t) k].toFloat();

        if (k >= (int) tileIndex.size())
        {
            // Platzhalter beim Einlesen
            pb::paint::card (g, r);
            pb::paint::well (g, r.removeFromTop ((float) pb::M::studioImageH).reduced (1.0f, 0.0f).withTrimmedTop (1.0f), pb::M::cardRadius - 1.0f, true);
            auto b = r.reduced (22.0f, 14.0f);
            pb::paint::skeleton (g, b.removeFromTop (14.0f).withWidth (b.getWidth() * 0.7f));
            b.removeFromTop (10.0f);
            pb::paint::skeleton (g, b.removeFromTop (11.0f).withWidth (b.getWidth() * 0.45f));
            continue;
        }

        const auto& pl = plugins[(size_t) tileIndex[(size_t) k]];
        pb::paint::card (g, r, hovered == k);

        auto art = r.removeFromTop ((float) pb::M::studioImageH).reduced (1.0f, 0.0f).withTrimmedTop (1.0f);
        const auto pc = pl.ourProductId.isNotEmpty() ? ourColours[pl.ourProductId] : colourFor (pl.vendor);
        pb::paint::well (g, art, pb::M::cardRadius - 1.0f, true);
        {
            Graphics::ScopedSaveState s (g);
            Path clip;
            clip.addRoundedRectangle (art.getX(), art.getY(), art.getWidth(), art.getHeight(), pb::M::cardRadius - 1.0f, pb::M::cardRadius - 1.0f, true, true, false, false);
            g.reduceClipRegion (clip);
            const auto c = Point<float> (art.getCentreX(), art.getBottom());
            g.addTransform (AffineTransform::scale (1.0f, 1.5f, c.x, c.y));
            g.setGradientFill (ColourGradient (pc.withAlpha (0.16f), c, pc.withAlpha (0.0f), c.translated (art.getWidth() * 0.42f, 0.0f), true));
            g.fillRect (art.expanded (0.0f, art.getHeight()));
        }

        if (pl.ourProductId.isNotEmpty())
            drawMiniPlugin (g, art, pc, pl.ourProductId);
        else
        {
            // Buchstabe auf Herstellerfarbe (keine fremden Logos)
            const auto tile = Rectangle<float> (46.0f, 46.0f).withCentre (art.getCentre());
            g.setColour (pc);
            g.fillRoundedRectangle (tile, 11.0f);
            g.setColour (Colours::white.withAlpha (0.3f));
            g.fillRect (tile.getX() + 6.0f, tile.getY() + 0.5f, tile.getWidth() - 12.0f, 1.0f);
            g.setColour (Colour (0xff0b0c0e));
            g.setFont (Font (pb::sans (22.0f, ds::Weight::extraBold)));
            g.drawText (pl.vendor.substring (0, 1).toUpperCase(), tile, Justification::centred);
        }

        auto text = r.reduced ((float) pb::M::cardPadX + 8.0f, 0.0f).withTrimmedTop (12.0f);
        pb::drawProductName (g, pl.name, text.removeFromTop (18.0f), pb::sans (15.0f, ds::Weight::bold), t.alu.textTitle);
        text.removeFromTop (5.0f);
        g.setColour (t.textMuted);
        g.setFont (Font (pb::sans (12.5f)));
        g.drawText (pl.vendor, text.removeFromTop (18.0f), Justification::centredLeft, true);
        text.removeFromTop (7.0f);

        auto row = text.removeFromTop (18.0f);
        const auto ff = pb::sans (11.0f, ds::Weight::bold, false, 0.06f);
        g.setColour (t.textBody);
        g.setFont (Font (ff));
        const float fw = pb::textWidth (ff, pl.format) + 2.0f;
        g.drawText (pl.format, row.removeFromLeft (fw), Justification::centredLeft);
        if (pl.category.isNotEmpty())
        {
            row.removeFromLeft (10.0f);
            g.setColour (t.textMuted);
            g.setFont (Font (pb::sans (12.5f)));
            g.drawText (pl.category, row, Justification::centredLeft, true);
        }
    }

    if (! scanning && tileIndex.empty())
    {
        // Leer: gestrichelte Kachel + Satz
        const auto e = Rectangle<float> ((float) pad, (float) gridTop, (float) (getWidth() - 2 * pad), 92.0f);
        pb::paint::dashed (g, e, pb::M::cardRadius, t.alu.textDisabled);
        g.setColour (t.textMuted);
        g.setFont (Font (pb::sans (13.5f, ds::Weight::semiBold)));
        g.drawText (plugins.empty() ? L ("Keine Plugins gefunden – „Neu einlesen“ sucht in den VST3- und VST2-Ordnern.", "No plugins found – “Rescan” searches the VST3 and VST2 folders.")
                                    : L ("Keine Plugins für diese Filter.", "No plugins for these filters."), e.reduced (20.0f, 0.0f), Justification::centred, true);
    }
}

void StudioPage::mouseUp (const MouseEvent& e)
{
    // Klick: Plugin im Explorer zeigen
    for (int k = 0; k < (int) tileIndex.size() && k < (int) tileBounds.size(); ++k)
        if (tileBounds[(size_t) k].contains (e.getPosition()) && e.mouseWasClicked())
            plugins[(size_t) tileIndex[(size_t) k]].file.revealToUser();
}

void StudioPage::mouseMove (const MouseEvent& e)
{
    int now = -1;
    for (int k = 0; k < (int) tileIndex.size() && k < (int) tileBounds.size(); ++k)
        if (tileBounds[(size_t) k].contains (e.getPosition()))
            now = k;

    if (now != hovered)
    {
        hovered = now;
        setMouseCursor (now >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
        setTooltip (now >= 0 ? plugins[(size_t) tileIndex[(size_t) now]].file.getFullPathName() + L ("\nKlick: im Ordner zeigen", "\nClick: show in folder") : String());
        repaint();
    }
}

void StudioPage::mouseExit (const MouseEvent&)
{
    hovered = -1;
    repaint();
}
