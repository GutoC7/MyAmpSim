#pragma once
#include <JuceHeader.h>
#include <array>
#include <atomic>
#include "DSP/PitchTracker.h"
#include "Effects/AudioEffect.h"
#include "Effects/CabinetPedal.h"
#include "Remote/RemoteControl.h"
#include "UndoHistory.h"

// --- THE PROCESSOR (Audio Engine) ---
class MyAmpSimAudioProcessor : public juce::AudioProcessor
{
public:
    PitchTracker tuner;
    std::atomic<float> currentPitchHz{ 0.0f }; // So the GUI can read it
    std::atomic<float> midiPitchHz{ 0.0f };   // Tracks the MIDI keyboard
    std::atomic<float> outputPeak{ 0.0f }; // Tracks the master output volume
    std::atomic<float> inputPeak{ 0.0f }; // Tracks the raw guitar level, before any pedal

    // --- MIDI LEARN SYSTEM ---
    // In learn mode, clicking a knob makes it wait for the next controller you move.
    // Moving the controller first and then clicking the knob works too.
    std::array<std::atomic<juce::RangedAudioParameter*>, 128> ccBindings{}; // Fast lookup array, shared by the UI and audio threads
    std::atomic<bool> isMidiLearnActive{ false }; // Flag controlled by the UI
    std::atomic<juce::RangedAudioParameter*> learnTarget{ nullptr }; // The knob waiting for a controller
    std::atomic<int> lastMovedCC{ -1 }; // Moved in learn mode, but not mapped yet
    std::atomic<int> lastLearnedCC{ -1 }; // Ignored above, so a pedal still settling is not mapped twice

    void setMidiLearnActive(bool active);

    // Called when a knob is clicked in learn mode
    void learnParameter(const juce::String& paramID);

    // Safely binds a physical CC number to an APVTS parameter ID
    void bindCC(int ccNumber, const juce::String& paramID) { assignCC(ccNumber, apvts.getParameter(paramID)); }

    void unbindParameter(const juce::String& paramID);

    void unbindAll();

    // -1 when the parameter has no controller
    int findCC(const juce::RangedAudioParameter* param) const;

    // --- FFT VISUALIZER TUNNEL ---
    enum { fftOrder = 10, fftSize = 1 << fftOrder };

    juce::dsp::FFT forwardFFT{ fftOrder };
    juce::dsp::WindowingFunction<float> window{ fftSize, juce::dsp::WindowingFunction<float>::hann };

    float fifo[fftSize];
    int fifoIndex = 0; // Only used by the audio thread
    std::atomic<bool> nextFFTBlockReady{ false }; // Hands fftData and waveData back and forth between the threads

    float fftData[fftSize * 2]; // 2x size because FFT calculates complex numbers
    float waveData[fftSize]; // copy for the oscilloscope

    // Called by the audio thread
    void sendToVisualizer(const float* samples, int numSamples);

    // --- CABINET ---
    enum class CabinetSource { none, factory, file };

    // Loads the user's own .wav. If the file is gone, its path is still remembered so nothing is lost on the next save.
    void loadCabinetIR(const juce::File& file);

    // Loads a built-in factory IR from RAM using its dynamic index
    void loadBuiltInIR(int index);

    void clearCabinet();

    struct CabinetInfo
    {
        CabinetSource source = CabinetSource::none;
        juce::String name; // Factory file name, or the full path of a custom file
        bool missing = false;
    };

    CabinetInfo getCabinetInfo() const;

    std::atomic<int> cabinetVersion{ 0 }; // Goes up on every change, so the UI knows when to refresh

    static int findFactoryCabinet(const juce::String& fileName);

    // THE CENTRAL DATABASE
    juce::AudioProcessorValueTreeState apvts;
    juce::File presetDirectory;

    // THE PEDALBOARD
    std::vector<std::unique_ptr<AudioEffect>> pedalboard;

    static constexpr int numSlots = 20;
    static constexpr int cabPedalIndex = 7, looperPedalIndex = 17;
    static constexpr int eqPedalIndex = 4; // Position of the EQ in the pedalboard, where the visualizer listens
    std::atomic<int> routingMap[numSlots]; // The pedal ID in each slot. Always holds valid IDs

    // The short names on the rack, by pedal ID
    static const juce::StringArray& getPedalNames();

    // What each pedal shows on its screen, by pedal ID. Shared by the window and the phone remote.
    struct PedalControls
    {
        juce::StringArray knobIDs;
        juce::String menuID; // Empty if it has no menu
    };
    static const std::array<PedalControls, 20>& getPedalControls();

    MyAmpSimAudioProcessor();

    ~MyAmpSimAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;

    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "My Amp Sim"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int index) override {}
    const juce::String getProgramName(int index) override { return {}; }
    void changeProgramName(int index, const juce::String& newName) override {}
    void getStateInformation(juce::MemoryBlock& destData) override;

    void setStateInformation(const void* data, int sizeInBytes) override;

    // Writes the knobs, pedal order, cabinet and MIDI mappings to a preset file
    bool savePreset(const juce::File& presetFile);

    // --- CHANGES WITH UNDO, for the window and the phone remote (UI thread only) ---

    // Returns false, and changes nothing, if the file is not a MyAmpSim preset
    bool loadPreset(const juce::File& presetFile);

    // The pedal order, with one pedal moved to another slot. The pedals in between shift along.
    std::array<int, numSlots> orderWithPedalAt(int pedalID, int toSlot) const;
    void movePedal(int pedalID, int toSlot);

    void resetAllSettings();

    juce::String currentPreset; // The last one loaded or saved in the preset folder, or empty

    // Loads a preset without adding a step to the undo history. Returns false like loadPreset.
    bool loadPresetSilently(const juce::File& presetFile);

    // The cabinet part of a saved session or preset
    std::unique_ptr<juce::XmlElement> createCabinetXml() const;
    void applyCabinet(const juce::XmlElement& xml);

private:
    juce::AudioBuffer<float> guitarInput; // The signal before any pedal, for the envelope mode of the Auto-Wah
    juce::SmoothedValue<float> masterGain;
    juce::SmoothedValue<float> levelBeforeLooper, levelAtEnd; // Only one of them carries the preset level, the other stays at 1

    // The preset level goes before the looper, so a recorded loop keeps its volume while presets change.
    // Pedals after the looper must not hear a different level though, so if one is on, the level goes last.
    bool isPresetLevelBeforeLooper() const;
    void updatePresetLevel(bool jump);

    // Each knob has one controller, so a new one replaces the old. Never allocates: the audio thread uses it too.
    void assignCC(int cc, juce::RangedAudioParameter* param);

    void handleMidi(const juce::MidiMessage& msg);

    std::atomic<float>* masterVolume = apvts.getRawParameterValue("master_vol");
    std::atomic<float>* presetLevel = apvts.getRawParameterValue("preset_level");
    std::atomic<float>* inputMode = apvts.getRawParameterValue("input_mode");

    // --- SAVING AND LOADING (the only place that reads or writes the state XML) ---
    std::unique_ptr<juce::XmlElement> createStateXml();

    bool applyStateXml(juce::XmlElement& xml);

    void applyMidiMap(const juce::XmlElement& xml);

    CabinetPedal& getCabinet() { return static_cast<CabinetPedal&>(*pedalboard[(size_t)cabPedalIndex]); }

    void rememberCabinet(CabinetSource source, const juce::String& name, bool missing);

    juce::CriticalSection cabinetLock; // Never taken by the audio thread
    CabinetInfo cabinetInfo;

    // Loads the pedal order, making sure every pedal ends up in exactly one slot
    void applyRouting(const juce::XmlElement& routing);

    static void setParameterInXml(juce::XmlElement& xml, const juce::String& paramID, float value);

    // BUILDS THE DATABASE
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

public:
    UndoHistory undoHistory{ *this }; // Last, because it needs every knob to exist. Kept here so it survives closing the window
    RemoteControl remoteControl{ *this }; // Uses everything above, so it goes first when the plugin closes
};
