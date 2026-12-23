#pragma once
#include <JuceHeader.h>
#include <cmath>
#include <atomic>
#include "AudioEffect.h"

// --- PEDAL 19: BITCRUSHER (Retro Hardware Sim) ---
class BitcrusherPedal : public AudioEffect
{
public:
    BitcrusherPedal(std::atomic<float>* bitsParam, std::atomic<float>* rateParam)
        : bitDepth(bitsParam), downsampleFactor(rateParam) {
    }

    void prepare(double sampleRate, int samplesPerBlock) override
    {
        for (int channel = 0; channel < 2; ++channel) {
            sampleCounter[channel] = maxDownsample; // Grab a fresh sample straight away
            heldSample[channel] = 0.0f;
        }
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isBypassed && isBypassed->load() > 0.5f) return;

        float bits = bitDepth->load();
        int downsample = static_cast<int>(downsampleFactor->load());

        // Calculate the number of discrete steps available at this bit-depth
        float steps = std::pow(2.0f, bits);

        for (int channel = 0; channel < juce::jmin(2, buffer.getNumChannels()); ++channel)
        {
            auto* data = buffer.getWritePointer(channel);

            // Keep local tracking per channel for the sample-hold effect
            int localCounter = sampleCounter[channel];
            float localHeld = heldSample[channel];

            for (int i = 0; i < buffer.getNumSamples(); ++i)
            {
                if (localCounter >= downsample) {
                    // 1. Quantize the amplitude (Bit Reduction)
                    float sample = data[i];
                    localHeld = std::round(sample * steps) / steps;
                    localCounter = 0;
                }
                localCounter++;

                // 2. Output the held sample (Sample Rate Reduction / Aliasing)
                data[i] = localHeld;
            }

            // Every channel has its own state, so save it for every channel
            sampleCounter[channel] = localCounter;
            heldSample[channel] = localHeld;
        }
    }
    juce::String getName() const override { return "Bitcrush"; }

private:
    std::atomic<float>* bitDepth, * downsampleFactor;
    static constexpr int maxDownsample = 50; // Matches the top of the bc_down range
    int sampleCounter[2] = { maxDownsample, maxDownsample };
    float heldSample[2] = { 0.0f, 0.0f };
};
