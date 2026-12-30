cmake_minimum_required(VERSION 3.22)
project(AzAMachineDisc VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Runtime estático en Windows: el .vst3 no depende del redistribuible de Visual C++
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(AZA_BUILD_TESTS "Compilar las pruebas de audio y captura de la interfaz" OFF)
set(JUCE_DIR_LOCAL "" CACHE PATH "Carpeta con JUCE ya descargado (opcional)")

if(JUCE_DIR_LOCAL)
    add_subdirectory("${JUCE_DIR_LOCAL}" juce)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        9.0.7
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(AzAMachineDisc
    PRODUCT_NAME              "AzA-MACHINE DISC"
    COMPANY_NAME              "AzA Audio"
    BUNDLE_ID                 com.azaaudio.machinedisc
    PLUGIN_MANUFACTURER_CODE  AzAu
    PLUGIN_CODE               AzMd
    FORMATS                   VST3 Standalone
    VST3_CATEGORIES           Fx Tools
    IS_SYNTH                  FALSE
    NEEDS_MIDI_INPUT          TRUE
    NEEDS_MIDI_OUTPUT         FALSE
    IS_MIDI_EFFECT            FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD   FALSE)

juce_add_binary_data(AzAAssets SOURCES
    Assets/Michroma-Regular.ttf
    Assets/LiberationSansNarrow-Bold.ttf)
set_target_properties(AzAAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources(AzAMachineDisc PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(AzAMachineDisc PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(AzAMachineDisc
    PRIVATE
        AzAAssets
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(AZA_BUILD_TESTS)
    juce_add_console_app(AzATests)
    target_sources(AzATests PRIVATE Tests/Tests.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_compile_definitions(AzATests PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="AzA-MACHINE DISC")
    target_link_libraries(AzATests PRIVATE AzAAssets juce::juce_audio_utils
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()
