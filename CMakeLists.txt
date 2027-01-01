cmake_minimum_required(VERSION 3.22)

# project() より前に設定する必要がある
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(UVMS VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(UVMS_BUILD_TESTS "Build DSP tests" ON)
option(UVMS_COPY_PLUGIN_AFTER_BUILD "Install built plugins into the user plugin folders" ON)

# ---------------------------------------------------------------------------
# DSP コア: JUCE に依存しない純粋な C++。物理モデルはすべてここに置く。
# ---------------------------------------------------------------------------
add_library(uvms_dsp STATIC
    src/dsp/BodyResonator.cpp
    src/dsp/StringModel.cpp)
target_include_directories(uvms_dsp PUBLIC src)

# ---------------------------------------------------------------------------
# JUCE
# ---------------------------------------------------------------------------
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# ---------------------------------------------------------------------------
# プラグイン本体 (AU / VST3 / Standalone)
# ---------------------------------------------------------------------------
juce_add_plugin(UVMS
    PRODUCT_NAME "UVMS"
    COMPANY_NAME "uehatsu.info"
    BUNDLE_ID "info.uehatsu.uvms"
    PLUGIN_MANUFACTURER_CODE Ueha
    PLUGIN_CODE Uvms
    FORMATS AU VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD ${UVMS_COPY_PLUGIN_AFTER_BUILD})

target_sources(UVMS PRIVATE
    src/plugin/PluginProcessor.cpp
    src/plugin/StringVoice.cpp)

target_compile_definitions(UVMS PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(UVMS
    PRIVATE
        uvms_dsp
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
# テスト (JUCE 不要)
# ---------------------------------------------------------------------------
if(UVMS_BUILD_TESTS)
    enable_testing()
    foreach(test_name StringModelTest BodyResonatorTest)
        add_executable(${test_name} tests/${test_name}.cpp)
        target_link_libraries(${test_name} PRIVATE uvms_dsp)
        add_test(NAME ${test_name} COMMAND ${test_name})
    endforeach()
endif()
