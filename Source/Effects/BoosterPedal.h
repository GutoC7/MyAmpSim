#pragma once
#include <JuceHeader.h>
#include <atomic>
#include "AudioEffect.h"

// --- BOOSTER ---
class BoosterPedal : public AudioEffect
{
public:
    explicit BoosterPedal(std::atomic<float>* gainParam) : gainDb(gainParam) {}

    void prepare(double sampleRate, int samplesPerBlock) override
    {
        gain.setGainDecibels(gainDb->load());
        gain.setRampDurationSeconds(0.02); // Glide to a new value instead of jumping, which clicks
        gain.prepare(stereoSpec(sampleRate, samplesPerBlock));
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isOff()) return;

        gain.setGainDecibels(gainDb->load());
        processInPlace(gain, buffer);
    }

private:
    juce::dsp::Gain<float> gain;
    std::atomic<float>* gainDb;
};
