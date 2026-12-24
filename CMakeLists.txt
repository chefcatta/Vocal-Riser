cmake_minimum_required(VERSION 3.22)

# Mac: build universale (Apple Silicon + Intel)
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")

# Windows: runtime C++ incluso nel plugin, cosi chi lo installa non deve
# installare nient'altro (Visual C++ Redistributable)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(VocalRiser VERSION 2.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# Pro Tools (AAX): si attiva solo indicando la cartella dell'AAX SDK di Avid,
# es. cmake -B build -DVR_AAX_SDK_PATH=/percorso/aax-sdk
set(VR_AAX_SDK_PATH "" CACHE PATH "Cartella dell'AAX SDK (opzionale, per Pro Tools)")
set(VR_FORMATS AU VST3)
if(VR_AAX_SDK_PATH)
    juce_set_aax_sdk_path("${VR_AAX_SDK_PATH}")
    list(APPEND VR_FORMATS AAX)
endif()

# Su Mac copia automaticamente AU/VST3 in ~/Library/Audio/Plug-Ins dopo la build
if(APPLE)
    set(VR_COPY_AFTER_BUILD TRUE)
else()
    set(VR_COPY_AFTER_BUILD FALSE)
endif()

juce_add_plugin(VocalRiser
    COMPANY_NAME "Chef Catta"
    BUNDLE_ID "com.chefcatta.chefriser"
    PLUGIN_MANUFACTURER_CODE Vrsr
    PLUGIN_CODE Vrs1
    FORMATS ${VR_FORMATS}
    AAX_CATEGORY AAX_ePlugInCategory_Effect
    PRODUCT_NAME "Chef Riser"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD ${VR_COPY_AFTER_BUILD})

# Font dell'interfaccia (licenza SIL OFL, vedi Resources/fonts)
juce_add_binary_data(ChefRiserFonts
    HEADER_NAME BinaryData.h
    NAMESPACE BinaryData
    SOURCES
        Resources/fonts/BarlowSemiCondensed-Medium.ttf
        Resources/fonts/BarlowSemiCondensed-SemiBold.ttf)
set_target_properties(ChefRiserFonts PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

target_sources(VocalRiser PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(VocalRiser PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(VocalRiser
    PRIVATE
        ChefRiserFonts
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
