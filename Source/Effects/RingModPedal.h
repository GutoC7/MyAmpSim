#pragma once
#include <JuceHeader.h>
#include <cmath>
#include <atomic>
#include "../DSP/ParameterSmoother.h"
#include "AudioEffect.h"

// --- PEDAL 20: RING MODULATOR ---
class RingModPedal : public AudioEffect
{
public:
    RingModPedal(std::atomic<float>* freqParam, std::atomic<float>* mixParam)
        : freq(freqParam), mix(mixParam) {
    }

    void prepare(double sampleRate, int samplesPerBlock) override {
        currentSampleRate = sampleRate;
        phase = 0.0f;
        smoothFreq.reset(sampleRate, 0.02);
        smoothFreq.setCurrentAndTarget(freq->load());
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isBypassed && isBypassed->load() > 0.5f) return;

        smoothFreq.setTargetValue(freq->load());
        float currentMix = mix->load();

        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const float mod = std::sin(phase);

            for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
            {
                auto& sample = buffer.getWritePointer(channel)[i];
                sample = (sample * (1.0f - currentMix)) + (sample * mod * currentMix);
            }

            phase += juce::MathConstants<float>::twoPi * smoothFreq.getNextValue() / (float)currentSampleRate;
            if (phase >= juce::MathConstants<float>::twoPi)
                phase -= juce::MathConstants<float>::twoPi;
        }
    }
    juce::String getName() const override { return "RingMod"; }

private:
    std::atomic<float>* freq, * mix;
    float phase = 0.0f;
    ParameterSmoother smoothFreq;
    double currentSampleRate = 48000.0;
};
