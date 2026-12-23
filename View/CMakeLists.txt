cmake_minimum_required(VERSION 3.24)
if(WIN32 OR CMAKE_HOST_WIN32)
  set(CMAKE_GENERATOR_TOOLSET "ClangCL" CACHE STRING "Must match the Skia archives" FORCE)
endif()
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/../VERSION" VIEW_VERSION LIMIT_COUNT 1)
project(View VERSION ${VIEW_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_C_VISIBILITY_PRESET hidden)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)
set(BUILD_SHARED_LIBS OFF)
if(WIN32)
  set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded)          # static CRT, every configuration
  add_compile_options(/utf-8 /EHsc /permissive- /W4)
  add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
else()
  add_compile_options(-Wall -Wextra)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  option(VIEW_BUILD_PLUGIN "Build the 4D plugin" OFF)
  add_compile_definitions(_GLIBCXX_USE_CXX11_ABI=0)      # the Linux archive uses the old ABI
else()
  option(VIEW_BUILD_PLUGIN "Build the 4D plugin" ON)
endif()
option(VIEW_BUILD_UI "Build the editor (also used by viewctl)" ${VIEW_BUILD_PLUGIN})
option(VIEW_BUILD_CLI "Build viewctl" ON)
option(VIEW_BUILD_TESTS "Build native tests" ON)
include(cmake/Skia.cmake)                                # defines view_skia, pinned by SHA-256

set(GENERATED "${CMAKE_BINARY_DIR}/generated")
configure_file(cmake/Version.h.in "${GENERATED}/Version.h" @ONLY)
# Interface texts: one raw string literal per 8 KiB (MSVC limits their length).
set(STRINGS_INC "")
foreach(language en ja)
  set(file "${CMAKE_CURRENT_SOURCE_DIR}/resources/strings/${language}.json")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${file}")
  file(READ "${file}" hex HEX)
  string(REGEX REPLACE "(................................................................)" "\\1\n" hex "${hex}")
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "\\\\x\\1" hex "${hex}")
  string(REGEX REPLACE "([^\n]+)" "\"\\1\"" hex "${hex}")
  string(APPEND STRINGS_INC "${hex},\n")
endforeach()
file(CONFIGURE OUTPUT "${GENERATED}/StringsData.inc" CONTENT "@STRINGS_INC@" @ONLY)

file(GLOB CORE CONFIGURE_DEPENDS src/core/*.cpp src/formula/*.cpp src/codec/*.cpp src/commands/*.cpp)
add_library(view_core STATIC ${CORE})
target_include_directories(view_core PUBLIC src "${GENERATED}")   # no third-party include path here

file(GLOB RENDER CONFIGURE_DEPENDS src/render/*.cpp)
add_library(view_render STATIC ${RENDER})
target_link_libraries(view_render PUBLIC view_core PRIVATE view_skia)

if(VIEW_BUILD_CLI)
  file(GLOB CLI CONFIGURE_DEPENDS src/cli/*.cpp)
  add_executable(viewctl ${CLI})
  target_link_libraries(viewctl PRIVATE view_render)
endif()

if(VIEW_BUILD_TESTS)
  enable_testing()
  file(GLOB TESTS CONFIGURE_DEPENDS tests/test_*.cpp)
  if(NOT VIEW_BUILD_UI)
    list(FILTER TESTS EXCLUDE REGEX "test_ui")
  endif()
  add_executable(view_tests ${TESTS})
  target_link_libraries(view_tests PRIVATE view_render)
  target_compile_definitions(view_tests PRIVATE VIEW_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
  add_test(NAME view_tests COMMAND view_tests)
  add_executable(view_fuzz tests/fuzz.cpp)               # damaged input for every reader
  target_link_libraries(view_fuzz PRIVATE view_render)
  add_test(NAME fuzz COMMAND view_fuzz 2)
  find_package(Python3 COMPONENTS Interpreter)
  if(Python3_Interpreter_FOUND)
    add_test(NAME sources COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../tools/check_sources.py")
    add_test(NAME contract COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../tools/gen_contract.py" --check)
    add_test(NAME dialogs COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../tools/build_dialogs.py" --check)
    add_test(NAME test_methods COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../tools/gen_test_methods.py" --check)
    if(VIEW_BUILD_CLI)
      add_test(NAME cli COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli.py" "$<TARGET_FILE:viewctl>")
    endif()
  endif()
endif()

if(VIEW_BUILD_UI OR VIEW_BUILD_PLUGIN)
  set(IMGUI "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/imgui")
  file(GLOB UI CONFIGURE_DEPENDS src/ui/*.cpp)
  add_library(view_ui STATIC ${UI} "${IMGUI}/imgui.cpp" "${IMGUI}/imgui_draw.cpp"
              "${IMGUI}/imgui_tables.cpp" "${IMGUI}/imgui_widgets.cpp")
  target_include_directories(view_ui PRIVATE "${IMGUI}")
  target_compile_definitions(view_ui PRIVATE IMGUI_DISABLE_OBSOLETE_FUNCTIONS
    IMGUI_DISABLE_WIN32_DEFAULT_IME_FUNCTIONS IMGUI_DISABLE_WIN32_DEFAULT_CLIPBOARD_FUNCTIONS
    IMGUI_DISABLE_DEFAULT_SHELL_FUNCTIONS)
  target_link_libraries(view_ui PUBLIC view_render PRIVATE view_skia)
  if(VIEW_BUILD_TESTS)
    target_link_libraries(view_tests PRIVATE view_ui)
    add_executable(view_bench tests/bench.cpp)           # times; run by hand
    target_link_libraries(view_bench PRIVATE view_ui)
  endif()
  if(VIEW_BUILD_CLI)                                     # exec operations input and snapshot
    target_link_libraries(viewctl PRIVATE view_ui)
    target_compile_definitions(viewctl PRIVATE VIEW_HAS_UI=1)
  endif()
endif()

if(WIN32)                                                 # Skia's Unicode data, embedded in each program
  file(TO_CMAKE_PATH "${VIEW_ICU_DATA}" VIEW_ICU_DATA)
  configure_file(cmake/icu.rc.in "${GENERATED}/icu.rc" @ONLY)
  enable_language(RC)
  foreach(program IN ITEMS viewctl view_tests view_fuzz view_bench)
    if(TARGET ${program})
      target_sources(${program} PRIVATE "${GENERATED}/icu.rc")
    endif()
  endforeach()
endif()

if(VIEW_BUILD_PLUGIN)
  set(SDK "${CMAKE_CURRENT_SOURCE_DIR}/../4D-Plugin-SDK/4D Plugin API")
  set(PLUGINS "${CMAKE_CURRENT_SOURCE_DIR}/View-test/Plugins")
  set(PLUGIN_RESOURCES manifest.json constants.xlf)
  file(GLOB PLUGIN CONFIGURE_DEPENDS src/plugin/*.cpp)
  if(APPLE)
    enable_language(OBJCXX)
    file(GLOB PLUGIN_MM CONFIGURE_DEPENDS src/plugin/*.mm)
  endif()
  # The SDK is third-party C, compiled as C++; its warnings are not ours.
  set_source_files_properties("${SDK}/4DPluginAPI.c" PROPERTIES LANGUAGE CXX COMPILE_OPTIONS "-w")
  if(APPLE)
    add_library(View MODULE ${PLUGIN} ${PLUGIN_MM} "${SDK}/4DPluginAPI.c" src/cli/Files.cpp ${PLUGIN_RESOURCES})
    set_target_properties(View PROPERTIES BUNDLE TRUE BUNDLE_EXTENSION bundle
      MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in"
      MACOSX_BUNDLE_GUI_IDENTIFIER com.4d.view MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
      MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
      LIBRARY_OUTPUT_DIRECTORY "${PLUGINS}" LIBRARY_OUTPUT_DIRECTORY_DEBUG "${PLUGINS}" LIBRARY_OUTPUT_DIRECTORY_RELEASE "${PLUGINS}")
    set_source_files_properties(${PLUGIN_RESOURCES} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    target_link_libraries(View PRIVATE "-framework AppKit" "-framework PDFKit" "-framework ApplicationServices")
    target_link_options(View PRIVATE -Wl,-dead_strip -Wl,-exported_symbol,_FourDPackex)
    set(COMPONENTS "$<TARGET_BUNDLE_CONTENT_DIR:View>/Resources/Internal Components")
    set(CLOSURE "$<TARGET_FILE:View>")
  else()
    set(contents "${PLUGINS}/View/Contents")              # where the pipeline looks; it packs View.bundle
    add_library(View SHARED ${PLUGIN} "${SDK}/4DPluginAPI.c" src/cli/Files.cpp "${GENERATED}/icu.rc")
    set_target_properties(View PROPERTIES PREFIX "" SUFFIX ".4DX"
      RUNTIME_OUTPUT_DIRECTORY "${contents}/Windows64" RUNTIME_OUTPUT_DIRECTORY_DEBUG "${contents}/Windows64"
      RUNTIME_OUTPUT_DIRECTORY_RELEASE "${contents}/Windows64")
    # A response file: the Visual Studio generator turns a literal /MAP into settings that ClangCL drops.
    file(TO_NATIVE_PATH "${CMAKE_BINARY_DIR}/View.map" map)
    file(WRITE "${CMAKE_BINARY_DIR}/linkmap.rsp" "/MAP:\"${map}\"\n")
    target_link_options(View PRIVATE "/DEF:${SDK}/4DPluginAPI.def" /OPT:REF /OPT:ICF "@${CMAKE_BINARY_DIR}/linkmap.rsp")
    target_link_libraries(View PRIVATE user32 gdi32 advapi32 comdlg32 imm32)
    add_custom_command(TARGET View POST_BUILD
      COMMAND ${CMAKE_COMMAND} "-DCANDIDATES=${contents}/Windows64/View.map;$<TARGET_FILE_DIR:View>/View.map"
              "-DDESTINATION=${CMAKE_BINARY_DIR}/View.map" -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CollectMap.cmake"
      COMMAND ${CMAKE_COMMAND} -E make_directory "${contents}/Resources"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/manifest.json"
              "${CMAKE_CURRENT_SOURCE_DIR}/constants.xlf" "${contents}/Resources")
    set(COMPONENTS "${contents}/Resources/Internal Components")
    set(CLOSURE "${CMAKE_BINARY_DIR}/View.map" --search "${CMAKE_BINARY_DIR}")
  endif()
  target_include_directories(View PRIVATE "${SDK}")
  target_link_libraries(View PRIVATE view_ui)
  # The form that the plugin opens for Go to Full Page.
  add_custom_target(View_components ALL COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/Internal Components" "${COMPONENTS}")
  add_dependencies(View_components View)

  find_package(Python3 COMPONENTS Interpreter)
  if(VIEW_BUILD_TESTS AND Python3_Interpreter_FOUND)     # third-party code in the binary has a notice
    add_test(NAME link_closure COMMAND "${Python3_EXECUTABLE}"
             "${CMAKE_CURRENT_SOURCE_DIR}/../tools/check_link_closure.py" ${CLOSURE})
  endif()
endif()
