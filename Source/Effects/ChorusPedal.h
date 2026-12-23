#pragma once
#include <JuceHeader.h>
#include <atomic>
#include "../DSP/ParameterSmoother.h"
#include "../DSP/StereoFilter.h"
#include "AudioEffect.h"

// --- CHORUS (Analog BBD Emulation) ---
class ChorusPedal : public AudioEffect
{
public:
    ChorusPedal(std::atomic<float>* rateParam, std::atomic<float>* depthParam, std::atomic<float>* mixParam)
        : rate(rateParam), depth(depthParam), mix(mixParam) {
    }

    void prepare(double sampleRate, int samplesPerBlock) override
    {
        const auto spec = stereoSpec(sampleRate, samplesPerBlock);
        chorus.prepare(spec);
        warmthFilter.prepare(spec);
        dryBuffer.setSize(numChannels, samplesPerBlock); // Allocated here so process() never has to

        // Analog Emulation: Roll off the harsh digital highs on the wet chorus signal
        *warmthFilter.state = juce::dsp::IIR::ArrayCoefficients<float>::makeLowPass(sampleRate, 3000.0f, 0.707f);

        smoothMix.reset(sampleRate, 0.02);
        smoothMix.setCurrentAndTarget(mix->load());
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isOff()) return;

        chorus.setRate(rate->load());
        chorus.setDepth(depth->load());
        chorus.setMix(1.0f); // Only the chorus. The dry signal is added back below, untouched by the warmth filter
        chorus.setCentreDelay(15.0f); // 15ms is the classic Boss CE-2 sweet spot
        chorus.setFeedback(0.0f);

        // (avoidReallocating = true: this only allocates if the host exceeds its own maximum block size)
        dryBuffer.makeCopyOf(buffer, true);

        processInPlace(chorus, buffer);
        processInPlace(warmthFilter, buffer);

        // Mix the warm, dark chorus back in with the pristine dry signal
        smoothMix.setTargetValue(mix->load());
        const auto* const* dry = dryBuffer.getArrayOfReadPointers();
        auto* const* data = buffer.getArrayOfWritePointers();
        for (int i = 0; i < buffer.getNumSamples(); ++i) {
            // The "Mix" knob goes from the pristine dry signal to an equal blend, where a chorus is at its deepest
            const float wetGain = 0.5f * smoothMix.getNextValue();
            for (int channel = 0; channel < numChannels; ++channel)
                data[channel][i] = (dry[channel][i] * (1.0f - wetGain)) + (data[channel][i] * wetGain);
        }
    }

private:
    juce::dsp::Chorus<float> chorus;
    juce::AudioBuffer<float> dryBuffer;
    StereoFilter warmthFilter;
    ParameterSmoother smoothMix;
    std::atomic<float>* rate, * depth, * mix;
};
