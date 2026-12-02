cmake_minimum_required(VERSION 3.22)

project(ACNACapture VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if (NOT DEFINED CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
endif()

# Prefer a local JUCE checkout (scripts/bootstrap.ps1). Fall back to FetchContent
# for a clean machine, but pin the version so builds stay reproducible.
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/JUCE/CMakeLists.txt")
    add_subdirectory(external/JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.9
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(ACNACapture
    COMPANY_NAME              "ACNA Audio"
    BUNDLE_ID                 "audio.acna.capture"
    IS_SYNTH                  FALSE
    NEEDS_MIDI_INPUT          FALSE
    NEEDS_MIDI_OUTPUT         FALSE
    IS_MIDI_EFFECT            FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD   FALSE
    PLUGIN_MANUFACTURER_CODE  Acna
    PLUGIN_CODE               AcCa
    FORMATS                   VST3 Standalone
    PRODUCT_NAME              "ACNA CAPTURE"
    DESCRIPTION "Ambient capture instrument and effect"
    PLUGIN_CATEGORY "Instrument"
    VST3_CATEGORIES "Fx;Instrument"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/acna-icon.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Assets/acna-icon.png"
    )

target_sources(ACNACapture PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Parameters.cpp
    Source/DSP/RollingArchive.cpp
    Source/DSP/PhraseDetector.cpp
    Source/DSP/SlicePool.cpp
    Source/DSP/PlaybackEngine.cpp
    Source/DSP/EffectsRack.cpp
    Source/UI/ArchiveView.cpp
    Source/UI/CaptureLookAndFeel.cpp
    Source/UI/DragOutButton.cpp
    Source/UI/SectionPanel.cpp
    Source/UI/TreatmentCell.cpp
    Source/UI/LayerStrip.cpp
)

target_include_directories(ACNACapture PRIVATE Source)

target_compile_definitions(ACNACapture PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:ACNACapture,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:ACNACapture,JUCE_VERSION>"
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(ACNACapture PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)

juce_generate_juce_header(ACNACapture)

# ---------------------------------------------------------------------------
# Core DSP tests (no GUI / no plugin wrapper required)
# ---------------------------------------------------------------------------
juce_add_console_app(ACNACaptureTests PRODUCT_NAME "ACNA CAPTURE Tests")

target_sources(ACNACaptureTests PRIVATE
    Tests/TestMain.cpp
    Tests/RollingArchiveTests.cpp
    Tests/PhraseDetectorTests.cpp
    Tests/SlicePoolTests.cpp
    Source/DSP/RollingArchive.cpp
    Source/DSP/PhraseDetector.cpp
    Source/DSP/SlicePool.cpp
    Source/DSP/PlaybackEngine.cpp
    Tests/PlaybackEngineTests.cpp
)

target_include_directories(ACNACaptureTests PRIVATE Source)

target_compile_definitions(ACNACaptureTests PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_STANDALONE_APPLICATION=1
)

target_link_libraries(ACNACaptureTests PRIVATE
    juce::juce_audio_basics
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

enable_testing()
add_test(NAME ACNACaptureCoreTests COMMAND ACNACaptureTests)

# ---------------------------------------------------------------------------
# End-to-end processor test (headless): input -> capture -> generative output
# ---------------------------------------------------------------------------
juce_add_console_app(ACNACaptureIntegrationTests PRODUCT_NAME "ACNA CAPTURE Integration Tests")

target_sources(ACNACaptureIntegrationTests PRIVATE
    Tests/IntegrationMain.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Parameters.cpp
    Source/DSP/RollingArchive.cpp
    Source/DSP/PhraseDetector.cpp
    Source/DSP/SlicePool.cpp
    Source/DSP/PlaybackEngine.cpp
    Source/DSP/EffectsRack.cpp
    Source/UI/ArchiveView.cpp
    Source/UI/CaptureLookAndFeel.cpp
    Source/UI/DragOutButton.cpp
    Source/UI/SectionPanel.cpp
    Source/UI/TreatmentCell.cpp
    Source/UI/LayerStrip.cpp
)

target_include_directories(ACNACaptureIntegrationTests PRIVATE Source)

target_compile_definitions(ACNACaptureIntegrationTests PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_STANDALONE_APPLICATION=1
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(ACNACaptureIntegrationTests PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

add_test(NAME ACNACaptureIntegrationTests COMMAND ACNACaptureIntegrationTests)

