#pragma once
#include <JuceHeader.h>
#include <atomic>
#include "PitchShifterPedal.h"

// --- PEDAL 15: OCTAVER ---
// An Octaver is mathematically identical to a Pitch Shifter, but locked to -12, +12, or -24 semitones
// Due to lazyness (SWE principles) just inherit from the Pitch Shifter and lock the parameters
class OctaverPedal : public PitchShifterPedal
{
public:
    OctaverPedal(std::atomic<float>* shiftSemi, std::atomic<float>* mix)
        : PitchShifterPedal(shiftSemi, mix) {
    }

    juce::String getName() const override { return "Octaver"; }
};
