#pragma once
#include <JuceHeader.h>
#include <atomic>
#include "AudioEffect.h"

// --- PHASER ---
class PhaserPedal : public AudioEffect
{
public:
    PhaserPedal(std::atomic<float>* rateParam, std::atomic<float>* depthParam, std::atomic<float>* freqParam, std::atomic<float>* feedParam)
        : rate(rateParam), depth(depthParam), centreFreq(freqParam), feedback(feedParam) {
    }

    void prepare(double sampleRate, int samplesPerBlock) override
    {
        phaser.prepare(stereoSpec(sampleRate, samplesPerBlock));
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isOff()) return;

        phaser.setRate(rate->load());
        phaser.setDepth(depth->load());
        phaser.setCentreFrequency(centreFreq->load());
        phaser.setFeedback(feedback->load());
        phaser.setMix(0.5f);

        processInPlace(phaser, buffer);
    }

private:
    juce::dsp::Phaser<float> phaser;
    std::atomic<float>* rate, * depth, * centreFreq, * feedback;
};
