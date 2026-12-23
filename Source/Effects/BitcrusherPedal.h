#pragma once
#include <JuceHeader.h>
#include <atomic>
#include <cmath>
#include "AudioEffect.h"

// --- BITCRUSHER (Retro Hardware Sim) ---
class BitcrusherPedal : public AudioEffect
{
public:
    BitcrusherPedal(std::atomic<float>* bitsParam, std::atomic<float>* rateParam)
        : bitDepth(bitsParam), downsampleFactor(rateParam) {
    }

    void prepare(double, int) override
    {
        samplesHeld = maxDownsample; // Grab a fresh sample straight away
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isOff()) return;

        const int downsample = static_cast<int>(downsampleFactor->load());
        const float steps = std::pow(2.0f, bitDepth->load()); // The number of volume levels at this bit depth

        auto* const* data = buffer.getArrayOfWritePointers();
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const bool takeNewSample = samplesHeld >= downsample;
            if (takeNewSample) samplesHeld = 0;
            ++samplesHeld;

            for (int channel = 0; channel < numChannels; ++channel) {
                // 1. Round the volume to the nearest step (Bit Reduction)
                if (takeNewSample) heldSample[channel] = std::round(data[channel][i] * steps) / steps;
                // 2. Repeat it until the next one is due (Sample Rate Reduction / Aliasing)
                data[channel][i] = heldSample[channel];
            }
        }
    }

private:
    std::atomic<float>* bitDepth, * downsampleFactor;
    static constexpr int maxDownsample = 50; // Matches the top of the bc_down range
    int samplesHeld = maxDownsample;
    float heldSample[numChannels] = {};
};
