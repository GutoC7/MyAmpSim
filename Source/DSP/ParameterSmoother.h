#pragma once
#include <cmath>

class ParameterSmoother
{
public:
    ParameterSmoother() = default;
    void reset(double sampleRate, double smoothingTimeInSeconds)
    {
        if (smoothingTimeInSeconds <= 0.0) coeff = 1.0;
        else coeff = 1.0 - std::exp(-1.0 / (smoothingTimeInSeconds * sampleRate));
        currentValue = targetValue;
    }
    void setTargetValue(float target) { targetValue = target; }
    float getNextValue()
    {
        currentValue += (targetValue - currentValue) * coeff;
        return (float)currentValue;
    }
    float getCurrentValue() const { return (float)currentValue; }
    void setCurrentAndTarget(float val) { currentValue = val; targetValue = val; }
private:
    // doubles: with floats it stops just short of the target
    double currentValue = 0.0;
    double targetValue = 0.0;
    double coeff = 1.0;
};
