cmake_minimum_required(VERSION 3.22)
# Static MSVC runtime: the Windows VST3 needs no Visual C++ redistributable on the user's PC.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
project(CleanMixPro VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(CMP_BUILD_TESTS  "Build headless DSP unit tests" ON)
option(CMP_BUILD_PLUGIN "Build the JUCE plugin (VST3 + Standalone)" OFF)

# JUCE-free DSP library (header-only)
add_library(cmp_dsp INTERFACE)
target_include_directories(cmp_dsp INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/Source)
if(MSVC)
  target_compile_options(cmp_dsp INTERFACE /W4 /utf-8)
else()
  target_compile_options(cmp_dsp INTERFACE -Wall -Wextra)
endif()

if(CMP_BUILD_TESTS)
  enable_testing()
  add_subdirectory(Tests)
endif()

if(CMP_BUILD_PLUGIN)
  # JUCE: use a local checkout if JUCE_DIR is given, otherwise download the pinned release.
  if(DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    add_subdirectory("${JUCE_DIR}" JUCE)
  else()
    include(FetchContent)
    FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.15 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(juce)
  endif()

  option(CMP_BUILD_STANDALONE "Also build the standalone app" OFF)
  set(CMP_FORMATS VST3)
  if(CMP_BUILD_STANDALONE)
    list(APPEND CMP_FORMATS Standalone)
  endif()

  juce_add_plugin(CleanMixPro
    COMPANY_NAME "CleanMix"
    PRODUCT_NAME "CLEANMIX PRO"
    PLUGIN_MANUFACTURER_CODE Cmix
    PLUGIN_CODE Cmpr
    FORMATS ${CMP_FORMATS}
    IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx Dynamics
    COPY_PLUGIN_AFTER_BUILD FALSE)

  target_sources(CleanMixPro PRIVATE Source/Plugin/PluginProcessor.cpp Source/Plugin/PluginEditor.cpp)
  target_compile_definitions(CleanMixPro PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
  target_link_libraries(CleanMixPro
    PRIVATE juce::juce_audio_utils juce::juce_dsp cmp_dsp
    PUBLIC  juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
  if(MSVC)
    target_compile_options(CleanMixPro PUBLIC /utf-8)
  endif()

  # Headless self-test: real processor + real editor, no host or display needed.
  juce_add_console_app(CleanMixProSelfTest PRODUCT_NAME "CleanMixProSelfTest")
  target_sources(CleanMixProSelfTest PRIVATE Tests/SelfTest.cpp)
  target_include_directories(CleanMixProSelfTest PRIVATE Source)
  target_compile_definitions(CleanMixProSelfTest PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
  target_link_libraries(CleanMixProSelfTest PRIVATE CleanMixPro juce::juce_audio_utils juce::juce_dsp juce::juce_gui_basics juce::juce_audio_processors juce::juce_recommended_config_flags)
endif()
