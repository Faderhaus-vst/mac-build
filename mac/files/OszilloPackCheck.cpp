// FH Oszillo auf dem Mac: ein echtes Preset-Pack installieren, jedes Preset laden und spielen, danach wieder entfernen.
//   PbOszilloPackCheck <Datei.fhpack>
#include "Processor.h"
#include <iostream>

int main (int argc, char** argv)
{
    using namespace juce;
    if (argc < 2) return 2;
    const auto dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("fh-oszillo-packcheck");
    dir.deleteRecursively();
    setenv ("OSZILLO_USER_DIR", dir.getFullPathName().toRawUTF8(), 1);
    ScopedJuceInitialiser_GUI gui;

    int failed = 0;
    const auto check = [&failed] (bool ok, const String& what) { std::cout << (ok ? "[ OK ] " : "[FAIL] ") << what << std::endl; failed += ok ? 0 : 1; };

    oz::Processor p;
    p.setPlayConfigDetails (0, 2, 48000.0, 256);
    p.prepareToPlay (48000.0, 256);
    const auto factory = p.presets().size();
    const auto res = p.install (File::getCurrentWorkingDirectory().getChildFile (String::fromUTF8 (argv[1])));
    check (res.ok && p.packs().size() == 1, "Pack installiert: " + res.name);

    int loaded = 0;
    for (int i = 0; i < (int) p.presets().size(); ++i)
    {
        const auto info = p.presets()[(size_t) i];
        if (info.pack.isEmpty()) continue;
        p.loadPreset (i);
        float peak = 0.0f; bool finite = true;
        for (int block = 0; block < 560; ++block)   // 3 s, Note 2 s gehalten
        {
            AudioBuffer<float> b (2, 256); b.clear();
            MidiBuffer m;
            if (block == 2)   m.addEvent (MidiMessage::noteOn (1, 48, 0.8f), 0);
            if (block == 375) m.addEvent (MidiMessage::noteOff (1, 48), 0);
            p.processBlock (b, m);
            for (int c = 0; c < 2; ++c) for (int s = 0; s < 256; ++s) { const float x = b.getSample (c, s); finite = finite && std::isfinite (x); peak = jmax (peak, std::abs (x)); }
        }
        ++loaded;
        check (finite && peak > 0.01f && peak < 4.0f && p.presetName() == info.name, info.code + " " + info.name + ", Pegel " + String (peak, 3));
    }
    check (loaded > 0, String (loaded) + " Presets aus dem Pack, " + String ((int) factory) + " eigene");
    check (p.removePack (res.pack) && p.rescan() | true && p.packs().empty() && p.presets().size() == factory, "Pack entfernt");
    dir.deleteRecursively();
    return failed == 0 ? 0 : 1;
}
