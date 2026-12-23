#pragma once
#include <JuceHeader.h>
#include <atomic>
#include "../DSP/ParameterSmoother.h"
#include "AudioEffect.h"

// --- PEDAL 6: CHORUS (Analog BBD Emulation) ---
class ChorusPedal : public AudioEffect
{
public:
    ChorusPedal(std::atomic<float>* rateParam, std::atomic<float>* depthParam, std::atomic<float>* mixParam)
        : rate(rateParam), depth(depthParam), mix(mixParam) {
    }

    void prepare(double sampleRate, int samplesPerBlock) override
    {
        juce::dsp::ProcessSpec spec{ sampleRate, static_cast<juce::uint32>(samplesPerBlock), 2 };

        chorus.prepare(spec);
        dryBuffer.setSize(2, samplesPerBlock); // Allocated here so process() never has to
        warmthFilter.prepare(spec);

        // Analog Emulation: Roll off the harsh digital highs on the wet chorus signal
        *warmthFilter.state = *juce::dsp::IIR::Coefficients<float>::makeLowPass(sampleRate, 3000.0f, 0.707f);

        smoothMix.reset(sampleRate, 0.02);
        smoothMix.setCurrentAndTarget(mix->load());
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isBypassed && isBypassed->load() > 0.5f) return;

        chorus.setRate(rate->load());
        chorus.setDepth(depth->load());
        chorus.setMix(1.0f); // Only the chorus. The dry signal is added back below, untouched by the warmth filter
        chorus.setCentreDelay(15.0f); // 15ms is the classic Boss CE-2 sweet spot
        chorus.setFeedback(0.0f);

        // 1. Create a copy of the dry signal
        // (avoidReallocating = true: this only allocates if the host exceeds its own maximum block size)
        dryBuffer.setSize(buffer.getNumChannels(), buffer.getNumSamples(), false, false, true);
        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
            dryBuffer.copyFrom(channel, 0, buffer, channel, 0, buffer.getNumSamples());

        // 2. Process the main buffer through the Chorus
        juce::dsp::AudioBlock<float> block(buffer);
        juce::dsp::ProcessContextReplacing<float> context(block);
        chorus.process(context);

        // 3. Process the chorused audio through the Analog Warmth Filter
        warmthFilter.process(context);

        // 4. Mix the warm, dark chorus back in with the pristine dry signal
        smoothMix.setTargetValue(mix->load());
        for (int i = 0; i < buffer.getNumSamples(); ++i) {
            // The "Mix" knob goes from the pristine dry signal to an equal blend, where a chorus is at its deepest
            const float wetGain = 0.5f * smoothMix.getNextValue();

            for (int channel = 0; channel < buffer.getNumChannels(); ++channel) {
                auto& out = buffer.getWritePointer(channel)[i];
                out = (dryBuffer.getReadPointer(channel)[i] * (1.0f - wetGain)) + (out * wetGain);
            }
        }
    }

    juce::String getName() const override { return "Chorus"; }

private:
    juce::dsp::Chorus<float> chorus;
    juce::AudioBuffer<float> dryBuffer;
    juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>, juce::dsp::IIR::Coefficients<float>> warmthFilter;
    ParameterSmoother smoothMix;
    std::atomic<float>* rate, * depth, * mix;
};
