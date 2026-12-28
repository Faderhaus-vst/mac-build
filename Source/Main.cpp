#include "LauncherComponent.h"
#include "PluginHelper.h"
#include "PresetFormats.h"
#include "SoundAnalysis.h"
#include "SupportNudge.h"
#include "Platform.h"
#include "SampleLibrary.h"
#include "SampleArt.h"
#include "GenreCover.h"
#include "SelfInstall.h"
#include "BinaryData.h"
#if JUCE_LINUX || JUCE_MAC
 #include <unistd.h>
#endif

using namespace juce;

//==============================================================================
/** Startbildschirm: steht, sobald das Fenster da ist, und zeigt den Rahmen der App (Leiste mit Logo an derselben
    Stelle wie danach, Inhaltsfläche) mit einer Ladelinie. Sobald der Inhalt aufgebaut ist, tritt er an seine Stelle -
    gleicher Rahmen, gleiche Farben, kein Aufblitzen. Hell/Dunkel wie die App (folgt Windows, wenn so eingestellt). */
class StartScreen final : public Component
{
public:
    StartScreen() { setOpaque (true); }

    void paint (Graphics& g) override
    {
        const auto& f = pb::T().fh;
        pb::paint::plate (g, getLocalBounds());

        const auto pathOf = [] (const char* data, int size)
        {
            Path p;
            if (auto xml = parseXML (String::fromUTF8 (data, size)))
                if (auto* el = xml->getChildByName ("path"))
                    p = Drawable::parseSVGPath (el->getStringAttribute ("d"));
            return p;
        };
        const auto fill = [&g, &f] (const Path& p, Rectangle<float> box)
        {
            g.setColour (f.textTitle);
            g.fillPath (p, p.getTransformToScaleToFit (box, true, Justification::centred));
        };

        // Logo in der Leiste: wie LauncherComponent::paint
        namespace M = pb::M;
        const float cx = (float) M::sidebarW * 0.5f;
        fill (pathOf (BinaryData::faderhausmark_svg, BinaryData::faderhausmark_svgSize),
              Rectangle<float> (120.0f, (float) M::logoMarkH).withCentre ({ cx, (float) M::logoTop + (float) M::logoMarkH * 0.5f }));
        const float wordY = (float) (M::logoTop + M::logoMarkH + M::logoWordGap);
        fill (pathOf (BinaryData::faderhauswortmarke_svg, BinaryData::faderhauswortmarke_svgSize),
              Rectangle<float> ((float) M::sidebarW - 60.0f, (float) M::logoWordH).withCentre ({ cx, wordY + (float) M::logoWordH * 0.5f }));

        // Ladelinie mitten in der Inhaltsfläche: Spur in Füllfarbe, Anteil in der Hauptfarbe
        const auto content = getLocalBounds().withTrimmedLeft (M::sidebarW).toFloat();
        const auto track = Rectangle<float> (180.0f, 3.0f).withCentre (content.getCentre());
        g.setColour (f.fill);
        g.fillRoundedRectangle (track, 1.5f);
        g.setColour (f.primary);
        g.fillRoundedRectangle (track.withWidth (track.getWidth() * 0.4f), 1.5f);
    }
};

//==============================================================================
class MainWindow final : public DocumentWindow,
                         private ChangeListener
{
public:
    static inline bool showStartScreen = true;   // aus bei Test-Bildern (--snapshot)

    MainWindow (const String& name, PropertiesFile& p, const File& dir)
        : DocumentWindow (name, pb::T().alu.plateTop, DocumentWindow::allButtons), props (p), dataDir (dir)
    {
        starttime::mark ("Fenster: DocumentWindow fertig");
       #if JUCE_LINUX || JUCE_MAC
        // Rahmen und Titelleiste kommen von der Desktop-Umgebung (Verschieben, Andocken, Größe ändern je nach Fenstermanager)
        setUsingNativeTitleBar (true);
       #else
        // Keine Windows-Titelleiste: die saß als eigener Streifen über der Kopfzeile, die Fensterknöpfe wirkten
        // verschoben. Rahmen, Schatten, Andocken und Snap-Layouts bleiben von Windows (findControlAtPoint).
        setUsingNativeTitleBar (false);
        setTitleBarHeight (0);
        LauncherComponent::customFrame = true;
       #endif
        setResizable (true, false);
        setResizeLimits (960, 640, 10000, 10000);   // groß genug für Maximieren auf jedem Bildschirm

        // Startbildschirm sofort zeigen und einmal zeichnen, dann den Inhalt aufbauen (der braucht ein paar hundert ms)
        if (showStartScreen)
        {
            setContentOwned (new StartScreen(), false);
            placeWindow();
            showWindow();
            if (auto* peer = getPeer())
                peer->performAnyPendingRepaintsNow();
            starttime::mark ("Startbildschirm gezeichnet");
        }

        content = new LauncherComponent (props, dataDir);
        content->onLanguageChanged = [this] { rebuildForLanguage(); };
        setContentOwned (content, ! showStartScreen);   // mit Startbildschirm: Fenstergröße bleibt, Inhalt passt sich an

        if (! showStartScreen)
        {
            placeWindow();
            showWindow();
        }
        ds::Theme::get().addChangeListener (this);
        starttime::mark ("Fenster: Inhalt eingesetzt");
    }

    /** Gespeicherte Größe nur übernehmen, wenn sie zum neuen Layout passt (ältere Versionen waren schmaler). */
    void placeWindow()
    {
        const auto state = props.getValue ("windowState");
        if (state.isEmpty() || ! restoreWindowStateFromString (state) || getWidth() < 960)
            centreWithSize (1240, 820);
    }

    void showWindow()
    {
        setVisible (true);
        ds::alu::themeWindow (*this);
        updateCaption();
    }

    ~MainWindow() override { ds::Theme::get().removeChangeListener (this); }

    void closeButtonPressed() override { JUCEApplication::getInstance()->systemRequestedQuit(); }

    /** Kein eigener JUCE-Rand: der Inhalt reicht bis an die Kante (Windows zeichnet Rahmen und Schatten). */
    BorderSize<int> getBorderThickness() const override { return {}; }

    /** Für Windows: wo man das Fenster zieht und wo die Fensterknöpfe liegen (Andocken, Layout-Menü am Maximieren). */
    WindowControlKind findControlAtPoint (Point<float> pt) const override
    {
        if (content == nullptr || isKioskMode())
            return WindowControlKind::client;

        const auto p = pt.roundToInt() - content->getPosition();
        using Part = LauncherComponent::WindowPart;
        const auto part = content->windowPartAt (p);

        if (part == Part::minimise) return WindowControlKind::minimise;
        if (part == Part::maximise) return WindowControlKind::maximise;
        if (part == Part::close)    return WindowControlKind::close;

        // Oberer Rand (4 px, wie bei Windows 11 im Fenster): Größe ändern statt ziehen
        if (! isFullScreen() && pt.y < 4.0f)
            return pt.x < 4.0f ? WindowControlKind::sizeTopLeft
                 : pt.x > (float) getWidth() - 4.0f ? WindowControlKind::sizeTopRight
                                                    : WindowControlKind::sizeTop;

        return part == Part::caption ? WindowControlKind::caption : WindowControlKind::client;
    }

    /** F11: echtes Vollbild (ohne Titelleiste und Taskleiste), F11 oder Esc wieder zurück. Maximieren geht über die Titelleiste. */
    bool keyPressed (const KeyPress& key) override
    {
        auto& desktop = Desktop::getInstance();
        const bool inKiosk = desktop.getKioskModeComponent() == this;

        if (key == KeyPress::F11Key || (inKiosk && key == KeyPress::escapeKey))
        {
            desktop.setKioskModeComponent (inKiosk ? nullptr : this, false);
            if (inKiosk)
                Timer::callAfterDelay (100, [sp = SafePointer<MainWindow> (this)] { if (sp != nullptr) sp->updateCaption(); });
            return true;
        }
        return DocumentWindow::keyPressed (key);
    }

    /** Titelleiste nahtlos in der Hintergrundfarbe (wie der Hub), folgt Hell/Dunkel. */
    void updateCaption()
    {
        if (auto* peer = getPeer())
        {
            Platform::setSeamlessCaption (peer->getNativeHandle(), pb::T().alu.plateTop.getARGB(),
                                          pb::T().alu.textLabel.getARGB());

            // Kleines Symbol (Vorschau über der Taskleiste, Alt+Tab): das Faderhaus-Zeichen in Weiß bei dunkler
            // Taskleiste, in Schwarz bei heller - wie die Wortmarke in der App
            Platform::setWindowIcons (peer->getNativeHandle(), markIcon (Platform::systemUsesLightTheme() ? Colour (0xff0b0b0c) : Colours::white), {});
        }
    }

    static Image markIcon (Colour colour)
    {
        Image img (Image::ARGB, 32, 32, true, SoftwareImageType());
        if (auto mark = Drawable::createFromImageData (BinaryData::faderhausmark32_svg, BinaryData::faderhausmark32_svgSize))
        {
            mark->replaceColour (Colour (0xff25282c), colour);
            Graphics g (img);
            mark->drawWithin (g, Rectangle<float> (0.0f, 0.0f, 32.0f, 32.0f), RectanglePlacement::centred, 1.0f);
        }
        return img;
    }

    void activeWindowStatusChanged() override
    {
        DocumentWindow::activeWindowStatusChanged();
        updateCaption();   // Taskleiste kann zwischendurch hell/dunkel gewechselt haben
    }

    void changeListenerCallback (ChangeBroadcaster*) override
    {
        // nach dem Designsystem (das setzt hell/dunkel), damit unsere Farbe gewinnt
        MessageManager::callAsync ([sp = SafePointer<MainWindow> (this)]
        {
            if (sp == nullptr) return;
            sp->updateCaption();
            if (sp->content != nullptr)
                sp->content->repaint();   // u.a. Vorschaubilder: hell/dunkel folgen der Darstellung
        });
    }

    /** Sprache gewechselt: Inhalt neu aufbauen (alle Texte entstehen neu), gleiche Seite und Scrollposition.
        Läuft gerade eine Installation, wird gewartet, bis sie fertig ist. */
    void rebuildForLanguage()
    {
        if (content == nullptr)
            return;

        if (content->isBusy())
        {
            Timer::callAfterDelay (500, [sp = SafePointer<MainWindow> (this)] { if (sp != nullptr) sp->rebuildForLanguage(); });
            return;
        }

        const auto page = content->getPage();
        const int scrollY = content->getScrollY();

        content = new LauncherComponent (props, dataDir);
        content->onLanguageChanged = [this] { rebuildForLanguage(); };
        setContentOwned (content, false);   // alter Inhalt wird hier gelöscht, Fenstergröße bleibt
        content->showPage (page);
        content->setScrollY (scrollY);
        content->grabKeyboardFocus();
    }

    LauncherComponent* content = nullptr;

private:
    PropertiesFile& props;
    File dataDir;
};

//==============================================================================
class PluginLauncherApplication final : public JUCEApplication
{
public:
    const String getApplicationName() override       { return JUCE_APPLICATION_NAME_STRING; }
    const String getApplicationVersion() override    { return JUCE_APPLICATION_VERSION_STRING; }

    /** Test- und Werkzeug-Aufrufe: laufen neben einer offenen App und lösen nie die Selbstinstallation aus. */
    static bool isToolRun (const String& args)
    {
        for (auto* flag : { "--selftest", "--snapshot", "--sampletest", "--sampletidy", "--logosheet", "--prepare-folder",
                            "--shortcuttest", "--logoexport", "--genrecompare", "--langtest", "--sourcetest", "--installtest", "--starttimes", "--soundpacktest", "--presettest" })
            if (args.contains (flag))
                return true;
        return false;
    }

    bool moreThanOneInstanceAllowed() override
    {
        const auto args = getCommandLineParameters();
        if (isToolRun (args) || PluginHelper::isHelperCommandLine (args) || args.contains ("--after-move"))
            return true;

        // Heruntergeladene exe, während die installierte läuft: selbst entscheiden (ersetzen oder nach vorn holen),
        // statt die Befehlszeile weiterzureichen - eigenes Fenster öffnet sie in dem Fall nie
        const auto exe = File::getSpecialLocation (File::currentExecutableFile);
        const auto paths = SelfInstall::Paths::real();
        return ! SelfInstall::isInstalledCopy (exe, paths) && Platform::isFileInUse (SelfInstall::installedExe (paths));
    }

    /** Alte Namen der installierten App (Programs\<Ordner>\<Ordner>.exe), älteste zuerst. */
    static StringArray oldAppNames() { return { "Plugin Launcher", "Patchbay" }; }

    /** Läuft die installierte Fassung noch unter einem alten Namen (Plugin Launcher, Faderhaus), kopiert sie sich nach
        Programs\Faderhaus\Faderhaus.exe, stellt Verknüpfungen um und startet von dort neu. True = diese (alte)
        Fassung soll sich beenden. Der Einstellungsordner bleibt dabei gleich. */
    static bool moveToFaderhausFolder (const File& exe, const String& commandLine)
    {
        if (! Platform::isWindows || commandLine.contains ("--snapshot") || commandLine.contains ("--selftest"))
            return false;   // alte Namen gab es nur unter Windows

        const auto programs = Platform::programsRoot();
        bool isOld = false;
        for (auto& name : oldAppNames())
            isOld = isOld || exe == programs.getChildFile (name).getChildFile (name + ".exe");
        if (! isOld)
            return false;

        const auto newExe = programs.getChildFile ("Faderhaus").getChildFile ("Faderhaus.exe");
        if (! newExe.getParentDirectory().createDirectory().wasOk() || ! exe.copyFileTo (newExe))
            return false;   // dann eben weiter unter dem alten Namen

        Platform::retargetShortcuts (exe, newExe, "Faderhaus");

        // Startmenü-Eintrag anlegen, falls es keinen gab
        const auto startMenu = Platform::startMenuRoot();
        if (! startMenu.getChildFile ("Faderhaus.lnk").exists())
            Platform::createShortcut (newExe, startMenu.getChildFile ("Faderhaus.lnk"), "Faderhaus");

        const auto rest = commandLine.removeCharacters ("\r\n").trim();
        return newExe.startAsProcess ("--after-move " + String (Platform::getProcessId()) + (rest.isNotEmpty() ? " " + rest : String()));
    }

    /** Logo als fertige Dateien: App-Symbol, Zeichen, Wortmarke und Kombinationen in Weiß/Schwarz (PNG, transparent)
        plus die SVG-Vorlagen. --logoexport <Resources-Ordner> <Zielordner> */
    static void exportLogos (const File& dir, const File& outDir)
    {
        outDir.createDirectory();
        const auto save = [&outDir] (const Image& img, const String& name)
        {
            const auto f = outDir.getChildFile (name);
            f.deleteFile();
            FileOutputStream out (f);
            PNGImageFormat().writeImageToStream (img, out);
        };
        const auto load = [&dir] (const char* name, Colour tint)
        {
            auto d = Drawable::createFromSVGFile (dir.getChildFile (name));
            if (d != nullptr && tint != Colours::transparentBlack)
                d->replaceColour (Colours::black, tint);
            return d;
        };
        const auto render = [] (Drawable* d, int w, int h, Rectangle<float> area)
        {
            Image img (Image::ARGB, w, h, true, SoftwareImageType());
            if (d != nullptr) { Graphics g (img); d->drawWithin (g, area, RectanglePlacement::centred, 1.0f); }
            return img;
        };

        // App-Symbol (Kachel) in mehreren Größen
        for (auto [file, suffix] : { std::pair<const char*, const char*> { "faderhaus-logo-dark.svg", "dunkel" }, { "faderhaus-logo.svg", "hell" } })
            for (int size : { 1024, 512, 256, 128, 64, 32 })
                save (render (load (file, Colours::transparentBlack).get(), size, size, { 0.0f, 0.0f, (float) size, (float) size }),
                      String ("faderhaus-app-symbol-") + suffix + "-" + String (size) + ".png");

        for (auto [colour, suffix] : { std::pair<Colour, const char*> { Colours::white, "weiss" }, { Colour (0xff0b0b0c), "schwarz" } })
        {
            // Zeichen allein, Wortmarke allein
            save (render (load ("faderhaus-mark.svg", colour).get(), 1024, 1024, { 0, 0, 1024, 1024 }), String ("faderhaus-zeichen-") + suffix + ".png");
            save (render (load ("faderhaus-wortmarke.svg", colour).get(), 2048, 540, { 0, 0, 2048, 540 }), String ("faderhaus-wortmarke-") + suffix + ".png");

            // Zeichen neben Wortmarke (quer) und darüber (hoch, wie in der App)
            {
                Image img (Image::ARGB, 2400, 600, true, SoftwareImageType());
                Graphics g (img);
                if (auto m = load ("faderhaus-mark.svg", colour)) m->drawWithin (g, { 40, 40, 520, 520 }, RectanglePlacement::centred, 1.0f);
                if (auto w = load ("faderhaus-wortmarke.svg", colour)) w->drawWithin (g, { 640, 130, 1720, 360 }, RectanglePlacement::centred, 1.0f);
                save (img, String ("faderhaus-logo-quer-") + suffix + ".png");
            }
            {
                Image img (Image::ARGB, 1200, 1300, true, SoftwareImageType());
                Graphics g (img);
                if (auto m = load ("faderhaus-mark.svg", colour)) m->drawWithin (g, { 250, 40, 700, 700 }, RectanglePlacement::centred, 1.0f);
                if (auto w = load ("faderhaus-wortmarke.svg", colour)) w->drawWithin (g, { 100, 860, 1000, 280 }, RectanglePlacement::centred, 1.0f);
                save (img, String ("faderhaus-logo-hoch-") + suffix + ".png");
            }
        }

        // SVG-Vorlagen dazu (beliebig skalierbar)
        for (auto* svg : { "faderhaus-logo-dark.svg", "faderhaus-logo.svg", "faderhaus-mark.svg", "faderhaus-wortmarke.svg" })
            dir.getChildFile (svg).copyFileTo (outDir.getChildFile (svg));
    }

    /** Logo auf dunkel und hell, groß und klein - zum Ansehen ohne Browser. */
    static void renderLogoSheet (const File& dir, const File& target)
    {
        const auto load = [&dir] (const char* name, Colour tint)
        {
            auto d = Drawable::createFromSVGFile (dir.getChildFile (name));
            if (d != nullptr && tint != Colours::transparentBlack)
                d->replaceColour (Colours::black, tint);
            return d;
        };

        Image img (Image::RGB, 1600, 900, true, SoftwareImageType());
        Graphics g (img);
        const Colour darkBg (0xff0b0b0c), lightBg (0xffffffff), darkInk (0xff0b0b0c);

        for (int side = 0; side < 2; ++side)
        {
            const bool dark = side == 0;
            const Rectangle<float> area ((float) side * 800.0f, 0.0f, 800.0f, 900.0f);
            g.setColour (dark ? darkBg : lightBg);
            g.fillRect (area);

            const auto ink = dark ? Colours::white : darkInk;
            auto tile = load (dark ? "faderhaus-logo-dark.svg" : "faderhaus-logo.svg", Colours::transparentBlack);
            auto mark = load ("faderhaus-mark.svg", ink);
            auto word = load ("faderhaus-wortmarke.svg", ink);
            const float cx = area.getCentreX();

            if (tile) tile->drawWithin (g, { cx - 90, 40, 180, 180 }, RectanglePlacement::centred, 1.0f);
            if (! dark) { g.setColour (Colour (0xffdddddd)); g.drawRoundedRectangle ({ cx - 87.2f, 42.8f, 174.4f, 174.4f }, 38.0f, 1.0f); }

            // Sidebar-Lockup: Zeichen über Wortmarke
            if (mark) mark->drawWithin (g, { cx - 40, 280, 80, 80 }, RectanglePlacement::centred, 1.0f);
            if (word) word->drawWithin (g, { cx - 80, 372, 160, 44 }, RectanglePlacement::centred, 1.0f);

            // nebeneinander
            if (mark) mark->drawWithin (g, { cx - 190, 500, 90, 90 }, RectanglePlacement::centred, 1.0f);
            if (word) word->drawWithin (g, { cx - 90, 515, 280, 74 }, RectanglePlacement::centred, 1.0f);

            // klein (Taskleiste, Titel)
            for (auto [size, x] : { std::pair<float, float> { 48.0f, cx - 90 }, { 32.0f, cx - 20 }, { 16.0f, cx + 40 } })
                if (auto t = load ("faderhaus-logo-dark.svg", Colours::transparentBlack))
                    t->drawWithin (g, { x, 680, size, size }, RectanglePlacement::centred, 1.0f);
        }

        target.deleteFile();
        FileOutputStream out (target);
        PNGImageFormat().writeImageToStream (img, out);
    }

    void initialise (const String& commandLine) override
    {
        // Zweiter Prozess nur zum Öffnen von Plugins (Preset Packs, siehe PluginHelper.h)
        if (PluginHelper::runAsHelper (commandLine))
            return;

        starttime::mark ("initialise");
        // Mit Admin-Rechten gestartet (einmalig, per UAC): VST3-Ordner anlegen und dem Benutzer Schreibrechte geben.
        //   --prepare-folder "<ordner>" --sid <SID des Benutzers>
        if (commandLine.contains ("--prepare-folder"))
        {
            const auto args = getCommandLineParameterArray();
            const File folder (args[args.indexOf ("--prepare-folder") + 1].unquoted());
            const auto sid = args[args.indexOf ("--sid") + 1];

            // nur Ordner namens "Faderhaus" oder unterhalb eines VST3-Ordners - kein beliebiger Pfad
            const bool plausible = File::isAbsolutePath (folder.getFullPathName())
                                && (folder.getFileName() == "Faderhaus" || folder.getFileName() == "Patchbay" || folder.getFullPathName().containsIgnoreCase ("VST3"));
            const bool ok = plausible && sid.startsWith ("S-1-") && folder.createDirectory().wasOk()
                         && Platform::grantUserModify (folder, sid);
            setApplicationReturnValue (ok ? 0 : 1);
            quit();
            return;
        }

        starttime::mark ("vor LookAndFeel");
        lookAndFeel = std::make_unique<AppLookAndFeel>();
        LookAndFeel::setDefaultLookAndFeel (lookAndFeel.get());
        pb::paint::initFocusMode();   // Fokusring nur nach Tastaturbedienung

        starttime::mark ("LookAndFeel fertig");
        // Rest eines Selbst-Updates entfernen
        const auto exe = File::getSpecialLocation (File::currentExecutableFile);
       #if JUCE_MAC
        const auto app = Platform::bundleOf (exe);
        app.getSiblingFile (app.getFileName() + ".old").deleteRecursively();
       #else
        Platform::siblingWithTag (exe, ".old").deleteFile();
       #endif

        // Umzug vom alten Namen: Programs\Plugin Launcher bzw. Programs\Faderhaus -> Programs\Faderhaus\Faderhaus.exe,
        // damit Windows überall "Faderhaus" zeigt (Explorer, Startmenü, Verknüpfungen)
        if (moveToFaderhausFolder (exe, commandLine))
        {
            quit();
            return;
        }

        // Nach dem Umzug: warten, bis die alte Fassung beendet ist, dann ihren Ordner wegräumen
        if (commandLine.contains ("--after-move"))
        {
            const auto args = getCommandLineParameterArray();
            Platform::waitForProcessExit (args[args.indexOf ("--after-move") + 1].getIntValue(), 10000);
            for (auto& name : oldAppNames())
            {
                const auto oldFolder = exe.getParentDirectory().getSiblingFile (name);
                if (oldFolder != exe.getParentDirectory() && oldFolder.getChildFile (name + ".exe").deleteFile())
                {
                    oldFolder.getChildFile (name + ".old.exe").deleteFile();
                    oldFolder.getChildFile (name + ".new.exe").deleteFile();
                    if (oldFolder.getNumberOfChildFiles (File::findFilesAndDirectories) == 0)
                        oldFolder.deleteFile();
                }
            }
        }

        // Sammlung aufraeumen: --sampletidy <root> <plan.tsv> [--apply <undo.tsv>] (ohne --apply nur der Plan)
        if (commandLine.contains ("--sampletidy"))
        {
            const auto args = getCommandLineParameterArray();
            const int i = args.indexOf ("--sampletidy");
            const int a = args.indexOf ("--apply");
            runSampleTidy (File (args[i + 1]), File (args[i + 2]), a >= 0 ? File (args[a + 1]) : File());
            quit();
            return;
        }

        // Test: Verknüpfungen umstellen, nur in <ordner> (nie im echten Startmenü): --shortcuttest <ordner>
        if (commandLine.contains ("--shortcuttest"))
        {
            const auto args = getCommandLineParameterArray();
            const File dir (args[args.indexOf ("--shortcuttest") + 1]);
            const auto oldExe = dir.getChildFile ("Patchbay").getChildFile ("Patchbay.exe");
            const auto newExe = dir.getChildFile ("Faderhaus").getChildFile ("Faderhaus.exe");
            const auto links = dir.getChildFile ("links");
            links.createDirectory();
            oldExe.getParentDirectory().createDirectory();
            exe.copyFileTo (oldExe);
            exe.copyFileTo (newExe.getParentDirectory().getChildFile (newExe.getFileName()));
            Platform::createShortcut (oldExe, links.getChildFile ("Patchbay.lnk"), "Patchbay");
            dir.getChildFile ("Fremd.exe").replaceWithText ("x");
            Platform::createShortcut (dir.getChildFile ("Fremd.exe"), links.getChildFile ("Fremd.lnk"), "Fremd");

            const int changed = Platform::retargetShortcuts (oldExe, newExe, "Faderhaus", links);
            String report;
            report << "geaendert: " << changed << "\n"
                   << "Faderhaus.lnk da: " << (links.getChildFile ("Faderhaus.lnk").exists() ? "ja" : "nein") << "\n"
                   << "Patchbay.lnk weg: " << (! links.getChildFile ("Patchbay.lnk").exists() ? "ja" : "nein") << "\n"
                   << "Fremd.lnk unberuehrt: " << (links.getChildFile ("Fremd.lnk").exists() ? "ja" : "nein") << "\n";
            dir.getChildFile ("shortcuttest.txt").replaceWithText (report);
            quit();
            return;
        }

        // Test: Selbstinstallation in <ordner> (nie im echten Startmenü, ohne Registry): --installtest <ordner>
        if (commandLine.contains ("--installtest"))
        {
            const auto args = getCommandLineParameterArray();
            const File dir (args[args.indexOf ("--installtest") + 1]);
            setApplicationReturnValue (SelfInstall::runSelfTest (exe, getApplicationVersion(), dir.getChildFile ("installtest")) ? 0 : 1);
            quit();
            return;
        }

        // Genre-Cover prüfen: --genrecompare <eigene-beispiele> <bild.png> - Generator (links) gegen Handoff-SVG (rechts),
        // mittlere Abweichung je Kanal in <bild>.txt
        if (commandLine.contains ("--genrecompare"))
        {
            const auto args = getCommandLineParameterArray();
            const int i = args.indexOf ("--genrecompare");
            const File dir (args[i + 1]), target (args[i + 2]);
            const int W = 520, H = 208;
            const auto files = dir.findChildFiles (File::findFiles, false, "*.svg");
            Image sheet (Image::RGB, W * 2 + 30, (H + 20) * files.size() + 10, true, SoftwareImageType());
            Graphics sg (sheet);
            sg.fillAll (Colours::grey);
            String report;
            int row = 0;
            static const std::map<String, String> names { { "afro-house", "Afro House" }, { "ambient", "Ambient" }, { "breakbeat", "Breakbeat" },
                { "gospel", "Gospel" }, { "jazz", "Jazz" }, { "meine-beats", "Meine Beats" }, { "sonstiges", "Sonstiges" }, { "vocals", "Vocals" } };
            for (auto& f : files)
            {
                const auto stem = f.getFileNameWithoutExtension();
                const auto name = names.count (stem) ? names.at (stem) : stem;
                Image mine (Image::RGB, W, H, true, SoftwareImageType()), ref (Image::RGB, W, H, true, SoftwareImageType());
                { Graphics g (mine); fh::genrecover::paintCustom (g, name); }
                if (auto d = Drawable::createFromSVGFile (f)) { Graphics g (ref); d->draw (g, 1.0f); }   // wie paintCover: im Raum 520 x 208
                double diff = 0.0;
                for (int y = 0; y < H; ++y)
                    for (int x = 0; x < W; ++x)
                    {
                        const auto a = mine.getPixelAt (x, y), b = ref.getPixelAt (x, y);
                        diff += std::abs (a.getRed() - b.getRed()) + std::abs (a.getGreen() - b.getGreen()) + std::abs (a.getBlue() - b.getBlue());
                    }
                diff /= (double) W * H * 3.0;
                report << name << ": mittlere Abweichung " << String (diff, 2) << " von 255\n";
                const int y0 = 10 + row++ * (H + 20);
                sg.drawImageAt (mine, 10, y0);
                sg.drawImageAt (ref, W + 20, y0);
            }
            target.deleteFile();
            FileOutputStream out (target);
            PNGImageFormat().writeImageToStream (sheet, out);
            target.withFileExtension ("txt").replaceWithText (report);
            setApplicationReturnValue (0);
            quit();
            return;
        }

        // Logo-Vorschau: --logosheet <Resources-Ordner> <bild.png>
        if (commandLine.contains ("--logoexport"))
        {
            const auto args = getCommandLineParameterArray();
            const int i = args.indexOf ("--logoexport");
            exportLogos (File (args[i + 1]), File (args[i + 2]));
            quit();
            return;
        }

        if (commandLine.contains ("--logosheet"))
        {
            const auto args = getCommandLineParameterArray();
            const int i = args.indexOf ("--logosheet");
            renderLogoSheet (File (args[i + 1]), File (args[i + 2]));
            quit();
            return;
        }

        // Entwickler-Test: Einsortieren gegen eine vorhandene Sammlung pruefen (liest nur)
        if (commandLine.contains ("--sampletest"))
        {
            const auto args = getCommandLineParameterArray();
            const int i = args.indexOf ("--sampletest");
            runSampleTest (File (args[i + 1]), File (args[i + 2]));
            quit();
            return;
        }

        // Test von Preset Packs und Klangkarte, siehe PresetSelfTest.inc
        if (commandLine.contains ("--presettest"))
        {
            const auto args = getCommandLineParameterArray();
            const int i = args.indexOf ("--presettest");
            runPresetTest (File (args[i + 1].unquoted()), File (args[i + 2].unquoted()), args.size() > i + 3 ? File (args[i + 3].unquoted()) : File());
            return;
        }

        // Test der Soundpacks: --soundpacktest <ordner mit soundpacks.json> <bericht.txt> (Speicherort: <ordner>/library; ohne soundpacks.json die echte Liste)
        if (commandLine.contains ("--soundpacktest"))
        {
            const auto args = getCommandLineParameterArray();
            const int i = args.indexOf ("--soundpacktest");
            setApplicationReturnValue (runSoundPackTest (File (args[i + 1]), File (args[i + 2])) ? 0 : 1);
            quit();
            return;
        }

        // Test der Sprache: --langtest <ordner> (schreibt <ordner>/langtest.txt, fasst keine echten Einstellungen an)
        if (commandLine.contains ("--langtest"))
        {
            const auto args = getCommandLineParameterArray();
            setApplicationReturnValue (runLanguageTest (File (args[args.indexOf ("--langtest") + 1])) ? 0 : 1);
            quit();
            return;
        }

        // Test der Update-Quelle (offline): --sourcetest <ordner> [versions.json] -> <ordner>/sourcetest.txt
        if (commandLine.contains ("--sourcetest"))
        {
            const auto args = getCommandLineParameterArray();
            const int i = args.indexOf ("--sourcetest");
            setApplicationReturnValue (runSourceTest (File (args[i + 1]), args.size() > i + 2 ? File (args[i + 2]) : File()) ? 0 : 1);
            quit();
            return;
        }

        if (commandLine.contains ("--selftest"))
        {
            runInstallerSelfTest (commandLine);
            quit();
            return;
        }

        PropertiesFile::Options options;
        options.applicationName = "PluginLauncher";
        options.folderName = Platform::settingsFolder();
        if (const auto portable = Platform::portableDataFolder(); portable != File())
            options.folderName = portable.getFullPathName();
        options.filenameSuffix = ".settings";
        options.storageFormat = PropertiesFile::storeAsXML;

        // Startzeit messen: --starttimes <datei> [--profile <ordner>] - eigener Einstellungsordner (leer = erster Start),
        // keine Selbstinstallation; schreibt nach 12 s die Marken in <datei> und beendet sich
        const bool timingRun = commandLine.contains ("--starttimes");
        if (commandLine.contains ("--nostartscreen"))   // Messung zum Vergleich
            MainWindow::showStartScreen = false;
        if (timingRun)
        {
            const auto args = getCommandLineParameterArray();
            const int pi = args.indexOf ("--profile");
            if (pi >= 0)
                options.folderName = File (args[pi + 1].unquoted()).getFullPathName();   // absoluter Pfad ersetzt AppData\PluginLauncher
            const File out (args[args.indexOf ("--starttimes") + 1].unquoted());
            Timer::callAfterDelay (12000, [this, out]
            {
                out.replaceWithText (starttime::marks.joinIntoString ("\r\n") + "\r\n");
                quit();
            });

            // --startshots <ordner>: Bilder des echten Ablaufs (Vorschaubilder im Hintergrund): Home nach 4 s,
            // dann Produkte öffnen und nach 6,5 s noch ein Bild
            const int si = args.indexOf ("--startshots");
            if (si >= 0)
            {
                const File dir (args[si + 1].unquoted());
                const auto shoot = [this, dir] (const String& name)
                {
                    if (mainWindow == nullptr) return;
                    auto* c = mainWindow->content;
                    const auto image = c->createComponentSnapshot (c->getLocalBounds(), true, 1.0f);
                    const auto f = dir.getChildFile (name);
                    f.deleteFile();
                    FileOutputStream os (f);
                    PNGImageFormat().writeImageToStream (image, os);
                };
                Timer::callAfterDelay (4000, [this, shoot]
                {
                    shoot ("home.png");
                    if (mainWindow != nullptr)
                        mainWindow->content->showPage (LauncherComponent::Page::products);
                });
                Timer::callAfterDelay (6500, [shoot] { shoot ("products.png"); });
            }
        }
        appProperties.setStorageParameters (options);

        auto& props = *appProperties.getUserSettings();
        {
            const auto args = getCommandLineParameterArray();
            const int ti = args.indexOf ("--theme");
            ds::Theme::get().setMode (ds::Theme::modeFromString (ti >= 0 ? args[ti + 1] : props.getValue ("theme", "system")));

            // Sprache: gespeicherte Wahl (Standard "system"). Tests/Seitenbilder:
            //   --syslang de|en  tut so, als wäre Windows auf diese Sprache gestellt (ändert nichts am System)
            //   --lang system|en|de  Einstellung nur für diesen Start (wird nicht gespeichert)
            const int sl = args.indexOf ("--syslang");
            if (sl >= 0)
                lang::setSystemLanguageOverride (args[sl + 1]);
            const int li = args.indexOf ("--lang");
            lang::setMode (lang::modeFromString (li >= 0 ? args[li + 1] : props.getValue ("language", "system")));

            // Update-Quelle nur für diesen Start: --source public|private (sonst wie gebaut, siehe docs/go-live.md)
            const int si = args.indexOf ("--source");
            if (si >= 0)
                dist::setPublicOverride (args[si + 1] == "public" ? 1 : args[si + 1] == "private" ? 0 : -1);
        }
        const auto dataDir = props.getFile().getParentDirectory();
        dataDir.createDirectory();

        logger = std::make_unique<FileLogger> (dataDir.getChildFile ("PluginLauncher.log"),
                                               "Faderhaus " + getApplicationVersion(), 256 * 1024);
        Logger::setCurrentLogger (logger.get());
        starttime::mark ("Einstellungen und Protokoll bereit");

        // Test-Bilder: [--catalog datei.json] (statt vom Server) [--fldb Testordner] (FL-Datenbank-Kopie statt der echten)
        if (commandLine.contains ("--snapshot"))
        {
            const auto args = getCommandLineParameterArray();
            const auto value = [&args] (const char* key) { const int i = args.indexOf (key); return i >= 0 ? args[i + 1] : String(); };
            LauncherComponent::testRun = true;
            MainWindow::showStartScreen = false;
            // Sprache der Plugins nie in die echte gemeinsame Datei schreiben
            lang::setSharedSettingsFileOverride (File::getSpecialLocation (File::tempDirectory)
                                                     .getChildFile ("Faderhaus-Snapshot").getChildFile ("settings.json"));
            if (value ("--catalog").isNotEmpty()) LauncherComponent::catalogOverride = File (value ("--catalog"));
            if (value ("--fldb").isNotEmpty())    LauncherComponent::flDatabaseOverride = File (value ("--fldb"));
            if (value ("--index").isNotEmpty())   LauncherComponent::indexOverride = File (value ("--index"));
            if (value ("--news").isNotEmpty())    LauncherComponent::newsOverride = File (value ("--news"));
            if (value ("--packindex").isNotEmpty()) SoundPacks::indexOverride = File (value ("--packindex"));
            if (value ("--previews").isNotEmpty()) LauncherComponent::previewsOverride = File (value ("--previews"));
            pb::paint::previewCover = args.contains ("--previewcover");
        }

        if (! commandLine.contains ("--snapshot") && ! timingRun && handleDownloadedCopy (exe, commandLine, props))
        {
            quit();
            return;
        }

        starttime::mark ("vor dem Fenster");
        mainWindow = std::make_unique<MainWindow> (getApplicationName(), props, dataDir);

        if (! commandLine.contains ("--snapshot") && ! timingRun)
        {
            // Eigenen Pfad merken, damit Vocal Chain Faderhaus findet ("In Faderhaus öffnen") - nicht bei Test-Bildern
            props.setValue ("exePath", File::getSpecialLocation (File::currentExecutableFile).getFullPathName());
            openRequestedPage (commandLine);
            afterWindowInstallSteps (exe, commandLine, props);
        }

        // Test-Hilfe: [--theme light|dark] [--page products|studio|samples|help] [--height N] --snapshot bild.png
        if (commandLine.contains ("--snapshot"))
        {
            snapshotMode = true;
            const auto args = getCommandLineParameterArray();
            const auto value = [&args] (const char* key) { const int i = args.indexOf (key); return i >= 0 ? args[i + 1] : String(); };

            // --openafter / --shootafter <Sekunden>: wann geöffnet und wann das Bild gemacht wird
            const auto seconds = [&value] (const char* key, int standard) { const int n = value (key).getIntValue(); return 1000 * (n > 0 ? n : standard); };

            if (value ("--sampleroot").isNotEmpty())
                mainWindow->content->previewSamples (File (value ("--sampleroot")), value ("--samplepath"), File (value ("--sampleimport")));

            // --instrument "Name|Ordner|Plugin.vst3" (mehrere mit ;): Preset Packs füllen, nur im Test-Datenordner
            for (auto& entry : StringArray::fromTokens (value ("--instrument"), ";", ""))
                if (const auto parts = StringArray::fromTokens (entry, "|", ""); parts.size() >= 2)
                    mainWindow->content->getPresetsPage().addInstrument (parts[0], File (parts[1]), parts[2].isNotEmpty() ? File (parts[2]) : File());

            const auto pageName = value ("--page");
            if (pageName == "mine")    mainWindow->content->openProductsTab (ProductsPage::Tab::mine);
            if (pageName == "updates") mainWindow->content->openProductsTab (ProductsPage::Tab::updates);
            if (pageName == "collections") mainWindow->content->openProductsTab (ProductsPage::Tab::collections);
            if (pageName == "notinstalled") mainWindow->content->openNotInstalledProducts();
            if (value ("--collection").isNotEmpty()) mainWindow->content->filterProductsByCollection (value ("--collection"));
            mainWindow->content->showPage (pageName == "products" || pageName == "mine" || pageName == "updates" || pageName == "collections" || pageName == "notinstalled" ? LauncherComponent::Page::products
                                         : pageName == "studio"   ? LauncherComponent::Page::studio
                                         : pageName == "samples"  ? LauncherComponent::Page::samples
                                         : pageName == "presets"  ? LauncherComponent::Page::presets
                                         : pageName == "map"      ? LauncherComponent::Page::map
                                         : pageName == "help"     ? LauncherComponent::Page::help
                                         : pageName == "settings" ? LauncherComponent::Page::settings
                                         : pageName == "licenses" ? LauncherComponent::Page::licenses
                                                                  : LauncherComponent::Page::home);

            LauncherComponent::snapshotMode = true;
            mainWindow->content->setSize (value ("--width").getIntValue() > 0 ? value ("--width").getIntValue() : 1280,
                                          value ("--height").getIntValue() > 0 ? value ("--height").getIntValue() : 860);

            // --open bell | dialog[:id] | product:<id>[:menu] | menu:filter:<name> | menu:samples:<name> | help:<n> | vendor:<name>
            const auto open = value ("--open");
            if (open.isNotEmpty())
                Timer::callAfterDelay (seconds ("--openafter", 17), [this, open, exe, &props]
                {
                    if (mainWindow == nullptr) return;
                    // Dialoge der Selbstinstallation nur zeigen, nichts ausführen
                    if (open == "install")             offerInstall (exe, props, true);
                    else if (open == "install-newer")  offerInstalledIsNewer (exe, props, "9.9.9", true);
                    else if (open == "uninstall")      offerUninstall (true);
                    else if (open.startsWith ("shot:"))    // shot:<id>:light|dark - Vorschaubild wie per Punkt umschalten
                    {
                        pb::paint::chooseShot (open.fromFirstOccurrenceOf (":", false, false).upToLastOccurrenceOf (":", false, false), open.endsWith (":dark"));
                        mainWindow->content->repaint();
                    }
                    else if (open == "delete-download") offerDeleteDownload (Platform::downloadsFolder().getChildFile (Platform::exeName ("Faderhaus.exe")), true);
                    else mainWindow->content->snapshotOpen (open);
                });

            const File target (value ("--snapshot"));

            // --switchlang system|en|de: Sprache nach 6 s wie per Klick in den Einstellungen umstellen (Umschalten ohne Neustart)
            if (const auto switchTo = value ("--switchlang"); switchTo.isNotEmpty())
                Timer::callAfterDelay (6000, [this, switchTo]
                {
                    if (mainWindow != nullptr)
                        mainWindow->content->setLanguage (lang::modeFromString (switchTo));
                });

            // --flsort bericht.txt: "Jetzt einsortieren" durchspielen (nur mit --fldb Testordner oder echter Datenbank)
            if (const auto report = value ("--flsort"); report.isNotEmpty())
                Timer::callAfterDelay (4000, [this, report]
                {
                    if (mainWindow != nullptr)
                    {
                        const auto r = mainWindow->content->sortIntoFlStudio();
                        File (report).replaceWithText (r.summary() + "\r\n\r\n" + r.log.joinIntoString ("\r\n"));
                    }
                });

            // --sampleaddtest Name: "Ordner anlegen" wie per Klick durchspielen, Ergebnis in <bild>.txt
            if (const auto folderName = value ("--sampleaddtest"); folderName.isNotEmpty())
                Timer::callAfterDelay (5000, [this, folderName, target]
                {
                    if (mainWindow != nullptr)
                        mainWindow->content->getSamplesPage().selfTestAddFolder (folderName, [target] (const String& problem)
                        {
                            target.withFileExtension ("txt").replaceWithText (problem.isEmpty() ? String ("OK") : "FEHLER: " + problem);
                        });
                });

            // --perf bericht.txt: Zeichenzeiten messen (Scrollen, Hover, Fenstergröße) und Neuaufbauten zählen
            if (const auto perf = value ("--perf"); perf.isNotEmpty())
                Timer::callAfterDelay (10000, [this] { if (mainWindow != nullptr) mainWindow->content->startRebuildStormTest(); });
            if (const auto perf = value ("--perf"); perf.isNotEmpty())
                Timer::callAfterDelay (18000, [this, perf]
                {
                    if (mainWindow != nullptr)
                        File (perf).replaceWithText (mainWindow->content->runPerfTest());
                });

            Timer::callAfterDelay (seconds ("--shootafter", 20), [this, target, open, startScreen = pageName == "start"]
            {
                if (mainWindow != nullptr)
                {
                    auto* c = mainWindow->content;
                    if (open.contains ("menu"))
                        c->snapshotOpenMenu (open);
                    // --page start: der Startbildschirm in Fenstergröße
                    StartScreen start;
                    start.setSize (c->getWidth(), c->getHeight());
                    auto image = startScreen ? start.createComponentSnapshot (start.getLocalBounds(), true, 2.0f)
                                             : c->createComponentSnapshot (c->getLocalBounds(), true, 2.0f);
                    target.deleteFile();
                    FileOutputStream out (target);
                    PNGImageFormat().writeImageToStream (image, out);
                }
                quit();
            });
        }
    }

    void shutdown() override
    {
        PluginHelper::shutdownHelper();
        presetTest = nullptr;

        if (mainWindow != nullptr && ! snapshotMode)
            appProperties.getUserSettings()->setValue ("windowState", mainWindow->getWindowStateAsString());

        mainWindow = nullptr;
        appProperties.saveIfNeeded();
        appProperties.closeFiles();

        Logger::setCurrentLogger (nullptr);
        logger = nullptr;
        LookAndFeel::setDefaultLookAndFeel (nullptr);
    }

    void systemRequestedQuit() override { quit(); }

    void anotherInstanceStarted (const String& commandLine) override
    {
        // Eine neuere heruntergeladene Fassung will die installierte ersetzen: beenden, wenn gerade nichts läuft
        if (commandLine.contains ("--quit-for-install"))
        {
            if (mainWindow == nullptr || ! mainWindow->content->isBusy())
                systemRequestedQuit();
            return;
        }

        if (handleRemoveRequest (commandLine))
            return;

        if (mainWindow != nullptr && commandLine.contains ("--uninstall"))
        {
            mainWindow->setMinimised (false);
            mainWindow->toFront (true);
            offerUninstall (false);
            return;
        }

        if (mainWindow != nullptr)
        {
            mainWindow->setMinimised (false);
            mainWindow->toFront (true);
            openRequestedPage (commandLine);
        }
    }

    /** "--remove <id>": Deinstallieren eines Programms unter Windows-Einstellungen › Apps (Uninstall-Eintrag
        Faderhaus.<id>). Fenster nach vorn, dann dieselbe Rückfrage wie im Menü der Produktkarte. */
    bool handleRemoveRequest (const String& commandLine)
    {
        const auto args = StringArray::fromTokens (commandLine, true);
        const int i = args.indexOf ("--remove");
        if (i < 0 || mainWindow == nullptr)
            return false;

        const auto id = args[i + 1].unquoted();
        mainWindow->setMinimised (false);
        mainWindow->toFront (true);
        if (id.isNotEmpty())
            mainWindow->content->requestRemove (id);
        return true;
    }

    /** "--page settings" (z.B. aus Vocal Chain: "In Faderhaus öffnen") springt direkt auf die Seite. */
    void openRequestedPage (const String& commandLine)
    {
        const auto args = StringArray::fromTokens (commandLine, true);
        const int i = args.indexOf ("--page");
        if (i < 0 || mainWindow == nullptr)
            return;

        const auto name = args[i + 1].unquoted();
        if (name == "settings") mainWindow->content->showPage (LauncherComponent::Page::settings);
        if (name == "samples")  mainWindow->content->showPage (LauncherComponent::Page::samples);
        if (name == "presets")  mainWindow->content->showPage (LauncherComponent::Page::presets);
        if (name == "map")      mainWindow->content->showPage (LauncherComponent::Page::map);
        if (name == "studio")   mainWindow->content->showPage (LauncherComponent::Page::studio);
        if (name == "products") mainWindow->content->showPage (LauncherComponent::Page::products);
    }

private:
    //==============================================================================
    // Selbstinstallation (siehe SelfInstall.h)

    /** Vor dem Fenster: läuft eine heruntergeladene Kopie, ist schon eine Fassung installiert und muss nicht gefragt
        werden, wird hier ersetzt bzw. die installierte gestartet. True = diese Kopie beendet sich sofort. */
    bool handleDownloadedCopy (const File& exe, const String& commandLine, PropertiesFile& props)
    {
        const auto paths = SelfInstall::Paths::real();
        if (SelfInstall::isInstalledCopy (exe, paths) || Platform::portableDataFolder() != File())
            return false;

        const auto installed = SelfInstall::installedExe (paths);
        const bool running = Platform::isFileInUse (installed);
        const auto rest = commandLine.removeCharacters ("\r\n").trim();

        // Läuft die installierte und diese hier ist keine neuere: nur nach vorn holen (Befehlszeile geht mit)
        const auto bringInstalledToFront = [&]
        {
            if (running) Platform::launch (installed, rest);      // reicht an die laufende weiter
            else         SelfInstall::startAfterExit (installed, rest);
            return true;
        };

        // "Ohne Installation" gewählt: weiter so - außer die installierte läuft schon (nie zwei Faderhaus)
        if (props.getValue ("portableExe") == exe.getFullPathName())
            return running ? bringInstalledToFront() : false;

        switch (SelfInstall::classify (exe, getApplicationVersion(), paths))
        {
            case SelfInstall::Situation::isInstalled:
            case SelfInstall::Situation::notInstalled:
                return false;   // Dialog kommt nach dem Fenster

            case SelfInstall::Situation::sameVersion:
                Logger::writeToLog ("Selbstinstallation: gleiche Version installiert, starte " + installed.getFullPathName());
                return bringInstalledToFront();

            case SelfInstall::Situation::installedIsNewer:
                return running ? bringInstalledToFront() : false;   // sonst nachfragen (nach dem Fenster)

            case SelfInstall::Situation::replaceOlder:
            {
                if (running)
                {
                    Platform::launch (installed, "--quit-for-install");
                    for (int i = 0; i < 60 && Platform::isFileInUse (installed); ++i)
                        Thread::sleep (250);
                    if (Platform::isFileInUse (installed))
                    {
                        Logger::writeToLog ("Selbstinstallation: installierte Fassung ist beschäftigt, nicht ersetzt");
                        return bringInstalledToFront();
                    }
                }

                const auto error = SelfInstall::install (exe, false, getApplicationVersion(), paths);
                Logger::writeToLog ("Selbstinstallation: ersetze " + installed.getFullPathName() + (error.isEmpty() ? String (" - ok") : " - " + error));
                if (error.isNotEmpty())
                    return false;   // dann läuft eben diese Kopie
                SelfInstall::startAfterExit (installed, installedFromArg (exe) + (rest.isNotEmpty() ? " " + rest : String()));
                return true;
            }
        }
        return false;
    }

    static String installedFromArg (const File& exe) { return "--installed-from \"" + exe.getFullPathName() + "\""; }

    /** Nach dem Fenster: Uninstall-Eintrag pflegen, Dialoge (Installieren, Download löschen, Deinstallieren). */
    void afterWindowInstallSteps (const File& exe, const String& commandLine, PropertiesFile& props)
    {
        const auto paths = SelfInstall::Paths::real();

        if (SelfInstall::isInstalledCopy (exe, paths))
        {
            // Version/Pfad unter "Apps & Features" nachziehen (auch nach Selbst-Updates), alte Namen/Symbole der
            // Verknüpfungen (Patchbay, Plugin Launcher) -> Faderhaus. Erst nach dem Start: Registry und Verknüpfungen
            // brauchen Zeit, und das Fenster soll vorher stehen.
            // (nicht beim Deinstallieren: der Eintrag käme sonst zurück)
            if (! commandLine.contains ("--uninstall"))
                Timer::callAfterDelay (2500, [exe, version = getApplicationVersion()]
                {
                    SelfInstall::writeUninstallEntry (exe, version);
                    SelfInstall::refreshShortcuts (exe);
                });
            if (props.getValue ("portableExe").isNotEmpty())
                props.removeValue ("portableExe");

            if (commandLine.contains ("--uninstall"))
            {
                offerUninstall (false);
                return;
            }

            if (handleRemoveRequest (commandLine))
                return;

            const auto args = getCommandLineParameterArray();
            const int i = args.indexOf ("--installed-from");
            if (i >= 0)
            {
                const File download (args[i + 1].unquoted());
                if (download != exe && download.existsAsFile() && SelfInstall::isInDownloads (download))
                    offerDeleteDownload (download, false);
            }
            return;
        }

        if (props.getValue ("portableExe") == exe.getFullPathName() || Platform::portableDataFolder() != File())
            return;

        const auto situation = SelfInstall::classify (exe, getApplicationVersion(), paths);
        if (situation == SelfInstall::Situation::notInstalled)
            offerInstall (exe, props, false);
        else if (situation == SelfInstall::Situation::installedIsNewer)
            offerInstalledIsNewer (exe, props, Platform::getFileVersion (SelfInstall::installedExe (paths)), false);
    }

    /** Erster Start einer heruntergeladenen Kopie: "Faderhaus wird installiert nach … · Desktop-Verknüpfung · Installieren". */
    void offerInstall (const File& exe, PropertiesFile& props, bool showOnly)
    {
        const auto paths = SelfInstall::Paths::real();
        ConfirmDialog::Options o;
        o.title = L ("Faderhaus installieren", "Install Faderhaus");
        o.message = Platform::isMac ? L ("Faderhaus kommt in den Programme-Ordner. Updates kommen danach automatisch dorthin.",
                       "Faderhaus moves to the Applications folder. Updates then arrive there automatically.")
                  : Platform::isLinux ? L ("Faderhaus bekommt einen festen Platz auf diesem PC und einen Eintrag im Anwendungsmenü. Updates kommen danach automatisch dorthin. Admin-Rechte sind nicht nötig.",
                       "Faderhaus gets a permanent place on this PC and an entry in the applications menu. Updates then arrive there automatically. No admin rights needed.")
                  : L ("Faderhaus bekommt einen festen Platz auf diesem PC und einen Eintrag im Startmenü. Updates kommen danach automatisch dorthin. Admin-Rechte sind nicht nötig.",
                       "Faderhaus gets a permanent place on this PC and a Start menu entry. Updates then arrive there automatically. No admin rights needed.");
        // Pfad ab "AppData" (der volle passt nicht in die Zeile; der Benutzerordner sagt hier nichts)
       #if JUCE_MAC
        const auto folder = Platform::bundleOf (SelfInstall::installedExe (paths)).getFullPathName();
       #else
        const auto folder = SelfInstall::installedExe (paths).getParentDirectory().getFullPathName();
       #endif
        const int cut = folder.indexOfIgnoreCase ("\\AppData\\");
        o.paths = { { L ("Ziel", "Location"), cut > 0 ? L ("…", "…") + folder.substring (cut) : folder } };
        if (! Platform::isMac)
            o.checkText = L ("Verknüpfung auf dem Desktop", "Desktop shortcut");
        o.checked = Platform::isWindows;   // viele Linux-Desktops zeigen keine Symbole
        o.confirmText = L ("Installieren", "Install");
        o.cancelText = L ("Ohne Installation starten", "Run without installing");
        o.dangerous = false;
        o.focusConfirm = true;

        mainWindow->content->ask (o, [this, exe, &props, showOnly] (bool install, bool desktop)
        {
            if (showOnly)
                return;
            if (! install)
            {
                props.setValue ("portableExe", exe.getFullPathName());   // nicht mehr fragen
                return;
            }
            installAndRestart (exe, desktop);
        });
    }

    /** Installierte Fassung ist neuer als diese heruntergeladene: nachfragen. */
    void offerInstalledIsNewer (const File& exe, PropertiesFile& props, const String& installedVersion, bool showOnly)
    {
        ConfirmDialog::Options o;
        o.title = L ("Neuere Version installiert", "Newer version installed");
        o.message = L ("Auf diesem PC ist schon Faderhaus ", "Faderhaus ") + installedVersion
                  + L (" installiert. Diese Datei ist Version ", " is already installed on this PC. This file is version ") + getApplicationVersion()
                  + L (". Normalerweise startest du einfach die installierte.", ". Usually you just start the installed one.");
        o.confirmText = L ("Installierte starten", "Start installed");
        o.cancelText = L ("Durch diese ersetzen", "Replace with this one");
        o.dangerous = false;
        o.focusConfirm = true;

        mainWindow->content->ask (o, [this, exe, showOnly] (bool startInstalled, bool)
        {
            if (showOnly)
                return;
            if (startInstalled)
            {
                SelfInstall::startAfterExit (SelfInstall::installedExe (SelfInstall::Paths::real()), {});
                quit();
                return;
            }
            installAndRestart (exe, false);
        });
        ignoreUnused (props);
    }

    void installAndRestart (const File& exe, bool desktop)
    {
        const auto paths = SelfInstall::Paths::real();
        const auto error = SelfInstall::install (exe, desktop, getApplicationVersion(), paths);
        Logger::writeToLog ("Selbstinstallation: " + (error.isEmpty() ? String ("ok") : error));
        if (error.isNotEmpty())
        {
            ConfirmDialog::Options o;
            o.title = L ("Installation fehlgeschlagen", "Installation failed");
            o.message = error;
            o.note = L ("Faderhaus läuft so lange ohne Installation weiter.", "Faderhaus keeps running without installation.");
            o.cancelText = "OK";
            mainWindow->content->ask (o, {});
            return;
        }
        SelfInstall::startAfterExit (SelfInstall::installedExe (paths), installedFromArg (exe));
        quit();
    }

    /** Nach der Installation: heruntergeladene Datei in den Papierkorb? */
    void offerDeleteDownload (const File& download, bool showOnly)
    {
        ConfirmDialog::Options o;
        o.title = L ("Faderhaus ist installiert", "Faderhaus is installed");
        o.message = Platform::isMac ? L ("Du findest Faderhaus jetzt im Programme-Ordner. Die heruntergeladene Datei brauchst du nicht mehr.",
                       "You'll find Faderhaus in the Applications folder now. You no longer need the downloaded file.")
                  : Platform::isLinux ? L ("Du findest Faderhaus jetzt im Anwendungsmenü. Die heruntergeladene Datei brauchst du nicht mehr.",
                       "You'll find Faderhaus in the applications menu now. You no longer need the downloaded file.")
                  : L ("Du findest Faderhaus jetzt im Startmenü. Die heruntergeladene Datei brauchst du nicht mehr.",
                       "You'll find Faderhaus in the Start menu now. You no longer need the downloaded file.");
        o.paths = { { L ("Datei", "File"), download.getFileName() } };
        o.confirmText = L ("In den Papierkorb", ! Platform::isWindows ? "Move to Trash" : "Move to Recycle Bin");
        o.cancelText = L ("Behalten", "Keep");
        o.dangerous = false;
        o.focusConfirm = true;
        mainWindow->content->ask (o, [download, showOnly] (bool remove, bool)
        {
           #if JUCE_MAC
            if (remove && ! showOnly)
                Platform::bundleOf (download).moveToTrash();
           #else
            if (remove && ! showOnly)
                download.moveToTrash();
           #endif
        });
    }

    /** "Deinstallieren" unter Apps & Features: alles, was Faderhaus installiert hat, und Faderhaus selbst. */
    void offerUninstall (bool showOnly)
    {
        ConfirmDialog::Options o;
        o.title = L ("Faderhaus deinstallieren?", "Uninstall Faderhaus?");
        o.message = L ("Entfernt Faderhaus und alle Plugins und Apps, die Faderhaus installiert hat. Deine Einstellungen, Presets und Sounds bleiben erhalten.",
                       "Removes Faderhaus and all plugins and apps it installed. Your settings, presets and sounds are kept.");
        o.note = L ("Das lässt sich nicht rückgängig machen. Projekte, die diese Plugins nutzen, öffnen sich danach ohne sie.",
                    "This can't be undone. Projects using these plugins will open without them.");
        o.confirmText = L ("Deinstallieren", "Uninstall");
        mainWindow->content->ask (o, [this, showOnly] (bool ok, bool)
        {
            if (ok && ! showOnly)
                uninstallWhenReady (0);
        });
    }

    /** Wartet, bis der Katalog geladen ist und nichts mehr läuft (höchstens ~20 s), dann alles entfernen. */
    void uninstallWhenReady (int attempt)
    {
        if (mainWindow == nullptr)
            return;
        auto* c = mainWindow->content;
        if ((! c->hasCatalog() || c->isBusy()) && attempt < 40)
        {
            Timer::callAfterDelay (500, [this, attempt] { uninstallWhenReady (attempt + 1); });
            return;
        }
        Logger::writeToLog ("Deinstallation: " + String (c->getInstalledCount()) + " Produkte" + (c->hasCatalog() ? String() : String (" (Katalog nicht geladen)")));
        c->uninstallEverything();
        SelfInstall::removeApp (File::getSpecialLocation (File::currentExecutableFile), SelfInstall::Paths::real());
        quit();
    }

    /** Plan schreiben (von \t nach \t Bereich) und mit undo != {} ausführen; undo bekommt (jetzt \t vorher) je Zeile. */
    void runSampleTidy (const File& root, const File& planFile, const File& undoFile)
    {
        const auto moves = SampleLibrary::planTidy (root);
        const auto rel = [&root] (const File& f) { return f.getRelativePathFrom (root); };

        String plan;
        std::map<String, int> groups;   // "alter Ordner -> neuer Ordner"
        for (auto& m : moves)
        {
            plan << rel (m.from) << "\t" << rel (m.to) << "\t" << m.area << "\n";
            groups[rel (m.from.getParentDirectory()) + "  ->  " + rel (m.to.getParentDirectory())]++;
        }
        String summary;
        summary << moves.size() << " Dateien\n\n";
        for (auto& [g, n] : groups)
            summary << String (n).paddedLeft (' ', 5) << "  " << g << "\n";
        planFile.replaceWithText (plan);
        planFile.withFileExtension ("summary.txt").replaceWithText (summary);

        if (undoFile == File())
            return;

        String undo;
        int moved = 0, failed = 0;
        std::set<String> sourceDirs;
        for (auto& m : moves)
        {
            if (! m.from.existsAsFile() || m.to.exists() || ! m.to.getParentDirectory().createDirectory().wasOk()
                || ! m.from.moveFileTo (m.to))
            {
                ++failed;
                undo << "#FEHLER\t" << m.from.getFullPathName() << "\t" << m.to.getFullPathName() << "\n";
                continue;
            }
            ++moved;
            undo << m.to.getFullPathName() << "\t" << m.from.getFullPathName() << "\n";
            for (auto d = m.from.getParentDirectory(); d != root && d.isAChildOf (root); d = d.getParentDirectory())
                sourceDirs.insert (d.getFullPathName());
            undoFile.replaceWithText (undo);   // nach jeder Datei, damit es auch bei Abbruch stimmt
        }

        // Leer gewordene Ordner entfernen (tiefste zuerst), nur leere
        int removed = 0;
        std::vector<String> dirs (sourceDirs.begin(), sourceDirs.end());
        std::sort (dirs.begin(), dirs.end(), [] (const String& x, const String& y) { return x.length() > y.length(); });
        for (auto& d : dirs)
            if (File dir (d); dir.isDirectory() && dir.getNumberOfChildFiles (File::findFilesAndDirectories | File::ignoreHiddenFiles) == 0
                              && dir.getNumberOfChildFiles (File::findFilesAndDirectories) == 0 && dir.deleteFile())
            {
                ++removed;
                undo << "#ORDNER\t" << d << "\n";
            }

        undo << "#ERGEBNIS\t" << moved << " verschoben, " << failed << " Fehler, " << removed << " leere Ordner entfernt\n";
        undoFile.replaceWithText (undo);
    }

    /** Laden, Abbrechen, beschädigter Download, Aktualisieren und Entfernen in einem Testordner. Die Liste enthält das Pack
        "test-pack" in zwei Versionen (test-pack und test-pack-neu), "kaputt" mit falscher Prüfsumme, "ausbruch" mit einem Pfad nach außen und "fremd" mit fremder Adresse. */
    bool runSoundPackTest (const File& dir, const File& report)
    {
        String log;
        int failed = 0;
        const auto check = [&] (const char* what, bool ok, const String& detail = {}) { log << (ok ? "ok      " : "FEHLER  ") << String::fromUTF8 (what) << " " << detail << "\n"; if (! ok) ++failed; };

        const auto root = dir.getChildFile ("library");
        root.deleteRecursively();

        // Ohne soundpacks.json im Ordner: die echte Liste aus dem Netz, jedes Pack und jede Hörprobe laden
        if (! dir.getChildFile ("soundpacks.json").existsAsFile())
        {
            std::vector<SoundPacks::Pack> online;
            const auto list = SoundPacks::fetch (online);
            check ("Liste aus dem Netz:", list.ok && ! online.empty(), String (online.size()) + " Packs " + list.error);
            for (auto& p : online)
            {
                root.createDirectory();
                const auto in = SoundPacks::install (root, p, [] (float) { return true; });
                const int sounds = root.findChildFiles (File::findFiles, true, "*.wav").size();
                File preview;
                const auto listen = SoundPacks::fetchPreview (p, preview);
                check ("Pack aus dem Netz:", in.ok && sounds == p.sounds && listen.ok && preview.getSize() > 10000,
                       p.name + ", " + String (sounds) + " Sounds " + in.error + listen.error);
                root.deleteRecursively();   // nicht über den Papierkorb, dort lägen sonst alle Sounds
            }
            log << (failed == 0 ? "ALLES OK" : String (failed) + " FEHLER") << "\n";
            report.replaceWithText (log);
            return failed == 0;
        }

        const auto own = root.getChildFile ("Trap/Hat/eigener.wav");   // eigene Sammlung mit eigenem Ordnernamen
        own.create();
        own.replaceWithText ("eigene Datei");
        const auto count = [&root] { return root.findChildFiles (File::findFiles, true, "*.wav").size(); };
        const auto data = root.getChildFile (".faderhaus");

        SoundPacks::indexOverride = dir.getChildFile ("soundpacks.json");
        std::vector<SoundPacks::Pack> packs;
        check ("Liste lesen", SoundPacks::fetch (packs).ok);
        const auto pack = [&packs] (const String& id) -> const SoundPacks::Pack*
        {
            for (auto& p : packs) if (p.id == id) return &p;
            return nullptr;
        };
        check ("fremde Adresse abgelehnt", pack ("fremd") == nullptr);
        const auto *v1 = pack ("test-pack"), *v2raw = pack ("test-pack-neu"), *bad = pack ("kaputt");
        if (v1 == nullptr || v2raw == nullptr || bad == nullptr)
        {
            check ("Testpacks da", false);
            report.replaceWithText (log);
            return false;
        }
        auto v2 = *v2raw;
        v2.id = v1->id;

        const auto go = [] (float) { return true; };
        check ("beschädigter Download abgelehnt", ! SoundPacks::install (root, *bad, go).ok && count() == 1 && ! data.exists());
        if (const auto* evil = pack ("ausbruch"))
            check ("ZIP mit Pfad nach außen abgelehnt", ! SoundPacks::install (root, *evil, go).ok && count() == 1 && dir.findChildFiles (File::findFiles, true, "boese.wav").isEmpty());
        check ("Abbrechen lässt nichts zurück", ! SoundPacks::install (root, *v1, [] (float p) { return p < 0.5f; }).ok && count() == 1 && ! data.exists());

        const auto r1 = SoundPacks::install (root, *v1, go);
        check ("laden", r1.ok && SoundPacks::installedVersion (root, v1->id) == v1->version, r1.error);
        const auto hat = root.getChildFile ("Trap/Hat").getChildFile (v1->name);
        check ("vorhandener Ordner Hat benutzt", hat.isDirectory() && ! root.getChildFile ("Trap/Hi Hats").exists());
        check ("eigene Datei unverändert", own.loadFileAsString() == "eigene Datei");
        const auto kicks = root.getChildFile ("Trap/Kicks").getChildFile (v1->name);
        check ("Kick da", kicks.getChildFile ("Kick A.wav").existsAsFile());
        const int sounds = count();

        check ("nochmal laden verdoppelt nichts", SoundPacks::install (root, *v1, go).ok && count() == sounds);

        kicks.getChildFile ("Kick A.wav").replaceWithText ("vom Benutzer bearbeitet");
        check ("Aktualisieren", SoundPacks::install (root, v2, go).ok && SoundPacks::installedVersion (root, v1->id) == v2.version);
        check ("bearbeiteter Sound bleibt", kicks.getChildFile ("Kick A.wav").loadFileAsString() == "vom Benutzer bearbeitet");
        check ("alter Sound weg, neuer da", ! root.getChildFile ("Trap/Snares").exists() && root.getChildFile ("Trap/Claps").getChildFile (v1->name).getChildFile ("Clap A.wav").existsAsFile());

        // Absturz mitten im Aktualisieren: zur Seite gelegter Sound kommt zurück
        const auto clap = root.getChildFile ("Trap/Claps").getChildFile (v1->name).getChildFile ("Clap A.wav");
        const auto aside = data.getChildFile ("temp-test-pack/old").getChildFile (clap.getRelativePathFrom (root));
        aside.getParentDirectory().createDirectory();
        clap.moveFileTo (aside);
        SoundPacks::install (root, *bad, go);
        check ("nach Absturz wiederhergestellt", ! SoundPacks::install (root, v2, [] (float) { return false; }).ok && clap.existsAsFile());

        const auto r2 = SoundPacks::remove (root, v1->id);
        check ("entfernen", r2.ok && SoundPacks::installedVersion (root, v1->id).isEmpty(), r2.error);
        check ("eigene und bearbeitete Datei bleiben, sonst alles weg", count() == 2 && own.existsAsFile() && ! data.exists() && ! root.getChildFile ("Trap/Claps").exists());

        // Weitere Packs der Liste (z. B. die echten): laden, Sounds zählen, wieder entfernen
        for (auto& p : packs)
        {
            if (StringArray { "test-pack", "test-pack-neu", "ausbruch", "kaputt" }.contains (p.id)) continue;
            const int before = count();
            const auto in = SoundPacks::install (root, p, go);
            const int added = count() - before;
            const auto out = SoundPacks::remove (root, p.id);
            check ("Pack laden und entfernen:", in.ok && added == p.sounds && out.ok && count() == before, p.name + ", " + String (added) + " Sounds " + in.error + out.error);
        }

        log << (failed == 0 ? "ALLES OK" : String (failed) + " FEHLER") << "\n";
        report.replaceWithText (log);
        return failed == 0;
    }

    void runSampleTest (const File& root, const File& report)
    {
        int total = 0, correct = 0, unknown = 0, wrong = 0;
        std::map<String, int> wrongGroups, unknownGroups;
        std::map<String, String> firstExample;

        for (auto& genre : SampleLibrary::scan (root))
        {
            StringArray areas;
            for (auto& a : genre.areas) areas.add (a.name);

            for (auto& a : genre.areas)
                for (auto& f : SampleLibrary::soundsIn (a.folder))
                {
                    if (SampleLibrary::isMidi (f) && genre.name == "Extras") continue;   // 12.000 MIDI-Dateien verzerren nur
                    ++total;
                    const auto std = SampleLibrary::classify (f, a.folder);   // nur Name + Unterordner, nicht der echte Bereich
                    const auto target = SampleLibrary::matchExistingArea (std, areas, f.getFileName());

                    const auto where = genre.name + "/" + a.name;
                    if (std.isEmpty())
                    {
                        ++unknown;
                        unknownGroups[where]++;
                        if (! firstExample.count (where)) firstExample[where] = f.getFileName();
                    }
                    else if (target == a.name) ++correct;
                    else
                    {
                        ++wrong;
                        const auto key = where + "  ->  " + std + " -> " + (target.isEmpty() ? String ("(neu)") : target);
                        wrongGroups[key]++;
                        if (! firstExample.count (key)) firstExample[key] = f.getFileName();
                    }
                }
        }

        const auto sorted = [&firstExample] (const std::map<String, int>& m)
        {
            std::vector<std::pair<int, String>> v;
            for (auto& [k, n] : m) v.push_back ({ n, String (n).paddedLeft (' ', 5) + "  " + k + "   z.B. " + firstExample[k] });
            std::sort (v.begin(), v.end(), [] (auto& x, auto& y) { return x.first > y.first; });
            StringArray out;
            for (auto& e : v) out.add (e.second);
            return out.joinIntoString ("\n");
        };

        String r;
        r << "Dateien: " << total << "\nrichtig: " << correct << "\nfalsch: " << wrong << "\nunbekannt: " << unknown
          << "\n\nFALSCH:\n" << sorted (wrongGroups) << "\n\nUNBEKANNT:\n" << sorted (unknownGroups);
        report.replaceWithText (r);
    }

private:
    /** Update-Quelle ohne Netz prüfen: Katalog (Faderhaus-vst), Schalter, Index und Neuigkeiten.
        Mit einer versions.json (z.B. von tools/update-index.ps1) auch: findet jedes Produkt seine Release-Dateien? */
    static bool runSourceTest (const File& outDir, const File& versionsFile)
    {
        outDir.createDirectory();
        String report;
        bool allOk = true;
        const auto check = [&] (bool ok, const String& what)
        {
            report << (ok ? "[ OK ] " : "[FAIL] ") << what << "\n";
            allOk = allOk && ok;
        };

        report << "Gebaut: " << (dist::builtPublic() ? "oeffentlich (Faderhaus-vst, ohne Token)" : "privat (altes Konto, mit Token)") << "\n\n";

        // Katalog
        const auto products = Catalog::parse (Catalog::builtInJson());
        check (! products.empty(), "Katalog lesbar: " + String ((int) products.size()) + " Produkte");

        // Vorschaubilder/Logos: nach einem Plugin-Update neu laden (Version in <datei>.ver)
        {
            const auto dir = outDir.getChildFile ("cachever");
            dir.deleteRecursively();
            const auto png = dir.getChildFile ("fh-test.png");
            dir.createDirectory();
            png.replaceWithText ("x");
            const bool noMarker = LauncherComponent::cacheVersionOutdated (png, "0.1.0");
            LauncherComponent::markCacheVersion (png, "0.1.0");
            const bool same = ! LauncherComponent::cacheVersionOutdated (png, "0.1.0");
            const bool newer = LauncherComponent::cacheVersionOutdated (png, "0.2.0");
            const bool unknown = ! LauncherComponent::cacheVersionOutdated (png, {});
            check (noMarker && same && newer && unknown, "Vorschaubild wird bei neuer Produktversion neu geladen (ohne Marke, gleich, neuer, unbekannt)");
            dir.deleteRecursively();
        }
        if (products.empty())
        {
            outDir.getChildFile ("sourcetest.txt").replaceWithText (report);
            return false;
        }
        int orgRepos = 0, privateRepos = 0;
        for (auto& p : products)
        {
            if (p.repo.startsWith (String (dist::org) + "/")) ++orgRepos;   // Repo-Name darf von der id abweichen (fh-gain zu pb-gain)
            if (p.privateRepo.isNotEmpty()) ++privateRepos;
        }
        check (orgRepos == (int) products.size(), "jedes repo liegt in Faderhaus-vst: " + String (orgRepos) + "/" + String ((int) products.size()));
        if (! dist::builtPublic())
            check (privateRepos == (int) products.size(), "bis zum Go-live: privateRepo gesetzt");

        // "Bald verfügbar" (Vocal Chain, Audio Splitter bis zur Überarbeitung): kein Download, Installation bleibt erkannt
        {
            int soon = 0;
            auto soonProducts = products;
            for (auto& p : soonProducts)
                p.comingSoon = (p.id == "vocal-chain");   // Mechanik an einem Produkt prüfen; im Katalog ist zum Go-live keins "bald verfügbar"
            for (auto& p : soonProducts)
                if (p.comingSoon)
                {
                    ++soon;
                    ProductEntry e;
                    e.product = p;
                    GitHub::Release r;
                    r.version = "99.0.0";
                    e.release = r;
                    const auto notInstalled = e.primaryAction();
                    e.installed.app = true;
                    e.installed.version = "1.0.0";
                    e.installed.launchable = File::getSpecialLocation (File::currentExecutableFile);
                    const auto installed = e.primaryAction();
                    check (! notInstalled.enabled && ! e.hasUpdate() && installed.enabled && installed.text == L ("Starten", "Launch"),
                           p.name + ": bald verfügbar, ohne Download; installiert startbar, kein Update");
                }
            check (soon == 1, "bald verfügbar: Mechanik an " + String (soon) + " Produkt geprüft");
            check (std::none_of (products.begin(), products.end(), [] (const Product& p)
                                 { return p.comingSoon && (p.id == "vocal-chain" || p.id == "audio-splitter"); }),
                   "Go-live: Vocal Chain und Audio Splitter nicht mehr \"bald verfügbar\"");
        }

        // Schalter
        dist::setPublicOverride (0);
        const auto& first = products.front();
        check (dist::launcherRepo() == String (dist::privateRepo) && dist::repoOf (first) == (first.privateRepo.isNotEmpty() ? first.privateRepo : first.repo), "privat: alte Repos");
        dist::setPublicOverride (1);
        check (dist::launcherRepo() == "Faderhaus-vst/faderhaus" && dist::repoOf (first) == first.repo, "oeffentlich: Faderhaus-vst");
        check (dist::issuesUrl() == "https://github.com/Faderhaus-vst/faderhaus/issues" && dist::profileUrl() == "https://github.com/Faderhaus-vst",
               "oeffentlich: Links auf die Organisation");
        check (dist::rawUrl ("Faderhaus-vst/pb-eq", "Resources/PB logo.svg") == "https://raw.githubusercontent.com/Faderhaus-vst/pb-eq/main/Resources/PB%20logo.svg",
               "Rohdatei-URL (Leerzeichen kodiert)");
        dist::setPublicOverride (-1);
        check (dist::isPublic() == dist::builtPublic(), "ohne Override: wie gebaut");

        // versions.json
        const String sample = R"({ "format": 1, "generated": "2026-11-23T12:00:00Z", "products": [
            { "id": "pb-eq", "version": "v1.2.0", "date": "2026-11-20T10:00:00Z", "url": "https://github.com/Faderhaus-vst/pb-eq/releases/tag/v1.2.0",
              "notes": "Neue Kurven", "notes_en": "New curves",
              "assets": [ { "name": "PB.EQ.vst3.zip", "size": 1234, "url": "https://github.com/Faderhaus-vst/pb-eq/releases/download/v1.2.0/PB.EQ.vst3.zip" },
                          { "name": "evil.zip", "url": "https://example.com/evil.zip" } ] },
            { "id": "pb-gain", "version": "1.0.0", "notes": "Nur Deutsch", "assets": [] },
            { "id": "faderhaus", "version": "9.9.9", "assets": [ { "name": "Faderhaus.exe", "url": "https://github.com/Faderhaus-vst/faderhaus/releases/download/v9.9.9/Faderhaus.exe" },
                { "name": "Faderhaus-Linux.tar.gz", "url": "https://github.com/Faderhaus-vst/faderhaus/releases/download/v9.9.9/Faderhaus-Linux.tar.gz" } ] },
            { "id": "", "version": "1.0.0" } ] })";

        lang::setMode (lang::Mode::english);
        PublicIndex::Index index;
        String error;
        check (PublicIndex::parseVersions (sample, index, &error) && index.releases.size() == 3, "versions.json lesbar (3 gueltige Eintraege)");
        const auto* eq = index.find ("pb-eq");
        const auto* eqAsset = eq != nullptr ? eq->findAsset ("PB.EQ.vst3.zip") : nullptr;
        check (eq != nullptr && eq->version == "1.2.0" && eq->tag == "v1.2.0" && eq->localNotes() == "New curves", "Version ohne v, Notizen Englisch");
        check (eq != nullptr && eq->assets.size() == 1 && eqAsset != nullptr && eqAsset->apiUrl.isEmpty() && eqAsset->size == 1234
                   && eqAsset->downloadUrl.startsWith ("https://github.com/Faderhaus-vst/pb-eq/releases/download/"),
               "Download direkt (ohne API), fremder Server verworfen");
        check (index.find ("pb-gain") != nullptr && index.find ("pb-gain")->localNotes() == "Nur Deutsch", "ohne notes_en: Deutsch");
        const auto* self = index.find (dist::launcherId);
        check (self != nullptr && self->findAsset (LauncherComponent::launcherAsset) != nullptr
                   && GitHub::compareVersions (self->version, JUCE_APPLICATION_VERSION_STRING) > 0,
               "Faderhaus selbst: Faderhaus.exe, neuere Version erkannt");
        lang::setMode (lang::Mode::german);
        PublicIndex::Index indexDe;
        PublicIndex::parseVersions (sample, indexDe);
        check (indexDe.find ("pb-eq") != nullptr && indexDe.find ("pb-eq")->localNotes() == "Neue Kurven", "Notizen Deutsch");
        lang::setMode (lang::Mode::english);
        check (indexDe.find ("pb-eq") != nullptr && indexDe.find ("pb-eq")->localNotes() == "New curves",
               "Sprachwechsel: dieselben Daten zeigen sofort Englisch");
        lang::setMode (lang::Mode::german);

        // Release-Text teilen (Format der Faderhaus-vst-Releases: Englisch, dann "**Deutsch:** ...")
        {
            String de, en;
            GitHub::splitNotes ("FH Bass Control v0.1.0\r\n\r\n- Faderhaus logo in the header\r\n- Wooden side panels\r\n\r\n"
                                "**Deutsch:** Faderhaus-Marke im Kopf, Holzrahmen.", "0.1.0", de, en);
            check (en == "- Faderhaus logo in the header\n- Wooden side panels" && de == "Faderhaus-Marke im Kopf, Holzrahmen.",
                   "Release-Text geteilt, Titelzeile weg (en: " + en.quoted() + ", de: " + de.quoted() + ")");
            GitHub::splitNotes ("Microwave 1.1.2\n\n- Neuer Name", "1.1.2", de, en);
            check (en == "- Neuer Name" && de == en, "ohne deutschen Teil: beide Sprachen derselbe Text");
            GitHub::splitNotes ("- Fixes\n\n**Deutsch:**\n- Korrekturen\n- Mehr", "2.0.0", de, en);
            check (en == "- Fixes" && de == "- Korrekturen\n- Mehr", "deutscher Teil über mehrere Zeilen");
        }
        check (! PublicIndex::parseVersions ("{ kaputt", indexDe) && ! PublicIndex::parseVersions (R"({"products":[]})", indexDe),
               "kaputte oder leere versions.json wird abgelehnt");

        // news.json
        lang::setMode (lang::Mode::english);
        const auto news = PublicIndex::parseNews (R"({ "items": [
            { "date": "2026-11-23", "product": "pb-eq", "title": "Neu", "title_en": "New", "text": "Text", "text_en": "Text EN", "url": "https://faderhaus.example/neu" },
            { "date": "2026-11-22", "title": "Ohne Link", "url": "http://unsicher" },
            { "title": "Ohne Datum" } ] })");
        check (news.size() == 2 && news[0].localTitle() == "New" && news[0].localText() == "Text EN" && news[0].productId == "pb-eq", "news.json: Englisch, Produkt");
        check (news.size() == 2 && news[1].localTitle() == "Ohne Link" && news[1].url.isEmpty(), "news.json: nur https-Links, Rueckfall Deutsch, ohne Datum verworfen");
        lang::setMode (lang::Mode::german);
        check (news.size() == 2 && news[0].localTitle() == "Neu" && news[0].localText() == "Text", "news.json: nach Sprachwechsel Deutsch");
        lang::setMode (lang::Mode::system);

        // Echte versions.json (optional, z.B. nach tools/update-index.ps1)
        if (versionsFile != File())
        {
            PublicIndex::Index real;
            String err;
            const bool ok = PublicIndex::parseVersions (versionsFile.loadFileAsString(), real, &err);
            check (ok, "versions.json " + versionsFile.getFileName() + (ok ? String() : ": " + err));
            for (auto& p : products)
            {
                const auto* rel = real.find (p.id);
                if (rel == nullptr)
                {
                    report << "[ -- ] " << p.id << ": noch kein Release\n";
                    continue;
                }
                StringArray missing;
                for (auto* part : { &p.app, &p.vst3, &p.standalone })
                    if (part->isUsed() && rel->findAsset (part->asset) == nullptr)
                        missing.add (part->asset);
                check (missing.isEmpty(), p.id + " " + rel->version + (missing.isEmpty() ? String() : ": fehlt " + missing.joinIntoString (", ")));
            }
            const auto* realSelf = real.find (dist::launcherId);
            check (realSelf != nullptr && realSelf->findAsset (LauncherComponent::launcherAsset) != nullptr, "Faderhaus selbst mit " + String (LauncherComponent::launcherAsset));
        }

        report << "\n" << (allOk ? "ALLES OK" : "FEHLER") << "\n";
        outDir.getChildFile ("sourcetest.txt").replaceWithText (report);
        return allOk;
    }

    static bool runLanguageTest (const File& outDir)
    {
        outDir.createDirectory();
        String report;
        bool allOk = true;
        const auto check = [&] (bool ok, const String& what)
        {
            report << (ok ? "[ OK ] " : "[FAIL] ") << what << "\n";
            allOk = allOk && ok;
        };

        // Systemsprache (über den Override simuliert, nicht über Windows)
        lang::setMode (lang::Mode::system);
        lang::setSystemLanguageOverride ("de");
        check (lang::isGerman() && L ("Einstellungen", "Settings") == "Einstellungen", "System Deutsch -> Deutsch");
        lang::setSystemLanguageOverride ("en");
        check (lang::isEnglish() && L ("Einstellungen", "Settings") == "Settings", "System Englisch -> Englisch");
        lang::setSystemLanguageOverride ("fr");
        check (lang::isEnglish(), "System Franzoesisch -> Englisch");
        lang::setMode (lang::Mode::german);
        check (lang::isGerman(), "fest Deutsch auf englischem System");
        lang::setSystemLanguageOverride ("de");
        lang::setMode (lang::Mode::english);
        check (lang::isEnglish(), "fest Englisch auf deutschem System");
        check (L ("Schließen", "Close") == "Close" && (lang::setMode (lang::Mode::german), L ("Schließen", "Close") == String::fromUTF8 ("Schließen")),
               "Umlaute bleiben erhalten");
        for (auto m : { lang::Mode::system, lang::Mode::english, lang::Mode::german })
            check (lang::modeFromString (lang::modeToString (m)) == m, "Einstellung speichern/lesen: " + lang::modeToString (m));
        check (lang::modeFromString ("") == lang::Mode::system, "ohne gespeicherte Wahl: System");

        // Katalog: englische Felder, Rückfall auf Deutsch, Kategorie-Zuordnung über den deutschen Namen
        const auto json = Catalog::builtInJson();
        lang::setMode (lang::Mode::english);
        auto meta = Catalog::parseMeta (json);
        auto products = Catalog::parse (json);
        const auto findCollection = [&meta] (const String& id) -> const Collection*
        {
            for (auto& c : meta.collections) if (c.id == id) return &c;
            return nullptr;
        };
        const auto* more = findCollection ("more");
        check (more != nullptr && more->name == "More", "Collection Weiteres -> More");
        check (! meta.categories.empty() && meta.categories[0].name == "Dynamics", "Kategorie Dynamik -> Dynamics");
        int mapped = 0, describedEn = 0;
        for (auto& p : products)
        {
            if (meta.categoryOf (p) != nullptr) ++mapped;
            if (! p.description.containsAnyOf (String::fromUTF8 ("äöüß"))) ++describedEn;
        }
        check (mapped == (int) products.size(), "alle Produkte finden ihre Kategorie (EN): " + String (mapped) + "/" + String ((int) products.size()));
        check (describedEn == (int) products.size(), "Produktbeschreibungen auf Englisch");
        lang::setMode (lang::Mode::german);
        meta = Catalog::parseMeta (json);
        more = findCollection ("more");
        check (more != nullptr && more->name == "Weiteres" && meta.categories[0].name == "Dynamik", "Deutsch: Katalog unveraendert");
        // "Alle Produkte" gruppiert nach Kategorie: Reihenfolge nach order, jedes Produkt in einer bekannten Gruppe (DE)
        {
            bool sorted = true;
            for (size_t k = 1; k < meta.categories.size(); ++k)
                sorted = sorted && meta.categories[k - 1].order <= meta.categories[k].order;
            int mappedDe = 0;
            for (auto& p : Catalog::parse (json))
                if (meta.categoryOf (p) != nullptr) ++mappedDe;
            check (sorted, "Kategorie-Gruppen in der Reihenfolge categories[].order");
            check (mappedDe == (int) products.size(), "alle Produkte finden ihre Kategorie-Gruppe (DE): " + String (mappedDe) + "/" + String ((int) products.size()));
        }
        const auto oldStyle = Catalog::parseMeta (R"({"collections":[{"id":"x","name":"Alt"}],"categories":[{"key":"k","name":"Nur Deutsch"}]})");
        lang::setMode (lang::Mode::english);
        const auto oldStyleEn = Catalog::parseMeta (R"({"collections":[{"id":"x","name":"Alt"}],"categories":[{"key":"k","name":"Nur Deutsch"}]})");
        check (oldStyle.collections.size() == 1 && oldStyleEn.categories.size() == 1 && oldStyleEn.categories[0].name == "Nur Deutsch",
               "alter Katalog ohne _en: Rueckfall auf Deutsch");

        // Genre-Cover (Handoff 05.12.): 33 bekannte Genres als SVG, eigene aus dem Namen (Prüfwerte aus genre-cover.json)
        {
            check (SampleArt::knownGenreCoverCount() == 33, "Genre-Cover: 33 SVGs geladen (" + String (SampleArt::knownGenreCoverCount()) + ")");
            int found = 0;
            for (auto* name : { "Afrobeats", "Amapiano", "Boom Bap", "Brazilian Funk", "Cloud Rap", "Dancehall", "Deep House", "Detroit",
                                "Drill", "Drum & Bass", "Dubstep", "EDM", "Grime", "Hardstyle", "Hip Hop", "House", "Hyperpop",
                                "Jersey Club", "Latin", "Lo-Fi", "Phonk", "Plugg", "Pluggnb", "Pop", "R&B", "Rage", "Reggaeton",
                                "Synthwave", "Tech House", "Techno", "Trap", "UK Drill", "UK Garage" })
                if (SampleArt::knownGenreCover (name) != nullptr) ++found;
            check (found == 33, "Genre-Cover: alle 33 Namen finden ihr Cover (" + String (found) + ")");
            check (SampleArt::knownGenreCover ("drum and bass") != nullptr && SampleArt::knownGenreCover ("DnB") != nullptr
                   && SampleArt::knownGenreCover ("RnB") != nullptr && SampleArt::knownGenreCover ("Lofi") != nullptr
                   && SampleArt::knownGenreCover ("Jazz") == nullptr,
                   "Genre-Cover: Schreibweisen (drum and bass, DnB, RnB, Lofi), Jazz ist eigen");

            struct Example { const char* name; uint32 hash; int palette; int motif; int variant; };
            const Example examples[] = {
                { "Meine Beats", 0x1CC59606u, 6, 0, 7365 }, { "Afro House", 0x9202257Du, 1, 5, 37378 },
                { "Jazz", 0x153DDEF0u, 4, 4, 5437 },        { "Ambient", 0x1C9640EBu, 3, 2, 7318 },
                { "Vocals", 0xC6E4F737u, 11, 1, 50916 },    { "Sonstiges", 0x255E7D14u, 0, 1, 9566 },
                { "Gospel", 0x8D5B39A1u, 9, 1, 36187 },     { "Breakbeat", 0x86615F6Cu, 8, 5, 34401 },
            };
            int ok = 0;
            for (auto& e : examples)
            {
                const auto h = fh::genrecover::fnv1a (e.name);
                ok += (h == e.hash && (int) (h % 12) == e.palette && (int) ((h >> 8) % 6) == e.motif && (int) ((h >> 16) & 0xFFFF) == e.variant) ? 1 : 0;
            }
            check (ok == 8, "Genre-Cover: Hash, Palette, Motiv, Variante der 8 eigenen Beispiele (" + String (ok) + "/8)");
            const auto cover = SampleArt::genreCover ("Jazz", 240, 104);
            check (cover.getWidth() == 240 && cover.getHeight() == 104 && cover.getPixelAt (120, 52).getAlpha() == 255,
                   "Genre-Cover: eigenes Cover 240 x 104 deckend gezeichnet");
        }

        // Sprache der Plugins: gemeinsame Datei (hier im Testordner), alte Datei (früherer Name) wird übernommen
        const auto shared = outDir.getChildFile ("Faderhaus").getChildFile ("settings.json");
        const auto oldShared = outDir.getChildFile ("Patchbay").getChildFile ("settings.json");
        shared.getParentDirectory().deleteRecursively();
        oldShared.getParentDirectory().deleteRecursively();
        lang::setSharedSettingsFileOverride (shared);
        oldShared.getParentDirectory().createDirectory();
        oldShared.replaceWithText (R"({ "pluginLanguage": "de" })");
        check (lang::getPluginLanguage() == "de" && shared.existsAsFile(), "alte Datei (früherer Name) wird nach Faderhaus übernommen");
        check (lang::setPluginLanguage ("en") && JSON::parse (oldShared).getProperty ("pluginLanguage", "").toString() == "en",
               "alte Datei wird mitgeschrieben (noch nicht aktualisierte Plugins)");
        oldShared.getParentDirectory().deleteRecursively();
        shared.getParentDirectory().deleteRecursively();
        check (lang::getPluginLanguage() == "en", "ohne Datei: Plugins Englisch");
        check (lang::setPluginLanguage ("de") && lang::getPluginLanguage() == "de", "Plugins auf Deutsch gespeichert");
        shared.replaceWithText (R"({ "pluginLanguage": "de", "andererSchluessel": 42 })");
        check (lang::setPluginLanguage ("en") && lang::getPluginLanguage() == "en"
                   && (int) JSON::parse (shared).getProperty ("andererSchluessel", 0) == 42,
               "Plugins auf Englisch, fremder Schluessel bleibt");
        shared.replaceWithText ("kaputt");
        check (lang::getPluginLanguage() == "en" && lang::setPluginLanguage ("de") && lang::getPluginLanguage() == "de",
               "kaputte Datei: Englisch, wird beim Schreiben repariert");
        report << "Datei: " << shared.getFullPathName() << "\n" << shared.loadFileAsString() << "\n";

        report << (allOk ? "ALLE PRUEFUNGEN BESTANDEN\n" : "MINDESTENS EINE PRUEFUNG FEHLGESCHLAGEN\n");
        outDir.getChildFile ("langtest.txt").replaceWithText (report);
        return allOk;
    }

#include "PresetSelfTest.inc"

   #if JUCE_MAC
#include "MacSelfTest.inc"
   #elif JUCE_LINUX
#include "LinuxSelfTest.inc"
   #else
    /** Entwickler-Test ohne Netz/Token:
        --selftest --out <ordner> --vst3 <X.vst3.zip> --standalone <X-Standalone.zip> --app <App.exe> [--hummingbird <CritterBand-Standalone.zip>]
        Installiert in <ordner>/root statt nach %LOCALAPPDATA%\Programs und schreibt <ordner>/selftest.txt. */
    void runInstallerSelfTest (const String& commandLine)
    {
        const auto arg = [&commandLine] (const String& name)
        {
            const auto rest = commandLine.fromFirstOccurrenceOf (name, false, false).trim();
            return rest.startsWithChar ('"') ? rest.substring (1).upToFirstOccurrenceOf ("\"", false, false)
                                             : rest.upToFirstOccurrenceOf (" ", false, false);
        };

        const File outDir (arg ("--out"));
        const File vst3Zip (arg ("--vst3")), standaloneZip (arg ("--standalone")), appExe (arg ("--app"));
        const auto root = outDir.getChildFile ("root");
        root.deleteRecursively();
        Installer::setRootForTesting (root);

        String report;
        bool allOk = true;
        const auto check = [&] (bool ok, const String& what)
        {
            report << (ok ? "[ OK ] " : "[FAIL] ") << what << "\n";
            allOk = allOk && ok;
        };

        // Produkte wie im Katalog, Dateinamen passend zu den übergebenen Release-Dateien
        auto products = Catalog::parse (Catalog::builtInJson());
        check (products.size() >= 4, "eingebauter Katalog: " + String ((int) products.size()) + " Produkte");

        const auto find = [&products] (const String& id) -> Product*
        {
            for (auto& p : products) if (p.id == id) return &p;
            return nullptr;
        };

        using K = Installer::PartKind;

        if (auto* p = find ("vocal-denoise"); p != nullptr && vst3Zip.existsAsFile())
        {
            check (! Installer::detect (*p).any(), "Vocal Denoise: vorher nicht installiert");
            auto r = Installer::install (*p, K::vst3, vst3Zip);
            check (r.ok, "Vocal Denoise: VST3 installiert " + r.error);
            auto d = Installer::detect (*p);
            check (d.vst3 && d.version != "?" && d.version.isNotEmpty(), "Vocal Denoise: erkannte Version " + d.version);
            r = Installer::install (*p, K::vst3, vst3Zip);
            check (r.ok, String::fromUTF8 ("Vocal Denoise: Update über bestehende Installation ") + r.error);
            check (! Installer::getTarget (*p, K::vst3).getSiblingFile ("Vocal Denoise.vst3.old").exists(), "Vocal Denoise: keine .old-Reste");
            r = Installer::uninstall (*p);
            check (r.ok && ! Installer::detect (*p).any(), "Vocal Denoise: deinstalliert " + r.error);

            // Ziel ist der VST3-Standardordner (im Test unter root), nicht mehr der alte Ordner
            check (Installer::getVst3Folder().getFullPathName().endsWith ("Common Files\\VST3\\Faderhaus"),
                   "VST3-Ziel ist Common Files\\VST3\\Faderhaus: " + Installer::getVst3Folder().getFullPathName());

            // Umzug: Plugin liegt noch im alten Ordner (Version 2.0.5) -> wird erkannt und verschoben
            const auto temp = outDir.getChildFile ("entpackt");
            temp.deleteRecursively();
            ZipFile (vst3Zip).uncompressTo (temp, true);
            const auto old = Installer::getOldVst3Folder().getChildFile (p->vst3.bundle);
            old.getParentDirectory().createDirectory();
            temp.getChildFile (p->vst3.bundle).copyDirectoryTo (old);
            temp.deleteRecursively();

            auto d2 = Installer::detect (*p);
            check (d2.vst3 && d2.vst3InOldFolder, "Vocal Denoise im alten Ordner erkannt (Version " + d2.version + ")");
            int moved = 0;
            r = Installer::moveFromOldVst3Folder (products, moved);
            d2 = Installer::detect (*p);
            check (r.ok && moved == 1 && d2.vst3 && ! d2.vst3InOldFolder && ! old.exists()
                       && Installer::getTarget (*p, K::vst3).isDirectory(),
                   "Umzug in den VST3-Ordner: " + String (moved) + " verschoben " + r.error);
            r = Installer::uninstall (*p);
            check (r.ok && ! Installer::detect (*p).any(), "nach dem Umzug deinstalliert " + r.error);
        }

        // Umbenennung PB -> FH: alte Bundles (früherer Name, Ordner früherer VST3-Unterordner) zählen als installiert und werden
        // beim Installieren des neuen Bundles entfernt. Läuft ohne echte Release-Datei (Test-Zip mit leerem Bundle).
        if (auto* p = find ("vocal-denoise"); p != nullptr && p->vst3.oldBundles.size() > 0)
        {
            const auto fhZip = outDir.getChildFile ("fh-test.vst3.zip");
            {
                outDir.createDirectory();
                fhZip.deleteFile();
                ZipFile::Builder zb;
                const auto dummy = outDir.getChildFile ("dummy.vst3bin");
                dummy.replaceWithText ("x");
                zb.addFile (dummy, 0, p->vst3.bundle + "/Contents/x64-win/" + p->vst3.bundle);
                FileOutputStream out (fhZip);
                const bool written = out.openedOk() && zb.writeToStream (out, nullptr);
                out.flush();
                check (written, "PB->FH: Test-Zip geschrieben " + fhZip.getFullPathName());
            }
            const auto oldName = Installer::getLegacyVst3Folder().getChildFile (p->vst3.oldBundles[0]);
            const auto oldPrefixed = Installer::getVst3Folder().getChildFile (p->vst3.oldBundles[p->vst3.oldBundles.size() - 1]);
            for (auto& f : { oldName, oldPrefixed })
            {
                f.getChildFile ("Contents").createDirectory();
                f.getChildFile ("Contents").getChildFile ("x").replaceWithText ("alt");
            }
            auto d = Installer::detect (*p);
            check (d.vst3 && d.vst3Legacy, "PB->FH: alte Bundles als installiert erkannt (" + oldName.getFileName() + ", " + oldPrefixed.getFileName() + ")");
            auto r = Installer::install (*p, K::vst3, fhZip);
            check (r.ok && Installer::getTarget (*p, K::vst3).isDirectory(), "PB->FH: neues Bundle " + p->vst3.bundle + " installiert " + r.error);
            check (! oldName.exists() && ! oldPrefixed.exists() && ! Installer::getLegacyVst3Folder().exists(),
                   "PB->FH: alte Bundles und leerer früherer Ordner entfernt");
            d = Installer::detect (*p);
            check (d.vst3 && ! d.vst3Legacy, "PB->FH: danach nur noch das neue Bundle");
            r = Installer::uninstall (*p);
            check (r.ok && ! Installer::detect (*p).any(), "PB->FH: deinstalliert " + r.error);
        }

        if (auto* p = find ("vocal-chain"); p != nullptr && appExe.existsAsFile())
        {
            auto r = Installer::install (*p, K::app, appExe);
            check (r.ok, "Vocal Chain: .exe installiert " + r.error);
            auto d = Installer::detect (*p);
            check (d.app && d.launchable.existsAsFile(), "Vocal Chain: startbar, Version " + d.version);
            r = Installer::install (*p, K::app, appExe);
            check (r.ok, "Vocal Chain: Update " + r.error);
            r = Installer::uninstall (*p);
            check (r.ok && ! Installer::detect (*p).any() && ! root.getChildFile ("Vocal Chain").exists(),
                   "Vocal Chain: deinstalliert, Ordner entfernt " + r.error);
        }

        if (auto* p = find ("microwave"); p != nullptr && standaloneZip.existsAsFile())
        {
            auto r = Installer::install (*p, K::standalone, standaloneZip);
            check (r.ok, "Microwave: Standalone installiert " + r.error);
            auto d = Installer::detect (*p);
            check (d.standalone && d.launchable.existsAsFile(), "Microwave: Standalone startbar, Version " + d.version);
            r = Installer::uninstall (*p);
            check (r.ok && ! Installer::detect (*p).any(), "Microwave: deinstalliert " + r.error);
        }

        // Critter Band (id "hummingbird"): Programm-Zip mit .exe und Windows.Devices.Midi2.dll daneben,
        // Sammlungen "Instrumente" und "Apps", kein VST3; frühere Installation Hummingbird\Hummingbird.exe wird ersetzt
        if (auto* p = find ("hummingbird"))
        {
            check (p->name == "Critter Band" && ! p->comingSoon, "Critter Band (hummingbird): Name, verfügbar (nicht mehr \"kommt bald\")");
            check (p->collections.contains ("instruments") && p->collections.contains ("apps") && ! p->collections.contains ("more"),
                   "Critter Band in den Sammlungen Instrumente und Apps, nicht unter Weiteres");
            check (p->standalone.isUsed() && ! p->vst3.isUsed() && p->standalone.exe == "Critter Band.exe", "Critter Band nur als Programm (Critter Band.exe), ohne VST3");
            check (p->standalone.oldInstalls.contains ("Hummingbird/Hummingbird.exe"), "Critter Band kennt die alte Installation Hummingbird/Hummingbird.exe");

            // Umbenennung: alte Hummingbird.exe zählt als installiert (Update angeboten), die Installation räumt sie weg
            {
                const auto oldExe = Installer::getProgramsFolder().getChildFile ("Hummingbird").getChildFile ("Hummingbird.exe");
                oldExe.getParentDirectory().createDirectory();
                oldExe.replaceWithText ("alt");
                oldExe.getSiblingFile ("Windows.Devices.Midi2.dll").replaceWithText ("alt");
                auto d = Installer::detect (*p);
                check (d.standalone && d.programLegacy && d.launchable == oldExe, "Critter Band: alte Hummingbird.exe als installiert erkannt (Update wird angeboten)");

                const auto cbZip = outDir.getChildFile ("cb-test.zip");
                {
                    cbZip.deleteFile();
                    ZipFile::Builder zb;
                    const auto dummyExe = outDir.getChildFile ("cb-dummy.exe");
                    dummyExe.replaceWithText ("neu");
                    zb.addFile (dummyExe, 0, "Critter Band/Critter Band.exe");
                    zb.addFile (dummyExe, 0, "Critter Band/Windows.Devices.Midi2.dll");
                    FileOutputStream out (cbZip);
                    const bool written = out.openedOk() && zb.writeToStream (out, nullptr);
                    out.flush();
                    check (written, "Critter Band: Test-Zip geschrieben");
                }
                auto r = Installer::install (*p, K::standalone, cbZip);
                d = Installer::detect (*p);
                check (r.ok && d.standalone && ! d.programLegacy && d.launchable == Installer::getTarget (*p, K::standalone)
                           && ! oldExe.getParentDirectory().exists(),
                       "Critter Band: installiert, alter Ordner Hummingbird entfernt " + r.error);
                r = Installer::uninstall (*p);
                check (r.ok && ! Installer::detect (*p).any(), "Critter Band: deinstalliert " + r.error);
                cbZip.deleteFile();
            }

            if (const File hbZip (arg ("--hummingbird")); hbZip.existsAsFile())
            {
                auto r = Installer::install (*p, K::standalone, hbZip);
                check (r.ok, "Critter Band: Programm installiert " + r.error);
                const auto exe = Installer::getTarget (*p, K::standalone);
                const auto dll = exe.getSiblingFile ("Windows.Devices.Midi2.dll");
                auto d = Installer::detect (*p);
                check (d.standalone && d.launchable == exe, "Critter Band: startbar (" + exe.getFileName() + "), Version " + d.version);
                check (dll.existsAsFile(), "Critter Band: Windows.Devices.Midi2.dll liegt neben der exe");
                r = Installer::install (*p, K::standalone, hbZip);
                check (r.ok && dll.existsAsFile(), "Critter Band: Update " + r.error);
                r = Installer::uninstall (*p);
                check (r.ok && ! Installer::detect (*p).any() && ! exe.getParentDirectory().exists(),
                       "Critter Band: deinstalliert, Ordner samt DLL entfernt " + r.error);
            }
        }

        // Programme als Windows-Programme: Startmenü-Verknüpfung (Windows-Suche) und Eintrag unter Einstellungen › Apps.
        // Nur im Testordner (root\StartMenu) und unter HKCU\Software\Faderhaus-Test - nie im echten Startmenü/Uninstall.
        {
            const auto testRegRoot = Installer::getUninstallKeyRoot();
            check (testRegRoot.contains ("Faderhaus-Test") && Installer::getStartMenuFolder().isAChildOf (root),
                   "Windows-Eintrag: Test nutzt Testordner und Test-Registry (" + testRegRoot + ")");
            for (auto& p : products)
                WindowsRegistry::deleteKey (Installer::getUninstallKey (p.id).dropLastCharacters (1));

            Installer::setFaderhausExe (File ("C:\\Test\\Faderhaus\\Faderhaus.exe"));
            const auto value = [] (const String& id, const String& name) { return WindowsRegistry::getValue (Installer::getUninstallKey (id) + name); };
            const auto hasEntry = [] (const String& id) { return WindowsRegistry::valueExists (Installer::getUninstallKey (id) + "DisplayName"); };
            const auto makeZip = [&] (const File& zipFile, const StringArray& paths)
            {
                zipFile.deleteFile();
                const auto dummy = outDir.getChildFile ("entry-dummy.bin");
                dummy.replaceWithText ("x");
                ZipFile::Builder zb;
                for (auto& path : paths)
                    zb.addFile (dummy, 0, path);
                FileOutputStream out (zipFile);
                const bool ok = out.openedOk() && zb.writeToStream (out, nullptr);
                out.flush();
                return ok;
            };

            // Produkt mit Standalone und VST3 (Microwave): Eintrag mit dem Programm, Deinstallieren entfernt alles
            if (auto* p = find ("microwave"); p != nullptr && p->standalone.isUsed() && p->vst3.isUsed())
            {
                const auto sZip = outDir.getChildFile ("mw-standalone.zip"), vZip = outDir.getChildFile ("mw-vst3.zip");
                check (makeZip (sZip, { p->standalone.folder + "/" + p->standalone.exe })
                           && makeZip (vZip, { p->vst3.bundle + "/Contents/x86_64-win/" + p->vst3.bundle }), "Windows-Eintrag: Test-Zips");
                auto r = Installer::install (*p, K::standalone, sZip);
                const auto exe = Installer::getTarget (*p, K::standalone);
                const auto lnk = Installer::getStartMenuShortcut (*p);
                check (r.ok && Platform::shortcutTarget (lnk) == exe, "Microwave: Startmenü " + lnk.getFileName() + " zeigt auf die exe " + r.error);
                check (hasEntry (p->id) && value (p->id, "DisplayName") == p->name && value (p->id, "Publisher").isNotEmpty()
                           && value (p->id, "InstallLocation") == exe.getParentDirectory().getFullPathName()
                           && value (p->id, "DisplayIcon").startsWith (exe.getFullPathName())
                           && value (p->id, "UninstallString") == "\"C:\\Test\\Faderhaus\\Faderhaus.exe\" --remove " + p->id,
                       "Microwave: Eintrag unter Apps (Name, Ort, Symbol, Deinstallieren = --remove " + p->id + ")");

                r = Installer::install (*p, K::vst3, vZip);
                check (r.ok && hasEntry (p->id) && Installer::getTarget (*p, K::vst3).isDirectory(), "Microwave: VST3 dazu, Eintrag bleibt " + r.error);

                r = Installer::uninstallParts (*p, { K::standalone });
                check (r.ok && ! hasEntry (p->id) && ! lnk.exists() && Installer::getTarget (*p, K::vst3).isDirectory(),
                       "Microwave: nur Standalone entfernt -> Eintrag und Verknüpfung weg, VST3 bleibt " + r.error);

                r = Installer::install (*p, K::standalone, sZip);
                check (r.ok && hasEntry (p->id) && lnk.existsAsFile(), "Microwave: Standalone wieder da -> Eintrag wieder da");
                r = Installer::uninstall (*p);
                check (r.ok && ! hasEntry (p->id) && ! lnk.exists() && ! Installer::getTarget (*p, K::vst3).exists()
                           && ! exe.getParentDirectory().exists(),
                       "Microwave: deinstalliert -> Programm, VST3, Verknüpfung und Eintrag weg " + r.error);

                // Nachholen beim Start: Programm liegt schon da (ältere Faderhaus-Version), Eintrag fehlt
                exe.getParentDirectory().createDirectory();
                exe.replaceWithText ("alt installiert");
                check (! hasEntry (p->id) && ! lnk.exists(), "Nachholen: vorher ohne Eintrag");
                Installer::syncProgramEntries (products);
                check (hasEntry (p->id) && Platform::shortcutTarget (lnk) == exe, "Nachholen: Eintrag und Verknüpfung angelegt");
                exe.getParentDirectory().deleteRecursively();   // von Hand gelöscht
                Installer::syncProgramEntries (products);
                check (! hasEntry (p->id) && ! lnk.exists(), "Nachholen: Programm von Hand gelöscht -> Eintrag weg");
                sZip.deleteFile();
                vZip.deleteFile();
            }

            // Umbenennung (Hummingbird -> Critter Band): alte Verknüpfung verschwindet, neue zeigt auf die neue exe;
            // eine fremde Verknüpfung gleichen Namens bleibt unberührt
            if (auto* p = find ("hummingbird"); p != nullptr && p->standalone.oldInstalls.size() > 0)
            {
                const auto oldExe = Installer::getProgramsFolder().getChildFile ("Hummingbird").getChildFile ("Hummingbird.exe");
                oldExe.getParentDirectory().createDirectory();
                oldExe.replaceWithText ("alt");
                const auto oldLnk = Installer::getStartMenuFolder().getChildFile ("Hummingbird.lnk");
                Installer::getStartMenuFolder().createDirectory();
                oldExe.createShortcut ("Hummingbird", oldLnk);
                const auto lnk = Installer::getStartMenuShortcut (*p);

                Installer::syncProgramEntry (*p);
                check (hasEntry (p->id) && Platform::shortcutTarget (lnk) == oldExe && ! oldLnk.exists(),
                       "Critter Band: alte Installation bekommt Eintrag, Hummingbird.lnk wird zu " + lnk.getFileName());

                const auto cbZip = outDir.getChildFile ("cb-entry.zip");
                makeZip (cbZip, { "Critter Band/" + p->standalone.exe });
                auto r = Installer::install (*p, K::standalone, cbZip);
                const auto exe = Installer::getTarget (*p, K::standalone);
                check (r.ok && Platform::shortcutTarget (lnk) == exe && ! oldLnk.exists() && value (p->id, "InstallLocation") == exe.getParentDirectory().getFullPathName(),
                       "Critter Band: nach dem Update zeigen Verknüpfung und Eintrag auf den neuen Ort " + r.error);

                // fremde Verknüpfung gleichen Namens (zeigt nicht in den Programme-Ordner): bleibt
                const auto foreign = outDir.getChildFile ("Fremd.exe");
                foreign.replaceWithText ("x");
                foreign.createShortcut ("Fremd", lnk);
                Installer::syncProgramEntry (*p);
                check (Platform::shortcutTarget (lnk) == foreign, "fremde Verknüpfung gleichen Namens wird nicht überschrieben");
                r = Installer::uninstall (*p);
                check (r.ok && ! hasEntry (p->id) && Platform::shortcutTarget (lnk) == foreign, "fremde Verknüpfung bleibt beim Deinstallieren");
                lnk.deleteFile();
                foreign.deleteFile();
                cbZip.deleteFile();
            }

            // Eintrag eines Produkts, das es nicht mehr im Katalog gibt
            {
                const auto k = Installer::getUninstallKey ("gibt-es-nicht");
                WindowsRegistry::setValue (k + "DisplayName", "Gibt es nicht");
                Installer::removeProgramEntry ("gibt-es-nicht");
                check (! WindowsRegistry::valueExists (k + "DisplayName"), "Eintrag ohne Katalog-Produkt entfernt");
            }

            // VST3-Produkte (ohne Programm) bekommen keinen Eintrag
            if (auto* p = find ("vocal-denoise"))
            {
                Installer::syncProgramEntry (*p);
                check (! hasEntry (p->id), "reines VST3 (Vocal Denoise): kein Eintrag unter Apps");
            }

            // Test-Registry aufräumen
            for (auto& p : products)
                WindowsRegistry::deleteKey (Installer::getUninstallKey (p.id).dropLastCharacters (1));
            WindowsRegistry::deleteKey (testRegRoot.dropLastCharacters (1));
            WindowsRegistry::deleteKey ("HKEY_CURRENT_USER\\Software\\Faderhaus-Test");
            Installer::setFaderhausExe ({});
        }

        // Plugin suchen + übernehmen: nur unechte Bundles/Programme in <out>\suche, nie echte Plugins.
        // Verschachtelt, frühere Namen, zu tief, Papierkorb-Ordner, fremdes Bundle, doppelt; Übernehmen (verschieben /
        // an Ort und Stelle), Update am übernommenen Ort, Deinstallieren dort (Papierkorb, Nachbardateien bleiben).
        {
            const auto dir = outDir.getChildFile ("suche");
            dir.deleteRecursively();
            Installer::setAdopted ("x", {});   // Speicher-Rückruf hier nicht gesetzt: nichts landet in echten Einstellungen

            const auto makeBundle = [] (const File& bundle, const String& version)
            {
                bundle.getChildFile ("Contents").getChildFile ("x86_64-win").createDirectory();
                bundle.getChildFile ("Contents").getChildFile ("x86_64-win").getChildFile (bundle.getFileName()).replaceWithText ("unecht");
                bundle.getChildFile ("Contents").getChildFile ("Resources").createDirectory();
                bundle.getChildFile ("Contents").getChildFile ("Resources").getChildFile ("moduleinfo.json")
                      .replaceWithText ("{ \"Name\": \"x\", \"Version\": \"" + version + "\" }");
            };

            Product* pOld = find ("vocal-denoise");   // frühere Namen: Vocal Denoise.vst3, PB Vocal Denoise.vst3
            Product* pApp = find ("vocal-chain");     // App: Vocal Chain.exe
            Product* pPlain = nullptr;
            for (auto& p : products)
                if (p.vst3.isUsed() && ! p.app.isUsed() && p.id != "vocal-denoise" && p.vst3.oldBundles.isEmpty())
                {
                    pPlain = &p;
                    break;
                }

            if (pOld != nullptr && pApp != nullptr && pPlain != nullptr && pOld->vst3.oldBundles.size() > 0)
            {
                const auto plainSrc = dir.getChildFile ("Downloads").getChildFile ("Plugins").getChildFile ("v1").getChildFile (pPlain->vst3.bundle);
                makeBundle (plainSrc, "0.9.0");
                const auto oldSrc = dir.getChildFile ("Alt").getChildFile (pOld->vst3.oldBundles[0]);
                makeBundle (oldSrc, "0.5.0");
                const auto appSrc = dir.getChildFile ("Tools").getChildFile ("VC").getChildFile (pApp->app.exe);
                appSrc.getParentDirectory().createDirectory();
                appSrc.replaceWithText ("unecht");
                appSrc.getSiblingFile ("fremd.dll").replaceWithText ("gehoert nicht zu uns");
                appSrc.getSiblingFile ("andere.txt").replaceWithText ("gehoert nicht zu uns");

                auto deep = dir.getChildFile ("Tief");
                for (int i = 0; i < 12; ++i) deep = deep.getChildFile ("e" + String (i));
                makeBundle (deep.getChildFile (pPlain->vst3.bundle), "0.1.0");
                makeBundle (dir.getChildFile ("$Recycle.Bin").getChildFile (pPlain->vst3.bundle), "0.1.0");
                makeBundle (dir.getChildFile ("Fremd").getChildFile ("Unbekannt.vst3"), "1.0.0");

                PluginFinder::Control control;
                const auto found = PluginFinder::search (dir, products, control);
                const auto count = [&found] (const String& id) { return (int) std::count_if (found.begin(), found.end(), [&id] (const PluginFinder::Found& f) { return f.productId == id; }); };
                const auto get = [&found] (const String& id) { for (auto& f : found) if (f.productId == id) return f; return PluginFinder::Found(); };

                check (count (pPlain->id) == 1 && get (pPlain->id).location == plainSrc,
                       "Suche: verschachteltes Bundle gefunden, zu tief und Papierkorb-Ordner nicht (" + String (count (pPlain->id)) + "x)");
                check (get (pPlain->id).version == "0.9.0", "Suche: Version aus moduleinfo.json: " + get (pPlain->id).version);
                check (count (pOld->id) == 1 && get (pOld->id).oldName, "Suche: früherer Name " + pOld->vst3.oldBundles[0] + " erkannt");
                check (count (pApp->id) == 1 && get (pApp->id).kind == K::app && get (pApp->id).location == appSrc, "Suche: Programm (.exe) gefunden");
                check (found.size() == 3, "Suche: genau 3 Funde, fremdes Bundle nicht: " + String ((int) found.size()));
                check (! Installer::isManagedLocation (*pPlain, K::vst3, plainSrc), "Suche: Fund liegt nicht dort, wo Faderhaus verwaltet");

                {
                    PluginFinder::Control cancelled;
                    cancelled.cancel = true;
                    check (PluginFinder::search (dir, products, cancelled).empty(), "Suche: Abbrechen beendet sofort");
                }

                // Übernehmen und in den VST3-Ordner verschieben
                auto r = Installer::adopt (*pPlain, K::vst3, plainSrc, true);
                const auto moved = Installer::getVst3Folder().getChildFile (pPlain->vst3.bundle);
                check (r.ok && moved.isDirectory() && ! plainSrc.exists(), "Übernehmen: in den VST3-Ordner verschoben " + r.error);
                check (Installer::detect (*pPlain).vst3 && Installer::getAdopted (pPlain->id).empty(), "Übernehmen: zählt als installiert, nichts zu merken");

                // Doppelt: zweite Kopie -> Papierkorb (nie endgültig)
                const auto dup = dir.getChildFile ("Doppelt").getChildFile (pPlain->vst3.bundle);
                makeBundle (dup, "0.9.0");
                {
                    PluginFinder::Control c2;
                    const auto again = PluginFinder::search (dir, { *pPlain }, c2);
                    check (again.size() == 1 && again.front().location == dup && ! Installer::isManagedLocation (*pPlain, K::vst3, dup),
                           "Doppelt: zweite Kopie gefunden, die verwaltete nicht");
                }
                r = Installer::moveToRecycleBin (K::vst3, dup);
                check (r.ok && ! dup.exists(), "Doppelt: in den Papierkorb gelegt " + r.error);
                Installer::uninstall (*pPlain);

                // An Ort und Stelle übernehmen (früherer Name), Update legt neuen Namen daneben und räumt den alten weg
                r = Installer::adopt (*pOld, K::vst3, oldSrc, false);
                auto d = Installer::detect (*pOld);
                check (r.ok && d.vst3 && Installer::getAdopted (pOld->id).vst3Folder == oldSrc.getParentDirectory(),
                       "Hier übernehmen: Ordner gemerkt, als installiert erkannt " + r.error);
                check (Installer::getTarget (*pOld, K::vst3) == oldSrc.getSiblingFile (pOld->vst3.bundle), "Hier übernehmen: Update-Ziel im selben Ordner, neuer Name");
                {
                    const auto stage = outDir.getChildFile ("zipquelle");
                    stage.deleteRecursively();
                    makeBundle (stage.getChildFile (pOld->vst3.bundle), "1.0.0");
                    const auto zipFile = outDir.getChildFile ("update.zip");
                    zipFile.deleteFile();
                    ZipFile::Builder builder;
                    for (const auto& f : stage.findChildFiles (File::findFiles, true))
                        builder.addFile (f, 0, f.getRelativePathFrom (stage).replaceCharacter ('\\', '/'));
                    {
                        FileOutputStream os (zipFile);
                        builder.writeToStream (os, nullptr);
                    }
                    r = Installer::install (*pOld, K::vst3, zipFile);
                    check (r.ok && oldSrc.getSiblingFile (pOld->vst3.bundle).isDirectory() && ! oldSrc.exists()
                               && ! Installer::getVst3Folder().getChildFile (pOld->vst3.bundle).exists(),
                           "Update am übernommenen Ort: neuer Name dort, alter weg, nichts im VST3-Ordner " + r.error);
                    stage.deleteRecursively();
                    zipFile.deleteFile();
                }

                // Programm übernehmen: Startmenü-Eintrag zeigt dorthin
                r = Installer::adopt (*pApp, K::app, appSrc, false);
                d = Installer::detect (*pApp);
                check (r.ok && d.app && d.launchable == appSrc, "Programm übernommen: erkannt, startet von dort " + r.error);
                check (Platform::shortcutTarget (Installer::getStartMenuShortcut (*pApp)) == appSrc
                           && WindowsRegistry::keyExists (Installer::getUninstallKey (pApp->id).dropLastCharacters (1)),
                       "Programm übernommen: Startmenü und Apps-Eintrag");

                // Speichern und Laden
                {
                    const auto text = Installer::adoptedToText();
                    Installer::adoptedFromText ({});
                    check (Installer::getAdopted (pApp->id).empty(), "Übernommen: leerer Text = nichts übernommen");
                    Installer::adoptedFromText (text);
                    check (Installer::getAdopted (pApp->id).appExe == appSrc && Installer::getAdopted (pOld->id).vst3Folder == oldSrc.getParentDirectory(),
                           "Übernommen: speichern und laden");
                }

                // Deinstallieren am übernommenen Ort: in den Papierkorb, Nachbardateien bleiben, Orte vergessen
                r = Installer::uninstall (*pApp);
                check (r.ok && ! appSrc.exists() && appSrc.getSiblingFile ("fremd.dll").existsAsFile() && appSrc.getSiblingFile ("andere.txt").existsAsFile(),
                       "Deinstallieren (Programm): nur die .exe, fremde Dateien daneben bleiben " + r.error);
                check (Installer::getAdopted (pApp->id).empty() && ! Installer::getStartMenuShortcut (*pApp).exists()
                           && ! WindowsRegistry::keyExists (Installer::getUninstallKey (pApp->id).dropLastCharacters (1)),
                       "Deinstallieren (Programm): Ort vergessen, Startmenü und Apps-Eintrag weg");
                r = Installer::uninstall (*pOld);
                check (r.ok && ! oldSrc.getSiblingFile (pOld->vst3.bundle).exists() && Installer::getAdopted (pOld->id).empty() && ! Installer::detect (*pOld).any(),
                       "Deinstallieren (VST3): am übernommenen Ort entfernt, Ort vergessen " + r.error);

                for (auto* p : { pOld, pApp, pPlain })
                {
                    Installer::setAdopted (p->id, {});
                    WindowsRegistry::deleteKey (Installer::getUninstallKey (p->id).dropLastCharacters (1));
                }
                WindowsRegistry::deleteKey ("HKEY_CURRENT_USER\\Software\\Faderhaus-Test");
            }
            else
                check (false, "Plugin suchen: Testprodukte fehlen im Katalog");
            dir.deleteRecursively();
        }

        // Spenden-Hinweis: Zeitlogik (14 Tage, 7 Tage Schonfrist, Schalter aus)
        {
            const Time now (2026, 11, 9, 12, 0);   // 9. Dez. 2026
            const auto ago = [now] (double days) { return now - RelativeTime::days (days); };
            check (! support::due (now, Time(), Time(), true),            "Hinweis: ohne ersten Start nie");
            check (! support::due (now, ago (0), Time(), true),           "Hinweis: am ersten Tag nicht");
            check (! support::due (now, ago (6.9), Time(), true),         "Hinweis: in den ersten 7 Tagen nicht");
            check (support::due (now, ago (7), Time(), true),             "Hinweis: nach 7 Tagen fällig");
            check (! support::due (now, ago (60), ago (1), true),         "Hinweis: einen Tag nach dem letzten nicht");
            check (! support::due (now, ago (60), ago (13.9), true),      "Hinweis: 13,9 Tage nach dem letzten nicht");
            check (support::due (now, ago (60), ago (14), true),          "Hinweis: 14 Tage nach dem letzten wieder");
            check (! support::due (now, ago (60), Time(), false),         "Hinweis: Schalter aus = nie");
            check (! support::due (now, ago (365), ago (100), false),     "Hinweis: Schalter aus = nie, auch nach Monaten");
            check (! support::due (now, ago (60), now + RelativeTime::days (1), true), "Hinweis: Zeitstempel in der Zukunft nicht");
        }

        // Fehlerfall: kaputtes Zip
        if (auto* p = find ("vocal-denoise"))
        {
            const auto bad = outDir.getChildFile ("kaputt.zip");
            bad.replaceWithText ("kein zip");
            const auto r = Installer::install (*p, K::vst3, bad);
            check (! r.ok, "kaputtes Zip wird abgelehnt: " + r.error);
            bad.deleteFile();
        }

        report << (allOk ? "ALLE PRUEFUNGEN BESTANDEN\n" : "MINDESTENS EINE PRUEFUNG FEHLGESCHLAGEN\n");
        outDir.getChildFile ("selftest.txt").replaceWithText (report);
        setApplicationReturnValue (allOk ? 0 : 1);
    }
   #endif

    std::unique_ptr<AppLookAndFeel> lookAndFeel;
    std::unique_ptr<FileLogger> logger;
    ApplicationProperties appProperties;
    std::unique_ptr<MainWindow> mainWindow;
    bool snapshotMode = false;
};

START_JUCE_APPLICATION (PluginLauncherApplication)
