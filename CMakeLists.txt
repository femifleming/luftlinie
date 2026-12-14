cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
project(Luftlinie VERSION 1.4.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
option(LL_COPY_AFTER_BUILD "Install the plug-ins into the user plug-in folders after building" OFF)

# JUCE: -DJUCE_DIR=/path/to/JUCE, else ~/faltung/JUCE when present, else fetched (9.0.5)
set(JUCE_DIR "" CACHE PATH "a JUCE checkout (leave empty to fetch JUCE 9.0.5)")
if(NOT JUCE_DIR AND EXISTS "$ENV{HOME}/faltung/JUCE/CMakeLists.txt")
    set(JUCE_DIR "$ENV{HOME}/faltung/JUCE")
endif()
if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} ${CMAKE_BINARY_DIR}/JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.5 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_binary_data(LuftlinieData SOURCES
    Resources/fonts/Inter-Regular.ttf Resources/fonts/Inter-Medium.ttf
    Resources/fonts/IBMPlexMono-Light.ttf Resources/fonts/IBMPlexMono-Regular.ttf Resources/fonts/IBMPlexMono-Medium.ttf
    Resources/data/land.bin.gz Resources/data/airports.tsv.gz Resources/data/runways.tsv.gz)

set(LL_DEFS JUCE_WEB_BROWSER=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
if(APPLE)
    set(LL_FORMATS VST3 AU Standalone)
elseif(WIN32)
    set(LL_FORMATS VST3 Standalone)
    list(APPEND LL_DEFS _USE_MATH_DEFINES NOMINMAX)
    add_compile_options(/utf-8 /bigobj)
else()
    set(LL_FORMATS VST3 LV2 Standalone)
endif()
# the flight data comes over https: on Linux juce::URL needs libcurl
if(UNIX AND NOT APPLE)
    set(LL_CURL TRUE)
else()
    set(LL_CURL FALSE)
    list(APPEND LL_DEFS JUCE_USE_CURL=0)
endif()

set(LL_SOURCES Source/Plugin.cpp Source/Editor.cpp Source/flight/Engine.cpp Source/flight/Geography.cpp)

# Luftlinie: the MIDI instrument (generates notes from the sky; pure MIDI out — no audio path of its own)
# Link-time optimisation, except on Linux, where GCC's LTO link of the big plug-ins runs CI runners out of memory
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(LL_LTO "")
else()
    set(LL_LTO juce::juce_recommended_lto_flags)
endif()

juce_add_plugin(Luftlinie
    VERSION 1.4.0
    COMPANY_NAME "Luftlinie"
    BUNDLE_ID "com.luftlinie.luftlinie"
    PLUGIN_MANUFACTURER_CODE Lftl
    PLUGIN_CODE Lfln
    FORMATS ${LL_FORMATS}
    PRODUCT_NAME "Luftlinie"
    NEEDS_CURL ${LL_CURL}
    LV2URI "https://github.com/femifleming/luftlinie#luftlinie"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon/icon-luftlinie.png"
    DESCRIPTION "MIDI instrument played by live air traffic"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    AU_MAIN_TYPE kAudioUnitType_Generator
    VST3_CATEGORIES Instrument Generator
    COPY_PLUGIN_AFTER_BUILD ${LL_COPY_AFTER_BUILD})
target_sources(Luftlinie PRIVATE ${LL_SOURCES})
target_include_directories(Luftlinie PRIVATE Source)
target_compile_definitions(Luftlinie PUBLIC ${LL_DEFS} LL_LOTSE=0 LL_CONTRAIL=1)
target_link_libraries(Luftlinie PRIVATE LuftlinieData juce::juce_audio_utils juce::juce_audio_devices
    PUBLIC juce::juce_recommended_config_flags ${LL_LTO})

# Luftline MIDI: the same instrument, pure MIDI out — no Contrail voice (LL_CONTRAIL=0), AU Generator
juce_add_plugin(LuftlineMIDI
    VERSION 1.4.0
    COMPANY_NAME "Luftlinie"
    BUNDLE_ID "com.luftlinie.luftliniemidi"
    PLUGIN_MANUFACTURER_CODE Lftl
    PLUGIN_CODE Lfmn
    FORMATS ${LL_FORMATS}
    PRODUCT_NAME "Luftline MIDI"
    NEEDS_CURL ${LL_CURL}
    LV2URI "https://github.com/femifleming/luftlinie#luftline-midi"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon/icon-luftlinie.png"
    DESCRIPTION "MIDI instrument played by live air traffic — pure MIDI out"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    AU_MAIN_TYPE kAudioUnitType_Generator
    VST3_CATEGORIES Instrument Generator
    COPY_PLUGIN_AFTER_BUILD ${LL_COPY_AFTER_BUILD})
target_sources(LuftlineMIDI PRIVATE ${LL_SOURCES})
target_include_directories(LuftlineMIDI PRIVATE Source)
target_compile_definitions(LuftlineMIDI PUBLIC ${LL_DEFS} LL_LOTSE=0 LL_CONTRAIL=0)
target_link_libraries(LuftlineMIDI PRIVATE LuftlinieData juce::juce_audio_utils juce::juce_audio_devices
    PUBLIC juce::juce_recommended_config_flags ${LL_LTO})

# Lotse: the MIDI processor (transforms incoming notes with the sky)
juce_add_plugin(Lotse
    VERSION 1.4.0
    COMPANY_NAME "Luftlinie"
    BUNDLE_ID "com.luftlinie.lotse"
    PLUGIN_MANUFACTURER_CODE Lftl
    PLUGIN_CODE Ltse
    FORMATS ${LL_FORMATS}
    PRODUCT_NAME "Lotse"
    NEEDS_CURL ${LL_CURL}
    LV2URI "https://github.com/femifleming/luftlinie#lotse"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon/icon-lotse.png"
    DESCRIPTION "MIDI processor steered by live air traffic"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT TRUE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    AU_MAIN_TYPE kAudioUnitType_MIDIProcessor
    VST3_CATEGORIES Fx Instrument
    COPY_PLUGIN_AFTER_BUILD ${LL_COPY_AFTER_BUILD})
target_sources(Lotse PRIVATE ${LL_SOURCES})
target_include_directories(Lotse PRIVATE Source)
target_compile_definitions(Lotse PUBLIC ${LL_DEFS} LL_LOTSE=1)
target_link_libraries(Lotse PRIVATE LuftlinieData juce::juce_audio_utils juce::juce_audio_devices
    PUBLIC juce::juce_recommended_config_flags ${LL_LTO})

# ---- tests
enable_testing()
# CoreCheck: geodesy, the Kalman filters, the phase model, the learners, scales, the generator and Lotse (no JUCE)
add_executable(CoreCheck tests/CoreCheck.cpp)
target_include_directories(CoreCheck PRIVATE Source tests)
target_compile_features(CoreCheck PRIVATE cxx_std_20)
if(WIN32)
    target_compile_definitions(CoreCheck PRIVATE _USE_MATH_DEFINES NOMINMAX)
endif()
add_test(NAME CoreCheck COMMAND CoreCheck)

# FlightTest / LotseTest: the whole processor offline: parsers on recorded data, the simulator, every mode and
# transform, note balance, state, screenshots of every page (--shots dir), optional live fetch (--live)
foreach(t Luftlinie LuftlineMIDI Lotse)
    if(t STREQUAL "Lotse")
        set(lotse 1)
        set(contrail 0)
        set(outCh 2)
        set(code 0x4c747365)
    elseif(t STREQUAL "LuftlineMIDI")
        set(lotse 0)
        set(contrail 0)
        set(outCh 0)
        set(code 0x4c666d6e)
    else()
        set(lotse 0)
        set(contrail 1)
        set(outCh 2)
        set(code 0x4c666c6e)
    endif()
    juce_add_console_app(${t}Test PRODUCT_NAME "${t}Test" NEEDS_CURL ${LL_CURL})
    target_sources(${t}Test PRIVATE tests/FlightTest.cpp ${LL_SOURCES})
    target_include_directories(${t}Test PRIVATE Source tests)
    target_compile_definitions(${t}Test PRIVATE ${LL_DEFS} LL_LOTSE=${lotse} JUCE_MODAL_LOOPS_PERMITTED=1
        LL_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/data"
        JucePlugin_Name="${t}" JucePlugin_Build_Standalone=1 JucePlugin_IsSynth=1 JucePlugin_WantsMidiInput=1
        JucePlugin_ProducesMidiOutput=1 JucePlugin_IsMidiEffect=${lotse} LL_CONTRAIL=${contrail} JucePlugin_ManufacturerCode=0x4c66746c
        JucePlugin_PluginCode=${code} JucePlugin_VersionString="1.0.0" JucePlugin_Manufacturer="Luftlinie"
        JucePlugin_Desc="${t}" JucePlugin_VersionCode=0x10000 JucePlugin_MaxNumInputChannels=0 JucePlugin_MaxNumOutputChannels=${outCh})
    target_link_libraries(${t}Test PRIVATE LuftlinieData juce::juce_audio_utils juce::juce_audio_devices juce::juce_recommended_config_flags)
    add_test(NAME ${t}Test COMMAND ${t}Test)
endforeach()

# HostCheck: loads the built plug-ins like a DAW (VST3 everywhere, AU on macOS) and plays them
juce_add_console_app(HostCheck PRODUCT_NAME "HostCheck")
target_sources(HostCheck PRIVATE tests/HostCheck.cpp)
if(APPLE)
    set(LL_HOST_AU 1)
else()
    set(LL_HOST_AU 0)
endif()
target_compile_definitions(HostCheck PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_AU=${LL_HOST_AU} JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(HostCheck PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_recommended_config_flags)
