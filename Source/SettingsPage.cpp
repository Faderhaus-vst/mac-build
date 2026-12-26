#include "SettingsPage.h"
#include "HelpPage.h"
#include "LauncherComponent.h"
#include "GitHub.h"
#include "Platform.h"
#include "Installer.h"
#include "SelfInstall.h"

using namespace juce;
using namespace pb;

namespace
{
    constexpr int padX = M::pagePadX, leftWidth = M::settingsTitleCol, gap = M::settingsColGap, rightWidth = M::settingsActionCol,
                  rowPad = M::settingsRowPadY, firstRowTop = 64;

    FontOptions titleFont()       { return sans (15.0f, ds::Weight::bold); }
    FontOptions descriptionFont() { return sans (13.0f); }

    FontOptions fontFor (int style)
    {
        switch (style)
        {
            case 0:  return sans (13.0f, ds::Weight::semiBold);                 // title
            case 2:  return sans (12.5f);                                       // muted
            case 3:  return sans (11.0f, ds::Weight::semiBold, false, 0.08f);   // label
            default: return sans (13.0f);
        }
    }

    File vocalChainSettings()
    {
        return File::getSpecialLocation (File::userApplicationDataDirectory)
                   .getChildFile ("VocalChainHost").getChildFile ("VocalChainHost.settings");
    }

    int toggleWidth (const ToggleButton& b)
    {
        return (int) std::ceil (12.0f + 6.0f + 9.0f + textWidth (sans (13.0f, ds::Weight::semiBold), b.getButtonText()) + 14.0f) + 2;
    }
}

//==============================================================================
/** Segment-Reiter ohne Icon (Hell / Dunkel / Wie Windows). */
class SettingsPage::Radio : public Button
{
public:
    explicit Radio (const String& text) : Button (text)
    {
        setClickingTogglesState (false);
        setMouseCursor (MouseCursor::PointingHandCursor);
    }

    int getIdealWidth() const { return (int) std::ceil (textWidth (sans (13.5f, ds::Weight::semiBold), getButtonText())) + 2 * M::segTabPadX; }

    void paintButton (Graphics& g, bool over, bool down) override
    {
        const auto& t = T();
        auto r = getLocalBounds().toFloat();
        const bool on = getToggleState();

        paint::segmentTab (g, r, on, over, down);

        g.setColour (t.fh.textTitle);
        g.setFont (Font (sans (13.5f, ds::Weight::semiBold)));
        g.drawText (getButtonText(), r, Justification::centred);

        if (hasKeyboardFocus (false))
            paint::focusRing (g, r, M::segTabRadius);
    }
};

//==============================================================================
SettingsPage::SettingsPage (LauncherComponent& o) : owner (o)
{
    // Token
    tokenEditor.setPasswordCharacter ((juce_wchar) 0x2022);
    tokenEditor.setFont (Font (sans (13.5f)));
    tokenEditor.setIndents (34, 0);
    tokenEditor.setJustification (Justification::centredLeft);
    tokenEditor.onReturnKey = [this] { saveToken(); };
    tokenEditor.onTextChange = [this] { repaint(); };
    ds::makePrimary (saveTokenButton);
    saveTokenButton.onClick = [this] { saveToken(); };

    const std::pair<TextButton*, String> links[] = { { &createTokenLink, L ("Neuen Token erstellen", "Create new token") }, { &editTokenLink, L ("Bestehende Tokens", "Existing tokens") },
                                                          { &importTokenLink, L ("Aus Vocal Chain übernehmen", "Import from Vocal Chain") } };
    for (auto [b, text] : links)
    {
        b->setButtonText (text);
        pb::makeLink (*b);
        b->setMouseCursor (MouseCursor::PointingHandCursor);
    }
    pb::setIcon (createTokenLink, ds::Icon::external);
    pb::setIcon (editTokenLink, ds::Icon::external);
    createTokenLink.onClick = [] { URL ("https://github.com/settings/personal-access-tokens/new").launchInDefaultBrowser(); };
    editTokenLink.onClick = [] { URL ("https://github.com/settings/personal-access-tokens").launchInDefaultBrowser(); };
    importTokenLink.onClick = [this] { importFromVocalChain(); };

    // Plugin-Ordner: ein Scan für beide Formate
    pb::setIcon (scanButton, ds::Icon::refresh);
    scanButton.onClick = [this] { owner.scanPlugins(); refreshValues(); };
    editFoldersButton.onClick = [this] { showFolderMenu(); };
    ds::makePrimary (moveButton);
    pb::makeSmall (moveButton);
    moveButton.onClick = [this] { owner.moveOldVst3Plugins(); };

    // Formate
    for (auto* t : { &vst3Toggle, &auToggle, &standaloneToggle })
        t->onClick = [this, t]
        {
            const auto format = t == &vst3Toggle ? "vst3" : t == &auToggle ? "au" : "standalone";
            // mindestens ein Format bleibt an
            if (! vst3Toggle.getToggleState() && ! standaloneToggle.getToggleState() && ! auToggle.getToggleState())
            {
                t->setToggleState (true, dontSendNotification);
                return;
            }
            owner.setInstallsFormat (format, t->getToggleState());
        };

    // Info-Knöpfe (zugeklappt)
    for (auto* key : { "token", "formats", "flstudio" })
    {
        Info i;
        i.key = key;
        i.button = std::make_unique<pb::IconButton> (L ("Mehr erfahren", "Learn more"), ds::Icon::info);
        i.button->setIconSize (16.0f);
        const String k (key);
        i.button->onClick = [this, k] { setInfoOpen (k, ! info (k).open); };
        addAndMakeVisible (*i.button);
        infos.push_back (std::move (i));
    }

    // FL Studio
    flSortToggle.onClick = [this] { owner.setFlSortEnabled (flSortToggle.getToggleState()); refreshValues(); };
    flSortNowButton.onClick = [this] { owner.sortIntoFlStudio(); refreshValues(); };

    // Darstellung
    lightRadio  = std::make_unique<Radio> (L ("Hell", "Light"));
    darkRadio   = std::make_unique<Radio> (L ("Dunkel", "Dark"));
    systemRadio = std::make_unique<Radio> (! Platform::isWindows ? L ("Wie das System", "Like the system") : L ("Wie Windows", "Like Windows"));
    const std::pair<Radio*, ds::ThemeMode> modes[] = { { lightRadio.get(), ds::ThemeMode::light }, { darkRadio.get(), ds::ThemeMode::dark },
                                                       { systemRadio.get(), ds::ThemeMode::system } };
    for (auto [radio, mode] : modes)
        radio->onClick = [this, mode = mode]
        {
            ds::Theme::get().setMode (mode);
            owner.setThemeMode (mode);
            refreshValues();
        };

    // Sprache der App: Wie Windows / English / Deutsch (Namen der Sprachen jeweils in der Sprache selbst)
    langSystemRadio  = std::make_unique<Radio> (! Platform::isWindows ? L ("Wie das System", "Like the system") : L ("Wie Windows", "Like Windows"));
    langEnglishRadio = std::make_unique<Radio> ("English");
    langGermanRadio  = std::make_unique<Radio> ("Deutsch");
    const std::pair<Radio*, lang::Mode> langModes[] = { { langSystemRadio.get(), lang::Mode::system }, { langEnglishRadio.get(), lang::Mode::english },
                                                        { langGermanRadio.get(), lang::Mode::german } };
    for (auto [radio, m] : langModes)
        radio->onClick = [this, m = m] { owner.setLanguage (m); };

    // Sprache der Plugins (gemeinsame Datei für alle PB-Plugins)
    pluginEnglishRadio = std::make_unique<Radio> ("English");
    pluginGermanRadio  = std::make_unique<Radio> ("Deutsch");
    for (auto [radio, code] : { std::pair<Radio*, const char*> { pluginEnglishRadio.get(), "en" }, { pluginGermanRadio.get(), "de" } })
        radio->onClick = [this, code = String (code)]
        {
            pluginLanguageError = ! owner.setPluginLanguage (code);
            refreshValues();
        };

    // Sample Packs
    changeSamplesButton.onClick = [this] { chooseSamplesRoot(); };
    openSamplesButton.onClick = [this] { if (owner.getSampleRoot().isDirectory()) owner.getSampleRoot().startAsProcess(); };
    pb::setIcon (openSamplesButton, ds::Icon::folder);

    // Benachrichtigungen
    notificationsToggle.onClick = [this] { owner.setNotificationsEnabled (notificationsToggle.getToggleState()); };
    supportNudgeToggle.onClick = [this] { owner.setSupportNudgeEnabled (supportNudgeToggle.getToggleState()); };
    pb::setIcon (checkNowButton, ds::Icon::refresh);
    checkNowButton.onClick = [this] { owner.refresh(); refreshValues(); };

    // Faderhaus: GitHub, Versionshinweise
    gitHubLink.setButtonText (L ("Auf GitHub", "On GitHub"));
    pb::makeLink (gitHubLink);
    pb::setIcon (gitHubLink, ds::Icon::external);
    gitHubLink.onClick = [] { URL (dist::profileUrl()).launchInDefaultBrowser(); };
    releaseNotesLink.setButtonText (L ("Versionshinweise", "Release notes"));
    pb::makeLink (releaseNotesLink);
    pb::setTrailingIcon (releaseNotesLink, ds::Icon::chevronRight);
    releaseNotesLink.onClick = [] { URL (dist::releasesUrl()).launchInDefaultBrowser(); };
    // Projekt unterstützen: nur ein Link auf die Support-Seite der Website, keine Erinnerung, kein Zähler
    supportLink.setButtonText (L ("Projekt unterstützen", "Support the project"));
    supportLink.setTooltip (L ("Freiwillig, keine Gegenleistung. Faderhaus bleibt kostenlos.", "Voluntary, nothing in return. Faderhaus stays free."));
    pb::makeLink (supportLink);
    pb::setIcon (supportLink, ds::Icon::external);
    supportLink.onClick = [] { URL (dist::supportUrl).launchInDefaultBrowser(); };
    for (auto* l : { &gitHubLink, &releaseNotesLink, &supportLink })
        l->setMouseCursor (MouseCursor::PointingHandCursor);
    ds::makePrimary (updateButton);
    updateButton.onClick = [this] { owner.updateLauncher(); };

    desktopLinkButton.onClick = [this] { toggleShortcut (true); };
    startMenuLinkButton.onClick = [this] { toggleShortcut (false); };

    licensesButton.onClick = [this] { owner.showLicenses(); };
    pb::makeLink (privacyLink);
    pb::setTrailingIcon (privacyLink, ds::Icon::chevronRight);
    privacyLink.setMouseCursor (MouseCursor::PointingHandCursor);
    privacyLink.onClick = [this] { owner.showLicenses (HelpPage::privacyItem); };

    ds::makeNegative (uninstallAllButton);
    uninstallAllButton.onClick = [this] { uninstallAll(); };

    for (auto* c : std::initializer_list<Component*> {
             &tokenEditor, &saveTokenButton, &createTokenLink, &editTokenLink, &importTokenLink,
             &scanButton, &editFoldersButton, &moveButton, &vst3Toggle, &auToggle, &standaloneToggle, &flSortToggle, &flSortNowButton,
             lightRadio.get(), darkRadio.get(), systemRadio.get(),
             langSystemRadio.get(), langEnglishRadio.get(), langGermanRadio.get(), pluginEnglishRadio.get(), pluginGermanRadio.get(),
             &changeSamplesButton, &openSamplesButton,
             &notificationsToggle, &checkNowButton, &gitHubLink, &updateButton, &releaseNotesLink, &supportLink, &supportNudgeToggle, &desktopLinkButton, &startMenuLinkButton, &licensesButton, &privacyLink, &uninstallAllButton })
        addAndMakeVisible (c);

    // Token-Feld: sichtbar nur bei Bedarf, siehe layout()

    refreshValues();
}

SettingsPage::~SettingsPage() = default;

void SettingsPage::refreshValues()
{
    const bool hasToken = ! dist::isPublic() && owner.getToken().isNotEmpty();
    if (tokenStatus.isEmpty() || ! tokenStatusError)
        tokenStatus = tokenStatus.isNotEmpty() ? tokenStatus : (hasToken ? L ("Token gespeichert", "Token saved") : String (L ("Noch kein Token gespeichert", "No token saved yet")));

    vst3Toggle.setToggleState (owner.installsFormat ("vst3"), dontSendNotification);
    auToggle.setToggleState (owner.installsFormat ("au"), dontSendNotification);
    standaloneToggle.setToggleState (owner.installsFormat ("standalone"), dontSendNotification);

    flSortToggle.setToggleState (owner.flSortEnabled(), dontSendNotification);
    flSortNowButton.setEnabled (owner.hasFlStudio());

    const auto mode = ds::Theme::get().getMode();
    lightRadio->setToggleState (mode == ds::ThemeMode::light, dontSendNotification);
    darkRadio->setToggleState (mode == ds::ThemeMode::dark, dontSendNotification);
    systemRadio->setToggleState (mode == ds::ThemeMode::system, dontSendNotification);

    const auto langMode = lang::getMode();
    langSystemRadio->setToggleState (langMode == lang::Mode::system, dontSendNotification);
    langEnglishRadio->setToggleState (langMode == lang::Mode::english, dontSendNotification);
    langGermanRadio->setToggleState (langMode == lang::Mode::german, dontSendNotification);

    const bool pluginsGerman = owner.getPluginLanguage() == "de";
    pluginEnglishRadio->setToggleState (! pluginsGerman, dontSendNotification);
    pluginGermanRadio->setToggleState (pluginsGerman, dontSendNotification);

    openSamplesButton.setEnabled (owner.getSampleRoot().isDirectory());
    notificationsToggle.setToggleState (owner.notificationsEnabled(), dontSendNotification);
    supportNudgeToggle.setToggleState (owner.supportNudgeEnabled(), dontSendNotification);

    scanButton.setEnabled (! owner.isScanningPlugins());
    scanButton.setButtonText (owner.isScanningPlugins() ? L ("Scannt …", "Scanning …") : String (L ("Scannen", "Scan")));

    updateButton.setVisible (owner.getLauncherUpdateVersion().isNotEmpty());
    moveButton.setVisible (! owner.getOldFolderPlugins().isEmpty());

    {
        const auto exe = File::getSpecialLocation (File::currentExecutableFile);
        const auto paths = SelfInstall::Paths::real();
        desktopLinkButton.setButtonText (SelfInstall::shortcutPointsTo (SelfInstall::desktopShortcut (paths), exe)
                                             ? L ("Entfernen", "Remove") : L ("Erstellen", "Create"));
        startMenuLinkButton.setButtonText (SelfInstall::shortcutPointsTo (SelfInstall::startMenuShortcut (paths), exe)
                                               ? L ("Entfernen", "Remove") : L ("Erstellen", "Create"));
    }

    const int installed = owner.getInstalledCount();
    uninstallAllButton.setButtonText (L ("Alles deinstallieren", "Uninstall everything"));
    uninstallAllButton.setEnabled (installed > 0);

    lastWidth = 0;   // Texte neu setzen
    resized();
    repaint();
}

//==============================================================================
int SettingsPage::getIdealHeight (int width)
{
    return layout (width);
}

int SettingsPage::layout (int width)
{
    rows.clear();
    texts.clear();
    segmentTracks.clear();
    hints.clear();

    const auto& t = T();
    const int midX = padX + leftWidth + gap;
    const int rightX = width - padX - rightWidth;
    const int midWidth = jmax (220, rightX - gap - midX);
    int y = firstRowTop;

    // Eine Zeile: links Titel + Beschreibung, Mitte/rechts füllt 'body' ab top und gibt die Unterkante zurück
    const auto row = [&] (const String& title, const String& description, std::function<int (int top)> body)
    {
        Row r { title, description, y, 0 };
        const int top = y + rowPad;
        const int leftBottom = top + 22 + 4 + (int) std::ceil (wrappedHeight (description, descriptionFont(), (float) leftWidth, 0, 1.45f));
        const int bodyBottom = body (top);
        r.height = jmax (leftBottom, bodyBottom) + rowPad - y;
        rows.push_back (r);
        y += r.height + 2;   // Haarnaht
    };

    const auto addText = [&] (const String& text, int x, int top, int w, Style style, Colour dot = {})
    {
        const auto f = fontFor ((int) style);
        const int textW = w - (dot.isTransparent() ? 0 : 14);
        const int h = jmax (18, (int) std::ceil (wrappedHeight (text, f, (float) textW, 0, 1.4f)));
        texts.push_back ({ text, { x, top, w, h }, style, dot });
        return top + h;
    };

    const auto addHint = [&] (Colour dot, const String& bold, const String& text, int top, int w)
    {
        const int h = (int) std::ceil (paint::hintHeight ((float) w, bold, text));
        hints.push_back ({ { midX, top, w, h }, dot, bold, text });
        return top + h;
    };

    // Info-Knopf rechts neben dem Abschnittstitel; der Kasten erscheint nur aufgeklappt
    const auto infoHint = [&] (const String& key, const String& title, const String& text, int top, int bottom)
    {
        auto& i = info (key);
        i.button->setVisible (true);
        i.button->setToggleState (i.open, dontSendNotification);
        const int x = padX + (int) std::ceil (textWidth (titleFont(), title)) + 8;
        i.button->setBounds (x, top - 2, 26, 26);
        return i.open ? addHint (t.accent, {}, text, bottom + 14, jmin (midWidth, 548)) : bottom;
    };

    const auto action = [&] (Button& b, int top)
    {
        b.setBounds (rightX, top, rightWidth, M::btnH);
        return top + M::btnH;
    };

    const int boxW = jmin (midWidth, 548);

    // Segment-Reiter nebeneinander auf einer Spur; gibt die Unterkante zurück
    const auto segments = [&] (std::initializer_list<Radio*> radios, int x0, int top)
    {
        int x = x0 + M::segPad;
        for (auto* r : radios)
        {
            const int w = r->getIdealWidth();
            r->setBounds (x, top + M::segPad, w, M::segTabH);
            x += w + 2;
        }
        segmentTracks.push_back ({ x0, top, x - 2 + M::segPad - x0, M::segTrackH });
        return top + M::segTrackH;
    };

    // 1. GitHub-Token: nur in der Übergangszeit (privat gebaut) und nur, wenn er fehlt oder nicht alle Repos sieht.
    //    Mit funktionierendem Token gibt es die Zeile nicht - öffentlich gebaut nie (siehe docs/go-live.md).
    const bool showToken = owner.tokenNeedsAttention() || tokenTouched;   // nach dem Speichern bleibt sie bis zum Neustart stehen
    for (auto& i : infos)
        i.button->setVisible (false);   // nur die Zeilen, die es gibt, zeigen ihren Info-Knopf
    for (auto* c : std::initializer_list<Component*> { &tokenEditor, &saveTokenButton, &createTokenLink, &editTokenLink, &importTokenLink })
        c->setVisible (showToken);
    if (showToken)
    row (L ("GitHub-Token", "GitHub token"), L ("Deine Repos sind privat. Mit einem Fine-grained Token (nur lesen) lädt Faderhaus Plugins, Updates und Neuigkeiten.", "Your repos are private. With a fine-grained token (read-only), Faderhaus loads plugins, updates and news."),
         [&] (int top)
         {
             const bool hasToken = owner.getToken().isNotEmpty();
             String status = tokenStatus;
             if (! tokenStatusError && tokenCheckedAt != Time())
                 status << L (" · geprüft ", " · checked ") << feed::relativeDate (tokenCheckedAt);
             int b = addText (status, midX, top, boxW, tokenStatusError ? Style::danger : hasToken ? Style::title : Style::muted,
                              tokenStatusError ? t.statusErr : hasToken ? t.statusOk : t.statusUpd);
             b += 8;
             tokenEditor.setBounds (midX, b, boxW, M::inputH);
             tokenEditor.getProperties().set ("pb-error", tokenStatusError);
             action (saveTokenButton, top);
             b += M::inputH + 10;
             int x = midX;
             for (auto* l : { &createTokenLink, &editTokenLink, &importTokenLink })
             {
                 const int w = pb::idealButtonWidth (*l);
                 if (x + w > midX + boxW && x > midX) { x = midX; b += 26; }   // umbrechen statt überlaufen
                 l->setBounds (x, b, w, 22);
                 x += w + 20;
             }
             b += 22;
             return infoHint ("token", L ("GitHub-Token", "GitHub token"),
                             L ("Repository access: „All repositories“ (neue Plugins gehen dann automatisch) oder „Only select repositories“ mit: ", "Repository access: “All repositories” (new plugins then work automatically) or “Only select repositories” with: ")
                                 + owner.getRepoNames().joinIntoString (", ")
                                 + L (". Permissions › Contents: Read-only. Den Token direkt nach dem Erstellen ganz kopieren – GitHub zeigt ihn nur einmal. Beim Speichern wird er geprüft. Neuen Token auch in Vocal Chain eintragen.", ". Permissions › Contents: Read-only. Copy the whole token right after creating it – GitHub only shows it once. It is checked when you save. Enter the new token in Vocal Chain too."),
                             top, b);
         });

    // 2. Plugin-Ordner
    row (L ("Plugin-Ordner", "Plugin folders"), L ("Wohin Faderhaus VST3-Plugins installiert und wo es für Studio Elements sucht. Ein Scan sucht immer VST3 und VST2.", "Where Faderhaus installs VST3 plugins and where it looks for Studio Elements. A scan always covers VST3 and VST2."),
         [&] (int top)
         {
             int b = top;
             const auto line = [&] (const String& label, const String& value, const String& note)
             {
                 texts.push_back ({ upper (label), { midX, b + 1, 60, 16 }, Style::label, {} });
                 b = addText (value, midX + 64, b, midWidth - 64, Style::title);
                 if (note.isNotEmpty())
                     b = addText (note, midX + 64, b + 2, midWidth - 64, Style::muted);
                 b += 10;
             };
             line ("VST3", Installer::getVst3Folder().getFullPathName(), L ("hier installiert Faderhaus", "Faderhaus installs here"));
             line ({}, Platform::vst3Root, L ("durchsucht jede DAW, auch Unterordner", "every DAW scans it, including subfolders"));
             if (Platform::isMac)
                 line ("AU", Installer::getComponentsFolder().getFullPathName(), L ("Audio Units für Logic Pro und GarageBand", "Audio Units for Logic Pro and GarageBand"));
             const auto vst2 = owner.getVst2Folder();
             line ("VST2", vst2 != File() ? vst2.getFullPathName() : String (L ("Keine Angabe", "Not set")),
                   vst2 != File() ? String() : L ("gesucht wird in den üblichen VST2-Ordnern und der Liste von Vocal Chain", "searches the usual VST2 folders and Vocal Chain's list"));
             line ("Apps", Installer::getProgramsFolder().getFullPathName(), {});
             b = addText (owner.getScanSummary(), midX, b, midWidth, Style::muted, owner.isScanningPlugins() ? t.accent : t.statusOk);

             const auto old = owner.getOldFolderPlugins();
             if (! old.isEmpty())
             {
                 b += 14;
                 const int bw = pb::idealButtonWidth (moveButton) + 8;
                 const auto bold = old.size() == 1 ? old[0] + L (" liegt noch im alten Ordner.", " is still in the old folder.")
                                                   : String (old.size()) + L (" Faderhaus-Plugins liegen noch im alten Ordner.", " Faderhaus plugins are still in the old folder.");
                 const int hb = addHint (t.statusUpd, bold, L ("Verschieben, damit DAWs und Updates sie finden.", "Move them so DAWs and updates can find them."), b, boxW - bw - 16);
                 hints.back().bounds.setWidth (boxW);
                 moveButton.setBounds (midX + boxW - 14 - bw, b + (hb - b - M::btnSmallH) / 2, bw, M::btnSmallH);
                 b = hb;
             }

             action (scanButton, top);
             action (editFoldersButton, top + M::btnH + 8);
             return jmax (b, top + 2 * M::btnH + 8);
         });

    // 3. Plugin-Formate
    row (L ("Plugin-Formate", "Plugin formats"), Platform::isMac ? L ("Welche Formate beim Installieren geladen werden. Logic Pro und GarageBand brauchen Audio Units.", "Which formats are downloaded when installing. Logic Pro and GarageBand need Audio Units.")
                                                                       : L ("Welche Formate beim Installieren geladen werden. Standard ist nur VST3.", "Which formats are downloaded when installing. Default is VST3 only."),
         [&] (int top)
         {
             vst3Toggle.setBounds (midX, top, toggleWidth (vst3Toggle), M::toggleH);
             int x = midX + toggleWidth (vst3Toggle) + 10;
             auToggle.setVisible (Platform::isMac);
             if (Platform::isMac)
             {
                 auToggle.setBounds (x, top, toggleWidth (auToggle), M::toggleH);
                 x += toggleWidth (auToggle) + 10;
             }
             standaloneToggle.setBounds (x, top, toggleWidth (standaloneToggle), M::toggleH);
             return infoHint ("formats", L ("Plugin-Formate", "Plugin formats"),
                              L ("Plugins kommen als VST3. Mit „Standalone“ wird bei jedem Plugin zusätzlich die eigenständige Fassung installiert. Einzeln geht das auch über „…“ › „Standalone installieren“ an der Produktkarte. Apps werden immer installiert. Updates erneuern alles, was schon installiert ist.",
                                 "Plugins come as VST3. With “Standalone”, every plugin also gets its standalone version. You can also do this per product via “…” › “Install standalone” on the product card. Apps are always installed. Updates renew everything that is already installed."),
                              top, top + M::toggleH);
         });

    // 4. FL Studio (gibt es nicht für Linux)
    flSortToggle.setVisible (! Platform::isLinux);
    flSortNowButton.setVisible (! Platform::isLinux);
    if (! Platform::isLinux)
    row ("FL Studio", L ("Ordnet installierte Plugins im Plugin-Browser von FL Studio in Gruppen wie Dynamics, Filter oder Delay reverb ein.", "Sorts installed plugins into groups like Dynamics, Filter or Delay reverb in FL Studio's plugin browser."),
         [&] (int top)
         {
             flSortToggle.setBounds (midX, top, jmin (boxW, toggleWidth (flSortToggle)), M::toggleH);
             action (flSortNowButton, top);
             int b = top + M::toggleH + 10;
             const auto status = owner.getFlSortStatus();
             if (! owner.hasFlStudio())
                 b = addText (L ("FL Studio wurde auf diesem PC nicht gefunden (Dokumente › Image-Line › FL Studio).", "FL Studio was not found on this PC (Documents › Image-Line › FL Studio)."), midX, b, boxW, Style::muted, t.statusUpd) + 4;
             else if (status.isNotEmpty())
                 b = addText (status, midX, b, boxW, Style::muted, t.accent) + 4;
             return infoHint ("flstudio", "FL Studio", L ("FL Studio legt ein Plugin erst nach seinem Plugin-Scan in die Datenbank (Options › Manage plugins › Find plugins). Faderhaus kopiert es danach in den passenden Ordner unter Plugin database › Effects – beim Start, nach jeder Installation und mit „Jetzt einsortieren“. Nur Faderhaus-Plugins; fremde Dateien bleiben unangetastet.", "FL Studio only adds a plugin to its database after its plugin scan (Options › Manage plugins › Find plugins). Faderhaus then copies it into the matching folder under Plugin database › Effects – at startup, after every installation and with “Sort now”. Only Faderhaus plugins; other files are left untouched."),
                             top, b);
         });

    // 5. Darstellung
    row (L ("Darstellung", "Appearance"), ! Platform::isWindows ? L ("Hell, dunkel oder so, wie es im System eingestellt ist.", "Light, dark or whatever your system is set to.")
                                                             : L ("Hell, dunkel oder so, wie es in Windows eingestellt ist.", "Light, dark or whatever Windows is set to."),
         [&] (int top) { return segments ({ lightRadio.get(), darkRadio.get(), systemRadio.get() }, midX, top); });

    // 6. Sprache
    row (L ("Sprache", "Language"),
         ! Platform::isWindows ? L ("Sprache dieser App. „Wie das System“ folgt der Systemsprache: Deutsch oder sonst Englisch.",
                                "Language of this app. “Like the system” follows the system language: German, otherwise English.") :
         L ("Sprache dieser App. „Wie Windows“ folgt der Systemsprache: Deutsch bei deutschem Windows, sonst Englisch.",
            "Language of this app. “Like Windows” follows the system language: German on a German Windows, otherwise English."),
         [&] (int top) { return segments ({ langSystemRadio.get(), langEnglishRadio.get(), langGermanRadio.get() }, midX, top); });

    // 7. Sprache der Plugins
    row (L ("Sprache der Plugins", "Plugin language"),
         L ("Sprache aller FH-Plugins in deiner DAW. Offene Plugin-Fenster wechseln nach etwa einer Sekunde mit.",
            "Language of all FH plugins in your DAW. Open plugin windows switch within about a second."),
         [&] (int top)
         {
             int b = segments ({ pluginEnglishRadio.get(), pluginGermanRadio.get() }, midX, top);
             if (pluginLanguageError)
                 b = addText (L ("Konnte nicht gespeichert werden: ", "Could not be saved: ") + lang::sharedSettingsFile().getFullPathName(),
                              midX, b + 8, boxW, Style::danger, t.statusErr);
             return b;
         });

    // 8. Sample Packs
    row ("Sample Packs", L ("Wo deine Sound-Bibliothek liegt. Genres und Ordner sind echte Ordner auf der Festplatte.", "Where your sound library lives. Genres and folders are real folders on disk."),
         [&] (int top)
         {
             const auto root = owner.getSampleRoot();
             texts.push_back ({ L ("Ort", "Location"), { midX, top + 1, 60, 16 }, Style::label, {} });
             int b = addText (root != File() ? root.getFullPathName() : String (L ("Noch nicht eingerichtet", "Not set up yet")), midX + 64, top, midWidth - 64,
                              root != File() ? Style::title : Style::muted);
             if (samplesStatus.isNotEmpty())
                 b = addText (samplesStatus, midX + 64, b + 6, midWidth - 64, Style::muted, t.statusOk);
             action (changeSamplesButton, top);
             action (openSamplesButton, top + M::btnH + 8);
             return jmax (b, top + 2 * M::btnH + 8);
         });

    // 9. Benachrichtigungen
    row (L ("Benachrichtigungen", "Notifications"), L ("Meldet neue Versionen, Releases und Pushes über die Glocke oben rechts.", "Reports new versions, releases and pushes via the bell at the top right."),
         [&] (int top)
         {
             const int tw = toggleWidth (notificationsToggle);
             notificationsToggle.setBounds (midX, top, tw, M::toggleH);
             const auto last = owner.getLastCheck();
             addText (last != Time() ? L ("Zuletzt geprüft: ", "Last checked: ") + feed::relativeDate (last) : L ("Noch nicht geprüft", "Not checked yet"),
                      midX + tw + 12, top + 6, midWidth - tw - 12, Style::muted);
             action (checkNowButton, top);
             return top + M::btnH;
         });

    // 10. Faderhaus
    row ("Faderhaus", L ("Version und Änderungen dieser App.", "Version and changes of this app."),
         [&] (int top)
         {
             const auto update = owner.getLauncherUpdateVersion();
             texts.push_back ({ "Version", { midX, top + 2, 64, 16 }, Style::label, {} });
             const auto version = String (JUCE_APPLICATION_VERSION_STRING);
             const int vw = (int) textWidth (sans (13.0f, ds::Weight::semiBold, true), version) + 20;
             texts.push_back ({ version, { midX + 70, top, vw, 20 }, Style::title, update.isNotEmpty() ? t.statusUpd : t.statusOk });
             addText (update.isNotEmpty() ? de ("Version ") + update + L (" ist verfügbar", " is available") : L ("aktuell", "up to date"), midX + 70 + vw + 10, top + 1,
                      midWidth - 80 - vw, Style::muted);
             int x = midX;
             for (auto* l : { &gitHubLink, &releaseNotesLink })
             {
                 const int w = pb::idealButtonWidth (*l);
                 l->setBounds (x, top + 28, w, 22);
                 x += w + 20;
             }
             int b = top + 50;
             supportLink.setVisible (dist::hasSupportUrl());
             supportNudgeToggle.setVisible (dist::hasSupportUrl());
             if (supportLink.isVisible())
             {
                 supportLink.setBounds (midX, b + 8, pb::idealButtonWidth (supportLink), 22);
                 b = addText (L ("Freiwillig, keine Gegenleistung. Faderhaus bleibt kostenlos.", "Voluntary, nothing in return. Faderhaus stays free."),
                              midX, b + 32, boxW, Style::muted);
                 // höchstens alle 14 Tage ein kleiner Hinweis unten rechts; aus = nie wieder
                 supportNudgeToggle.setBounds (midX, b + 10, toggleWidth (supportNudgeToggle), M::toggleH);
                 b += 10 + M::toggleH;
             }
             if (update.isNotEmpty())
                 action (updateButton, top);
             return b;
         });

    // 10b. Verknüpfungen: Desktop und Startmenü (auch für portabel gestartete Faderhaus)
    desktopLinkButton.setVisible (! Platform::isMac);
    startMenuLinkButton.setVisible (! Platform::isMac);
    if (! Platform::isMac)   // dort reicht der Programme-Ordner
    row (L ("Verknüpfungen", "Shortcuts"), L ("Faderhaus mit seinem Logo auf dem Desktop und im Startmenü.", "Faderhaus with its logo on the desktop and in the Start menu."),
         [&] (int top)
         {
             const auto exe = File::getSpecialLocation (File::currentExecutableFile);
             const auto paths = SelfInstall::Paths::real();
             int b = top;
             const auto line = [&] (const String& label, bool present, const String& yes, const String& no, Button& button)
             {
                 texts.push_back ({ upper (label), { midX, b + 7, 100, 16 }, Style::label, {} });
                 addText (present ? yes : no, midX + 104, b + 6, midWidth - 104, Style::muted, present ? t.statusOk : Colour());
                 action (button, b);
                 b += M::btnH + 8;
             };
             line (L ("Desktop", "Desktop"), SelfInstall::shortcutPointsTo (SelfInstall::desktopShortcut (paths), exe),
                   L ("Auf dem Desktop vorhanden", "On the desktop"), L ("Keine Verknüpfung", "No shortcut"), desktopLinkButton);
             line (L ("Startmenü", "Start menu"), SelfInstall::shortcutPointsTo (SelfInstall::startMenuShortcut (paths), exe),
                   L ("Im Startmenü vorhanden", "In the Start menu"), L ("Kein Eintrag", "No entry"), startMenuLinkButton);
             return b - 8;
         });

    // 11. Lizenzen und Datenschutz (vor "Alles deinstallieren")
    row (L ("Lizenzen", "Licenses"), L ("Kostenlos und Open Source: was du darfst, unsere Lizenz und verwendete Komponenten.", "Free and open source: what you may do, our license and the components we use."),
         [&] (int top)
         {
             int b = addText (L ("Faderhaus und alle FH-Plugins: GNU AGPLv3. Was du damit machst, gehört dir.", "Faderhaus and all FH plugins: GNU AGPLv3. What you make with them belongs to you."),
                              midX, top + 6, boxW, Style::body);
             privacyLink.setBounds (midX, b + 10, pb::idealButtonWidth (privacyLink) + 2, 22);
             action (licensesButton, top);
             return jmax (b + 10 + 22, top + M::btnH);
         });

    // 12. Alles deinstallieren
    row (L ("Alles deinstallieren", "Uninstall everything"), L ("Entfernt alle Plugins und Apps, die Faderhaus installiert hat. Fremde Plugins und deine Sounds bleiben.", "Removes all plugins and apps installed by Faderhaus. Other plugins and your sounds stay."),
         [&] (int top)
         {
             action (uninstallAllButton, top);
             return addHint (t.statusErr, {}, L ("Das lässt sich nicht rückgängig machen. Projekte, die diese Plugins nutzen, öffnen sich danach ohne sie.", "This can't be undone. Projects using these plugins will open without them."),
                             top, boxW);
         });

    lastWidth = width;
    return y + M::pagePadBottom + 20;
}

//==============================================================================
void SettingsPage::paint (Graphics& g)
{
    const auto& t = T();

    g.setColour (t.alu.textTitle);
    g.setFont (Font (sans (26.0f, ds::Weight::extraBold, false, -0.005f)));
    g.drawText (L ("Einstellungen", "Settings"), padX, 20, 600, 34, Justification::centredLeft);

    for (size_t i = 0; i < rows.size(); ++i)
    {
        const auto& r = rows[i];
        const int top = r.top + rowPad;

        g.setColour (t.alu.textTitle);
        g.setFont (Font (titleFont()));
        g.drawText (r.title, padX, top, leftWidth, 22, Justification::centredLeft);

        if (r.description.isNotEmpty())
            pb::drawWrapped (g, r.description, descriptionFont(), t.textMuted,
                             Rectangle<float> ((float) padX, (float) top + 26.0f, (float) leftWidth, 200.0f), 0, 1.45f);

        if (i + 1 < rows.size())
            paint::hair (g, (float) padX, (float) (getWidth() - padX), (float) (r.top + r.height));
    }

    // Segment-Spuren (Darstellung, Sprache)
    for (auto& track : segmentTracks)
        paint::segmentTrack (g, track.toFloat());

    for (auto& tx : texts)
    {
        auto b = tx.bounds.toFloat();
        if (! tx.dot.isTransparent())
        {
            paint::statusDot (g, { b.getX() + 3.0f, b.getY() + 9.5f }, tx.dot);
            b.removeFromLeft (14.0f);
        }
        const auto colour = tx.style == Style::title ? t.alu.textTitle
                          : tx.style == Style::muted || tx.style == Style::label ? t.textMuted
                          : tx.style == Style::danger ? t.dangerInk
                                                      : t.textBody;
        pb::drawWrapped (g, tx.text, fontFor ((int) tx.style), colour, b, 0, 1.4f);
    }

    for (auto& h : hints)
        paint::hint (g, h.bounds.toFloat(), h.dot, h.bold, h.text);

}

void SettingsPage::paintOverChildren (Graphics& g)
{
    // Schlüssel-Icon im Token-Feld
    if (! tokenEditor.isVisible())
        return;
    const auto e = tokenEditor.getBounds().toFloat();
    paint::svgIcon (g, icons::key, Rectangle<float> (16.0f, 16.0f).withPosition (e.getX() + 11.0f, e.getCentreY() - 8.0f), T().insetPlaceholder);
}

void SettingsPage::resized()
{
    if (getWidth() > 0)
        layout (getWidth());
    // Platzhalter des Token-Felds (kürzt mit "…" über setTextToShowWhenEmpty nicht; kurz halten)
    if (dist::isPublic())
        return;
    tokenEditor.setTextToShowWhenEmpty (owner.getToken().isNotEmpty() ? L ("Neuen Token einfügen, um den gespeicherten zu ersetzen", "Paste a new token to replace the saved one")
                                                                      : L ("Token einfügen (github_pat_…)", "Paste token (github_pat_…)"),
                                        T().insetPlaceholder);
}

//==============================================================================
SettingsPage::Info& SettingsPage::info (const String& key)
{
    for (auto& i : infos)
        if (i.key == key)
            return i;
    jassertfalse;
    return infos.front();
}

void SettingsPage::setInfoOpen (const String& key, bool open)
{
    info (key).open = open;
    resized();
    repaint();
    if (onLayoutChanged)
        onLayoutChanged();
}

//==============================================================================
void SettingsPage::showTokenStatus (const String& s, bool error)
{
    tokenTouched = true;
    tokenStatus = s;
    tokenStatusError = error;
    resized();
    repaint();
    if (onLayoutChanged)
        onLayoutChanged();
}

void SettingsPage::saveToken()
{
    const auto token = tokenEditor.getText().trim();
    if (token.isEmpty())
        return;

    owner.setToken (token);
    tokenEditor.clear();
    verifyToken (token, false);
}

void SettingsPage::importFromVocalChain()
{
    const auto file = vocalChainSettings();
    std::unique_ptr<XmlElement> xml (file.existsAsFile() ? XmlDocument::parse (file).release() : nullptr);
    String encrypted;

    if (xml != nullptr)
        for (auto* v : xml->getChildWithTagNameIterator ("VALUE"))
            if (v->getStringAttribute ("name") == "githubToken")
                encrypted = v->getStringAttribute ("val");

    const auto token = Platform::unprotectString (encrypted);
    if (token.isEmpty())
    {
        showTokenStatus (L ("In Vocal Chain ist kein Token gespeichert.", "No token is saved in Vocal Chain."), true);
        return;
    }

    owner.setToken (token);
    verifyToken (token, true);
}

/** Fragt GitHub, ob der Token gültig ist, und sagt klar, was los ist. */
void SettingsPage::verifyToken (const String& token, bool fromVocalChain)
{
    const bool looksRight = token.startsWith ("github_pat_") || token.startsWith ("ghp_");
    showTokenStatus (L ("Gespeichert – prüfe bei GitHub …", "Saved – checking with GitHub …"), false);

    Thread::launch ([sp = SafePointer<SettingsPage> (this), token, fromVocalChain, looksRight]
    {
        String login;
        const auto r = GitHub::checkToken (token, login);

        MessageManager::callAsync ([sp, r, login, fromVocalChain, looksRight, length = token.length()]
        {
            if (sp == nullptr)
                return;

            if (r.ok)
            {
                sp->tokenCheckedAt = Time::getCurrentTime();
                sp->showTokenStatus (L ("Token gültig (angemeldet als ", "Token valid (signed in as ") + login + ")", false);
            }
            else if (r.status == 401)
                sp->showTokenStatus (fromVocalChain ? L ("Der Token aus Vocal Chain wird abgelehnt – vermutlich der alte. Bitte den neuen Token einfügen.", "The token from Vocal Chain is rejected – probably the old one. Please paste the new token.")
                                     : ! looksRight ? L ("GitHub lehnt ihn ab. Ein Token beginnt mit „github_pat_“ – wurde etwas anderes eingefügt?", "GitHub rejects it. A token starts with “github_pat_” – was something else pasted?")
                                                    : L ("Token ungültig oder abgelaufen (", "Token invalid or expired (") + String (length)
                                                          + L (" Zeichen). Unvollständig kopiert, abgelaufen oder neu erzeugt? Am besten neuen Token erstellen und sofort ganz kopieren.", " characters). Copied incompletely, expired or regenerated? Best create a new token and copy it completely right away."),
                                     true);
            else
                sp->showTokenStatus (r.error, true);

            sp->owner.refresh();
        });
    });
}

void SettingsPage::chooseSamplesRoot()
{
    owner.chooseSampleRoot ([sp = SafePointer<SettingsPage> (this)] (const String& message)
    {
        if (sp == nullptr)
            return;
        sp->samplesStatus = message;
        sp->refreshValues();
    });
}

void SettingsPage::showFolderMenu()
{
    PopupMenu m;
    pb::addMenuItem (m, 4, L ("VST3-Installationsordner wählen …", "Choose VST3 install folder …"), ds::Icon::folder);
    pb::addMenuItem (m, 5, ! Platform::isWindows ? L ("VST3-Installationsordner: Standard (", "VST3 install folder: default (") + String (Platform::vst3Root) + "/Faderhaus)"
                                         : L ("VST3-Installationsordner: Standard (Common Files\\VST3\\Faderhaus)", "VST3 install folder: default (Common Files\\VST3\\Faderhaus)"), icons::reinstall, ! owner.usesDefaultVst3Folder());
    pb::addMenuItem (m, 3, L ("VST3-Installationsordner öffnen", "Open VST3 install folder"), ds::Icon::external);
    m.addSeparator();
    pb::addMenuItem (m, 1, L ("VST2-Ordner wählen …", "Choose VST2 folder …"), ds::Icon::folder);
    pb::addMenuItem (m, 2, L ("VST2-Ordner zurücksetzen (übliche Ordner)", "Reset VST2 folder (usual folders)"), icons::reinstall, owner.getVst2Folder() != File());

    pb::showMenu (m, &editFoldersButton, [sp = SafePointer<SettingsPage> (this)] (int result)
    {
        if (sp == nullptr)
            return;
        if (result == 1) sp->owner.chooseVst2Folder ([sp] { if (sp != nullptr) { sp->owner.scanPlugins(); sp->refreshValues(); } });
        if (result == 2) { sp->owner.setVst2Folder ({}); sp->owner.scanPlugins(); sp->refreshValues(); }
        if (result == 3) sp->owner.openVst3Folder();
        if (result == 4) sp->owner.chooseVst3InstallFolder ([sp] { if (sp != nullptr) sp->refreshValues(); });
        if (result == 5) { sp->owner.setVst3InstallFolder ({}); sp->refreshValues(); }
    }, 300);
}

void SettingsPage::toggleShortcut (bool desktop)
{
    const auto exe = File::getSpecialLocation (File::currentExecutableFile);
    const auto paths = SelfInstall::Paths::real();
    const auto lnk = desktop ? SelfInstall::desktopShortcut (paths) : SelfInstall::startMenuShortcut (paths);
    if (SelfInstall::shortcutPointsTo (lnk, exe))
        SelfInstall::removeShortcut (lnk, exe);
    else
        SelfInstall::createShortcut (lnk, exe);
    refreshValues();
}

void SettingsPage::uninstallAll()
{
    const int n = owner.getInstalledCount();
    ConfirmDialog::Options o;
    o.title = L ("Alles deinstallieren?", "Uninstall everything?");
    o.message = String (n) + L (" Plugins und Apps werden entfernt. Deine Einstellungen, Presets und Sounds bleiben erhalten; Faderhaus selbst bleibt auch.", " plugins and apps will be removed. Your settings, presets and sounds are kept; Faderhaus itself stays too.");
    o.note = L ("Das lässt sich nicht rückgängig machen. Projekte, die diese Plugins nutzen, öffnen sich danach ohne sie.", "This can't be undone. Projects using these plugins will open without them.");
    o.confirmText = L ("Alles deinstallieren", "Uninstall everything");
    owner.confirm (o, [sp = SafePointer<SettingsPage> (this)]
    {
        if (sp == nullptr)
            return;
        sp->owner.uninstallEverything();
        sp->refreshValues();
    });
}
