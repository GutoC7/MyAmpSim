#pragma once
#include <JuceHeader.h>
#include <atomic>
#include "../DSP/StereoFilter.h"
#include "AudioEffect.h"

// --- 3-BAND EQ ---
class EqPedal : public AudioEffect
{
public:
    EqPedal(std::atomic<float>* lowParam, std::atomic<float>* midParam, std::atomic<float>* highParam)
        : lowDb(lowParam), midDb(midParam), highDb(highParam) {
    }

    void prepare(double sampleRate, int samplesPerBlock) override
    {
        currentSampleRate = sampleRate;
        const auto spec = stereoSpec(sampleRate, samplesPerBlock);
        lowFilter.prepare(spec);
        midFilter.prepare(spec);
        highFilter.prepare(spec);
        updateFilters();
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isOff()) return;

        // Only recalculate filters if a knob actually moved
        if (lastLow != lowDb->load() || lastMid != midDb->load() || lastHigh != highDb->load())
            updateFilters();

        processInPlace(lowFilter, buffer);
        processInPlace(midFilter, buffer);
        processInPlace(highFilter, buffer);
    }

private:
    void updateFilters()
    {
        lastLow = lowDb->load();
        lastMid = midDb->load();
        lastHigh = highDb->load();

        using Coefficients = juce::dsp::IIR::ArrayCoefficients<float>;
        *lowFilter.state = Coefficients::makeLowShelf(currentSampleRate, 250.0f, 0.707f, juce::Decibels::decibelsToGain(lastLow));
        *midFilter.state = Coefficients::makePeakFilter(currentSampleRate, 1000.0f, 0.707f, juce::Decibels::decibelsToGain(lastMid));
        *highFilter.state = Coefficients::makeHighShelf(currentSampleRate, 4000.0f, 0.707f, juce::Decibels::decibelsToGain(lastHigh));
    }

    StereoFilter lowFilter, midFilter, highFilter;
    std::atomic<float>* lowDb, * midDb, * highDb;
    float lastLow = 0.0f, lastMid = 0.0f, lastHigh = 0.0f; // The knob positions the filters were made for
    double currentSampleRate = 48000.0;
};
