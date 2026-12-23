#pragma once
#include <JuceHeader.h>

// One set of filter coefficients for both channels.
// To change it on the audio thread, assign ArrayCoefficients to *state: unlike Coefficients, they need no memory.
using StereoFilter = juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>, juce::dsp::IIR::Coefficients<float>>;
