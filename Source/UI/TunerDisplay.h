#pragma once
#include <JuceHeader.h>
#include <cmath>

// TUNER
// Dots show how far off the note is, and the arrow shows which way to turn the peg.
class TunerDisplay : public juce::Component
{
public:
    TunerDisplay() { setInterceptsMouseClicks(false, false); }

    // Called 30 times a second with the detected pitch (0 = none) and the raw input level
    void update(float hz, float inputPeak)
    {
        level = juce::jmax(inputPeak, level * 0.93f); // Falls slowly enough to read

        if (hz > 0.0f) {
            const float exactNote = 69.0f + 12.0f * std::log2(hz / 440.0f);

            // Stay on the current note until the pitch is clearly closer to another one
            if (note < 0 || std::abs(exactNote - (float)note) > 0.6f) {
                note = juce::roundToInt(exactNote);
                cents = (exactNote - (float)note) * 100.0f;
                inTune = false;
            }
            cents += ((exactNote - (float)note) * 100.0f - cents) * 0.25f;
            shownHz = hz;
            inTune = std::abs(cents) < (inTune ? 5.0f : 3.0f);
            framesSinceNote = 0;
        }
        else if (note >= 0 && ++framesSinceNote > 45) { // Keep the last reading for 1.5 seconds
            note = -1;
            inTune = false;
        }
        repaint();
    }

    int getNote() const { return note; }
    float getCents() const { return cents; }
    bool isInTune() const { return inTune; }

    void paint(juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat().reduced(1.0f);
        g.setColour(juce::Colours::black.withAlpha(0.85f));
        g.fillRoundedRectangle(area, 5.0f);
        g.setColour(juce::Colours::limegreen.withAlpha(0.5f));
        g.drawRoundedRectangle(area, 5.0f, 2.0f);
        area.reduce(6.0f, 4.0f);

        const bool hasNote = note >= 0;
        const auto colour = !hasNote ? juce::Colours::grey
            : inTune ? juce::Colours::limegreen
            : std::abs(cents) < 15.0f ? juce::Colours::yellow : juce::Colours::orangered;
        const float fade = framesSinceNote > 0 ? 0.5f : 1.0f; // Dimmed while holding the last note

        // 1. Note name, with an arrow on the side the pitch has to move from
        auto top = area.removeFromTop(34.0f);
        g.setColour(colour.withAlpha(fade));
        g.setFont(30.0f);
        g.drawText(hasNote ? juce::MidiMessage::getMidiNoteName(note, true, true, 4) : juce::String("--"), top, juce::Justification::centred);

        if (hasNote && !inTune) {
            const bool flat = cents < 0.0f;
            const auto box = (flat ? top.removeFromLeft(20.0f) : top.removeFromRight(20.0f)).withSizeKeepingCentre(16.0f, 18.0f);
            juce::Path arrow;
            if (flat) arrow.addTriangle(box.getBottomLeft(), box.getBottomRight(), { box.getCentreX(), box.getY() });
            else arrow.addTriangle(box.getTopLeft(), box.getTopRight(), { box.getCentreX(), box.getBottom() });
            g.fillPath(arrow);
        }

        // 2. Eleven dots, 10 cents apart. The middle one is in tune.
        auto dots = area.removeFromTop(16.0f);
        const int lit = !hasNote ? -1 : inTune ? 5 : juce::jlimit(0, 10, 5 + juce::roundToInt(cents / 10.0f));
        for (int i = 0; i < 11; ++i) {
            const float size = i == lit ? 10.0f : (i == 5 ? 7.0f : 4.0f);
            const auto dot = juce::Rectangle<float>(size, size).withCentre({ dots.getX() + dots.getWidth() * ((float)i + 0.5f) / 11.0f, dots.getCentreY() });
            g.setColour(i == lit ? colour.withAlpha(fade) : juce::Colours::white.withAlpha(0.25f));
            g.fillEllipse(dot);
        }

        // 3. What to do
        g.setFont(13.0f);
        g.setColour(colour.withAlpha(fade));
        const auto offset = juce::String(cents > 0.0f ? "+" : "") + juce::String(juce::roundToInt(cents)) + " ct";
        g.drawText(!hasNote ? juce::String("Play one string")
            : inTune ? "In tune  " + juce::String(shownHz, 1) + " Hz"
            : (cents < 0.0f ? "Tune up  " : "Tune down  ") + offset,
            area.removeFromTop(17.0f), juce::Justification::centred);

        // 4. Input level, so a weak signal is easy to spot
        const float db = juce::Decibels::gainToDecibels(level, -99.0f);
        const bool weak = db > -60.0f && db < -36.0f;
        g.setFont(12.0f);
        g.setColour(weak ? juce::Colours::orange : juce::Colours::lightgrey.withAlpha(0.8f));
        g.drawText(db <= -98.0f ? juce::String("No input") : "Input " + juce::String(juce::roundToInt(db)) + " dB" + (weak ? ", weak" : ""),
            area, juce::Justification::centred);
    }

private:
    int note = -1, framesSinceNote = 0;
    float cents = 0.0f, shownHz = 0.0f, level = 0.0f;
    bool inTune = false;
};
