#pragma once
#include <JuceHeader.h>
#include <atomic>
#include "AudioEffect.h"

// --- PEDAL 13: NOISE GATE ---
class NoiseGatePedal : public AudioEffect
{
public:
    NoiseGatePedal(std::atomic<float>* thresh, std::atomic<float>* ratio, std::atomic<float>* att, std::atomic<float>* rel)
        : threshold(thresh), ratio(ratio), attack(att), release(rel) {
    }

    void prepare(double sampleRate, int samplesPerBlock) override
    {
        juce::dsp::ProcessSpec spec{ sampleRate, static_cast<juce::uint32>(samplesPerBlock), 2 };
        gate.prepare(spec);
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isBypassed && isBypassed->load() > 0.5f) return;

        gate.setThreshold(threshold->load());
        gate.setRatio(ratio->load());
        gate.setAttack(attack->load());
        gate.setRelease(release->load());

        juce::dsp::AudioBlock<float> block(buffer);
        juce::dsp::ProcessContextReplacing<float> context(block);
        gate.process(context);
    }
    juce::String getName() const override { return "NoiseGate"; }

private:
    juce::dsp::NoiseGate<float> gate;
    std::atomic<float>* threshold, * ratio, * attack, * release;
};
