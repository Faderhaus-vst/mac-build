#pragma once

#include <juce_events/juce_events.h>
#include <deque>

/**
    Plugins nur in einem eigenen Prozess öffnen: Die App startet sich selbst ein zweites Mal ohne Fenster ("--fhpluginhelper:...").
    Stürzt ein Plugin ab oder hängt es, ist nur dieser Helfer weg, die App läuft weiter und macht mit dem nächsten Auftrag weiter.

    Zwei Aufträge:
        Klang   Preset in das VST3 laden, eine kurze Phrase spielen, als .ogg ablegen
        Bild    Fenster des VST3 kurz öffnen (hinter den anderen Fenstern) und ein Bild davon machen
*/
class PluginHelper : private juce::Timer
{
public:
    /** error ist ein Kürzel (oder ein Text vom Plugin-System), describe() macht daraus einen Satz. */
    struct Result { bool ok = false; juce::String error; };
    static juce::String describe (const juce::String& error);
    using Callback = std::function<void (const Result&)>;

    PluginHelper();
    ~PluginHelper() override;

    /** Preset vorspielen und aufnehmen. area bestimmt die Phrase (Bass tief, Pads als Akkord ...). urgent = vor allen anderen. */
    void render (const juce::File& plugin, const juce::File& preset, const juce::String& area, const juce::File& target, bool urgent, Callback);
    /** Bild vom Fenster des Plugins als PNG. */
    void takePicture (const juce::File& plugin, const juce::File& target, Callback);

    /** Wartende Klang-Aufträge, die nicht eilig sind, verwerfen (ohne Rückmeldung). */
    void dropBackgroundJobs();
    int numWaiting() const { return (int) waiting.size() + (current != nullptr ? 1 : 0); }

    //==============================================================================
    static constexpr const char* commandId = "fhpluginhelper";
    /** In initialise(): ist dieser Prozess der Helfer? Dann läuft er ab jetzt als solcher (nichts weiter starten). */
    static bool runAsHelper (const juce::String& commandLine);
    static bool isHelperCommandLine (const juce::String& commandLine) { return commandLine.contains (juce::String ("--") + commandId + ":"); }
    /** In shutdown(): Plugin im Helfer ordentlich schließen. */
    static void shutdownHelper();

private:
    struct Job { int id = 0; bool urgent = false; juce::var message; Callback done; };
    class Connection;

    void add (std::unique_ptr<Job>, bool atFront);
    void startNext();
    void finish (int id, Result);
    void helperLost (const Connection*);
    void timerCallback() override;

    std::deque<std::unique_ptr<Job>> waiting;
    std::unique_ptr<Job> current;
    std::unique_ptr<Connection> connection;
    juce::uint32 startedAt = 0, idleSince = 0;
    int nextId = 1;

    JUCE_DECLARE_WEAK_REFERENCEABLE (PluginHelper)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginHelper)
};
