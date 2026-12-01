cmake_minimum_required(VERSION 3.22)
project(NovaTune VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")   # static CRT: no VC++ redistributable needed

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.9
    GIT_SHALLOW    ON)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(NovaTune
    COMPANY_NAME                "NovaTune"
    PLUGIN_MANUFACTURER_CODE    Nvtn
    PLUGIN_CODE                 Nvt1
    FORMATS                     VST3 Standalone
    PRODUCT_NAME                "NovaTune"
    VST3_CATEGORIES             Fx "Pitch Shift"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE)

target_sources(NovaTune PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(NovaTune PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0)

target_link_libraries(NovaTune
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(MSVC)
    target_compile_options(NovaTune PRIVATE /O2)
else()
    target_compile_options(NovaTune PRIVATE -O2)
endif()

# Optional: full-processor offline test (cmake -DNOVATUNE_BUILD_TESTS=ON)
option(NOVATUNE_BUILD_TESTS "Build the offline processor test" OFF)
if(NOVATUNE_BUILD_TESTS)
    juce_add_console_app(NovaTuneProcTest PRODUCT_NAME "NovaTuneProcTest")
    target_sources(NovaTuneProcTest PRIVATE Tests/proc_test.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_compile_definitions(NovaTuneProcTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(NovaTuneProcTest PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags)
endif()
