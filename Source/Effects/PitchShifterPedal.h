#pragma once
#include <JuceHeader.h>
#include <atomic>
#include <cmath>
#include "AudioEffect.h"

// --- PITCH SHIFTER (Granular Tape Heads) ---
// Two read heads run through a short recording faster or slower than it is written. They take turns:
// each one fades out before it has to jump back, while the other is at its loudest.
class PitchShifterPedal : public AudioEffect
{
public:
    PitchShifterPedal(std::atomic<float>* semiParam, std::atomic<float>* mixParam)
        : semitones(semiParam), wetMix(mixParam) {
    }

    void prepare(double sampleRate, int) override
    {
        currentSampleRate = sampleRate;
        delayBuffer.setSize(numChannels, static_cast<int>(sampleRate * 0.1f)); // 100ms is plenty of room for the grains
        delayBuffer.clear();
        writePos = 0;
        phaseA = 0.0f;
        phaseB = 0.5f; // Head B is exactly 180 degrees out of phase with Head A
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isOff()) return;

        const float shift = semitones->load();
        if (std::abs(shift) < 0.01f) return; // Nothing to shift

        const float mix = wetMix->load();
        const float ratio = std::pow(2.0f, shift / 12.0f); // 1.0 = normal, 2.0 = octave up, 0.5 = octave down

        // The grain size determines the latency and low-freq response. ~40ms is standard for guitar.
        const float grainSamples = (float)(currentSampleRate * 0.04f);
        const float phaseIncrement = (1.0f - ratio) / grainSamples; // How fast the heads move relative to the write head

        auto* const* data = buffer.getArrayOfWritePointers();
        auto* const* tape = delayBuffer.getArrayOfWritePointers();

        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const Head a = headAt(phaseA, grainSamples), b = headAt(phaseB, grainSamples);

            for (int channel = 0; channel < numChannels; ++channel) {
                auto& sample = data[channel][i];
                tape[channel][writePos] = sample;
                const float shifted = a.read(tape[channel]) + b.read(tape[channel]);
                sample = (sample * (1.0f - mix)) + (shifted * mix);
            }

            phaseA = wrapPhase(phaseA + phaseIncrement);
            phaseB = wrapPhase(phaseB + phaseIncrement);
            if (++writePos >= delayBuffer.getNumSamples()) writePos = 0;
        }
    }

private:
    struct Head
    {
        int first, second; // The two samples it sits between
        float fraction, gain;

        float read(const float* tape) const { return (tape[first] * (1.0f - fraction) + tape[second] * fraction) * gain; }
    };

    Head headAt(float phase, float grainSamples) const
    {
        const int length = delayBuffer.getNumSamples();
        float position = (float)writePos - phase * grainSamples;
        if (position < 0.0f) position += (float)length;
        if (position >= (float)length) position -= (float)length; // Float rounding can land exactly on the end

        const int first = static_cast<int>(position);
        const int second = first + 1 < length ? first + 1 : 0;
        const float gain = 1.0f - std::abs(phase * 2.0f - 1.0f); // Silent at both ends of the grain
        return { first, second, position - (float)first, gain };
    }

    static float wrapPhase(float phase)
    {
        if (phase >= 1.0f) return phase - 1.0f;
        return phase < 0.0f ? phase + 1.0f : phase;
    }

    juce::AudioBuffer<float> delayBuffer;
    int writePos = 0;
    float phaseA = 0.0f, phaseB = 0.5f;
    double currentSampleRate = 48000.0;
    std::atomic<float>* semitones, * wetMix;
};
