#include "SoundPacks.h"
#include "Distribution.h"
#include "Lang.h"
#include "Platform.h"
#include "SampleLibrary.h"
#include <juce_cryptography/juce_cryptography.h>

using namespace juce;

namespace SoundPacks
{
    namespace
    {
        using Result = GitHub::Result;

        File dataFolder (const File& root)                       { return root.getChildFile (".faderhaus"); }
        File manifestFile (const File& root, const String& id)   { return dataFolder (root).getChildFile (id + ".json"); }

        bool validId (const String& id)
        {
            return id.isNotEmpty() && id.length() <= 60 && id.containsOnly ("abcdefghijklmnopqrstuvwxyz0123456789-");
        }

        /** Nur Dateien aus der eigenen Organisation (oder im Test: neben der Testliste). */
        bool allowedUrl (const String& url)
        {
            if (indexOverride != File())
                return url.isNotEmpty() && File::createLegalFileName (url) == url;

            const auto org = String (dist::org) + "/";
            return (url.startsWith ("https://github.com/" + org) || url.startsWith ("https://raw.githubusercontent.com/" + org))
                && ! url.contains ("..");
        }

        Result download (const String& url, int64 size, const File& target, const std::function<bool (float)>& progress)
        {
            if (indexOverride != File())
            {
                FileInputStream in (indexOverride.getSiblingFile (url));
                target.deleteFile();
                FileOutputStream out (target);
                if (! in.openedOk() || ! out.openedOk())
                    return Result::failure (L ("Download nicht gefunden: ", "Download not found: ") + url);

                HeapBlock<char> buffer (1 << 20);
                for (int64 done = 0; ! in.isExhausted();)
                {
                    const int n = in.read (buffer, 1 << 20);
                    if (n <= 0 || ! out.write (buffer, (size_t) n))
                        return Result::failure (L ("Download fehlgeschlagen.", "Download failed."));
                    done += n;
                    if (progress && ! progress (size > 0 ? (float) ((double) done / (double) size) : 0.0f))
                        return Result::failure (L ("Abgebrochen.", "Cancelled."));
                }
                return Result::success();
            }

            GitHub::Asset asset;
            asset.name = target.getFileName();
            asset.downloadUrl = url;
            asset.size = size;
            return GitHub::downloadAsset (asset, {}, target, progress);
        }

        /** Vorhandener Ordner mit diesem Namen, egal wie groß/klein geschrieben, sonst der neue Name. */
        File folderNamed (const File& parent, const String& name)
        {
            for (auto& d : parent.findChildFiles (File::findDirectories, false))
                if (d.getFileName().equalsIgnoreCase (name))
                    return d;
            return parent.getChildFile (File::createLegalFileName (name));
        }

        void deleteIfEmpty (const File& folder)
        {
            if (folder.isDirectory() && folder.getNumberOfChildFiles (File::findFilesAndDirectories) == 0)
                folder.deleteFile();
        }

        struct Entry { String path; int64 size = 0; int64 modified = 0; };

        struct Manifest
        {
            String version, name;
            std::vector<Entry> files;
            StringArray folders;   // vom Pack angelegte Ordner, tiefste zuerst
        };

        bool readManifest (const File& root, const String& id, Manifest& m)
        {
            if (! validId (id) || ! root.isDirectory())
                return false;

            const auto json = JSON::parse (manifestFile (root, id));
            m.version = json["version"].toString();
            m.name = json["name"].toString();
            if (m.version.isEmpty())
                return false;

            const auto inside = [&root] (const String& path) { return path.isNotEmpty() && root.getChildFile (path).isAChildOf (root); };

            if (auto* files = json["files"].getArray())
                for (auto& f : *files)
                    if (inside (f["path"].toString()))
                        m.files.push_back ({ f["path"].toString(), (int64) f["size"], (int64) f["modified"] });

            if (auto* folders = json["folders"].getArray())
                for (auto& f : *folders)
                    if (inside (f.toString()))
                        m.folders.add (f.toString());
            return true;
        }

        bool writeManifest (const File& root, const String& id, const Manifest& m)
        {
            Array<var> files, folders;
            for (auto& f : m.files)
            {
                auto* o = new DynamicObject();
                o->setProperty ("path", f.path);
                o->setProperty ("size", f.size);
                o->setProperty ("modified", f.modified);
                files.add (var (o));
            }
            for (auto& f : m.folders)
                folders.add (f);

            auto* o = new DynamicObject();
            o->setProperty ("version", m.version);
            o->setProperty ("name", m.name);
            o->setProperty ("folders", folders);
            o->setProperty ("files", files);
            return manifestFile (root, id).replaceWithText (JSON::toString (var (o)));
        }

        bool untouched (const File& f, const Entry& e)
        {
            return f.existsAsFile() && f.getSize() == e.size && std::abs (f.getLastModificationTime().toMilliseconds() - e.modified) < 3000;
        }

        /** Unveränderte Dateien des Packs in einen Ordner verschieben und leere Pack-Ordner aufräumen. */
        bool moveAway (const File& root, const Manifest& m, const File& target, std::vector<std::pair<File, File>>& moved)
        {
            for (auto& e : m.files)
            {
                const auto f = root.getChildFile (e.path);
                if (! untouched (f, e))
                    continue;

                const auto to = target.getChildFile (e.path);
                to.getParentDirectory().createDirectory();
                if (! f.moveFileTo (to))
                    return false;
                moved.push_back ({ f, to });
            }
            return true;
        }

        void moveBack (const std::vector<std::pair<File, File>>& moved)
        {
            for (auto& [from, to] : moved)
            {
                from.getParentDirectory().createDirectory();
                to.moveFileTo (from);
            }
        }

        /** Nach einem Absturz mittendrin: zur Seite gelegte Sounds zurück an ihren Platz, dann den Ordner löschen. */
        void recover (const File& root, const File& temp, const File& aside)
        {
            if (aside.isDirectory())
                for (auto& f : aside.findChildFiles (File::findFiles, true))
                    if (const auto to = root.getChildFile (f.getRelativePathFrom (aside)); ! to.exists())
                    {
                        to.getParentDirectory().createDirectory();
                        f.moveFileTo (to);
                    }
            temp.deleteRecursively();
        }
    }

    String Pack::localDescription() const
    {
        const auto& mine = lang::isGerman() ? description : descriptionEn;
        return mine.isNotEmpty() ? mine : (lang::isGerman() ? descriptionEn : description);
    }

    bool parse (const String& text, std::vector<Pack>& out)
    {
        out.clear();
        const auto json = JSON::parse (text);
        auto* packs = json["packs"].getArray();
        if (packs == nullptr)
            return false;

        for (auto& p : *packs)
        {
            Pack k;
            k.id = p["id"].toString();
            k.name = File::createLegalFileName (p["name"].toString().trim());
            k.genre = File::createLegalFileName (p["genre"].toString().trim());
            k.version = p["version"].toString();
            k.description = p["description"].toString();
            k.descriptionEn = p["description_en"].toString();
            k.license = p["license"].toString();
            k.url = p["url"].toString();
            k.preview = p["preview"].toString();
            k.sha256 = p["sha256"].toString().toLowerCase();
            k.size = (int64) p["size"];
            k.sounds = (int) p["sounds"];

            const auto okName = [] (const String& s) { return s.isNotEmpty() && ! s.startsWithChar ('.'); };
            if (! validId (k.id) || ! okName (k.name) || ! okName (k.genre) || k.version.isEmpty() || k.size <= 0
                || k.sha256.length() != 64 || ! allowedUrl (k.url))
                continue;
            if (! allowedUrl (k.preview))
                k.preview = {};
            out.push_back (k);
        }
        return true;
    }

    Result fetch (std::vector<Pack>& out)
    {
        out.clear();
        String text;
        if (indexOverride != File())
            text = indexOverride.loadFileAsString();
        else if (const auto r = GitHub::getPublicText (dist::rawUrl (dist::publicRepo, "soundpacks.json"), text); ! r.ok)
            return r.status == 404 ? Result::success() : r;

        return parse (text, out) ? Result::success()
                                 : Result::failure (L ("Die Liste der Soundpacks ist nicht lesbar.", "The list of sound packs could not be read."));
    }

    String installedVersion (const File& root, const String& id)
    {
        Manifest m;
        if (! readManifest (root, id, m))
            return {};

        // alles von Hand gelöscht: gilt als nicht geladen
        for (auto& f : m.files)
            if (root.getChildFile (f.path).existsAsFile())
                return m.version;
        return {};
    }

    Result install (const File& root, const Pack& pack, const std::function<bool (float)>& progress)
    {
        if (! root.isDirectory())
            return Result::failure (L ("Der Speicherort ist nicht erreichbar.", "The location is not available."));

        if (const auto space = root.getBytesFreeOnVolume(); space > 0 && space < pack.size * 5 / 2)
            return Result::failure (L ("Zu wenig freier Speicherplatz.", "Not enough free disk space."));

        const auto data = dataFolder (root);
        const auto temp = data.getChildFile ("temp-" + pack.id);   // gleiches Laufwerk: einsortieren ist nur Verschieben
        recover (root, temp, temp.getChildFile ("old"));
        if (temp.createDirectory().failed())
            return Result::failure (L ("Im Speicherort kann nicht geschrieben werden.", "Cannot write to the location."));

       #if JUCE_WINDOWS
        Platform::hideFolder (data);   // unter macOS und Linux verbirgt ihn schon der Punkt
       #endif

        const auto cleanUp = [&temp, &data] { temp.deleteRecursively(); deleteIfEmpty (data); };
        const auto fail = [&cleanUp] (const Result& r) { cleanUp(); return r; };

        // 1. laden und prüfen
        const auto zip = temp.getChildFile ("pack.zip");
        if (const auto r = download (pack.url, pack.size, zip, [&progress] (float p) { return progress == nullptr || progress (p * 0.94f); }); ! r.ok)
            return fail (r);

        if (zip.getSize() != pack.size || SHA256 (zip).toHexString() != pack.sha256)
            return fail (Result::failure (L ("Der Download ist beschädigt. Bitte noch einmal laden.", "The download is damaged. Please try again.")));

        if (progress != nullptr && ! progress (0.96f))
            return fail (Result::failure (L ("Abgebrochen.", "Cancelled.")));

        // 2. entpacken; nur <Bereich>/<Sound> zählt
        const auto files = temp.getChildFile ("files");
        {
            ZipFile archive (zip);
            if (archive.getNumEntries() == 0 || archive.uncompressTo (files, true).failed())
                return fail (Result::failure (L ("Das Pack ließ sich nicht entpacken.", "The pack could not be unpacked.")));
        }

        // 3. ältere Version zur Seite legen
        Manifest old;
        std::vector<std::pair<File, File>> away, placed;
        const bool hadOld = readManifest (root, pack.id, old);
        if (hadOld && ! moveAway (root, old, temp.getChildFile ("old"), away))
        {
            moveBack (away);
            return fail (Result::failure (L ("Die alte Version wird gerade benutzt. Schließe die DAW und versuche es noch einmal.",
                                             "The old version is in use. Close your DAW and try again.")));
        }

        // 4. einsortieren
        Manifest m { pack.version, pack.name, {}, {} };
        const auto genre = folderNamed (root, pack.genre);
        StringArray existing;
        for (auto& d : genre.findChildFiles (File::findDirectories, false))
            existing.add (d.getFileName());

        const auto makeFolder = [&m, &root] (const File& f)
        {
            if (f.isDirectory())
                return true;
            m.folders.insert (0, f.getRelativePathFrom (root).replaceCharacter ('\\', '/'));
            return f.createDirectory().wasOk();
        };

        bool ok = makeFolder (genre);
        for (auto& areaDir : files.findChildFiles (File::findDirectories, false))
        {
            const auto match = SampleLibrary::matchExistingArea (areaDir.getFileName(), existing);   // "Hat" statt neu "Hi Hats"
            const auto area = match.isNotEmpty() ? genre.getChildFile (match) : folderNamed (genre, areaDir.getFileName());
            const auto target = area.getChildFile (pack.name);

            for (auto& f : areaDir.findChildFiles (File::findFiles, false))
            {
                if (! ok || ! SampleLibrary::isSound (f))
                    continue;

                ok = makeFolder (area) && makeFolder (target);
                const auto to = target.getNonexistentChildFile (f.getFileNameWithoutExtension(), f.getFileExtension());
                ok = ok && f.moveFileTo (to);
                if (ok)
                {
                    placed.push_back ({ f, to });
                    m.files.push_back ({ to.getRelativePathFrom (root).replaceCharacter ('\\', '/'), to.getSize(), to.getLastModificationTime().toMilliseconds() });
                }
            }
        }

        // Ordner der alten Version gehören weiter zum Pack
        for (auto& f : old.folders)
            m.folders.addIfNotAlreadyThere (f);
        std::stable_sort (m.folders.begin(), m.folders.end(), [] (const String& a, const String& b) { return a.length() > b.length(); });

        if (! ok || m.files.empty() || ! writeManifest (root, pack.id, m))
        {
            for (auto& p : placed)
                p.second.deleteFile();
            for (auto& f : m.folders)
                deleteIfEmpty (root.getChildFile (f));
            moveBack (away);
            if (hadOld)
                writeManifest (root, pack.id, old);
            return fail (Result::failure (m.files.empty() && ok ? L ("In diesem Pack sind keine Sounds.", "There are no sounds in this pack.")
                                                                : L ("Die Sounds konnten nicht gespeichert werden.", "The sounds could not be saved.")));
        }

        for (auto& f : m.folders)
            deleteIfEmpty (root.getChildFile (f));
        cleanUp();
        if (progress != nullptr)
            progress (1.0f);
        return Result::success();
    }

    Result remove (const File& root, const String& id)
    {
        Manifest m;
        if (! readManifest (root, id, m))
            return Result::failure (L ("Dieses Pack ist nicht geladen.", "This pack is not installed."));

        // erst sammeln, dann ein einziger Eintrag im Papierkorb
        const auto temp = dataFolder (root).getChildFile ("remove-" + id);
        const auto bin = temp.getChildFile (File::createLegalFileName (m.name));
        recover (root, temp, bin);
        std::vector<std::pair<File, File>> moved;
        const bool ok = moveAway (root, m, bin, moved);
        if (! ok || (! moved.empty() && ! bin.moveToTrash()))
        {
            moveBack (moved);
            temp.deleteRecursively();
            return Result::failure (L ("Einige Sounds werden gerade benutzt. Schließe die DAW und versuche es noch einmal.",
                                       "Some sounds are in use. Close your DAW and try again."));
        }

        temp.deleteRecursively();
        for (auto& f : m.folders)
            deleteIfEmpty (root.getChildFile (f));
        manifestFile (root, id).deleteFile();
        deleteIfEmpty (dataFolder (root));
        return Result::success();
    }

    Result fetchPreview (const Pack& pack, File& out)
    {
        if (pack.preview.isEmpty())
            return Result::failure (L ("Keine Hörprobe.", "No preview."));

        out = File::getSpecialLocation (File::tempDirectory).getChildFile ("Faderhaus Previews").getChildFile (pack.id + "-" + File::createLegalFileName (pack.version) + ".mp3");
        if (out.existsAsFile())
            return Result::success();

        const auto part = out.withFileExtension ("part");
        part.getParentDirectory().createDirectory();
        const auto r = download (pack.preview, 0, part, [] (float) { return true; });
        if (! r.ok || ! part.moveFileTo (out))
        {
            part.deleteFile();
            return r.ok ? Result::failure (L ("Die Hörprobe konnte nicht gespeichert werden.", "The preview could not be saved.")) : r;
        }
        return r;
    }
}
