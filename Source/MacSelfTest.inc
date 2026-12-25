    /** Installationstest unter macOS, ohne Netz (wird in Main.cpp eingebunden):
        --selftest --out <ordner> [--packages <Ordner mit <id>/<Release-Datei>>]
        Installiert nur in <ordner>/root und schreibt <ordner>/selftest.txt. */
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
        const auto signatureOk = [] (const File& bundle)
        {
            ChildProcess p;
            if (! p.start (StringArray { "/usr/bin/codesign", "--verify", "--deep", "--strict", bundle.getFullPathName() }))
                return false;
            p.readAllProcessOutput();
            return p.waitForProcessToFinish (60000) && p.getExitCode() == 0;
        };

        using K = Installer::PartKind;
        auto products = Catalog::parse (Catalog::builtInJson());
        check (products.size() > 50, String ((int) products.size()) + " Produkte im Katalog");
        check (Platform::assetName ("PB.EQ.vst3.zip") == "PB.EQ-Mac.vst3.zip" && Platform::assetName ("X-Standalone.zip") == "X-Standalone-Mac.zip"
                   && Platform::assetName ("AudioSplitter.exe") == "AudioSplitter-Mac.zip", "Dateinamen mit -Mac");
        check (Platform::exeName ("Critter Band.exe") == "Critter Band.app/Contents/MacOS/Critter Band", "Programmdatei im Bundle");
        for (auto& p : products)
            for (auto* part : { &p.app, &p.vst3, &p.standalone, &p.au })
                if (part->isUsed() && (! part->asset.contains ("-Mac") || part->exe.endsWithIgnoreCase (".exe")))
                    check (false, p.id + ": " + part->asset + " / " + part->exe);

        // Kaputtes Zip: nichts wird angefasst
        for (auto& p : products)
            if (p.id == "pb-gain")
            {
                const auto zip = outDir.getChildFile ("kaputt.zip");
                zip.replaceWithText ("kein zip");
                check (! Installer::install (p, K::vst3, zip, {}).ok && ! Installer::detect (p).any(), "kaputtes Zip abgelehnt");
                zip.deleteFile();
            }

        // Alle Pakete: installieren, Version und Signatur prüfen, noch einmal darüber installieren, laden, entfernen
        if (const File packages (arg ("--packages")); arg ("--packages").isNotEmpty())
        {
            int plugins = 0, programs = 0, units = 0;
            const Product* sample = nullptr;
            File sampleZip;
            for (auto& p : products)
                for (auto kind : { K::app, K::vst3, K::standalone, K::au })
                {
                    const auto& part = Installer::getPart (p, kind);
                    const auto zip = packages.getChildFile (p.id).getChildFile (part.asset);
                    if (! part.isUsed() || ! zip.existsAsFile())
                        continue;

                    String problem;
                    for (int round = 0; round < 2 && problem.isEmpty(); ++round)   // zweite Runde = Update
                        problem = Installer::install (p, kind, zip, {}).error;

                    const auto d = Installer::detect (p);
                    const auto target = Installer::getTarget (p, kind);
                    const auto binary = Installer::versionFileOf (kind, target);
                    if (problem.isEmpty() && ! (kind == K::vst3 ? d.vst3 : kind == K::au ? d.au : kind == K::app ? d.app : d.standalone)) problem = "nicht erkannt";
                    if (problem.isEmpty() && (d.version.isEmpty() || d.version == "?"))                            problem = "keine Version";
                    if (problem.isEmpty() && access (binary.getFullPathName().toRawUTF8(), X_OK) != 0)              problem = "nicht ausfuehrbar";
                    if (problem.isEmpty() && ! signatureOk (Platform::bundleOf (binary)))                          problem = "Signatur ungueltig";
                    if (problem.isEmpty() && kind == K::vst3)
                        sample = &p, sampleZip = zip;
                    if (problem.isEmpty())
                        problem = Installer::uninstall (p).error;
                    if (problem.isEmpty() && (Installer::detect (p).any() || target.exists()))
                        problem = "nach dem Entfernen noch da";

                    if (problem.isNotEmpty()) check (false, p.name + ": " + part.asset + ": " + problem);
                    else                      (kind == K::vst3 ? plugins : kind == K::au ? units : programs)++;
                }
            check (plugins + programs > 0, String (plugins) + " Plugins, " + String (units) + " Audio Units und " + String (programs) + " Programme installiert, aktualisiert und entfernt");

            // Zuletzt, denn macOS gibt ein einmal geladenes Plugin (Objective-C) bis zum Programmende nicht mehr frei
            if (sample != nullptr && Installer::install (*sample, K::vst3, sampleZip, {}).ok)
            {
                const auto binary = Installer::versionFileOf (K::vst3, Installer::getTarget (*sample, K::vst3));
                DynamicLibrary lib;
                check (lib.open (binary.getFullPathName()), sample->name + " laesst sich laden");
                check (Platform::isFileInUse (binary), "geladenes Plugin erkannt");
                check (! Installer::uninstall (*sample).ok && Installer::detect (*sample).vst3, "geladenes Plugin wird nicht entfernt");
            }
        }

        report << (allOk ? "ALLE PRUEFUNGEN BESTANDEN\n" : "MINDESTENS EINE PRUEFUNG FEHLGESCHLAGEN\n");
        outDir.getChildFile ("selftest.txt").replaceWithText (report);
        setApplicationReturnValue (allOk ? 0 : 1);
    }
