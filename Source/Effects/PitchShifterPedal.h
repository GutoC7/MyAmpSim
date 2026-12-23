#pragma once
#include <JuceHeader.h>
#include <cmath>
#include <atomic>
#include "AudioEffect.h"

// --- PEDAL 14: PITCH SHIFTER (Granular Tape Heads) ---
class PitchShifterPedal : public AudioEffect
{
public:
    PitchShifterPedal(std::atomic<float>* shiftSemi, std::atomic<float>* mix)
        : semitones(shiftSemi), wetMix(mix) {
    }

    void prepare(double sampleRate, int samplesPerBlock) override
    {
        currentSampleRate = sampleRate;
        // A 100ms buffer is plenty of room for pitch shifting grains
        int bufferSize = static_cast<int>(sampleRate * 0.1f);
        delayBuffer.setSize(2, bufferSize);
        delayBuffer.clear();
        writePos = 0;
        phaseA = 0.0f;
        phaseB = 0.5f; // Head B is exactly 180 degrees out of phase with Head A
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isBypassed && isBypassed->load() > 0.5f) return;

        float shift = semitones->load();
        float mixVal = wetMix->load();

        // If shifting by 0, just act as True Bypass to save CPU
        if (std::abs(shift) < 0.01f) return;

        // Ratio: 1.0 = normal, 2.0 = octave up, 0.5 = octave down
        float ratio = std::pow(2.0f, shift / 12.0f);

        // The grain size determines the latency and low-freq response. ~40ms is standard for guitar.
        float grainSizeSamples = currentSampleRate * 0.04f;

        // How fast the read heads move relative to the write head
        float phaseIncrement = (1.0f - ratio) / grainSizeSamples;

        // Process per channel to preserve L1 Cache speed
        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
        {
            auto* channelData = buffer.getWritePointer(channel);
            auto* delayData = delayBuffer.getWritePointer(channel);
            int bufferLength = delayBuffer.getNumSamples();

            // Use local variables to guarantee Left and Right channels stay perfectly synced!
            float localPhaseA = phaseA;
            float localPhaseB = phaseB;
            int localWritePos = writePos;

            for (int i = 0; i < buffer.getNumSamples(); ++i)
            {
                float inSample = channelData[i];
                delayData[localWritePos] = inSample;

                // 1. Calculate delay times for the two read heads
                float delayA = localPhaseA * grainSizeSamples;
                float delayB = localPhaseB * grainSizeSamples;

                // 2. Wrap the read positions around the circular buffer safely
                float readPosA = localWritePos - delayA;
                if (readPosA < 0.0f) readPosA += bufferLength;

                float readPosB = localWritePos - delayB;
                if (readPosB < 0.0f) readPosB += bufferLength;

                // 3. Linear Interpolation for Head A (Removes Zipper Noise)
                if (readPosA >= bufferLength) readPosA -= bufferLength; // Float rounding can land exactly on the end
                int indexA1 = static_cast<int>(readPosA);
                int indexA2 = indexA1 + 1;
                if (indexA2 >= bufferLength) indexA2 -= bufferLength;
                float fracA = readPosA - indexA1;
                float sampleA = delayData[indexA1] * (1.0f - fracA) + delayData[indexA2] * fracA;

                // 4. Linear Interpolation for Head B
                if (readPosB >= bufferLength) readPosB -= bufferLength;
                int indexB1 = static_cast<int>(readPosB);
                int indexB2 = indexB1 + 1;
                if (indexB2 >= bufferLength) indexB2 -= bufferLength;
                float fracB = readPosB - indexB1;
                float sampleB = delayData[indexB1] * (1.0f - fracB) + delayData[indexB2] * fracB;

                // 5. Apply Triangle Windows (Fade grains out before they reset)
                float windowA = 1.0f - std::abs(localPhaseA * 2.0f - 1.0f);
                float windowB = 1.0f - std::abs(localPhaseB * 2.0f - 1.0f);

                // Mix the heads and apply the wet/dry knob
                float shiftedSample = (sampleA * windowA) + (sampleB * windowB);
                channelData[i] = (inSample * (1.0f - mixVal)) + (shiftedSample * mixVal);

                // 6. Advance LFO phases
                localPhaseA += phaseIncrement;
                if (localPhaseA >= 1.0f) localPhaseA -= 1.0f;
                else if (localPhaseA < 0.0f) localPhaseA += 1.0f;

                localPhaseB += phaseIncrement;
                if (localPhaseB >= 1.0f) localPhaseB -= 1.0f;
                else if (localPhaseB < 0.0f) localPhaseB += 1.0f;

                // 7. Advance Write Pointer
                localWritePos++;
                if (localWritePos >= bufferLength) localWritePos = 0;
            }

            // Once the final channel (Right) is finished, permanently update the class variables
            if (channel == buffer.getNumChannels() - 1)
            {
                phaseA = localPhaseA;
                phaseB = localPhaseB;
                writePos = localWritePos;
            }
        }
    }
    juce::String getName() const override { return "PitchShifter"; }

private:
    juce::AudioBuffer<float> delayBuffer;
    int writePos = 0;
    float phaseA = 0.0f, phaseB = 0.5f;
    double currentSampleRate = 48000.0;
    std::atomic<float>* semitones, * wetMix;
};
