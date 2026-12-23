#pragma once
#include <algorithm>
#include <cmath>

class SimpleOscillator
{
public:
    SimpleOscillator() = default;

    // type: 0 = Sine, 1 = Square, 2 = Saw
    float process(float sampleRate, float frequency, int type = 0)
    {
        if (frequency <= 0.0f) return 0.0f;

        float phaseIncrement = 6.28318530718f * frequency / sampleRate;
        currentPhase += phaseIncrement;
        if (currentPhase > 6.28318530718f) currentPhase -= 6.28318530718f;

        if (type == 0) return std::sin(currentPhase);

        // Square and saw jump, and a bare jump adds harsh tones that are not in the note (aliasing).
        // PolyBLEP rounds off the two samples around each jump to remove most of them.
        const float t = currentPhase / 6.28318530718f; // 0 to 1
        const float dt = std::min(frequency / sampleRate, 0.5f);
        if (type == 1) return (t < 0.5f ? 1.0f : -1.0f) + polyBlep(t, dt) - polyBlep(t < 0.5f ? t + 0.5f : t - 0.5f, dt);
        return (2.0f * t) - 1.0f - polyBlep(t, dt); // Sawtooth
    }
    void reset() { currentPhase = 0.0f; }
private:
    static float polyBlep(float t, float dt)
    {
        if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
        if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
        return 0.0f;
    }

    float currentPhase = 0.0f;
};
