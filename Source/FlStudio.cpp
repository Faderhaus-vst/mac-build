#include "FlStudio.h"
#include "Lang.h"

using namespace juce;

namespace FlStudio
{
    namespace
    {
        String u (const char* s) { return String::fromUTF8 (s); }

        bool containsBytes (const MemoryBlock& data, const String& text)
        {
            const auto needle = text.toStdString();
            if (needle.empty() || data.getSize() < needle.size())
                return false;

            const auto* begin = static_cast<const char*> (data.getData());
            const auto* end = begin + data.getSize();
            return std::search (begin, end, needle.begin(), needle.end()) != end;
        }

        StringArray loadManifest (const File& f)
        {
            StringArray lines;
            if (f.existsAsFile())
                lines.addLines (f.loadFileAsString());
            lines.trim();
            lines.removeEmptyStrings();
            lines.removeDuplicates (true);
            return lines;
        }
    }

    String Result::summary() const
    {
        if (error.isNotEmpty())
            return error;

        StringArray parts;
        if (sorted > 0)       parts.add (String (sorted) + L (" einsortiert", " sorted"));
        if (alreadyThere > 0) parts.add (String (alreadyThere) + L (" schon an ihrem Platz", " already in place"));
        if (moved > 0)        parts.add (String (moved) + L (" umgezogen", " moved"));
        if (waiting > 0)      parts.add (String (waiting) + L (" warten auf den nächsten Plugin-Scan in FL Studio", " waiting for the next plugin scan in FL Studio"));
        if (foreign > 0)      parts.add (String (foreign) + L (" übersprungen (fremde Datei am Ziel)", " skipped (someone else's file at the destination)"));
        return parts.isEmpty() ? L ("Keine installierten Plugins zum Einsortieren.", "No installed plugins to sort.") : parts.joinIntoString (", ") + ".";
    }

    File defaultDatabase()
    {
        const auto db = File::getSpecialLocation (File::userDocumentsDirectory)
                            .getChildFile ("Image-Line").getChildFile ("FL Studio").getChildFile ("Presets").getChildFile ("Plugin database");
        return db.isDirectory() ? db : File();
    }

    Result sort (const File& database, const std::vector<Item>& items, const File& manifestFile)
    {
        Result result;

        if (! database.isDirectory())
        {
            result.error = L ("FL Studios Plugin-Datenbank nicht gefunden (Dokumente\\Image-Line\\FL Studio\\Presets\\Plugin database).", "FL Studio's plugin database not found (Documents\\Image-Line\\FL Studio\\Presets\\Plugin database).");
            return result;
        }

        const auto installed = database.getChildFile ("Installed").getChildFile ("Effects").getChildFile ("VST3");
        const auto effects = database.getChildFile ("Effects");
        auto manifest = loadManifest (manifestFile);
        const auto manifestBefore = manifest;

        const auto relative = [&] (const File& f) { return f.getRelativePathFrom (database).replaceCharacter ('\\', '/'); };
        const auto ours = [&] (const String& rel) { return manifest.contains (rel, true); };

        for (auto& item : items)
        {
            if (item.flFolder.isEmpty() || item.name.isEmpty())
                continue;

            const auto fileName = File::createLegalFileName (item.name) + ".fst";
            const auto source = installed.getChildFile (fileName);

            if (! source.existsAsFile())
            {
                ++result.waiting;
                result.log.add (item.name + L (": FL Studio hat noch keine .fst angelegt", ": FL Studio has not created an .fst yet"));
                continue;
            }

            MemoryBlock data;
            if (! source.loadFileAsData (data) || data.getSize() == 0)
            {
                result.log.add (item.name + L (": .fst nicht lesbar", ": .fst not readable"));
                continue;
            }

            // Gehört die .fst wirklich zu unserem Plugin? Sie enthält den Pfad zum Bundle.
            if (item.bundle.isNotEmpty() && ! containsBytes (data, item.bundle))
            {
                ++result.foreign;
                result.log.add (item.name + L (": .fst zeigt nicht auf ", ": .fst does not point to ") + item.bundle + L (" - übersprungen", " - skipped"));
                continue;
            }

            const auto folder = effects.getChildFile (File::createLegalFileName (item.flFolder));
            const auto target = folder.getChildFile (fileName);
            const auto rel = relative (target);

            if (target.existsAsFile())
            {
                MemoryBlock existing;
                target.loadFileAsData (existing);

                if (existing == data)
                    ++result.alreadyThere;
                else if (ours (rel))
                {
                    if (target.replaceWithData (data.getData(), data.getSize()))
                    {
                        ++result.sorted;
                        result.log.add (item.name + L (": aktualisiert in ", ": updated in ") + item.flFolder);
                    }
                }
                else
                {
                    ++result.foreign;
                    result.log.add (item.name + L (": in ", ": in ") + item.flFolder + L (" liegt schon eine andere Datei - nicht angefasst", " there is already another file - left untouched"));
                }
            }
            else if (folder.createDirectory().wasOk() && target.replaceWithData (data.getData(), data.getSize()))
            {
                manifest.addIfNotAlreadyThere (rel, true);
                ++result.sorted;
                result.log.add (item.name + u (" -> ") + item.flFolder);
            }
            else
            {
                result.log.add (item.name + L (": konnte nicht nach ", ": could not be copied to ") + item.flFolder + L (" kopiert werden", ""));
            }

            // Eigene Kopien in anderen Ordnern (Kategorie im Katalog geändert) entfernen - nur was wir selbst angelegt haben
            for (int i = manifest.size(); --i >= 0;)
            {
                const auto other = manifest[i];
                if (other.equalsIgnoreCase (rel) || ! other.startsWithIgnoreCase ("Effects/")
                    || ! other.fromLastOccurrenceOf ("/", false, false).equalsIgnoreCase (fileName))
                    continue;

                const auto old = database.getChildFile (other);
                if (old.existsAsFile())
                {
                    MemoryBlock oldData;
                    old.loadFileAsData (oldData);
                    if (oldData != data && ! containsBytes (oldData, item.bundle))
                        continue;   // sieht nicht mehr nach unserer Kopie aus - lieber liegen lassen
                    old.deleteFile();
                    ++result.moved;
                    result.log.add (item.name + L (": alte Kopie entfernt (", ": old copy removed (") + other + ")");
                }
                manifest.remove (i);
            }
        }

        // Umbenannte Plugins (PB X -> FH X): unsere alten Kopien, die noch auf ein früheres Bundle zeigen, entfernen,
        // sonst stehen beide Namen im Browser. Nur was im Manifest steht (also von uns angelegt wurde).
        for (auto& item : items)
            for (auto& oldBundle : item.oldBundles)
                for (int i = manifest.size(); --i >= 0;)
                {
                    const auto f = database.getChildFile (manifest[i]);
                    MemoryBlock data;
                    if (! f.existsAsFile())
                        continue;
                    if (f.loadFileAsData (data) && containsBytes (data, oldBundle) && ! containsBytes (data, item.bundle))
                    {
                        f.deleteFile();
                        manifest.remove (i);
                        ++result.moved;
                        result.log.add (item.name + L (": alte Kopie (", ": old copy (") + oldBundle + L (") entfernt", ") removed"));
                    }
                }

        if (manifest != manifestBefore)
        {
            manifestFile.getParentDirectory().createDirectory();
            manifestFile.replaceWithText (manifest.joinIntoString ("\r\n"));
        }

        return result;
    }
}
