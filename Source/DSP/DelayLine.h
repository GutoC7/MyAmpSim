#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

class DelayLine
{
public:
    void prepare(double newSampleRate, double maxDelaySeconds)
    {
        sampleRate = newSampleRate;
        buffer.assign((size_t)std::ceil(maxDelaySeconds * sampleRate) + 4, 0.0f); // 4 more for the curve in process()
        writeIndex = 0;
    }

    // Returns the delayed sample, and feeds some of it back in
    float process(float inputSample, float feedbackAmount, float delayTimeSeconds)
    {
        // The delay is rarely a whole number of samples, so draw a smooth curve through the four samples around it.
        // (doubles: a float runs out of precision this far into the buffer)
        const int size = (int)buffer.size();
        const double delaySamples = std::clamp(delayTimeSeconds * sampleRate, 2.0, size - 3.0);
        const int wholeSamples = (int)delaySamples;
        const float t = (float)(delaySamples - wholeSamples);

        const auto samplesAgo = [&](int n) { const int i = writeIndex - n; return buffer[(size_t)(i < 0 ? i + size : i)]; };
        const float a = samplesAgo(wholeSamples - 1), b = samplesAgo(wholeSamples);
        const float c = samplesAgo(wholeSamples + 1), d = samplesAgo(wholeSamples + 2);
        const float delayedSample = b + 0.5f * t * (c - a + t * (2.0f * a - 5.0f * b + 4.0f * c - d + t * (3.0f * (b - c) + d - a)));

        buffer[(size_t)writeIndex] = inputSample + (delayedSample * feedbackAmount);
        if (++writeIndex >= size) writeIndex = 0;

        return delayedSample;
    }

private:
    std::vector<float> buffer;
    int writeIndex = 0;
    double sampleRate = 48000.0;
};
