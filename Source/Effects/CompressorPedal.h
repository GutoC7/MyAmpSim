#pragma once
#include <JuceHeader.h>
#include <atomic>
#include "AudioEffect.h"

// --- COMPRESSOR ---
class CompressorPedal : public AudioEffect
{
public:
    CompressorPedal(std::atomic<float>* threshParam, std::atomic<float>* ratioParam, std::atomic<float>* attParam, std::atomic<float>* relParam)
        : threshold(threshParam), ratio(ratioParam), attack(attParam), release(relParam) {
    }

    void prepare(double sampleRate, int samplesPerBlock) override
    {
        comp.prepare(stereoSpec(sampleRate, samplesPerBlock));
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isOff()) return;

        comp.setThreshold(threshold->load());
        comp.setRatio(ratio->load());
        comp.setAttack(attack->load());
        comp.setRelease(release->load());
        processInPlace(comp, buffer);
    }

private:
    juce::dsp::Compressor<float> comp;
    std::atomic<float>* threshold, * ratio, * attack, * release;
};
