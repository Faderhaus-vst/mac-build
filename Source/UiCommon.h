#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "DesignSystem.h"
#include "Lang.h"
#include "ui/PbPaint.h"
#include "ui/FhLookAndFeel.h"

/** Text mit Umlauten (Quelltext ist UTF-8). */
inline juce::String de (const char* utf8) { return juce::String::fromUTF8 (utf8); }

/** Icon-Knopf im Alu-Look (ohne Fläche, hover tint). */
using IconButton = pb::IconButton;

/** Aussehen: Faderhaus (auf dem gemeinsamen Designsystem). */
class AppLookAndFeel : public pb::FhLookAndFeel {};
