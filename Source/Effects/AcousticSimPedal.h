#pragma once
#include <JuceHeader.h>
#include <atomic>
#include "../DSP/DelayLine.h"
#include "../DSP/StereoFilter.h"
#include "AudioEffect.h"

// --- ACOUSTIC SIMULATOR ---
class AcousticSimPedal : public AudioEffect
{
public:
    AcousticSimPedal(std::atomic<float>* bodyParam, std::atomic<float>* airParam, std::atomic<float>* resoParam)
        : bodyDb(bodyParam), airDb(airParam), resoMix(resoParam) {
    }

    void prepare(double sampleRate, int samplesPerBlock) override
    {
        currentSampleRate = sampleRate;
        const auto spec = stereoSpec(sampleRate, samplesPerBlock);

        bodyFilter.prepare(spec);
        midScoop.prepare(spec);
        airFilter.prepare(spec);
        for (auto& line : bodyResonance) line.prepare(sampleRate, resonanceSeconds);
        updateFilters();

        // Scoop the magnetic "boxy" mids permanently
        *midScoop.state = Coefficients::makePeakFilter(sampleRate, 600.0f, 0.707f, juce::Decibels::decibelsToGain(-8.0f));
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isOff()) return;

        // Only recalculate filters if a knob actually moved
        if (lastBody != bodyDb->load() || lastAir != airDb->load())
            updateFilters();

        processInPlace(bodyFilter, buffer);
        processInPlace(midScoop, buffer);
        processInPlace(airFilter, buffer);

        // Add hollow wooden body resonance (a micro-delay)
        const float mix = resoMix->load();
        for (int channel = 0; channel < numChannels; ++channel) {
            auto* data = buffer.getWritePointer(channel);
            for (int i = 0; i < buffer.getNumSamples(); ++i)
                data[i] += bodyResonance[channel].process(data[i], 0.4f, resonanceSeconds) * mix;
        }
    }

private:
    using Coefficients = juce::dsp::IIR::ArrayCoefficients<float>;
    static constexpr float resonanceSeconds = 0.003f;

    void updateFilters()
    {
        lastBody = bodyDb->load();
        lastAir = airDb->load();

        *bodyFilter.state = Coefficients::makeLowShelf(currentSampleRate, 150.0f, 0.707f, juce::Decibels::decibelsToGain(lastBody));
        *airFilter.state = Coefficients::makeHighShelf(currentSampleRate, 4000.0f, 0.707f, juce::Decibels::decibelsToGain(lastAir));
    }

    StereoFilter bodyFilter, midScoop, airFilter;
    DelayLine bodyResonance[numChannels]; // One per channel, so left and right never bleed into each other
    float lastBody = 0.0f, lastAir = 0.0f; // The knob positions the filters were made for
    std::atomic<float>* bodyDb, * airDb, * resoMix;
    double currentSampleRate = 48000.0;
};
