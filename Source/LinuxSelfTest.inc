    /** Installationstest unter Linux, ohne Netz (Gegenstück zum Windows-Test unten; wird in Main.cpp eingebunden):
        --selftest --out <ordner> [--vst3 <X-Linux.vst3.zip>] [--packages <Ordner mit allen Paketen>]
        Installiert nur in <ordner>/root und schreibt <ordner>/selftest.txt. --vst3: echtes FH-Gain-Paket prüfen. */
    void runInstallerSelfTest (const String&)
    {
        const auto args = getCommandLineParameterArray();
        const auto arg = [&args] (const char* key) { const int i = args.indexOf (key); return i >= 0 ? args[i + 1].unquoted() : String(); };
        const File outDir (arg ("--out"));
        const auto root = outDir.getChildFile ("root");
        root.deleteRecursively();
        root.createDirectory();
        Installer::setRootForTesting (root);

        String report;
        bool allOk = true;
        const auto check = [&] (bool ok, const String& what)
        {
            report << (ok ? "[ OK ] " : "[FAIL] ") << what << "\n";
            allOk = allOk && ok;
        };

        using K = Installer::PartKind;
        auto products = Catalog::parse (Catalog::builtInJson());
        const auto find = [&products] (const String& id) -> Product*
        {
            for (auto& p : products) if (p.id == id) return &p;
            return nullptr;
        };
        const auto makeZip = [] (const File& zip, const std::vector<std::pair<String, String>>& files)
        {
            ZipFile::Builder b;
            for (auto& [path, text] : files)
                b.addEntry (new MemoryInputStream (text.toRawUTF8(), text.getNumBytesAsUTF8(), true), 6, path, Time::getCurrentTime());
            zip.deleteFile();
            FileOutputStream out (zip);
            return b.writeToStream (out, nullptr);
        };

        // Namen der Release-Dateien
        check (Platform::assetName ("PB.EQ.vst3.zip") == "PB.EQ-Linux.vst3.zip" && Platform::assetName ("X-Standalone.zip") == "X-Standalone-Linux.zip"
                   && Platform::assetName ("AudioSplitter.exe") == "AudioSplitter-Linux.zip", "Dateinamen mit -Linux");
        for (auto& p : products)
            for (auto* part : { &p.app, &p.vst3, &p.standalone })
                if (part->isUsed() && (! part->asset.contains ("-Linux") || part->exe.endsWithIgnoreCase (".exe")))
                    check (false, p.id + ": " + part->asset + " / " + part->exe);
        check (products.size() > 50, String ((int) products.size()) + " Produkte im Katalog");

        // VST3: installieren, Version erkennen, aktualisieren, entfernen (nachgebautes Paket)
        if (auto* p = find ("pb-eq"); p != nullptr)
        {
            const auto zip = outDir.getChildFile ("test.vst3.zip");
            const auto so = p->vst3.bundle + "/Contents/x86_64-linux/" + p->vst3.bundle.upToLastOccurrenceOf (".", false, false) + ".so";
            const auto info = p->vst3.bundle + "/Contents/Resources/moduleinfo.json";
            makeZip (zip, { { so, "eins" }, { info, "{ \"Version\": \"1.0.0\" }" } });
            auto r = Installer::install (*p, K::vst3, zip, {});
            auto d = Installer::detect (*p);
            check (r.ok && d.vst3 && d.version == "1.0.0", "VST3 installiert, Version aus moduleinfo.json: " + d.version + " " + r.error);

            makeZip (zip, { { so, "zwei" } });
            r = Installer::install (*p, K::vst3, zip, "1.1.0");
            d = Installer::detect (*p);
            check (r.ok && d.version == "1.1.0", "VST3 aktualisiert, Version aus dem Release: " + d.version + " " + r.error);
            check (! Installer::getTarget (*p, K::vst3).getSiblingFile (p->vst3.bundle + ".old").exists(), "keine .old-Reste");

            zip.replaceWithText ("kein zip");
            r = Installer::install (*p, K::vst3, zip, "1.2.0");
            check (! r.ok && Installer::detect (*p).version == "1.1.0", "kaputtes Zip abgelehnt, alte Version bleibt: " + r.error);
            zip.deleteFile();

            r = Installer::uninstall (*p);
            check (r.ok && ! Installer::detect (*p).any(), "VST3 entfernt " + r.error);
        }

        // Programm: ausführbar, Startmenü-Eintrag, "läuft gerade", entfernen
        Product* app = nullptr;
        for (auto& p : products) if (app == nullptr && p.app.isUsed()) app = &p;
        if (app != nullptr)
        {
            const auto zip = outDir.getChildFile ("app.zip");
            makeZip (zip, { { app->app.exe, "#!/bin/sh\nexit 0\n" }, { "bibliothek.txt", "x" } });
            auto r = Installer::install (*app, K::app, zip, "2.0.0");
            const auto exe = Installer::getTarget (*app, K::app);
            const auto entry = Installer::getStartMenuShortcut (*app);
            auto d = Installer::detect (*app);
            check (r.ok && d.app && d.version == "2.0.0" && d.launchable == exe, app->name + ": installiert " + d.version + " " + r.error);
            check (access (exe.getFullPathName().toRawUTF8(), X_OK) == 0, "Programm ist ausfuehrbar");
            check (Platform::shortcutTarget (entry) == exe, "Startmenue-Eintrag " + entry.getFileName());

            const auto foreign = outDir.getChildFile ("fremd");
            foreign.replaceWithText ("x");
            Platform::createShortcut (foreign, entry, "Fremd");
            r = Installer::uninstall (*app);
            check (r.ok && ! Installer::detect (*app).any() && ! exe.exists(), "Programm entfernt " + r.error);
            check (Platform::shortcutTarget (entry) == foreign, "fremder Startmenue-Eintrag gleichen Namens bleibt");
            zip.deleteFile();
        }

        // Sonderzeichen im Pfad überstehen den Startmenü-Eintrag
        {
            const auto odd = outDir.getChildFile ("Mein $Ordner 100% \"neu\" `x` \\y").getChildFile ("Prog ramm");
            const auto entry = outDir.getChildFile ("Test.desktop");
            check (Platform::createShortcut (odd, entry, "Test") && Platform::shortcutTarget (entry) == odd, "Sonderzeichen im Pfad");
        }

        const auto self = File::getSpecialLocation (File::currentExecutableFile);
        check (Platform::isFileInUse (self), "laufendes Programm erkannt");
        const auto copy = outDir.getChildFile ("kopie");
        self.copyFileTo (copy);
        check (! Platform::isFileInUse (copy), "nicht laufende Kopie erkannt");
        copy.deleteFile();

        // Echtes Plugin-Paket
        if (const File zip (arg ("--vst3")); arg ("--vst3").isNotEmpty())
        {
            Product* gain = nullptr;
            for (auto& p : products) if (p.name == "FH Gain") gain = &p;
            check (gain != nullptr && zip.existsAsFile(), "FH Gain im Katalog, Paket vorhanden");
            if (gain != nullptr)
            {
                check (zip.getFileName() == gain->vst3.asset, "Dateiname wie erwartet: " + gain->vst3.asset);
                auto r = Installer::install (*gain, K::vst3, zip, {});
                const auto binary = Installer::versionFileOf (K::vst3, Installer::getTarget (*gain, K::vst3));
                check (r.ok && Installer::detect (*gain).vst3 && binary.existsAsFile(), "FH Gain installiert: Version " + Installer::detect (*gain).version + " " + r.error);

                DynamicLibrary lib;
                check (lib.open (binary.getFullPathName()) && lib.getFunction ("GetPluginFactory") != nullptr, "FH Gain laesst sich laden (GetPluginFactory)");
                check (Platform::isFileInUse (binary), "geladenes Plugin erkannt");
                r = Installer::uninstall (*gain);
                check (! r.ok && Installer::detect (*gain).vst3, "geladenes Plugin wird nicht entfernt: " + r.error);
            }
        }

        // Alle Release-Pakete (<ordner>/<id>/<Release-Datei>): installieren, Version erkennen, entfernen
        if (const File packages (arg ("--packages")); arg ("--packages").isNotEmpty())
        {
            int good = 0, programs = 0;
            for (auto& p : products)
                for (auto kind : { K::vst3, K::standalone, K::app })
                {
                    const auto& part = Installer::getPart (p, kind);
                    const auto zip = packages.getChildFile (p.id).getChildFile (part.asset);
                    if (! part.isUsed() || ! zip.existsAsFile())
                        continue;
                    auto r = Installer::install (p, kind, zip, kind == K::vst3 ? String() : String ("1.2.3"));
                    const auto d = Installer::detect (p);
                    const auto target = Installer::getTarget (p, kind);
                    bool ok = r.ok && (kind == K::vst3 ? d.vst3 : kind == K::app ? d.app : d.standalone) && d.version.isNotEmpty() && d.version != "?"
                           && Installer::versionFileOf (kind, target).existsAsFile();
                    if (kind != K::vst3)
                        ok = ok && access (target.getFullPathName().toRawUTF8(), X_OK) == 0;
                    r = Installer::uninstall (p);
                    ok = ok && r.ok && ! Installer::detect (p).any();
                    if (! ok) check (false, p.name + ": Paket " + part.asset + " " + d.version + " " + r.error);
                    else      (kind == K::vst3 ? good : programs)++;
                }
            check (good > 0, String (good) + " Plugin-Pakete und " + String (programs) + " Programme installiert, erkannt und entfernt");
        }

        report << (allOk ? "ALLE PRUEFUNGEN BESTANDEN\n" : "MINDESTENS EINE PRUEFUNG FEHLGESCHLAGEN\n");
        outDir.getChildFile ("selftest.txt").replaceWithText (report);
        setApplicationReturnValue (allOk ? 0 : 1);
    }
