#pragma once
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
        if (type == 1) return currentPhase < 3.14159265359f ? 1.0f : -1.0f;
        return (currentPhase / 3.14159265359f) - 1.0f; // Sawtooth
    }
    void reset() { currentPhase = 0.0f; }
private:
    float currentPhase = 0.0f;
};
