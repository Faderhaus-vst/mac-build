#include "HelpPage.h"
#include "Distribution.h"
#include "Platform.h"

using namespace juce;

namespace
{
    String u (const char* s) { return String::fromUTF8 (s); }

    constexpr int padX = pb::M::pagePadX, titleTop = 20, cardsTop = 93, rowHeight = 52, rowGap = 10, maxWidth = 842;
    constexpr int bodyLeft = 46, bodyRight = 16, actionsGap = 14;

    FontOptions answerFont() { return pb::sans (13.5f); }
}

//==============================================================================
HelpPage::HelpPage (Kind k) : kind (k)
{
    const auto settings = [this] { if (onOpenSettings) onOpenSettings(); };
    const auto url = [this] (const char* link) { return [this, link] { if (onOpenUrl) onOpenUrl (link); }; };

    if (kind == Kind::licenses)
    {
        // Lizenzen (geprüft an den Repos: LICENSE der Org-Repos = AGPL-3.0, libs/, Schrift-Ordner mit OFL-Dateien)
        items = {
            { L ("Was du darfst", "What you may do"),
              L ("Faderhaus, alle FH-Plugins und alle Apps sind kostenlos und Open Source. Du darfst sie frei nutzen – privat und kommerziell, auch für Musik, die du veröffentlichst oder verkaufst.\n\nAlles, was du damit machst – Songs, Aufnahmen, Exporte, Presets – gehört dir. Es gibt keine Abgaben und keine Pflicht, Faderhaus zu nennen.\n\nDer Quellcode liegt öffentlich auf GitHub (Faderhaus-vst).",
                 "Faderhaus, all FH plugins and all apps are free and open source. You may use them freely – privately and commercially, including for music you release or sell.\n\nEverything you make with them – songs, recordings, exports, presets – belongs to you. There are no fees and no obligation to credit Faderhaus.\n\nThe source code is public on GitHub (Faderhaus-vst)."),
              "license lizenz frei free open source kommerziell commercial",
              { { L ("Faderhaus auf GitHub", "Faderhaus on GitHub"), ds::Icon::external, [this] { if (onOpenUrl) onOpenUrl (dist::profileUrl()); } } } },

            { L ("Unsere Lizenz: GNU AGPLv3", "Our license: GNU AGPLv3"),
              L ("Unser eigener Code steht unter der GNU Affero General Public License, Version 3 (AGPLv3).\n\nFür dich heißt das: Du darfst alles frei nutzen, kopieren und weitergeben. Wer den Code verändert und das Ergebnis weitergibt oder als Online-Dienst anbietet, muss den veränderten Quellcode ebenfalls unter der AGPLv3 offenlegen. Deine Musik und deine Presets betrifft das nicht.",
                 "Our own code is licensed under the GNU Affero General Public License, version 3 (AGPLv3).\n\nFor you this means: you may use, copy and share everything freely. Anyone who modifies the code and distributes the result or offers it as an online service must also publish the modified source code under the AGPLv3. This does not affect your music or your presets."),
              "agpl gpl license lizenz",
              { { L ("Volltext der AGPLv3", "Full text of the AGPLv3"), ds::Icon::external, url ("https://www.gnu.org/licenses/agpl-3.0.html") } } },

            { L ("Verwendete Komponenten", "Third-party components"),
              u ("• JUCE (Raw Material Software) – AGPLv3 – alle Plugins und Apps\n"
                 "• VST3 SDK (Steinberg Media Technologies) – MIT-Lizenz – alle Plugins\n"
                 "• Zstandard (Meta Platforms) – BSD-Lizenz – diese App (Serum-2-Presets lesen)\n"
                 "• Source Sans 3 (Adobe) – SIL Open Font License 1.1 – Schrift dieser App, der FH-Plugins und Apps\n"
                 "• Manrope – SIL Open Font License 1.1 – FH Hummingbird\n"
                 "• Windows.Devices.Midi2 (Microsoft) – MIT-Lizenz – FH Hummingbird\n"
                 "• Barlow Condensed, Orbitron, Pacifico, Share Tech Mono, VT323 – SIL Open Font License 1.1 – FH Microwave\n"
                 "• CLAP JUCE Extensions (Paul Walker) – MIT-Lizenz – FH Microwave\n"
                 "• Archivo, Barlow Condensed, JetBrains Mono – SIL Open Font License 1.1 – FH ShuffleFX\n"
                 "• FST (IEM, IOhannes m zmölnig) – GPLv3 – Vocal Chain"),
              "juce vst3 sdk zstd zstandard bsd serum font schrift ofl mit gpl midi2 fst clap",
              { { "JUCE", ds::Icon::external, url ("https://github.com/juce-framework/JUCE/blob/master/LICENSE.md") },
                { "VST3 SDK", ds::Icon::external, url ("https://github.com/steinbergmedia/vst3sdk/blob/master/LICENSE.txt") },
                { "SIL OFL 1.1", ds::Icon::external, url ("https://openfontlicense.org") } } },

            { L ("Marken", "Trademarks"),
              L ("VST ist eine Marke der Steinberg Media Technologies GmbH, eingetragen in Europa und anderen Ländern. Faderhaus steht in keiner Verbindung zu Steinberg.",
                 "VST is a trademark of Steinberg Media Technologies GmbH, registered in Europe and other countries. Faderhaus is not affiliated with Steinberg."),
              "vst steinberg marke trademark", {} },

            { L ("Datenschutz", "Privacy policy"),
              L ("Die Datenschutzerklärung folgt hier in Kürze.", "The privacy policy will follow here soon."),
              "datenschutz privacy", {} },
        };
        items[0].open = true;
        items[1].open = true;
        // Fußzeile mit "Problem melden" gibt es hier nicht
        return;
    }

    items = {
        { L ("Faderhaus sagt „Token ungültig oder abgelaufen“", "Faderhaus says “Token invalid or expired”"),
          L ("Den Token auf GitHub neu erstellen (Einstellungen > Developer settings > Fine-grained tokens), Repository access: „All repositories“, Permissions: Contents = Read-only. Direkt nach dem Erstellen komplett kopieren – GitHub zeigt ihn nur einmal – und in Faderhaus unter Einstellungen einfügen und speichern. Faderhaus prüft ihn sofort.", "Create the token again on GitHub (Settings > Developer settings > Fine-grained tokens), Repository access: “All repositories”, Permissions: Contents = Read-only. Copy it completely right after creating it – GitHub only shows it once – then paste and save it in Faderhaus under Settings. Faderhaus checks it right away."), L ("github token", "github token invalid expired"),
          { { L ("Zu den Einstellungen", "Go to Settings"), ds::Icon::settings, settings },
            { L ("Neuen Token erstellen", "Create new token"), ds::Icon::external, url ("https://github.com/settings/personal-access-tokens/new") } } },

        { L ("Ein Produkt zeigt „Kein Zugriff“", "A product shows “No access”"),
          L ("Der Token sieht dieses Repo nicht. Auf GitHub beim Token unter „Repository access“ das Repo hinzufügen (oder „All repositories“ wählen), dann oben bei den Benachrichtigungen „Jetzt prüfen“.", "The token can't see this repo. On GitHub, add the repo to the token under “Repository access” (or choose “All repositories”), then click “Check now” in the notifications at the top."), L ("github zugriff repo", "github access repo"),
          { { L ("Token bearbeiten", "Edit token"), ds::Icon::external, url ("https://github.com/settings/personal-access-tokens") } } },

        { L ("Ein Plugin wird in meiner DAW nicht angezeigt", "A plugin doesn't show up in my DAW"),
          Platform::isMac
              ? L ("Faderhaus installiert VST3-Plugins nach ~/Library/Audio/Plug-Ins/VST3/Faderhaus – diesen Ordner durchsucht jede DAW, die VST3 kann. Für Logic Pro und GarageBand installiert Faderhaus dazu die Audio Unit nach ~/Library/Audio/Plug-Ins/Components (Einstellungen › Plugin-Formate); danach Logic oder GarageBand neu starten. Die DAW einmal neu nach Plugins suchen lassen. Hast du in den Einstellungen einen eigenen Ordner gewählt, muss die DAW ihn kennen.",
                   "Faderhaus installs VST3 plugins to ~/Library/Audio/Plug-Ins/VST3/Faderhaus – every DAW with VST3 support scans this folder. For Logic Pro and GarageBand, Faderhaus also installs the Audio Unit to ~/Library/Audio/Plug-Ins/Components (Settings › Plugin formats); restart Logic or GarageBand afterwards. Let your DAW rescan its plugins once. If you chose your own folder in Settings, the DAW needs to know it.")
          : Platform::isLinux
              ? L ("Faderhaus installiert VST3-Plugins nach ~/.vst3/Faderhaus – diesen Ordner durchsucht jede DAW. Die DAW einmal neu nach Plugins suchen lassen. Hast du in den Einstellungen einen eigenen Ordner gewählt, muss die DAW ihn kennen.",
                   "Faderhaus installs VST3 plugins to ~/.vst3/Faderhaus – every DAW scans this folder. Let your DAW rescan its plugins once. If you chose your own folder in Settings, the DAW needs to know it.")
              : L ("Faderhaus installiert VST3-Plugins nach C:\\Program Files\\Common Files\\VST3\\Faderhaus – diesen Ordner durchsucht jede DAW. Die DAW einmal neu nach Plugins suchen lassen (FL Studio: Options > Manage plugins > „Find more plugins“). Hast du in den Einstellungen einen eigenen Ordner gewählt, muss die DAW ihn kennen.", "Faderhaus installs VST3 plugins to C:\\Program Files\\Common Files\\VST3\\Faderhaus – every DAW scans this folder. Let your DAW rescan its plugins once (FL Studio: Options > Manage plugins > “Find more plugins”). If you chose your own folder in Settings, the DAW needs to know it."), L ("daw fl studio vst3", "daw fl studio vst3 missing"), {} },

        { L ("Ein Update bricht ab: „Datei wird verwendet“", "An update stops: “File in use”"),
          L ("Das Plugin ist noch in einer DAW oder in Vocal Chain geladen bzw. die App läuft noch (auch im Hintergrund neben der Uhr). Schließen bzw. über Rechtsklick auf das Symbol beenden und das Update erneut starten.", "The plugin is still loaded in a DAW or in Vocal Chain, or the app is still running (possibly in the background next to the clock). Close it, or quit it by right-clicking its icon, and start the update again."), L ("update datei", "update file in use"), {} },

        { L ("Audio Splitter: Ton hakt oder kommt nicht an", "Audio Splitter: sound stutters or doesn't arrive"),
          L ("Windows-Standardausgabe auf „Hi-Fi Cable Input“ stellen. „Hi-Fi Cable Input“ (Wiedergabe) und „Hi-Fi Cable Output“ (Aufnahme) beide auf 48 kHz stellen (Eigenschaften > Erweitert) – Hi-Fi Cable rechnet nicht um. Im Audio Splitter Hi-Fi Cable Output als Quelle wählen und die Geräte einschalten.", "Set the Windows default output to “Hi-Fi Cable Input”. Set both “Hi-Fi Cable Input” (playback) and “Hi-Fi Cable Output” (recording) to 48 kHz (Properties > Advanced) – Hi-Fi Cable doesn't resample. In Audio Splitter, choose Hi-Fi Cable Output as the source and switch the devices on."), L ("audio splitter ton hi-fi cable", "audio splitter sound hi-fi cable"), {} },

        { L ("Vocal Chain: Ich höre mich selbst, obwohl Abhören aus ist", "Vocal Chain: I hear myself although monitoring is off"),
          L ("Ein echtes Gerät bekommt dauerhaft Signal. In Vocal Chain unter Einstellungen > Zusatzausgang „CABLE Input (VB-Audio Virtual Cable)“ wählen – dann geht dein Mikro nur an Discord/OBS, gehört wird nur mit „Abhören“.", "A real device is receiving signal all the time. In Vocal Chain, choose “CABLE Input (VB-Audio Virtual Cable)” under Settings > Extra output – then your mic only goes to Discord/OBS and you only hear it with “Monitor”."), L ("vocal chain abhören mikrofon", "vocal chain monitor microphone"), {} },

        { L ("Discord/OBS hört mein bearbeitetes Mikrofon nicht", "Discord/OBS doesn't hear my processed microphone"),
          L ("In Discord bzw. OBS als Mikrofon „CABLE Output (VB-Audio Virtual Cable)“ wählen und Vocal Chain laufen lassen (startet auf Wunsch mit Windows und läuft im Hintergrund).", "In Discord or OBS, choose “CABLE Output (VB-Audio Virtual Cable)” as the microphone and keep Vocal Chain running (it can start with Windows and runs in the background)."), "discord obs vb-cable", {} },

        { L ("Hell oder Dunkel umstellen", "Switch between light and dark"),
          ! Platform::isWindows ? L ("Alle Apps folgen der Einstellung deines Desktops. In jeder App lässt sich das unter „Darstellung“ auch fest auf Hell oder Dunkel stellen.", "All apps follow your desktop's setting. In every app you can also set it to light or dark under “Appearance”.") : L ("Alle Apps folgen dem Windows-App-Modus (Einstellungen > Personalisierung > Farben). In jeder App lässt sich das unter „Darstellung“ auch fest auf Hell oder Dunkel stellen.", "All apps follow the Windows app mode (Settings > Personalization > Colors). In every app you can also set it to light or dark under “Appearance”."), L ("theme hell dunkel", "theme light dark"),
          { { L ("Zu den Einstellungen", "Go to Settings"), ds::Icon::settings, settings } } },

        { L ("Lizenzen und Datenschutz", "Licenses and privacy"),
          L ("Alles ist kostenlos und Open Source; was du damit machst, gehört dir. Hier stehen unsere Lizenz, die verwendeten Komponenten und die Datenschutzerklärung.",
             "Everything is free and open source; what you make with it belongs to you. Here you'll find our license, the components we use and the privacy policy."),
          L ("lizenz datenschutz open source", "license privacy open source"),
          { { L ("Lizenzen ansehen", "View licenses"), ds::Icon::info, [this] { if (onOpenLicenses) onOpenLicenses(); } } } },
    };

    // Öffentlich (ohne Token): die beiden Token-Fragen gibt es nicht mehr
    if (dist::isPublic())
        items.erase (items.begin(), items.begin() + 2);

    reportLink.setButtonText (L ("Problem auf GitHub melden", "Report a problem on GitHub"));
    pb::makeLink (reportLink);
    pb::setTrailingIcon (reportLink, ds::Icon::external);
    reportLink.setMouseCursor (MouseCursor::PointingHandCursor);
    reportLink.onClick = [this] { if (onOpenUrl) onOpenUrl (dist::issuesUrl()); };
    addAndMakeVisible (reportLink);
}

void HelpPage::setFilter (const String& text)
{
    filter = text.trim();
    resized();
    repaint();
}

void HelpPage::openItem (int index)
{
    for (int i = 0; i < (int) items.size(); ++i)
        items[(size_t) i].open = i == index;
    resized();
    if (onLayoutChanged) onLayoutChanged();
}

int HelpPage::answerHeight (const Item& item, int width) const
{
    int h = (int) std::ceil (pb::wrappedHeight (item.answer, answerFont(), (float) (width - bodyLeft - bodyRight), 0, 1.5f));
    if (! item.actions.empty())
        h += actionsGap + pb::M::btnH;
    return h + 16;
}

int HelpPage::layoutItems (int width, bool apply)
{
    int y = cardsTop;
    const int w = jmin (maxWidth, width - 2 * padX);
    int buttonIndex = 0;

    if (apply)
        for (auto* b : actionButtons)
            b->setVisible (false);

    for (auto& item : items)
    {
        const bool visible = filter.isEmpty() || (item.question + " " + item.answer + " " + item.topic).containsIgnoreCase (filter);

        if (! visible)
        {
            if (apply) item.bounds = {};
            continue;
        }

        const int h = rowHeight + (item.open ? answerHeight (item, w) : 0);
        if (apply)
        {
            item.bounds = { padX, y, w, h };

            if (item.open && ! item.actions.empty())
            {
                int x = padX + bodyLeft;
                const int by = y + h - 16 - pb::M::btnH;
                for (auto& a : item.actions)
                {
                    if (buttonIndex >= actionButtons.size())
                        addAndMakeVisible (actionButtons.add (new TextButton()));
                    auto* b = actionButtons[buttonIndex++];
                    b->setButtonText (a.text);
                    pb::setIcon (*b, a.icon);
                    ds::makeSecondary (*b);
                    b->onClick = a.run;
                    const int bw = pb::idealButtonWidth (*b) + 6;
                    b->setBounds (x, by, bw, pb::M::btnH);
                    b->setVisible (true);
                    x += bw + 16;
                }
            }
        }
        y += h + rowGap;
    }

    // Fußzeile: Hinweis mit Link (nur Hilfe)
    if (kind == Kind::licenses)
    {
        if (apply) { reportBox = {}; reportLink.setVisible (false); }
        return y + pb::M::pagePadBottom;
    }
    y += 4;
    if (apply)
    {
        reportBox = { padX, y, w, 43 };
        const auto f = pb::sans (13.5f);
        const int x = padX + pb::M::hintPadX + 16 + (int) pb::textWidth (f, L ("Nichts passt? ", "Nothing fits? ")) + 2;
        reportLink.setBounds (x, y + 11, pb::idealButtonWidth (reportLink) + 2, 22);
    }
    y += 43;

    return y + pb::M::pagePadBottom;
}

int HelpPage::getIdealHeight (int width) const
{
    return const_cast<HelpPage*> (this)->layoutItems (width, false);
}

void HelpPage::resized()
{
    layoutItems (getWidth(), true);
    repaint();
}

void HelpPage::paint (Graphics& g)
{
    const auto& t = pb::T();

    g.setColour (t.alu.textTitle);
    g.setFont (Font (pb::sans (26.0f, ds::Weight::extraBold, false, -0.005f)));
    const bool lic = kind == Kind::licenses;
    g.drawText (lic ? L ("Lizenzen", "Licenses") : L ("Wie kann ich helfen?", "How can I help?"), Rectangle<int> (padX, titleTop, getWidth() - 2 * padX, 34), Justification::centredLeft, true);
    g.setColour (t.textMuted);
    g.setFont (Font (pb::sans (14.0f)));
    g.drawText (lic ? L ("Kostenlos und Open Source: was du darfst, unsere Lizenz und was drinsteckt.", "Free and open source: what you may do, our license and what's inside.")
                    : L ("Lösungen für typische Probleme. Oben in der Suche kannst du auch hier suchen.", "Solutions for common problems. You can also search here with the search bar at the top."),
                Rectangle<int> (padX, titleTop + 38, getWidth() - 2 * padX, 22), Justification::centredLeft, true);

    for (int i = 0; i < (int) items.size(); ++i)
    {
        const auto& item = items[(size_t) i];
        if (item.bounds.isEmpty())
            continue;

        auto r = item.bounds.toFloat();
        pb::paint::card (g, r, hovered == i);

        auto head = r.removeFromTop ((float) rowHeight).reduced (16.0f, 0.0f);
        pb::paint::icon (g, kind == Kind::licenses ? ds::Icon::info : ds::Icon::help, head.removeFromLeft (18.0f).withSizeKeepingCentre (18.0f, 18.0f), t.accent);
        head.removeFromLeft (12.0f);

        const auto f = pb::sans (14.5f, ds::Weight::semiBold);
        const float tw = jmin (head.getWidth() - 30.0f, pb::textWidth (f, item.question) + 2.0f);
        g.setColour (t.alu.textTitle);
        g.setFont (Font (f));
        g.drawText (item.question, head.removeFromLeft (tw), Justification::centredLeft, true);
        head.removeFromLeft (14.0f);
        pb::paint::icon (g, item.open ? ds::Icon::chevronUp : ds::Icon::chevronDown,
                         head.removeFromLeft (14.0f).withSizeKeepingCentre (14.0f, 14.0f), t.textMuted);

        if (item.open)
            pb::drawWrapped (g, item.answer, answerFont(), t.textBody,
                             r.withTrimmedLeft ((float) bodyLeft).withTrimmedRight ((float) bodyRight), 0, 1.5f);
    }

    // Fußzeile
    if (! reportBox.isEmpty())
    {
        auto b = reportBox.toFloat();
        g.setColour (t.hintBg);
        g.fillRoundedRectangle (b.reduced (0.5f), pb::M::hintRadius);
        g.setColour (t.hairLo);
        g.drawRoundedRectangle (b.reduced (0.5f), pb::M::hintRadius, 1.0f);
        pb::paint::statusDot (g, { b.getX() + (float) pb::M::hintPadX + 3.0f, b.getCentreY() }, t.accent);
        g.setColour (t.textBody);
        g.setFont (Font (pb::sans (13.5f)));
        g.drawText (L ("Nichts passt?", "Nothing fits?"), b.withTrimmedLeft ((float) pb::M::hintPadX + 16.0f), Justification::centredLeft);

    }
}

void HelpPage::mouseUp (const MouseEvent& e)
{
    for (auto& item : items)
        if (item.bounds.contains (e.getPosition()) && e.getPosition().y < item.bounds.getY() + rowHeight)
        {
            item.open = ! item.open;
            resized();
            if (onLayoutChanged)
                onLayoutChanged();   // Viewport passt die Höhe an
        }
}

void HelpPage::mouseMove (const MouseEvent& e)
{
    int now = -1;
    for (int i = 0; i < (int) items.size(); ++i)
        if (items[(size_t) i].bounds.contains (e.getPosition()))
            now = i;

    if (now != hovered)
    {
        hovered = now;
        const bool onHead = now >= 0 && e.getPosition().y < items[(size_t) now].bounds.getY() + rowHeight;
        setMouseCursor (onHead ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
        repaint();
    }
}

void HelpPage::mouseExit (const MouseEvent&)
{
    hovered = -1;
    repaint();
}

//==============================================================================
namespace
{
    constexpr int panelW = pb::M::popoverW, headH = 44, sectionH = 30, updateRowH = 52, newsRowH = 48, footH = 48, maxNews = 4;
}

NotificationsPanel::NotificationsPanel (std::vector<Entry> e, int updateCount)
    : entries (std::move (e)), updates (updateCount)
{
    markReadLink.setButtonText (L ("Alle gelesen", "Mark all read"));
    pb::makeLink (markReadLink);
    markReadLink.onClick = [this]
    {
        for (auto& x : entries) x.isNew = false;
        if (onMarkRead) onMarkRead();
        repaint();
    };
    addAndMakeVisible (markReadLink);

    updateAllButton.setButtonText (updates > 1 ? L ("Alle aktualisieren", "Update all") : L ("Aktualisieren", "Update"));
    ds::makePrimary (updateAllButton);
    pb::makeSmall (updateAllButton);
    updateAllButton.onClick = [this] { if (onUpdateAll) onUpdateAll(); };
    addChildComponent (updateAllButton);
    updateAllButton.setVisible (updates > 0);

    gitHubLink.setButtonText (L ("Alles auf GitHub", "Everything on GitHub"));
    pb::makeLink (gitHubLink);
    pb::setTrailingIcon (gitHubLink, ds::Icon::external);
    gitHubLink.onClick = [this] { if (onOpenGitHub) onOpenGitHub(); };
    addAndMakeVisible (gitHubLink);

    for (auto& x : entries)
        if (x.isUpdate)
        {
            auto* b = rowButtons.add (new TextButton (L ("Aktualisieren", "Update")));
            ds::makePrimary (*b);
            pb::makeSmall (*b);
            const int index = x.productIndex;
            b->onClick = [this, index] { if (onUpdate) onUpdate (index); };
            addAndMakeVisible (b);
        }

    setSize (panelW, layout (false));
}

int NotificationsPanel::layout (bool apply)
{
    int y = headH + 1;
    if (apply) rows.clear();
    int buttonIndex = 0, news = 0;

    if (updates > 0)
    {
        if (apply) updatesLabel = { 14, y + 6, panelW - 28, sectionH - 6 };
        y += sectionH;
        for (auto& e : entries)
            if (e.isUpdate)
            {
                if (apply)
                {
                    rows.push_back ({ 0, y, panelW, updateRowH });
                    auto* b = rowButtons[buttonIndex++];
                    const int bw = pb::idealButtonWidth (*b) + 4;
                    b->setBounds (panelW - 22 - bw, y + (updateRowH - pb::M::btnSmallH) / 2, bw, pb::M::btnSmallH);
                }
                y += updateRowH;
            }
        y += 6;
    }

    if (apply) newsLabel = { 14, y + 6, panelW - 28, sectionH - 6 };
    y += sectionH;
    for (auto& e : entries)
        if (! e.isUpdate && news < maxNews)
        {
            ++news;
            if (apply) rows.push_back ({ 0, y, panelW, newsRowH });
            y += newsRowH;
        }

    if (news == 0)
        y += 40;

    y += 8;
    if (apply)
    {
        footer = { 0, y, panelW, footH };
        auto f = footer.reduced (22, 0);
        if (updateAllButton.isVisible())
        {
            const int bw = pb::idealButtonWidth (updateAllButton) + 6;
            updateAllButton.setBounds (f.removeFromLeft (bw).withSizeKeepingCentre (bw, pb::M::btnSmallH));
        }
        const int lw = pb::idealButtonWidth (gitHubLink) + 2;
        gitHubLink.setBounds (f.removeFromRight (lw).withSizeKeepingCentre (lw, 24));

        const int mw = pb::idealButtonWidth (markReadLink) + 2;
        markReadLink.setBounds (panelW - 22 - mw, (headH - 24) / 2 + 2, mw, 24);
    }
    return y + footH;
}

void NotificationsPanel::resized()
{
    layout (true);
}

void NotificationsPanel::paint (Graphics& g)
{
    const auto& t = pb::T();
    auto r = getLocalBounds().toFloat();
    g.setColour (t.surface);
    g.fillRoundedRectangle (r, pb::M::popoverRadius);

    const auto label = [&] (const String& text, Rectangle<int> area)
    {
        g.setColour (t.textMuted);
        g.setFont (Font (pb::sans (11.0f, ds::Weight::semiBold, false, 0.08f)));
        g.drawText (pb::upper (text), area, Justification::centredLeft, true);
    };

    label (L ("Benachrichtigungen", "Notifications"), { 22, 0, panelW - 140, headH + 4 });
    g.setColour (t.hairLo);
    g.fillRect (0, headH, panelW, 1);

    if (updates > 0)
        label ("Updates" + String::fromUTF8 (" · ") + String (updates), updatesLabel.withTrimmedLeft (8));
    label (L ("Neuigkeiten", "News"), newsLabel.withTrimmedLeft (8));

    int k = 0;
    bool anyNews = false;
    for (auto& e : entries)
    {
        if (k >= (int) rows.size())
            break;
        const auto row = rows[(size_t) k];

        if (hovered == k)
        {
            g.setColour (t.alu.textTitle.withAlpha (0.07f));
            g.fillRect (row);
        }

        auto content = row.toFloat().reduced (22.0f, 0.0f);

        if (e.isUpdate)
        {
            const auto tile = content.removeFromLeft (36.0f).withSizeKeepingCentre (36.0f, 36.0f);
            pb::paint::tile (g, tile, 9.0f, e.colour, e.productId, e.title, 0.5f);
            content.removeFromLeft (12.0f);
            content.setRight ((float) rowButtons[0]->getX() - 10.0f);

            pb::drawProductName (g, e.title, content.withHeight (20.0f).withY (content.getY() + 6.0f), pb::sans (13.5f, ds::Weight::bold),
                                 t.alu.textTitle);
            // alt -> ● neu als Text
            auto v = content.withTrimmedTop (28.0f).withHeight (18.0f);
            const auto vf = pb::sans (12.0f, ds::Weight::medium, true);
            g.setFont (Font (vf));
            g.setColour (t.alu.textLabel);
            const float ow = pb::textWidth (vf, e.oldVersion) + 2.0f;
            g.drawText (e.oldVersion, v.removeFromLeft (ow), Justification::centredLeft);
            v.removeFromLeft (8.0f);
            pb::paint::svgIcon (g, pb::icons::arrowRight, v.removeFromLeft (10.0f).withSizeKeepingCentre (10.0f, 10.0f), t.alu.textLabel);
            v.removeFromLeft (10.0f);
            pb::paint::statusDot (g, { v.getX() + 3.0f, v.getCentreY() }, t.statusUpd);
            v.removeFromLeft (10.0f);
            g.drawText (e.newVersion, v, Justification::centredLeft, true);
        }
        else
        {
            anyNews = true;
            pb::paint::statusDot (g, { content.getX() + 3.0f, content.getCentreY() }, t.accent, e.isNew);
            content.removeFromLeft (18.0f);
            g.setColour (t.alu.textTitle);
            g.setFont (Font (pb::sans (13.5f, ds::Weight::bold)));
            g.drawText (e.title, content.withHeight (20.0f).withY (content.getY() + 5.0f), Justification::centredLeft, true);
            g.setColour (t.alu.textLabel);
            g.setFont (Font (pb::sans (12.0f, ds::Weight::medium)));
            g.drawText (e.text, content.withTrimmedTop (26.0f).withHeight (18.0f), Justification::centredLeft, true);
        }
        ++k;
    }

    if (! anyNews)
    {
        g.setColour (t.textMuted);
        g.setFont (Font (pb::sans (13.0f)));
        g.drawText (L ("Keine neuen Releases oder Pushes.", "No new releases or pushes."), Rectangle<int> (22, newsLabel.getBottom() + 4, panelW - 44, 30),
                    Justification::centredLeft);
    }

    g.setColour (t.hairLo);
    g.fillRect (0, footer.getY(), panelW, 1);
}

void NotificationsPanel::mouseUp (const MouseEvent& ev)
{
    int k = 0;
    for (auto& e : entries)
    {
        if (k >= (int) rows.size())
            break;
        if (rows[(size_t) k].contains (ev.getPosition()))
        {
            if (e.isUpdate) { if (onOpenProducts) onOpenProducts(); }
            else if (e.url.isNotEmpty() && onOpenUrl) onOpenUrl (e.url);
            return;
        }
        ++k;
    }
}

void NotificationsPanel::mouseMove (const MouseEvent& ev)
{
    int now = -1;
    for (int i = 0; i < (int) rows.size(); ++i)
        if (rows[(size_t) i].contains (ev.getPosition()))
            now = i;

    if (now != hovered) { hovered = now; setMouseCursor (now >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor); repaint(); }
}

void NotificationsPanel::mouseExit (const MouseEvent&)
{
    hovered = -1;
    repaint();
}
