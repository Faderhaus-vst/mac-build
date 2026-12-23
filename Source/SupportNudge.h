#pragma once

#include <juce_core/juce_core.h>

/** Seltener Hinweis "Projekt unterstützen" (unten rechts, siehe SupportToast).
    Nur lokale Zeitstempel in den App-Einstellungen: kein Tracking, keine Netzwerkanfrage. */
namespace support
{
    inline constexpr int intervalDays     = 14;   // höchstens alle 14 Tage
    inline constexpr int graceDays        = 7;    // nie in den ersten 7 Tagen nach der ersten Nutzung
    inline constexpr int minUptimeMinutes = 5;    // nie direkt beim Start
    inline constexpr int autoHideSeconds  = 12;   // verschwindet von selbst

    /** Fällig? enabled = Schalter in den Einstellungen; firstUse = erster Start; lastShown = zuletzt gezeigt (Time() = nie).
        Sitzungsbedingungen (Laufzeit, Downloads, einmal pro Sitzung) prüft der Aufrufer. */
    inline bool due (juce::Time now, juce::Time firstUse, juce::Time lastShown, bool enabled)
    {
        using juce::RelativeTime;
        if (! enabled || firstUse == juce::Time())
            return false;
        if (now - firstUse < RelativeTime::days (graceDays))
            return false;
        return lastShown == juce::Time() || now - lastShown >= RelativeTime::days (intervalDays);
    }
}
