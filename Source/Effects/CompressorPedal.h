#pragma once
#include <JuceHeader.h>
#include <atomic>
#include "AudioEffect.h"

// --- PEDAL 10: COMPRESSOR ---
class CompressorPedal : public AudioEffect
{
public:
    CompressorPedal(std::atomic<float>* thresh, std::atomic<float>* ratio, std::atomic<float>* att, std::atomic<float>* rel)
        : threshold(thresh), ratio(ratio), attack(att), release(rel) {
    }

    void prepare(double sampleRate, int samplesPerBlock) override
    {
        juce::dsp::ProcessSpec spec{ sampleRate, static_cast<juce::uint32>(samplesPerBlock), 2 };
        comp.prepare(spec);
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isBypassed && isBypassed->load() > 0.5f) return;
        
        comp.setThreshold(threshold->load());
        comp.setRatio(ratio->load());
        comp.setAttack(attack->load());
        comp.setRelease(release->load());

        juce::dsp::AudioBlock<float> block(buffer);
        juce::dsp::ProcessContextReplacing<float> context(block);
        comp.process(context);
    }
    juce::String getName() const override { return "Compressor"; }

private:
    juce::dsp::Compressor<float> comp;
    std::atomic<float>* threshold, * ratio, * attack, * release;
};
