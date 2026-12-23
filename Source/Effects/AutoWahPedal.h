#pragma once
#include <JuceHeader.h>
#include <atomic>
#include <cmath>
#include "../DSP/EnvelopeFollower.h"
#include "../DSP/SimpleOscillator.h"
#include "AudioEffect.h"

// --- AUTO-WAH ---
class AutoWahPedal : public AudioEffect
{
public:
    // guitarInput is the signal before any pedal. The envelope mode listens to it, because after a distortion
    // soft and hard notes are equally loud.
    AutoWahPedal(std::atomic<float>* rateParam, std::atomic<float>* depthParam, std::atomic<float>* qParam,
        std::atomic<float>* modeParam, std::atomic<float>* sensParam, const juce::AudioBuffer<float>& guitarInput)
        : rate(rateParam), depth(depthParam), q(qParam), mode(modeParam), sensitivity(sensParam), guitar(guitarInput) {
    }

    void prepare(double sampleRate, int samplesPerBlock) override
    {
        currentSampleRate = sampleRate;
        lfo.reset();
        envFollower.prepare(sampleRate, 5.0f, 120.0f);

        filter.setType(juce::dsp::StateVariableTPTFilterType::bandpass);
        filter.prepare(stereoSpec(sampleRate, samplesPerBlock));
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isOff()) return;

        const float currentRate = rate->load();
        const float currentDepth = depth->load();
        const bool followsPicking = mode->load() > 0.5f;
        const float envelopeGain = 2.5f * std::pow(36.0f, sensitivity->load());
        const auto* guitarData = guitar.getReadPointer(0);

        // Q (Resonance) is what gives a Wah pedal its "quack"
        filter.setResonance(q->load());

        auto* leftData = buffer.getWritePointer(0);
        auto* rightData = buffer.getWritePointer(1);

        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            // Both run all the time, so switching modes never starts from an old position
            const float rawLfo = lfo.process((float)currentSampleRate, currentRate);
            const float envelope = envFollower.process(guitarData[i]);

            // LFO: sweeps from 500Hz up to 2500Hz, depending on Depth.
            // Envelope: the harder you pick, the further it opens (400Hz up to 2200Hz), and it closes as the note fades.
            const float sweepFreq = followsPicking
                ? 400.0f * std::pow(5.5f, currentDepth * std::tanh(envelope * envelopeGain))
                : 500.0f + ((rawLfo + 1.0f) * 0.5f * 2000.0f * currentDepth);

            filter.setCutoffFrequency(sweepFreq);
            leftData[i] = filter.processSample(0, leftData[i]);
            rightData[i] = filter.processSample(1, rightData[i]);
        }
    }

private:
    SimpleOscillator lfo;
    EnvelopeFollower envFollower;
    juce::dsp::StateVariableTPTFilter<float> filter;
    std::atomic<float>* rate, * depth, * q, * mode, * sensitivity;
    const juce::AudioBuffer<float>& guitar;
    double currentSampleRate = 48000.0;
};
