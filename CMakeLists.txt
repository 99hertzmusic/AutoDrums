cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Build universal macOS binaries")

project(AutoDrums VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum macOS version")
option(AUTODRUMS_BUILD_STANDALONE "Build the internal standalone authoring app" ON)

set(AUTODRUMS_FORMATS VST3)
if(APPLE)
    list(APPEND AUTODRUMS_FORMATS AU)
endif()
if(AUTODRUMS_BUILD_STANDALONE)
    list(APPEND AUTODRUMS_FORMATS Standalone)
endif()

include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.8
)

FetchContent_MakeAvailable(JUCE)

juce_add_binary_data(AutoDrumsAssets
    SOURCES
        Resources/DefaultSamples/kick_909_a.wav
        Resources/DefaultSamples/clap_909_f.wav
        Resources/DefaultSamples/snare_garagey_ds.wav
        Resources/DefaultSamples/open_hat_909_a.wav
        Resources/DefaultSamples/closed_hat_crispy_808_b.wav
        Resources/DefaultSamples/crash_909_long_b.wav
        Resources/DefaultSamples/perc_baker_bongo_c.wav
)

juce_add_plugin(AutoDrums
    COMPANY_NAME "99Hertz"
    BUNDLE_ID "com.99hertz.autodrums"
    PLUGIN_MANUFACTURER_CODE ADrm
    PLUGIN_CODE Adrg
    FORMATS ${AUTODRUMS_FORMATS}
    PRODUCT_NAME "AutoDrums"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
)

juce_generate_juce_header(AutoDrums)

target_sources(AutoDrums
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/PluginEditor.cpp
        Source/PluginEditor.h
        Source/Retro909LookAndFeel.cpp
        Source/Retro909LookAndFeel.h
        Source/DrumEngine.h
)

target_compile_definitions(AutoDrums
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_compile_options(AutoDrums PRIVATE
        -Wno-implicit-int-conversion-on-negation
        -Wno-switch-enum
    )
endif()

target_link_libraries(AutoDrums
    PRIVATE
        AutoDrumsAssets
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
)

juce_add_console_app(AutoDrumsStressTest
    PRODUCT_NAME "AutoDrumsStressTest"
)

juce_generate_juce_header(AutoDrumsStressTest)

target_sources(AutoDrumsStressTest
    PRIVATE
        tools/AutoDrumsStressTest.cpp
        Source/DrumEngine.h
)

target_compile_definitions(AutoDrumsStressTest
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_compile_options(AutoDrumsStressTest PRIVATE
        -Wno-implicit-int-conversion-on-negation
        -Wno-switch-enum
    )
endif()

target_link_libraries(AutoDrumsStressTest
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
)
