find_package(Git REQUIRED)
set(KRUMB_PATCHED_EFFECTS "${CMAKE_CURRENT_BINARY_DIR}/patched-effects")

# Patch only the affected files in the build tree. Submodule worktrees stay clean.
function(krumb_patch_effects dependency patch_name)
  set(destination "${KRUMB_PATCHED_EFFECTS}/${dependency}")
  set(patch "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/patches/${patch_name}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${patch}")
  foreach(source IN LISTS ARGN)
    configure_file("${PROJECT_SOURCE_DIR}/third_party/${dependency}/${source}"
                   "${destination}/${source}" COPYONLY)
  endforeach()
  # Git for Windows can check out a patch with CRLF line endings.
  file(READ "${patch}" patch_content)
  string(REPLACE "\r\n" "\n" patch_content "${patch_content}")
  file(WRITE "${destination}/${patch_name}" "${patch_content}")
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "GIT_CEILING_DIRECTORIES=${KRUMB_PATCHED_EFFECTS}"
            "${GIT_EXECUTABLE}" apply --ignore-space-change --whitespace=error "${patch_name}"
    WORKING_DIRECTORY "${destination}"
    RESULT_VARIABLE result
    ERROR_VARIABLE error)
  if(NOT result STREQUAL "0")
    message(FATAL_ERROR "Unable to apply ${patch_name}: ${error}")
  endif()
endfunction()

krumb_patch_effects(pxs-faust pxs-faust-output-meter.patch
  src/Effects.cpp include/pxs/faust/Effects.h tests/effects_test.cpp)
set_property(TARGET pxs_faust PROPERTY SOURCES "${KRUMB_PATCHED_EFFECTS}/pxs-faust/src/Effects.cpp")
target_include_directories(pxs_faust BEFORE PUBLIC "${KRUMB_PATCHED_EFFECTS}/pxs-faust/include")

krumb_patch_effects(pxs-qt pxs-qt-foldable-effects.patch
  src/effectsview/EffectsView.cpp src/effectsview/pxs/EffectsView.h)
set_property(TARGET pxs_effectsview PROPERTY SOURCES
  "${KRUMB_PATCHED_EFFECTS}/pxs-qt/src/effectsview/EffectsView.cpp"
  "${KRUMB_PATCHED_EFFECTS}/pxs-qt/src/effectsview/pxs/EffectsView.h")
target_include_directories(pxs_effectsview BEFORE PUBLIC "${KRUMB_PATCHED_EFFECTS}/pxs-qt/src/effectsview")
