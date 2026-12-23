#pragma once
#include <JuceHeader.h>
#include <atomic>
#include "../DSP/SimpleOscillator.h"
#include "AudioEffect.h"

// --- TREMOLO ---
class TremoloPedal : public AudioEffect
{
public:
    TremoloPedal(std::atomic<float>* depthParam, std::atomic<float>* rateParam)
        : depth(depthParam), rate(rateParam) {
    }

    void prepare(double sampleRate, int) override
    {
        currentSampleRate = sampleRate;
        lfo.reset();
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isOff()) return;

        const float currentDepth = depth->load();
        const float currentRate = rate->load();

        auto* const* data = buffer.getArrayOfWritePointers();
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const float rawLfo = lfo.process((float)currentSampleRate, currentRate);
            const float gain = 1.0f - (currentDepth * 0.5f * (1.0f + rawLfo));
            for (int channel = 0; channel < numChannels; ++channel) data[channel][i] *= gain;
        }
    }

private:
    SimpleOscillator lfo;
    std::atomic<float>* depth, * rate;
    double currentSampleRate = 48000.0;
};
