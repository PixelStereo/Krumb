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

# pxs-qt, pinned as a submodule on its release tag; it brings pxs-core.
add_subdirectory(third_party/pxs-qt EXCLUDE_FROM_ALL)

add_executable(Krumb WIN32 MACOSX_BUNDLE
  src/main.cpp src/mainwindow.cpp src/mainwindow.hpp
  src/belaremote.cpp src/belaremote.hpp
  src/host.cpp src/host.hpp src/params.hpp
  src/audio.cpp src/audio.hpp
  src/widgets.cpp src/widgets.hpp
  src/granola/GranolaModel.cpp src/granola/grain.cpp)
target_include_directories(Krumb PRIVATE src/compat src/granola)
set_target_properties(Krumb PROPERTIES OUTPUT_NAME "${KRUMB_APP_NAME}"
  MACOSX_BUNDLE_GUI_IDENTIFIER com.pixelstereo.krumb
  MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/packaging/Info.plist.in")
target_compile_definitions(Krumb PRIVATE KRUMB_VERSION="${KRUMB_VERSION}" KRUMB_NAME="${KRUMB_APP_NAME}")
target_link_libraries(Krumb PRIVATE
  Qt6::Widgets Qt6::Multimedia
  pxs::tree pxs::oscquery pxs::oscclient pxs::theme pxs::widgets pxs::presetview pxs::midi)

# What the loader makes of a file: ninja loader_test && ./loader_test file.wav [rate]
add_executable(loader_test EXCLUDE_FROM_ALL tests/loader_test.cpp src/audio.cpp src/host.cpp
  src/granola/GranolaModel.cpp src/granola/grain.cpp)
target_include_directories(loader_test PRIVATE src/compat src/granola)
target_link_libraries(loader_test PRIVATE Qt6::Core Qt6::Multimedia)

# The processor and its host, without Qt: ctest
enable_testing()
add_executable(host_test tests/host_test.cpp src/host.cpp src/granola/GranolaModel.cpp src/granola/grain.cpp)
target_include_directories(host_test PRIVATE src/compat src/granola)
add_test(NAME host COMMAND host_test)
