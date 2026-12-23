#pragma once
#include <JuceHeader.h>
#include <cmath>
#include <atomic>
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
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isBypassed && isBypassed->load() > 0.5f) return;

        float currentFreq = freq->load();
        float currentMix = mix->load();
        float phaseIncrement = juce::MathConstants<float>::twoPi * currentFreq / currentSampleRate;

        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
        {
            auto* data = buffer.getWritePointer(channel);
            float localPhase = phase;

            for (int i = 0; i < buffer.getNumSamples(); ++i)
            {
                float inSample = data[i];
                float mod = std::sin(localPhase);
                float ringSample = inSample * mod;

                data[i] = (inSample * (1.0f - currentMix)) + (ringSample * currentMix);

                localPhase += phaseIncrement;
                if (localPhase >= juce::MathConstants<float>::twoPi)
                    localPhase -= juce::MathConstants<float>::twoPi;
            }

            if (channel == buffer.getNumChannels() - 1) phase = localPhase;
        }
    }
    juce::String getName() const override { return "RingMod"; }

private:
    std::atomic<float>* freq, * mix;
    float phase = 0.0f;
    double currentSampleRate = 48000.0;
};
