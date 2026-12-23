#pragma once
#include <JuceHeader.h>

// The dark metal box behind every pedal
inline void paintPedalChassis(juce::Graphics& g, const juce::Component& pedal)
{
    const auto area = pedal.getLocalBounds().reduced(5);

    // 1. Drop shadow
    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.fillRoundedRectangle(area.translated(4, 5).toFloat(), 10.0f);

    // 2. Dark metallic body
    g.setGradientFill(juce::ColourGradient(juce::Colour(60, 65, 70), 0, 0,
        juce::Colour(20, 22, 25), 0, (float)area.getHeight(), false));
    g.fillRoundedRectangle(area.toFloat(), 10.0f);

    // 3. Chrome lip
    g.setColour(juce::Colours::grey.withAlpha(0.3f));
    g.drawRoundedRectangle(area.toFloat(), 10.0f, 1.5f);
}
