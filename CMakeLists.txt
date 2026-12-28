cmake_minimum_required(VERSION 3.22)

# Statische MSVC-Runtime: die .exe läuft ohne extra VC++-Redistributable
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Versionsnummer kommt aus der Datei VERSION (wird von release.ps1 hochgezählt)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" APP_VERSION LIMIT_COUNT 1)
string(STRIP "${APP_VERSION}" APP_VERSION)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")

project(PluginLauncher VERSION ${APP_VERSION} LANGUAGES C CXX)

# GO-LIVE-SCHALTER (docs/go-live.md):
#   OFF = wie bisher: private Repos den alten privaten Repos, GitHub-API mit Token aus den Einstellungen
#   ON  = Open Source: Faderhaus-vst/*, kein Token, nur Rohdateien + Release-Downloads (versions.json)
set(FADERHAUS_PRIVATE_REPO "" CACHE STRING "Nur private Builds: altes privates App-Repo (owner/repo)")
option(FADERHAUS_PUBLIC_SOURCE "Katalog, Versionen und Downloads ohne Token aus der Organisation Faderhaus-vst" ON)

add_subdirectory(libs/JUCE)
include(design/DesignSystem.cmake)

# Linux: HTTPS geht nur über libcurl (unter Windows macht das WinINet). Die Bibliothek wird erst beim Start geladen,
# damit dieselbe Datei auf allen Distributionen läuft.
if(UNIX AND NOT APPLE)
    set(FADERHAUS_LINUX TRUE)
else()
    set(FADERHAUS_LINUX FALSE)
endif()

# macOS: eine Datei für Apple-Chips und Intel (muss vor project() stehen, daher beim Aufruf:
#   cmake -G Ninja -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0)
if(APPLE)
    enable_language(OBJCXX)
    set(FADERHAUS_PLATFORM_SOURCE Source/PlatformMac.mm)
elseif(FADERHAUS_LINUX)
    set(FADERHAUS_PLATFORM_SOURCE Source/PlatformLinux.cpp Source/WindowCaptureLinux.cpp)
else()
    set(FADERHAUS_PLATFORM_SOURCE Source/Platform.cpp)
endif()

juce_add_gui_app(PluginLauncher
    BUNDLE_ID "com.faderhaus.app"
    PRODUCT_NAME "Faderhaus"
    COMPANY_NAME "Faderhaus"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/faderhaus-icon-256.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Resources/faderhaus-icon-256.png"
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL ${FADERHAUS_LINUX})

# Eingebauter Katalog (Rückfallebene, wenn catalog.json aus dem Repo nicht geladen werden kann)
juce_add_binary_data(PluginLauncherData SOURCES catalog.json Resources/faderhaus-icon-256.png
    Resources/faderhaus-logo.svg Resources/faderhaus-mark.svg Resources/faderhaus-wortmarke.svg
    Resources/faderhaus-mark-16.svg Resources/faderhaus-mark-20.svg Resources/faderhaus-mark-24.svg Resources/faderhaus-mark-32.svg
    # Genre-Cover (Sample Packs), Handoff 05.12.
    Resources/genre-cover/afrobeats.svg
    Resources/genre-cover/amapiano.svg
    Resources/genre-cover/boom-bap.svg
    Resources/genre-cover/brazilian-funk.svg
    Resources/genre-cover/cloud-rap.svg
    Resources/genre-cover/dancehall.svg
    Resources/genre-cover/deep-house.svg
    Resources/genre-cover/detroit.svg
    Resources/genre-cover/drill.svg
    Resources/genre-cover/drum-und-bass.svg
    Resources/genre-cover/dubstep.svg
    Resources/genre-cover/edm.svg
    Resources/genre-cover/grime.svg
    Resources/genre-cover/hardstyle.svg
    Resources/genre-cover/hip-hop.svg
    Resources/genre-cover/house.svg
    Resources/genre-cover/hyperpop.svg
    Resources/genre-cover/jersey-club.svg
    Resources/genre-cover/latin.svg
    Resources/genre-cover/lo-fi.svg
    Resources/genre-cover/phonk.svg
    Resources/genre-cover/plugg.svg
    Resources/genre-cover/pluggnb.svg
    Resources/genre-cover/pop.svg
    Resources/genre-cover/r-und-b.svg
    Resources/genre-cover/rage.svg
    Resources/genre-cover/reggaeton.svg
    Resources/genre-cover/synthwave.svg
    Resources/genre-cover/tech-house.svg
    Resources/genre-cover/techno.svg
    Resources/genre-cover/trap.svg
    Resources/genre-cover/uk-drill.svg
    Resources/genre-cover/uk-garage.svg)

# Gemeinsames Designsystem (Schrift, Farben, Formen, Icons) + Kontrast-Test
design_system_add(PluginLauncher)
design_system_add_test()

target_sources(PluginLauncher
    PRIVATE
        Source/Main.cpp
        Source/LauncherComponent.cpp
        Source/Shell.cpp
        Source/HomePage.cpp
        Source/HelpPage.cpp
        Source/ProductsPage.cpp
        Source/StudioPage.cpp
        Source/SampleLibrary.cpp
        Source/SampleArt.cpp
        Source/SoundPacks.cpp
        Source/SamplesPage.cpp
        Source/PresetFormats.cpp
        Source/PresetLibrary.cpp
        Source/PluginHost.cpp
        Source/PluginHelper.cpp
        Source/Preview.cpp
        Source/PresetsPage.cpp
        Source/SoundAnalysis.cpp
        Source/SoundMapPage.cpp
        libs/zstd/zstddeclib.c
        Source/SettingsPage.cpp
        Source/Lang.cpp
        Source/Catalog.cpp
        Source/FlStudio.cpp
        Source/GitHub.cpp
        Source/Distribution.cpp
        Source/PublicIndex.cpp
        Source/Installer.cpp
        Source/SelfInstall.cpp
        ${FADERHAUS_PLATFORM_SOURCE}
        Source/Overlay.cpp
        Source/PluginFinder.cpp
        Source/ui/PbPaint.cpp
        Source/ui/FhLookAndFeel.cpp)

target_include_directories(PluginLauncher PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/Source/ui")

target_compile_definitions(PluginLauncher
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=$<BOOL:${FADERHAUS_LINUX}>
        JUCE_LOAD_CURL_SYMBOLS_LAZILY=1
        JUCE_USE_MP3AUDIOFORMAT=1
        JUCE_PLUGINHOST_VST3=1
        FADERHAUS_PUBLIC_SOURCE=$<BOOL:${FADERHAUS_PUBLIC_SOURCE}>
        FADERHAUS_PRIVATE_REPO="${FADERHAUS_PRIVATE_REPO}"
        JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:PluginLauncher,JUCE_PRODUCT_NAME>"
        JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:PluginLauncher,JUCE_VERSION>")

if(MSVC)
    target_compile_options(PluginLauncher PRIVATE /utf-8)
endif()

target_link_libraries(PluginLauncher
    PRIVATE
        PluginLauncherData
        juce::juce_gui_extra
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_cryptography
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
