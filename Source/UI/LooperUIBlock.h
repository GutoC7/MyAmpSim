#pragma once
#include <JuceHeader.h>
#include "../PluginProcessor.h"
#include "MidiKnob.h"
#include "PedalChassis.h"

// CUSTOM LOOPER UI BLOCK
class LooperUIBlock : public juce::Component, private juce::Timer
{
public:
    explicit LooperUIBlock(MyAmpSimAudioProcessor& p) : state(*p.apvts.getParameter("loop_state")), levelKnob(p, "loop_level")
    {
        for (int i = 0; i < numStates; ++i) {
            buttons[i].setButtonText(looks[i].name);
            buttons[i].onClick = [this, i] { state.setValueNotifyingHost(state.convertTo0to1((float)i)); };
            addAndMakeVisible(buttons[i]);
        }
        addAndMakeVisible(levelKnob);

        timerCallback();
        startTimerHz(15); // The state also changes from the DAW, so keep checking which button to light
    }

    void paint(juce::Graphics& g) override
    {
        paintPedalChassis(g, *this);

        g.setColour(juce::Colours::white);
        g.setFont(juce::Font(16.0f, juce::Font::bold));
        g.drawText("Loop Vol", 430, 10, 100, 20, juce::Justification::centred);
    }

    void resized() override
    {
        for (int i = 0; i < numStates; ++i) buttons[i].setBounds(20 + i * 90, 40, 80, 60);
        levelKnob.setBounds(430, 30, 100, 100);
    }

private:
    static constexpr int numStates = 4;
    struct Look { const char* name; juce::Colour idle, lit; };

    // In the order of the loop_state choices
    const Look looks[numStates] = {
        { "STOP", juce::Colours::darkgrey, juce::Colours::white },
        { "REC", juce::Colours::darkred, juce::Colours::red },
        { "PLAY", juce::Colours::darkgreen, juce::Colours::limegreen },
        { "DUB", juce::Colours::orange, juce::Colours::yellow }
    };

    void timerCallback() override
    {
        const int current = juce::roundToInt(state.convertFrom0to1(state.getValue()));
        for (int i = 0; i < numStates; ++i) {
            const bool isLit = i == current;
            buttons[i].setColour(juce::TextButton::buttonColourId, isLit ? looks[i].lit : looks[i].idle.withAlpha(0.3f));
            buttons[i].setColour(juce::TextButton::textColourOffId, isLit ? juce::Colours::black : juce::Colours::white);
        }
    }

    juce::RangedAudioParameter& state;
    juce::TextButton buttons[numStates];
    MidiKnob levelKnob;
};
