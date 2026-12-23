#pragma once
#include <JuceHeader.h>
#include <atomic>
#include <cmath>
#include "../DSP/EnvelopeFollower.h"
#include "../DSP/SimpleOscillator.h"
#include "AudioEffect.h"

// --- PEDAL 9: AUTO-WAH ---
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

        // Setup a Bandpass Filter for the Wah sound
        filterLeft.setType(juce::dsp::StateVariableTPTFilterType::bandpass);
        filterRight.setType(juce::dsp::StateVariableTPTFilterType::bandpass);

        juce::dsp::ProcessSpec spec;
        spec.sampleRate = sampleRate;
        spec.maximumBlockSize = samplesPerBlock;
        spec.numChannels = 1;
        filterLeft.prepare(spec);
        filterRight.prepare(spec);
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isBypassed && isBypassed->load() > 0.5f) return;

        float currentRate = rate->load();
        float currentDepth = depth->load();
        const bool followsPicking = mode->load() > 0.5f;
        const float envelopeGain = 2.5f * std::pow(36.0f, sensitivity->load());
        const auto* guitarData = guitar.getReadPointer(0);

        // Q (Resonance) is what gives a Wah pedal its "quack"
        filterLeft.setResonance(q->load());
        filterRight.setResonance(q->load());

        auto* leftData = buffer.getWritePointer(0);
        auto* rightData = (buffer.getNumChannels() > 1) ? buffer.getWritePointer(1) : nullptr;

        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            // LFO outputs -1.0 to 1.0  (map this to a frequency sweep)
            // Base frequency = 500Hz. Sweep goes up to 2500Hz depending on Depth.
            float rawLfo = lfo.process(currentSampleRate, currentRate);
            float sweepFreq = 500.0f + ((rawLfo + 1.0f) * 0.5f * 2000.0f * currentDepth);

            // The harder you pick, the further it opens (400Hz up to 2200Hz), and it closes as the note fades
            const float envelope = envFollower.process(guitarData[i], 5.0f, 120.0f, (float)currentSampleRate);
            if (followsPicking)
                sweepFreq = 400.0f * std::pow(5.5f, currentDepth * std::tanh(envelope * envelopeGain));

            filterLeft.setCutoffFrequency(sweepFreq);
            leftData[i] = filterLeft.processSample(0, leftData[i]);

            if (rightData)
            {
                filterRight.setCutoffFrequency(sweepFreq);
                rightData[i] = filterRight.processSample(0, rightData[i]);
            }
        }
    }

    juce::String getName() const override { return "AutoWah"; }

private:
    SimpleOscillator lfo;
    EnvelopeFollower envFollower;
    juce::dsp::StateVariableTPTFilter<float> filterLeft, filterRight;
    std::atomic<float>* rate, * depth, * q, * mode, * sensitivity;
    const juce::AudioBuffer<float>& guitar;
    double currentSampleRate = 48000.0;
};
