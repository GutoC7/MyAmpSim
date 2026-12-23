#pragma once
#include <cmath>

class MultiDistortion
{
public:
    static float process(float input, float drive, int type)
    {
        float x = input * drive;

        if (type == 0) // 1. TUBE: Smooth analog clipping
            return std::tanh(x);

        if (type == 1) // 2. OVERDRIVE: Asymmetrical clipping (tube-amp style)
            return x > 0 ? std::tanh(x) : (std::exp(x) - 1.0f);

        if (type == 2) // 3. FUZZ: Brutal, square-wave hard clipping
            return x > 0.1f ? 1.0f : (x < -0.1f ? -1.0f : x * 10.0f);

        return x;
    }
};
