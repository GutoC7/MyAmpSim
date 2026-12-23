#pragma once
#include <JuceHeader.h>
#include <atomic>
#include <cmath>
#include "../DSP/DelayLine.h"
#include "../DSP/ParameterSmoother.h"
#include "AudioEffect.h"

// --- DELAY ---
class DelayPedal : public AudioEffect
{
public:
    DelayPedal(std::atomic<float>* timeParam, std::atomic<float>* feedParam, std::atomic<float>* mixParam)
        : time(timeParam), feed(feedParam), mix(mixParam) {
    }

    void prepare(double sampleRate, int) override
    {
        currentSampleRate = sampleRate;
        for (auto& line : delayLines) line.prepare(sampleRate, maxDelaySeconds);
        smoothDelayTime.reset(sampleRate, 0.05);
        smoothDelayTime.setCurrentAndTarget(getTargetTime());
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isOff()) return;

        smoothDelayTime.setTargetValue(getTargetTime());
        const float currentFeed = feed->load();
        const float currentMix = mix->load();

        auto* const* data = buffer.getArrayOfWritePointers();
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const float smoothTime = smoothDelayTime.getNextValue();
            for (int channel = 0; channel < numChannels; ++channel) {
                auto& sample = data[channel][i];
                sample += delayLines[channel].process(sample, currentFeed, smoothTime) * currentMix;
            }
        }
    }

private:
    static constexpr double maxDelaySeconds = 1.0; // Matches the top of the delay_time range

    // Rests on a whole number of samples, where reading the delay loses no treble
    float getTargetTime() const { return (float)(std::round(time->load() * currentSampleRate) / currentSampleRate); }

    DelayLine delayLines[numChannels];
    ParameterSmoother smoothDelayTime;
    std::atomic<float>* time, * feed, * mix;
    double currentSampleRate = 48000.0;
};
