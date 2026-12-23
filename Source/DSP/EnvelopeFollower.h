#pragma once
#include <cmath>

class EnvelopeFollower
{
public:
    float process(float sample, float attackMs, float releaseMs, float sampleRate)
    {
        float absSample = std::abs(sample);
        float attackCoef = std::exp(-1.0f / (attackMs * 0.001f * sampleRate));
        float releaseCoef = std::exp(-1.0f / (releaseMs * 0.001f * sampleRate));

        if (absSample > envelope)
            envelope = attackCoef * envelope + (1.0f - attackCoef) * absSample;
        else
            envelope = releaseCoef * envelope + (1.0f - releaseCoef) * absSample;

        return envelope;
    }
private:
    float envelope = 0.0f;
};
