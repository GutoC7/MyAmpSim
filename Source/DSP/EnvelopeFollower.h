#pragma once
#include <cmath>

// Follows how loud the signal is
class EnvelopeFollower
{
public:
    void prepare(double sampleRate, float attackMs, float releaseMs)
    {
        attackCoef = std::exp(-1.0f / (attackMs * 0.001f * (float)sampleRate));
        releaseCoef = std::exp(-1.0f / (releaseMs * 0.001f * (float)sampleRate));
    }

    float process(float sample)
    {
        const float level = std::abs(sample);
        const float coef = level > envelope ? attackCoef : releaseCoef;
        envelope = coef * envelope + (1.0f - coef) * level;
        return envelope;
    }

private:
    float attackCoef = 0.0f, releaseCoef = 0.0f, envelope = 0.0f;
};
