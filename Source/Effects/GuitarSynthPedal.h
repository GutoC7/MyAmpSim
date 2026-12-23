#pragma once
#include <JuceHeader.h>
#include <atomic>
#include <cmath>
#include "../DSP/EnvelopeFollower.h"
#include "../DSP/ParameterSmoother.h"
#include "../DSP/SimpleOscillator.h"
#include "AudioEffect.h"

// --- PEDAL 17: GUITAR SYNTH (Upgraded for MIDI) ---
class GuitarSynthPedal : public AudioEffect
{
public:
    // UPGRADE: Added midiPitch parameter to constructor
    GuitarSynthPedal(std::atomic<float>* typeParam, std::atomic<float>* mixParam, std::atomic<float>* toneParam, std::atomic<float>* trackedPitch, std::atomic<float>* midiPitch)
        : waveType(typeParam), mix(mixParam), tone(toneParam), pitchHz(trackedPitch), currentMidiHz(midiPitch) {
    }

    void prepare(double sampleRate, int samplesPerBlock) override
    {
        currentSampleRate = sampleRate;
        toneFilter.setType(juce::dsp::StateVariableTPTFilterType::lowpass);
        toneFilter.prepare({ sampleRate, static_cast<juce::uint32>(samplesPerBlock), 1 });
        smoothPitch.reset(sampleRate, 0.005);
        smoothGate.reset(sampleRate, 0.003);
        smoothGate.setCurrentAndTarget(0.0f);
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isBypassed && isBypassed->load() > 0.5f) return;

        // If a MIDI key is pressed override the tuner's tracking
        float midiHz = currentMidiHz->load();
        float hz = (midiHz > 10.0f) ? midiHz : pitchHz->load();

        float currentMix = mix->load();
        int type = static_cast<int>(waveType->load());

        // Tone: 200Hz (dark) up to 18kHz (fully open)
        const float cutoff = 200.0f * std::pow(90.0f, tone->load());
        toneFilter.setCutoffFrequency(juce::jmin(cutoff, (float)currentSampleRate * 0.45f));

        // Glide between notes, but start a new note right on pitch
        if (hz > 40.0f) {
            if (smoothGate.getCurrentValue() < 0.01f) smoothPitch.setCurrentAndTarget(hz);
            else smoothPitch.setTargetValue(hz);
        }

        auto* leftData = buffer.getWritePointer(0);
        auto* rightData = (buffer.getNumChannels() > 1) ? buffer.getWritePointer(1) : nullptr;

        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            float inSample = leftData[i];
            float env = envFollower.process(inSample, 5.0f, 50.0f, currentSampleRate);

			// Only generate synth tone if we have a valid frequency and the envelope is open enough
            // Fade it in and out, because switching it clicks
            smoothGate.setTargetValue(hz > 40.0f && env > 0.01f ? 1.0f : 0.0f);
            float synthTone = osc.process((float)currentSampleRate, smoothPitch.getNextValue(), type);
            synthTone = toneFilter.processSample(0, synthTone) * env * 2.0f * smoothGate.getNextValue();

			// Mix the synth tone with the original guitar signal based on the Mix knob
            leftData[i] = (inSample * (1.0f - currentMix)) + (synthTone * currentMix);
            if (rightData) rightData[i] = (rightData[i] * (1.0f - currentMix)) + (synthTone * currentMix);
        }
    }
    juce::String getName() const override { return "GuitarSynth"; }

private:
    SimpleOscillator osc;
    EnvelopeFollower envFollower;
    ParameterSmoother smoothPitch, smoothGate;
    juce::dsp::StateVariableTPTFilter<float> toneFilter;
    std::atomic<float>* waveType, * mix, * tone, * pitchHz, * currentMidiHz;
    double currentSampleRate = 48000.0;
};
