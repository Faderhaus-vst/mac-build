#include "Installer.h"
#include "Lang.h"
#include "Platform.h"
#include "GitHub.h"

using namespace juce;

namespace Installer
{
    namespace
    {
        File testRoot, chosenVst3Folder;

        // übernommene Orte je Produkt-id (Plugin suchen…); Installationen laufen auf dem Pool-Thread, daher mit Sperre
        CriticalSection adoptedLock;
        std::map<String, Adopted> adoptedMap;
        std::function<void()> adoptedChanged;

        void notifyAdoptedChanged()
        {
            std::function<void()> fn;
            {
                const ScopedLock sl (adoptedLock);
                fn = adoptedChanged;
            }
            if (fn) fn();
        }

        File vst3Binary (const File& bundle)
        {
           #if JUCE_MAC
            return bundle.getChildFile ("Contents").getChildFile ("MacOS").getChildFile (bundle.getFileNameWithoutExtension());
           #elif JUCE_LINUX
            return bundle.getChildFile ("Contents").getChildFile ("x86_64-linux").getChildFile (bundle.getFileNameWithoutExtension() + ".so");
           #endif
            // Windows-VST3: <Name>.vst3/Contents/x86_64-win/<Name>.vst3 (eine DLL mit Versions-Ressource)
            return bundle.getChildFile ("Contents").getChildFile ("x86_64-win").getChildFile (bundle.getFileName());
        }

        File oldSiblingFor (const File& f)
        {
            return f.isDirectory() || f.hasFileExtension (".vst3")
                       ? f.getSiblingFile (f.getFileName() + ".old")
                       : Platform::siblingWithTag (f, ".old");
        }

        File makeTempFolder()
        {
            auto dir = File::getSpecialLocation (File::tempDirectory)
                           .getChildFile ("PluginLauncher-" + Uuid().toDashedString());
            dir.createDirectory();
            return dir;
        }

        /** Ersetzt target durch replacement. Die alte Fassung wird erst beiseitegelegt (geht auch bei
            laufenden .exe-Dateien) und am Ende gelöscht; klappt das Löschen nicht, räumt cleanUpLeftovers später auf. */
        Result replaceWith (const File& target, const File& replacement)
        {
            target.getParentDirectory().createDirectory();
            const auto old = oldSiblingFor (target);

            if (old.exists() && ! old.deleteRecursively())
                return Result::failure (L ("Alte Reste lassen sich nicht entfernen: ", "Cannot remove old leftovers: ") + old.getFullPathName());

            const bool hadOld = target.exists();
            if (hadOld && ! target.moveFileTo (old))
                return Result::failure (L ("Kann die installierte Version nicht ersetzen (wird sie gerade benutzt?): ", "Cannot replace the installed version (is it in use?): ")
                                        + target.getFullPathName());

            bool placed = replacement.moveFileTo (target);
            if (! placed)
                placed = replacement.isDirectory() ? replacement.copyDirectoryTo (target) : replacement.copyFileTo (target);

            if (! placed)
            {
                if (hadOld)
                    old.moveFileTo (target); // alte Version wiederherstellen
                return Result::failure (L ("Neue Version konnte nicht abgelegt werden: ", "Could not store the new version: ") + target.getFullPathName());
            }

            if (hadOld)
                old.deleteRecursively(); // scheitert bei laufender .exe -> später

            return Result::success();
        }

        File findInside (const File& folder, const String& name, bool directory)
        {
            const auto direct = folder.getChildFile (name);
            if (directory ? direct.isDirectory() : direct.existsAsFile())
                return direct;

            for (const auto& f : folder.findChildFiles (directory ? File::findDirectories : File::findFiles, true, name))
                return f;

            return {};
        }
    }

    void setRootForTesting (const File& root)  { testRoot = root; }

    File getProgramsFolder()
    {
        if (testRoot != File())
            return testRoot;

        return Platform::programsRoot();
    }

    namespace
    {
        File commonVst3()
        {
            if (testRoot != File())
                return testRoot.getChildFile ("Common Files").getChildFile ("VST3");
           #if JUCE_LINUX || JUCE_MAC
            return File::getSpecialLocation (File::userHomeDirectory).getChildFile (String (Platform::vst3Root).substring (2));   // durchsucht jede DAW, gehört dem Benutzer
           #endif
            const auto common = SystemStats::getEnvironmentVariable ("CommonProgramFiles", "C:\\Program Files\\Common Files");
            return File (common).getChildFile ("VST3");
        }
    }

    File getDefaultVst3Folder()        { return commonVst3().getChildFile ("Faderhaus"); }
    File getLegacyVst3Folder()       { return commonVst3().getChildFile ("Patchbay"); }

    File getComponentsFolder()
    {
        return testRoot != File() ? testRoot.getChildFile ("Components")
                                  : File::getSpecialLocation (File::userHomeDirectory).getChildFile ("Library/Audio/Plug-Ins/Components");
    }

    File getOldVst3Folder()
    {
        return getProgramsFolder().getChildFile ("Common").getChildFile ("VST3");
    }

    File getVst3Folder()
    {
        return chosenVst3Folder != File() ? chosenVst3Folder : getDefaultVst3Folder();
    }

    void setVst3Folder (const File& folder)  { chosenVst3Folder = folder; }

    std::vector<File> legacyVst3Bundles (const Product& p)
    {
        std::vector<File> found;
        if (! p.vst3.isUsed())
            return found;

        const auto target = getTarget (p, PartKind::vst3);
        StringArray names (p.vst3.oldBundles);
        names.addIfNotAlreadyThere (p.vst3.bundle);

        // übernommener Ordner: dort zählen frühere Namen genauso (ein Update legt das Bundle unter neuem Namen daneben)
        for (auto& folder : { getVst3Folder(), getLegacyVst3Folder(), getOldVst3Folder(), getAdopted (p.id).vst3Folder })
            if (folder != File())
            for (auto& name : names)
                if (const auto f = folder.getChildFile (name); f != target && f.isDirectory())
                    if (std::find (found.begin(), found.end(), f) == found.end())
                        found.push_back (f);
        return found;
    }

    namespace
    {
        /** Alte Bundles entfernen (was gerade geladen ist, bleibt bis zum nächsten Mal); leeren früheren Ordner mit. */
        StringArray removeLegacyVst3 (const Product& p)
        {
            StringArray busy;
            for (auto& old : legacyVst3Bundles (p))
            {
                if (Platform::isFileInUse (vst3Binary (old)))
                    busy.add (old.getFileName());
                else
                    old.deleteRecursively();
            }

            if (const auto pb = getLegacyVst3Folder(); pb.isDirectory() && pb != getVst3Folder()
                                                          && pb.getNumberOfChildFiles (File::findFilesAndDirectories) == 0)
                pb.deleteFile();
            return busy;
        }
    }

    bool canWriteTo (const File& folder)
    {
        if (! folder.isDirectory() && ! folder.createDirectory().wasOk())
            return false;

        const auto probe = folder.getChildFile (".faderhaus-write-test");
        const bool ok = probe.replaceWithText ("ok");
        probe.deleteFile();
        return ok;
    }

    Result prepareVst3Folder()
    {
        const auto folder = getVst3Folder();
        if (canWriteTo (folder))
            return Result::success();

        // Einmalig: Faderhaus startet sich selbst mit Admin-Rechten, legt den Ordner an und gibt diesem Benutzer
        // Schreibrechte darauf - danach installiert und aktualisiert es dort ohne weitere Abfrage.
        const auto exe = File::getSpecialLocation (File::currentExecutableFile);
        const auto args = "--prepare-folder \"" + folder.getFullPathName() + "\" --sid " + Platform::currentUserSid();

        if (! Platform::runElevatedAndWait (exe, args, 120000))
            return Result::failure (L ("Für den VST3-Ordner braucht Faderhaus einmal deine Freigabe (Windows-Abfrage) – ohne kann es dort nicht installieren. Alternativ in den Einstellungen unter Plugin-Ordner einen anderen Ordner wählen.", "Faderhaus needs your permission once for the VST3 folder (Windows prompt) – without it, it cannot install there. Alternatively, choose another folder under Settings › Plugin folders."));

        return canWriteTo (folder) ? Result::success()
                                   : Result::failure (L ("Der VST3-Ordner ist noch nicht beschreibbar: ", "The VST3 folder is not writable yet: ") + folder.getFullPathName());
    }

    Result moveFromOldVst3Folder (const std::vector<Product>& products, int& moved)
    {
        moved = 0;
        std::vector<const Product*> toMove;
        for (auto& p : products)
            if (p.vst3.isUsed() && getOldVst3Folder().getChildFile (p.vst3.bundle).isDirectory()
                && getOldVst3Folder() != getVst3Folder())
                toMove.push_back (&p);

        if (toMove.empty())
            return Result::success();

        if (auto r = prepareVst3Folder(); ! r.ok)
            return r;

        StringArray problems;
        for (auto* p : toMove)
        {
            const auto from = getOldVst3Folder().getChildFile (p->vst3.bundle);
            const auto to = getVst3Folder().getChildFile (p->vst3.bundle);

            if (Platform::isFileInUse (vst3Binary (from)))
            {
                problems.add (p->name + L (" ist gerade geladen – bitte DAW/Vocal Chain schließen.", " is currently loaded – please close your DAW/Vocal Chain."));
                continue;
            }

            if (to.isDirectory())
                from.deleteRecursively();   // neue Version liegt schon dort
            else if (! from.copyDirectoryTo (to) || ! from.deleteRecursively())
            {
                problems.add (p->name + L (": Verschieben ging nicht.", ": could not be moved."));
                continue;
            }
            ++moved;
        }

        return problems.isEmpty() ? Result::success() : Result::failure (problems.joinIntoString ("\n"));
    }

    const ProductPart& getPart (const Product& p, PartKind kind)
    {
        switch (kind)
        {
            case PartKind::app:        return p.app;
            case PartKind::vst3:       return p.vst3;
            case PartKind::au:         return p.au;
            case PartKind::standalone: break;
        }

        return p.standalone;
    }

    File getTarget (const Product& p, PartKind kind)
    {
        const auto& part = getPart (p, kind);

        if (kind == PartKind::au)
            return getComponentsFolder().getChildFile (part.bundle);

        const auto adopted = getAdopted (p.id);

        if (kind == PartKind::vst3)
            return (adopted.vst3Folder != File() ? adopted.vst3Folder : getVst3Folder()).getChildFile (part.bundle);

        if (const auto& exe = kind == PartKind::app ? adopted.appExe : adopted.standaloneExe; exe != File())
            return exe;

        return getProgramsFolder().getChildFile (part.folder).getChildFile (part.exe);
    }

    std::vector<File> legacyPrograms (const Product& p, PartKind kind)
    {
        std::vector<File> found;
        if (kind == PartKind::vst3)
            return found;

        const auto target = getTarget (p, kind);
        for (auto& rel : getPart (p, kind).oldInstalls)
            if (const auto f = getProgramsFolder().getChildFile (rel.replaceCharacter ('/', File::getSeparatorChar())); f != target && f.existsAsFile())
                found.push_back (f);
        return found;
    }

    namespace
    {
        /** Frühere Programm-Orte entfernen (oldInstalls): .exe, mitgelieferte Bibliotheken, leeren Ordner.
            Verknüpfungen auf die alte .exe zeigen danach auf das neue Ziel (wenn es das gibt). Gibt zurück, was gerade läuft. */
        StringArray removeLegacyPrograms (const Product& p, PartKind kind)
        {
            StringArray busy;
            const auto target = getTarget (p, kind);
            for (auto& old : legacyPrograms (p, kind))
            {
                if (Platform::isFileInUse (old))
                {
                    busy.add (old.getFileName());
                    continue;
                }

                if (target.existsAsFile())
                    Platform::retargetShortcuts (old, target, p.name);

                const auto folder = old.getParentDirectory();
                old.deleteFile();
                for (const auto& f : folder.findChildFiles (File::findFiles, false))
                    if (f.hasFileExtension (".dll;.pri;.pdb") && ! Platform::isFileInUse (f))
                        f.deleteFile();
                if (folder.isDirectory() && folder != getProgramsFolder() && folder.getNumberOfChildFiles (File::findFilesAndDirectories) == 0)
                    folder.deleteRecursively();
            }
            return busy;
        }
    }

    Installed detect (const Product& p)
    {
        Installed result;

        const auto consider = [&result] (const String& version)
        {
            if (version.isNotEmpty() && (result.version.isEmpty() || GitHub::compareVersions (version, result.version) > 0))
                result.version = version;
        };

        if (p.app.isUsed())
        {
            const auto exe = getTarget (p, PartKind::app);
            if (exe.existsAsFile())
            {
                result.app = true;
                result.launchable = exe;
                consider (Platform::getFileVersion (exe));
            }
            else if (const auto legacy = legacyPrograms (p, PartKind::app); ! legacy.empty())
            {
                // früherer Ort/Name (z.B. vor einer Umbenennung): installiert, ein Update ersetzt es
                result.app = true;
                result.programLegacy = true;
                result.launchable = legacy.front();
                for (auto& f : legacy)
                    consider (Platform::getFileVersion (f));
            }
        }

        if (p.vst3.isUsed())
        {
            const auto bundle = getTarget (p, PartKind::vst3);
            const auto old = getOldVst3Folder().getChildFile (p.vst3.bundle);
            if (bundle.isDirectory())
            {
                result.vst3 = true;
                consider (Platform::getFileVersion (vst3Binary (bundle)));
            }
            else if (old.isDirectory() && old != bundle)
            {
                // noch aus Version 2.0.5 und älter: installiert, aber für DAWs unsichtbar
                result.vst3 = true;
                result.vst3InOldFolder = true;
                consider (Platform::getFileVersion (vst3Binary (old)));
            }
            else if (const auto legacy = legacyVst3Bundles (p); ! legacy.empty())
            {
                // früherer Name ("PB Gain.vst3") oder früherer Ordner (früherer VST3-Unterordner): als installiert zählen,
                // damit ein Update angeboten wird - das neue Bundle ersetzt dann die alten
                result.vst3 = true;
                result.vst3Legacy = true;
                for (auto& f : legacy)
                    consider (Platform::getFileVersion (vst3Binary (f)));
            }
        }

        if (p.au.isUsed())
            if (const auto bundle = getTarget (p, PartKind::au); bundle.isDirectory())
            {
                result.au = true;
                consider (Platform::getFileVersion (vst3Binary (bundle)));
            }

        if (p.standalone.isUsed())
        {
            const auto exe = getTarget (p, PartKind::standalone);
            if (exe.existsAsFile())
            {
                result.standalone = true;
                if (result.launchable == File())
                    result.launchable = exe;
                consider (Platform::getFileVersion (exe));
            }
            else if (const auto legacy = legacyPrograms (p, PartKind::standalone); ! legacy.empty())
            {
                // früherer Ort/Name, z.B. Hummingbird\Hummingbird.exe vor "Critter Band": installiert, ein Update ersetzt es
                result.standalone = true;
                result.programLegacy = true;
                if (result.launchable == File())
                    result.launchable = legacy.front();
                for (auto& f : legacy)
                    consider (Platform::getFileVersion (f));
            }
        }

        if (result.any() && result.version.isEmpty())
            result.version = "?";

        return result;
    }

    namespace { Result installPart (const Product&, PartKind, const File&); }

    Result install (const Product& p, PartKind kind, const File& downloaded, const String& version)
    {
        auto r = installPart (p, kind, downloaded);
       #if JUCE_LINUX
        if (r.ok)
        {
            const auto target = getTarget (p, kind);
            if (kind != PartKind::vst3)
                target.setExecutePermission (true);   // steht im Zip nicht
            Platform::writeFileVersion (versionFileOf (kind, target), version);
        }
       #else
        ignoreUnused (version);
       #endif
        syncProgramEntry (p);   // Startmenü + Einstellungen › Apps (Version, Pfad); bei VST3 nur, wenn es ein Programm gibt
        return r;
    }

    namespace {
   #if JUCE_MAC
    Result installAudioUnit (const Product& p, const File& downloaded)
    {
        const auto target = getTarget (p, PartKind::au);
        if (Platform::isFileInUse (vst3Binary (target)))
            return Result::failure (p.name + L (" ist gerade in einem Programm geladen (Logic, GarageBand ...). Bitte dort schließen und erneut versuchen.", " is currently loaded in another program (Logic, GarageBand ...). Please close it there and try again."));

        const auto temp = makeTempFolder();
        Result result = Result::failure (L ("Entpacken fehlgeschlagen.", "Unpacking failed."));
        if (ZipFile (downloaded).getNumEntries() > 0 && Platform::unpack (downloaded, temp))
        {
            const auto source = findInside (temp, p.au.bundle, true);
            result = source == File() ? Result::failure (L ("Im Zip fehlt ", "The zip is missing ") + p.au.bundle + ".")
                                      : replaceWith (target, source);
        }
        temp.deleteRecursively();
        return result;
    }

   #endif

    Result installPart (const Product& p, PartKind kind, const File& downloaded)
    {
        const auto& part = getPart (p, kind);
        const auto target = getTarget (p, kind);

        if (! downloaded.existsAsFile())
            return Result::failure (L ("Download fehlt.", "Download missing."));

       #if JUCE_MAC
        if (kind == PartKind::au)
            return installAudioUnit (p, downloaded);
       #endif

        // VST3-Ordner beim ersten Mal mit Admin-Freigabe anlegen (übernommen: dort, wo es liegt)
        if (kind == PartKind::vst3 && isAdopted (p, kind))
        {
            if (! canWriteTo (target.getParentDirectory()))
                return Result::failure (L ("Kann nicht in den Ordner schreiben: ", "Cannot write to the folder: ") + target.getParentDirectory().getFullPathName());
        }
        else if (kind == PartKind::vst3)
            if (auto r = prepareVst3Folder(); ! r.ok)
                return r;

        // Plugin gerade in einem Host geladen? Dann lieber gar nicht erst anfangen.
        if (kind == PartKind::vst3 && Platform::isFileInUse (vst3Binary (target)))
            return Result::failure (p.name + L (" ist gerade in einem Programm geladen (Vocal Chain, FL Studio ...). Bitte dort schließen und erneut versuchen.", " is currently loaded in another program (Vocal Chain, FL Studio ...). Please close it there and try again."));

        // Release-Datei ist direkt die .exe
        if (! downloaded.hasFileExtension (".zip"))
        {
            if (kind == PartKind::vst3)
                return Result::failure (L ("VST3 muss als .zip veröffentlicht sein.", "VST3 must be published as a .zip."));

            const auto staged = Platform::siblingWithTag (target, ".new");
            staged.getParentDirectory().createDirectory();
            staged.deleteFile();

            if (! downloaded.copyFileTo (staged))
                return Result::failure (L ("Kann nicht schreiben: ", "Cannot write: ") + staged.getFullPathName());

            auto r = replaceWith (target, staged);
            staged.deleteFile();
            return r;
        }

        // .zip entpacken und den passenden Teil herausnehmen
        const auto temp = makeTempFolder();
        Result result;

        {
            ZipFile zip (downloaded);
            if (zip.getNumEntries() == 0)
                result = Result::failure (L ("Die Release-Datei ist kein gültiges Zip.", "The release file is not a valid zip."));
           #if JUCE_MAC
            else if (! Platform::unpack (downloaded, temp))
                result = Result::failure (L ("Entpacken fehlgeschlagen.", "Unpacking failed."));
           #else
            else if (auto r = zip.uncompressTo (temp, true); r.failed())
                result = Result::failure (L ("Entpacken fehlgeschlagen: ", "Unpacking failed: ") + r.getErrorMessage());
           #endif
        }

       #if JUCE_MAC
        // Programme sind Bundles: das ganze X.app ersetzen
        if (kind != PartKind::vst3)
        {
            if (result.ok)
            {
                const auto app = Platform::bundleOf (target);
                const auto source = findInside (temp, app.getFileName(), true);
                result = source == File() ? Result::failure (L ("Im Zip fehlt ", "The zip is missing ") + app.getFileName() + ".")
                                          : replaceWith (app, source);
            }
            temp.deleteRecursively();
            return result;
        }
       #endif

        if (result.ok)
        {
            const auto source = kind == PartKind::vst3 ? findInside (temp, part.bundle, true)
                                                       : findInside (temp, part.exe, false);

            if (source == File())
                result = Result::failure (L ("Im Zip fehlt ", "The zip is missing ") + (kind == PartKind::vst3 ? part.bundle : part.exe) + ".");
            else
            {
                // Programme: alles, was im Zip neben der .exe liegt (DLLs, .pri ...), kommt mit in den Programmordner,
                // z.B. Hummingbird.exe + Windows.Devices.Midi2.dll
                if (kind != PartKind::vst3)
                    for (const auto& extra : source.getParentDirectory().findChildFiles (File::findFiles, false))
                        if (extra != source && result.ok)
                            result = replaceWith (target.getSiblingFile (extra.getFileName()), extra);

                if (result.ok)
                    result = replaceWith (target, source);
            }
        }

        // Programm am früheren Ort (oldInstalls) entfernen, Verknüpfungen auf das neue Ziel umstellen
        if (result.ok && kind != PartKind::vst3)
            removeLegacyPrograms (p, kind);

        // alte Bundles (frühere Namen, früherer VST3-Unterordner) entfernen, sonst zeigt die DAW das Plugin zweimal
        if (result.ok && kind == PartKind::vst3)
            removeLegacyVst3 (p);

        // alte Kopie im früheren Ordner entfernen, sonst gäbe es das Plugin zweimal
        if (result.ok && kind == PartKind::vst3)
            if (const auto old = getOldVst3Folder().getChildFile (part.bundle); old != target && old.isDirectory()
                                                                                && ! Platform::isFileInUse (vst3Binary (old)))
                old.deleteRecursively();

        temp.deleteRecursively();
        return result;
    }
    }   // namespace

    Result uninstall (const Product& p)
    {
        return uninstallParts (p, { PartKind::app, PartKind::vst3, PartKind::standalone, PartKind::au });
    }

    Result uninstallParts (const Product& p, std::vector<PartKind> kinds)
    {
        StringArray problems;

        for (auto kind : kinds)
        {
            if (! getPart (p, kind).isUsed())
                continue;

            auto target = getTarget (p, kind);
            if (kind == PartKind::vst3 && ! target.exists())
                target = getOldVst3Folder().getChildFile (p.vst3.bundle);   // noch im alten Ordner
            if (! target.exists())
                continue;

            const auto inUse = Platform::isFileInUse (versionFileOf (kind, target));
            if (inUse)
            {
                problems.add (target.getFileName() + L (" wird gerade benutzt - bitte das Programm schließen.", " is in use - please close the program."));
                continue;
            }

            // Übernommen (fremder Ordner, z.B. Downloads): in den Papierkorb und nur diese eine Datei - daneben kann
            // anderes liegen, das nicht zu uns gehört
            if (isAdopted (p, kind))
            {
               #if JUCE_MAC
                if (! Platform::bundleOf (target).moveToTrash())
                    problems.add (L ("Konnte nicht entfernen: ", "Could not remove: ") + target.getFullPathName());
                continue;
               #endif
                if (! target.moveToTrash() && ! target.deleteRecursively())
                    problems.add (L ("Konnte nicht entfernen: ", "Could not remove: ") + target.getFullPathName());
                else if (kind != PartKind::vst3 && target.getParentDirectory().getNumberOfChildFiles (File::findFilesAndDirectories) == 0)
                    target.getParentDirectory().deleteFile();
                continue;
            }

            if (kind == PartKind::au)
            {
                if (! target.deleteRecursively())
                    problems.add (L ("Konnte nicht entfernen: ", "Could not remove: ") + target.getFullPathName());
                continue;
            }

           #if JUCE_MAC
            if (kind != PartKind::vst3)
            {
                if (const auto app = Platform::bundleOf (target); ! app.deleteRecursively())
                    problems.add (L ("Konnte nicht entfernen: ", "Could not remove: ") + app.getFullPathName());
                continue;
            }
           #endif

            if (kind != PartKind::vst3)
                Platform::writeFileVersion (target, {});

            if (! target.deleteRecursively())
            {
                problems.add (L ("Konnte nicht entfernen: ", "Could not remove: ") + target.getFullPathName());
                continue;
            }

            // leeren Programmordner mit wegräumen (Einstellungen der App liegen woanders und bleiben)
            if (kind != PartKind::vst3)
            {
                const auto folder = target.getParentDirectory();

                // mitgelieferte Bibliotheken neben der .exe (z.B. Windows.Devices.Midi2.dll) gehören zum Programm
                for (const auto& f : folder.findChildFiles (File::findFiles, false))
                    if (f.hasFileExtension (".dll;.pri;.pdb") && ! Platform::isFileInUse (f))
                        f.deleteFile();

                if (folder.isDirectory() && folder.getNumberOfChildFiles (File::findFilesAndDirectories) == 0)
                    folder.deleteRecursively();
            }
        }

        // Programme am früheren Ort (oldInstalls) gehören dazu
        for (auto kind : kinds)
            if (kind != PartKind::vst3 && getPart (p, kind).isUsed())
                for (auto& busy : removeLegacyPrograms (p, kind))
                    problems.add (busy + L (" wird gerade benutzt - bitte das Programm schließen.", " is in use - please close the program."));

        // frühere Bundles (PB-Namen, Ordner früherer VST3-Unterordner) gehören dazu
        if (p.vst3.isUsed() && std::find (kinds.begin(), kinds.end(), PartKind::vst3) != kinds.end())
            for (auto& busy : removeLegacyVst3 (p))
                problems.add (busy + L (" wird gerade benutzt - bitte das Programm schließen.", " is in use - please close the program."));

        // Startmenü-Verknüpfung und Eintrag unter Einstellungen › Apps entfernen (bzw. auf das verbliebene Programm stellen).
        // Vor dem Vergessen der übernommenen Orte: so erkennt es die Verknüpfung auf ein übernommenes Programm noch als unsere.
        syncProgramEntry (p);

        // Übernommene Orte der entfernten Teile vergessen (frühere Namen im übernommenen Ordner sind oben schon weg)
        {
            auto a = getAdopted (p.id);
            const auto before = a;
            for (auto kind : kinds)
                if (! getTarget (p, kind).exists())
                {
                    if (kind == PartKind::vst3)       a.vst3Folder = File();
                    if (kind == PartKind::app)        a.appExe = File();
                    if (kind == PartKind::standalone) a.standaloneExe = File();
                }
            if (a.vst3Folder != before.vst3Folder || a.appExe != before.appExe || a.standaloneExe != before.standaloneExe)
                setAdopted (p.id, a);
        }

        return problems.isEmpty() ? Result::success() : Result::failure (problems.joinIntoString ("\n"));
    }

    void cleanUpLeftovers (const std::vector<Product>& products)
    {
        for (auto& p : products)
            for (auto kind : { PartKind::app, PartKind::vst3, PartKind::standalone, PartKind::au })
                if (getPart (p, kind).isUsed())
                {
                   #if JUCE_MAC
                    const auto target = Platform::bundleOf (getTarget (p, kind));
                   #else
                    const auto target = getTarget (p, kind);
                   #endif
                    oldSiblingFor (target).deleteRecursively();
                }
    }

    //==============================================================================
    // Windows-Einträge für Programme (Startmenü + Einstellungen › Apps)

    namespace
    {
        File faderhausExe;

        File uninstallerExe()
        {
            if (faderhausExe != File())
                return faderhausExe;
            const auto installed = Platform::programsRoot().getChildFile ("Faderhaus").getChildFile (Platform::exeName ("Faderhaus.exe"));
            return installed.existsAsFile() ? installed : File::getSpecialLocation (File::currentExecutableFile);
        }

        bool hasProgram (const Product& p) { return p.app.isUsed() || p.standalone.isUsed(); }

        /** Gehört die Verknüpfung uns? Nur dann wird sie ersetzt oder gelöscht: Ziel liegt in unserem Programme-Ordner
            (auch wenn die Datei dort schon weg ist). Fremde Verknüpfungen gleichen Namens bleiben unberührt. */
        bool isOurShortcut (const File& lnk)
        {
            if (! lnk.existsAsFile())
                return false;
            const auto target = Platform::shortcutTarget (lnk);
            if (target == File())
                return false;
            if (target.isAChildOf (getProgramsFolder()))
                return true;

            // übernommenes Programm (liegt woanders, z.B. D:\Tools)
            const ScopedLock sl (adoptedLock);
            for (auto& [id, a] : adoptedMap)
                if (target == a.appExe || target == a.standaloneExe)
                    return true;
            return false;
        }

        /** Frühere Namen der Verknüpfung: alte .exe-Namen (oldInstalls) und "PB <Name>" vor der Umbenennung in FH. */
        StringArray oldShortcutNames (const Product& p)
        {
            StringArray names;
            for (auto* part : { &p.app, &p.standalone })
                for (auto& rel : part->oldInstalls)
                    names.addIfNotAlreadyThere (File::createLegalFileName (rel.fromLastOccurrenceOf ("/", false, false).upToLastOccurrenceOf (".", false, false)));
            if (p.name.startsWith ("FH "))
                names.addIfNotAlreadyThere ("PB " + p.name.substring (3));
            names.removeString (File::createLegalFileName (p.name));
            names.removeEmptyStrings();
            return names;
        }

        int64 folderSizeKb (const File& folder)
        {
            int64 bytes = 0;
            if (folder.isDirectory())
                for (const auto& entry : RangedDirectoryIterator (folder, true, "*", File::findFiles))
                    bytes += entry.getFileSize();
            return bytes / 1024;
        }

        void removeEntryAndShortcuts (const String& id, const String& shortcutName, const StringArray& oldNames)
        {
            StringArray names (oldNames);
            names.add (shortcutName);
            names.removeEmptyStrings();
            for (auto& name : names)
                if (const auto lnk = getStartMenuFolder().getChildFile (name + Platform::shortcutSuffix); isOurShortcut (lnk))
                    lnk.deleteFile();

           #if JUCE_WINDOWS
            const auto key = getUninstallKey (id);
            if (WindowsRegistry::keyExists (key.dropLastCharacters (1)))
                WindowsRegistry::deleteKey (key.dropLastCharacters (1));
           #else
            ignoreUnused (id);
           #endif
        }
    }

    void setFaderhausExe (const File& exe)   { faderhausExe = exe; }

    File getStartMenuFolder()
    {
        if (testRoot != File())
            return testRoot.getChildFile ("StartMenu");
        return Platform::startMenuRoot();
    }

    String getUninstallKeyRoot()
    {
        return testRoot != File() ? "HKEY_CURRENT_USER\\Software\\Faderhaus-Test\\Uninstall\\"
                                  : "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\";
    }

    String getUninstallKey (const String& id)   { return getUninstallKeyRoot() + "Faderhaus." + id + "\\"; }

    File getStartMenuShortcut (const Product& p)
    {
        return getStartMenuFolder().getChildFile (File::createLegalFileName (p.name) + Platform::shortcutSuffix);
    }

    File programForEntry (const Product& p)
    {
        if (! hasProgram (p))
            return {};
        const auto d = detect (p);
        if (! (d.app || d.standalone) || ! d.launchable.existsAsFile() || d.launchable.hasFileExtension (".vst3"))
            return {};
        return d.launchable;
    }

    void syncProgramEntry (const Product& p)
    {
        if (! hasProgram (p))
            return;

        const auto exe = programForEntry (p);
        if (exe == File())
        {
            removeEntryAndShortcuts (p.id, File::createLegalFileName (p.name), oldShortcutNames (p));
            return;
        }

        // Startmenü: "<Name>.lnk" -> die .exe (mit ihrem Symbol). Eine fremde Verknüpfung gleichen Namens bleibt.
        const auto lnk = getStartMenuShortcut (p);
        if (! lnk.existsAsFile() || isOurShortcut (lnk))
            if (Platform::shortcutTarget (lnk) != exe)
                Platform::createShortcut (exe, lnk, p.name);

        // Verknüpfungen unter früheren Namen (Hummingbird, PB ...) wären doppelt in der Suche
        for (auto& old : oldShortcutNames (p))
            if (const auto f = getStartMenuFolder().getChildFile (old + Platform::shortcutSuffix); isOurShortcut (f))
                f.deleteFile();

       #if JUCE_WINDOWS
        // Einstellungen › Apps
        const auto k = getUninstallKey (p.id);
        auto version = Platform::getFileVersion (exe);
        if (version.isEmpty())
            version = detect (p).version.removeCharacters ("?");
        const auto uninstaller = uninstallerExe();
        // übernommen: nur die .exe (der Ordner daneben kann alles Mögliche sein, z.B. Downloads)
        int64 sizeKb = isAdopted (p, PartKind::app) || isAdopted (p, PartKind::standalone) ? exe.getSize() / 1024
                                                                                           : folderSizeKb (exe.getParentDirectory());
        if (p.vst3.isUsed())
            sizeKb += folderSizeKb (getTarget (p, PartKind::vst3));

        WindowsRegistry::setValue (k + "DisplayName", p.name);
        WindowsRegistry::setValue (k + "DisplayVersion", version);
        WindowsRegistry::setValue (k + "Publisher", p.publisher.isNotEmpty() ? p.publisher : String ("Faderhaus"));
        WindowsRegistry::setValue (k + "DisplayIcon", exe.getFullPathName() + ",0");
        WindowsRegistry::setValue (k + "InstallLocation", exe.getParentDirectory().getFullPathName());
        WindowsRegistry::setValue (k + "UninstallString", "\"" + uninstaller.getFullPathName() + "\" --remove " + p.id);
        if (p.repo.isNotEmpty())
            WindowsRegistry::setValue (k + "URLInfoAbout", "https://github.com/" + p.repo);
        WindowsRegistry::setValue (k + "NoModify", (uint32) 1);
        WindowsRegistry::setValue (k + "NoRepair", (uint32) 1);
        WindowsRegistry::setValue (k + "EstimatedSize", (uint32) jmax ((int64) 1, sizeKb));
       #endif
    }

    void syncProgramEntries (const std::vector<Product>& products)
    {
        for (auto& p : products)
            syncProgramEntry (p);
    }

    void removeProgramEntry (const String& id)
    {
       #if JUCE_WINDOWS
        const auto name = WindowsRegistry::getValue (getUninstallKey (id) + "DisplayName");
       #else
        const String name;
       #endif
        removeEntryAndShortcuts (id, name.isNotEmpty() ? File::createLegalFileName (name) : String(), {});
    }

    //==============================================================================
    // Übernommene Installationen

    void setAdopted (const String& id, const Adopted& a)
    {
        {
            const ScopedLock sl (adoptedLock);
            if (a.empty()) adoptedMap.erase (id);
            else           adoptedMap[id] = a;
        }
        notifyAdoptedChanged();
    }

    Adopted getAdopted (const String& id)
    {
        const ScopedLock sl (adoptedLock);
        const auto it = adoptedMap.find (id);
        return it != adoptedMap.end() ? it->second : Adopted();
    }

    bool isAdopted (const Product& p, PartKind kind)
    {
        const auto a = getAdopted (p.id);
        return kind == PartKind::vst3 ? a.vst3Folder != File()
             : kind == PartKind::app  ? a.appExe != File()
             : kind == PartKind::au   ? false
                                      : a.standaloneExe != File();
    }

    String adoptedToText()
    {
        const ScopedLock sl (adoptedLock);
        auto root = std::make_unique<DynamicObject>();
        for (auto& [id, a] : adoptedMap)
        {
            auto o = std::make_unique<DynamicObject>();
            if (a.vst3Folder != File())    o->setProperty ("vst3", a.vst3Folder.getFullPathName());
            if (a.appExe != File())        o->setProperty ("app", a.appExe.getFullPathName());
            if (a.standaloneExe != File()) o->setProperty ("standalone", a.standaloneExe.getFullPathName());
            root->setProperty (id, var (o.release()));
        }
        return JSON::toString (var (root.release()), true);
    }

    void adoptedFromText (const String& text)
    {
        const auto parsed = JSON::parse (text);
        const ScopedLock sl (adoptedLock);
        adoptedMap.clear();
        if (auto* root = parsed.getDynamicObject())
            for (auto& prop : root->getProperties())
            {
                const auto path = [&prop] (const char* key)
                {
                    const auto s = prop.value.getProperty (key, {}).toString();
                    return s.isNotEmpty() && File::isAbsolutePath (s) ? File (s) : File();
                };
                Adopted a { path ("vst3"), path ("app"), path ("standalone") };
                if (! a.empty())
                    adoptedMap[prop.name.toString()] = a;
            }
    }

    void setAdoptedChangedCallback (std::function<void()> fn)
    {
        const ScopedLock sl (adoptedLock);
        adoptedChanged = std::move (fn);
    }

    File versionFileOf (PartKind kind, const File& location)
    {
        return kind == PartKind::vst3 || kind == PartKind::au ? vst3Binary (location) : location;
    }

    bool isManagedLocation (const Product& p, PartKind kind, const File& f)
    {
        if (! getPart (p, kind).isUsed())
            return false;
        if (f == getTarget (p, kind))
            return true;

        if (kind == PartKind::vst3)
        {
            const auto legacy = legacyVst3Bundles (p);
            return std::find (legacy.begin(), legacy.end(), f) != legacy.end()
                || f == getOldVst3Folder().getChildFile (p.vst3.bundle);
        }

        const auto legacy = legacyPrograms (p, kind);
        return std::find (legacy.begin(), legacy.end(), f) != legacy.end();
    }

    Result adopt (const Product& p, PartKind kind, const File& found, bool moveToStandard)
    {
        if (! found.exists())
            return Result::failure (L ("Nicht mehr vorhanden: ", "No longer there: ") + found.getFullPathName());

        auto a = getAdopted (p.id);

        if (kind == PartKind::vst3)
        {
            if (moveToStandard)
            {
                if (auto r = prepareVst3Folder(); ! r.ok)
                    return r;

                const auto dest = getVst3Folder().getChildFile (found.getFileName());
                if (dest != found)
                {
                    if (dest.exists())
                        return Result::failure (L ("Im VST3-Ordner liegt schon ", "The VST3 folder already contains ") + dest.getFileName() + ".");
                    if (Platform::isFileInUse (vst3Binary (found)))
                        return Result::failure (p.name + L (" ist gerade in einem Programm geladen. Bitte dort schließen und erneut versuchen.", " is currently loaded in another program. Please close it there and try again."));

                    // gleiches Laufwerk: verschieben; sonst kopieren und das Original in den Papierkorb (nie endgültig weg)
                    if (! found.moveFileTo (dest))
                    {
                        if (! found.copyDirectoryTo (dest))
                        {
                            dest.deleteRecursively();
                            return Result::failure (L ("Verschieben ging nicht: ", "Could not move: ") + found.getFullPathName());
                        }
                        found.moveToTrash();
                    }
                }
                a.vst3Folder = File();   // liegt jetzt im VST3-Ordner: nichts zu merken
            }
            else
            {
                const auto folder = found.getParentDirectory();
                a.vst3Folder = folder == getVst3Folder() ? File() : folder;
            }
        }
        else if (kind == PartKind::app)
            a.appExe = found;
        else
            a.standaloneExe = found;

        setAdopted (p.id, a);
        syncProgramEntry (p);   // Programme: Startmenü + Einstellungen › Apps
        return Result::success();
    }

    Result moveToRecycleBin (PartKind kind, const File& found)
    {
        if (! found.exists())
            return Result::success();
        if (Platform::isFileInUse (versionFileOf (kind, found)))
            return Result::failure (found.getFileName() + L (" wird gerade benutzt - bitte das Programm schließen.", " is in use - please close the program."));
       #if JUCE_MAC
        if (const auto bundle = Platform::bundleOf (found); bundle != found)
            return bundle.moveToTrash() ? Result::success()
                                        : Result::failure (L ("Konnte nicht in den Papierkorb legen: ", "Could not move to the Trash: ") + bundle.getFullPathName());
       #endif
        return found.moveToTrash() ? Result::success()
                                   : Result::failure (L ("Konnte nicht in den Papierkorb legen: ", "Could not move to the Recycle Bin: ") + found.getFullPathName());
    }
}
