cmake_minimum_required(VERSION 3.22)

project(Mastermind VERSION 1.0.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Windows: runtime de C++ estático, así el plugin no necesita instalar
# "Visual C++ Redistributable" en el PC del usuario.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "" FORCE)
endif()

# ---------------------------------------------------------------------------
# JUCE: usa una copia local si existe (carpeta ./JUCE), si no la descarga.
# ---------------------------------------------------------------------------
set(MASTERMIND_JUCE_DIR "" CACHE PATH "Optional: path to a JUCE checkout to use instead")
if(MASTERMIND_JUCE_DIR)
    # p. ej. JUCE 7 para compilar con MinGW (JUCE 8 necesita cabeceras Direct2D que MinGW no trae)
    add_subdirectory(${MASTERMIND_JUCE_DIR} JUCE)
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.4
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# Al compilar para Windows desde Linux (MinGW) no se puede ejecutar la
# herramienta que genera moduleinfo.json; es opcional para VST3.
if(MINGW)
    set(MASTERMIND_VST3_MANIFEST FALSE)
else()
    set(MASTERMIND_VST3_MANIFEST TRUE)
endif()

juce_add_plugin(Mastermind
    COMPANY_NAME               "Nazari Software"
    COMPANY_WEBSITE            ""
    COMPANY_COPYRIGHT          "Copyright (c) 2026 Nazari Software"
    BUNDLE_ID                  com.nazarisoftware.mastermind
    PLUGIN_MANUFACTURER_CODE   Nzri
    PLUGIN_CODE                Mmd1
    PRODUCT_NAME               "Mastermind"
    DESCRIPTION                "Mix bus processor by Nazari Software"
    FORMATS                    VST3
    IS_SYNTH                   FALSE
    NEEDS_MIDI_INPUT           FALSE
    NEEDS_MIDI_OUTPUT          FALSE
    IS_MIDI_EFFECT             FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES            Fx Mastering Dynamics
    VST3_AUTO_MANIFEST         ${MASTERMIND_VST3_MANIFEST}
    COPY_PLUGIN_AFTER_BUILD    FALSE)

juce_add_binary_data(MastermindData SOURCES
    Resources/logo.png
    Resources/title_mastermind.png
    Resources/title_nazari.png)

target_sources(Mastermind PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(Mastermind PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Mastermind
    PRIVATE
        MastermindData
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# MinGW (compilación cruzada desde Linux): enlaza el runtime de forma estática
# para que el .vst3 no dependa de DLLs de MinGW en el PC del usuario.
if(MINGW)
    # Las cabeceras de JUCE usan memset/strlen sin incluir <cstring> en MinGW
    target_compile_options(Mastermind PRIVATE -include cstring)
    target_link_options(Mastermind_VST3 PRIVATE -static -static-libgcc -static-libstdc++)
endif()

# Prueba offline (opcional): cmake -DMASTERMIND_BUILD_TESTS=ON
option(MASTERMIND_BUILD_TESTS "Build offline test program" OFF)
if(MASTERMIND_BUILD_TESTS)
    juce_add_console_app(MastermindTest PRODUCT_NAME "MastermindTest")
    target_sources(MastermindTest PRIVATE Tests/MastermindTest.cpp)
    target_compile_definitions(MastermindTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(MastermindTest PRIVATE Mastermind juce::juce_gui_extra)
endif()
