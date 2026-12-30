cmake_minimum_required (VERSION 3.22)

project (V76ChannelStrip VERSION 1.0.0 LANGUAGES C CXX)

set (CMAKE_CXX_STANDARD 17)
set (CMAKE_CXX_STANDARD_REQUIRED ON)
set (CMAKE_POSITION_INDEPENDENT_CODE ON)
if (APPLE)
    set (CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
endif()
if (MSVC)
    # static runtime: the plug-in runs on machines without the VC++ redistributable
    set (CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

option (V76_BUILD_TESTS     "Build the DSP measurement suite (no JUCE needed)" ON)
option (V76_BUILD_SNAPSHOT  "Build the GUI snapshot tool (development)" OFF)
option (V76_BUILD_STANDALONE "Also build a standalone application" OFF)
option (V76_BUILD_HOSTTEST  "Build the VST3 host test tool (development)" OFF)
set (V76_JUCE_PATH "" CACHE PATH "Optional path to a local JUCE checkout (otherwise JUCE 8.0.9 is downloaded)")

# ------------------------------------------------------------------ JUCE
if (V76_JUCE_PATH)
    add_subdirectory ("${V76_JUCE_PATH}" JUCE)
else()
    include (FetchContent)
    FetchContent_Declare (JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.9
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable (JUCE)
endif()

# ------------------------------------------------------------------ assets
juce_add_binary_data (V76Assets
    HEADER_NAME BinaryData.h
    NAMESPACE BinaryData
    SOURCES
        Resources/fonts/Anton-Regular.ttf
        Resources/fonts/FiraSans-SemiBold.ttf
        Resources/fonts/FiraSans-Bold.ttf
        Resources/fonts/FiraSans-Medium.ttf)

# ------------------------------------------------------------------ plug-in
set (V76_FORMATS VST3)
if (APPLE)
    list (APPEND V76_FORMATS AU)
endif()
if (V76_BUILD_STANDALONE)
    list (APPEND V76_FORMATS Standalone)
endif()

juce_add_plugin (V76ChannelStrip
    COMPANY_NAME "V76 Audio"
    COMPANY_WEBSITE "https://example.invalid"
    PRODUCT_NAME "V76 Vintage Channel Strip"
    BUNDLE_ID com.v76audio.vintagechannelstrip
    PLUGIN_MANUFACTURER_CODE V76a
    PLUGIN_CODE V76c
    FORMATS ${V76_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Dynamics EQ
    AU_MAIN_TYPE kAudioUnitType_Effect
    DESCRIPTION "Tube preamp + FET limiter channel strip (analog-modelled)")

set (V76_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Parameters.cpp
    Source/Presets.cpp
    Source/gui/V76LookAndFeel.cpp
    Source/gui/V76Components.cpp)

target_sources (V76ChannelStrip PRIVATE ${V76_SOURCES})
target_include_directories (V76ChannelStrip PRIVATE Source)

target_compile_definitions (V76ChannelStrip PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0)

target_link_libraries (V76ChannelStrip
    PRIVATE
        V76Assets
        juce::juce_audio_processors
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if (V76_BUILD_STANDALONE)
    target_link_libraries (V76ChannelStrip PRIVATE juce::juce_audio_utils)
endif()

# ------------------------------------------------------------------ DSP measurement suite
if (V76_BUILD_TESTS)
    add_executable (V76DspTests tests/DspTests.cpp)
    target_include_directories (V76DspTests PRIVATE Source)
    if (MSVC)
        target_compile_options (V76DspTests PRIVATE /O2 /fp:precise)
    else()
        target_compile_options (V76DspTests PRIVATE -O3)
    endif()
endif()

# ------------------------------------------------------------------ GUI snapshot tool (development only)
if (V76_BUILD_SNAPSHOT)
    juce_add_console_app (V76Snapshot PRODUCT_NAME "V76 Snapshot")
    target_sources (V76Snapshot PRIVATE tools/EditorSnapshot.cpp ${V76_SOURCES})
    target_include_directories (V76Snapshot PRIVATE Source)
    target_compile_definitions (V76Snapshot PRIVATE
        JucePlugin_Name="V76 Vintage Channel Strip"
        JucePlugin_VersionString="1.0.0"
        JUCE_STANDALONE_APPLICATION=1
        JUCE_MODAL_LOOPS_PERMITTED=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)
    target_link_libraries (V76Snapshot PRIVATE V76Assets juce::juce_audio_processors juce::juce_recommended_config_flags)
endif()

# ------------------------------------------------------------------ VST3 host test (development only)
if (V76_BUILD_HOSTTEST)
    juce_add_console_app (V76HostTest PRODUCT_NAME "V76 Host Test")
    target_sources (V76HostTest PRIVATE tools/HostTest.cpp)
    target_compile_definitions (V76HostTest PRIVATE
        JUCE_PLUGINHOST_VST3=1
        JUCE_MODAL_LOOPS_PERMITTED=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)
    target_link_libraries (V76HostTest PRIVATE juce::juce_audio_processors juce::juce_recommended_config_flags)
endif()
