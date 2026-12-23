#pragma once
#include <algorithm>
#include <cmath>

// --- GUITAR AMPS: two or three tube stages with filters in between ---
// Real amps cut the bass before they distort and tame the treble afterwards, which keeps palm mutes tight and leads smooth.
// Follows the sound of cranked Marshall and Mesa/Boogie amps, but is not a circuit simulation.
class AmpModel
{
public:
    enum class Voice { british, highGain };

    void prepare(double newSampleRate)
    {
        sampleRate = newSampleRate;
        reset();
    }

    void reset()
    {
        for (auto& c : channels) c = {};
    }

    void setVoice(Voice newVoice)
    {
        voice = newVoice;
        const bool high = voice == Voice::highGain;
        inputCut = lowPassCoefficient(high ? 220.0 : 110.0);
        bright = lowPassCoefficient(1500.0);
        stageCut = lowPassCoefficient(high ? 90.0 : 60.0);
        stageSmooth = lowPassCoefficient(high ? 7000.0 : 9000.0);
        thump = lowPassCoefficient(140.0);
        dcCut = lowPassCoefficient(15.0);
    }

    // The gain for a Drive setting of 1 to 100. Even steps in dB, so the whole knob is useful.
    float getInputGain(float drive) const
    {
        const float amount = std::clamp(drive * 0.01f, 0.0f, 1.0f);
        const float dB = voice == Voice::highGain ? 6.0f + 40.0f * amount : 2.0f + 38.0f * amount;
        return std::pow(10.0f, dB * 0.05f);
    }

    float process(int channel, float input, float inputGain)
    {
        auto& c = channels[channel];
        const bool high = voice == Voice::highGain;

        // Less bass and a little more treble going in
        float x = input - c.inputCut.lowPass(input, inputCut);
        x += (high ? 0.5f : 0.8f) * (x - c.bright.lowPass(x, bright));

        // Stage 1 clips one side earlier than the other, like a tube
        x = tube(x * inputGain);
        x -= c.stage1Cut.lowPass(x, stageCut);
        x = c.stage1Smooth.lowPass(x, stageSmooth);

        if (high) {
            x = tube(-3.5f * x);
            x -= c.stage2Cut.lowPass(x, stageCut);
            x = c.stage2Smooth.lowPass(x, stageSmooth);
        }

        // The power stage clips both sides evenly
        x = std::tanh(1.8f * x);
        x += (high ? 0.9f : 0.4f) * c.thump.lowPass(x, thump); // The bass removed at the input, now undistorted
        return 0.8f * (x - c.dcCut.lowPass(x, dcCut));
    }

private:
    struct OnePole
    {
        float value = 0.0f;
        float lowPass(float x, float coefficient) { return value += coefficient * (x - value); }
    };

    struct Channel { OnePole inputCut, bright, stage1Cut, stage1Smooth, stage2Cut, stage2Smooth, thump, dcCut; };

    static float tube(float x)
    {
        constexpr float bias = 0.25f, atRest = 0.24491866f; // tanh(bias)
        return std::tanh(x + bias) - atRest;
    }

    float lowPassCoefficient(double frequency) const
    {
        return (float)(1.0 - std::exp(-6.283185307179586 * frequency / sampleRate));
    }

    Channel channels[2];
    Voice voice = Voice::british;
    double sampleRate = 192000.0;
    float inputCut = 0.0f, bright = 0.0f, stageCut = 0.0f, stageSmooth = 0.0f, thump = 0.0f, dcCut = 0.0f;
};
