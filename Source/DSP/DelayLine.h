#pragma once
#include <algorithm>
#include <vector>

class DelayLine
{
public:
    DelayLine() { buffer.resize(96000, 0.0f); }

    void prepare(double sampleRate)
    {
        if (buffer.size() < 2 * sampleRate) buffer.resize((int)(2 * sampleRate));
        std::fill(buffer.begin(), buffer.end(), 0.0f);
        writeIndex = 0;
    }

    float process(float inputSample, float feedbackAmount, float delayTimeSeconds, float sampleRate)
    {
        float delaySamples = delayTimeSeconds * sampleRate;
        float readIndex = (float)writeIndex - delaySamples;
        if (readIndex < 0.0f) readIndex += buffer.size();

        int cleanReadIndex = (int)readIndex;
        if (cleanReadIndex >= (int)buffer.size()) cleanReadIndex = 0; // Float rounding can land exactly on the end
        float delayedSample = buffer[cleanReadIndex];

        buffer[writeIndex] = inputSample + (delayedSample * feedbackAmount);

        writeIndex++;
        if (writeIndex >= buffer.size()) writeIndex = 0;

        return delayedSample;
    }
private:
    std::vector<float> buffer;
    int writeIndex = 0;
};
