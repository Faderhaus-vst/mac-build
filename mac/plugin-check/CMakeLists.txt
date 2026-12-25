cmake_minimum_required(VERSION 3.22)
# Kleiner VST3-Host zum Prüfen gebauter Plugins: -DJUCE_DIR=<Pfad zu JUCE>
project(PluginCheck VERSION 1.0.0)
add_subdirectory(${JUCE_DIR} juce)
juce_add_gui_app(PluginCheck PRODUCT_NAME "PluginCheck"
    BUNDLE_ID "com.faderhaus.plugincheck"
    PLUGINHOST_AU TRUE)
target_sources(PluginCheck PRIVATE Main.cpp)
target_compile_definitions(PluginCheck PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_LADSPA=0)
target_link_libraries(PluginCheck PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
