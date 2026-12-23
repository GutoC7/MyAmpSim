#pragma once
#include "PitchShifterPedal.h"

// --- OCTAVER ---
// A pitch shifter whose knob only stops at whole octaves (see oct_semi)
class OctaverPedal : public PitchShifterPedal
{
public:
    using PitchShifterPedal::PitchShifterPedal;
};
