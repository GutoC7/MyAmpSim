cmake_minimum_required(VERSION 3.22)

# The oldest macOS the Mac version runs on. Without this it only runs on the version it was built on, or newer.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Oldest supported macOS")

project(MyAmpSim VERSION 1.0.0)

add_subdirectory(JUCE)

# --- AUTO-DETECT AND EMBED FACTORY IMPULSE RESPONSES ---
# Use the absolute path to guarantee CMake looks in the correct folder
file(GLOB IR_WAV_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Assets/*.wav")

if(IR_WAV_FILES)
    juce_add_binary_data(MyAmpSimBinaryData
        HEADER_NAME "BinaryData.h"
        NAMESPACE BinaryData
        SOURCES ${IR_WAV_FILES}
    )
else()
    # Throw a clear error if the folder is empty or missing
    message(FATAL_ERROR "CRITICAL: No .wav files were found in ${CMAKE_CURRENT_SOURCE_DIR}/Assets/")
endif()

# The page that the phone remote shows
juce_add_binary_data(MyAmpSimRemoteData
    HEADER_NAME "RemoteData.h"
    NAMESPACE RemoteData
    SOURCES
        Source/Remote/Web/index.html
        Source/Remote/Web/app.js
        Source/Remote/Web/style.css
)

juce_add_plugin(MyAmpSim
    COMPANY_NAME "GutoC7 DSP"
    BUNDLE_ID "com.gutoc7.myampsim"
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "My Amp Sim needs the audio input to hear your guitar."
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD TRUE
    PLUGIN_MANUFACTURER_CODE "GTC7"
    PLUGIN_CODE "Amps"
    FORMATS VST3 Standalone
    PRODUCT_NAME "My Amp Sim"
    ICON_BIG "Resources/icon.png"
    # macOS shows this when the phone remote is turned on
    PLIST_TO_MERGE "<plist><dict><key>NSLocalNetworkUsageDescription</key><string>Lets your phone or tablet control My Amp Sim.</string></dict></plist>"
)

# link C++ files
target_sources(MyAmpSim PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginState.cpp
    Source/PluginParameters.cpp
    Source/PluginEditor.cpp
    Source/UndoHistory.cpp
    Source/Remote/RemoteControl.cpp
    Source/Remote/RemoteServer.cpp)

# There is no VST2 version to stay compatible with. Without this, JUCE refuses to compile the VST3
target_compile_definitions(MyAmpSim PUBLIC JUCE_VST3_CAN_REPLACE_VST2=0)

# The plugin never goes on the internet, so leave out JUCE's web browser and download code
target_compile_definitions(MyAmpSim PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)

# link the required JUCE modules
target_link_libraries(MyAmpSim PRIVATE
    juce::juce_audio_utils
    juce::juce_gui_basics
    juce::juce_dsp 
    juce::juce_cryptography
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
    MyAmpSimBinaryData
    MyAmpSimRemoteData)

juce_generate_juce_header(MyAmpSim)

# --- HEADLESS TESTS (off by default) ---
# Configure with -DMYAMPSIM_BUILD_TESTS=ON, build MyAmpSimTests, then run ctest
option(MYAMPSIM_BUILD_TESTS "Build the headless audio engine tests" OFF)
if(MYAMPSIM_BUILD_TESTS)
    enable_testing()
    add_subdirectory(Tests)
endif()
