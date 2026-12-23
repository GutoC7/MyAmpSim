#pragma once
#include <JuceHeader.h>
#include <atomic>
#include "AudioEffect.h"

// --- THE AUDIO LOOPER ---
class LooperPedal : public AudioEffect
{
public:
    LooperPedal(std::atomic<float>* stateParam, std::atomic<float>* levelParam)
        : state(stateParam), level(levelParam) {
    }

    void prepare(double sampleRate, int) override
    {
        // Room for 60 seconds of stereo (about 23 MB at 48 kHz)
        looperBuffer.setSize(numChannels, static_cast<int>(sampleRate * 60.0));
        looperBuffer.clear();
        writePos = readPos = loopLength = 0;
        lastState = stop;
    }

    void process(juce::AudioBuffer<float>& buffer) override
    {
        if (isOff()) return;

        const int currentState = static_cast<int>(state->load());
        if (currentState != lastState) changeState(currentState);

        const float currentLevel = level->load();
        auto* const* data = buffer.getArrayOfWritePointers();
        auto* const* loop = looperBuffer.getArrayOfWritePointers();

        if (currentState == record)
        {
            // When the 60 seconds are full, the rest is not recorded
            const int numToRecord = juce::jmin(buffer.getNumSamples(), looperBuffer.getNumSamples() - writePos);
            for (int channel = 0; channel < numChannels; ++channel)
                looperBuffer.copyFrom(channel, writePos, buffer, channel, 0, numToRecord);
            writePos += numToRecord;
        }
        else if (currentState != stop && loopLength > 0) // Play or dub: the loop is added to what you play
        {
            for (int i = 0; i < buffer.getNumSamples(); ++i)
            {
                for (int channel = 0; channel < numChannels; ++channel) {
                    if (currentState == dub) loop[channel][readPos] += data[channel][i];
                    data[channel][i] += loop[channel][readPos] * currentLevel;
                }
                if (++readPos >= loopLength) readPos = 0;
            }
        }
    }

private:
    enum State { stop, record, play, dub }; // In the order of the loop_state choices

    void changeState(int newState)
    {
        if (newState == record) {
            // No need to erase the old loop: it gets overwritten, and playback never reads past loopLength
            writePos = 0;
            loopLength = 0;
        }
        else if (lastState == record) { // Even straight to Stop: lock in the total loop length
            loopLength = writePos;
            readPos = 0;
        }
        if (newState == stop) readPos = 0;
        lastState = newState;
    }

    juce::AudioBuffer<float> looperBuffer;
    int writePos = 0, readPos = 0, loopLength = 0, lastState = stop;
    std::atomic<float>* state, * level;
};
