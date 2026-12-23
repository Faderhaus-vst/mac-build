#include "PluginFinder.h"
#include "Platform.h"

using namespace juce;

namespace PluginFinder
{
    bool isSkippedFolder (const File& folder)
    {
        const auto name = folder.getFileName();
        if (name.startsWithChar ('$') || name.startsWithChar ('.'))   // $Recycle.Bin, $WinREAgent, .git …
            return true;

        static const StringArray skipped { "Windows", "System Volume Information", "Recovery", "WindowsApps", "WinSxS",
                                           "node_modules", "Config.Msi", "PerfLogs", "proc", "sys", "dev", "run", "snap" };
        return skipped.contains (name, true);
    }

    String versionOf (Installer::PartKind kind, const File& location)
    {
        if (auto v = Platform::getFileVersion (Installer::versionFileOf (kind, location)); v.isNotEmpty())
            return v;

        if (kind == Installer::PartKind::vst3)
        {
            const auto info = JSON::parse (location.getChildFile ("Contents").getChildFile ("Resources").getChildFile ("moduleinfo.json"));
            if (const auto v = info.getProperty ("Version", {}).toString(); v.isNotEmpty())
                return v;
        }
        return {};
    }

    std::vector<Found> search (const File& root, const std::vector<Product>& products, Control& control, int maxDepth, int maxFolders)
    {
        // Namen -> (Produkt, Teil, früherer Name?), ohne Groß/Klein
        struct Match { int product; Installer::PartKind kind; bool oldName; };
        std::map<String, std::vector<Match>> bundles, exes;
        using K = Installer::PartKind;

        for (int i = 0; i < (int) products.size(); ++i)
        {
            const auto& p = products[(size_t) i];
            if (p.vst3.isUsed())
            {
                bundles[p.vst3.bundle.toLowerCase()].push_back ({ i, K::vst3, false });
                for (auto& old : p.vst3.oldBundles)
                    bundles[old.toLowerCase()].push_back ({ i, K::vst3, true });
            }
            for (auto kind : { K::app, K::standalone })
            {
                const auto& part = Installer::getPart (p, kind);
                if (! part.isUsed())
                    continue;
                if (part.exe.isNotEmpty())
                    exes[part.exe.toLowerCase()].push_back ({ i, kind, false });
                for (auto& rel : part.oldInstalls)
                    exes[rel.fromLastOccurrenceOf ("/", false, false).toLowerCase()].push_back ({ i, kind, true });
            }
        }

        std::vector<Found> found;
        const auto add = [&] (const File& f, const Match& m)
        {
            Found r;
            r.productId = products[(size_t) m.product].id;
            r.kind = m.kind;
            r.location = f;
            r.oldName = m.oldName;
            r.version = versionOf (m.kind, f);
            found.push_back (r);
        };

        // Tiefensuche ohne Rekursion (tiefe Ordnerbäume), Verknüpfungen nie betreten (keine Schleifen, keine fremden Laufwerke)
        std::vector<std::pair<File, int>> stack { { root, 0 } };
        while (! stack.empty() && ! control.cancel.load() && control.foldersScanned.load() < maxFolders)
        {
            const auto [dir, depth] = stack.back();
            stack.pop_back();
            ++control.foldersScanned;

            for (const auto& entry : RangedDirectoryIterator (dir, false, "*", File::findFilesAndDirectories | File::ignoreHiddenFiles))
            {
                if (control.cancel.load())
                    break;

                const auto& f = entry.getFile();
                if (entry.isDirectory())
                {
                    if (f.isSymbolicLink())
                        continue;

                    if (f.hasFileExtension (".vst3"))
                    {
                        // Bundle: passt der Name, gefunden - hinein geht es nie
                        if (const auto it = bundles.find (f.getFileName().toLowerCase()); it != bundles.end())
                            for (auto& m : it->second)
                                add (f, m);
                        continue;
                    }

                    if (Platform::isMac && f.hasFileExtension (".app"))
                    {
                        const auto name = f.getFileNameWithoutExtension();
                        if (const auto it = exes.find (Platform::exeName (name + ".exe").toLowerCase()); it != exes.end())
                            for (auto& m : it->second)
                                add (f.getChildFile ("Contents/MacOS/" + name), m);
                        continue;
                    }

                    if (depth < maxDepth && ! isSkippedFolder (f))
                        stack.push_back ({ f, depth + 1 });
                }
                else if (Platform::isMac) {}   // Programme sind dort Ordner (oben)
                else if (Platform::isLinux ? f.getFileExtension().isEmpty() && ! f.isSymbolicLink() : f.hasFileExtension (".exe"))
                {
                    if (const auto it = exes.find (f.getFileName().toLowerCase()); it != exes.end())
                        for (auto& m : it->second)
                            add (f, m);
                }
            }
        }

        // feste Reihenfolge (Produkt, dann Pfad), damit Dialog und Tests immer gleich aussehen
        std::sort (found.begin(), found.end(), [] (const Found& a, const Found& b)
        {
            return a.productId != b.productId ? a.productId < b.productId : a.location.getFullPathName() < b.location.getFullPathName();
        });
        return found;
    }
}
