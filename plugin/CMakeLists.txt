# KRUMB as a VST3 (and, on macOS, Audio Unit) instrument. A project of its own:
# the engine and JUCE, no Qt.
#
#   cmake -S plugin -B build-plugin -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-plugin --parallel
#   ctest --test-dir build-plugin --output-on-failure
cmake_minimum_required(VERSION 3.22)
include(../cmake/Version.cmake)
project(KrumbPlugin VERSION ${KRUMB_VERSION_NUMERIC} LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(APPLE)
  enable_language(OBJC OBJCXX)
endif()

add_subdirectory(../third_party/JUCE "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
add_subdirectory(../third_party/pxs-faust "${CMAKE_BINARY_DIR}/pxs-faust" EXCLUDE_FROM_ALL)

set(KRUMB_PLUGIN_FORMATS VST3)
if(APPLE)
  list(APPEND KRUMB_PLUGIN_FORMATS AU)
endif()

# The product name and codes are how a session finds the plugin again: no version in them.
juce_add_plugin(KrumbPlugin
  PRODUCT_NAME "Krumb"
  COMPANY_NAME "Pixel Stereo"
  BUNDLE_ID com.pixelstereo.krumb.plugin
  PLUGIN_MANUFACTURER_CODE PxSt
  PLUGIN_CODE Krmb
  FORMATS ${KRUMB_PLUGIN_FORMATS}
  IS_SYNTH TRUE
  NEEDS_MIDI_INPUT TRUE
  VST3_CATEGORIES Instrument Synth
  AU_MAIN_TYPE kAudioUnitType_MusicDevice
  COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(KrumbPlugin PRIVATE
  PluginProcessor.cpp PluginEditor.cpp Sounds.cpp
  ../src/host.cpp ../src/granola/GranolaModel.cpp ../src/granola/grain.cpp)
target_include_directories(KrumbPlugin PUBLIC . ../src ../src/compat ../src/granola)
target_compile_definitions(KrumbPlugin PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_USE_MP3AUDIOFORMAT=1)
target_link_libraries(KrumbPlugin
  PRIVATE juce::juce_audio_utils pxs::faust
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

# The processor and its editor, without a DAW
enable_testing()
juce_add_console_app(plugin_test)
target_sources(plugin_test PRIVATE tests/plugin_test.cpp)
target_link_libraries(plugin_test PRIVATE KrumbPlugin juce::juce_audio_utils pxs::faust)
target_compile_definitions(plugin_test PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1) # it waits for the loading thread
add_test(NAME plugin COMMAND plugin_test)

# The built VST3, loaded and played the way a host does it
juce_add_console_app(vst3_load_test)
target_sources(vst3_load_test PRIVATE tests/vst3_load_test.cpp)
target_compile_definitions(vst3_load_test PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(vst3_load_test PRIVATE juce::juce_audio_processors juce::juce_recommended_config_flags)
add_dependencies(vst3_load_test KrumbPlugin_VST3)
get_target_property(KRUMB_VST3_PATH KrumbPlugin_VST3 JUCE_PLUGIN_ARTEFACT_FILE)
add_test(NAME vst3_load COMMAND vst3_load_test "${KRUMB_VST3_PATH}")
