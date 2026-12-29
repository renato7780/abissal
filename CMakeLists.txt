cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")

project(Abissal VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
    add_compile_options(/utf-8)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# Use -DJUCE_DIR_LOCAL=/caminho/JUCE para evitar o download.
set(JUCE_DIR_LOCAL "" CACHE PATH "Copia local do JUCE")
if(JUCE_DIR_LOCAL)
    add_subdirectory(${JUCE_DIR_LOCAL} JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 9.0.7
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(Abissal
    COMPANY_NAME "Abissal Audio"
    BUNDLE_ID com.abissalaudio.abissal
    PLUGIN_MANUFACTURER_CODE Abss
    PLUGIN_CODE Abs1
    PRODUCT_NAME "Abissal"
    FORMATS VST3
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Instrument Synth
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(Abissal PRIVATE src/PluginProcessor.cpp src/PluginEditor.cpp)
target_compile_definitions(Abissal PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Abissal
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# Testes: renderizam cada preset e conferem afinacao, nivel e estabilidade.
juce_add_console_app(AbissalTests PRODUCT_NAME "AbissalTests")
target_sources(AbissalTests PRIVATE tests/Tests.cpp src/PluginProcessor.cpp src/PluginEditor.cpp)
target_include_directories(AbissalTests PRIVATE src)
target_compile_definitions(AbissalTests PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="Abissal")
target_link_libraries(AbissalTests PRIVATE
    juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
