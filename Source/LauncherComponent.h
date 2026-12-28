#pragma once

#include <juce_gui_extra/juce_gui_extra.h>
#include "ProductEntry.h"
#include "Distribution.h"
#include "PublicIndex.h"
#include "Shell.h"
#include "HomePage.h"
#include "HelpPage.h"
#include "ProductsPage.h"
#include "StudioPage.h"
#include "SamplesPage.h"
#include "SoundMapPage.h"
#include "SettingsPage.h"
#include "UiCommon.h"
#include "FlStudio.h"
#include "Overlay.h"
#include "PluginFinder.h"

//==============================================================================
class ProductCard : public juce::Component
{
public:
    ProductCard();

    void setEntry (const ProductEntry&);
    void setLogo (std::shared_ptr<juce::Drawable> newLogo)   { logo = std::move (newLogo); repaint(); }

    std::function<void()> onPrimary, onMenu;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    ProductEntry entry;
    std::shared_ptr<juce::Drawable> logo;
    juce::TextButton primaryButton;
    IconButton menuButton { L ("Mehr", "More"), ds::Icon::more };
};

//==============================================================================
/**
    Das Hauptfenster: Seitenleiste (Home, Products, Studio Elements, Sample Packs), Kopfzeile mit Suche,
    Hilfe, Einstellungen und Benachrichtigungen, rechts die jeweilige Seite.
    Hält außerdem alle Daten (Katalog, Releases, Pushes, Installationen).
*/
class LauncherComponent : public juce::Component,
                          public juce::KeyListener,
                          private juce::Timer,
                          private juce::AsyncUpdater
{
public:
    LauncherComponent (juce::PropertiesFile&, const juce::File& dataDirectory);
    ~LauncherComponent() override;

    /** Katalog, Releases, Pushes und Launcher-Update prüfen. */
    void refresh();

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyPressed (const juce::KeyPress&, juce::Component*) override;

    /** Seitenbilder: Glocke, Dialog, Produktseite oder ein Menü öffnen ("bell", "dialog", "product:<id>", "menu:<name>" ...). */
    void snapshotOpen (const juce::String& what);
    void snapshotOpenMenu (const juce::String& what);
    static inline bool snapshotMode = false;   // Fensterknöpfe ins Bild zeichnen
    static inline bool customFrame = false;    // echtes Fenster ohne Windows-Titelleiste: Knöpfe zeichnen wir selbst

    /** Was liegt an diesem Punkt (für Windows: Ziehen, Andocken, Fensterknöpfe)? */
    enum class WindowPart { none, caption, minimise, maximise, close };
    WindowPart windowPartAt (juce::Point<int>) const;

    // Repo von Faderhaus und GitHub-Seite: dist::launcherRepo(), dist::profileUrl() (Distribution.h).
    // Release-Datei von Faderhaus selbst (Download und Selbst-Update); seit 2.1.2 "Faderhaus.exe"
   #if JUCE_LINUX
    static constexpr const char* launcherAsset = "Faderhaus-Linux.tar.gz";
   #elif JUCE_MAC
    static constexpr const char* launcherAsset = "Faderhaus-Mac.zip";
   #else
    static constexpr const char* launcherAsset = "Faderhaus.exe";
   #endif

    // Token (DPAPI-verschlüsselt in den Einstellungen) - nur im privaten Modus, öffentlich gibt es keinen
    juce::String getToken() const;
    void setToken (const juce::String&);
    void setThemeMode (ds::ThemeMode mode) { props.setValue ("theme", ds::Theme::modeToString (mode)); }

    enum class Page { home, products, studio, samples, presets, map, help, settings, licenses };
    /** Lizenz-Seite öffnen; openItem >= 0 klappt diese Karte auf (HelpPage::privacyItem = Datenschutz). */
    void showLicenses (int openItem = -1);
    void showPage (Page);
    void showPageImpl (Page);
    void openProductsTab (ProductsPage::Tab t) { productsPage.setTab (t); }
    void openNotInstalledProducts() { productsPage.showNotInstalled(); }
    void filterProductsByCollection (const juce::String& id) { productsPage.setCollectionFilter (id); }

    // Sample Packs: Speicherort (Einstellungen oben rechts). Leer = noch nicht eingerichtet.
    juce::File getSampleRoot() const;
    /** Speicherort setzen; ist er leer, wird dort das Ordnersystem angelegt (Genres x Ordner). Gibt eine Meldung zurück. */
    juce::String setSampleRoot (const juce::File&);
    void chooseSampleRoot (std::function<void (const juce::String& message)> done);
    /** Nur für Bilder der Seite: Speicherort ansehen, ohne ihn zu speichern. */
    void previewSamples (const juce::File& root, const juce::String& path, const juce::File& importSource = {});
    SamplesPage& getSamplesPage() { return samplesPage; }
    PresetsPage& getPresetsPage() { return presetsPage; }
    SoundMapPage& getSoundMapPage() { return soundMapPage; }

    // --- Einstellungen ----------------------------------------------------------------------------
    juce::StringArray getRepoNames() const;

    /** Formate beim Installieren/Aktualisieren: "vst3", "standalone" (Apps immer). */
    bool installsFormat (const juce::String& format) const;
    void setInstallsFormat (const juce::String& format, bool on);

    /** Plugin-Ordner: VST3-Installationsordner (Standard Common Files\VST3\Faderhaus, wählbar), VST2 wählbar. */
    juce::String getVst3FoldersText() const;
    void chooseVst3InstallFolder (std::function<void()> done);
    void setVst3InstallFolder (const juce::File& folderOrEmptyForDefault);
    bool usesDefaultVst3Folder() const;
    /** Plugins aus dem alten Ordner (Version 2.0.5 und älter) in den VST3-Ordner umziehen. */
    void checkOldVst3Folder();
    void moveOldVst3Plugins();
    /** Namen der Plugins, die noch im alten VST3-Ordner liegen. */
    juce::StringArray getOldFolderPlugins() const;
    /** Wann zuletzt bei GitHub nachgesehen wurde (leer = noch nicht). */
    juce::Time getLastCheck() const { return lastCheck; }

    /** Rückfrage im Fenster (Dialog mit Scrim); onConfirm nur bei Bestätigung. */
    void confirm (ConfirmDialog::Options, std::function<void()> onConfirm);
    /** Wie confirm, meldet aber beide Knöpfe und das Häkchen (Schließen/Esc/daneben klicken: nichts). */
    void ask (ConfirmDialog::Options, std::function<void (bool confirmed, bool checked)> onAnswer);
    juce::File getVst2Folder() const;
    void setVst2Folder (const juce::File&);
    void chooseVst2Folder (std::function<void()> done);
    void openVst3Folder();
    juce::Array<juce::File> getVst2ScanFolders() const;

    /** Ein Scan für VST3 und VST2 (Studio Elements). */
    void scanPlugins();
    bool isScanningPlugins() const;
    juce::String getScanSummary() const;

    /** Sprache der App (System / Englisch / Deutsch): speichert und meldet onLanguageChanged (Fenster baut neu auf). */
    void setLanguage (lang::Mode);
    std::function<void()> onLanguageChanged;
    /** Sprache der FH-Plugins: gemeinsame Datei %APPDATA%\Faderhaus\settings.json ("en" | "de"). */
    juce::String getPluginLanguage() const;
    bool setPluginLanguage (const juce::String& code);

    /** Läuft gerade eine Installation oder ein Selbst-Update? (dann nicht neu aufbauen) */
    bool isBusy() const;
    Page getPage() const { return page; }
    int getScrollY() const;
    void setScrollY (int);

    bool notificationsEnabled() const;
    void setNotificationsEnabled (bool);

    /** "Gelegentlich an Unterstützung erinnern" (Einstellungen › Faderhaus), Standard an. */
    bool supportNudgeEnabled() const;
    void setSupportNudgeEnabled (bool);

    /** Neuere Launcher-Version, leer = aktuell. */
    juce::String getLauncherUpdateVersion() const;
    void updateLauncher() { startSelfUpdate(); }

    /** FL Studio: installierte Plugins in der Plugin-Datenbank nach Kategorie einsortieren. */
    bool flSortEnabled() const;
    void setFlSortEnabled (bool);
    /** Sortiert jetzt ein (auch wenn die Option aus ist) und gibt das Ergebnis zurück. */
    FlStudio::Result sortIntoFlStudio();
    juce::String getFlSortStatus() const { return flSortStatus; }
    bool hasFlStudio() const;

    /** Test-Hilfen (Seitenbilder): Katalog aus Datei statt vom Server, keine automatische FL-Einsortierung. */
    static inline juce::File catalogOverride;
    static inline juce::File previewsOverride;              // Test: Vorschaubilder aus diesem Ordner (<id>.png) statt Zwischenspeicher
    static inline juce::File indexOverride, newsOverride;   // Test: versions.json / news.json aus Datei (öffentlicher Modus)
    int framesPainted = 0;   // Startzeit-Messung (starttime::mark)
    static inline bool testRun = false;
    static inline juce::File flDatabaseOverride;   // Test: FL-Datenbank in einem Testordner
    juce::File getFlDatabase() const { return flDatabaseOverride != juce::File() ? flDatabaseOverride : FlStudio::defaultDatabase(); }

    /** Test (--perf): Zeichenzeiten beim Scrollen, Hover und Ändern der Fenstergröße; Zahl der Neuaufbauten. */
    juce::String runPerfTest();
    void setPagesBuffered (bool);
    void applyPageBuffering();
    bool pagesBuffered = false;
    void startRebuildStormTest();
    int stormStartRebuilds = 0, stormRebuilds = -1;
    int asyncRebuilds = 0;   // wie oft handleAsyncUpdate alles neu aufgebaut hat
    juce::uint32 lastRebuildMs = 0;   // Drossel: höchstens alle 200 ms neu aufbauen
    bool rebuildScheduled = false;
    bool homeStale = true, productsStale = true, settingsStale = true;   // Daten neuer als die (verdeckte) Seite
    void refreshVisiblePage();
    static inline bool perfLegacyPaint = false;   // nur --perf: Zwischenspeicher umgehen (alter Zeichenweg)

    int getInstalledCount() const;
    bool hasCatalog() const { return ! entries.empty(); }
    /** Alle installierten Produkte entfernen (ohne Rückfrage - die stellt die Seite). */
    void uninstallEverything();

    /** "Faderhaus.exe --remove <id>" (Deinstallieren unter Einstellungen › Apps): Produktseite und dieselbe Rückfrage
        wie im Menü der Karte. Unbekannte oder nicht installierte Produkte: nur den Eintrag entfernen. */
    void requestRemove (const juce::String& id);

    /** ⋮ › "Plugin suchen…": Ordner wählen, dort nach schon vorhandenen Faderhaus-Produkten suchen (das angeklickte
        zuerst) und sie übernehmen statt neu zu installieren; Doppelte in den Papierkorb. */
    void searchForPlugins (int index);
    void searchForPluginsIn (const juce::File& folder, const juce::String& clickedId);

private:
    void timerCallback() override;
    void handleAsyncUpdate() override;   // Feed + Home + Glocke neu aufbauen

    void loadCatalog (const juce::String& json, bool fromNetwork);
    /** Öffentlicher Modus: catalog.json, versions.json, news.json als Rohdateien, ohne Token. */
    void refreshPublic();
    void applyIndex (const PublicIndex::Index&, bool ok, const juce::String& error, bool fromCache = false);
    void rebuildCards();
    void updateCard (int index);
    void updateHeader();
    void redetect (int index);

    void install (int index);
    void installAudioUnit (int index);                                         // "…" › Audio Unit installieren (nur macOS)
    void installStandalone (int index);                                        // "…" › Standalone installieren
    void installParts (int index, std::vector<Installer::PartKind> kinds);
    void uninstallStandalone (int index);
    void installCollection (const juce::String& collectionId);
    void autoSortFlStudio();
    void installAllUpdates();
    void uninstall (int index);
    void launch (int index);
    void showMenu (int index, juce::Component* target);
    void primaryAction (int index);

    void openSettings();
    void noteNoAccess (const juce::String& repo);
    void showNotifications();
    void applySearch (const juce::String&);
    std::vector<FeedItem> buildFeed() const;

public:
    /** Zwischengespeichertes Logo/Vorschaubild gehört zu einer anderen Produktversion als 'version' (oder es ist
        keine gemerkt)? Dann neu laden - so erscheint nach einem Plugin-Update gleich das neue Bild.
        Die Version steht in <datei>.ver (z.B. pb-kick-duck.png.ver). Leere Version = nie veraltet. */
    static bool cacheVersionOutdated (const juce::File& cached, const juce::String& version);
    static void markCacheVersion (const juce::File& cached, const juce::String& version);
private:

    // Logos: aus dem Repo geladen, unter <Daten>/logos/<id>.svg zwischengespeichert
    juce::File getLogoCacheFile (const Product& product) const;
    juce::File getLogoCacheFile (const juce::String& id) const;   // sucht das Produkt in entries
    void applyLogo (const juce::String& id, const juce::String& svgText, bool saveToCache);
    std::map<juce::String, std::shared_ptr<juce::Drawable>> logos;

    // Vorschaubilder: previews/<id>.png im Launcher-Repo, unter <Daten>/previews zwischengespeichert
    juce::File getPreviewCacheFile (const juce::String& id) const;
    void applyPreview (const juce::String& id, const juce::MemoryBlock& png, bool saveToCache);
    std::map<juce::String, juce::Image> previews;

    // Beim Start nichts davon auf dem UI-Thread: erst wenn eine Karte gezeichnet wird (shotsFor -> onPreviewMissing),
    // lädt previewPool hell und dunkel aus dem Zwischenspeicher, verkleinert sie und reicht sie zurück
    void requestPreview (const juce::String& id);
    void loadPreviewsInBackground (const juce::StringArray& variants);
    void previewArrived (const juce::String& id, const juce::Image& image);
    static juce::Image scaledForDisplay (juce::Image image);
    std::set<juce::String> previewsWanted;   // Produkt-ids, deren Bilder geladen sind oder gerade laden
    bool previewRepaintPending = false;
    bool programEntriesPending = false;   // Startmenü/Apps-Einträge abgleichen, kurz nach dem Start

    void startSelfUpdate();
    enum class BannerKind { info, update, warning, error, success };
    void setBanner (BannerKind, const juce::String& title, const juce::String& detail = {},
                    const juce::String& buttonText = {}, std::function<void()> action = nullptr,
                    const juce::String& secondText = {}, std::function<void()> secondAction = nullptr, bool closable = false);
    void clearBanner() { setBanner (BannerKind::info, {}); }

    // Ebenen im Fenster (Glocke, Dialoge)
    void showOverlay (std::unique_ptr<juce::Component>, bool scrim, juce::Rectangle<int> bounds = {});
    void closeOverlay();
    std::unique_ptr<OverlayLayer> overlay;
    /** Stand für die Leiste unten links: "checking", "current", "updates", "offline", "unavailable". */
    juce::String updateStatus (int& updates) const;
public:
    /** Übergangszeit (privat): Token fehlt oder sieht nicht alle Repos - nur dann zeigen die Einstellungen das Token-Feld. */
    bool tokenNeedsAttention() const;
private:

    juce::PropertiesFile& props;
    juce::File dataDir;

    std::vector<ProductEntry> entries;
    std::vector<GitHub::Commit> launcherCommits;
    juce::OwnedArray<ProductCard> cards;
    juce::String catalogJson;
    Catalog::Meta catalogMeta;
    juce::String flSortStatus;
    bool flSortWaiting = false;   // es gibt installierte Plugins, für die FL noch keine .fst angelegt hat
    int flSortCountdown = 0;

    juce::ThreadPool pool { juce::ThreadPoolOptions().withThreadName ("Launcher").withNumberOfThreads (1) };
    // Bilder aus dem Netz: eigene Warteschlange, damit Installieren und Updates beim ersten Start nicht auf sie warten
    juce::ThreadPool imagePool { juce::ThreadPoolOptions().withThreadName ("Images").withNumberOfThreads (4) };
    juce::ThreadPool previewPool { juce::ThreadPoolOptions().withThreadName ("Previews").withNumberOfThreads (3) };
    std::shared_ptr<std::atomic<bool>> shuttingDown = std::make_shared<std::atomic<bool>> (false);

    std::optional<GitHub::Release> launcherRelease;
    std::vector<PublicIndex::News> news;            // öffentlicher Modus: news.json
    enum class Online { checking, online, offline };
    Online online = Online::checking;               // öffentlicher Modus: Status in der Leiste
    juce::StringArray reposWithoutAccess;
    bool selfUpdating = false;
    juce::Time lastCheck;

    juce::TooltipWindow tooltips { this, 600 };

    // Fensterknöpfe oben rechts (siehe windowPartAt)
    juce::Rectangle<int> windowButtonArea() const;
    bool showsWindowButtons() const;
    void drawWindowButtons (juce::Graphics&);
    void pollWindowButtonHover();
    int hoveredWindowButton = -1;
    bool windowButtonDown = false;
    struct HoverPoll : juce::Timer
    {
        std::function<void()> fn;
        void timerCallback() override { if (fn) fn(); }
    } windowButtonPoll;

    // Rahmenbild (Platte + Feld), siehe paint()
    juce::Image frameCache;
    juce::Rectangle<int> frameCacheSize, frameCacheArea;
    float frameCacheScale = 0.0f;
    bool frameCacheDark = false;

    // --- Rahmen: Seitenleiste + Kopfzeile -------------------------------------------------------
    std::shared_ptr<juce::Drawable> appLogo;                     // Kachel (Feed, Benachrichtigungen)
    std::unique_ptr<juce::Drawable> logoMark, logoWordmark;      // Seitenleiste: Bildmarke groß + Wortmarke darunter
    SidebarItem homeItem    { "Home", ds::Icon::home },
                productsItem { "Products", ds::Icon::grid },
                studioItem  { "Studio Elements", ds::Icon::layers },
                samplesItem { "Sample Packs", ds::Icon::music },
                presetsItem { "Preset Packs", pb::icons::sliders },
                mapItem     { "Sound Map", pb::icons::soundMap };
    SearchField search;
    DonateButton supportButton;   // "Spenden", links von "?"
    IconButton helpButton { L ("Wie kann ich helfen?", "How can I help?"), ds::Icon::help },
               settingsButton { L ("Einstellungen", "Settings"), ds::Icon::settings };
    BadgeButton bellButton { L ("Benachrichtigungen", "Notifications"), ds::Icon::bell };
    juce::Rectangle<int> sidebarArea, contentArea, headerArea;
    static int sidebarLabelY() { return pb::M::logoTop + pb::M::logoMarkH + pb::M::logoWordGap + pb::M::logoWordH + pb::M::logoBottom; }
    Page page = Page::home;

    // --- Banner (Launcher-Update, Token fehlt ...) über jeder Seite --------------------------------
    PageBanner banner;
    bool bannerVisible = false;

    // --- Seltener Hinweis "Projekt unterstützen" unten rechts (SupportNudge.h) ---------------------
    SupportToast supportToast;
    bool supportToastShownThisSession = false;
    const juce::Time sessionStart = juce::Time::getCurrentTime();
    void maybeShowSupportToast();
    void showSupportToast (bool remember);

    // --- Seiten ------------------------------------------------------------------------------------
    HomePage home;
    PageHolder homeHolder { home };          // Seite in voller Breite
    juce::Viewport homeViewport;

    ProductsPage productsPage;
    PageHolder productsHolder { productsPage };
    juce::Viewport productsViewport;
    std::set<juce::String> library;   // "Meine Produkte" (kostenlos hinzugefügt), gespeichert unter "library"
    void addToLibrary (int index);
    void removeFromLibrary (int index);
    void installLibrary();

    StudioPage studioPage;
    PageHolder studioHolder { studioPage };
    juce::Viewport studioViewport;
    juce::String productFilter;   // Text der Suchleiste
    bool studioScanned = false;

    SamplesPage samplesPage;
    bool samplesLoaded = false;

    // Preset Packs und Klangkarte (Plugins laufen dafür in einem eigenen Prozess)
    PluginHelper pluginHelper;
    PresetSounds presetSounds { pluginHelper };
    PresetsPage presetsPage { pluginHelper, presetSounds };
    SoundMapPage soundMapPage { presetSounds };
    void setUpPresetPages();
    PresetsPage::ProductPicture productPictureFor (const juce::String& instrumentName);
    std::unique_ptr<juce::FileChooser> sampleRootChooser;

    // Plugin suchen
    std::unique_ptr<juce::FileChooser> pluginSearchChooser;
    std::shared_ptr<PluginFinder::Control> pluginSearch;   // läuft gerade (Abbrechen über den Banner)
    void showPluginSearchProgress (const juce::File& folder);
    void showFoundPlugins (const juce::File& folder, const juce::String& clickedId, const std::vector<PluginFinder::Found>&);
    void applyFoundChoices (std::vector<std::tuple<juce::String, Installer::PartKind, juce::File, int>> actions);
    void rememberSearchFolder (const juce::File& folder);
    /** Installieren über Karte/Menü: liegt das Produkt schon an einem bekannten Ort (VST3-Ordner, Downloads, früher
        durchsuchte Ordner), erst fragen, statt es ein zweites Mal zu installieren. */
    void installChecked (int index);
    juce::String shortPathOf (const juce::File&) const;

    HelpPage helpPage;
    juce::Viewport helpViewport;
    HelpPage licensesPage { HelpPage::Kind::licenses };
    juce::Viewport licensesViewport;

    std::unique_ptr<SettingsPage> settingsPage;
    std::unique_ptr<PageHolder> settingsHolder;
    juce::Viewport settingsViewport;
    std::unique_ptr<juce::FileChooser> vst2Chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LauncherComponent)
};
