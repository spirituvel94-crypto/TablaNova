cmake_minimum_required(VERSION 3.22)
project(TablaNova VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)

include(FetchContent)
FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(juce)

juce_add_plugin(TablaNova
    PRODUCT_NAME "Tabla Nova"
    COMPANY_NAME "TablaNova"
    PLUGIN_MANUFACTURER_CODE Tbnv
    PLUGIN_CODE Tnv1
    FORMATS VST3
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    VST3_CATEGORIES Instrument Drum)

target_sources(TablaNova PRIVATE Source/TablaNova.cpp)
target_compile_definitions(TablaNova PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(TablaNova
    PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
