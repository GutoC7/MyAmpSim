#pragma once
#include <JuceHeader.h>
#include <atomic>
#include "AudioEffect.h"

// --- FLANGER ---
class FlangerPedal : public AudioEffect
{
public:
    FlangerPedal(std::atomic<float>* rateParam, std::atomic<float>* depthParam, std::atomic<float>* feedParam)
        : rate(rateParam), depth(depthParam), feedback(feedParam) {
    }

    void prepare(double sampleRate, int samplesPerBlock) override
    {
        flanger.prepare(stereoSpec(sampleRate, samplesPerBlock));
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isOff()) return;

        flanger.setRate(rate->load());
        flanger.setDepth(depth->load());
        flanger.setFeedback(feedback->load());

        // Flanger magic: Center delay must be very short (e.g., 2 ms), and Mix at 50%
        flanger.setCentreDelay(2.0f);
        flanger.setMix(0.5f);

        processInPlace(flanger, buffer);
    }

private:
    juce::dsp::Chorus<float> flanger; // JUCEs Chorus acts as a Flanger with short delay
    std::atomic<float>* rate, * depth, * feedback;
};
