#include <typeinfo>
#include "LauncherComponent.h"
#include "Platform.h"
#include "BinaryData.h"
#include "SupportNudge.h"

using namespace juce;

namespace
{
    String initialsFor (const String& name)
    {
        const auto words = StringArray::fromTokens (name, " ", {});
        if (words.size() >= 2)
            return (words[0].substring (0, 1) + words[1].substring (0, 1)).toUpperCase();

        String caps;
        for (auto c : name)
            if (CharacterFunctions::isUpperCase (c) && caps.length() < 2)
                caps << String::charToString (c);

        return caps.isNotEmpty() ? caps : name.substring (0, 1).toUpperCase();
    }

    String partsText (const Product& p)
    {
        StringArray parts;
        if (p.app.isUsed())        parts.add ("App");
        if (p.vst3.isUsed())       parts.add ("VST3");
        if (p.au.isUsed())         parts.add ("AU");
        if (p.standalone.isUsed()) parts.add ("Standalone");
        return parts.joinIntoString (String::fromUTF8 ("  ·  "));
    }

    std::vector<Installer::PartKind> usedParts (const Product& p)
    {
        std::vector<Installer::PartKind> kinds;
        if (p.vst3.isUsed())       kinds.push_back (Installer::PartKind::vst3);
        if (p.au.isUsed())         kinds.push_back (Installer::PartKind::au);
        if (p.standalone.isUsed()) kinds.push_back (Installer::PartKind::standalone);
        if (p.app.isUsed())        kinds.push_back (Installer::PartKind::app);
        return kinds;
    }
}

//==============================================================================
bool ProductEntry::hasUpdate() const
{
    // am früheren Ort/Namen installiert (oldInstalls): immer ein Update anbieten, es ersetzt die alte Installation
    return ! product.comingSoon && installed.any() && release.has_value()
        && (installed.programLegacy || (installed.version != "?" && GitHub::compareVersions (release->version, installed.version) > 0));
}

ProductEntry::Action ProductEntry::primaryAction() const
{
    Action a;

    if (busy)
    {
        a.text = progress >= 0.0f ? L ("Lädt ", "Downloading ") + String (roundToInt (progress * 100.0f)) + " %"
                                  : String (L ("Bitte warten...", "Please wait..."));
        a.enabled = false;
    }
    else if (hasUpdate())
    {
        a.text = L ("Aktualisieren", "Update");
        a.primary = true;
    }
    else if (! installed.any() && product.comingSoon)
    {
        a.text = L ("Bald verfügbar", "Coming soon");
        a.enabled = false;
    }
    else if (! installed.any() && otherSystemOnly)
    {
        a.text = L ("Noch nicht für ", "Not on ") + String (Platform::systemName) + L ("", " yet");
        a.enabled = false;
    }
    else if (! installed.any())
    {
        a.text = release.has_value() ? String (L ("Installieren", "Install"))
               : checking            ? String ("...")
               : noAccess            ? String (L ("Kein Zugriff", "No access"))
                                     : L ("Nicht verfügbar", "Not available");
        a.enabled = release.has_value();
        a.primary = a.enabled;
    }
    else if (installed.launchable != File())
    {
        a.text = L ("Starten", "Launch");
    }
    else
    {
        // "Aktuell" nur, wenn die neueste Version wirklich bekannt ist
        a.text = release.has_value() ? L ("Aktuell ✓", "Up to date ✓") : String (L ("Installiert", "Installed"));
        a.enabled = false;
    }

    return a;
}

//==============================================================================
ProductCard::ProductCard()
{
    primaryButton.onClick = [this] { if (onPrimary) onPrimary(); };
    menuButton.onClick = [this] { if (onMenu) onMenu(); };
    menuButton.setDrawBackground (true);
    addAndMakeVisible (primaryButton);
    addAndMakeVisible (menuButton);
}

void ProductCard::setEntry (const ProductEntry& e)
{
    entry = e;

    const auto a = entry.primaryAction();
    primaryButton.setButtonText (a.text);
    primaryButton.setEnabled (a.enabled);
    // Aktualisieren/Installieren ist die Hauptaktion der Karte -> primär (Bold, Indigo), sonst sekundär
    if (a.primary) ds::makePrimary (primaryButton);
    else           ds::makeSecondary (primaryButton);
    menuButton.setEnabled (! entry.busy);
    repaint();
}

void ProductCard::paint (Graphics& g)
{
    const auto& p = ds::palette();
    auto b = getLocalBounds().toFloat().reduced (0.0f, 4.0f);

    // Karte: Standardrundung, mit Update Akzent-Rand
    ds::fillPanel (g, b, p.backgroundLayer2, ds::radius::medium, entry.hasUpdate() ? p.accentContentDefault : p.borderSubtle);

    // Symbol: Logo aus dem Repo, sonst Fläche in Produktfarbe mit Initialen
    auto r = getLocalBounds().reduced (16, 12);
    auto iconArea = r.removeFromLeft (56).withSizeKeepingCentre (56, 56).toFloat();

    if (logo != nullptr)
    {
        Graphics::ScopedSaveState state (g);
        Path clip;
        clip.addRoundedRectangle (iconArea, ds::radius::large);
        g.reduceClipRegion (clip);
        logo->drawWithin (g, iconArea, RectanglePlacement::centred, 1.0f);
    }
    else
    {
        ColourGradient grad (entry.product.colour.brighter (0.25f), iconArea.getX(), iconArea.getY(),
                             entry.product.colour.darker (0.35f), iconArea.getRight(), iconArea.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (iconArea, ds::radius::large);
        g.setColour (Colours::white.withAlpha (0.95f));
        g.setFont (ds::font (ds::size::s400, ds::Weight::extraBold));
        g.drawText (initialsFor (entry.product.name), iconArea, Justification::centred);
    }

    r.removeFromLeft (14);
    r.setRight (primaryButton.getX() - 12);

    // Name (Überschrift der Karte) + Typen
    auto nameRow = r.removeFromTop (24);
    const auto nameFont = ds::font (ds::size::s300, ds::Weight::extraBold);
    g.setColour (p.neutralContentDefault);
    g.setFont (nameFont);
    const auto nameWidth = jmin ((float) nameRow.getWidth(), GlyphArrangement::getStringWidth (nameFont, entry.product.name) + 6.0f);
    g.drawText (entry.product.name, nameRow.removeFromLeft ((int) nameWidth + 4), Justification::centredLeft);
    g.setColour (p.neutralContentSubdued);
    g.setFont (ds::font (ds::size::s75, ds::Weight::medium));
    g.drawText (partsText (entry.product), nameRow.withTrimmedLeft (6), Justification::centredLeft);

    // Versionen
    String versions;
    if (entry.installed.any())
    {
        versions << L ("Installiert: v", "Installed: v") << entry.installed.version;
        if (entry.release.has_value())
            versions << (entry.hasUpdate() ? L ("   ·   Neu: v", "   ·   New: v") + entry.release->version : L ("   ·   aktuell", "   ·   up to date"));
    }
    else
    {
        versions << L ("Nicht installiert", "Not installed");
        if (entry.release.has_value())
            versions << L ("   ·   Verfügbar: v", "   ·   Available: v") << entry.release->version;
    }

    g.setColour (entry.hasUpdate() ? p.accentContentDefault : p.neutralContentDefault);
    g.setFont (ds::font (ds::size::s100, entry.hasUpdate() ? ds::Weight::medium : ds::Weight::regular));
    g.drawText (versions, r.removeFromTop (20), Justification::centredLeft);

    // Beschreibung
    g.setColour (p.neutralContentSubdued);
    g.setFont (ds::font (ds::size::s75));
    g.drawFittedText (entry.product.description, r.removeFromTop (18), Justification::centredLeft, 1, 0.9f);

    // Status / Fehler
    if (entry.message.isNotEmpty())
    {
        g.setColour (entry.isError ? p.negativeContent : p.accentContentDefault);
        g.setFont (ds::font (ds::size::s75));
        g.drawFittedText (entry.message, r.removeFromTop (18), Justification::centredLeft, 1, 0.85f);
    }

    // Fortschritt
    if (entry.busy && entry.progress >= 0.0f)
    {
        auto bar = getLocalBounds().toFloat().reduced (16.0f, 0.0f).removeFromBottom (11.0f).withHeight (4.0f);
        ds::fillPanel (g, bar, p.trackBackground, ds::radius::full (bar.getHeight()));
        ds::fillPanel (g, bar.withWidth (bar.getWidth() * jlimit (0.0f, 1.0f, entry.progress)), p.accentBackgroundDefault,
                       ds::radius::full (bar.getHeight()));
    }
}

void ProductCard::resized()
{
    auto r = getLocalBounds().reduced (16, 0);
    menuButton.setBounds (r.removeFromRight (34).withSizeKeepingCentre (34, 34));
    r.removeFromRight (8);
    primaryButton.setBounds (r.removeFromRight (140).withSizeKeepingCentre (140, 34));
}

//==============================================================================
LauncherComponent::LauncherComponent (PropertiesFile& p, const File& dataDirectory)
    : props (p), dataDir (dataDirectory)
{
    starttime::mark ("Inhalt: Anfang");
    // --- Seitenleiste ---------------------------------------------------------------------------
    appLogo = Drawable::createFromImageData (BinaryData::faderhausmark_svg, BinaryData::faderhausmark_svgSize);
    logoMark = Drawable::createFromImageData (BinaryData::faderhausmark_svg, BinaryData::faderhausmark_svgSize);
    logoWordmark = Drawable::createFromImageData (BinaryData::faderhauswortmarke_svg, BinaryData::faderhauswortmarke_svgSize);

    const std::pair<SidebarItem*, Page> nav[] = { { &homeItem, Page::home }, { &productsItem, Page::products },
                                                  { &studioItem, Page::studio }, { &samplesItem, Page::samples },
                                                  { &presetsItem, Page::presets }, { &mapItem, Page::map } };
    for (auto [item, target] : nav)
    {
        addAndMakeVisible (item);
        item->onClick = [this, target = target] { showPage (target); };
    }

    // --- Kopfzeile: Suche, Hilfe, Einstellungen, Benachrichtigungen -----------------------------
    addAndMakeVisible (search);
    search.onChange = [this] (const String& t) { applySearch (t); };

    for (auto* b : std::initializer_list<Button*> { &helpButton, &settingsButton, &bellButton })
        addAndMakeVisible (b);

    // Projekt unterstützen: Herz links von "?", nur mit echter Adresse
    addChildComponent (supportButton);
    supportButton.setVisible (dist::hasSupportUrl());
    supportButton.setClickingTogglesState (false);
    supportButton.onClick = [] { URL (dist::supportUrl).launchInDefaultBrowser(); };

    // Seltener Hinweis unten rechts; erster Start merken (7 Tage Schonfrist, nur lokal)
    addChildComponent (supportToast);
    supportToast.onSupport = [] { URL (dist::supportUrl).launchInDefaultBrowser(); };
    if (! props.containsKey ("firstUse"))
    {
        props.setValue ("firstUse", (juce::int64) Time::currentTimeMillis());
        props.saveIfNeeded();
    }

    helpButton.onClick = [this] { showPage (Page::help); };
    settingsButton.onClick = [this] { openSettings(); };
    settingsButton.setClickingTogglesState (false);
    bellButton.onClick = [this] { showNotifications(); };

    // --- Banner über den Seiten -------------------------------------------------------------------
    addChildComponent (banner);
    banner.onClose = [this] { clearBanner(); };

    // Menüs, Glocke und Dialoge öffnen im Fenster; Strg+K springt in die Suche
    pb::overlayHost = this;
    setWantsKeyboardFocus (true);
    addKeyListener (this);

    // --- Home -------------------------------------------------------------------------------------
    home.onOpenProducts = [this] { productsPage.setTab (ProductsPage::Tab::all); showPage (Page::products); };
    home.onOpenGitHub = [] { URL (dist::profileUrl()).launchInDefaultBrowser(); };
    home.onOpenUrl = [] (const String& url) { if (url.isNotEmpty()) URL (url).launchInDefaultBrowser(); };
    home.onPrimary = [this] (int index) { primaryAction (index); };
    homeHolder.attach();
    homeViewport.setViewedComponent (&homeHolder, false);
    homeViewport.setScrollBarsShown (true, false);
    homeViewport.setScrollBarThickness (8);
    addChildComponent (homeViewport);

    // Einmalig (Rückmeldung 05.12.): Standard ist nur VST3. Der frühere Standard "vst3,standalone" lässt sich
    // nicht von einer eigenen Wahl unterscheiden - also umstellen; nur "standalone" allein war sicher gewählt und bleibt.
    if (! props.getBoolValue ("formatsVst3Default", false))
    {
        if (const auto f = props.getValue ("formats"); f.isEmpty() || f == "vst3,standalone" || f == "standalone,vst3")
            props.setValue ("formats", "vst3");
        props.setValue ("formatsVst3Default", true);
        props.saveIfNeeded();
    }

    // --- Products: Alle / Meine / Updates ------------------------------------------------------------
    for (auto& id : StringArray::fromTokens (props.getValue ("library"), ",", {}))
        if (id.isNotEmpty())
            library.insert (id);

    productsPage.onAdd = [this] (int i) { addToLibrary (i); };
    productsPage.onRemove = [this] (int i) { removeFromLibrary (i); };
    productsPage.onPrimary = [this] (int i) { primaryAction (i); };
    productsPage.onMenu = [this] (int i, Component* target) { showMenu (i, target); };
    productsPage.onInstallAll = [this] { installLibrary(); };
    productsPage.onAddCollection = [this] (const String& id) { installCollection (id); };
    productsPage.onUpdateAll = [this] { installAllUpdates(); };
    productsPage.onRefresh = [this] { refresh(); };
    productsPage.onLayoutChanged = [this] { resized(); };
    studioPage.onLayoutChanged = [this] { resized(); };
    helpPage.onLayoutChanged = [this] { resized(); };
    helpPage.onOpenSettings = [this] { openSettings(); };
    helpPage.onOpenUrl = [] (const String& url) { URL (url).launchInDefaultBrowser(); };
    helpPage.onOpenLicenses = [this] { showLicenses(); };
    licensesPage.onLayoutChanged = [this] { resized(); };
    licensesPage.onOpenUrl = [] (const String& url) { URL (url).launchInDefaultBrowser(); };
    productsPage.onOpenUrl = [] (const String& url) { if (url.isNotEmpty()) URL (url).launchInDefaultBrowser(); };
    productsPage.onUninstall = [this] (int i) { if (isPositiveAndBelow (i, (int) entries.size())) uninstall (i); };
    productsPage.onOpenFolder = [this] (int i)
    {
        if (! isPositiveAndBelow (i, (int) entries.size())) return;
        const auto& e = entries[(size_t) i];
        using K = Installer::PartKind;
        Installer::getTarget (e.product, e.installed.app ? K::app : (e.installed.standalone ? K::standalone : K::vst3)).revealToUser();
    };

    // --- Studio Elements, Sample Packs, Hilfe -----------------------------------------------------
    studioPage.setLogos (&logos);
    studioPage.setVst2Folders (getVst2ScanFolders());
    studioPage.onScanFinished = [this]
    {
        // Gefundene Plugins für Vocal Chain ablegen: dort muss dann nicht mehr selbst gesucht werden
        StringArray lines;
        for (auto& f : studioPage.getPluginFiles())
            lines.add (f.getFullPathName());
        dataDir.getChildFile ("plugins.txt").replaceWithText (lines.joinIntoString ("\r\n"));

        if (settingsPage != nullptr)
            settingsPage->refreshValues();
    };

    addChildComponent (samplesPage);
    samplesPage.setCoverFolder (dataDir.getChildFile ("sample-covers"));
    samplesPage.onNeedRoot = [this] { chooseSampleRoot ({}); };

    setUpPresetPages();

    productsHolder.attach();
    studioHolder.attach();
    for (auto [vp, pageComp] : { std::pair<Viewport*, Component*> { &productsViewport, &productsHolder },
                             { &studioViewport, &studioHolder },
                             { &helpViewport, &helpPage },
                             { &licensesViewport, &licensesPage } })
    {
        vp->setViewedComponent (pageComp, false);
        vp->setScrollBarsShown (true, false);
        vp->setScrollBarThickness (8);
        addChildComponent (vp);
    }

    // --- Einstellungen (Zahnrad oben rechts) ----------------------------------------------------------
    settingsPage = std::make_unique<SettingsPage> (*this);
    settingsPage->onLayoutChanged = [this] { resized(); };
    settingsHolder = std::make_unique<PageHolder> (*settingsPage);
    settingsHolder->attach();
    settingsViewport.setViewedComponent (settingsHolder.get(), false);
    settingsViewport.setScrollBarsShown (true, false);
    settingsViewport.setScrollBarThickness (8);
    addChildComponent (settingsViewport);

    setPagesBuffered (true);
    starttime::mark ("Inhalt: Seiten angelegt");

    // Hover der Fensterknöpfe: Windows meldet Bewegungen über ihnen als Rahmen-Ereignisse, deshalb nachsehen
    if (customFrame)
    {
        windowButtonPoll.fn = [this] { pollWindowButtonHover(); };
        windowButtonPoll.startTimerHz (30);
    }

    // Vorschaubilder: Test-Bilder (--snapshot) laden alles sofort (aus --previews <ordner>), damit jedes Bild gleich
    // aussieht. Sonst erst, wenn eine Karte gezeichnet wird, im Hintergrund - das Laden aller ~200 Bilder auf dem
    // UI-Thread kostete beim Start 3-4 s.
    if (testRun)
    {
        for (const auto& f : (previewsOverride.isDirectory() ? previewsOverride : getPreviewCacheFile ("x").getParentDirectory())
                                 .findChildFiles (File::findFiles, false, "*.png"))
        {
            MemoryBlock png;
            if (f.loadFileAsData (png))
                applyPreview (f.getFileNameWithoutExtension(), png, false);
        }
    }
    else
    {
        pb::paint::onPreviewMissing = [this] (const String& id) { requestPreview (id); };
        pb::paint::previewHookOwner = this;
    }
    starttime::mark ("Inhalt: Vorschaubilder vorbereitet");

    // VST3-Installationsordner (leer = Standard: Common Files\VST3\Faderhaus, den jede DAW durchsucht)
    if (const auto vst3 = props.getValue ("vst3Folder"); vst3.isNotEmpty() && File::isAbsolutePath (vst3))
        Installer::setVst3Folder (File (vst3));

    // Übernommene Installationen (Plugin suchen…): vor dem Erkennen laden, Änderungen gleich speichern
    Installer::adoptedFromText (props.getValue ("adopted"));
    Installer::setAdoptedChangedCallback ([sp = SafePointer<LauncherComponent> (this)]
    {
        MessageManager::callAsync ([sp]
        {
            if (sp == nullptr || testRun)
                return;
            sp->props.setValue ("adopted", Installer::adoptedToText());
            sp->props.saveIfNeeded();
        });
    });

    // Öffentlich gibt es keinen Token mehr: einen alten (verschlüsselt gespeicherten) nicht weiter aufheben
    if (dist::isPublic() && ! testRun && props.containsKey ("githubToken"))
    {
        props.removeValue ("githubToken");
        props.saveIfNeeded();
    }

    // Katalog: zuletzt geladener Stand, sonst die eingebaute Fassung
    const auto cached = dataDir.getChildFile ("catalog.json");
    String json = cached.existsAsFile() ? cached.loadFileAsString() : String();
    if (Catalog::parse (json).empty())
        json = Catalog::builtInJson();
    if (catalogOverride.existsAsFile())
        json = catalogOverride.loadFileAsString();
    loadCatalog (json, false);

    // Öffentlich: Versionen und News vom letzten Start, bis die frischen da sind (refresh holt sie gleich danach)
    if (dist::isPublic() && ! testRun)
    {
        PublicIndex::Index index;
        if (const auto v = dataDir.getChildFile ("versions.json"); v.existsAsFile() && PublicIndex::parseVersions (v.loadFileAsString(), index))
            applyIndex (index, true, {}, true);
        if (const auto n = dataDir.getChildFile ("news.json"); n.existsAsFile())
            news = PublicIndex::parseNews (n.loadFileAsString());
    }
    starttime::mark ("Inhalt: Katalog geladen");

    {
        std::vector<Product> products;
        for (auto& e : entries) products.push_back (e.product);
        Installer::cleanUpLeftovers (products);
    }
    starttime::mark ("Inhalt: Reste aufgeraeumt");

    checkOldVst3Folder();
    starttime::mark ("Inhalt: alter VST3-Ordner geprueft");

    // FL Studio: neue .fst (nach einem Plugin-Scan in FL) gleich beim Start einsortieren
    Timer::callAfterDelay (2500, [sp = SafePointer<LauncherComponent> (this)] { if (sp != nullptr) sp->autoSortFlStudio(); });

    setSize (1240, 820);
    showPage (Page::home);
    triggerAsyncUpdate();
    startTimer (1000);
    starttime::mark ("Inhalt: fertig");

    Timer::callAfterDelay (300, [sp = SafePointer<LauncherComponent> (this)] { if (sp != nullptr) sp->refresh(); });

    // Plugins einmal im Hintergrund suchen, auch ohne Studio Elements zu öffnen (Liste für Vocal Chain)
    Timer::callAfterDelay (4000, [sp = SafePointer<LauncherComponent> (this)]
    {
        if (sp != nullptr && ! sp->studioScanned)
            sp->scanPlugins();
    });
}

LauncherComponent::~LauncherComponent()
{
    if (pluginSearch != nullptr)
        pluginSearch->cancel = true;
    if (pb::overlayHost == this)
        pb::overlayHost = nullptr;
    if (pb::paint::previewHookOwner == this)
    {
        pb::paint::onPreviewMissing = nullptr;
        pb::paint::previewHookOwner = nullptr;
    }
    closeOverlay();
    stopTimer();
    cancelPendingUpdate();
    shuttingDown->store (true);
    previewPool.removeAllJobs (true, 5000);
    pool.removeAllJobs (true, 20000);
    imagePool.removeAllJobs (true, 20000);
    homeViewport.setViewedComponent (nullptr, false);
    helpViewport.setViewedComponent (nullptr, false);
    licensesViewport.setViewedComponent (nullptr, false);
    settingsViewport.setViewedComponent (nullptr, false);

    for (auto* vp : { &productsViewport, &studioViewport })
        vp->setViewedComponent (nullptr, false);
}

//==============================================================================
String LauncherComponent::getToken() const
{
    return Platform::unprotectString (props.getValue ("githubToken"));
}

void LauncherComponent::setToken (const String& token)
{
    const auto t = token.trim();
    props.setValue ("githubToken", t.isEmpty() ? String() : Platform::protectString (t));
    props.saveIfNeeded();
}

//==============================================================================
void LauncherComponent::loadCatalog (const String& json, bool fromNetwork)
{
    String error;
    auto products = Catalog::parse (json, &error);

    if (products.empty())
    {
        if (fromNetwork)
            Logger::writeToLog (L ("Katalog vom Server unbrauchbar: ", "Catalog from server unusable: ") + error);
        return;
    }

    if (fromNetwork && catalogOverride != File())
        return;   // Test: Katalog aus Datei bleibt

    if (fromNetwork)
        dataDir.getChildFile ("catalog.json").replaceWithText (json);

    if (json == catalogJson)
        return;

    catalogJson = json;
    catalogMeta = Catalog::parseMeta (json);

    // Bestehende Zustände (Releases, Meldungen) für gleich gebliebene Produkte übernehmen
    std::vector<ProductEntry> newEntries;
    for (auto& prod : products)
    {
        ProductEntry e;
        for (auto& old : entries)
            if (old.product.id == prod.id)
                e = old;

        e.product = prod;
        e.installed = Installer::detect (prod);
        newEntries.push_back (std::move (e));

        // zwischengespeichertes Logo sofort anzeigen
        if (logos.find (prod.id) == logos.end())
            if (const auto cached = getLogoCacheFile (prod); cached.existsAsFile())
                applyLogo (prod.id, cached.loadFileAsString(), false);
    }

    entries = std::move (newEntries);
    rebuildCards();
    starttime::mark ("Katalog: " + String ((int) entries.size()) + " Produkte erkannt (detect + Logos)");

    // Installierte Programme bekommen Startmenü-Verknüpfung und Eintrag unter Einstellungen › Apps (auch nachträglich
    // für ältere Installationen; Version und Pfad werden nachgezogen). Nicht in Bildschirmfotos/Tests.
    // Erst nach dem Start (kostet ~40 ms Registry, Verknüpfungen, Ordnergrößen), mehrere Aufrufe zusammen.
    if (! snapshotMode && catalogOverride == File() && ! programEntriesPending)
    {
        programEntriesPending = true;
        Timer::callAfterDelay (2000, [sp = SafePointer<LauncherComponent> (this)]
        {
            if (sp == nullptr || snapshotMode)
                return;
            sp->programEntriesPending = false;
            std::vector<Product> current;
            for (auto& e : sp->entries)
                current.push_back (e.product);
            Installer::syncProgramEntries (current);
            starttime::mark ("Windows-Eintraege abgeglichen (nach dem Start)");
        });
    }
}

void LauncherComponent::requestRemove (const String& id)
{
    for (int i = 0; i < (int) entries.size(); ++i)
        if (entries[(size_t) i].product.id == id)
        {
            auto& e = entries[(size_t) i];
            e.installed = Installer::detect (e.product);
            if (! e.installed.any())
            {
                Installer::syncProgramEntry (e.product);   // nichts mehr da: nur Eintrag und Verknüpfung weg
                updateCard (i);
                return;
            }
            productsPage.openProduct (i);
            showPage (Page::products);
            uninstall (i);
            return;
        }

    Installer::removeProgramEntry (id);   // nicht im Katalog: nur der Eintrag
}

//==============================================================================
// Plugin suchen

namespace
{
    enum FoundAction { adoptMove = 0, adoptHere, ignoreIt, recycle };
}

String LauncherComponent::shortPathOf (const File& f) const
{
    const String sep (File::getSeparatorString());
    auto bits = StringArray::fromTokens (f.getFullPathName(), sep, {});
    bits.removeEmptyStrings();
    if (bits.size() <= 5)
        return f.getFullPathName();
    return (! Platform::isWindows ? sep : String()) + bits[0] + sep + String::fromUTF8 ("…") + sep
         + bits[bits.size() - 3] + sep + bits[bits.size() - 2] + sep + bits[bits.size() - 1];
}

void LauncherComponent::searchForPlugins (int index)
{
    if (! isPositiveAndBelow (index, (int) entries.size()) || pluginSearch != nullptr)
        return;

    // Start im VST3-Ordner (dort liegen auch Plugins anderer Hersteller); jeder Ordner geht, z.B. Downloads oder D:\VST
    auto start = Installer::getDefaultVst3Folder().getParentDirectory();
    if (! start.isDirectory())
        start = File::getSpecialLocation (File::userHomeDirectory);

    pluginSearchChooser = std::make_unique<FileChooser> (L ("Ordner wählen, in dem gesucht wird", "Choose a folder to search"), start);
    pluginSearchChooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories,
                                      [sp = SafePointer<LauncherComponent> (this), id = entries[(size_t) index].product.id] (const FileChooser& fc)
    {
        if (sp != nullptr && fc.getResult().isDirectory())
            sp->searchForPluginsIn (fc.getResult(), id);
    });
}

void LauncherComponent::showPluginSearchProgress (const File& folder)
{
    if (pluginSearch == nullptr)
        return;

    setBanner (BannerKind::info, L ("Suche nach Plugins …", "Searching for plugins …"),
               shortPathOf (folder) + String::fromUTF8 (" · ") + String (pluginSearch->foldersScanned.load())
                   + L (" Ordner durchsucht", " folders searched"),
               L ("Abbrechen", "Cancel"), [this] { if (pluginSearch != nullptr) pluginSearch->cancel = true; });

    Timer::callAfterDelay (250, [sp = SafePointer<LauncherComponent> (this), folder] { if (sp != nullptr) sp->showPluginSearchProgress (folder); });
}

void LauncherComponent::searchForPluginsIn (const File& folder, const String& clickedId)
{
    if (pluginSearch != nullptr)
        return;

    pluginSearch = std::make_shared<PluginFinder::Control>();
    rememberSearchFolder (folder);
    showPluginSearchProgress (folder);

    std::vector<Product> products;
    for (auto& e : entries)
        products.push_back (e.product);

    Thread::launch ([sp = SafePointer<LauncherComponent> (this), control = pluginSearch, folder, clickedId, products]
    {
        auto found = PluginFinder::search (folder, products, *control);
        MessageManager::callAsync ([sp, control, folder, clickedId, found = std::move (found)]
        {
            if (sp == nullptr)
                return;
            const bool cancelled = control->cancel.load();
            sp->pluginSearch.reset();
            sp->clearBanner();
            if (! cancelled)
                sp->showFoundPlugins (folder, clickedId, found);
        });
    });
}

void LauncherComponent::rememberSearchFolder (const File& folder)
{
    if (testRun)
        return;
    auto folders = StringArray::fromLines (props.getValue ("pluginSearchFolders"));
    folders.removeEmptyStrings();
    folders.removeString (folder.getFullPathName(), true);
    folders.insert (0, folder.getFullPathName());
    while (folders.size() > 6)
        folders.remove (folders.size() - 1);
    props.setValue ("pluginSearchFolders", folders.joinIntoString ("\n"));
}

void LauncherComponent::showFoundPlugins (const File& folder, const String& clickedId, const std::vector<PluginFinder::Found>& found)
{
    using K = Installer::PartKind;
    const auto kindName = [] (K k) { return k == K::vst3 ? String ("VST3") : k == K::app ? String ("App") : String ("Standalone"); };

    struct Item { PluginFinder::Found f; FoundPluginsDialog::Row row; std::vector<int> actions; };
    std::vector<Item> items;
    std::set<String> firstSeen;   // Produkt+Teil, für das schon eine Zeile "übernehmen" vorschlägt
    String clickedName;

    // je Produkt und Teil die neueste Version zuerst: die wird zum Übernehmen vorgeschlagen, ältere Kopien nicht
    auto sorted = found;
    std::stable_sort (sorted.begin(), sorted.end(), [] (const PluginFinder::Found& a, const PluginFinder::Found& b)
    {
        if (a.productId != b.productId) return a.productId < b.productId;
        if (a.kind != b.kind)           return (int) a.kind < (int) b.kind;
        return GitHub::compareVersions (a.version.isEmpty() ? "0" : a.version, b.version.isEmpty() ? "0" : b.version) > 0;
    });

    for (auto& f : sorted)
    {
        const auto* e = [&]() -> const ProductEntry* { for (auto& x : entries) if (x.product.id == f.productId) return &x; return nullptr; }();
        if (e == nullptr)
            continue;
        if (Installer::isManagedLocation (e->product, f.kind, f.location))
            continue;   // liegt schon dort, wo Faderhaus es verwaltet

        const bool installedHere = f.kind == K::vst3 ? e->installed.vst3 : f.kind == K::app ? e->installed.app : e->installed.standalone;
        const auto key = f.productId + "/" + kindName (f.kind);
        const bool duplicateOfRow = firstSeen.count (key) > 0;

        Item it;
        it.f = f;
        auto& row = it.row;
        row.title = e->product.name;
        row.path = shortPathOf (f.location);
        row.clicked = f.productId == clickedId;

        StringArray detail { kindName (f.kind) + (f.version.isNotEmpty() ? " " + f.version : String()) };
        if (f.oldName)
            detail.add (L ("früherer Name", "former name"));

        if (installedHere)
        {
            // schon installiert (z.B. im VST3-Ordner) und hier noch einmal: doppelt - die DAW zeigt es sonst zweimal
            row.warning = true;
            detail.add (L ("doppelt – schon installiert: ", "duplicate – already installed: ") + shortPathOf (Installer::getTarget (e->product, f.kind)));
            row.choices = { L ("Ignorieren", "Ignore"), L ("In den Papierkorb", "Move to Recycle Bin") };
            it.actions = { ignoreIt, recycle };
        }
        else
        {
            if (e->release.has_value() && f.version.isNotEmpty() && GitHub::compareVersions (e->release->version, f.version) > 0)
                detail.add (L ("Update auf ", "update to ") + e->release->version + L (" verfügbar", " available"));
            if (duplicateOfRow)
            {
                row.warning = true;
                detail.add (L ("doppelt gefunden", "found twice"));
            }

            if (f.kind == K::vst3)
            {
                row.choices = { L ("In den VST3-Ordner übernehmen", "Adopt into VST3 folder"), L ("Hier übernehmen", "Adopt here"),
                                L ("Ignorieren", "Ignore"), L ("In den Papierkorb", "Move to Recycle Bin") };
                it.actions = { adoptMove, adoptHere, ignoreIt, recycle };
            }
            else
            {
                row.choices = { L ("Übernehmen", "Adopt"), L ("Ignorieren", "Ignore"), L ("In den Papierkorb", "Move to Recycle Bin") };
                it.actions = { adoptHere, ignoreIt, recycle };
            }
            // der erste Fund je Produkt wird übernommen, weitere bleiben (Ignorieren) - doppelt übernehmen geht nicht
            row.choice = duplicateOfRow ? (f.kind == K::vst3 ? 2 : 1) : 0;
            firstSeen.insert (key);
        }

        row.detail = detail.joinIntoString (String::fromUTF8 (" · "));
        if (row.clicked)
            clickedName = row.title;
        items.push_back (std::move (it));
    }

    // angeklicktes Produkt oben
    std::stable_partition (items.begin(), items.end(), [] (const Item& i) { return i.row.clicked; });

    String clickedProductName;
    for (auto& e : entries)
        if (e.product.id == clickedId)
            clickedProductName = e.product.name;

    if (items.empty())
    {
        ConfirmDialog::Options o;
        o.title = L ("Nichts gefunden", "Nothing found");
        o.message = L ("In diesem Ordner liegt kein Faderhaus-Plugin, das nicht schon verwaltet wird.",
                       "This folder contains no Faderhaus plugin that isn't already managed.");
        o.paths = { { L ("Ordner", "Folder"), shortPathOf (folder) } };
        o.cancelText = "OK";
        o.dangerous = false;
        confirm (o, nullptr);
        return;
    }

    String message;
    if (clickedName.isEmpty() && clickedProductName.isNotEmpty())
        message = clickedProductName + L (" liegt dort nicht – aber diese Produkte:", " isn't there – but these products are:");
    else
        message = L ("Übernommene Produkte zählen als installiert: kein zweites Mal laden, Updates kommen an ihren Ort.",
                     "Adopted products count as installed: no second download, updates go to where they are.");

    std::vector<FoundPluginsDialog::Row> rows;
    for (auto& it : items)
        rows.push_back (it.row);

    const int maxH = jmax (320, getHeight() - 80);
    auto dialog = std::make_unique<FoundPluginsDialog> (L ("Gefundene Plugins", "Plugins found"), message, std::move (rows),
                                                        L ("Ausführen", "Apply"), maxH);
    SafePointer<LauncherComponent> self (this);
    dialog->onResult = [self, items] (bool ok, std::vector<int> choices)
    {
        MessageManager::callAsync ([self, ok, choices, items]
        {
            if (self == nullptr) return;
            self->closeOverlay();
            if (! ok) return;

            std::vector<std::tuple<String, Installer::PartKind, File, int>> actions;
            for (size_t i = 0; i < items.size() && i < choices.size(); ++i)
                if (const int a = items[i].actions[(size_t) jlimit (0, (int) items[i].actions.size() - 1, choices[i])]; a != ignoreIt)
                    actions.push_back ({ items[i].f.productId, items[i].f.kind, items[i].f.location, a });
            self->applyFoundChoices (actions);
        });
    };
    showOverlay (std::move (dialog), true);
}

void LauncherComponent::applyFoundChoices (std::vector<std::tuple<String, Installer::PartKind, File, int>> actions)
{
    if (actions.empty())
        return;

    std::vector<Product> products;
    for (auto& e : entries)
        products.push_back (e.product);

    setBanner (BannerKind::info, L ("Übernehme …", "Adopting …"));

    // im Hintergrund: der VST3-Ordner kann einmal eine Windows-Abfrage brauchen, Verschieben über Laufwerke dauert
    Thread::launch ([sp = SafePointer<LauncherComponent> (this), actions, products]
    {
        StringArray errors;
        int adopted = 0, recycled = 0;
        std::set<String> done;   // Produkt+Teil schon übernommen: ein zweites Mal nicht

        for (auto& [id, kind, location, action] : actions)
        {
            const auto it = std::find_if (products.begin(), products.end(), [&id = id] (const Product& p) { return p.id == id; });
            if (it == products.end())
                continue;
            const auto key = id + "/" + String ((int) kind);

            if (action == recycle)
            {
                if (const auto r = Installer::moveToRecycleBin (kind, location); r.ok) ++recycled;
                else errors.add (r.error);
                continue;
            }

            const auto inst = Installer::detect (*it);
            const bool have = kind == Installer::PartKind::vst3 ? inst.vst3 : kind == Installer::PartKind::app ? inst.app : inst.standalone;
            if (done.count (key) > 0 || have)
            {
                errors.add (it->name + L (": schon übernommen – die zweite Kopie bleibt, wo sie ist.", ": already adopted – the second copy stays where it is."));
                continue;
            }

            if (const auto r = Installer::adopt (*it, kind, location, action == adoptMove); r.ok)
            {
                ++adopted;
                done.insert (key);
            }
            else
                errors.add (it->name + ": " + r.error);
        }

        MessageManager::callAsync ([sp, errors, adopted, recycled]
        {
            if (sp == nullptr)
                return;
            for (int i = 0; i < (int) sp->entries.size(); ++i)
                sp->redetect (i);

            StringArray summary;
            if (adopted > 0)  summary.add (String (adopted) + L (" übernommen", " adopted"));
            if (recycled > 0) summary.add (String (recycled) + L (" in den Papierkorb gelegt", " moved to the Recycle Bin"));

            if (! errors.isEmpty())
                sp->setBanner (BannerKind::error, L ("Nicht alles hat geklappt.", "Not everything worked."), errors.joinIntoString ("  |  "),
                               {}, nullptr, {}, nullptr, true);
            else
                sp->setBanner (BannerKind::success, summary.joinIntoString (", ") + ".", {}, {}, nullptr, {}, nullptr, true);
            sp->autoSortFlStudio();
        });
    });
}

void LauncherComponent::installChecked (int index)
{
    if (! isPositiveAndBelow (index, (int) entries.size()))
        return;
    auto& e = entries[(size_t) index];
    if (e.installed.any() || e.busy || ! e.release.has_value() || testRun)
    {
        install (index);
        return;
    }

    // Bekannte Orte: VST3-Ordner (auch andere Hersteller-Unterordner), Downloads, früher durchsuchte Ordner
    std::vector<std::pair<File, int>> roots { { Installer::getDefaultVst3Folder().getParentDirectory(), 3 },
                                              { Platform::downloadsFolder(), 3 } };
    for (auto& path : StringArray::fromLines (props.getValue ("pluginSearchFolders")))
        if (path.isNotEmpty() && File::isAbsolutePath (path) && File (path).isDirectory())
            roots.push_back ({ File (path), 6 });

    e.message = L ("Sehe nach, ob es schon irgendwo liegt …", "Checking whether it's already somewhere …");
    updateCard (index);

    Thread::launch ([sp = SafePointer<LauncherComponent> (this), product = e.product, roots]
    {
        std::vector<PluginFinder::Found> hits;
        for (auto& [root, depth] : roots)
        {
            PluginFinder::Control control;
            for (auto& f : PluginFinder::search (root, { product }, control, depth, 20000))
                if (! Installer::isManagedLocation (product, f.kind, f.location)
                    && std::none_of (hits.begin(), hits.end(), [&f] (const PluginFinder::Found& h) { return h.location == f.location; }))
                    hits.push_back (f);
        }

        MessageManager::callAsync ([sp, product, hits]
        {
            if (sp == nullptr)
                return;
            int index = -1;
            for (int i = 0; i < (int) sp->entries.size(); ++i)
                if (sp->entries[(size_t) i].product.id == product.id)
                    index = i;
            if (index < 0)
                return;
            sp->entries[(size_t) index].message.clear();
            sp->updateCard (index);

            if (hits.empty())
            {
                sp->install (index);
                return;
            }

            const auto& first = hits.front();
            ConfirmDialog::Options o;
            o.title = lang::isGerman() ? product.name + " ist schon da" : product.name + " is already here";
            o.message = L ("Es liegt schon auf diesem PC. Übernehmen statt ein zweites Mal installieren? Updates kommen dann dorthin.",
                           "It's already on this PC. Adopt it instead of installing it a second time? Updates will then go there.");
            for (size_t i = 0; i < hits.size() && i < 3; ++i)
                o.paths.push_back ({ hits[i].kind == Installer::PartKind::vst3 ? String ("VST3") : String ("Programm"),
                                     sp->shortPathOf (hits[i].location) + (hits[i].version.isNotEmpty() ? "  (" + hits[i].version + ")" : String()) });
            if (first.kind == Installer::PartKind::vst3)
            {
                o.checkText = L ("In den VST3-Ordner verschieben (dort findet es jede DAW)", "Move into the VST3 folder (every DAW finds it there)");
                o.checked = true;
            }
            o.confirmText = L ("Übernehmen", "Adopt");
            o.cancelText = L ("Trotzdem installieren", "Install anyway");
            o.dangerous = false;
            o.focusConfirm = true;

            sp->ask (o, [sp, product, first] (bool adoptIt, bool move)
            {
                if (sp == nullptr)
                    return;
                if (adoptIt)
                    sp->applyFoundChoices ({ { product.id, first.kind, first.location,
                                               first.kind == Installer::PartKind::vst3 && move ? (int) adoptMove : (int) adoptHere } });
                else
                    for (int i = 0; i < (int) sp->entries.size(); ++i)
                        if (sp->entries[(size_t) i].product.id == product.id)
                            sp->install (i);
            });
        });
    });
}

File LauncherComponent::getLogoCacheFile (const Product& product) const
{
    // Mit "icon" hängt der Pfad (z.B. icons/v1/...) im Dateinamen: neue Icons ersetzen den alten Zwischenspeicher sofort
    auto name = File::createLegalFileName (product.id);
    if (product.icon.isNotEmpty())
        name << "-" << String::toHexString (product.icon.hashCode());
    return dataDir.getChildFile ("logos").getChildFile (name + ".svg");
}

File LauncherComponent::getLogoCacheFile (const String& id) const
{
    for (auto& e : entries)
        if (e.product.id == id)
            return getLogoCacheFile (e.product);
    return dataDir.getChildFile ("logos").getChildFile (File::createLegalFileName (id) + ".svg");
}

void LauncherComponent::applyLogo (const String& id, const String& svgText, bool saveToCache)
{
    const auto utf8 = svgText.toStdString();
    std::shared_ptr<Drawable> drawable (Drawable::createFromImageData (utf8.data(), utf8.size()));

    if (drawable == nullptr)
        return; // kein gültiges SVG -> Initialen bleiben

    logos[id] = drawable;

    if (saveToCache)
    {
        const auto file = getLogoCacheFile (id);
        file.getParentDirectory().createDirectory();
        if (! file.existsAsFile() || file.loadFileAsString() != svgText)
            file.replaceWithText (svgText);
    }

    triggerAsyncUpdate();
}

void LauncherComponent::rebuildCards()
{
    // Alle Seiten (Home, Products, Downloads, Glocke) bauen sich gesammelt neu auf
    triggerAsyncUpdate();
}

void LauncherComponent::updateCard (int)
{
    triggerAsyncUpdate();
}

void LauncherComponent::redetect (int index)
{
    if (! isPositiveAndBelow (index, (int) entries.size()))
        return;

    entries[(size_t) index].installed = Installer::detect (entries[(size_t) index].product);
    updateCard (index);
}

void LauncherComponent::updateHeader()
{
    // Zähler und Sammelknöpfe stehen jetzt auf der Produktseite und an der Glocke
    triggerAsyncUpdate();
}

//==============================================================================
void LauncherComponent::addToLibrary (int index)
{
    if (! isPositiveAndBelow (index, (int) entries.size()))
        return;

    library.insert (entries[(size_t) index].product.id);
    StringArray ids;
    for (auto& id : library) ids.add (id);
    props.setValue ("library", ids.joinIntoString (","));
    triggerAsyncUpdate();
}

void LauncherComponent::removeFromLibrary (int index)
{
    if (! isPositiveAndBelow (index, (int) entries.size()))
        return;

    library.erase (entries[(size_t) index].product.id);
    StringArray ids;
    for (auto& id : library) ids.add (id);
    props.setValue ("library", ids.joinIntoString (","));
    triggerAsyncUpdate();
}

void LauncherComponent::installLibrary()
{
    for (int i = 0; i < (int) entries.size(); ++i)
    {
        const auto& e = entries[(size_t) i];
        if (library.count (e.product.id) > 0 && ! e.installed.any() && e.release.has_value() && ! e.busy)
            install (i);
    }
}

void LauncherComponent::installCollection (const String& collectionId)
{
    // Alles aus der Collection in "Meine Produkte" und installieren, was noch fehlt (wie "Alle installieren")
    for (auto& e : entries)
        if (e.product.collections.contains (collectionId))
            library.insert (e.product.id);

    StringArray ids;
    for (auto& id : library) ids.add (id);
    props.setValue ("library", ids.joinIntoString (","));
    props.saveIfNeeded();

    for (int i = 0; i < (int) entries.size(); ++i)
    {
        const auto& e = entries[(size_t) i];
        if (e.product.collections.contains (collectionId) && ! e.installed.any() && e.release.has_value() && ! e.busy)
            install (i);
    }

    triggerAsyncUpdate();
}

//==============================================================================
bool LauncherComponent::flSortEnabled() const
{
    return props.getBoolValue ("flSort", false);
}

void LauncherComponent::setFlSortEnabled (bool on)
{
    props.setValue ("flSort", on);
    props.saveIfNeeded();
    if (on)
        sortIntoFlStudio();
}

bool LauncherComponent::hasFlStudio() const
{
    return getFlDatabase().isDirectory();
}

FlStudio::Result LauncherComponent::sortIntoFlStudio()
{
    std::vector<FlStudio::Item> items;
    for (auto& e : entries)
        if (e.product.vst3.isUsed() && e.installed.vst3)
            if (auto* cat = catalogMeta.categoryOf (e.product); cat != nullptr && cat->flFolder.isNotEmpty())
                items.push_back ({ e.product.id, e.product.name, e.product.vst3.bundle, cat->flFolder, e.product.vst3.oldBundles });

    const auto result = FlStudio::sort (getFlDatabase(), items,
                                       (flDatabaseOverride != File() ? flDatabaseOverride.getParentDirectory() : dataDir).getChildFile ("fl-sorted.txt"));

    for (auto& line : result.log)
        Logger::writeToLog ("FL Studio: " + line);

    flSortStatus = result.summary();
    flSortWaiting = result.waiting > 0 && result.error.isEmpty();
    flSortCountdown = 120;

    if (settingsPage != nullptr)
        settingsPage->refreshValues();

    return result;
}

void LauncherComponent::autoSortFlStudio()
{
    if (flSortEnabled() && (! testRun || flDatabaseOverride != File()) && hasFlStudio())
        sortIntoFlStudio();
}

void LauncherComponent::timerCallback()
{
    // FL Studio legt die .fst erst beim nächsten Plugin-Scan an: solange etwas wartet, alle 2 Minuten nachsehen
    if (flSortWaiting && --flSortCountdown <= 0)
        autoSortFlStudio();

    maybeShowSupportToast();

    // alle 6 Stunden von selbst nachsehen
    if (lastCheck != Time() && Time::getCurrentTime() - lastCheck > RelativeTime::hours (6))
        refresh();
}

//==============================================================================
void LauncherComponent::setBanner (BannerKind kind, const String& title, const String& detail, const String& buttonText,
                                   std::function<void()> action, const String& secondText, std::function<void()> secondAction,
                                   bool closable)
{
    const auto& t = pb::T();
    const bool show = title.isNotEmpty();
    const auto dot = kind == BannerKind::update  ? t.statusUpd
                   : kind == BannerKind::error   ? t.statusErr
                   : kind == BannerKind::warning ? t.statusUpd
                   : kind == BannerKind::success ? t.statusOk
                                                 : t.accent;
    banner.set (dot, title, detail);
    // Reihenfolge von rechts: erster Knopf ganz rechts. Mit zwei Knöpfen sind beide sekundär (wie im Entwurf).
    if (secondText.isNotEmpty())
        banner.setButtons (secondText, std::move (secondAction), buttonText, std::move (action), false);
    else
        banner.setButtons (buttonText, std::move (action), {}, nullptr, kind != BannerKind::error);
    banner.setClosable (closable);
    banner.setVisible (show);

    if (show != bannerVisible)
    {
        bannerVisible = show;
        resized();
    }

    repaint();
}

void LauncherComponent::refresh()
{
    starttime::mark ("Aktualisieren: Anfang");
    for (int i = 0; i < (int) entries.size(); ++i)
    {
        entries[(size_t) i].installed = Installer::detect (entries[(size_t) i].product);
        if (! entries[(size_t) i].busy)
        {
            entries[(size_t) i].message.clear();
            entries[(size_t) i].isError = false;
        }
        updateCard (i);
    }
    starttime::mark ("Aktualisieren: alle Produkte neu erkannt");

    if (dist::isPublic())
    {
        refreshPublic();
        return;
    }

    const auto token = getToken();
    const auto launcherRepo = dist::launcherRepo();

    if (token.isEmpty())
    {
        setBanner (BannerKind::error, L ("Kein GitHub-Token.", "No GitHub token."),
                   L ("Ohne Token sieht Faderhaus deine privaten Repos nicht.", "Without a token, Faderhaus can't see your private repos."),
                   L ("Token eintragen", "Enter token"), [this] { openSettings(); });

        for (int i = 0; i < (int) entries.size(); ++i)
        {
            entries[(size_t) i].release.reset();
            entries[(size_t) i].message = L ("Ohne GitHub-Token keine Versionsinfo.", "No version info without a GitHub token.");
            entries[(size_t) i].isError = false;
            updateCard (i);
        }
        return;
    }

    if (! selfUpdating)
        clearBanner();

    reposWithoutAccess.clear();
    online = Online::checking;

    for (int i = 0; i < (int) entries.size(); ++i)
    {
        entries[(size_t) i].checking = true;
        entries[(size_t) i].noAccess = false;
        updateCard (i);
    }

    // 1. Katalog vom Server, 2. Releases aller Produkte und des Launchers
    pool.addJob ([sp = SafePointer<LauncherComponent> (this), token, launcherRepo]
    {
        String json;
        const auto r = GitHub::getFileContent (launcherRepo, "catalog.json", token, json);
        const bool launcherNoAccess = ! r.ok && r.status == 404 && ! GitHub::canSeeRepo (launcherRepo, token);

        if (! r.ok)
            Logger::writeToLog (L ("Katalog laden: ", "Loading catalog: ") + r.error);

        MessageManager::callAsync ([sp, r, json, token, launcherNoAccess, launcherRepo]
        {
            if (sp == nullptr)
                return;

            if (r.ok)
                sp->loadCatalog (json, true);

            // Leiste unten: ohne Verbindung (Status 0) "Offline", sonst erreichbar
            sp->online = (r.ok || r.status != 0) ? Online::online : Online::offline;

            if (launcherNoAccess)
                sp->noteNoAccess (launcherRepo);

            struct RepoInfo { String id, repo, logo, logoRepo; };
            std::vector<RepoInfo> repos;
            for (auto& e : sp->entries)
            {
                // einheitliches Icon aus dem öffentlichen Daten-Repo hat Vorrang vor dem Logo im Produkt-Repo
                const bool hasIcon = e.product.icon.isNotEmpty();
                repos.push_back ({ e.product.id, dist::repoOf (e.product), hasIcon ? e.product.icon : e.product.logo,
                                   hasIcon ? String (dist::publicRepo) : dist::repoOf (e.product) });
            }

            sp->pool.addJob ([sp, repos, token, launcherRepo]
            {
                GitHub::Release launcher;
                const auto lr = GitHub::getLatestRelease (launcherRepo, token, launcher);

                // Pushes am Launcher selbst erscheinen auch bei den Neuigkeiten
                std::vector<GitHub::Commit> launcherPushes;
                if (GitHub::getRecentCommits (launcherRepo, token, 5, launcherPushes).ok)
                    MessageManager::callAsync ([sp, launcherPushes]
                    {
                        if (sp != nullptr) { sp->launcherCommits = launcherPushes; sp->triggerAsyncUpdate(); }
                    });

                MessageManager::callAsync ([sp, lr, launcher]
                {
                    if (sp == nullptr || ! lr.ok)
                        return;

                    sp->launcherRelease = launcher;
                    if (! sp->selfUpdating && sp->reposWithoutAccess.isEmpty()
                        && GitHub::compareVersions (launcher.version, JUCE_APPLICATION_VERSION_STRING) > 0)
                        sp->setBanner (BannerKind::update, L ("Ein Faderhaus-Update ist verfügbar.", "A Faderhaus update is available."),
                                       "Version " + launcher.version + L (" – Faderhaus startet danach neu.", " – Faderhaus restarts afterwards."),
                                       L ("Aktualisieren", "Update"), [sp] { if (sp != nullptr) sp->startSelfUpdate(); }, {}, nullptr, true);
                });

                for (auto& [id, repo, logoPath, logoRepo] : repos)
                {
                    GitHub::Release rel;
                    const auto res = GitHub::getLatestRelease (repo, token, rel);

                    // Logo aus dem Repo (falls im Katalog angegeben)
                    if (logoPath.isNotEmpty())
                    {
                        String svg;
                        if (GitHub::getFileContent (logoRepo, logoPath, token, svg).ok)
                            MessageManager::callAsync ([sp, id = id, svg] { if (sp != nullptr) sp->applyLogo (id, svg, true); });
                    }

                    // Vorschaubild (previews/<id>.png im Launcher-Repo) für die Neuigkeiten-Karten
                    {
                        MemoryBlock png;
                        if (GitHub::getFileBytes (launcherRepo, "previews/" + id + ".png", token, png).ok && png.getSize() > 0)
                            MessageManager::callAsync ([sp, id = id, png] { if (sp != nullptr) sp->applyPreview (id, png, true); });
                    }

                    // letzte Pushes (Neuigkeiten, Benachrichtigungen)
                    std::vector<GitHub::Commit> pushes;
                    if (GitHub::getRecentCommits (repo, token, 5, pushes).ok)
                        MessageManager::callAsync ([sp, id = id, pushes]
                        {
                            if (sp == nullptr) return;
                            for (auto& e : sp->entries)
                                if (e.product.id == id)
                                    e.commits = pushes;
                            sp->triggerAsyncUpdate();
                        });

                    // 404 heißt bei privaten Repos entweder "kein Release" oder "kein Zugriff" - nachfragen
                    const bool noAccess = ! res.ok && res.status == 404 && ! GitHub::canSeeRepo (repo, token);

                    if (! res.ok)
                        Logger::writeToLog (repo + ": " + (noAccess ? String (L ("kein Zugriff mit diesem Token", "no access with this token")) : res.error));

                    MessageManager::callAsync ([sp, id = id, repo = repo, res, rel, noAccess]
                    {
                        if (sp == nullptr)
                            return;

                        for (int i = 0; i < (int) sp->entries.size(); ++i)
                        {
                            auto& e = sp->entries[(size_t) i];
                            if (e.product.id != id)
                                continue;

                            e.checking = false;

                            if (res.ok)
                            {
                                e.release = rel;
                            }
                            else
                            {
                                e.release.reset();
                                e.noAccess = noAccess;

                                if (! e.busy)
                                {
                                    e.message = noAccess ? L ("Kein Zugriff: dein GitHub-Token hat ", "No access: your GitHub token doesn't include ") + repo + L (" nicht freigegeben.", ".")
                                              : res.status == 404 ? L ("Noch kein Release veröffentlicht.", "No release published yet.")
                                                                  : res.error;
                                    e.isError = res.status != 404 || noAccess;
                                }
                            }

                            sp->updateCard (i);
                        }

                        if (noAccess)
                            sp->noteNoAccess (repo);

                        sp->lastCheck = Time::getCurrentTime();
                    });
                }
            });
        });
    });
}

//==============================================================================
void LauncherComponent::refreshPublic()
{
    if (! selfUpdating)
        clearBanner();

    reposWithoutAccess.clear();
    online = Online::checking;
    repaint (sidebarArea);

    for (int i = 0; i < (int) entries.size(); ++i)
    {
        entries[(size_t) i].checking = true;
        entries[(size_t) i].noAccess = false;
        updateCard (i);
    }

    const auto readOverride = [] (const File& f, String& out)
    {
        out = f.loadFileAsString();
        return f.existsAsFile() ? GitHub::Result::success() : GitHub::Result::failure ("Testdatei fehlt: " + f.getFullPathName(), 404);
    };

    // Drei Rohdateien statt einer API-Abfrage pro Repo: kein Token, kein Limit von 60 Abfragen pro Stunde
    pool.addJob ([sp = SafePointer<LauncherComponent> (this), readOverride,
                  catalogFile = catalogOverride, indexFile = indexOverride, newsFile = newsOverride]
    {
        const String repo (dist::publicRepo);
        String catalog, versions, newsJson;

        const auto cr = catalogFile != File() ? readOverride (catalogFile, catalog) : GitHub::getPublicText (dist::rawUrl (repo, "catalog.json"), catalog);
        const auto vr = indexFile != File()   ? readOverride (indexFile, versions)  : GitHub::getPublicText (dist::rawUrl (repo, "versions.json"), versions);
        const auto nr = newsFile != File()    ? readOverride (newsFile, newsJson)   : GitHub::getPublicText (dist::rawUrl (repo, "news.json"), newsJson);

        if (! cr.ok) Logger::writeToLog (L ("Katalog laden: ", "Loading catalog: ") + cr.error);
        if (! vr.ok) Logger::writeToLog (L ("Versionen laden: ", "Loading versions: ") + vr.error);

        MessageManager::callAsync ([sp, cr, catalog, vr, versions, nr, newsJson]
        {
            if (sp == nullptr)
                return;

            starttime::mark ("Netz: Katalog/Versionen/News angekommen");
            if (cr.ok)
                sp->loadCatalog (catalog, true);

            PublicIndex::Index index;
            String error = vr.error;
            const bool ok = vr.ok && PublicIndex::parseVersions (versions, index, &error);
            if (vr.ok && ! ok)
                Logger::writeToLog (error);

            sp->applyIndex (index, ok, error);

            if (nr.ok)   // fehlt news.json, bleibt der Feed bei den Releases
                sp->news = PublicIndex::parseNews (newsJson);

            // Stand für den nächsten Start merken: Home zeigt dann sofort Releases und News statt Platzhaltern
            if (! testRun)
            {
                if (ok)    sp->dataDir.getChildFile ("versions.json").replaceWithText (versions);
                if (nr.ok) sp->dataDir.getChildFile ("news.json").replaceWithText (newsJson);
            }

            sp->online = (cr.ok || vr.ok) ? Online::online : Online::offline;
            sp->repaint (sp->sidebarArea);
            sp->triggerAsyncUpdate();
            starttime::mark ("Netz: verarbeitet");

            // Logos und Vorschaubilder: nur laden, was fehlt, älter als eine Woche ist oder zu einer anderen
            // Produktversion gehört (neues Release -> neues Bild, z.B. FH Kick Duck 0.2.0 mit neuem Aussehen)
            struct Fetch { String id, url; bool preview; String version; File cache; };
            std::vector<Fetch> fetches;
            const auto stale = [] (const File& f) { return ! f.existsAsFile() || f.getLastModificationTime() < Time::getCurrentTime() - RelativeTime::days (7); };

            for (auto& e : sp->entries)
            {
                const auto version = e.release.has_value() ? e.release->version : String();
                const auto logoCache = sp->getLogoCacheFile (e.product);
                if (e.product.icon.isNotEmpty())
                {
                    if (stale (logoCache) || cacheVersionOutdated (logoCache, version))
                        fetches.push_back ({ e.product.id, dist::rawUrl (dist::publicRepo, e.product.icon), false, version, logoCache });
                }
                else if (e.product.logo.isNotEmpty() && (stale (logoCache) || cacheVersionOutdated (logoCache, version)))
                    fetches.push_back ({ e.product.id, dist::rawUrl (dist::repoOf (e.product), e.product.logo), false, version, logoCache });
                // Vorschaubild hell und dunkel; fehlt eins (Plugins mit festem Design haben nur eins), merkt sich das
                // eine leere <id>.none für eine Woche, damit nicht bei jedem Start nachgefragt wird
                for (auto id : { e.product.id, e.product.id + "-dark" })
                {
                    const auto cached = sp->getPreviewCacheFile (id);
                    if ((stale (cached) && stale (cached.withFileExtension ("none"))) || cacheVersionOutdated (cached, version))
                        fetches.push_back ({ id, dist::rawUrl (dist::publicRepo, "previews/" + id + ".png"), true, version, cached });
                }
            }

            if (fetches.empty() || testRun)
                return;

            // Je Bild ein Auftrag. Laufen vom letzten Prüfen noch welche, holt das nächste Prüfen den Rest.
            if (sp->imagePool.getNumJobs() > 0)
                return;

            for (auto& f : fetches)
                sp->imagePool.addJob ([sp, f, stop = sp->shuttingDown]
                {
                    if (stop->load())
                        return;

                    MemoryBlock bytes;
                    if (! GitHub::getPublicBytes (f.url, bytes).ok || bytes.getSize() == 0)
                    {
                        if (f.preview)
                            MessageManager::callAsync ([sp, id = f.id, f]
                            {
                                if (sp != nullptr)
                                {
                                    const auto none = sp->getPreviewCacheFile (id).withFileExtension ("none");
                                    none.getParentDirectory().createDirectory();
                                    none.replaceWithText ({});
                                    // Kein Bild da: Version merken (wie .none). Liegt noch ein altes Bild da, bleibt es
                                    // (z.B. offline) und beim nächsten Start wird es erneut versucht.
                                    if (! f.cache.existsAsFile())
                                        markCacheVersion (f.cache, f.version);
                                }
                            });
                        return;
                    }

                    MessageManager::callAsync ([sp, f, bytes]
                    {
                        if (sp == nullptr)
                            return;
                        if (f.preview)
                            sp->applyPreview (f.id, bytes, true);
                        else
                            sp->applyLogo (f.id, bytes.toString(), true);
                        markCacheVersion (f.cache, f.version);
                    });
                });
        });
    });
}

bool LauncherComponent::cacheVersionOutdated (const File& cached, const String& version)
{
    if (version.isEmpty())
        return false;
    const auto marker = File (cached.getFullPathName() + ".ver");
    return marker.loadFileAsString().trim() != version;
}

void LauncherComponent::markCacheVersion (const File& cached, const String& version)
{
    if (version.isEmpty())
        return;
    const auto marker = File (cached.getFullPathName() + ".ver");
    marker.getParentDirectory().createDirectory();
    marker.replaceWithText (version);
}

void LauncherComponent::applyIndex (const PublicIndex::Index& index, bool ok, const String& error, bool fromCache)
{
    for (int i = 0; i < (int) entries.size(); ++i)
    {
        auto& e = entries[(size_t) i];
        e.checking = false;

        if (! ok)
        {
            // Bekannte Versionen behalten, installierte Plugins laufen weiter
            if (! e.busy && ! e.release.has_value())
            {
                e.message = L ("Versionen nicht erreichbar – später erneut versuchen.", "Versions unavailable – try again later.");
                e.isError = false;
            }
        }
        else if (const auto* rel = index.find (e.product.id))
        {
            e.release = *rel;
            e.otherSystemOnly = false;

            // Audio Unit nur anbieten und anzeigen, wenn dieses Release eine hat (oder schon eine installiert ist)
            if (Platform::isMac && e.product.vst3.isUsed() && ! e.installed.au)
            {
                const auto asset = e.product.vst3.asset.replace (".vst3.zip", ".component.zip", true);
                e.product.au.asset = rel->findAsset (asset) != nullptr ? asset : String();
            }

            if (! Platform::isWindows)
            {
                // Dieses Release gibt es (noch) nicht für dieses System: Teile ohne passende Datei zählen nicht
                const auto kinds = usedParts (e.product);
                e.otherSystemOnly = std::none_of (kinds.begin(), kinds.end(), [&] (auto kind)
                {
                    return rel->findAsset (Installer::getPart (e.product, kind).asset) != nullptr;
                });
                if (e.otherSystemOnly)
                {
                    e.release.reset();
                    if (! e.busy)
                    {
                        e.message = L ("Für ", "Not published for ") + String (Platform::systemName) + L (" noch nicht veröffentlicht.", " yet.");
                        e.isError = false;
                    }
                }
            }
        }
        else
        {
            e.release.reset();
            e.otherSystemOnly = false;
            if (! e.busy)
            {
                e.message = L ("Noch kein Release veröffentlicht.", "No release published yet.");
                e.isError = false;
            }
        }

        updateCard (i);
    }

    if (! ok)
    {
        Logger::writeToLog (L ("Versions-Index: ", "Version index: ") + error);
        return;
    }

    if (! fromCache)
        lastCheck = Time::getCurrentTime();

    if (const auto* launcher = index.find (dist::launcherId))
    {
        launcherRelease = *launcher;
        if (! selfUpdating && GitHub::compareVersions (launcher->version, JUCE_APPLICATION_VERSION_STRING) > 0
            && (Platform::isWindows || launcher->findAsset (launcherAsset) != nullptr))
            setBanner (BannerKind::update, L ("Ein Faderhaus-Update ist verfügbar.", "A Faderhaus update is available."),
                       "Version " + launcher->version + L (" – Faderhaus startet danach neu.", " – Faderhaus restarts afterwards."),
                       L ("Aktualisieren", "Update"), [this] { startSelfUpdate(); }, {}, nullptr, true);
    }
}

void LauncherComponent::noteNoAccess (const String& repo)
{
    reposWithoutAccess.addIfNotAlreadyThere (repo.fromFirstOccurrenceOf ("/", false, false));

    if (selfUpdating)
        return;

    const int n = reposWithoutAccess.size();
    setBanner (BannerKind::error,
               L ("Der Token hat keinen Zugriff auf ", "The token has no access to ") + (n == 1 ? String (L ("ein Repo.", "one repo.")) : String (n) + L (" Repos.", " repos.")),
               reposWithoutAccess.joinIntoString (", ") + L (" – auf GitHub beim Token unter „Repository access“ hinzufügen.", " – add it to the token on GitHub under “Repository access”."),
               L ("Nochmal versuchen", "Try again"), [this] { refresh(); },
               L ("Token bearbeiten", "Edit token"), [] { URL ("https://github.com/settings/personal-access-tokens").launchInDefaultBrowser(); });
}

//==============================================================================
void LauncherComponent::primaryAction (int index)
{
    if (! isPositiveAndBelow (index, (int) entries.size()))
        return;

    auto& e = entries[(size_t) index];

    if (e.busy)
        return;

    if (e.hasUpdate())
        install (index);
    else if (! e.installed.any() && e.release.has_value())
        installChecked (index);   // liegt es schon woanders? erst fragen
    else if (e.installed.launchable != File())
        launch (index);
}

void LauncherComponent::launch (int index)
{
    auto& e = entries[(size_t) index];

    if (Platform::launch (e.installed.launchable))
    {
        e.message = e.product.name + L (" gestartet.", " launched.");
        e.isError = false;
    }
    else
    {
        e.message = L ("Starten fehlgeschlagen: ", "Launch failed: ") + e.installed.launchable.getFullPathName();
        e.isError = true;
    }

    updateCard (index);
}

void LauncherComponent::install (int index)
{
    const auto& e = entries[(size_t) index];
    if (e.busy || ! e.release.has_value())
        return;

    // Formate aus den Einstellungen (Standard nur VST3); bietet das Produkt keins davon, wird geladen, was es gibt
    std::vector<Installer::PartKind> kinds;
    for (auto kind : usedParts (e.product))
        if (kind == Installer::PartKind::app
            || (kind == Installer::PartKind::vst3 && installsFormat ("vst3"))
            || (kind == Installer::PartKind::standalone && (installsFormat ("standalone") || e.installed.standalone))   // Update erneuert, was da ist
            || (kind == Installer::PartKind::vst3 && e.installed.vst3)
            || (kind == Installer::PartKind::au && (installsFormat ("au") || e.installed.au)))
            kinds.push_back (kind);

    // ältere Releases haben noch keine Audio Unit: dann nur VST3, kein Fehler
    const auto dropMissingAu = [&]
    {
        if (e.release->findAsset (e.product.au.asset) == nullptr)
            kinds.erase (std::remove (kinds.begin(), kinds.end(), Installer::PartKind::au), kinds.end());
    };
    dropMissingAu();
    if (kinds.empty())
    {
        kinds = usedParts (e.product);
        dropMissingAu();
    }

    installParts (index, kinds);
}

void LauncherComponent::installAudioUnit (int index)
{
    if (isPositiveAndBelow (index, (int) entries.size()) && entries[(size_t) index].product.au.isUsed())
        installParts (index, { Installer::PartKind::au });
}

void LauncherComponent::installStandalone (int index)
{
    if (isPositiveAndBelow (index, (int) entries.size()) && entries[(size_t) index].product.standalone.isUsed())
        installParts (index, { Installer::PartKind::standalone });
}

void LauncherComponent::installParts (int index, std::vector<Installer::PartKind> kinds)
{
    auto& e = entries[(size_t) index];
    if (e.busy || ! e.release.has_value() || e.product.comingSoon)
        return;

    e.busy = true;
    e.progress = 0.0f;
    e.isError = false;
    e.message = L ("Lade ", "Downloading ") + e.product.name + " v" + e.release->version + " ...";
    updateCard (index);

    const auto product = e.product;
    const auto release = *e.release;
    const auto token = dist::isPublic() ? String() : getToken();
    const auto downloads = dataDir.getChildFile ("Downloads");
    const auto id = product.id;
    auto stop = shuttingDown;

    pool.addJob ([sp = SafePointer<LauncherComponent> (this), product, release, token, downloads, id, stop, kinds]
    {
        StringArray errors;
        bool restartHint = false;
        int lastPercent = -1;

        const auto post = [sp, id] (std::function<void (ProductEntry&)> fn)
        {
            MessageManager::callAsync ([sp, id, fn]
            {
                if (sp == nullptr)
                    return;

                for (int i = 0; i < (int) sp->entries.size(); ++i)
                    if (sp->entries[(size_t) i].product.id == id)
                    {
                        fn (sp->entries[(size_t) i]);
                        sp->updateCard (i);
                    }
            });
        };

        for (size_t k = 0; k < kinds.size() && ! stop->load(); ++k)
        {
            const auto kind = kinds[k];
            const auto& part = Installer::getPart (product, kind);
            const auto* asset = release.findAsset (part.asset);

            if (asset == nullptr)
            {
                errors.add (L ("Im Release fehlt die Datei ", "The release is missing the file ") + part.asset + ".");
                continue;
            }

            if (kind != Installer::PartKind::vst3 && Platform::isFileInUse (Installer::getTarget (product, kind)))
                restartHint = true;

            const auto file = downloads.getChildFile (asset->name);
            const auto r = GitHub::downloadAsset (*asset, token, file, [&] (float p)
            {
                const auto overall = ((float) k + p) / (float) kinds.size();
                const auto percent = roundToInt (overall * 100.0f);

                if (percent != lastPercent)
                {
                    lastPercent = percent;
                    post ([overall] (ProductEntry& e) { e.progress = overall; });
                }

                return ! stop->load();
            });

            if (! r.ok)
            {
                errors.add (r.error);
                continue;
            }

            post ([] (ProductEntry& e) { e.progress = -1.0f; e.message = L ("Installiere ...", "Installing ..."); });

            const auto ir = Installer::install (product, kind, file, release.version);
            file.deleteFile();

            if (! ir.ok)
                errors.add (ir.error);
        }

        post ([errors, restartHint, release] (ProductEntry& e)
        {
            e.busy = false;
            e.progress = -1.0f;
            e.installed = Installer::detect (e.product);
            e.isError = ! errors.isEmpty();

            if (e.isError)
                e.message = errors.joinIntoString ("  |  ");
            else if (restartHint)
                e.message = "v" + release.version + L (" installiert - bitte ", " installed - please restart ") + e.product.name + L (" neu starten.", ".");
            else
                e.message = "v" + release.version + L (" installiert.", " installed.");
        });

        MessageManager::callAsync ([sp] { if (sp != nullptr) sp->autoSortFlStudio(); });
    });
}

void LauncherComponent::installAllUpdates()
{
    for (int i = 0; i < (int) entries.size(); ++i)
        if (entries[(size_t) i].hasUpdate() && ! entries[(size_t) i].busy)
            install (i);
}

void LauncherComponent::uninstall (int index)
{
    const auto& entry = entries[(size_t) index];
    const auto name = entry.product.name;

    ConfirmDialog::Options o;
    o.title = lang::isGerman() ? name + String::fromUTF8 (" deinstallieren?") : "Uninstall " + name + "?";
    o.confirmText = L ("Deinstallieren", "Uninstall");
    o.note = L ("Programm/Plugin-Dateien werden entfernt. Deine Einstellungen und Presets bleiben erhalten.", "Program/plugin files will be removed. Your settings and presets are kept.");

    // Was genau entfernt wird (Pfade gekürzt)
    StringArray parts;
    using K = Installer::PartKind;
    const auto shortPath = [] (const File& f)
    {
        const String sep (File::getSeparatorString());
        const auto full = f.getFullPathName() + (f.isDirectory() && ! f.hasFileExtension (".vst3;.component") ? sep : String());
        auto bits = StringArray::fromTokens (full, sep, {});
        bits.removeEmptyStrings();
        if (bits.size() <= 4)
            return full;
        return (! Platform::isWindows ? sep : String()) + bits[0] + sep + String::fromUTF8 ("…") + sep
               + bits[bits.size() - 3] + sep + bits[bits.size() - 2] + sep + bits[bits.size() - 1]
               + (full.endsWith (sep) ? sep : String());
    };
    for (auto [kind, label, used] : { std::tuple<K, const char*, bool> { K::vst3, "VST3", entry.installed.vst3 },
                                      { K::au, "Audio Unit", entry.installed.au },
                                      { K::standalone, "Standalone", entry.installed.standalone },
                                      { K::app, "App", entry.installed.app } })
        if (used)
        {
            parts.add (label);
            o.paths.push_back ({ label, shortPath (Installer::getTarget (entry.product, kind)) });
        }

    o.message = name + L (" wird von diesem PC entfernt", " will be removed from this PC")
              + (parts.size() > 1 ? L (", als ", ", as ") + parts.joinIntoString (L (" und als ", " and as ")) + "." : String ("."));

    confirm (o, [sp = SafePointer<LauncherComponent> (this), index]
    {
        if (sp == nullptr || ! isPositiveAndBelow (index, (int) sp->entries.size()))
            return;

        auto& e = sp->entries[(size_t) index];
        const auto r = Installer::uninstall (e.product);
        e.installed = Installer::detect (e.product);
        e.isError = ! r.ok;
        e.message = r.ok ? String (L ("Deinstalliert.", "Uninstalled.")) : r.error;
        sp->updateCard (index);
    });
}

void LauncherComponent::showLicenses (int openItem)
{
    if (openItem >= 0)
        licensesPage.openItem (openItem);
    showPage (Page::licenses);
    licensesViewport.setViewPosition (0, 0);
}

void LauncherComponent::uninstallStandalone (int index)
{
    if (! isPositiveAndBelow (index, (int) entries.size()))
        return;
    const auto& entry = entries[(size_t) index];
    if (! entry.installed.standalone)
        return;

    ConfirmDialog::Options o;
    o.title = lang::isGerman() ? "Standalone von " + entry.product.name + String::fromUTF8 (" entfernen?") : "Remove " + entry.product.name + " standalone?";
    o.confirmText = L ("Entfernen", "Remove");
    o.message = L ("Nur die eigenständige Fassung wird entfernt. Das VST3-Plugin bleibt installiert.", "Only the standalone version is removed. The VST3 plugin stays installed.");
    o.paths.push_back ({ "Standalone", Installer::getTarget (entry.product, Installer::PartKind::standalone).getFullPathName() });

    confirm (o, [sp = SafePointer<LauncherComponent> (this), index]
    {
        if (sp == nullptr || ! isPositiveAndBelow (index, (int) sp->entries.size()))
            return;
        auto& e = sp->entries[(size_t) index];
        const auto r = Installer::uninstallParts (e.product, { Installer::PartKind::standalone });
        e.installed = Installer::detect (e.product);
        e.isError = ! r.ok;
        e.message = r.ok ? String (L ("Standalone entfernt.", "Standalone removed.")) : r.error;
        sp->updateCard (index);
    });
}

void LauncherComponent::showMenu (int index, Component* target)
{
    if (! isPositiveAndBelow (index, (int) entries.size()))
        return;

    const auto& e = entries[(size_t) index];
    PopupMenu menu;

    if (e.installed.launchable != File())
        pb::addMenuItem (menu, 1, L ("Starten", "Launch"), ds::Icon::play, ! e.busy);
    pb::addMenuItem (menu, 3, L ("Deinstallieren", "Uninstall"), ds::Icon::trash, e.installed.any() && ! e.busy, false, {}, true);
    pb::addMenuItem (menu, 2, e.installed.any() ? L ("Neu installieren", "Reinstall") : L ("Installieren", "Install"), pb::icons::reinstall, e.release.has_value() && ! e.busy);
    // Plugins mit eigenständiger Fassung: Standalone einzeln dazu oder weg (Standard ist nur VST3)
    if (e.product.standalone.isUsed() && ! e.product.app.isUsed())
    {
        if (e.installed.standalone)
            pb::addMenuItem (menu, 9, L ("Standalone entfernen", "Remove standalone"), ds::Icon::trash, ! e.busy);
        else
            pb::addMenuItem (menu, 8, L ("Standalone installieren", "Install standalone"), ds::Icon::download, e.release.has_value() && ! e.busy);
    }
    if (e.product.au.isUsed() && e.installed.any() && ! e.installed.au)
        pb::addMenuItem (menu, 11, L ("Audio Unit installieren", "Install Audio Unit"), ds::Icon::download,
                         e.release.has_value() && e.release->findAsset (e.product.au.asset) != nullptr && ! e.busy);
    menu.addSeparator();
    pb::addMenuItem (menu, 6, L ("Ordner öffnen", "Open folder"), ds::Icon::folder, e.installed.any());
    pb::addMenuItem (menu, 10, L ("Plugin suchen …", "Find plugin …"), ds::Icon::search, ! e.busy && pluginSearch == nullptr);
    pb::addMenuItem (menu, 5, L ("Auf GitHub ansehen", "View on GitHub"), ds::Icon::external);
    pb::addMenuItem (menu, 4, L ("Was ist neu?", "What's new?"), ds::Icon::info, e.release.has_value() && e.release->localNotes().isNotEmpty());

    pb::showMenu (menu, target, [sp = SafePointer<LauncherComponent> (this), index] (int result)
                        {
                            if (sp == nullptr || ! isPositiveAndBelow (index, (int) sp->entries.size()))
                                return;

                            const auto& entry = sp->entries[(size_t) index];

                            switch (result)
                            {
                                case 1: sp->launch (index); break;
                                case 2: if (entry.installed.any()) sp->install (index); else sp->installChecked (index); break;
                                case 10: sp->searchForPlugins (index); break;
                                case 3: sp->uninstall (index); break;
                                case 8: sp->installStandalone (index); break;
                                case 11: sp->installAudioUnit (index); break;
                                case 9: sp->uninstallStandalone (index); break;
                                case 4:
                                {
                                    ConfirmDialog::Options o;
                                    o.title = entry.product.name + " " + entry.release->version;
                                    o.message = feed::plainText (entry.release->localNotes());
                                    o.cancelText = "OK";
                                    o.dangerous = false;
                                    sp->confirm (o, nullptr);
                                    break;
                                }
                                case 5:
                                    URL (entry.release.has_value() ? entry.release->htmlUrl
                                                                   : "https://github.com/" + entry.product.repo).launchInDefaultBrowser();
                                    break;
                                case 6:
                                {
                                    using K = Installer::PartKind;
                                    const auto kind = entry.installed.app ? K::app : (entry.installed.standalone ? K::standalone : K::vst3);
                                    Installer::getTarget (entry.product, kind).revealToUser();
                                    break;
                                }
                                default: break;
                            }
                        });
}

//==============================================================================
void LauncherComponent::showOverlay (std::unique_ptr<Component> content, bool scrim, Rectangle<int> bounds)
{
    closeOverlay();
    overlay = std::make_unique<OverlayLayer> (std::move (content), scrim);
    SafePointer<LauncherComponent> self (this);
    overlay->onDismiss = [self] { MessageManager::callAsync ([self] { if (self != nullptr) self->closeOverlay(); }); };
    addAndMakeVisible (*overlay);
    overlay->setBounds (getLocalBounds());
    if (! bounds.isEmpty())
        overlay->setContentBounds (bounds);
    else
        overlay->resized();
    overlay->toFront (true);
}

void LauncherComponent::closeOverlay()
{
    if (overlay != nullptr)
    {
        removeChildComponent (overlay.get());
        overlay.reset();
        bellButton.setToggleState (false, dontSendNotification);
        repaint();
    }
}

void LauncherComponent::confirm (ConfirmDialog::Options o, std::function<void()> onConfirm)
{
    auto dialog = std::make_unique<ConfirmDialog> (std::move (o));
    SafePointer<LauncherComponent> self (this);
    dialog->onResult = [self, onConfirm] (bool ok)
    {
        MessageManager::callAsync ([sp = self, ok, onConfirm]
        {
            if (sp == nullptr) return;
            sp->closeOverlay();
            if (ok && onConfirm) onConfirm();
        });
    };
    showOverlay (std::move (dialog), true);
}

void LauncherComponent::ask (ConfirmDialog::Options o, std::function<void (bool, bool)> onAnswer)
{
    auto dialog = std::make_unique<ConfirmDialog> (std::move (o));
    auto* d = dialog.get();
    SafePointer<LauncherComponent> self (this);
    dialog->onResult = [self, d, onAnswer] (bool ok)
    {
        const bool checked = d->isChecked();
        MessageManager::callAsync ([sp = self, ok, checked, onAnswer]
        {
            if (sp == nullptr) return;
            sp->closeOverlay();
            if (onAnswer) onAnswer (ok, checked);
        });
    };
    dialog->onClose = [self] { MessageManager::callAsync ([sp = self] { if (sp != nullptr) sp->closeOverlay(); }); };
    showOverlay (std::move (dialog), true);
}

String LauncherComponent::updateStatus (int& updates) const
{
    updates = (int) std::count_if (entries.begin(), entries.end(), [] (const ProductEntry& e) { return e.hasUpdate(); });

    if (std::any_of (entries.begin(), entries.end(), [] (const ProductEntry& e) { return e.checking; }))
        return "checking";
    if (! dist::isPublic() && getToken().isEmpty())
        return "unavailable";   // Übergangszeit (privat): ohne passenden Token keine Versionen - im Text kein Wort von Token/GitHub
    if (online == Online::offline)
        return "offline";
    if (online == Online::checking)
        return "checking";
    return updates > 0 ? "updates" : "current";
}

bool LauncherComponent::tokenNeedsAttention() const
{
    return ! dist::isPublic() && (getToken().isEmpty() || ! reposWithoutAccess.isEmpty());
}

//==============================================================================
void LauncherComponent::openSettings()
{
    settingsPage->refreshValues();
    showPage (Page::settings);
}

//==============================================================================
StringArray LauncherComponent::getRepoNames() const
{
    StringArray repos;
    repos.add (dist::launcherRepo().fromFirstOccurrenceOf ("/", false, false));
    for (auto& e : entries)
        repos.addIfNotAlreadyThere (dist::repoOf (e.product).fromFirstOccurrenceOf ("/", false, false));
    return repos;
}

bool LauncherComponent::installsFormat (const String& format) const
{
    if (format == "au")   // Audio Units: auf dem Mac von Anfang an dabei, sonst sehen Logic und GarageBand nichts
        return Platform::isMac && props.getBoolValue ("audioUnits", true);
    return StringArray::fromTokens (props.getValue ("formats", "vst3"), ",", {}).contains (format);
}

void LauncherComponent::setInstallsFormat (const String& format, bool on)
{
    if (format == "au")
    {
        props.setValue ("audioUnits", on);
        props.saveIfNeeded();
        return;
    }
    auto formats = StringArray::fromTokens (props.getValue ("formats", "vst3"), ",", {});
    formats.removeEmptyStrings();
    if (on) formats.addIfNotAlreadyThere (format);
    else    formats.removeString (format);
    props.setValue ("formats", formats.joinIntoString (","));
    props.saveIfNeeded();
}

String LauncherComponent::getVst3FoldersText() const
{
    return Installer::getVst3Folder().getFullPathName() + L ("  (hier installiert Faderhaus)\n", "  (Faderhaus installs here)\n")
         + String (Platform::vst3Root) + L ("  (durchsucht jede DAW, auch Unterordner)", "  (every DAW scans it, including subfolders)");
}

void LauncherComponent::chooseVst3InstallFolder (std::function<void()> done)
{
    vst2Chooser = std::make_unique<FileChooser> (L ("Ordner für VST3-Plugins wählen", "Choose folder for VST3 plugins"), Installer::getVst3Folder().getParentDirectory());
    vst2Chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories,
                              [sp = SafePointer<LauncherComponent> (this), done] (const FileChooser& fc)
                              {
                                  if (sp == nullptr || fc.getResult() == File())
                                      return;
                                  sp->setVst3InstallFolder (fc.getResult());
                                  if (done) done();
                              });
}

void LauncherComponent::setVst3InstallFolder (const File& folder)
{
    Installer::setVst3Folder (folder);
    props.setValue ("vst3Folder", folder == File() ? String() : folder.getFullPathName());
    props.saveIfNeeded();
    checkOldVst3Folder();
}

bool LauncherComponent::usesDefaultVst3Folder() const
{
    return Installer::getVst3Folder() == Installer::getDefaultVst3Folder();
}

/** Plugins aus Version 2.0.5 und älter liegen in einem Ordner, den keine DAW kennt: anbieten, sie umzuziehen. */
void LauncherComponent::checkOldVst3Folder()
{
    StringArray names;
    for (auto& e : entries)
        if (e.installed.vst3InOldFolder)
            names.add (e.product.name);

    if (names.isEmpty())
        return;

    setBanner (BannerKind::warning,
               names.size() == 1 ? names[0] + L (" liegt noch im alten Faderhaus-Ordner.", " is still in the old Faderhaus folder.")
                                 : String (names.size()) + L (" Faderhaus-Plugins liegen noch im alten Ordner.", " Faderhaus plugins are still in the old folder."),
               L ("FL Studio und andere DAWs finden ", "FL Studio and other DAWs can't find ") + names.joinIntoString (", ")
                   + L (" dort nicht. Einmal verschieben (Windows fragt nach deiner Freigabe).", " there. Move them once (Windows asks for your permission)."),
               L ("Jetzt verschieben", "Move now"), [this] { moveOldVst3Plugins(); });
}

StringArray LauncherComponent::getOldFolderPlugins() const
{
    StringArray names;
    for (auto& e : entries)
        if (e.installed.vst3InOldFolder)
            names.add (e.product.name);
    return names;
}

void LauncherComponent::moveOldVst3Plugins()
{
    setBanner (BannerKind::info, L ("Verschiebe Plugins in den VST3-Ordner …", "Moving plugins to the VST3 folder …"),
               L ("Bitte die Windows-Abfrage bestätigen.", "Please confirm the Windows prompt."));

    std::vector<Product> products;
    for (auto& e : entries)
        products.push_back (e.product);

    pool.addJob ([sp = SafePointer<LauncherComponent> (this), products]
    {
        int moved = 0;
        const auto r = Installer::moveFromOldVst3Folder (products, moved);

        MessageManager::callAsync ([sp, r, moved]
        {
            if (sp == nullptr)
                return;

            for (int i = 0; i < (int) sp->entries.size(); ++i)
            {
                sp->entries[(size_t) i].installed = Installer::detect (sp->entries[(size_t) i].product);
                sp->updateCard (i);
            }

            if (r.ok)
                sp->setBanner (BannerKind::success, String (moved) + L (" Plugins liegen jetzt in ", " plugins are now in ") + Installer::getVst3Folder().getFullPathName() + ".",
                               L ("In der DAW einmal neu nach Plugins suchen.", "Rescan plugins once in your DAW."), {}, nullptr, {}, nullptr, true);
            else
                sp->setBanner (BannerKind::error, L ("Verschieben hat nicht geklappt.", "Moving didn't work."), r.error,
                               L ("Nochmal versuchen", "Try again"), [sp] { if (sp != nullptr) sp->moveOldVst3Plugins(); });

            sp->scanPlugins();
            sp->triggerAsyncUpdate();
        });
    });
}

File LauncherComponent::getVst2Folder() const
{
    const auto path = props.getValue ("vst2Folder");
    return path.isNotEmpty() && File::isAbsolutePath (path) ? File (path) : File();
}

void LauncherComponent::setVst2Folder (const File& folder)
{
    props.setValue ("vst2Folder", folder == File() ? String() : folder.getFullPathName());
    props.saveIfNeeded();
    studioPage.setVst2Folders (getVst2ScanFolders());
}

Array<File> LauncherComponent::getVst2ScanFolders() const
{
    if (getVst2Folder() != File())
        return { getVst2Folder() };

    // übliche Orte für VST2-Plugins
    Array<File> folders;
   #if JUCE_LINUX
    const auto home = File::getSpecialLocation (File::userHomeDirectory);
    for (auto& f : { home.getChildFile (".vst"), File ("/usr/lib/vst"), File ("/usr/local/lib/vst"), File ("/usr/lib/lxvst") })
        if (f.isDirectory())
            folders.add (f);
    return folders;
   #elif JUCE_MAC
    for (auto& f : { File::getSpecialLocation (File::userHomeDirectory).getChildFile ("Library/Audio/Plug-Ins/VST"), File ("/Library/Audio/Plug-Ins/VST") })
        if (f.isDirectory())
            folders.add (f);
    return folders;
   #endif
    for (auto* path : { "C:\\Program Files\\VSTPlugins", "C:\\Program Files\\Steinberg\\VSTPlugins",
                        "C:\\Program Files\\Common Files\\VST2", "C:\\Program Files\\Common Files\\Steinberg\\VST2" })
        if (File (path).isDirectory())
            folders.add (File (path));
    return folders;
}

void LauncherComponent::chooseVst2Folder (std::function<void()> done)
{
    const auto start = getVst2Folder() != File() ? getVst2Folder() : ! Platform::isWindows ? File::getSpecialLocation (File::userHomeDirectory) : File ("C:\\Program Files");
    vst2Chooser = std::make_unique<FileChooser> (L ("Ordner mit VST2-Plugins wählen", "Choose folder with VST2 plugins"), start);
    vst2Chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories,
                              [sp = SafePointer<LauncherComponent> (this), done] (const FileChooser& fc)
                              {
                                  if (sp == nullptr || fc.getResult() == File())
                                      return;
                                  sp->setVst2Folder (fc.getResult());
                                  if (done) done();
                              });
}

void LauncherComponent::openVst3Folder()
{
    auto folder = Installer::getVst3Folder();
    if (! folder.isDirectory())
        folder = folder.getParentDirectory();   // noch nicht angelegt (vor der ersten Installation)
    folder.startAsProcess();
}

void LauncherComponent::scanPlugins()
{
    studioScanned = true;
    std::map<String, String> ourBundles;
    for (auto& e : entries)
        if (e.product.vst3.isUsed())
            ourBundles[e.product.vst3.bundle] = e.product.id;

    std::map<String, Colour> colours;
    for (auto& e : entries)
        colours[e.product.id] = e.product.colour;
    studioPage.setProductColours (colours);
    studioPage.setVst2Folders (getVst2ScanFolders());
    studioPage.rescan (ourBundles);
}

bool LauncherComponent::isScanningPlugins() const
{
    return studioPage.isScanning();
}

String LauncherComponent::getScanSummary() const
{
    if (studioPage.isScanning())
        return L ("Scannt VST3 und VST2 …", "Scanning VST3 and VST2 …");
    if (! studioPage.hasScanned())
        return L ("Noch nicht gescannt – Studio Elements scannt beim ersten Öffnen.", "Not scanned yet – Studio Elements scans when first opened.");

    return String (studioPage.countFormat ("VST3")) + L (" VST3- und ", " VST3 and ") + String (studioPage.countFormat ("VST2"))
         + L (" VST2-Plugins gefunden.", " VST2 plugins found.");
}

bool LauncherComponent::notificationsEnabled() const
{
    return props.getBoolValue ("notifications", true);
}

void LauncherComponent::setNotificationsEnabled (bool on)
{
    props.setValue ("notifications", on);
    props.saveIfNeeded();
    triggerAsyncUpdate();
}

//==============================================================================
bool LauncherComponent::supportNudgeEnabled() const
{
    return props.getBoolValue ("supportNudge", true);
}

void LauncherComponent::setSupportNudgeEnabled (bool on)
{
    props.setValue ("supportNudge", on);
    props.saveIfNeeded();
    if (! on)
        supportToast.dismiss();
}

void LauncherComponent::maybeShowSupportToast()
{
    if (supportToastShownThisSession || snapshotMode || ! dist::hasSupportUrl() || ! isShowing())
        return;

    // Test: FADERHAUS_SUPPORT_NUDGE=1 zeigt den Hinweis nach 3 s, ohne Zeitlogik und ohne etwas zu speichern
    const bool forced = SystemStats::getEnvironmentVariable ("FADERHAUS_SUPPORT_NUDGE", {}) == "1";
    if (Time::getCurrentTime() - sessionStart < (forced ? RelativeTime::seconds (3) : RelativeTime::minutes (support::minUptimeMinutes)))
        return;

    // nie während Downloads, Installationen, Updates oder wenn ein Menü/Dialog offen ist
    if (isBusy() || overlay != nullptr)
        return;

    if (! forced && ! support::due (Time::getCurrentTime(), Time (props.getValue ("firstUse").getLargeIntValue()),
                                    Time (props.getValue ("supportNudgeLast").getLargeIntValue()), supportNudgeEnabled()))
        return;

    showSupportToast (! forced);
}

void LauncherComponent::showSupportToast (bool remember)
{
    supportToastShownThisSession = true;
    if (remember)
    {
        props.setValue ("supportNudgeLast", (juce::int64) Time::currentTimeMillis());
        props.saveIfNeeded();
    }
    supportToast.show (! snapshotMode);
}

//==============================================================================
void LauncherComponent::setLanguage (lang::Mode mode)
{
    if (! testRun)   // Seitenbilder ändern die gespeicherte Wahl nicht
    {
        props.setValue ("language", lang::modeToString (mode));
        props.saveIfNeeded();
    }
    lang::setMode (mode);

    // Alle Texte neu: das Fenster baut den Inhalt neu auf (sobald nichts mehr installiert wird)
    if (onLanguageChanged != nullptr)
        MessageManager::callAsync ([cb = onLanguageChanged] { cb(); });
}

String LauncherComponent::getPluginLanguage() const   { return lang::getPluginLanguage(); }
bool LauncherComponent::setPluginLanguage (const String& code)
{
    const bool ok = lang::setPluginLanguage (code);
    Logger::writeToLog ("Plugin-Sprache: " + code + (ok ? " gespeichert in " : " NICHT gespeichert in ") + lang::sharedSettingsFile().getFullPathName());
    return ok;
}

bool LauncherComponent::isBusy() const
{
    if (selfUpdating)
        return true;
    for (auto& e : entries)
        if (e.busy)
            return true;
    return false;
}

int LauncherComponent::getScrollY() const
{
    for (auto* vp : { &homeViewport, &productsViewport, &studioViewport, &helpViewport, &licensesViewport, &settingsViewport })
        if (vp->isVisible())
            return vp->getViewPositionY();
    return 0;
}

void LauncherComponent::setScrollY (int y)
{
    for (auto* vp : { &homeViewport, &productsViewport, &studioViewport, &helpViewport, &licensesViewport, &settingsViewport })
        if (vp->isVisible())
            vp->setViewPosition (0, y);
}

String LauncherComponent::getLauncherUpdateVersion() const
{
    if (launcherRelease.has_value() && GitHub::compareVersions (launcherRelease->version, JUCE_APPLICATION_VERSION_STRING) > 0)
        return launcherRelease->version;
    return {};
}

int LauncherComponent::getInstalledCount() const
{
    return (int) std::count_if (entries.begin(), entries.end(), [] (const ProductEntry& e) { return e.installed.any(); });
}

void LauncherComponent::uninstallEverything()
{
    for (int i = 0; i < (int) entries.size(); ++i)
    {
        auto& e = entries[(size_t) i];
        if (! e.installed.any() || e.busy)
            continue;

        const auto r = Installer::uninstall (e.product);
        e.installed = Installer::detect (e.product);
        e.isError = ! r.ok;
        e.message = r.ok ? String (L ("Deinstalliert.", "Uninstalled.")) : r.error;
        updateCard (i);
    }
    triggerAsyncUpdate();
}

void LauncherComponent::startSelfUpdate()
{
    if (selfUpdating || ! launcherRelease.has_value())
        return;

    const auto* asset = launcherRelease->findAsset (launcherAsset);
    const auto exe = File::getSpecialLocation (File::currentExecutableFile);

    if (asset == nullptr)
    {
        setBanner (BannerKind::error, L ("Im Faderhaus-Release fehlt ", "The Faderhaus release is missing ") + String (launcherAsset) + ".", {}, {}, nullptr, {}, nullptr, true);
        return;
    }

   #if JUCE_MAC
    const auto place = Platform::bundleOf (exe).getParentDirectory();   // hier wird Faderhaus.app ausgetauscht
   #else
    const auto place = exe.getParentDirectory();
   #endif
    if (! place.hasWriteAccess())
    {
        setBanner (BannerKind::error, L ("Kein Schreibrecht im Faderhaus-Ordner.", "No write permission in the Faderhaus folder."), place.getFullPathName(),
                   {}, nullptr, {}, nullptr, true);
        return;
    }

    selfUpdating = true;
    setBanner (BannerKind::info, L ("Lade Faderhaus-Update …", "Downloading Faderhaus update …"), L ("Faderhaus startet danach neu.", "Faderhaus restarts afterwards."));

   #if JUCE_MAC
    const auto app = Platform::bundleOf (exe);
    const auto newExe = app.getSiblingFile (app.getFileName() + ".new");   // ganzes Bundle
   #else
    const auto newExe = Platform::siblingWithTag (exe, ".new");
   #endif
    const auto a = *asset;
    const auto token = dist::isPublic() ? String() : getToken();
    auto stop = shuttingDown;

    pool.addJob ([sp = SafePointer<LauncherComponent> (this), a, token, newExe, exe, stop]
    {
       #if JUCE_LINUX
        // Release-Datei ist ein Archiv: das Programm herausholen (tar gehört zu jedem Linux)
        const auto archive = Platform::siblingWithTag (exe, ".download");
        auto r = GitHub::downloadAsset (a, token, archive, [stop] (float) { return ! stop->load(); });
        if (r.ok)
        {
            const auto unpacked = Platform::siblingWithTag (exe, ".unpacked");
            unpacked.deleteRecursively();
            unpacked.createDirectory();
            ChildProcess tar;
            const bool ok = tar.start (StringArray { "tar", "-xzf", archive.getFullPathName(), "-C", unpacked.getFullPathName() })
                         && tar.waitForProcessToFinish (60000) && tar.getExitCode() == 0;
            newExe.deleteFile();
            if (! ok || ! unpacked.getChildFile ("Faderhaus/Faderhaus").moveFileTo (newExe) || ! newExe.setExecutePermission (true))
                r = GitHub::Result::failure (L ("Das Update-Archiv ist nicht lesbar.", "The update archive can't be read."));
            unpacked.deleteRecursively();
        }
        archive.deleteFile();
       #elif JUCE_MAC
        const auto archive = newExe.getSiblingFile ("Faderhaus.download.zip");
        auto r = GitHub::downloadAsset (a, token, archive, [stop] (float) { return ! stop->load(); });
        if (r.ok)
        {
            const auto unpacked = newExe.getSiblingFile ("Faderhaus.unpacked");
            unpacked.deleteRecursively();
            newExe.deleteRecursively();
            if (! Platform::unpack (archive, unpacked) || ! unpacked.getChildFile ("Faderhaus.app").moveFileTo (newExe))
                r = GitHub::Result::failure (L ("Das Update-Archiv ist nicht lesbar.", "The update archive can't be read."));
            unpacked.deleteRecursively();
        }
        archive.deleteFile();
       #else
        const auto r = GitHub::downloadAsset (a, token, newExe, [stop] (float) { return ! stop->load(); });
       #endif

        MessageManager::callAsync ([sp, r, newExe, exe]
        {
            if (sp == nullptr)
                return;

           #if JUCE_MAC
            const auto current = Platform::bundleOf (exe);
            const auto old = current.getSiblingFile (current.getFileName() + ".old");
           #else
            const auto current = exe;
            const auto old = Platform::siblingWithTag (exe, ".old");
           #endif
            old.deleteRecursively();

            if (! r.ok || ! current.moveFileTo (old) || ! newExe.moveFileTo (current))
            {
                if (! current.exists() && old.exists())
                    old.moveFileTo (current);

                sp->selfUpdating = false;
                sp->setBanner (BannerKind::error, L ("Faderhaus-Update fehlgeschlagen.", "Faderhaus update failed."),
                               r.ok ? String (L ("Datei konnte nicht ersetzt werden.", "File could not be replaced.")) : r.error, {}, nullptr, {}, nullptr, true);
                return;
            }

            // Neue Version starten, sobald diese hier beendet ist
            Platform::startAfterExit (exe, {});

            JUCEApplicationBase::quit();
        });
    });
}

//==============================================================================
namespace
{
    using namespace pb;

}

//==============================================================================
// Fensterknöpfe: oben rechts bündig in der Ecke, 46 × 32 wie bei Windows 11. Das Fenster hat keine eigene
// Windows-Titelleiste mehr (die saß als zusätzlicher Streifen über der Kopfzeile und schob die Knöpfe nach oben weg);
// Rahmen, Schatten, Andocken und das Layout-Menü am Maximieren-Knopf kommen trotzdem von Windows (windowPartAt).
Rectangle<int> LauncherComponent::windowButtonArea() const
{
    return getLocalBounds().removeFromTop (M::winBtnH).removeFromRight (3 * M::winBtnW);
}

bool LauncherComponent::showsWindowButtons() const
{
    if (snapshotMode)
        return true;
    if (! customFrame)
        return false;
    if (auto* w = findParentComponentOfClass<ResizableWindow>())
        return ! w->isKioskMode();
    return true;
}

LauncherComponent::WindowPart LauncherComponent::windowPartAt (Point<int> p) const
{
    // Nur Rechtecke vergleichen (kein contains/hitTest: das fragt Windows und käme hierher zurück)
    if (showsWindowButtons())
    {
        const auto area = windowButtonArea();
        if (area.contains (p))
        {
            const int i = jlimit (0, 2, (p.x - area.getX()) / M::winBtnW);
            return i == 0 ? WindowPart::minimise : i == 1 ? WindowPart::maximise : WindowPart::close;
        }
    }

    // Ziehfläche: Kopfzeile ohne Suche und Knöpfe, oben in der Leiste das Logo
    const bool inHeader = headerArea.contains (p) || (p.y < M::headerH && p.x >= M::sidebarW);
    const bool inLogo = p.x < M::sidebarW && p.y < sidebarLabelY() - 8;
    if (! inHeader && ! inLogo)
        return WindowPart::none;

    for (auto* c : std::initializer_list<const Component*> { &search, &supportButton, &helpButton, &settingsButton, &bellButton })
        if (c->isVisible() && c->getBounds().contains (p))
            return WindowPart::none;

    return WindowPart::caption;
}

void LauncherComponent::pollWindowButtonHover()
{
    int hover = -1;
    bool down = false;
    if (showsWindowButtons() && ! snapshotMode && isShowing())
    {
        const auto p = getMouseXYRelative();
        const auto part = windowPartAt (p);
        hover = part == WindowPart::minimise ? 0 : part == WindowPart::maximise ? 1 : part == WindowPart::close ? 2 : -1;
        down = hover >= 0 && ModifierKeys::getCurrentModifiersRealtime().isLeftButtonDown();
    }

    if (hover != hoveredWindowButton || down != windowButtonDown)
    {
        hoveredWindowButton = hover;
        windowButtonDown = down;
        repaint (windowButtonArea());
    }
}

void LauncherComponent::drawWindowButtons (Graphics& g)
{
    using namespace pb;
    const auto& t = T();
    auto r = windowButtonArea().toFloat();
    const bool maximised = [this]
    {
        if (auto* w = findParentComponentOfClass<ResizableWindow>())
            return w->isFullScreen();
        return false;
    }();

    // Minimieren, Maximieren bzw. Wiederherstellen, Schließen (Strichstärke wie Segoe Fluent Icons)
    const char* icons[] = { "M4 10h12",
                            maximised ? "M7 4.5h8.5v8.5 M4.5 7h8.5v8.5h-8.5z" : "M4.5 4.5h11v11h-11z",
                            "M5.5 5.5l9 9 M14.5 5.5l-9 9" };
    for (int i = 0; i < 3; ++i)
    {
        auto cell = r.removeFromLeft ((float) M::winBtnW);
        auto glyph = t.alu.textLabel;

        if (i == hoveredWindowButton)
        {
            if (i == 2)   // Schließen: Windows-Rot, Zeichen weiß
            {
                g.setColour (Colour (0xffc42b1c).withAlpha (windowButtonDown ? 0.85f : 1.0f));
                glyph = Colours::white;
            }
            else
            {
                g.setColour ((ds::isDark() ? Colours::white : Colours::black).withAlpha (windowButtonDown ? 0.10f : 0.06f));
                glyph = t.alu.textTitle;
            }
            g.fillRect (cell);
        }

        paint::svgIcon (g, icons[i], Rectangle<float> (12.0f, 12.0f).withCentre (cell.getCentre()), glyph, 1.2f * 20.0f / 12.0f);
    }
}

void LauncherComponent::paint (Graphics& g)
{
    const auto& t = T();

    // Rahmen: gebürstete Platte über das ganze Fenster + eingelassenes Feld der Inhaltsfläche.
    // Beides ändert sich nur mit Größe, Skalierung oder Hell/Dunkel - deshalb einmal in ein Bild gerechnet
    // (vorher bei jedem Scroll-Bild neu: der weiche Innenschatten des Felds kostete pro Bild viele Millisekunden).
    {
        const float scale = ds::alu::pixelScale (g);
        const bool dark = ds::isDark();
        if (perfLegacyPaint)   // nur Messung (--perf): alter Weg zum Vergleich
        {
            paint::plate (g, getLocalBounds());
            paint::field (g, contentArea.toFloat());
        }
        else if (frameCache.isNull() || frameCacheSize != getLocalBounds() || frameCacheArea != contentArea
            || frameCacheScale != scale || frameCacheDark != dark)
        {
            frameCache = Image (Image::ARGB, jmax (1, roundToInt ((float) getWidth() * scale)), jmax (1, roundToInt ((float) getHeight() * scale)), true);
            Graphics fg (frameCache);
            fg.addTransform (AffineTransform::scale (scale));
            paint::plate (fg, getLocalBounds());
            paint::field (fg, contentArea.toFloat());
            frameCacheSize = getLocalBounds();
            frameCacheArea = contentArea;
            frameCacheScale = scale;
            frameCacheDark = dark;
        }
        if (! perfLegacyPaint)
            g.drawImage (frameCache, getLocalBounds().toFloat());
    }

    // Logo (Rückmeldung 05.12.): Bildmarke groß und mittig, Wortmarke darunter, viel Luft; textTitle, ohne Gravur
    {
        const float cx = (float) M::sidebarW * 0.5f;
        // Pfad aus der SVG (ein <path>), auf seine echten Umrisse in die Box eingepasst
        const auto pathOf = [] (const char* data, int size)
        {
            Path p;
            if (auto xml = parseXML (String::fromUTF8 (data, size)))
                if (auto* el = xml->getChildByName ("path"))
                    p = Drawable::parseSVGPath (el->getStringAttribute ("d"));
            return p;
        };
        static const Path mark = pathOf (BinaryData::faderhausmark_svg, BinaryData::faderhausmark_svgSize);
        static const Path word = pathOf (BinaryData::faderhauswortmarke_svg, BinaryData::faderhauswortmarke_svgSize);
        const auto fill = [&g, &t] (const Path& p, Rectangle<float> box)
        {
            g.setColour (t.fh.textTitle);
            g.fillPath (p, p.getTransformToScaleToFit (box, true, Justification::centred));
        };
        fill (mark, Rectangle<float> (120.0f, (float) M::logoMarkH).withCentre ({ cx, (float) M::logoTop + (float) M::logoMarkH * 0.5f }));
        const float wordY = (float) (M::logoTop + M::logoMarkH + M::logoWordGap);
        fill (word, Rectangle<float> ((float) M::sidebarW - 60.0f, (float) M::logoWordH).withCentre ({ cx, wordY + (float) M::logoWordH * 0.5f }));
    }

    // Gruppenüberschrift „Bibliothek“: 12 px SemiBold, normale Schreibweise, 10 px Einzug
    paint::plateLabel (g, L ("Bibliothek", "Library"), { (float) M::sidebarPadX + 10.0f, (float) sidebarLabelY(), 180.0f, 16.0f });

    // Leistenfuß entfällt (2. Rückmeldung 05.12.): Updates zeigt die Glocke

    // Feld (Inhaltsfläche): steckt schon im Rahmenbild (oben)
}

void LauncherComponent::paintOverChildren (Graphics& g)
{
    if (showsWindowButtons())
        drawWindowButtons (g);

    // Startzeit: wann das Fenster zum ersten Mal (und nach dem ersten Neuaufbau) fertig gezeichnet ist
    if (framesPainted < 4)
    {
        ++framesPainted;
        starttime::mark ("Bild " + String (framesPainted) + " gezeichnet (Neuaufbauten bisher: " + String (asyncRebuilds) + ")");
        if (framesPainted == 1)
            Logger::writeToLog ("Start: erstes Bild nach " + String (Platform::msSinceProcessStart(), 0) + " ms");
    }
}

void LauncherComponent::resized()
{
    auto r = getLocalBounds();

    // Leiste über die ganze Höhe
    sidebarArea = r.removeFromLeft (M::sidebarW);
    auto nav = sidebarArea.reduced (M::sidebarPadX, 0).withTrimmedTop (sidebarLabelY() + 16 + 10);
    for (auto* item : { &homeItem, &productsItem, &studioItem, &samplesItem, &presetsItem, &mapItem })
    {
        item->setBounds (nav.removeFromTop (M::navH));
        nav.removeFromTop (2);
    }

    // Kopfzeile: Suche (wächst bis 640, teilt sich den Platz mit der Lücke), Hilfe · Einstellungen · Glocke
    headerArea = r.removeFromTop (M::headerH);
    {
        // Breite Fenster: Suche und Symbole haben dieselbe Breite und Mitte wie die Seite darunter
        // (Symbole rechts bündig mit dem Inhalt); rechts bleibt immer Platz für die Fensterknöpfe
        const int contentW = headerArea.getWidth();
        const int off = PageHolder::pageOffsetFor (contentW);
        const int rightInset = jmax (customFrame || snapshotMode ? (int) M::headerPadRight : (int) M::pagePadX, contentW - (off + PageHolder::pageWidthFor (contentW) - M::pagePadX));
        auto top = headerArea.withTrimmedLeft (off + M::headerPadLeft).withTrimmedRight (rightInset);
        const auto place = [&top] (Component& c)
        {
            c.setBounds (top.removeFromRight (M::iconBtn).withSizeKeepingCentre (M::iconBtn, M::iconBtn));
            top.removeFromRight (M::headerGap);
        };
        place (bellButton);
        place (settingsButton);
        place (helpButton);
        if (supportButton.isVisible())
        {
            const int w = supportButton.idealWidth();
            supportButton.setBounds (top.removeFromRight (w).withSizeKeepingCentre (w, M::iconBtn));
            top.removeFromRight (M::headerGap);
        }
        // Suche nimmt die ganze Breite bis zu den Symbolen (seit 2.1.4 volle Breite)
        const int searchW = jmax (200, top.getWidth() - M::headerGap);
        search.setBounds (top.removeFromLeft (searchW).withSizeKeepingCentre (searchW, M::searchH));
    }

    // Inhalt: Feld
    contentArea = r;
    supportToast.setBounds (r.getRight() - SupportToast::width - 24, r.getBottom() - SupportToast::height - 24, SupportToast::width, SupportToast::height);
    auto content = r;

    if (bannerVisible)
    {
        const auto bannerArea = content.withWidth (PageHolder::pageWidthFor (content.getWidth()));
        banner.setBounds (bannerArea.getX() + PageHolder::pageOffsetFor (content.getWidth()) + M::pagePadX, content.getY() + M::pagePadTop, bannerArea.getWidth() - 2 * M::pagePadX, M::bannerH);
        // Seite beginnt 20 unter dem Banner (ihr eigener Abstand oben ist 22)
        content.removeFromTop (M::pagePadTop + M::bannerH + M::sectionGap - M::pagePadTop);
    }

    for (auto* vp : { &homeViewport, &helpViewport, &licensesViewport, &productsViewport, &studioViewport, &settingsViewport })
    {
        vp->setScrollBarThickness (14);
        vp->setScrollBarsShown (true, false, false, false);
    }

    // Seiten nehmen die volle Breite; der schmale Scrollbalken liegt im rechten Innenabstand
    const int fullW = content.getWidth();

    // Seiten nehmen die volle Breite (Wunsch 08.12.: kein leerer Rand rechts und links)
    const int pageW = PageHolder::pageWidthFor (fullW);

    // Home
    homeViewport.setBounds (content);
    home.setSize (pageW, home.getIdealHeight (pageW));
    homeHolder.layout (fullW);

    // Hilfe
    helpViewport.setBounds (content);
    helpPage.setSize (fullW, helpPage.getIdealHeight (fullW));
    licensesViewport.setBounds (content);
    licensesPage.setSize (fullW, licensesPage.getIdealHeight (fullW));

    // Produkte, Studio Elements: jeweils in einem Viewport, Höhe nach Inhalt
    const std::pair<Viewport*, Component*> scrolled[] = { { &productsViewport, &productsPage },
                                                          { &studioViewport, &studioPage } };
    for (auto [vp, pageComp] : scrolled)
    {
        vp->setBounds (content);
        const int w = pageW;
        const int h = pageComp == &productsPage ? productsPage.getIdealHeight (w)
                                                : studioPage.getIdealHeight (w);
        pageComp->setSize (w, jmax (h, content.getHeight()));
    }
    productsHolder.layout (fullW);
    studioHolder.layout (fullW);

    for (auto* c : std::initializer_list<Component*> { &samplesPage, &presetsPage, &soundMapPage })
        c->setBounds (content.withWidth (pageW).translated (PageHolder::pageOffsetFor (fullW), 0));

    // Einstellungen
    settingsViewport.setBounds (content);
    if (settingsPage != nullptr)
    {
        settingsPage->setSize (pageW, jmax (settingsPage->getIdealHeight (pageW), content.getHeight()));
        settingsHolder->layout (fullW);
    }

    if (overlay != nullptr)
    {
        overlay->setBounds (getLocalBounds());
        if (auto* panel = dynamic_cast<NotificationsPanel*> (overlay->getContent()))
            overlay->setContentBounds ({ bellButton.getRight() - panel->getWidth(), bellButton.getBottom() + 8, panel->getWidth(), panel->getHeight() });
    }

    applyPageBuffering();   // Seitenhöhen können sich geändert haben
}

bool LauncherComponent::keyPressed (const KeyPress& key)
{
    if (key == KeyPress ('k', ModifierKeys::commandModifier, 0))
    {
        search.focus();
        return true;
    }
    return false;
}

bool LauncherComponent::keyPressed (const KeyPress& key, Component*)
{
    return keyPressed (key);
}

//==============================================================================
void LauncherComponent::showPage (Page target)
{
    showPageImpl (target);
}

void LauncherComponent::showPageImpl (Page target)
{
    page = target;

    homeItem.setSelected (page == Page::home);
    productsItem.setSelected (page == Page::products);
    studioItem.setSelected (page == Page::studio);
    samplesItem.setSelected (page == Page::samples);
    presetsItem.setSelected (page == Page::presets);
    mapItem.setSelected (page == Page::map);
    search.setPlaceholder (page == Page::samples ? L ("Sounds durchsuchen", "Search sounds")
                           : page == Page::presets ? L ("Presets durchsuchen", "Search presets") : page == Page::map ? L ("Klänge durchsuchen", "Search all sounds") : page == Page::studio ? L ("Plugins auf diesem PC durchsuchen", "Search plugins on this PC")
                                                 : page == Page::help ? L ("Hilfe durchsuchen", "Search help") : page == Page::licenses ? L ("Lizenzen durchsuchen", "Search licenses") : L ("Plugins und Apps durchsuchen", "Search plugins and apps"));
    helpButton.setToggleState (page == Page::help, dontSendNotification);
    settingsButton.setToggleState (page == Page::settings, dontSendNotification);
    settingsViewport.setVisible (page == Page::settings);

    homeViewport.setVisible (page == Page::home);
    productsViewport.setVisible (page == Page::products);
    studioViewport.setVisible (page == Page::studio);
    samplesPage.setVisible (page == Page::samples);
    presetsPage.setVisible (page == Page::presets);
    helpViewport.setVisible (page == Page::help);
    licensesViewport.setVisible (page == Page::licenses);

    // Sample Packs liest beim ersten Öffnen den Speicherort ein
    if (page == Page::samples && ! samplesLoaded)
    {
        samplesLoaded = true;
        samplesPage.setRoot (getSampleRoot());
    }

    if (page == Page::presets || page == Page::map)
        presetsPage.ensureLoaded();
    if (page == Page::map)
        soundMapPage.setSampleRoot (samplesLoaded ? samplesPage.getRoot() : getSampleRoot());
    soundMapPage.setVisible (page == Page::map);      // liest beim Anzeigen ein, was sich geändert hat

    // Studio Elements liest beim ersten Öffnen die Plugins auf diesem PC ein
    if (page == Page::studio && ! studioScanned)
        scanPlugins();

    refreshVisiblePage();   // verdeckt geänderte Seite jetzt nachziehen
    resized();
    repaint();
}

void LauncherComponent::applySearch (const String& text)
{
    productFilter = text.trim();

    // Die Suche wirkt auf der jeweiligen Seite; von Home aus springt sie zu den Produkten
    helpPage.setFilter (productFilter);
    licensesPage.setFilter (productFilter);
    studioPage.setSearch (productFilter);
    samplesPage.setSearch (productFilter);
    presetsPage.setSearch (productFilter);
    soundMapPage.setSearch (productFilter);

    if (productFilter.isNotEmpty() && (page == Page::home || page == Page::settings))
        showPage (Page::products);

    triggerAsyncUpdate();
}

//==============================================================================
void LauncherComponent::setUpPresetPages()
{
    addChildComponent (presetsPage);
    addChildComponent (soundMapPage);
    presetSounds.setFolder (dataDir.getChildFile ("preset-sounds"));
    presetsPage.setDataFolder (dataDir);
    soundMapPage.setDataFolder (dataDir);
    presetsPage.productPicture = [this] (const String& name) { return productPictureFor (name); };
    presetsPage.extraPluginFolders = [this] { return Array<File> { Installer::getVst3Folder(), Installer::getDefaultVst3Folder() }; };
    presetsPage.onChanged = [this] { soundMapPage.sourcesChanged(); };
    samplesPage.onScanned = [this] { soundMapPage.setSampleRoot (samplesPage.getRoot()); soundMapPage.sourcesChanged(); };
    presetsPage.onShowInMap = [this] (const String& id, const String& folder)
    {
        soundMapPage.focusOn (id, folder);
        showPage (Page::map);
    };
    soundMapPage.instruments = [this]() -> const std::vector<PresetsPage::Loaded>& { return presetsPage.getInstruments(); };
    soundMapPage.onOpenSamples = [this] { showPage (Page::samples); };
    soundMapPage.onOpenPresets = [this] { showPage (Page::presets); };
}

/** Bild eines eigenen Produkts für die Kachel in Preset Packs ("Oszillo" -> FH Oszillo). */
PresetsPage::ProductPicture LauncherComponent::productPictureFor (const String& name)
{
    const auto plain = PresetLibrary::plainName (name);
    for (auto& e : entries)
        if (plain.isNotEmpty() && PresetLibrary::plainName (e.product.name) == plain)
        {
            const auto shots = pb::paint::shotsFor (&previews, e.product.id);
            requestPreview (e.product.id);
            PresetsPage::ProductPicture p;
            p.known = true;
            p.image = ds::isDark() && shots.dark != nullptr ? shots.dark : shots.light != nullptr ? shots.light : shots.dark;
            return p;
        }
    return {};
}

std::vector<FeedItem> LauncherComponent::buildFeed() const
{
    std::vector<FeedItem> items;

    const auto addPushes = [&items] (const std::vector<GitHub::Commit>& commits, int index, const String& id,
                                     const String& name, Colour colour)
    {
        for (auto& c : commits)
        {
            const auto firstLine = c.message.upToFirstOccurrenceOf ("\n", false, false).trim();

            // Release-Commits ("Version 1.2.0") stehen schon als Release im Feed
            if (firstLine.startsWith ("Version ") || firstLine.startsWith ("Merge "))
                continue;

            FeedItem f;
            f.kind = FeedItem::Kind::push;
            f.productIndex = index;
            f.productId = id;
            f.productName = name;
            f.colour = colour;
            f.date = c.date;
            f.url = c.htmlUrl;
            f.author = c.author;
            f.title = name + L (" – neuer Push", " – new push");
            f.text = feed::plainText (c.message);
            items.push_back (f);
        }
    };

    for (int i = 0; i < (int) entries.size(); ++i)
    {
        const auto& e = entries[(size_t) i];

        if (e.release.has_value())
        {
            FeedItem f;
            f.kind = FeedItem::Kind::release;
            f.productIndex = i;
            f.productId = e.product.id;
            f.productName = e.product.name;
            f.colour = e.product.colour;
            f.version = e.release->version;
            f.date = e.release->publishedAt;
            f.url = e.release->htmlUrl;
            f.title = e.product.name + " " + e.release->version;
            f.text = feed::plainText (e.release->localNotes());
            items.push_back (f);
        }

        addPushes (e.commits, i, e.product.id, e.product.name, e.product.colour);
    }

    if (launcherRelease.has_value())
    {
        FeedItem f;
        f.productId = "plugin-launcher";
        f.productName = "Faderhaus";
        f.colour = pb::T().accent;
        f.version = launcherRelease->version;
        f.date = launcherRelease->publishedAt;
        f.url = launcherRelease->htmlUrl;
        f.title = "Faderhaus " + launcherRelease->version;
        f.text = feed::plainText (launcherRelease->localNotes());
        items.push_back (f);
    }

    addPushes (launcherCommits, -1, "plugin-launcher", "Faderhaus", pb::T().accent);

    // Öffentlicher Modus: Neuigkeiten aus news.json (statt Pushes, die nur die API liefert)
    for (auto& n : news)
    {
        FeedItem f;
        f.kind = FeedItem::Kind::news;
        f.productId = n.productId.isNotEmpty() ? n.productId : String ("plugin-launcher");
        f.productName = "Faderhaus";
        f.colour = pb::T().accent;
        for (int i = 0; i < (int) entries.size(); ++i)
            if (entries[(size_t) i].product.id == n.productId)
            {
                f.productIndex = i;
                f.productName = entries[(size_t) i].product.name;
                f.colour = entries[(size_t) i].product.colour;
            }
        f.date = n.date;
        f.url = n.url;
        f.title = n.localTitle();
        f.text = feed::plainText (n.localText());
        items.push_back (f);
    }

    std::sort (items.begin(), items.end(), [] (const FeedItem& a, const FeedItem& b) { return a.date > b.date; });
    return items;
}

void LauncherComponent::handleAsyncUpdate()
{
    // Höchstens 5 Neuaufbauten pro Sekunde. Vorher baute jeder Download-Prozentschritt und jede Antwort von
    // GitHub sofort Home, Produkte und Einstellungen neu auf (Karten weg und neu, ganzes Fenster neu gelegt) -
    // beim Start und bei Downloads bis zu 100-mal hintereinander: Ruckeln beim Scrollen, Hover flackerte.
    const auto now = Time::getMillisecondCounter();
    // Während Downloads reichen 2 Neuaufbauten pro Sekunde (Fortschrittsbalken), sonst 5
    const uint32 minGapMs = std::any_of (entries.begin(), entries.end(), [] (const ProductEntry& e) { return e.busy; }) ? 500u : 200u;
    if (lastRebuildMs != 0 && now - lastRebuildMs < minGapMs)
    {
        if (! rebuildScheduled)
        {
            rebuildScheduled = true;
            Timer::callAfterDelay ((int) (minGapMs - (now - lastRebuildMs)), [sp = SafePointer<LauncherComponent> (this)]
            {
                if (sp == nullptr) return;
                sp->rebuildScheduled = false;
                sp->triggerAsyncUpdate();
            });
        }
        return;
    }
    // Nicht neu aufbauen, solange eine Maustaste gedrückt ist: sonst verschwindet der Knopf unter dem Mauszeiger
    // zwischen Drücken und Loslassen, und der Klick (z. B. "Aktualisieren" auf einer Karte) geht verloren.
    if (ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown())
    {
        if (! rebuildScheduled)
        {
            rebuildScheduled = true;
            Timer::callAfterDelay (100, [sp = SafePointer<LauncherComponent> (this)]
            {
                if (sp == nullptr) return;
                sp->rebuildScheduled = false;
                sp->triggerAsyncUpdate();
            });
        }
        return;
    }

    lastRebuildMs = now;
    ++asyncRebuilds;

    // Nur die sichtbare Seite sofort neu aufbauen; verdeckte werden beim Öffnen nachgezogen (showPageImpl)
    homeStale = productsStale = settingsStale = true;
    refreshVisiblePage();

    // Glocke: verfügbare Updates + alles seit dem letzten Öffnen
    const auto seen = Time (props.getValue ("notificationsSeen", "0").getLargeIntValue());
    int count = 0;
    for (auto& e : entries)
        if (e.hasUpdate()) ++count;
    if (seen != Time())
        for (auto& f : buildFeed())
            if (f.date > seen) ++count;

    bellButton.setCount (notificationsEnabled() ? count : 0);
    repaint (sidebarArea);   // Update-Stand unten links
    resized();
    if (asyncRebuilds <= 3)
        starttime::mark ("Neuaufbau " + String (asyncRebuilds) + " fertig");
}

void LauncherComponent::refreshVisiblePage()
{
    if (page == Page::home && homeStale)
    {
        homeStale = false;
        HomePage::Data d;
        d.entries = &entries;
        d.feed = buildFeed();
        d.logos = &logos;
        d.previews = &previews;
        d.launcherLogo = appLogo;
        d.loading = std::any_of (entries.begin(), entries.end(), [] (const ProductEntry& e) { return e.checking; });
        home.setData (d);
    }

    if (page == Page::products && productsStale)
    {
        productsStale = false;
        ProductsPage::Data pd;
        pd.entries = &entries;
        pd.logos = &logos;
        pd.previews = &previews;
        pd.library = library;
        pd.search = productFilter;
        pd.meta = &catalogMeta;
        productsPage.setData (pd);
    }

    if (page == Page::settings && settingsStale && settingsPage != nullptr)
    {
        settingsStale = false;
        settingsPage->refreshValues();
    }
}

void LauncherComponent::showNotifications()
{
    const auto seen = Time (props.getValue ("notificationsSeen", "0").getLargeIntValue());
    std::vector<NotificationsPanel::Entry> list;
    int updates = 0;

    if (overlay != nullptr && dynamic_cast<NotificationsPanel*> (overlay->getContent()) != nullptr)
    {
        closeOverlay();   // zweiter Klick auf die Glocke schließt
        return;
    }

    for (int i = 0; i < (int) entries.size(); ++i)
    {
        const auto& e = entries[(size_t) i];
        if (! e.hasUpdate())
            continue;

        NotificationsPanel::Entry n;
        n.isUpdate = true;
        n.productIndex = i;
        n.productId = e.product.id;
        n.title = e.product.name;
        n.oldVersion = e.installed.version;
        n.newVersion = e.release->version;
        n.date = e.release->publishedAt;
        n.colour = e.product.colour;
        list.push_back (n);
        ++updates;
    }

    for (auto& f : buildFeed())
    {
        if ((int) list.size() >= updates + 4)
            break;

        NotificationsPanel::Entry n;
        n.title = f.title;
        n.text = (f.kind == FeedItem::Kind::release ? String ("Release") : f.kind == FeedItem::Kind::news ? String (L ("Neuigkeit", "News")) : String ("Push")) + String::fromUTF8 (" · ")
                 + feed::relativeDate (f.date).upToFirstOccurrenceOf (",", false, false);
        n.url = f.url;
        n.date = f.date;
        n.productId = f.productId;
        n.colour = f.colour;
        n.isNew = seen != Time() && f.date > seen;
        list.push_back (n);
    }

    auto panel = std::make_unique<NotificationsPanel> (std::move (list), updates);
    panel->onUpdateAll = [this] { closeOverlay(); installAllUpdates(); showPage (Page::products); };
    // Einzelnes Update wie "Alle aktualisieren": Liste schließen und den Fortschritt im Reiter Updates zeigen
    panel->onUpdate = [this] (int index) { closeOverlay(); install (index); productsPage.setTab (ProductsPage::Tab::updates); showPage (Page::products); };
    panel->onRefresh = [this] { refresh(); };
    panel->onOpenProducts = [this] { closeOverlay(); productsPage.setTab (ProductsPage::Tab::updates); showPage (Page::products); };
    panel->onOpenUrl = [] (const String& url) { URL (url).launchInDefaultBrowser(); };
    panel->onOpenGitHub = [] { URL (dist::profileUrl()).launchInDefaultBrowser(); };
    panel->onMarkRead = [this]
    {
        if (! testRun)
            props.setValue ("notificationsSeen", String (Time::getCurrentTime().toMilliseconds()));
        triggerAsyncUpdate();
    };

    const int w = panel->getWidth(), h = panel->getHeight();
    showOverlay (std::move (panel), false, { bellButton.getRight() - w, bellButton.getBottom() + 8, w, h });
    bellButton.setToggleState (true, dontSendNotification);

    // ab jetzt gilt alles bisherige als gesehen (nicht bei Seitenbildern: die ändern keine Daten)
    if (! testRun)
        props.setValue ("notificationsSeen", String (Time::getCurrentTime().toMilliseconds()));
    triggerAsyncUpdate();
}

//==============================================================================
File LauncherComponent::getPreviewCacheFile (const String& id) const
{
    // "previews-2": seit 2.1.3 zeigen die Karten die Screenshots - ältere Zwischenspeicher einmal neu laden
    return dataDir.getChildFile ("previews-2").getChildFile (File::createLegalFileName (id) + ".png");
}

Image LauncherComponent::scaledForDisplay (Image image)
{
    // Für die Anzeige verkleinern: reicht für 2× auf der größten Fläche (Produktseite), spart Zeit beim Zeichnen
    constexpr int maxW = 1100, maxH = 800;
    if (image.getWidth() > maxW || image.getHeight() > maxH)
    {
        const float sc = jmin ((float) maxW / (float) image.getWidth(), (float) maxH / (float) image.getHeight());
        image = image.rescaled (jmax (1, roundToInt ((float) image.getWidth() * sc)), jmax (1, roundToInt ((float) image.getHeight() * sc)),
                                Graphics::highResamplingQuality);
    }
    return image;
}

void LauncherComponent::applyPreview (const String& id, const MemoryBlock& png, bool saveToCache)
{
    if (! saveToCache)
    {
        // Test-Bilder: sofort und auf diesem Thread
        if (auto image = ImageFileFormat::loadFrom (png.getData(), png.getSize()); image.isValid())
        {
            previews[id] = scaledForDisplay (image);
            triggerAsyncUpdate();
        }
        return;
    }

    // Neu vom Server: ablegen; gebraucht (schon angezeigt/angefragt) -> im Hintergrund neu laden, sonst erst beim Zeichnen
    const auto file = getPreviewCacheFile (id);
    file.getParentDirectory().createDirectory();
    file.replaceWithData (png.getData(), png.getSize());

    const auto base = id.endsWith ("-dark") ? id.dropLastCharacters (5) : id;
    if (previewsWanted.count (base) > 0)
        loadPreviewsInBackground ({ id });
}

void LauncherComponent::requestPreview (const String& id)
{
    if (! previewsWanted.insert (id).second)
        return;

    StringArray variants;
    for (auto v : { id, id + "-dark" })
        if (previews.count (v) == 0)
            variants.add (v);
    loadPreviewsInBackground (variants);
}

void LauncherComponent::loadPreviewsInBackground (const StringArray& variants)
{
    Array<File> files;
    StringArray ids;
    for (auto& v : variants)
        if (const auto f = getPreviewCacheFile (v); f.existsAsFile())
        {
            files.add (f);
            ids.add (v);
        }

    for (int i = 0; i < files.size(); ++i)
        previewPool.addJob ([sp = SafePointer<LauncherComponent> (this), id = ids[i], file = files[i], stop = shuttingDown]
        {
            if (stop->load())
                return;

            // Entpacken, als Software-Bild (kein Grafikkarten-Objekt auf diesem Thread) verkleinern
            const auto decoded = ImageFileFormat::loadFrom (file);
            if (! decoded.isValid())
                return;
            const auto image = scaledForDisplay (SoftwareImageType().convert (decoded));

            MessageManager::callAsync ([sp, id, image]
            {
                if (sp != nullptr)
                    sp->previewArrived (id, image);
            });
        });
}

void LauncherComponent::previewArrived (const String& id, const Image& image)
{
    previews[id] = NativeImageType().convert (image);
    if (const auto n = (int) previews.size(); n == 1 || n == 10 || n == 20)
        starttime::mark ("Vorschaubilder: " + String (n) + " geladen");

    // Mehrere Bilder kurz hintereinander: einmal neu zeichnen. Nur zeichnen, nicht neu aufbauen - die Karten lesen
    // die Bilder beim Zeichnen.
    if (previewRepaintPending)
        return;
    previewRepaintPending = true;
    Timer::callAfterDelay (40, [sp = SafePointer<LauncherComponent> (this)]
    {
        if (sp == nullptr)
            return;
        sp->previewRepaintPending = false;
        for (auto* c : std::initializer_list<Component*> { &sp->home, &sp->productsPage })
            c->repaint();
        if (sp->overlay != nullptr)
            sp->overlay->repaint();
    });
}

//==============================================================================
File LauncherComponent::getSampleRoot() const
{
    const auto path = props.getValue ("sampleRoot");
    return path.isNotEmpty() && File::isAbsolutePath (path) ? File (path) : File();
}

String LauncherComponent::setSampleRoot (const File& root)
{
    if (! root.createDirectory().wasOk())
        return L ("Ordner konnte nicht angelegt werden: ", "Folder could not be created: ") + root.getFullPathName();

    props.setValue ("sampleRoot", root.getFullPathName());
    props.saveIfNeeded();

    const auto created = SampleLibrary::createDefaultStructure (root);
    samplesLoaded = true;
    samplesPage.setRoot (root);

    if (created > 0)
        return L ("Ordnersystem angelegt ✓  ", "Folder structure created ✓  ") + String (created)
             + L (" Genres – ihre Ordner (Kicks, 808s …) entstehen, wenn du Sounds hinzufügst", " genres – their folders (Kicks, 808s …) appear when you add sounds");

    return L ("Gespeichert ✓  Die vorhandenen Ordner werden übernommen.", "Saved ✓  The existing folders will be used.");
}

void LauncherComponent::chooseSampleRoot (std::function<void (const String&)> done)
{
    auto start = getSampleRoot();
    if (start == File())
        start = File::getSpecialLocation (File::userMusicDirectory);

    sampleRootChooser = std::make_unique<FileChooser> (L ("Speicherort für Sample Packs wählen", "Choose location for Sample Packs"), start);
    sampleRootChooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories,
                                    [sp = SafePointer<LauncherComponent> (this), done] (const FileChooser& fc)
    {
        if (sp == nullptr || fc.getResult() == File())
            return;

        const auto message = sp->setSampleRoot (fc.getResult());
        if (done)
            done (message);
    });
}

void LauncherComponent::previewSamples (const File& root, const String& path, const File& importSource)
{
    samplesLoaded = true;
    if (root.isDirectory())
        SampleLibrary::createDefaultStructure (root);   // wie beim Einrichten: nur wenn der Ordner leer ist
    samplesPage.setRoot (root);
    if (path.isNotEmpty())
        samplesPage.openPath (path);
    if (importSource.exists())
        samplesPage.addSources ({ importSource });
}

//==============================================================================
void LauncherComponent::snapshotOpen (const String& what)
{
    if (what.startsWith ("preset:")) { presetsPage.openForTest (what.fromFirstOccurrenceOf (":", false, false)); return; }
    if (what.startsWith ("map:"))
    {
        for (auto& step : StringArray::fromTokens (what.fromFirstOccurrenceOf (":", false, false), ",", ""))
            soundMapPage.openForTest (step);
        return;
    }
    if (what == "packs" || what.startsWith ("packs:"))   // Soundpacks zeigen, mit id auch gleich laden
    {
        samplesPage.openPacks();
        if (what.length() > 6)
            Timer::callAfterDelay (700, [this, id = what.fromFirstOccurrenceOf (":", false, false)] { samplesPage.snapshotMenu ("packinstall " + id); });
        return;
    }

    const auto arg = what.fromFirstOccurrenceOf (":", false, false);
    const auto indexOf = [this] (const String& id, bool installedOnly)
    {
        for (int i = 0; i < (int) entries.size(); ++i)
            if ((id.isEmpty() || entries[(size_t) i].product.id == id) && (! installedOnly || entries[(size_t) i].installed.any()))
                return i;
        return id.isNotEmpty() ? -1 : 0;
    };

    if (what == "bell")
        showNotifications();
    else if (what == "support-toast")
        showSupportToast (false);
    else if (what.startsWith ("dialog"))
    {
        if (const int i = indexOf (arg, true); i >= 0)
            uninstall (i);
    }
    else if (what.startsWith ("product:"))
    {
        const auto id = arg.upToFirstOccurrenceOf (":", false, false);
        if (const int i = indexOf (id, false); i >= 0)
        {
            productsPage.openProduct (i);
            showPage (Page::products);
        }
    }
    else if (what.startsWith ("help:"))
        helpPage.openItem (arg.getIntValue());
    else if (what.startsWith ("licenses"))
        showLicenses (arg.isNotEmpty() ? arg.getIntValue() : -1);
    else if (what.startsWith ("info:") && settingsPage != nullptr)
        settingsPage->setInfoOpen (arg, true);
    else if (what.startsWith ("vendor:"))
        studioPage.setVendorFilter (arg);
    else if (what.startsWith ("findin:"))   // findin:<id>|<ordner> - Suche + Ergebnis-Dialog (Testordner)
        searchForPluginsIn (File (arg.fromFirstOccurrenceOf ("|", false, false)), arg.upToFirstOccurrenceOf ("|", false, false));
}

void LauncherComponent::snapshotOpenMenu (const String& what)
{
    // Menüs schließen sich, wenn das Fenster nicht im Vordergrund ist - darum direkt vor der Aufnahme öffnen
    if (what.startsWith ("product:") && what.endsWith (":menu"))
        productsPage.openDetailMenu();
    else if (what.startsWith ("menu:filter:"))
        productsPage.openFilterMenu (what.fromLastOccurrenceOf (":", false, false));
    else if (what.startsWith ("menu:samples:"))
        samplesPage.snapshotMenu (what.fromLastOccurrenceOf (":", false, false));
}

//==============================================================================
/** Seiteninhalte als Bild behalten: Scrollen kopiert dann nur Pixel, Hover zeichnet nur die geänderte Stelle neu.
    Vorher wurde bei jedem Scroll-Bild die ganze sichtbare Seite samt Karten, Schatten und Leuchten neu gezeichnet. */
void LauncherComponent::setPagesBuffered (bool on)
{
    pagesBuffered = on;
    applyPageBuffering();
}

void LauncherComponent::applyPageBuffering()
{
    // Sehr lange Seiten nicht als ein Bild halten: Grafik-Bitmaps haben eine Höchstgröße (Direct2D 16384 px).
    // Die Produktseite mit ~80 Produkten wurde bei hoher Skalierung darüber hinaus leer gezeichnet.
    constexpr int maxBufferedHeight = 3500;   // logische px; reicht bis Skalierung 4
    for (auto* c : std::initializer_list<Component*> { &home, &productsPage, &studioPage, &helpPage, &licensesPage, settingsPage.get() })
        if (c != nullptr)
        {
            const bool want = pagesBuffered && c->getHeight() <= maxBufferedHeight;
            if (c->getCachedComponentImage() != nullptr) { if (! want) c->setBufferedToImage (false); }
            else if (want)                                c->setBufferedToImage (true);
        }
}

//==============================================================================
void LauncherComponent::startRebuildStormTest()
{
    // wie ein Download: 100 Fortschrittsmeldungen im Abstand von 20 ms
    stormStartRebuilds = asyncRebuilds;
    for (int k = 1; k <= 100; ++k)
        Timer::callAfterDelay (k * 20, [sp = SafePointer<LauncherComponent> (this), k]
        {
            if (sp == nullptr) return;
            sp->updateCard (0);
            if (k == 100)
                Timer::callAfterDelay (600, [sp] { if (sp != nullptr) sp->stormRebuilds = sp->asyncRebuilds - sp->stormStartRebuilds; });
        });
}

//==============================================================================
String LauncherComponent::runPerfTest()
{
    String report;
    const float scale = 1.25f;   // typische Windows-Skalierung

    const auto measure = [&] (const String& name, int n, std::function<void (int)> step, std::function<Rectangle<int>()> area)
    {
        // Alt und neu blockweise abwechselnd im selben Lauf: Last durch andere Programme trifft beide gleich.
        // "Alt" = ohne Rahmenbild, ohne Schatten-Zwischenspeicher, ohne Seitenbild (Stand vor dieser Änderung).
        double total[2] {}, worst[2] {};
        std::vector<double> all[2];
        constexpr int block = 5;
        for (int start = 0; start < n; start += block)
            for (int legacy : { 1, 0 })
            {
                perfLegacyPaint = legacy == 1;
                pb::paint::bypassShadowCache = legacy == 1;
                setPagesBuffered (legacy == 0);
                for (int i = start; i < jmin (n, start + block); ++i)
                {
                    step (i);
                    const auto t0 = Time::getMillisecondCounterHiRes();
                    auto img = createComponentSnapshot (area(), true, scale);
                    const auto dt = Time::getMillisecondCounterHiRes() - t0;
                    total[legacy] += dt;
                    worst[legacy] = jmax (worst[legacy], dt);
                    all[legacy].push_back (dt);
                }
            }
        perfLegacyPaint = false;
        pb::paint::bypassShadowCache = false;
        setPagesBuffered (true);
        const auto median = [] (std::vector<double> v) { std::sort (v.begin(), v.end()); return v.empty() ? 0.0 : v[v.size() / 2]; };
        report << name << ": vorher Median " << String (median (all[1]), 1) << " ms (Schnitt " << String (total[1] / n, 1) << ", max " << String (worst[1], 1)
               << "), jetzt Median " << String (median (all[0]), 1) << " ms (Schnitt " << String (total[0] / n, 1) << ", max " << String (worst[0], 1) << "), "
               << n << " Bilder" << newLine;
    };

    const auto scrollTest = [&] (Page p, Viewport& vp, const String& name)
    {
        showPage (p);
        const int range = jmax (0, vp.getViewedComponent() != nullptr ? vp.getViewedComponent()->getHeight() - vp.getHeight() : 0);
        measure (name + " scrollen", 40, [&] (int i) { vp.setViewPosition (0, range == 0 ? 0 : (i * 37) % range); },
                 [&] { return vp.getBounds(); });
        vp.setViewPosition (0, 0);
    };

    scrollTest (Page::home, homeViewport, "Home");
    scrollTest (Page::products, productsViewport, "Products");
    showPage (Page::home);
    measure ("Hover (eine Karte, 300x200)", 40, [] (int) {}, [&] { return homeViewport.getBounds().withSize (300, 200).translated (40, 300); });
    measure ("Leiste unten links", 40, [] (int) {}, [&] { return sidebarArea.withTrimmedTop (sidebarArea.getHeight() - 40); });
    const auto size = getBounds();
    measure ("Fenstergröße ändern", 20, [&] (int i) { setSize (1240 + (i % 10) * 9, 820 + (i % 7) * 5); }, [&] { return getLocalBounds(); });
    setBounds (size);
    // Text: 200 x drawText auf ein Bild (Schrift-Kosten je Aufruf)
    {
        Image img (Image::ARGB, 600, 60, true);
        const auto bench = [&] (const String& name, std::function<void (Graphics&)> draw)
        {
            Graphics g (img);
            g.addTransform (AffineTransform::scale (scale));
            const auto t0 = Time::getMillisecondCounterHiRes();
            for (int k = 0; k < 200; ++k)
                draw (g);
            report << "Text " << name << ": " << String ((Time::getMillisecondCounterHiRes() - t0) / 200.0 * 1000.0, 0) << " us je Aufruf" << newLine;
        };
        bench ("Standardschrift", [] (Graphics& g) { g.setFont (FontOptions (14.0f)); g.drawText ("Install update now", 0, 0, 300, 20, Justification::left); });
        bench ("Source Sans regular", [] (Graphics& g) { g.setFont (Font (pb::sans (14.0f))); g.drawText ("Install update now", 0, 0, 300, 20, Justification::left); });
        bench ("Source Sans bold", [] (Graphics& g) { g.setFont (Font (pb::sans (14.0f, ds::Weight::bold))); g.drawText ("Install update now", 0, 0, 300, 20, Justification::left); });
        bench ("Source Sans tracking", [] (Graphics& g) { g.setFont (Font (pb::sans (11.0f, ds::Weight::semiBold, false, 0.08f))); g.drawText ("INSTALL UPDATE NOW", 0, 0, 300, 20, Justification::left); });
        bench ("Source Sans tabular", [] (Graphics& g) { g.setFont (Font (pb::sans (14.0f, ds::Weight::regular, true))); g.drawText ("1.2.3 v4.5.6", 0, 0, 300, 20, Justification::left); });
        bench ("drawWrapped 2 Zeilen", [] (Graphics& g) { pb::drawWrapped (g, "Install and update your plugins and apps - all in one place, quickly.", pb::sans (13.5f), Colours::white, { 0.0f, 0.0f, 250.0f, 40.0f }, 2, 1.4f); });
        bench ("Pfad-Icon", [] (Graphics& g) { pb::paint::icon (g, ds::Icon::settings, { 0.0f, 0.0f, 18.0f, 18.0f }, Colours::white); });
    }

    // Welche Teile kosten am meisten? (jede sichtbare Komponente der Seite einzeln, ohne Eltern)
    for (auto* vp : { &homeViewport, &productsViewport })
    {
        showPage (vp == &homeViewport ? Page::home : Page::products);
        std::map<String, std::pair<double, int>> costs;
        std::function<void (Component&)> visit = [&] (Component& c)
        {
            for (auto* child : c.getChildren())
            {
                if (! child->isVisible() || child->getWidth() <= 0 || child->getHeight() <= 0)
                    continue;
                const auto t0 = Time::getMillisecondCounterHiRes();
                for (int k = 0; k < 5; ++k)
                    child->createComponentSnapshot (child->getLocalBounds(), false, scale);
                auto& e = costs[String (typeid (*child).name()).fromLastOccurrenceOf (" ", false, false)];
                e.first += (Time::getMillisecondCounterHiRes() - t0) / 5.0;
                e.second++;
                visit (*child);
            }
        };
        if (auto* content = vp->getViewedComponent())
        {
            const auto t0 = Time::getMillisecondCounterHiRes();
            content->createComponentSnapshot (content->getLocalBounds(), false, scale);
            report << (vp == &homeViewport ? "Home" : "Products") << " nur Hintergrund der Seite: " << String (Time::getMillisecondCounterHiRes() - t0, 1) << " ms" << newLine;
            visit (*content);
        }
        std::vector<std::pair<String, std::pair<double, int>>> sorted (costs.begin(), costs.end());
        std::sort (sorted.begin(), sorted.end(), [] (auto& x, auto& y) { return x.second.first > y.second.first; });
        for (size_t k = 0; k < jmin<size_t> (6, sorted.size()); ++k)
            report << "  " << sorted[k].first << " x" << sorted[k].second.second << ": " << String (sorted[k].second.first, 1) << " ms" << newLine;
    }

    report << "Neuaufbauten bei 100 Fortschrittsmeldungen in 2 s (vorher: 100): " << stormRebuilds << newLine;
    report << "Neuaufbauten (handleAsyncUpdate) seit Start: " << asyncRebuilds << newLine;
    return report;
}
