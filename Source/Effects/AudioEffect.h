#pragma once
#include <JuceHeader.h>
#include <atomic>

// --- THE INTERFACE ---
class AudioEffect
{
public:
    virtual ~AudioEffect() = default;
    virtual void prepare(double sampleRate, int samplesPerBlock) = 0;
    virtual void process(juce::AudioBuffer<float>& buffer) = 0;
    virtual juce::String getName() const = 0; // Allocates a string: never call this from the audio thread
    virtual int getLatencySamples() const { return 0; }

    std::atomic<float>* isBypassed = nullptr;
};
