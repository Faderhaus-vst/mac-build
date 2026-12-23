#include "SampleLibrary.h"
#include <set>

using namespace juce;

namespace SampleLibrary
{
    namespace
    {
        bool isHidden (const File& f)
        {
            const auto n = f.getFileName();
            return n.startsWithChar ('.') || n.equalsIgnoreCase ("__MACOSX") || f.isHidden();
        }

        /** "Open_Hat-01.WAV" -> " open hat 01 wav " */
        String words (const String& s)
        {
            String out;
            for (auto c : s.toLowerCase())
                out << (CharacterFunctions::isLetterOrDigit (c) ? String::charToString (c) : String (" "));
            return " " + out.trim().replace ("  ", " ") + " ";
        }

        /** "Hi Hats" -> "hihats" */
        String compact (const String& s)
        {
            String out;
            for (auto c : s.toLowerCase())
                if (CharacterFunctions::isLetterOrDigit (c))
                    out << String::charToString (c);
            return out;
        }

        /** Wörter des Namens; "HatLoop_01" -> "hat loop 01" (Groß-/Kleinschreibung und Ziffern trennen auch). */
        StringArray tokens (const String& s)
        {
            String spaced;
            juce_wchar prev = 0;
            for (auto c : s)
            {
                const bool split = (CharacterFunctions::isUpperCase (c) && CharacterFunctions::isLowerCase (prev))
                                || (CharacterFunctions::isDigit (c) != CharacterFunctions::isDigit (prev) && prev != 0
                                    && CharacterFunctions::isLetterOrDigit (prev) && CharacterFunctions::isLetterOrDigit (c));
                spaced << (split ? " " : "") << (CharacterFunctions::isLetterOrDigit (c) ? String::charToString (c) : String (" "));
                prev = c;
            }
            return StringArray::fromTokens (spaced.toLowerCase(), " ", "");
        }

        /** Ein Name mit Tonart ("C Min", "Ebm9", "Dmaj7", "G# Minor") - dann ist es meist etwas Melodisches. */
        bool hasMusicalKey (const String& raw)
        {
            const auto w = words (raw);
            if (w.contains (" min ") || w.contains (" maj ") || w.contains (" minor ") || w.contains (" major "))
                return true;

            for (auto& t : StringArray::fromTokens (raw, " _-()[]", ""))
            {
                auto s = t.toLowerCase();
                if (s.length() < 2 || s.length() > 7 || ! String ("abcdefg").containsChar (s[0]))
                    continue;
                s = s.substring (1);
                if (s.startsWithChar ('#') || s.startsWithChar ('b')) s = s.substring (1);
                if (s == "m" || s.startsWith ("min") || s.startsWith ("maj")
                    || (s.startsWithChar ('m') && s.substring (1).containsOnly ("0123456789")))
                    return true;
            }
            return false;
        }

        bool any (const String& w, std::initializer_list<const char*> keys)
        {
            for (auto* k : keys)
                if (w.contains (k))
                    return true;
            return false;
        }

        /** Hi Hat als eigenes Wort ("hat", "hats", "hihat", "nogohat") - aber nicht "what", "that", "phatty". */
        bool hasHat (const StringArray& t)
        {
            for (auto& s : t)
            {
                if (s == "what" || s == "whats" || s == "that" || s == "thats" || s == "chat" || s == "phat")
                    continue;
                if (s.endsWith ("hat") || s.endsWith ("hats") || s == "hh" || s == "chh" || s == "hihat" || s == "hh")
                    return true;
            }
            return false;
        }

        String classifyText (const String& text)
        {
            const auto t = tokens (text);
            const auto w = " " + t.joinIntoString (" ") + " ";   // "adventureloop140" -> " adventureloop 140 "
            const auto has = [&t] (std::initializer_list<const char*> keys)
            {
                for (auto* k : keys)
                    if (t.contains (k))
                        return true;
                return false;
            };

            // Reihenfolge zählt: erster Treffer gewinnt ("Vocal Loop" ist Vocals, "Kick Loop" ein Loop).
            if (any (w, { "vocal", " vox", "adlib", "ad lib", "acapella", "acappella", " chant" }))
                return "Vocals";

            if (any (w, { "loop ", "loops ", "bpm " })
                || std::any_of (t.begin(), t.end(), [] (const String& s) { return s.endsWith ("bpm") && s.length() > 3; }))
                return "Loops";

            const bool hat = hasHat (t);
            if (any (w, { "open hat", "openhat", "open hh", "ohat", "hat open", "hh open", "hihat open" }) || (has ({ "oh", "ohh" }) && std::count (t.begin(), t.end(), String ("oh")) < 2)   // "oh oh oh" ist Gesang
                || (hat && has ({ "open" })))
                return "Open Hats";

            const bool snare = any (w, { "snare", " snr" }), clap = any (w, { "clap", " clp" }),
                       rim = has ({ "rim", "rims" }) || any (w, { "rimshot", "sidestick", "side stick" }), cowbell = w.contains ("cowbell"),
                       cymbal = any (w, { "crash", "cymbal" }) || has ({ "ride", "rides" }),
                       perc = any (w, { "perc", "shaker", "tamb", "conga", "bongo", "clave", "triangle", "cabasa", "guiro", "agogo",
                                        "woodblock", "click" }) || has ({ "tom", "toms", "block" });

            // "808" alleine ist ein 808 - "Clap TR 808" oder "808 Cowbell" ist ein Clap/Cowbell aus der Drum Machine
            if (w.contains ("808") && ! (snare || clap || rim || cowbell || cymbal || perc || hat))
                return "808s";

            if (any (w, { "kick", " kik" }) || has ({ "bd" }))  return "Kicks";
            if (snare)                                          return "Snares";
            if (clap)                                           return "Claps";
            if (rim)                                            return "Rims";
            if (w.contains ("snap"))                            return "Snaps";
            if (hat)                                            return "Hi Hats";
            if (cymbal)                                         return "Cymbals";
            if (cowbell)                                        return "Cowbells";
            if (perc)                                           return "Percussion";
            if (has ({ "fill", "fills" }))                      return "Fills";

            if (any (w, { "atmos", "ambience", "ambient", "texture", "textur", "vinyl", "crackle", "foley", "drone", "field rec" }))
                return "Textures";

            if (any (w, { " fx", "sfx", "riser", "impact", "sweep", "uplifter", "downlifter", "whoosh", "noise", "reverse", "transition",
                          "explosion", " gun", "laser", "siren", "scratch", "glitch", "stutter", " zap", "trailer", "sound effect", " drop " }))
                return "FX";

            if (any (w, { "bass", " sub ", "reese" }))
                return "Bass";

            if (any (w, { "melod", " pad", "string", "brass", "guitar", "piano", " keys", " key ", " bell", "synth", " lead",
                          "pluck", " arp", "chord", "flute", "choir", "organ", "rhodes", "clav ", "horn", "sax", "violin", "harp",
                          " saw", "square", " stab", "mallet", "marimba", "kalimba", "vibes", "sitar", "duduk", "accordion",
                          "glock", "celesta", "music box", " sine ", " cello", "trumpet", " oboe" }))
                return "Melodies";

            if (any (w, { "voice", "vocal" }))
                return "Vocals";

            if (any (w, { "one shot", "oneshot" }))
                return "One Shots";

            if (hasMusicalKey (text))
                return "Melodies";

            return {};
        }

        bool isDrumy (const String& name)
        {
            const auto w = words (name);
            return any (w, { "drum", "kick", "snare", "clap", "perc", "hat", " hh", "top", "groove", "break", "rim", "shaker" });
        }

        // Ordnernamen, die zu einem Standard-Bereich passen ("compact" geschrieben)
        const std::map<String, StringArray>& synonyms()
        {
            static const std::map<String, StringArray> s = {
                { "Kicks",      { "kick", "kicks", "bd", "bassdrums" } },
                { "808s",       { "808", "808s" } },
                { "Snares",     { "snare", "snares" } },
                { "Claps",      { "clap", "claps" } },
                { "Hi Hats",    { "hihat", "hihats", "hat", "hats", "closedhats", "closedhat" } },
                { "Open Hats",  { "openhat", "openhats" } },
                { "Percussion", { "perc", "percs", "percussion", "percussions" } },
                { "Rims",       { "rim", "rims", "rimshot", "rimshots" } },
                { "Snaps",      { "snap", "snaps" } },
                { "Cymbals",    { "cymbal", "cymbals", "crash", "crashes", "ride", "rides", "crashesandrides" } },
                { "Cowbells",   { "cowbell", "cowbells" } },
                { "Fills",      { "fill", "fills" } },
                { "FX",         { "fx", "sfx", "fxmisc", "effects", "effekte", "riser", "risers" } },
                { "Textures",   { "texture", "textures", "textur", "texturen", "atmos", "atmosphere", "atmospheres", "ambience",
                                  "foley", "vintagetexture" } },
                { "Vocals",     { "vocal", "vocals", "vox", "voice", "voices" } },
                { "Bass",       { "bass", "basses", "bassoneshots", "bassshots" } },
                { "Melodies",   { "melodies", "melody", "melodiconeshots", "musiconeshots", "melodic" } },
                { "Loops",      { "loop", "loops", "drumloops", "musicloops", "melodicloops" } },
                { "One Shots",  { "oneshot", "oneshots" } },
                { "MIDI",       { "midi", "midis" } },
                { "Misc",       { "misc", "sonstiges", "other", "others", "unsortiert", "diverses" } },
            };
            return s;
        }
    }

    //==============================================================================
    bool isSound (const File& f)
    {
        return f.existsAsFile() && ! isHidden (f)
            && f.hasFileExtension ("wav;mp3;aif;aiff;flac;ogg;m4a;mid;midi");
    }

    bool isMidi (const File& f)
    {
        return f.hasFileExtension ("mid;midi");
    }

    std::vector<Genre> scan (const File& root, const std::function<bool()>& shouldStop)
    {
        std::vector<Genre> genres;

        if (! root.isDirectory())
            return genres;

        for (auto& g : root.findChildFiles (File::findDirectories, false))
        {
            if (isHidden (g))
                continue;

            Genre genre { g.getFileName(), g, 0, {} };

            for (auto& a : g.findChildFiles (File::findDirectories, false))
            {
                if (isHidden (a))
                    continue;

                Area area { a.getFileName(), a, 0, {} };
                for (const auto& entry : RangedDirectoryIterator (a, true, "*", File::findFiles))
                {
                    if (shouldStop && shouldStop())
                        return genres;

                    if (isSound (entry.getFile()) && ! entry.getFile().getFullPathName().contains ("__MACOSX"))
                    {
                        ++area.sounds;
                        area.files.add (entry.getFile());
                    }
                }

                area.files.sort();
                genre.sounds += area.sounds;
                genre.areas.push_back (area);
            }

            std::sort (genre.areas.begin(), genre.areas.end(), [] (const Area& x, const Area& y)
            {
                return x.name.compareNatural (y.name) < 0;
            });

            genres.push_back (genre);
        }

        std::sort (genres.begin(), genres.end(), [] (const Genre& x, const Genre& y) { return x.name.compareNatural (y.name) < 0; });
        return genres;
    }

    Array<File> soundsIn (const File& areaFolder)
    {
        Array<File> files;

        for (const auto& entry : RangedDirectoryIterator (areaFolder, true, "*", File::findFiles))
            if (isSound (entry.getFile()))
                files.add (entry.getFile());

        files.sort();
        return files;
    }

    //==============================================================================
    StringArray standardAreas()
    {
        return { "Kicks", "808s", "Snares", "Claps", "Hi Hats", "Open Hats", "Percussion", "Rims", "Snaps", "Cymbals",
                 "Cowbells", "Fills", "FX", "Textures", "Vocals", "Bass", "Melodies", "Loops", "One Shots", "MIDI", "Misc" };
    }

    String classify (const File& f, const File& importRoot)
    {
        if (isMidi (f))
            return "MIDI";

        // 1. Dateiname
        if (auto area = classifyText (f.getFileNameWithoutExtension()); area.isNotEmpty())
            return area;

        // 2. Ordner darüber (z.B. "Pack/Snares/bright.wav"), höchstens bis zum Importordner
        for (auto dir = f.getParentDirectory(); dir.exists() && dir != importRoot && dir != dir.getParentDirectory();
             dir = dir.getParentDirectory())
        {
            if (auto area = classifyText (dir.getFileName()); area.isNotEmpty())
                return area;

            if (importRoot == File())
                break;   // ohne Importordner nur den direkten Ordner ansehen
        }

        return {};
    }

    String matchExistingArea (const String& standardArea, const StringArray& existing, const String& fileName)
    {
        if (standardArea.isEmpty())
            return {};

        // Loops: bei "Drum Loops" / "Melodic Loops" / "Bass Loops" den passenden nehmen
        if (standardArea == "Loops")
        {
            StringArray loopFolders;
            for (auto& e : existing)
                if (compact (e).contains ("loop"))
                    loopFolders.add (e);

            if (loopFolders.size() > 1 && fileName.isNotEmpty())
            {
                const auto w = words (fileName);
                const auto pick = [&loopFolders] (std::initializer_list<const char*> keys) -> String
                {
                    for (auto& e : loopFolders)
                        for (auto* k : keys)
                            if (compact (e).contains (k))
                                return e;
                    return {};
                };

                String found;
                if (any (w, { "vocal", " vox" }))     found = pick ({ "vocal", "vox" });
                if (found.isEmpty() && any (w, { "bass", " sub ", "808" }) && ! isDrumy (fileName)) found = pick ({ "bass" });
                if (found.isEmpty() && isDrumy (fileName)) found = pick ({ "drum", "perc", "top" });
                if (found.isEmpty() && ! isDrumy (fileName)) found = pick ({ "melod", "music", "sample", "instrument" });
                if (found.isNotEmpty())
                    return found;
            }
        }

        const auto it = synonyms().find (standardArea);
        const auto syn = it != synonyms().end() ? it->second : StringArray { compact (standardArea) };

        // 1. genau passender Ordner ("Hat" für Hi Hats)
        for (auto& e : existing)
            if (syn.contains (compact (e)))
                return e;

        // 2. Ordner, der das Wort enthält ("Snares and claps" für Snares und Claps)
        for (auto& e : existing)
            for (auto& s : syn)
                if (s.length() >= 4 && compact (e).contains (s))
                    return e;

        return {};
    }

    //==============================================================================
    Array<File> collectSounds (const Array<File>& sources)
    {
        Array<File> out;

        for (auto& s : sources)
        {
            if (s.isDirectory())
            {
                for (const auto& entry : RangedDirectoryIterator (s, true, "*", File::findFiles))
                    if (isSound (entry.getFile()) && ! entry.getFile().getFullPathName().contains ("__MACOSX"))
                        out.add (entry.getFile());
            }
            else if (isSound (s))
            {
                out.add (s);
            }
        }

        return out;
    }

    File extractZip (const File& zip, const File& tempDir)
    {
        ZipFile archive (zip);
        const auto target = tempDir.getChildFile (zip.getFileNameWithoutExtension());
        target.deleteRecursively();
        target.createDirectory();

        if (archive.getNumEntries() == 0 || archive.uncompressTo (target, true).failed())
            return {};

        return target;
    }

    int import (const File& root, const String& genre, const std::vector<ImportItem>& items, StringArray& errors)
    {
        int copied = 0;

        for (auto& item : items)
        {
            if (item.area.isEmpty())
                continue;

            const auto folder = root.getChildFile (File::createLegalFileName (genre)).getChildFile (File::createLegalFileName (item.area));
            folder.createDirectory();

            auto target = folder.getChildFile (item.source.getFileName());
            for (int n = 2; target.exists(); ++n)
                target = folder.getChildFile (item.source.getFileNameWithoutExtension() + " (" + String (n) + ")"
                                              + item.source.getFileExtension());

            if (item.source.copyFileTo (target))
                ++copied;
            else
                errors.add (item.source.getFileName());
        }

        return copied;
    }
}

namespace SampleLibrary
{
    String standardAreaFor (const String& folderName)
    {
        // 1. genau ein Synonym ("Hat" -> Hi Hats, "Open Hats" -> Open Hats), 2. enthält eins ("Countersnares"), 3. raten
        const auto name = compact (folderName);
        for (auto& s : standardAreas())
            if (auto it = synonyms().find (s); it != synonyms().end() && it->second.contains (name))
                return s;

        for (auto& s : standardAreas())
            if (auto it = synonyms().find (s); it != synonyms().end())
                for (auto& syn : it->second)
                    if (syn.length() >= 4 && name.contains (syn))
                        return s;

        return classifyText (folderName);
    }

    StringArray defaultGenres()
    {
        return { "Drill", "Hip Hop", "Trap", "R&B", "Jersey Club", "Phonk", "Rage", "Techno" };
    }

    StringArray suggestedGenres()
    {
        return { "Afrobeats", "Amapiano", "Boom Bap", "Brazilian Funk", "Cloud Rap", "Dancehall", "Deep House", "Detroit",
                 "Drill", "Drum & Bass", "Dubstep", "EDM", "Grime", "Hardstyle", "Hip Hop", "House", "Hyperpop", "Jersey Club",
                 "Latin", "Lo-Fi", "Phonk", "Plugg", "Pluggnb", "Pop", "R&B", "Rage", "Reggaeton", "Synthwave", "Tech House",
                 "Techno", "Trap", "UK Drill", "UK Garage" };
    }

    StringArray defaultAreas()
    {
        return { "Kicks", "808s", "Snares", "Claps", "Hi Hats", "Open Hats", "Percussion", "FX", "Vocals", "Melodies",
                 "Loops", "MIDI" };
    }

    StringArray suggestedAreas (const String& genre)
    {
        // Reihenfolge = was man in dem Genre zuerst braucht. Erste passende Regel gewinnt, darum Spezielles vor Allgemeinem
        // ("Cloud Rap" vor "Rap", "Hyperpop" vor "Pop", "Tech House" vor "House").
        struct Rule { StringArray keys, areas; };
        static const std::vector<Rule> rules = {
            { { "drill" },                       { "Kicks", "808s", "Snares", "Hi Hats", "Open Hats", "Percussion", "Rims", "FX",
                                                   "Vocals", "Melodies", "Loops", "MIDI" } },
            { { "boombap" },                     { "Kicks", "Snares", "Hi Hats", "Percussion", "Rims", "Cymbals", "Fills", "Textures",
                                                   "Bass", "Melodies", "Loops", "Vocals" } },
            { { "pluggnb" },                     { "Kicks", "808s", "Snares", "Claps", "Snaps", "Hi Hats", "Open Hats", "Vocals",
                                                   "Melodies", "Loops", "MIDI" } },
            { { "plugg" },                       { "Kicks", "808s", "Snares", "Claps", "Hi Hats", "Open Hats", "FX", "Melodies",
                                                   "Loops", "MIDI" } },
            { { "cloudrap", "cloud" },           { "Kicks", "808s", "Snares", "Hi Hats", "Open Hats", "Textures", "Vocals", "Melodies",
                                                   "Loops", "MIDI" } },
            { { "rage" },                        { "Kicks", "808s", "Snares", "Claps", "Hi Hats", "Open Hats", "FX", "Melodies",
                                                   "Loops", "MIDI" } },
            { { "phonk" },                       { "Kicks", "808s", "Snares", "Claps", "Hi Hats", "Cowbells", "Percussion", "FX",
                                                   "Vocals", "Melodies", "Loops" } },
            { { "trap" },                        { "Kicks", "808s", "Snares", "Claps", "Hi Hats", "Open Hats", "Percussion", "Snaps",
                                                   "FX", "Vocals", "Melodies", "Loops", "MIDI" } },
            { { "rnb", "randb" },                { "Kicks", "808s", "Snares", "Claps", "Snaps", "Hi Hats", "Percussion", "Vocals",
                                                   "Bass", "Melodies", "Loops", "MIDI" } },
            { { "jersey" },                      { "Kicks", "Snares", "Claps", "Hi Hats", "Percussion", "FX", "Vocals", "Melodies",
                                                   "Loops", "MIDI" } },
            { { "brazil", "baile", "funk" },     { "Kicks", "808s", "Snares", "Claps", "Percussion", "FX", "Vocals", "Melodies",
                                                   "Loops" } },
            { { "hyperpop" },                    { "Kicks", "808s", "Snares", "Claps", "Hi Hats", "FX", "Vocals", "Melodies",
                                                   "Loops", "MIDI" } },
            { { "lofi" },                        { "Kicks", "Snares", "Hi Hats", "Rims", "Percussion", "Textures", "Bass", "Melodies",
                                                   "Loops", "MIDI" } },
            { { "techhouse", "deephouse", "house" },
                                                 { "Kicks", "Claps", "Snares", "Hi Hats", "Open Hats", "Percussion", "Cymbals", "FX",
                                                   "Vocals", "Bass", "Melodies", "Loops" } },
            { { "techno", "detroit" },           { "Kicks", "Claps", "Hi Hats", "Open Hats", "Rims", "Percussion", "Cymbals", "FX",
                                                   "Textures", "Bass", "Loops" } },
            { { "garage", "ukg" },               { "Kicks", "Snares", "Claps", "Hi Hats", "Rims", "Percussion", "Vocals", "Bass",
                                                   "Melodies", "Loops" } },
            { { "drumbass", "drumandbass", "dnb", "jungle" },
                                                 { "Kicks", "Snares", "Hi Hats", "Cymbals", "Fills", "FX", "Textures", "Bass", "Loops" } },
            { { "dubstep" },                     { "Kicks", "Snares", "Claps", "Hi Hats", "FX", "Bass", "Vocals", "Loops" } },
            { { "edm", "hardstyle", "bigroom", "trance" },
                                                 { "Kicks", "Snares", "Claps", "Hi Hats", "Cymbals", "Fills", "FX", "Vocals", "Bass",
                                                   "Melodies", "Loops", "MIDI" } },
            { { "afro", "amapiano" },            { "Kicks", "Snares", "Claps", "Rims", "Hi Hats", "Percussion", "Vocals", "Bass",
                                                   "Melodies", "Loops" } },
            { { "dancehall", "reggaeton", "latin", "dembow" },
                                                 { "Kicks", "Snares", "Claps", "Rims", "Hi Hats", "Percussion", "Vocals", "Bass",
                                                   "Melodies", "Loops" } },
            { { "grime" },                       { "Kicks", "Snares", "Claps", "Hi Hats", "Percussion", "FX", "Bass", "Melodies",
                                                   "Loops" } },
            { { "synthwave", "retrowave", "outrun" },
                                                 { "Kicks", "Snares", "Claps", "Hi Hats", "Cymbals", "Fills", "FX", "Bass", "Melodies",
                                                   "MIDI" } },
            { { "pop" },                         { "Kicks", "Snares", "Claps", "Snaps", "Hi Hats", "Percussion", "FX", "Vocals",
                                                   "Bass", "Melodies", "Loops", "MIDI" } },
            { { "hiphop", "rap" },               { "Kicks", "808s", "Snares", "Claps", "Hi Hats", "Percussion", "Vocals", "Bass",
                                                   "Melodies", "Loops", "MIDI" } },
        };

        auto name = compact (genre);
        if (name == "rb")   // "R&B" ohne Sonderzeichen
            name = "rnb";

        for (auto& rule : rules)
            for (auto& key : rule.keys)
                if (name.contains (key))
                    return rule.areas;

        return defaultAreas();
    }

    bool hasStructure (const File& root)
    {
        for (auto& d : root.findChildFiles (File::findDirectories, false))
            if (! isHidden (d))
                return true;
        return false;
    }

    int createDefaultStructure (const File& root)
    {
        if (hasStructure (root))
            return 0;

        // nur die Genres - welche Ordner (Kicks, 808s ...) ein Genre bekommt, entscheiden die Sounds bzw. du
        int created = 0;
        for (auto& genre : defaultGenres())
            if (root.getChildFile (File::createLegalFileName (genre)).createDirectory().wasOk())
                ++created;
        return created;
    }

    Array<File> emptyAreas (const Genre& genre)
    {
        Array<File> empty;
        for (auto& a : genre.areas)
        {
            if (a.sounds > 0 || ! a.folder.isDirectory())
                continue;

            // auch keine anderen Dateien (Projekt, Text ...) - die soll niemand ungefragt verlieren
            bool anyFile = false;
            for (const auto& entry : RangedDirectoryIterator (a.folder, true, "*", File::findFiles | File::ignoreHiddenFiles))
            {
                ignoreUnused (entry);
                anyFile = true;
                break;
            }
            if (! anyFile)
                empty.add (a.folder);
        }
        return empty;
    }
}

namespace SampleLibrary
{
    namespace
    {
        bool isGenericFolder (const String& name)
        {
            static const StringArray generic { "drums", "drum", "other", "others", "misc", "oneshot", "oneshots",
                                               "vintage", "neuerordner", "drumkits", "sonstiges", "diverses", "unsortiert" };
            return generic.contains (compact (name));
        }

        /** "Snares and claps", "FX & Misc", "Loops, breaks" - mehrere Arten in einem Ordner. */
        bool isMixedFolder (const String& name)
        {
            const auto n = name.toLowerCase();
            return n.contains (" and ") || n.contains ("&") || n.contains (",");
        }

        /** Ordnernamen, die nur den Bereich selbst nennen - die fallen im Ziel weg ("Kick" in Kicks). */
        bool isPureAreaName (const String& folder, const String& area)
        {
            const auto c = compact (folder);
            const auto a = compact (area);
            if (c == a || c + "s" == a)
                return true;

            static const std::map<String, StringArray> extra = {
                { "Hi Hats",    { "hat", "hats", "hihat", "hihats", "closedhat", "closedhats", "closed", "closethat" } },
                { "Open Hats",  { "openhat", "openhats", "open" } },
                { "Percussion", { "perc", "percs", "percussions" } },
                { "808s",       { "808" } },
                { "Vocals",     { "vox", "vocal" } },
                { "Textures",   { "textur", "texturen" } },
                { "FX",         { "sfx", "effects", "riser", "risers" } },
                { "Melodies",   { "melody" } },
                { "Rims",       { "rimshot", "rimshots" } },
                { "Loops",      { "break", "breaks" } },
                { "MIDI",       { "midis" } },
            };
            if (auto it = extra.find (area); it != extra.end())
                return it->second.contains (c);
            return false;
        }

        /** Bereich, den ein Ordnername eindeutig nennt (nicht raten). parentArea für "Open"/"Closed" unter Hi Hats. */
        String typedArea (const String& folder, const String& parentArea)
        {
            const auto c = compact (folder);
            if (c.isEmpty() || isGenericFolder (folder))
                return {};

            if (c == "open" || c == "opened")  return parentArea == "Hi Hats" ? "Open Hats" : String();
            if (c == "closed")                 return parentArea == "Hi Hats" ? "Hi Hats" : String();

            if (c.contains ("loop") || c.contains ("break") || words (folder).contains (" bpm "))
                return "Loops";
            for (auto& t : tokens (folder))
                if (t.endsWith ("bpm"))
                    return "Loops";
            if (c.contains ("midi"))
                return "MIDI";

            const auto tk = tokens (folder);
            for (auto& t : tk)
                if (t.startsWith ("arp"))
                    return "Loops";
            if (tk.contains ("fx") || tk.contains ("sfx"))
                return "FX";
            if (tk.contains ("stick") || tk.contains ("sticks"))
                return "Rims";

            for (auto& s : standardAreas())
                if (s != "Misc" && s != "One Shots")
                    if (auto it = synonyms().find (s); it != synonyms().end() && it->second.contains (c))
                        return s;

            for (auto& s : standardAreas())
                if (s != "Misc" && s != "One Shots")
                    if (auto it = synonyms().find (s); it != synonyms().end())
                        for (auto& syn : it->second)
                            if (syn.length() >= 4 && c.contains (syn))
                                return s;

            static const StringArray melodic { "synth", "synths", "key", "keys", "pad", "pads", "pluck", "plucks", "lead", "leads",
                                               "bell", "bells", "instrument", "instruments", "guitar", "guitars", "string", "strings",
                                               "brass", "horn", "horns", "piano", "pianos", "organ", "organs", "flute", "choir" };
            for (auto& t : tk)
                if (melodic.contains (t))
                    return "Melodies";
            return {};
        }

        bool sameFamily (const String& a, const String& b)
        {
            const auto hat = [] (const String& x) { return x == "Hi Hats" || x == "Open Hats"; };
            return a == b || (hat (a) && hat (b));
        }

        bool isDrumHit (const String& area)
        {
            return StringArray { "Kicks", "808s", "Snares", "Claps", "Hi Hats", "Open Hats", "Percussion", "Rims", "Snaps",
                                 "Cymbals", "Cowbells" }.contains (area);
        }

        /** Bereich für eine Datei mit diesen Ordnern zwischen Genre und Datei. */
        String tidyArea (const File& f, const StringArray& folders)
        {
            if (isMidi (f))
                return "MIDI";

            const auto fileArea = classifyText (f.getFileNameWithoutExtension());

            String area, mixedFallback;
            for (auto& folder : folders)
            {
                const auto t = typedArea (folder, area);
                if (t.isEmpty())
                    continue;

                if (isMixedFolder (folder))
                {
                    if (area.isEmpty() && mixedFallback.isEmpty()) mixedFallback = t;
                    continue;
                }

                if (area.isEmpty())                                          area = t;
                else if (area == "Hi Hats" && t == "Open Hats")              area = t;
                else if (t == "Loops" && area != "Vocals" && area != "MIDI") area = t;
            }

            if (area.isNotEmpty())
            {
                if (area == "Hi Hats" && fileArea == "Open Hats") return fileArea;
                if (fileArea == "Loops" && (isDrumHit (area) || area == "Melodies" || area == "Bass")) return fileArea;
                return area;
            }

            if (fileArea == "One Shots")   // Ein-Ton-Sounds ohne Instrument im Namen sind fast immer Synths
                return "Melodies";
            if (fileArea.isNotEmpty())
                return fileArea;

            for (int i = folders.size(); --i >= 0;)
                if (auto t = classifyText (folders[i]); t.isNotEmpty())
                    return t == "One Shots" ? String ("Melodies") : t;

            return mixedFallback.isNotEmpty() ? mixedFallback : String ("Misc");
        }

        /** Ordner, die unter dem Bereich erhalten bleiben (Packnamen, "Conga", "Crash" ...). */
        StringArray keptFolders (const StringArray& folders, const String& area)
        {
            // "Snares and claps", "FX & Misc": nur Bereichsnamen -> fällt weg; "Fire & Ice - 166 BPM" ist ein Packname
            const auto onlyAreaNames = [] (const String& folder)
            {
                for (auto part : StringArray::fromTokens (folder.replace (" and ", "|", true).replace ("&", "|").replace (",", "|"), "|", ""))
                {
                    part = part.trim();
                    bool pure = isGenericFolder (part);
                    for (auto& s : standardAreas())
                        if (auto it = synonyms().find (s); it != synonyms().end())
                            pure = pure || isPureAreaName (part, s) || it->second.contains (compact (part));
                    if (! pure)
                        return false;
                }
                return true;
            };

            StringArray kept;
            String parent;
            bool areaFolderSeen = false;
            for (auto& folder : folders)
            {
                const auto t = typedArea (folder, parent);
                bool drop = isGenericFolder (folder) || isPureAreaName (folder, area)
                         || (sameFamily (parent, "Hi Hats") && (compact (folder) == "open" || compact (folder) == "closed"));

                if (t.isNotEmpty() && isMixedFolder (folder))
                {
                    drop = drop || onlyAreaNames (folder);
                }
                else if (t.isNotEmpty())
                {
                    // Der alte Bereichsordner ("Kick", "Loops") wird durch den neuen Bereich ersetzt; tiefere Ordner
                    // ("Loops/808") bleiben, außer sie nennen nur den Zielbereich selbst
                    drop = drop || (areaFolderSeen ? sameFamily (t, area) && isPureAreaName (folder, t) : isPureAreaName (folder, t));
                    areaFolderSeen = true;
                    if (parent.isEmpty() || t == "Open Hats" || t == "Loops")
                        parent = t;
                }

                if (! drop)
                    kept.add (folder);
            }
            return kept;
        }

        StringArray foldersBetween (const File& f, const File& genreDir)
        {
            StringArray folders;
            for (auto d = f.getParentDirectory(); d != genreDir && d != d.getParentDirectory(); d = d.getParentDirectory())
                folders.insert (0, d.getFileName());
            return folders;
        }
    }

    std::vector<Move> planTidy (const File& root)
    {
        std::vector<Move> moves;
        std::set<String> taken;

        const auto uniqueTarget = [&taken] (File target)
        {
            const auto base = target.getFileNameWithoutExtension();
            for (int n = 2; target.existsAsFile() || taken.count (target.getFullPathName().toLowerCase()) > 0; ++n)
                target = target.getSiblingFile (base + " (" + String (n) + ")" + target.getFileExtension());
            taken.insert (target.getFullPathName().toLowerCase());
            return target;
        };

        for (auto& genreDir : root.findChildFiles (File::findDirectories, false))
        {
            if (isHidden (genreDir))
                continue;

            std::vector<File> others;
            std::map<String, std::map<String, int>> dirTargets;   // Quellordner -> Zielordner seiner Sounds

            for (const auto& entry : RangedDirectoryIterator (genreDir, true, "*", File::findFiles, File::FollowSymlinks::no))
            {
                const auto f = entry.getFile();
                if (! isSound (f))
                {
                    others.push_back (f);
                    continue;
                }

                const auto folders = foldersBetween (f, genreDir);
                const auto area = tidyArea (f, folders);
                auto targetDir = genreDir.getChildFile (area);
                for (auto& k : keptFolders (folders, area))
                    targetDir = targetDir.getChildFile (k);

                dirTargets[f.getParentDirectory().getFullPathName()][targetDir.getFullPathName()]++;

                if (targetDir == f.getParentDirectory())
                {
                    taken.insert (f.getFullPathName().toLowerCase());
                    continue;
                }
                moves.push_back ({ f, uniqueTarget (targetDir.getChildFile (f.getFileName())), area });
            }

            // Andere Dateien (Presets, Texte ...) gehen dorthin, wo die meisten Sounds ihres Ordners hingehen
            for (auto& f : others)
            {
                File targetDir;
                if (auto it = dirTargets.find (f.getParentDirectory().getFullPathName()); it != dirTargets.end())
                {
                    int best = -1;
                    for (auto& [dir, n] : it->second)
                        if (n > best) { best = n; targetDir = File (dir); }
                }
                else
                {
                    // Ordner ohne eigene Sounds: so einordnen, wie ein Sound ohne erkennbaren Namen dort landen würde
                    const auto folders = foldersBetween (f, genreDir);
                    const auto area = tidyArea (f.getSiblingFile ("_"), folders);
                    targetDir = genreDir.getChildFile (area);
                    for (auto& k : keptFolders (folders, area))
                        targetDir = targetDir.getChildFile (k);
                }

                if (targetDir != f.getParentDirectory())
                    moves.push_back ({ f, uniqueTarget (targetDir.getChildFile (f.getFileName())), "(Datei)" });
            }
        }
        return moves;
    }
}
