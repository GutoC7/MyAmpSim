#pragma once
#include <JuceHeader.h>
#include <atomic>
#include "../DSP/AmpModel.h"
#include "../DSP/MultiDistortion.h"
#include "../DSP/ParameterSmoother.h"
#include "AudioEffect.h"

// --- PEDAL 1: MULTI-DISTORTION (Upgraded with 4x Oversampling) ---
class DistortionPedal : public AudioEffect
{
public:
    DistortionPedal(std::atomic<float>* driveParam, std::atomic<float>* typeParam)
        : drive(driveParam), distType(typeParam),
        // 2 channels, factor 2 = 4x oversampling, high quality filter, use integer latency
        oversampler(2, 2, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true)
    {
    }

    void prepare(double sampleRate, int samplesPerBlock) override
    {
        // The oversampler needs to know the block size to allocate memory safely
        oversampler.initProcessing(static_cast<size_t>(samplesPerBlock));
        oversampler.reset();

        // Bypassed audio is delayed by the same amount, so the latency reported to the DAW is always true
        latencySamples = juce::roundToInt(oversampler.getLatencyInSamples());
        dryDelay.setSize(2, juce::jmax(1, latencySamples));
        dryDelay.clear();
        dryDelayPos = 0;
        wasBypassed = true;
        const double oversampledRate = sampleRate * (double)oversampler.getOversamplingFactor();
        smoothDrive.reset(oversampledRate, 0.01);
        amp.prepare(oversampledRate);
        lastType = -1;
    }

    int getLatencySamples() const override { return latencySamples; }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        const bool bypassed = isBypassed && isBypassed->load() > 0.5f;
        processDryDelay(buffer, bypassed);

        if (bypassed) {
            wasBypassed = true;
            return;
        }

        if (wasBypassed) {
            lastType = -1;
            oversampler.reset(); // Drop stale audio left in the filters from before the bypass
            smoothDrive.setCurrentAndTarget(drive->load());
            wasBypassed = false;
        }

        smoothDrive.setTargetValue(drive->load());
        int currentType = static_cast<int>(distType->load()); // 0=Tube, 1=OD, 2=Fuzz, 3=British Amp, 4=High Gain

        const bool isAmp = currentType >= 3;
        if (currentType != lastType) {
            lastType = currentType;
            amp.setVoice(currentType == 4 ? AmpModel::Voice::highGain : AmpModel::Voice::british);
            amp.reset();
            ampDrive = -1.0f; // Each amp has its own gain range
        }

        // 1. UPSAMPLE: Convert the buffer to an AudioBlock, then upsample to 4x (e.g., 192kHz)
        juce::dsp::AudioBlock<float> block(buffer);
        juce::dsp::AudioBlock<float> upsampledBlock = oversampler.processSamplesUp(block);

        // 2. PROCESS AUDIO AT ULTRA-HIGH RESOLUTION
        for (size_t i = 0; i < upsampledBlock.getNumSamples(); ++i)
        {
            const float currentDrive = smoothDrive.getNextValue();
            if (isAmp && currentDrive != ampDrive) {
                ampDrive = currentDrive;
                ampGain = amp.getInputGain(currentDrive);
            }
            for (size_t channel = 0; channel < upsampledBlock.getNumChannels(); ++channel)
            {
                // Uses the exact same MultiDistortion logic, just running at 4x the speed
                auto& sample = upsampledBlock.getChannelPointer(channel)[i];
                sample = isAmp ? amp.process((int)channel, sample, ampGain)
                               : MultiDistortion::process(sample, currentDrive, currentType);
            }
        }

        // 3. DOWNSAMPLE: Filter out the high-frequency garbage and return to original sample rate
        oversampler.processSamplesDown(block);
    }

    juce::String getName() const override { return "Distortion"; }

private:
    std::atomic<float>* drive;
    std::atomic<float>* distType;
    ParameterSmoother smoothDrive;
    AmpModel amp;
    float ampDrive = -1.0f, ampGain = 1.0f;
    int lastType = -1;
    juce::dsp::Oversampling<float> oversampler;

    juce::AudioBuffer<float> dryDelay;
    int dryDelayPos = 0, latencySamples = 0;
    bool wasBypassed = true;

    // Keeps the delay fed at all times, and only replaces the audio when the pedal is bypassed
    void processDryDelay(juce::AudioBuffer<float>& buffer, bool replaceOutput)
    {
        if (latencySamples <= 0) return;

        int pos = dryDelayPos;
        for (int channel = 0; channel < juce::jmin(2, buffer.getNumChannels()); ++channel)
        {
            auto* data = buffer.getWritePointer(channel);
            auto* delayData = dryDelay.getWritePointer(channel);
            pos = dryDelayPos;

            for (int i = 0; i < buffer.getNumSamples(); ++i)
            {
                float delayed = delayData[pos];
                delayData[pos] = data[i];
                if (replaceOutput) data[i] = delayed;
                if (++pos >= latencySamples) pos = 0;
            }
        }
        dryDelayPos = pos;
    }
};
