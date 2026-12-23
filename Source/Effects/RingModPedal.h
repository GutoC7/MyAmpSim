#pragma once
#include <JuceHeader.h>
#include <atomic>
#include <cmath>
#include "../DSP/ParameterSmoother.h"
#include "AudioEffect.h"

// --- RING MODULATOR ---
class RingModPedal : public AudioEffect
{
public:
    RingModPedal(std::atomic<float>* freqParam, std::atomic<float>* mixParam)
        : freq(freqParam), mix(mixParam) {
    }

    void prepare(double sampleRate, int) override
    {
        currentSampleRate = sampleRate;
        phase = 0.0f;
        smoothFreq.reset(sampleRate, 0.02);
        smoothFreq.setCurrentAndTarget(freq->load());
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isOff()) return;

        constexpr float twoPi = juce::MathConstants<float>::twoPi;
        smoothFreq.setTargetValue(freq->load());
        const float currentMix = mix->load();

        auto* const* data = buffer.getArrayOfWritePointers();
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const float mod = std::sin(phase);
            for (int channel = 0; channel < numChannels; ++channel) {
                auto& sample = data[channel][i];
                sample = (sample * (1.0f - currentMix)) + (sample * mod * currentMix);
            }

            phase += twoPi * smoothFreq.getNextValue() / (float)currentSampleRate;
            if (phase >= twoPi) phase -= twoPi;
        }
    }

private:
    std::atomic<float>* freq, * mix;
    float phase = 0.0f;
    ParameterSmoother smoothFreq;
    double currentSampleRate = 48000.0;
};
