#pragma once
#include <JuceHeader.h>
#include <atomic>
#include <cmath>
#include "../DSP/EnvelopeFollower.h"
#include "../DSP/ParameterSmoother.h"
#include "../DSP/SimpleOscillator.h"
#include "AudioEffect.h"

// --- GUITAR SYNTH ---
// Plays the note the tuner hears, or the MIDI key that is held down
class GuitarSynthPedal : public AudioEffect
{
public:
    GuitarSynthPedal(std::atomic<float>* typeParam, std::atomic<float>* mixParam, std::atomic<float>* toneParam,
        std::atomic<float>* trackedPitch, std::atomic<float>* midiPitch)
        : waveType(typeParam), mix(mixParam), tone(toneParam), trackedHz(trackedPitch), midiHz(midiPitch) {
    }

    void prepare(double sampleRate, int samplesPerBlock) override
    {
        currentSampleRate = sampleRate;
        toneFilter.setType(juce::dsp::StateVariableTPTFilterType::lowpass);
        toneFilter.prepare({ sampleRate, static_cast<juce::uint32>(samplesPerBlock), 1 });
        envFollower.prepare(sampleRate, 5.0f, 50.0f);
        smoothPitch.reset(sampleRate, 0.005);
        smoothGate.reset(sampleRate, 0.003);
        smoothGate.setCurrentAndTarget(0.0f);
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isOff()) return;

        const float currentMidiHz = midiHz->load();
        const float hz = currentMidiHz > 10.0f ? currentMidiHz : trackedHz->load();
        const bool hasNote = hz > 40.0f;

        const float currentMix = mix->load();
        const int type = static_cast<int>(waveType->load());

        // Tone: 200Hz (dark) up to 18kHz (fully open)
        const float cutoff = 200.0f * std::pow(90.0f, tone->load());
        toneFilter.setCutoffFrequency(juce::jmin(cutoff, (float)currentSampleRate * 0.45f));

        // Glide between notes, but start a new note right on pitch
        if (hasNote) {
            if (smoothGate.getCurrentValue() < 0.01f) smoothPitch.setCurrentAndTarget(hz);
            else smoothPitch.setTargetValue(hz);
        }

        auto* leftData = buffer.getWritePointer(0);
        auto* rightData = buffer.getWritePointer(1);

        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const float envelope = envFollower.process(leftData[i]);

            // Only play while there is a note and the guitar is loud enough. Fade in and out, because switching clicks.
            smoothGate.setTargetValue(hasNote && envelope > 0.01f ? 1.0f : 0.0f);
            float synthTone = osc.process((float)currentSampleRate, smoothPitch.getNextValue(), type);
            synthTone = toneFilter.processSample(0, synthTone) * envelope * 2.0f * smoothGate.getNextValue();

            leftData[i] = (leftData[i] * (1.0f - currentMix)) + (synthTone * currentMix);
            rightData[i] = (rightData[i] * (1.0f - currentMix)) + (synthTone * currentMix);
        }
    }

private:
    SimpleOscillator osc;
    EnvelopeFollower envFollower;
    ParameterSmoother smoothPitch, smoothGate;
    juce::dsp::StateVariableTPTFilter<float> toneFilter;
    std::atomic<float>* waveType, * mix, * tone, * trackedHz, * midiHz;
    double currentSampleRate = 48000.0;
};
