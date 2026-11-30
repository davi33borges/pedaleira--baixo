cmake_minimum_required(VERSION 3.22)
if(NOT SONARBASS_VERSION)
    set(SONARBASS_VERSION 1.0.0)
endif()
project(SonarBass VERSION ${SONARBASS_VERSION})
set(CMAKE_CXX_STANDARD 17)

# JUCE: usa uma cópia local (SONARBASS_JUCE_DIR) ou baixa a versão fixa
if(SONARBASS_JUCE_DIR)
    add_subdirectory(${SONARBASS_JUCE_DIR} juce)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(SonarBass
    COMPANY_NAME "Davi Borges"
    BUNDLE_ID "com.rarodoce.sonarbass"
    PLUGIN_MANUFACTURER_CODE Dvbr
    PLUGIN_CODE Snbs
    FORMATS Standalone VST3
    PRODUCT_NAME "SonarBass"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Distortion
    ICON_BIG resources/icon.png)

target_sources(SonarBass PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
# motor de efeitos compartilhado com o app Android
target_include_directories(SonarBass PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../app/src/main/cpp)

target_compile_definitions(SonarBass PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=0)

# ASIO (menor atraso com placas de áudio no Windows) quando o SDK da Steinberg for informado
if(SONARBASS_ASIO_SDK)
    target_compile_definitions(SonarBass PUBLIC JUCE_ASIO=1 JUCE_ASIO_DEBUGGING=1)   # registro em Documentos/SonarBass/registro-audio.txt
    target_include_directories(SonarBass PRIVATE ${SONARBASS_ASIO_SDK}/common)
endif()

target_link_libraries(SonarBass
    PRIVATE juce::juce_audio_utils juce::juce_audio_formats
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# textos em português (UTF-8) no Visual Studio
if(MSVC)
    target_compile_options(SonarBass PRIVATE /utf-8)
endif()
