#pragma once
#include <JuceHeader.h>
#include <atomic>
#include "../DSP/EnvelopeFollower.h"
#include "../DSP/SimpleOscillator.h"
#include "AudioEffect.h"

// --- PEDAL 17: GUITAR SYNTH (Upgraded for MIDI) ---
class GuitarSynthPedal : public AudioEffect
{
public:
    // UPGRADE: Added midiPitch parameter to constructor
    GuitarSynthPedal(std::atomic<float>* typeParam, std::atomic<float>* mixParam, std::atomic<float>* trackedPitch, std::atomic<float>* midiPitch)
        : waveType(typeParam), mix(mixParam), pitchHz(trackedPitch), currentMidiHz(midiPitch) {
    }

    void prepare(double sampleRate, int samplesPerBlock) override { currentSampleRate = sampleRate; }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isBypassed && isBypassed->load() > 0.5f) return;

        // If a MIDI key is pressed override the tuner's tracking
        float midiHz = currentMidiHz->load();
        float hz = (midiHz > 10.0f) ? midiHz : pitchHz->load();

        float currentMix = mix->load();
        int type = static_cast<int>(waveType->load());

        auto* leftData = buffer.getWritePointer(0);
        auto* rightData = (buffer.getNumChannels() > 1) ? buffer.getWritePointer(1) : nullptr;

        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            float inSample = leftData[i];
            float env = envFollower.process(inSample, 5.0f, 50.0f, currentSampleRate);

			// Only generate synth tone if we have a valid frequency and the envelope is open enough
            float synthTone = 0.0f;
            if (hz > 40.0f && env > 0.01f) {
                synthTone = osc.process(currentSampleRate, hz, type) * env * 2.0f;
            }

			// Mix the synth tone with the original guitar signal based on the Mix knob
            leftData[i] = (inSample * (1.0f - currentMix)) + (synthTone * currentMix);
            if (rightData) rightData[i] = (rightData[i] * (1.0f - currentMix)) + (synthTone * currentMix);
        }
    }
    juce::String getName() const override { return "GuitarSynth"; }

private:
    SimpleOscillator osc;
    EnvelopeFollower envFollower;
    std::atomic<float>* waveType, * mix, * pitchHz, * currentMidiHz;
    double currentSampleRate = 48000.0;
};
