cmake_minimum_required(VERSION 3.22)
project(Taikina VERSION 0.5.1)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Static MSVC runtime: no Visual C++ redistributable needed on the user's machine
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(TK_BUILD_TESTS "Build engine test (no JUCE)" OFF)
if(TK_BUILD_TESTS)
    add_executable(engine_test tests/engine_test.cpp)
    target_include_directories(engine_test PRIVATE Source lib/kirjasto/include)
    return()
endif()

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.17-security
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_binary_data(TaikinaFonts SOURCES
    Resources/IBMPlexMono-Regular.ttf
    Resources/IBMPlexMono-Medium.ttf
    Resources/VT323-Regular.ttf)

set(TK_SOURCES Source/PluginProcessor.cpp Source/PluginEditor.cpp)
set(TK_DEFS TK_VERSION="${PROJECT_VERSION}" JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)

juce_add_plugin(Taikina
    COMPANY_NAME "Attic Workshop"
    PRODUCT_NAME "Taikina"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE S2k5
    PLUGIN_CODE Tkn1
    VST3_CATEGORIES Instrument Sampler
    FORMATS VST3 Standalone)

target_sources(Taikina PRIVATE ${TK_SOURCES})
target_include_directories(Taikina PRIVATE Source lib/kirjasto/include)
target_compile_definitions(Taikina PUBLIC ${TK_DEFS})
target_link_libraries(Taikina
    PRIVATE TaikinaFonts juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# kuvakaappaukset ja testit JUCEn kanssa (Linux / CI): UiShot <hakemisto>
option(TK_BUILD_SHOT "Build UI screenshot tool" OFF)
if(TK_BUILD_SHOT)
    juce_add_console_app(UiShot PRODUCT_NAME "UiShot")
    target_sources(UiShot PRIVATE tests/UiShot.cpp ${TK_SOURCES})
    target_include_directories(UiShot PRIVATE Source lib/kirjasto/include)
    target_compile_definitions(UiShot PRIVATE ${TK_DEFS} TK_NO_PLUGIN_ENTRY=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(UiShot PRIVATE TaikinaFonts juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()
