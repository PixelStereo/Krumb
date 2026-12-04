cmake_minimum_required(VERSION 3.21)
include(cmake/Version.cmake)
project(Krumb VERSION ${KRUMB_VERSION_NUMERIC} LANGUAGES CXX)
# What the packaging scripts read, so that they never rebuild the name
file(WRITE "${CMAKE_BINARY_DIR}/application.json"
     "{\"name\":\"${KRUMB_APP_NAME}\",\"version\":\"${KRUMB_VERSION}\"}\n")
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Widgets Network Multimedia)

# Build the native MIDI backend bundled with pxs-core.
set(PXS_CORE_BUILD_RTMIDI ON)
add_subdirectory(third_party/pxs-qt EXCLUDE_FROM_ALL)

# The icon: the .icns in the bundle's Resources, the .ico in the Windows executable
set(KRUMB_ICON packaging/krumb.icns)
set_source_files_properties(${KRUMB_ICON} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
if(WIN32)
  configure_file(packaging/krumb.rc.in "${CMAKE_BINARY_DIR}/krumb.rc" @ONLY)
  set(KRUMB_ICON "${CMAKE_BINARY_DIR}/krumb.rc")
endif()

add_subdirectory(third_party/pxs-faust EXCLUDE_FROM_ALL)
if(NOT TARGET pxs::effectsview)
  add_library(krumb_effectsview STATIC third_party/pxs-qt-effectsview/EffectsView.cpp)
  add_library(pxs::effectsview ALIAS krumb_effectsview)
  target_include_directories(krumb_effectsview PUBLIC third_party/pxs-qt-effectsview)
  target_link_libraries(krumb_effectsview PUBLIC pxs::widgets pxs::theme)
endif()

add_executable(Krumb WIN32 MACOSX_BUNDLE ${KRUMB_ICON}
  src/main.cpp src/mainwindow.cpp src/mainwindow.hpp
  src/belaremote.cpp src/belaremote.hpp
  src/fxpanel.cpp src/fxpanel.hpp
  src/host.cpp src/host.hpp src/params.hpp
  src/audio.cpp src/audio.hpp
  src/widgets.cpp src/widgets.hpp
  src/logo.cpp src/logo.hpp src/midimap.cpp src/midimap.hpp
  src/granola/GranolaModel.cpp src/granola/grain.cpp)
target_include_directories(Krumb PRIVATE src/compat src/granola)
set_target_properties(Krumb PROPERTIES OUTPUT_NAME "${KRUMB_APP_NAME}"
  MACOSX_BUNDLE_GUI_IDENTIFIER com.pixelstereo.krumb
  MACOSX_BUNDLE_ICON_FILE krumb.icns
  MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/packaging/Info.plist.in")
target_compile_definitions(Krumb PRIVATE KRUMB_VERSION="${KRUMB_VERSION}" KRUMB_NAME="${KRUMB_APP_NAME}")
target_link_libraries(Krumb PRIVATE
  Qt6::Widgets Qt6::Multimedia pxs::faust
  pxs::oscquery pxs::oscclient pxs::presetview pxs::midi pxs::filterview pxs::effectsview)

if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
  enable_language(OBJCXX)
  set_target_properties(Krumb PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED ON)
  set(KRUMB_FX_LICENSES third_party/pxs-faust/FAUST-LICENSE.txt third_party/pxs-faust/STK-LICENSE.md)
  set_source_files_properties(${KRUMB_FX_LICENSES} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  target_sources(Krumb PRIVATE src/microphone_mac.mm src/microphone_mac.hpp ${KRUMB_FX_LICENSES})
  find_library(KRUMB_AVFOUNDATION AVFoundation REQUIRED)
  target_link_libraries(Krumb PRIVATE "${KRUMB_AVFOUNDATION}")
  if(NOT CMAKE_GENERATOR STREQUAL "Xcode")
    # Seal Info.plist and give the local app its bundle identity before macOS asks for consent.
    add_custom_command(TARGET Krumb POST_BUILD
      COMMAND /usr/bin/codesign --force --sign - "$<TARGET_BUNDLE_DIR:Krumb>"
      VERBATIM)
  endif()
endif()

# What the loader makes of a file: ninja loader_test && ./loader_test file.wav [rate]
add_executable(loader_test tests/loader_test.cpp src/audio.cpp src/host.cpp
  src/granola/GranolaModel.cpp src/granola/grain.cpp)
target_include_directories(loader_test PRIVATE src/compat src/granola)
target_link_libraries(loader_test PRIVATE Qt6::Core Qt6::Multimedia pxs::faust)

# The processor and its host, without Qt: ctest
enable_testing()
add_test(NAME capture_wav COMMAND loader_test --capture-roundtrip)
add_executable(host_test tests/host_test.cpp src/host.cpp src/granola/GranolaModel.cpp src/granola/grain.cpp)
target_include_directories(host_test PRIVATE src/compat src/granola)
target_link_libraries(host_test PRIVATE pxs::faust)
add_test(NAME host COMMAND host_test)

# The application icons, painted from the logo: ninja make_icons && ./make_icons packaging/
add_executable(make_icons EXCLUDE_FROM_ALL tools/make_icons.cpp src/logo.cpp)
target_include_directories(make_icons PRIVATE src)
target_link_libraries(make_icons PRIVATE Qt6::Gui)

# MIDI mapping without a controller: ctest
add_executable(midimap_test tests/midimap_test.cpp src/midimap.cpp)
target_include_directories(midimap_test PRIVATE src)
target_link_libraries(midimap_test PRIVATE Qt6::Core pxs::midi)
add_test(NAME midimap COMMAND midimap_test)
