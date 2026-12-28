#pragma once

#include <juce_core/juce_core.h>

/**
    Preset-Dateien verschiedener Instrumente: erkennen, Angaben daraus lesen (Kategorie, Tags) und in den Zustand
    übersetzen, den das VST3 vom Host bekommt - damit die App ein Preset vorspielen kann, ohne dass eine DAW offen ist.

        .pbpreset       Faderhaus (FH Oszillo, FH Walnut ...): XML, genau der Zustand des Plugins
        .SerumPreset    Serum 2: JSON-Kopf + zstd (CBOR)
        .vstpreset      jedes VST3 (Standard von Steinberg)
        .vital          Vital: JSON, genau der Zustand des Plugins
        andere          werden einsortiert und lassen sich ziehen, aber nicht vorspielen
*/
namespace PresetFormats
{
    bool isPreset (const juce::File&);
    /** "*.pbpreset;*.SerumPreset;..." für den Datei-Dialog. */
    juce::String wildcards();

    struct Info
    {
        juce::String category;      // vom Preset selbst genannt, z.B. "Bass"
        juce::StringArray tags;
    };
    /** Liest nur, was die Datei über sich sagt (schnell, kein Entpacken). */
    Info read (const juce::File&);

    /** Kann die App dieses Format vorspielen? */
    bool canPlay (const juce::File&);

    struct State
    {
        juce::MemoryBlock data;
        bool isVstPreset = false;   // data ist eine ganze .vstpreset-Datei, sonst der Zustand der Komponente
        bool loadsSlowly = false;   // Plugin lädt Samples/Wavetables im Hintergrund nach (Serum)
    };
    /** Zustand für das Plugin; false mit error, wenn die Datei nicht lesbar ist. */
    bool toPluginState (const juce::File&, State&, juce::String& error);

    /** Serum 2: Preset-Datei -> Zustand für das Plugin (leer bei Fehler). Eigen, damit der Selbsttest sie prüfen kann. */
    juce::MemoryBlock serumState (const juce::MemoryBlock& presetFile, juce::String& error);
}
