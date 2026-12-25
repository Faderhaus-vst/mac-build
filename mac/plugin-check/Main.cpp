// Prüft ein VST3 wie eine DAW: laden, Ton durchschicken, Zustand speichern und zurückladen, Fenster öffnen.
//   PluginCheck <X.vst3> [bild.png]      (Linux: "import" von ImageMagick, macOS: screencapture)
// Eine Zeile Ergebnis, Exit-Code 0 = in Ordnung. Je Plugin ein eigener Prozess, damit ein Absturz nur dieses trifft.

#include <juce_audio_utils/juce_audio_utils.h>
#include <iostream>

using namespace juce;

class CheckApp final : public JUCEApplication
{
    struct Window final : DocumentWindow
    {
        Window() : DocumentWindow ("PluginCheck", Colours::black, 0) { setUsingNativeTitleBar (false); setTitleBarHeight (0); }
    };

public:
    const String getApplicationName() override      { return "PluginCheck"; }
    const String getApplicationVersion() override   { return "1.0"; }
    bool moreThanOneInstanceAllowed() override      { return true; }

    void initialise (const String&) override
    {
        const auto args = getCommandLineParameterArray();
        const File bundle (args[0].unquoted());
        picture = args.size() > 1 ? File (args[1].unquoted()) : File();
        name = bundle.getFileName();

        std::unique_ptr<AudioPluginFormat> owned;
       #if JUCE_MAC
        if (bundle.hasFileExtension (".component"))   // Audio Unit: muss dafür im Components-Ordner liegen
            owned = std::make_unique<AudioUnitPluginFormat>();
        else
       #endif
            owned = std::make_unique<VST3PluginFormat>();
        auto& format = *owned;
        OwnedArray<PluginDescription> found;
        format.findAllTypesForFile (found, bundle.getFullPathName());
        if (found.isEmpty()) return end ("wird nicht erkannt");
        description = found[0]->name + " " + found[0]->version + (found[0]->isInstrument ? " (Instrument)" : "");

        String error;
        plugin = format.createInstanceFromDescription (*found[0], 48000.0, 512, error);
        if (plugin == nullptr) return end ("startet nicht: " + error);

        // Ton: 2 s Rauschen, bei Instrumenten eine Note
        plugin->enableAllBuses();
        plugin->setRateAndBufferSizeDetails (48000.0, 512);
        plugin->prepareToPlay (48000.0, 512);
        AudioBuffer<float> audio (jmax (2, plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels()), 512);
        Random random (1);
        float peak = 0.0f;
        for (int block = 0; block < 188; ++block)
        {
            MidiBuffer midi;
            if (block == 0) midi.addEvent (MidiMessage::noteOn (1, 60, 0.8f), 0);
            for (int c = 0; c < audio.getNumChannels(); ++c)
                for (int i = 0; i < 512; ++i)
                    audio.setSample (c, i, (random.nextFloat() - 0.5f) * 0.25f);
            plugin->processBlock (audio, midi);
            for (int c = 0; c < plugin->getTotalNumOutputChannels(); ++c)
                for (int i = 0; i < 512; ++i)
                {
                    const auto v = audio.getSample (c, i);
                    if (! std::isfinite (v)) return end ("liefert ungueltige Werte (NaN/Inf)");
                    peak = jmax (peak, std::abs (v));
                }
        }
        plugin->releaseResources();
        if (peak > 16.0f) return end ("viel zu laut: " + String (peak));
        info << "Pegel " << String (peak, 3);

        MemoryBlock state;
        plugin->getStateInformation (state);
        plugin->setStateInformation (state.getData(), (int) state.getSize());
        info << ", " << plugin->getParameters().size() << " Parameter, Zustand " << (int) state.getSize() << " B";

        editor.reset (plugin->hasEditor() ? plugin->createEditorIfNeeded() : nullptr);
        if (editor == nullptr) return end ("hat kein Fenster");
        info << ", Fenster " << editor->getWidth() << "x" << editor->getHeight();
        if (editor->getWidth() < 100 || editor->getHeight() < 60) return end ("Fenster zu klein");
        window = std::make_unique<Window>();
        window->setContentNonOwned (editor.get(), true);
        window->setTopLeftPosition (0, 0);
        window->setVisible (true);

        Timer::callAfterDelay (2500, [this]
        {
            if (picture != File())
            {
                ChildProcess shot;
               #if JUCE_MAC
                const auto r = editor->getScreenBounds();
                shot.start (StringArray { "/usr/sbin/screencapture", "-x", "-R", String (r.getX()) + "," + String (r.getY()) + "," + String (r.getWidth()) + "," + String (r.getHeight()), picture.getFullPathName() });
               #else
                shot.start (StringArray { "import", "-window", "root", "-crop", String (editor->getWidth()) + "x" + String (editor->getHeight()) + "+0+0", "+repage", picture.getFullPathName() });
               #endif
                shot.waitForProcessToFinish (15000);
            }
            window->clearContentComponent();
            window.reset();
            editor.reset();
            plugin.reset();   // beim Schließen stürzt gern noch etwas ab: erst danach ist es bestanden
            Timer::callAfterDelay (300, [this] { end ({}); });
        });
    }

    void shutdown() override { window.reset(); editor.reset(); plugin.reset(); }
    void systemRequestedQuit() override { quit(); }

private:
    void end (const String& problem)
    {
        std::cout << (problem.isEmpty() ? "ok" : "FEHLER") << "\t" << name << "\t" << description << "\t" << (problem.isEmpty() ? info : problem) << std::endl;
        setApplicationReturnValue (problem.isEmpty() ? 0 : 1);
        quit();
    }

    std::unique_ptr<AudioPluginInstance> plugin;
    std::unique_ptr<AudioProcessorEditor> editor;
    std::unique_ptr<Window> window;
    File picture;
    String name, description, info;
};

START_JUCE_APPLICATION (CheckApp)
