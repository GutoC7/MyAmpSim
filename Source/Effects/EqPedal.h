#pragma once
#include <JuceHeader.h>
#include <atomic>
#include "AudioEffect.h"

// --- PEDAL 12: 3-BAND EQ ---
class EqPedal : public AudioEffect
{
public:
    EqPedal(std::atomic<float>* low, std::atomic<float>* mid, std::atomic<float>* high)
        : lowDb(low), midDb(mid), highDb(high) {
    }

    void prepare(double sampleRate, int samplesPerBlock) override
    {
        currentSampleRate = sampleRate;
        juce::dsp::ProcessSpec spec{ sampleRate, static_cast<juce::uint32>(samplesPerBlock), 2 };
        lowFilter.prepare(spec);
        midFilter.prepare(spec);
        highFilter.prepare(spec);

        updateFilters(); // Set initial state
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isBypassed && isBypassed->load() > 0.5f) return;

        // Only recalculate filters if a knob actually moved
        if (lastLow != lowDb->load() || lastMid != midDb->load() || lastHigh != highDb->load())
            updateFilters();

        juce::dsp::AudioBlock<float> block(buffer);
        juce::dsp::ProcessContextReplacing<float> context(block);

        lowFilter.process(context);
        midFilter.process(context);
        highFilter.process(context);
    }
    juce::String getName() const override { return "EQ"; }

private:
    void updateFilters()
    {
        lastLow = lowDb->load(); lastMid = midDb->load(); lastHigh = highDb->load();

        // ArrayCoefficients live on the stack, so this is safe on the audio thread
        *lowFilter.state = juce::dsp::IIR::ArrayCoefficients<float>::makeLowShelf(currentSampleRate, 250.0f, 0.707f, juce::Decibels::decibelsToGain(lastLow));
        *midFilter.state = juce::dsp::IIR::ArrayCoefficients<float>::makePeakFilter(currentSampleRate, 1000.0f, 0.707f, juce::Decibels::decibelsToGain(lastMid));
        *highFilter.state = juce::dsp::IIR::ArrayCoefficients<float>::makeHighShelf(currentSampleRate, 4000.0f, 0.707f, juce::Decibels::decibelsToGain(lastHigh));
    }

    juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>, juce::dsp::IIR::Coefficients<float>> lowFilter, midFilter, highFilter;
    std::atomic<float>* lowDb, * midDb, * highDb;
    float lastLow = -100.0f, lastMid = -100.0f, lastHigh = -100.0f; // Track changes
    double currentSampleRate = 48000.0;
};
