#pragma once
#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <functional>
#include <vector>

class MyAmpSimAudioProcessor;

// UNDO HISTORY
// Remembers what you changed: knobs, switches, pedal order, cabinet and whole presets.
// Knob moves from MIDI or DAW automation are not recorded, or one sweep would fill the history.
// Use it from the UI thread only, except for clearLater().
class UndoHistory : private juce::AudioProcessorParameter::Listener
{
public:
    explicit UndoHistory(MyAmpSimAudioProcessor& p);
    ~UndoHistory() override;

    // Runs a change that is more than one knob, and records everything it did as one step
    void perform(const juce::String& name, const std::function<void()>& change);

    // Both return false when there is nothing to do
    bool undo();
    bool redo();

    // What the next undo or redo is about. Empty when there is none.
    juce::String getUndoName();
    juce::String getRedoName();

    // For when the DAW loads a session, on whichever thread it likes
    void clearLater() { shouldClear.store(true); }

    static constexpr int maxSteps = 100;

private:
    struct Snapshot
    {
        std::vector<float> values;
        std::array<int, 20> order;
        juce::String cabinet; // As XML
        juce::String preset;
        std::array<juce::RangedAudioParameter*, 128> midiMap;
    };

    struct Step
    {
        struct Change { int index; float before, after; };

        juce::String name;
        std::vector<Change> changes;
        Snapshot before, after; // The knobs are in changes, so their values are left out here
        juce::uint32 time = 0;
        bool isGesture = false; // One turn of one knob
    };

    void parameterValueChanged(int, float) override {}
    void parameterGestureChanged(int index, bool isStarting) override;

    Snapshot takeSnapshot() const;
    void add(Step step);
    void apply(const Step& step, bool forwards);
    void clearIfNeeded();

    MyAmpSimAudioProcessor& processor;
    std::vector<Step> steps;
    size_t position = 0; // Steps before this one can be undone, the rest can be redone
    std::vector<float> gestureStart;
    std::atomic<bool> shouldClear{ false };
    bool isBusy = false; // Ignores the changes this class makes itself

    JUCE_DECLARE_NON_COPYABLE(UndoHistory)
};
