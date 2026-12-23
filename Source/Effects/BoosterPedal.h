#pragma once
#include <JuceHeader.h>
#include <atomic>
#include "AudioEffect.h"

// --- PEDAL 11: BOOSTER ---
class BoosterPedal : public AudioEffect
{
public:
    BoosterPedal(std::atomic<float>* gainParam) : gainDb(gainParam) {}

    void prepare(double sampleRate, int samplesPerBlock) override
    {
        juce::dsp::ProcessSpec spec{ sampleRate, static_cast<juce::uint32>(samplesPerBlock), 2 };
        gain.setGainDecibels(gainDb->load());
        gain.setRampDurationSeconds(0.02); // Glide to a new value instead of jumping, which clicks
        gain.prepare(spec);
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isBypassed && isBypassed->load() > 0.5f) return;

        gain.setGainDecibels(gainDb->load());

        juce::dsp::AudioBlock<float> block(buffer);
        juce::dsp::ProcessContextReplacing<float> context(block);
        gain.process(context);
    }
    juce::String getName() const override { return "Booster"; }

private:
    juce::dsp::Gain<float> gain;
    std::atomic<float>* gainDb;
};
