cmake_minimum_required(VERSION 3.22)
project(ChordTap VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")

# JUCE: 親フォルダに JUCE があればそれを、なければ取得する
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
  add_subdirectory(JUCE)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

set(FORMATS VST3 Standalone)
if(APPLE)
  list(APPEND FORMATS AU)
endif()

juce_add_plugin(ChordTap
  COMPANY_NAME "ChordTap"
  BUNDLE_ID "com.chordtap.chordtap"
  PLUGIN_MANUFACTURER_CODE Ctap
  PLUGIN_CODE Cdtp
  IS_SYNTH TRUE
  NEEDS_MIDI_INPUT TRUE
  NEEDS_MIDI_OUTPUT TRUE
  IS_MIDI_EFFECT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS TRUE
  NEEDS_WEB_BROWSER TRUE
  NEEDS_WEBVIEW2 FALSE
  VST3_CATEGORIES Instrument Generator
  AU_MAIN_TYPE kAudioUnitType_MusicDevice
  COPY_PLUGIN_AFTER_BUILD FALSE
  FORMATS ${FORMATS}
  PRODUCT_NAME "ChordTap")

# Web版の画面からプラグイン用の画面を作る
find_package(Python3 REQUIRED COMPONENTS Interpreter)
execute_process(COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_plugin_html.py RESULT_VARIABLE GEN_RC)
if(NOT GEN_RC EQUAL 0)
  message(FATAL_ERROR "make_plugin_html.py failed")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS web/chord-player.html tools/make_plugin_html.py)

juce_add_binary_data(ChordTapData SOURCES Resources/index.html)

target_sources(ChordTap PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)

target_compile_definitions(ChordTap PUBLIC
  JUCE_WEB_BROWSER=1
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(ChordTap
  PRIVATE ChordTapData juce::juce_audio_utils juce::juce_gui_extra juce::juce_dsp
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
