#pragma once
#include <JuceHeader.h>
#include "AudioEffect.h"

// --- CABINET SIMULATOR ---
// (No APVTS parameters since it has no knobs)
class CabinetPedal : public AudioEffect
{
public:
    void prepare(double sampleRate, int samplesPerBlock) override
    {
        convolution.prepare(stereoSpec(sampleRate, samplesPerBlock));
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isOff()) return;
        processInPlace(convolution, buffer);
    }

    // Both loaders trim silence and normalize the IR automatically
    void loadImpulseResponse(const juce::File& file)
    {
        convolution.loadImpulseResponse(file, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::yes, maxImpulseSamples);
    }

    void loadImpulseResponseFromMemory(const void* sourceData, size_t sourceDataSize)
    {
        convolution.loadImpulseResponse(sourceData, sourceDataSize,
            juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::yes, maxImpulseSamples);
    }

    // Back to no cabinet: a single full-level sample passes the audio through unchanged
    void clearImpulseResponse()
    {
        juce::AudioBuffer<float> passthrough(1, 1);
        passthrough.setSample(0, 0, 1.0f);
        convolution.loadImpulseResponse(std::move(passthrough), 48000.0, juce::dsp::Convolution::Stereo::no,
            juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
    }

private:
    // A cabinet IR is well under a second. Reading at most 10 seconds (at 48 kHz) keeps a whole song,
    // picked by mistake, from overloading the audio thread.
    static constexpr size_t maxImpulseSamples = 480000;

    juce::dsp::Convolution convolution;
};
