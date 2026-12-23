#pragma once
#include <cmath>

class ParameterSmoother
{
public:
    ParameterSmoother() = default;
    void reset(double sampleRate, double smoothingTimeInSeconds)
    {
        if (smoothingTimeInSeconds <= 0.0) coeff = 1.0f;
        else coeff = 1.0f - std::exp(-1.0f / (smoothingTimeInSeconds * sampleRate));
        currentValue = targetValue;
    }
    void setTargetValue(float target) { targetValue = target; }
    float getNextValue()
    {
        currentValue += (targetValue - currentValue) * coeff;
        return currentValue;
    }
    void setCurrentAndTarget(float val) { currentValue = val; targetValue = val; }
private:
    float currentValue = 0.0f;
    float targetValue = 0.0f;
    float coeff = 1.0f;
};
