    /*  Test von Preset Packs und Klangkarte (Teil von PluginLauncherApplication, siehe Main.cpp):
            --presettest <preset-ordner> <bericht.txt> [Plugin.vst3]
        Der Preset-Ordner wird nur gelesen; kopiert wird in einen Ordner neben dem Bericht. Mit Plugin nimmt der Test bis zu acht
        Presets auf und macht ein Bild (Dateien neben dem Bericht). Rückgabe 0 = alles gut. */
    struct PresetTest
    {
        File report, out;
        StringArray lines;
        int failed = 0, open = 0;
        PluginHelper helper;

        void check (bool ok, const String& what)
        {
            lines.add ((ok ? "OK      " : "FEHLER  ") + what);
            failed += ok ? 0 : 1;
        }
    };
    std::unique_ptr<PresetTest> presetTest;

    void finishPresetTest()
    {
        auto& t = *presetTest;
        t.lines.add (t.failed == 0 ? "ALLES OK" : String (t.failed) + " FEHLER");
        t.report.replaceWithText (t.lines.joinIntoString ("\n") + "\n");
        setApplicationReturnValue (t.failed == 0 ? 0 : 1);
        quit();
    }

    void runPresetTest (const File& folder, const File& report, const File& plugin)
    {
        presetTest = std::make_unique<PresetTest>();
        auto& t = *presetTest;
        t.report = report;
        t.out = report.getSiblingFile ("presettest-" + String (Time::currentTimeMillis()));
        t.out.createDirectory();

        // Einlesen: jedes Preset genau einmal, in einem Ordner
        const auto all = PresetLibrary::collect ({ folder });
        const auto scanned = PresetLibrary::scan (folder);
        int n = 0;
        for (auto& f : scanned)
        {
            n += f.files.size();
            t.lines.add ("        " + f.name + ": " + String (f.files.size()));
        }
        t.check (! all.isEmpty() && n == all.size(), String (n) + " von " + String (all.size()) + " Presets eingelesen");

        // Übersetzen in den Zustand des Plugins
        int playable = 0, good = 0;
        for (auto& f : all)
            if (PresetFormats::canPlay (f))
            {
                PresetFormats::State state;
                String error;
                ++playable;
                if (PresetFormats::toPluginState (f, state, error) && state.data.getSize() > 0) ++good;
                else t.lines.add ("        " + f.getFileName() + ": " + error);
            }
        t.check (good == playable, String (good) + " von " + String (playable) + " Presets lesbar");

        // Einsortieren: alles kommt an, ein zweites Mal legt nichts doppelt an
        std::vector<PresetLibrary::ImportItem> items;
        for (auto& f : all) items.push_back ({ f, PresetLibrary::classify (f, folder.getParentDirectory()) });
        const auto count = [root = t.out.getChildFile ("ziel")] { int c = 0; for (auto& f : PresetLibrary::scan (root)) c += f.files.size(); return c; };
        StringArray errors;
        PresetLibrary::import (t.out.getChildFile ("ziel"), items, errors);
        const int once = count();
        PresetLibrary::import (t.out.getChildFile ("ziel"), items, errors);
        t.check (errors.isEmpty() && once > 0 && once <= all.size() && count() == once, String (once) + " einsortiert, zweites Mal " + String (count()));

        // Liste der Instrumente
        const auto list = t.out.getChildFile ("liste.json");
        const std::vector<PresetLibrary::Instrument> two { { PresetLibrary::newId ("Mein Synth", {}), "Mein Synth", folder, plugin } };
        PresetLibrary::save (list, two);
        const auto read = PresetLibrary::load (list);
        t.check (read.size() == 1 && read[0].id == two[0].id && read[0].name == two[0].name && read[0].folder == folder && read[0].plugin == plugin, "Liste gespeichert und gelesen");

        // Karte: 5000 Klänge in 40 Bereichen, keine Insel berührt eine andere, jeder Punkt in seiner
        {
            Random random (3);
            std::vector<SoundAnalysis::Features> features (5000);
            std::vector<int> groups;
            for (auto& f : features)
            {
                groups.push_back (random.nextInt (random.nextInt (40) + 1));
                for (auto& v : f) v = random.nextFloat() + (float) groups.back() * 0.1f;
            }
            const auto start = Time::getMillisecondCounter();
            const auto map = SoundAnalysis::arrange (features, groups, 1.15f);
            const auto ms = Time::getMillisecondCounter() - start;
            int touching = 0, outside = 0;
            std::map<int, SoundAnalysis::Island> byGroup;
            for (auto& i : map.islands) byGroup[i.group] = i;
            for (size_t a = 0; a < map.islands.size(); ++a)
                for (size_t b = a + 1; b < map.islands.size(); ++b)
                    touching += std::hypot (map.islands[a].centre.x - map.islands[b].centre.x, map.islands[a].centre.y - map.islands[b].centre.y) < map.islands[a].radius + map.islands[b].radius ? 1 : 0;
            for (size_t i = 0; i < map.points.size(); ++i)
                outside += std::hypot (map.points[i].x - byGroup[groups[i]].centre.x, map.points[i].y - byGroup[groups[i]].centre.y) > byGroup[groups[i]].radius ? 1 : 0;
            t.check (touching == 0 && outside == 0 && map.points.size() == features.size(),
                     String::fromUTF8 ("Karte mit 5000 Klängen in ") + String (ms) + " ms: " + String (touching) + String::fromUTF8 (" Inseln berühren sich, ") + String (outside) + " Punkte liegen daneben");
        }

        if (! plugin.exists()) { finishPresetTest(); return; }

        // Mit dem echten Plugin: aufnehmen und Bild
        Array<File> some;
        for (auto& f : scanned)
            for (auto& p : f.files)
                if (PresetFormats::canPlay (p) && some.size() < 8) { some.add (p); break; }
        t.open = some.size() + 1;
        const auto done = [this] { if (--presetTest->open == 0) finishPresetTest(); };
        for (auto& p : some)
        {
            const auto sound = t.out.getChildFile (p.getFileNameWithoutExtension() + ".ogg");
            t.helper.render (plugin, p, PresetLibrary::classify (p, folder), sound, true, [this, sound, p, done] (const PluginHelper::Result& r)
            {
                AudioFormatManager formats;
                formats.registerBasicFormats();
                SoundAnalysis::Features f;
                presetTest->check (r.ok && SoundAnalysis::analyse (formats, sound, f), "Aufnahme " + p.getFileName() + " " + r.error);
                done();
            });
        }
        t.helper.takePicture (plugin, t.out.getChildFile ("bild.png"), [this, done] (const PluginHelper::Result& r)
        {
            const auto img = ImageFileFormat::loadFrom (presetTest->out.getChildFile ("bild.png"));
            presetTest->check (r.ok && img.getWidth() > 100, "Bild vom Plugin " + String (img.getWidth()) + " x " + String (img.getHeight()) + " " + r.error);
            done();
        });
    }
