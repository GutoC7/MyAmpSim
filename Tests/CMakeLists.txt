juce_add_console_app(MyAmpSimTests PRODUCT_NAME "MyAmpSimTests")

juce_generate_juce_header(MyAmpSimTests)

target_sources(MyAmpSimTests PRIVATE
    MyAmpSimTests.cpp
    ../Source/PluginProcessor.cpp
    ../Source/PluginState.cpp
    ../Source/PluginParameters.cpp
    ../Source/PluginEditor.cpp
    ../Source/UndoHistory.cpp
    ../Source/Remote/RemoteControl.cpp
    ../Source/Remote/RemoteServer.cpp)

target_compile_definitions(MyAmpSimTests PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0)

target_link_libraries(MyAmpSimTests PRIVATE
    juce::juce_audio_utils
    juce::juce_gui_basics
    juce::juce_dsp
    juce::juce_cryptography
    juce::juce_recommended_config_flags
    MyAmpSimBinaryData
    MyAmpSimRemoteData)

# The tests keep whole processors on the stack, and Windows only gives a program 1 MB unless told otherwise.
# Linux and macOS give 8 MB.
if(MSVC)
    target_link_options(MyAmpSimTests PRIVATE /STACK:8388608)
endif()

add_test(NAME MyAmpSimTests COMMAND MyAmpSimTests)
