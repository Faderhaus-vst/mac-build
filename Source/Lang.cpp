#include "Lang.h"

using namespace juce;

namespace lang
{
    namespace
    {
        Mode mode = Mode::system;
        String systemOverride;
        File sharedOverride;
    }

    Mode getMode()              { return mode; }
    void setMode (Mode m)       { mode = m; }

    String modeToString (Mode m)
    {
        switch (m)
        {
            case Mode::english: return "en";
            case Mode::german:  return "de";
            case Mode::system:  break;
        }
        return "system";
    }

    Mode modeFromString (const String& s)
    {
        if (s == "en") return Mode::english;
        if (s == "de") return Mode::german;
        return Mode::system;
    }

    void setSystemLanguageOverride (const String& s) { systemOverride = s.trim().toLowerCase(); }

    String systemLanguage()
    {
        if (systemOverride.isNotEmpty())
            return systemOverride;

        // Anzeigesprache von Windows ("de-DE", "en-US" ...), sonst die Sprache der Region
        auto display = SystemStats::getDisplayLanguage();
        if (display.isEmpty())
            display = SystemStats::getUserLanguage();
        return display.upToFirstOccurrenceOf ("-", false, false).upToFirstOccurrenceOf ("_", false, false).toLowerCase();
    }

    bool isGerman()
    {
        switch (mode)
        {
            case Mode::german:  return true;
            case Mode::english: return false;
            case Mode::system:  break;
        }
        return systemLanguage() == "de";
    }

    //==============================================================================
    File sharedSettingsFile()
    {
        if (sharedOverride != File())
            return sharedOverride;
        // wie im PB Kit: PB_SETTINGS_FILE ersetzt den Pfad (Tests)
        if (const auto env = SystemStats::getEnvironmentVariable ("PB_SETTINGS_FILE", {}); env.isNotEmpty() && File::isAbsolutePath (env))
            return File (env);
        return File::getSpecialLocation (File::userApplicationDataDirectory)
                   .getChildFile ("Faderhaus").getChildFile ("settings.json");
    }

    File legacySharedSettingsFile()
    {
        if (sharedOverride != File())
            return sharedOverride.getParentDirectory().getSiblingFile ("Patchbay").getChildFile ("settings.json");
        return File::getSpecialLocation (File::userApplicationDataDirectory)
                   .getChildFile ("Patchbay").getChildFile ("settings.json");
    }

    bool migrateSharedSettings (const File& oldFile, const File& newFile)
    {
        // einmalig: die alte Datei (früherer Name) übernehmen, wenn es die neue noch nicht gibt
        if (newFile.existsAsFile() || ! oldFile.existsAsFile())
            return false;
        return newFile.getParentDirectory().createDirectory().wasOk() && oldFile.copyFileTo (newFile);
    }

    void setSharedSettingsFileOverride (const File& f) { sharedOverride = f; }

    String getPluginLanguage()
    {
        migrateSharedSettings (legacySharedSettingsFile(), sharedSettingsFile());
        const auto json = JSON::parse (sharedSettingsFile());
        return json.getProperty ("pluginLanguage", "en").toString() == "de" ? "de" : "en";
    }

    bool setPluginLanguage (const String& codeToSet)
    {
        migrateSharedSettings (legacySharedSettingsFile(), sharedSettingsFile());
        const auto file = sharedSettingsFile();
        auto json = JSON::parse (file);
        auto* obj = json.getDynamicObject();
        if (obj == nullptr)
        {
            json = var (new DynamicObject());
            obj = json.getDynamicObject();
        }
        obj->setProperty ("pluginLanguage", codeToSet == "de" ? "de" : "en");
        const bool ok = file.getParentDirectory().createDirectory().wasOk()
                     && file.replaceWithText (JSON::toString (json) + "\n");

        // Noch nicht aktualisierte PB-Plugins lesen die alte Datei: solange es sie gibt, dort mitschreiben
        if (const auto old = legacySharedSettingsFile(); ok && old.existsAsFile() && old != file)
        {
            auto oldJson = JSON::parse (old);
            if (auto* o = oldJson.getDynamicObject())
            {
                o->setProperty ("pluginLanguage", codeToSet == "de" ? "de" : "en");
                old.replaceWithText (JSON::toString (oldJson) + "\n");
            }
        }
        return ok;
    }
}
