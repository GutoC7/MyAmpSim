#pragma once
#include <JuceHeader.h>
#include <atomic>
#include "../DSP/DelayLine.h"
#include "AudioEffect.h"

// --- PEDAL 16: ACOUSTIC SIMULATOR ---
class AcousticSimPedal : public AudioEffect
{
public:
    AcousticSimPedal(std::atomic<float>* bodyParam, std::atomic<float>* airParam, std::atomic<float>* resoParam)
        : bodyDb(bodyParam), airDb(airParam), resoMix(resoParam) {
    }

    void prepare(double sampleRate, int samplesPerBlock) override
    {
        currentSampleRate = sampleRate;
        juce::dsp::ProcessSpec spec{ sampleRate, static_cast<juce::uint32>(samplesPerBlock), 2 };

        bodyFilter.prepare(spec);
        midScoop.prepare(spec);
        airFilter.prepare(spec);
        for (auto& line : bodyResonance) line.prepare(sampleRate);
        updateFilters();

        // Scoop the magnetic "boxy" mids permanently
        *midScoop.state = *juce::dsp::IIR::Coefficients<float>::makePeakFilter(sampleRate, 600.0f, 0.707f, juce::Decibels::decibelsToGain(-8.0f));
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isBypassed && isBypassed->load() > 0.5f) return;

        // Only recalculate filters if a knob actually moved
        if (lastBody != bodyDb->load() || lastAir != airDb->load())
            updateFilters();

        juce::dsp::AudioBlock<float> block(buffer);
        juce::dsp::ProcessContextReplacing<float> context(block);

        bodyFilter.process(context);
        midScoop.process(context);
        airFilter.process(context);

        // Add hollow wooden body resonance (a 3ms micro-delay)
        float mix = resoMix->load();
        for (int channel = 0; channel < juce::jmin(2, buffer.getNumChannels()); ++channel) {
            auto* data = buffer.getWritePointer(channel);
            for (int i = 0; i < buffer.getNumSamples(); ++i) {
                float echo = bodyResonance[channel].process(data[i], 0.4f, 0.003f, currentSampleRate);
                data[i] = data[i] + (echo * mix);
            }
        }
    }
    juce::String getName() const override { return "AcousticSim"; }

private:
    void updateFilters()
    {
        lastBody = bodyDb->load(); lastAir = airDb->load();

        *bodyFilter.state = juce::dsp::IIR::ArrayCoefficients<float>::makeLowShelf(currentSampleRate, 150.0f, 0.707f, juce::Decibels::decibelsToGain(lastBody));
        *airFilter.state = juce::dsp::IIR::ArrayCoefficients<float>::makeHighShelf(currentSampleRate, 4000.0f, 0.707f, juce::Decibels::decibelsToGain(lastAir));
    }

    juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>, juce::dsp::IIR::Coefficients<float>> bodyFilter, midScoop, airFilter;
    DelayLine bodyResonance[2]; // One per channel, so left and right never bleed into each other
    float lastBody = -100.0f, lastAir = -100.0f; // Track changes
    std::atomic<float>* bodyDb, * airDb, * resoMix;
    double currentSampleRate = 48000.0;
};
