cmake_minimum_required(VERSION 3.22)
project(TapeStop9000 VERSION 1.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(TAPESTOP9000_BUILD_TESTS "Build the offline TapeStop 9000 test executable" ON)
option(TAPESTOP9000_PRIVATE_RELEASES "Use the signed-in GitHub CLI for private Windows releases" OFF)

# ---- Fetch JUCE -----------------------------------------------------------
include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.4
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

# ---- Plugin ---------------------------------------------------------------
juce_add_plugin(TapeStop9000
    PLUGIN_MANUFACTURER_CODE Tspx
    PLUGIN_CODE              Ts90
    FORMATS                  VST3 Standalone
    PRODUCT_NAME             "TapeStop 9000"
    COMPANY_NAME             "BadAssAudio"
    BUNDLE_ID                "com.badassaudio.tapestop9000"
    IS_SYNTH                 FALSE
    NEEDS_MIDI_INPUT         FALSE
    NEEDS_MIDI_OUTPUT        FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD  FALSE
    VST3_CATEGORIES          "Fx"
)

# JUCE 8.0.4 generates the Windows version resource without depending
# on Info.txt. Refresh it on version changes in an existing build tree.
if(WIN32 AND TARGET TapeStop9000_rc_lib)
    get_target_property(juce_generated TapeStop9000 JUCE_GENERATED_SOURCES_DIRECTORY)
    get_target_property(juce_info TapeStop9000 JUCE_INFO_FILE)
    add_custom_command(OUTPUT "${juce_generated}/TapeStop9000_resources.rc"
        APPEND DEPENDS "${juce_info}")
endif()

target_sources(TapeStop9000 PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/DSP/TapeStopEngine.cpp
    Source/DSP/BeatLooper.cpp
    Source/DSP/WowFlutter.cpp
    Source/UI/NeonLookAndFeel.cpp
    Source/UI/CurveEditor.cpp
)

target_include_directories(TapeStop9000 PRIVATE Source)

# Scalable header artwork and artist signature.
juce_add_binary_data(TapeStop9000Assets
    SOURCES
        Source/Assets/tapestop.svg
        Source/Assets/peppy.svg
)
target_link_libraries(TapeStop9000 PRIVATE TapeStop9000Assets)

target_compile_definitions(TapeStop9000 PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    TAPESTOP9000_PRIVATE_RELEASES=$<BOOL:${TAPESTOP9000_PRIVATE_RELEASES}>
    JUCE_REPORT_APP_USAGE=0
)

target_link_libraries(TapeStop9000
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_dsp
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

# ---- Offline tests --------------------------------------------------------
# Keep the engine tests independent of plugin hosts so DSP regressions can be
# caught in a normal CTest run.
if (TAPESTOP9000_BUILD_TESTS)
    include(CTest)
    find_package(Threads REQUIRED)

    juce_add_console_app(TapeStop9000Tests
        PRODUCT_NAME "TapeStop 9000 Tests"
    )

    target_sources(TapeStop9000Tests PRIVATE
        Tests/TapeStopEngineTests.cpp
        Tests/CurveRace.cpp
        Source/DSP/BeatLooper.cpp
        Source/DSP/TapeStopEngine.cpp
        Source/DSP/WowFlutter.cpp
        Source/PluginProcessor.cpp
    )

    target_include_directories(TapeStop9000Tests PRIVATE Source)

    target_compile_definitions(TapeStop9000Tests PRIVATE
        TAPESTOP9000_TESTING=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
    )

    target_link_libraries(TapeStop9000Tests
        PRIVATE
            Threads::Threads
            juce::juce_audio_basics
            juce::juce_audio_processors
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )

    add_test(NAME TapeStop9000Tests COMMAND TapeStop9000Tests)
endif()
