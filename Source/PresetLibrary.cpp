#include "PresetLibrary.h"
#include "PresetFormats.h"
#include "Platform.h"

using namespace juce;

namespace PresetLibrary
{
    namespace
    {
        String compact (const String& s)
        {
            String out;
            for (auto c : s.toLowerCase())
                if (CharacterFunctions::isLetterOrDigit (c))
                    out << String::charToString (c);
            return out;
        }

        bool isHidden (const File& f)
        {
            const auto n = f.getFileName();
            return n.startsWithChar ('.') || n.equalsIgnoreCase ("__MACOSX");
        }

        struct Area { const char* name; StringArray folders, codes, words; };

        /** folders: ganze Ordnernamen bzw. Kategorien; codes: Kürzel am Anfang ("BA - Cellar"); words: Wörter im Namen. */
        const std::vector<Area>& areas()
        {
            static const std::vector<Area> a = {
                { "Bass",      { "bass", "basses", "baesse", "bässe", "808", "808s", "sub", "subs", "reese", "reeses", "basslines", "wobble", "growl", "growls" },
                               { "BA", "BS", "BAS", "SB", "BASS", "RS", "808" },          { "bass", "808", "sub", "reese", "wobble", "growl", "bassline" } },
                { "Keys",      { "keys", "key", "piano", "pianos", "epiano", "epianos", "electricpiano", "organ", "organs", "bell", "bells", "mallet", "mallets", "keysandmallets", "keyboards", "keyboard", "tasten", "chord", "chords", "stab", "stabs" },
                               { "KY", "KEY", "KEYS", "PN", "PI", "EP", "OR", "ORG", "BL", "BELL", "ML", "CH", "CD", "ST" },
                               { "keys", "piano", "epiano", "ep", "rhodes", "wurli", "wurlitzer", "clav", "clavinet", "harpsichord", "organ", "bell", "bells", "glockenspiel", "celesta", "marimba", "vibraphone", "vibes", "kalimba", "xylophone", "mallet", "chord", "chords", "stab", "stabs" } },
                { "Plucks",    { "pluck", "plucks", "plucked", "gezupft", "guitar", "guitars" }, { "PL", "PK", "PLK", "PLUCK", "GT", "GTR" }, { "pluck", "plucks", "plucked", "koto", "harp", "guitar", "banjo", "sitar", "pizz", "pizzicato", "string pluck" } },
                { "Leads",     { "lead", "leads", "synthlead", "synthleads", "melody", "melodies", "sololead" }, { "LD", "LE", "LEAD", "SL" }, { "lead", "leads", "whistle", "flute", "saw lead" } },
                { "Pads",      { "pad", "pads", "flächen", "flaechen", "fläche", "warmpads", "strings", "string", "choir", "choirs" }, { "PD", "PA", "PAD", "STR" }, { "pad", "pads", "strings", "choir", "voices", "ensemble" } },
                { "Sequences", { "sequence", "sequences", "sequenz", "sequenzen", "seq", "seqs", "arp", "arps", "arpeggio", "arpeggios", "arpeggiated", "rhythmic", "sequencer", "motion" }, { "SQ", "SEQ", "AR", "ARP" }, { "seq", "sequence", "arp", "arps", "arpeggio", "arpeggiated" } },
                { "Brass",     { "brass", "brasses", "horns", "bläser" }, { "BR", "BRS" }, { "brass", "horn", "horns", "trumpet", "trombone" } },
                { "Vocals",    { "vocal", "vocals", "vox", "voice", "voices" }, { "VX", "VO", "VOX" }, { "vox", "vocal", "vocals", "talkbox" } },
                { "Drums",     { "drum", "drums", "percussion", "perc", "kick", "kicks", "snare", "snares", "hats", "hihats" }, { "DR", "PC", "PERC", "KD" }, { "kick", "snare", "hat", "hats", "clap", "perc", "tom", "drum", "drums", "cymbal" } },
                { "Textures",  { "texture", "textures", "textur", "texturen", "atmo", "atmos", "atmosphere", "atmospheres", "ambient", "ambience", "drone", "drones", "soundscape", "soundscapes" }, { "TX", "AT", "ATM", "DN", "SC" }, { "texture", "atmo", "atmos", "atmosphere", "ambient", "ambience", "drone", "soundscape" } },
                { "FX",        { "fx", "sfx", "effects", "effekte", "effect", "riser", "risers", "impact", "impacts", "downlifter", "uplifter" }, { "FX", "SF", "SFX", "RI" }, { "fx", "sfx", "riser", "impact", "sweep", "whoosh", "uplifter", "downlifter", "noise", "laser", "siren", "zap" } },
            };
            return a;
        }

        StringArray wordsOf (const String& name)
        {
            // "TalkingBass 01" -> talking, bass, 01
            String spaced;
            juce_wchar prev = 0;
            for (auto c : name)
            {
                if (CharacterFunctions::isUpperCase (c) && CharacterFunctions::isLowerCase (prev))
                    spaced << ' ';
                spaced << (CharacterFunctions::isLetterOrDigit (c) ? String::charToString (c) : String (" "));
                prev = c;
            }
            return StringArray::fromTokens (spaced.toLowerCase(), " ", "");
        }

        String fromName (const String& name)
        {
            // Kürzel vorn: "BA - Cellar", "[PD] First", "LD_Neon", "Bass - x"
            auto code = name.trimStart().trimCharactersAtStart ("[(");
            const int end = code.indexOfAnyOf (" -_])");
            if (end >= 2 && end <= 5)
            {
                const auto rest = code.substring (end);
                code = code.substring (0, end);
                const bool marked = name.trimStart().startsWithChar ('[') || name.trimStart().startsWithChar ('(')
                                 || rest.startsWithChar ('_') || rest.startsWithChar ('-') || rest.startsWith (" -") || rest.startsWith (" _");
                if (marked && code == code.toUpperCase())
                    for (auto& a : areas())
                        if (a.codes.contains (code))
                            return a.name;
            }

            // Wörter; das letzte Wort sagt meist, was es ist ("String Bass" ist ein Bass)
            const auto w = wordsOf (name);
            for (int i = w.size(); --i >= 0;)
                for (auto& a : areas())
                    if (a.words.contains (w[i]))
                        return a.name;

            // zusammengeschrieben: "Subbass", "Synthlead"
            for (auto& word : w)
                for (auto* s : { "bass", "lead", "pluck", "piano", "arp" })
                    if (word.length() > 5 && word.endsWith (s) && ! word.endsWith ("sharp"))
                        return standardFolderFor (s);
            return {};
        }
    }

    StringArray standardFolders()
    {
        StringArray s;
        for (auto& a : areas())
            s.add (a.name);
        return s;
    }

    String unsorted() { return "Misc"; }

    String standardFolderFor (const String& folderName)
    {
        const auto c = compact (folderName.trimCharactersAtStart ("0123456789 -_."));   // "01 Bass"
        const auto all = c.isEmpty() ? compact (folderName) : c;
        for (auto& a : areas())
            if (compact (a.name) == all || a.folders.contains (all))
                return a.name;

        // "Bass Presets", "Synth Leads"
        const auto w = wordsOf (folderName);
        if (w.size() <= 3)
            for (int i = w.size(); --i >= 0;)
                for (auto& a : areas())
                    if (a.folders.contains (w[i]))
                        return a.name;
        return {};
    }

    String classify (const File& f, const File& root)
    {
        if (root != File())
            for (auto dir = f.getParentDirectory(); dir != root && dir.isAChildOf (root); dir = dir.getParentDirectory())
                if (auto a = standardFolderFor (dir.getFileName()); a.isNotEmpty())
                    return a;

        const auto info = PresetFormats::read (f);
        if (auto a = standardFolderFor (info.category); a.isNotEmpty())
            return a;
        if (auto a = fromName (f.getFileNameWithoutExtension()); a.isNotEmpty())
            return a;
        for (auto& t : info.tags)
            if (auto a = standardFolderFor (t); a.isNotEmpty())
                return a;
        if (root == File())
            return standardFolderFor (f.getParentDirectory().getFileName());
        return {};
    }

    std::vector<Folder> scan (const File& root, const std::function<bool()>& shouldStop)
    {
        std::vector<Folder> found;
        if (! root.isDirectory())
            return found;

        const auto folderFor = [&found, &root] (const String& name) -> Folder&
        {
            for (auto& f : found)
                if (f.name.equalsIgnoreCase (name))
                    return f;
            found.push_back ({ name, root.getChildFile (File::createLegalFileName (name)), {} });
            return found.back();
        };
        const auto stop = [&shouldStop] { return shouldStop && shouldStop(); };

        // lose Presets direkt im Speicherort
        for (const auto& e : RangedDirectoryIterator (root, false, "*", File::findFiles))
            if (PresetFormats::isPreset (e.getFile()))
            {
                if (stop()) return found;
                const auto area = classify (e.getFile(), root);
                folderFor (area.isNotEmpty() ? area : unsorted()).files.add (e.getFile());
            }

        for (auto& dir : root.findChildFiles (File::findDirectories, false))
        {
            if (isHidden (dir))
                continue;

            Array<File> files;
            bool nested = false;    // enthält der Ordner selbst Bereiche ("Mein Pack/Bass/...")?
            const auto own = standardFolderFor (dir.getFileName());
            for (const auto& e : RangedDirectoryIterator (dir, true, "*", File::findFiles, File::FollowSymlinks::noCycles))
            {
                if (stop()) return found;
                const auto f = e.getFile();
                if (! PresetFormats::isPreset (f) || f.getFullPathName().contains ("__MACOSX"))
                    continue;
                files.add (f);
                if (own.isEmpty() && ! nested)
                    for (auto p = f.getParentDirectory(); p != dir && p.isAChildOf (dir); p = p.getParentDirectory())
                        nested = nested || standardFolderFor (p.getFileName()).isNotEmpty();
            }

            // Ein Pack aus vielen Bereichen ohne Unterordner dafür ("Packs/keys-and-mallets/presets") sortiert die App nach Preset
            const bool isPack = own.isEmpty() && (nested || dir.getChildFile ("pack.json").existsAsFile() || dir.getFileName().equalsIgnoreCase ("Packs")
                                                  || dir.getFileName().equalsIgnoreCase ("User") || dir.getFileName().equalsIgnoreCase ("Factory"));
            if (! isPack)
            {
                auto& target = folderFor (own.isNotEmpty() && ! root.getChildFile (own).isDirectory() ? own : dir.getFileName());
                target.folder = dir;
                target.files.addArray (files);
                continue;
            }
            for (auto& f : files)
            {
                if (stop()) return found;
                const auto area = classify (f, root);
                folderFor (area.isNotEmpty() ? area : unsorted()).files.add (f);
            }
        }

        const auto order = standardFolders();
        const auto rank = [&order] (const Folder& f)
        {
            const int i = order.indexOf (f.name, true);
            return i >= 0 ? i : f.name == unsorted() ? 1000 : 500;
        };
        for (auto& f : found)
            std::sort (f.files.begin(), f.files.end(), [] (const File& a, const File& b)
            {
                return a.getFileNameWithoutExtension().compareNatural (b.getFileNameWithoutExtension()) < 0;
            });
        std::sort (found.begin(), found.end(), [&rank] (const Folder& a, const Folder& b)
        {
            const int x = rank (a), y = rank (b);
            return x != y ? x < y : a.name.compareNatural (b.name) < 0;
        });
        return found;
    }

    Array<File> collect (const Array<File>& sources)
    {
        Array<File> out;
        for (auto& s : sources)
        {
            if (s.isDirectory())
            {
                for (const auto& e : RangedDirectoryIterator (s, true, "*", File::findFiles, File::FollowSymlinks::noCycles))
                    if (PresetFormats::isPreset (e.getFile()) && ! e.getFile().getFullPathName().contains ("__MACOSX"))
                        out.add (e.getFile());
            }
            else if (PresetFormats::isPreset (s) && s.existsAsFile())
                out.add (s);
        }
        return out;
    }

    File freeTarget (const File& folder, const File& source)
    {
        auto target = folder.getChildFile (source.getFileName());
        for (int n = 2; target.exists(); ++n)
            target = folder.getChildFile (source.getFileNameWithoutExtension() + " (" + String (n) + ")" + source.getFileExtension());
        return target;
    }

    int import (const File& root, const std::vector<ImportItem>& items, StringArray& errors)
    {
        int copied = 0;
        for (auto& item : items)
        {
            const auto folder = root.getChildFile (File::createLegalFileName (item.folder.isNotEmpty() ? item.folder : unsorted()));
            folder.createDirectory();

            const auto same = folder.getChildFile (item.source.getFileName());
            if (same.existsAsFile() && (same == item.source || same.hasIdenticalContentTo (item.source)))
            {
                ++copied;      // liegt schon genau so da
                continue;
            }
            if (item.source.copyFileTo (freeTarget (folder, item.source)))
                ++copied;
            else
                errors.add (item.source.getFileName());
        }
        return copied;
    }

    //==============================================================================
    std::vector<Instrument> load (const File& listFile)
    {
        std::vector<Instrument> out;
        const auto json = JSON::parse (listFile);
        if (const auto* list = json["instruments"].getArray())
            for (auto& v : *list)
            {
                Instrument i;
                i.id = v["id"].toString();
                i.name = v["name"].toString();
                const auto path = [&v] (const char* key) { const auto p = v[key].toString(); return File::isAbsolutePath (p) ? File (p) : File(); };
                i.folder = path ("folder");
                i.plugin = path ("plugin");
                if (i.id.isNotEmpty() && i.name.isNotEmpty())
                    out.push_back (i);
            }
        return out;
    }

    bool save (const File& listFile, const std::vector<Instrument>& instruments)
    {
        Array<var> list;
        for (auto& i : instruments)
        {
            auto* o = new DynamicObject();
            o->setProperty ("id", i.id);
            o->setProperty ("name", i.name);
            o->setProperty ("folder", i.folder.getFullPathName());
            o->setProperty ("plugin", i.plugin.getFullPathName());
            list.add (var (o));
        }
        auto* root = new DynamicObject();
        root->setProperty ("format", 1);
        root->setProperty ("instruments", list);
        listFile.getParentDirectory().createDirectory();
        return listFile.replaceWithText (JSON::toString (var (root)));
    }

    String newId (const String& name, const std::vector<Instrument>& existing)
    {
        const auto base = compact (name).retainCharacters ("abcdefghijklmnopqrstuvwxyz0123456789");
        const auto taken = [&existing] (const String& id) { return std::any_of (existing.begin(), existing.end(), [&id] (auto& i) { return i.id == id; }); };
        auto id = base.isNotEmpty() ? base : String ("instrument");
        for (int n = 2; taken (id); ++n)
            id = (base.isNotEmpty() ? base : String ("instrument")) + "-" + String (n);
        return id;
    }

    String plainName (const String& name)
    {
        auto n = name.toLowerCase().upToFirstOccurrenceOf ("(", false, false).trim();
        for (auto* prefix : { "fh ", "pb ", "faderhaus " })
            if (n.startsWith (prefix))
                n = n.substring ((int) std::strlen (prefix));
        return compact (n);
    }

    File knownPresetFolder (const String& name)
    {
        const auto plain = plainName (name);
        const auto docs = File::getSpecialLocation (File::userDocumentsDirectory);
        Array<File> candidates;
        if (plain == "serum2")      candidates.addArray ({ docs.getChildFile ("Xfer/Serum 2 Presets/Presets/User"), docs.getChildFile ("Xfer/Serum 2 Presets/Presets") });
        else if (plain == "serum")  candidates.add (docs.getChildFile ("Xfer/Serum Presets/Presets/User"));
        else if (plain == "vital")  candidates.addArray ({ docs.getChildFile ("Vital/User/Presets"), docs.getChildFile ("Vital") });
        else if (plain.isNotEmpty())
            for (auto& d : docs.getChildFile ("Faderhaus/Presets").findChildFiles (File::findDirectories, false))
                if (plainName (d.getFileName()) == plain)
                    candidates.add (d);
        for (auto& c : candidates)
            if (c.isDirectory())
                return c;
        return {};
    }

    Array<File> installedPlugins (const Array<File>& extra)
    {
        Array<File> roots (extra), out;
       #if JUCE_WINDOWS
        roots.addIfNotAlreadyThere (File::getSpecialLocation (File::globalApplicationsDirectory).getChildFile ("Common Files/VST3"));
        roots.addIfNotAlreadyThere (File::getSpecialLocation (File::windowsLocalAppData).getChildFile ("Programs/Common/VST3"));
       #elif JUCE_MAC
        roots.addIfNotAlreadyThere (File ("/Library/Audio/Plug-Ins/VST3"));
        roots.addIfNotAlreadyThere (File::getSpecialLocation (File::userHomeDirectory).getChildFile ("Library/Audio/Plug-Ins/VST3"));
       #else
        roots.addIfNotAlreadyThere (File::getSpecialLocation (File::userHomeDirectory).getChildFile (".vst3"));
        roots.addIfNotAlreadyThere (File ("/usr/lib/vst3"));
        roots.addIfNotAlreadyThere (File ("/usr/local/lib/vst3"));
       #endif

        std::vector<std::pair<File, int>> stack;
        for (auto& r : roots)
            stack.push_back ({ r, 0 });
        while (! stack.empty())
        {
            const auto [dir, depth] = stack.back();
            stack.pop_back();
            for (const auto& e : RangedDirectoryIterator (dir, false, "*", File::findFilesAndDirectories))
            {
                const auto f = e.getFile();
                if (f.hasFileExtension (".vst3"))
                    out.addIfNotAlreadyThere (f);
                else if (e.isDirectory() && depth < 4 && ! f.isSymbolicLink())
                    stack.push_back ({ f, depth + 1 });
            }
        }
        std::sort (out.begin(), out.end(), [] (const File& a, const File& b)
        {
            return a.getFileNameWithoutExtension().compareNatural (b.getFileNameWithoutExtension()) < 0;
        });
        return out;
    }

    File matchPlugin (const String& instrumentName, const Array<File>& plugins)
    {
        const auto plain = plainName (instrumentName);
        if (plain.isEmpty())
            return {};

        File best;
        int bestScore = 0;
        for (auto& p : plugins)
        {
            const auto file = p.getFileNameWithoutExtension();
            const auto other = plainName (file);
            int score = other == plain ? 10 : 0;
            if (score == 0 && plain.length() >= 5 && other.startsWith (plain) && ! CharacterFunctions::isDigit (other[plain.length()]))
                score = 5;                                      // "Omnisphere" - "Omnisphere FX" nur, wenn es nichts Genaueres gibt
            if (score > 0 && file.containsIgnoreCase ("(test)"))
                --score;                                        // Testversion nur, wenn es keine andere gibt
            if (score > bestScore) { best = p; bestScore = score; }
        }
        return best;
    }
}
