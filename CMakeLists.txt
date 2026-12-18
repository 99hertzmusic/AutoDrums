cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Build universal macOS binaries")

# must come before project(): after it the cache already holds an empty value and this line did nothing,
# so 2.0-2.2 builds only loaded on the build Mac's macOS (26.5). 8 Dec 2026.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
if(APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version" FORCE)
endif()

project(AutoDrums VERSION 2.2.3 LANGUAGES C CXX)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")   # 8 Dec 2026: self-contained Windows build, no VC++ redist needed

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(AUTODRUMS_BUILD_STANDALONE "Build the internal standalone authoring app" ON)

set(AUTODRUMS_FORMATS VST3)
if(APPLE)
    list(APPEND AUTODRUMS_FORMATS AU)
endif()
if(AUTODRUMS_BUILD_STANDALONE)
    list(APPEND AUTODRUMS_FORMATS Standalone)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.13
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_binary_data(AutoDrumsAssets
    SOURCES
        Resources/DefaultSamples/kick_909_a.wav
        Resources/DefaultSamples/clap_909_f.wav
        Resources/DefaultSamples/snare_garagey_ds.wav
        Resources/DefaultSamples/open_hat_909_a.wav
        Resources/DefaultSamples/closed_hat_crispy_808_b.wav
        Resources/DefaultSamples/crash_909_long_b.wav
        Resources/DefaultSamples/perc_baker_bongo_c.wav
        Resources/DefaultSamples/rim_99hz_standard.wav
        Resources/DefaultSamples/shaker_99hz_mid.wav
        Resources/DefaultSamples/tom_99hz_low.wav
        Resources/DefaultSamples/jungle_kick_short_punch.wav
        Resources/DefaultSamples/jungle_kick_big_beat.wav
        Resources/DefaultSamples/jungle_snare_pitched_crack.wav
        Resources/DefaultSamples/jungle_snare_tight.wav
        Resources/DefaultSamples/jungle_hat_closed_tick.wav
        Resources/DefaultSamples/jungle_hat_open_short.wav
        Resources/DefaultSamples/jungle_ride_tip.wav
        Resources/DefaultSamples/hard_kick_hdv1_1.wav
        Resources/DefaultSamples/hard_clap_hdv1_2.wav
        Resources/DefaultSamples/hard_open_hat_hdv1_1.wav
        Resources/DefaultSamples/hard_donk_plucky_c3.wav
        Resources/Fonts/BarlowCondensed-Bold.ttf
        Resources/Fonts/BarlowCondensed-SemiBold.ttf
        Resources/Fonts/BarlowCondensed-Medium.ttf
        Resources/Fonts/ShareTechMono-Regular.ttf
)
set_target_properties(AutoDrumsAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)
# Learned style rules from Sam's loop library (tools/README_style_rules.md): built in when present.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tools/style_rules.json")
    juce_add_binary_data(AutoDrumsRules HEADER_NAME RulesData.h NAMESPACE RulesData SOURCES tools/style_rules.json)
    set_target_properties(AutoDrumsRules PROPERTIES POSITION_INDEPENDENT_CODE ON)
    set(AUTODRUMS_RULES_LIB AutoDrumsRules)
    set(AUTODRUMS_RULES_DEF AUTODRUMS_HAS_RULES=1)
endif()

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

set(AUTODRUMS_CORE_SOURCES
    Source/Finder/DrumAnalysis.cpp
    Source/Finder/DrumLibrary.cpp
    Source/Styles.cpp
    Source/Licence/Licence.cpp
    Source/Licence/tweetnacl.c)

target_sources(AutoDrums
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/FinderPanel.cpp
        ${AUTODRUMS_CORE_SOURCES}
)

target_compile_definitions(AutoDrums
    PUBLIC
        ${AUTODRUMS_RULES_DEF}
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
        ${AUTODRUMS_RULES_LIB}
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_cryptography
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
)

# Offline tests: DRUM FINDER classifier accuracy + similarity + indexer stress, engine, gates, state, UI snapshots, demo.
option(AUTODRUMS_BUILD_TEST "Build the offline test app" OFF)
if(AUTODRUMS_BUILD_TEST)
    juce_add_console_app(AutoDrumsTest PRODUCT_NAME "AutoDrumsTest")
    juce_generate_juce_header(AutoDrumsTest)
    target_sources(AutoDrumsTest PRIVATE Test/Main.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/FinderPanel.cpp ${AUTODRUMS_CORE_SOURCES})
    target_compile_definitions(AutoDrumsTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1
        ${AUTODRUMS_RULES_DEF} AUTODRUMS_TEST=1 JucePlugin_VersionString="${PROJECT_VERSION}" JucePlugin_Name="AutoDrums" JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Build_Standalone=0)
    target_include_directories(AutoDrumsTest PRIVATE Source)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        target_compile_options(AutoDrumsTest PRIVATE -Wno-implicit-int-conversion-on-negation -Wno-switch-enum)
    endif()
    target_link_libraries(AutoDrumsTest PRIVATE AutoDrumsAssets ${AUTODRUMS_RULES_LIB} juce::juce_audio_utils juce::juce_dsp juce::juce_cryptography juce::juce_recommended_config_flags)

    # 2.2.0 MIDI IN: exported MIDI fed back = the sequencer, block sizes, modes, state, the MIDI key, a UI picture
    juce_add_console_app(AutoDrumsMidiInTest PRODUCT_NAME "AutoDrumsMidiInTest")
    juce_generate_juce_header(AutoDrumsMidiInTest)
    target_sources(AutoDrumsMidiInTest PRIVATE Test/MidiInTest.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/FinderPanel.cpp ${AUTODRUMS_CORE_SOURCES})
    target_compile_definitions(AutoDrumsMidiInTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1
        ${AUTODRUMS_RULES_DEF} AUTODRUMS_TEST=1 JucePlugin_VersionString="${PROJECT_VERSION}" JucePlugin_Name="AutoDrums" JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Build_Standalone=0)
    target_include_directories(AutoDrumsMidiInTest PRIVATE Source)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        target_compile_options(AutoDrumsMidiInTest PRIVATE -Wno-implicit-int-conversion-on-negation -Wno-switch-enum)
    endif()
    target_link_libraries(AutoDrumsMidiInTest PRIVATE AutoDrumsAssets ${AUTODRUMS_RULES_LIB} juce::juce_audio_utils juce::juce_dsp juce::juce_cryptography juce::juce_recommended_config_flags)

    # 2.2.2: UNDO after loading a sample brings the old sound back
    juce_add_console_app(AutoDrumsUndoSampleTest PRODUCT_NAME "AutoDrumsUndoSampleTest")
    juce_generate_juce_header(AutoDrumsUndoSampleTest)
    target_sources(AutoDrumsUndoSampleTest PRIVATE Test/UndoSampleTest.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/FinderPanel.cpp ${AUTODRUMS_CORE_SOURCES})
    target_compile_definitions(AutoDrumsUndoSampleTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1
        ${AUTODRUMS_RULES_DEF} AUTODRUMS_TEST=1 JucePlugin_VersionString="${PROJECT_VERSION}" JucePlugin_Name="AutoDrums" JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Build_Standalone=0)
    target_include_directories(AutoDrumsUndoSampleTest PRIVATE Source)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        target_compile_options(AutoDrumsUndoSampleTest PRIVATE -Wno-implicit-int-conversion-on-negation -Wno-switch-enum)
    endif()
    target_link_libraries(AutoDrumsUndoSampleTest PRIVATE AutoDrumsAssets ${AUTODRUMS_RULES_LIB} juce::juce_audio_utils juce::juce_dsp juce::juce_cryptography juce::juce_recommended_config_flags)

    # 2.2.3: the dragged-out MIDI has exactly the grid velocities
    juce_add_console_app(AutoDrumsVelocityExportTest PRODUCT_NAME "AutoDrumsVelocityExportTest")
    juce_generate_juce_header(AutoDrumsVelocityExportTest)
    target_sources(AutoDrumsVelocityExportTest PRIVATE Test/VelocityExportTest.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/FinderPanel.cpp ${AUTODRUMS_CORE_SOURCES})
    target_compile_definitions(AutoDrumsVelocityExportTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1
        ${AUTODRUMS_RULES_DEF} AUTODRUMS_TEST=1 JucePlugin_VersionString="${PROJECT_VERSION}" JucePlugin_Name="AutoDrums" JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Build_Standalone=0)
    target_include_directories(AutoDrumsVelocityExportTest PRIVATE Source)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        target_compile_options(AutoDrumsVelocityExportTest PRIVATE -Wno-implicit-int-conversion-on-negation -Wno-switch-enum)
    endif()
    target_link_libraries(AutoDrumsVelocityExportTest PRIVATE AutoDrumsAssets ${AUTODRUMS_RULES_LIB} juce::juce_audio_utils juce::juce_dsp juce::juce_cryptography juce::juce_recommended_config_flags)
endif()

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
