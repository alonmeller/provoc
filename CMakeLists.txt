cmake_minimum_required(VERSION 3.22)
project(ProVoc VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
if(APPLE)
  set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
endif()
if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

set(JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/JUCE" CACHE PATH "Path to JUCE")
add_subdirectory(${JUCE_DIR} JUCE)

set(PROVOC_FORMATS VST3 Standalone)
if(APPLE)
  list(APPEND PROVOC_FORMATS AU)
endif()

juce_add_plugin(ProVoc
  COMPANY_NAME "Alon Meller"
  COMPANY_WEBSITE "https://instagram.com/alonmeller"
  BUNDLE_ID "com.alonmeller.provoc"
  PLUGIN_MANUFACTURER_CODE Amlr
  PLUGIN_CODE Pvoc
  PRODUCT_NAME "ProVoc"
  VERSION 1.0.0
  ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png"
  FORMATS ${PROVOC_FORMATS}
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT TRUE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE
  MICROPHONE_PERMISSION_ENABLED TRUE
  MICROPHONE_PERMISSION_TEXT "ProVoc needs the microphone to process your voice."
  VST3_CATEGORIES Fx Pitch Shift
  AU_MAIN_TYPE kAudioUnitType_MusicEffect
  DESCRIPTION "Vocal processor: pitch correction, 3-voice harmony, morph, effects, looper")

target_sources(ProVoc PRIVATE
  Source/PluginProcessor.cpp
  Source/PluginEditor.cpp)

target_compile_definitions(ProVoc PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_DISPLAY_SPLASH_SCREEN=0
  JUCE_REPORT_APP_USAGE=0)

target_link_libraries(ProVoc
  PRIVATE
    juce::juce_audio_utils
    juce::juce_audio_processors
    juce::juce_dsp
  PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)

# offline DSP test harness (Linux CI / local checks)
option(PROVOC_BUILD_TESTS "Build offline render test" OFF)
if(PROVOC_BUILD_TESTS)
  juce_add_console_app(ProVocRender PRODUCT_NAME "ProVocRender")
  target_sources(ProVocRender PRIVATE Tests/Render.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
  target_compile_definitions(ProVocRender PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="ProVoc" JucePlugin_Build_Standalone=0)
  target_link_libraries(ProVocRender PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp juce::juce_audio_formats)
endif()
