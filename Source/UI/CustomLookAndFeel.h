#pragma once
#include <JuceHeader.h>
#include <cmath>

// CUSTOM 3D GRAPHICS ENGINE
class CustomLookAndFeel : public juce::LookAndFeel_V4
{
public:
    CustomLookAndFeel()
    {
        // Make the text box beneath the knob transparent with white text
        setColour(juce::Slider::textBoxTextColourId, juce::Colours::white);
        setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
        float sliderPos, const float rotaryStartAngle,
        const float rotaryEndAngle, juce::Slider& slider) override
    {
        auto radius = (float)juce::jmin(width / 2, height / 2) - 4.0f;
        auto centreX = (float)x + (float)width * 0.5f;
        auto centreY = (float)y + (float)height * 0.5f;
        auto rx = centreX - radius;
        auto ry = centreY - radius;
        auto rw = radius * 2.0f;
        auto angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

        // 1. Drop Shadow
        g.setColour(juce::Colours::black.withAlpha(0.6f));
        g.fillEllipse(rx + 2.0f, ry + 4.0f, rw, rw);

        // 2. Metallic Base Ring 
        juce::ColourGradient baseGrad(juce::Colour(180, 180, 180), centreX, ry,
            juce::Colour(60, 60, 60), centreX, ry + rw, false);
        g.setGradientFill(baseGrad);
        g.fillEllipse(rx, ry, rw, rw);

        // 3. Dark Rubber Grip 
        auto gripRadius = radius - 3.0f;
        juce::ColourGradient gripGrad(juce::Colour(40, 40, 40), centreX, centreY - gripRadius,
            juce::Colour(10, 10, 10), centreX, centreY + gripRadius, false);
        g.setGradientFill(gripGrad);
        g.fillEllipse(centreX - gripRadius, centreY - gripRadius, gripRadius * 2.0f, gripRadius * 2.0f);

        // 4. Glowing Cyan Indicator Line
        juce::Path p;
        auto pointerLength = radius * 0.55f;
        auto pointerThickness = 3.0f;
        p.addRoundedRectangle(-pointerThickness * 0.5f, -radius + 5.0f, pointerThickness, pointerLength, 1.5f);
        p.applyTransform(juce::AffineTransform::rotation(angle).translated(centreX, centreY));

        g.setColour(juce::Colours::cyan);
        g.fillPath(p);

        // 5. LED Bloom/Glow on the tip
        g.setColour(juce::Colours::cyan.withAlpha(0.4f));
        g.fillEllipse(centreX + std::sin(angle) * (radius - 9.0f) - 4.0f,
            centreY - std::cos(angle) * (radius - 9.0f) - 4.0f, 8.0f, 8.0f);
    }
};
