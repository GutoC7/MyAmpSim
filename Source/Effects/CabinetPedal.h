#pragma once
#include <JuceHeader.h>
#include "AudioEffect.h"

// --- PEDAL 2: CABINET SIMULATOR ---
// (No APVTS parameters since it has no knobs)
class CabinetPedal : public AudioEffect
{
public:
    CabinetPedal() = default;

    void prepare(double sampleRate, int samplesPerBlock) override
    {
        juce::dsp::ProcessSpec spec{ sampleRate, static_cast<juce::uint32>(samplesPerBlock), 2 };
        convolution.prepare(spec);
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isBypassed && isBypassed->load() > 0.5f) return;

        // Convolution requires wrapping the buffer in an AudioBlock
        juce::dsp::AudioBlock<float> block(buffer);
        juce::dsp::ProcessContextReplacing<float> context(block);

        convolution.process(context);
    }

    // Custom function to load the .wav file from the UI
    void loadImpulseResponse(const juce::File& file)
    {
        // Trims silence and normalizes the IR automatically
        convolution.loadImpulseResponse(file, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::yes, 0);
    }
    
    // Load IR directly from compiled RAM
    void loadImpulseResponseFromMemory(const void* sourceData, size_t sourceDataSize)
    {
        convolution.loadImpulseResponse(sourceData, sourceDataSize,
            juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::yes, 0);
    }

    // Back to no cabinet: a single full-level sample passes the audio through unchanged
    void clearImpulseResponse()
    {
        juce::AudioBuffer<float> passthrough(1, 1);
        passthrough.setSample(0, 0, 1.0f);
        convolution.loadImpulseResponse(std::move(passthrough), 48000.0, juce::dsp::Convolution::Stereo::no,
            juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
    }

    juce::String getName() const override { return "Cab"; }

private:
    juce::dsp::Convolution convolution;
};
