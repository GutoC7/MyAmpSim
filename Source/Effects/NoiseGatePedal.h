#pragma once
#include <JuceHeader.h>
#include <atomic>
#include "AudioEffect.h"

// --- NOISE GATE ---
class NoiseGatePedal : public AudioEffect
{
public:
    NoiseGatePedal(std::atomic<float>* threshParam, std::atomic<float>* ratioParam, std::atomic<float>* attParam, std::atomic<float>* relParam)
        : threshold(threshParam), ratio(ratioParam), attack(attParam), release(relParam) {
    }

    void prepare(double sampleRate, int samplesPerBlock) override
    {
        gate.prepare(stereoSpec(sampleRate, samplesPerBlock));
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isOff()) return;

        gate.setThreshold(threshold->load());
        gate.setRatio(ratio->load());
        gate.setAttack(attack->load());
        gate.setRelease(release->load());
        processInPlace(gate, buffer);
    }

private:
    juce::dsp::NoiseGate<float> gate;
    std::atomic<float>* threshold, * ratio, * attack, * release;
};
