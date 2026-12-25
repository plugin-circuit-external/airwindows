# Airwindows Consolidated as a WCLAP, see circuit-forge/cmake/circuit-forge.cmake for the two configurations. It needs no submodules.
cmake_minimum_required(VERSION 3.25)
project(airwindows-wclap VERSION 2.12.0 LANGUAGES C CXX ASM)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CIRCUIT_FORGE "${CMAKE_CURRENT_LIST_DIR}/../../circuit-forge" CACHE PATH "circuit-forge checkout")

set(CIRCUIT_FORGE_JUCE_DEFINITIONS
    JucePlugin_Name="Airwindows Consolidated" JucePlugin_Desc="Airwindows Consolidated" JucePlugin_Manufacturer="Airwindows"
    JucePlugin_VersionString="${PROJECT_VERSION}" JucePlugin_IsSynth=0 JucePlugin_WantsMidiInput=0
    JucePlugin_ProducesMidiOutput=0 JucePlugin_IsMidiEffect=0 JucePlugin_EditorRequiresKeyboardFocus=1)
include("${CIRCUIT_FORGE}/cmake/circuit-forge-juce.cmake")

set(ROOT "${CMAKE_CURRENT_LIST_DIR}/..")
set(BUNDLE "${CMAKE_BINARY_DIR}/airwindows.wclap")
include("${ROOT}/cmake/CmakeRC.cmake")

# The original's list of effects: <Name>.cpp has the names, texts and defaults, <Name>Proc.cpp the sound
include("${ROOT}/src/autogen_airwin/CMakeLists.txt")
if(CIRCUIT_FORGE_VARIANT STREQUAL "editor")
    # The page never plays: every effect gets an empty process function instead of its own
    set(EFFECTS ${AIRWIN_SOURCES})
    list(FILTER AIRWIN_SOURCES EXCLUDE REGEX "Proc\\.cpp$")
    list(REMOVE_ITEM EFFECTS ${AIRWIN_SOURCES})
    set(SILENT "")
    foreach(source ${EFFECTS})
        string(REGEX REPLACE "^.*/(.*)Proc\\.cpp$" "\\1" name "${source}")
        string(APPEND SILENT "#include \"autogen_airwin/${name}.h\"\n"
            "void airwinconsolidated::${name}::${name}::processReplacing(float **, float **, VstInt32) {}\n"
            "void airwinconsolidated::${name}::${name}::processDoubleReplacing(double **, double **, VstInt32) {}\n")
    endforeach()
    file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/silent.cpp" CONTENT "${SILENT}" @ONLY)
    file(GLOB DOCS CONFIGURE_DEPENDS "${ROOT}/res/awpdoc/*.txt")
endif()
list(TRANSFORM AIRWIN_SOURCES PREPEND "${ROOT}/")

# Only the page shows the documentation
cmrc_add_resource_library(awdoc_resources WHENCE "${ROOT}" ${DOCS})

add_library(airwin_registry OBJECT "${ROOT}/src/AirwinRegistry.cpp" "${ROOT}/src/airwin_consolidated_base.cpp" ${AIRWIN_SOURCES})
if(CIRCUIT_FORGE_VARIANT STREQUAL "editor")
    target_sources(airwin_registry PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated/silent.cpp")
endif()
target_include_directories(airwin_registry PUBLIC "${ROOT}/src")
target_compile_definitions(airwin_registry PRIVATE _USE_MATH_DEFINES $<$<CONFIG:Release>:NDEBUG=1>)
target_compile_options(airwin_registry PRIVATE ${CIRCUIT_FORGE_COMPILE_OPTIONS} -fwrapv -w
    "SHELL:-include stdlib.h") # they use rand() without it
target_link_libraries(airwin_registry PUBLIC awdoc_resources)
if(NOT CIRCUIT_FORGE_VARIANT STREQUAL "editor")
    # Nearly every effect multiplies its dither with the constant 5.5e-36l. A long double is a double with Apple's and Microsoft's
    # compilers, but has 128 bits here, which are calculated in software
    set(EFFECTS ${AIRWIN_SOURCES})
    list(FILTER EFFECTS INCLUDE REGEX "Proc\\.cpp$")
    set_source_files_properties(${EFFECTS} PROPERTIES COMPILE_OPTIONS "-Xclang;-mlong-double-64")
endif()

add_library(airwindows_processor OBJECT "${ROOT}/src-juce/AWConsolidatedProcessor.cpp")
target_include_directories(airwindows_processor PUBLIC "${ROOT}/src-juce" "${ROOT}/src")
target_compile_definitions(airwindows_processor PUBLIC _USE_MATH_DEFINES=1
    $<$<NOT:$<STREQUAL:${CIRCUIT_FORGE_VARIANT},editor>>:AWCONSOLIDATED_HEADLESS=1>)
target_compile_options(airwindows_processor PRIVATE -w)
target_link_libraries(airwindows_processor PUBLIC circuit_forge_juce)

if(CIRCUIT_FORGE_VARIANT STREQUAL "editor")
    file(GLOB RESOURCES "${ROOT}/res/*.ttf")
    cmrc_add_resource_library(awconsolidated_resources WHENCE "${ROOT}" ${RESOURCES} "${ROOT}/res/clipper.svg")
    add_executable(airwindows_editor editor.cpp "${ROOT}/src-juce/AWConsolidatedEditor.cpp")
    target_compile_definitions(airwindows_editor PRIVATE BUILD_HASH="e4dcdf5") # the original's
    target_compile_options(airwindows_editor PRIVATE -w)
    target_link_libraries(airwindows_editor PRIVATE airwindows_processor airwin_registry awconsolidated_resources)
    circuit_forge_editor(airwindows_editor BUNDLE "${BUNDLE}" PAGE "${CMAKE_CURRENT_LIST_DIR}/index.html")
else()
    add_executable(airwindows_module module.cpp "${CIRCUIT_FORGE}/modules/wclap_juce/plugin.cpp")
    target_link_libraries(airwindows_module PRIVATE airwindows_processor airwin_registry)
    circuit_forge_module(airwindows_module BUNDLE "${BUNDLE}")
    add_custom_command(TARGET airwindows_module POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy "${ROOT}/LICENSE.md" "${BUNDLE}/LICENSE.md" VERBATIM)
endif()
