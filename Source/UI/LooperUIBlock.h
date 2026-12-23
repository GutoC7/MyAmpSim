#pragma once
#include <JuceHeader.h>
#include <memory>
#include "../PluginProcessor.h"
#include "MidiKnob.h"

// CUSTOM LOOPER UI BLOCK
class LooperUIBlock : public juce::Component, public juce::Timer
{
public:
    LooperUIBlock(MyAmpSimAudioProcessor& p) : apvts(p.apvts), levelKnob(p, "loop_level")
    {
        // 1. Setup Custom Transport Buttons
        setupButton(btnStop, "STOP", juce::Colours::darkgrey);
        setupButton(btnRec, "REC", juce::Colours::darkred);
        setupButton(btnPlay, "PLAY", juce::Colours::darkgreen);
        setupButton(btnDub, "DUB", juce::Colours::orange);

        // 2. Setup Loop Volume Knob
        addAndMakeVisible(levelKnob);
        levelAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, "loop_level", levelKnob);

        startTimerHz(15); // Start the LED checking timer
    }

    void setupButton(juce::TextButton& btn, const juce::String& text, juce::Colour baseColor)
    {
        btn.setButtonText(text);
        btn.setColour(juce::TextButton::buttonColourId, baseColor.withAlpha(0.3f)); // Dim when off
        addAndMakeVisible(btn);

        // When clicked, safely write the new state integer into the APVTS database
        btn.onClick = [this, &btn, text] {
            int stateVal = 0;
            if (text == "REC") stateVal = 1;
            else if (text == "PLAY") stateVal = 2;
            else if (text == "DUB") stateVal = 3;

            // Convert the integer (0-3) into the 0.0-1.0 float format the DAW expects
            if (auto* p = apvts.getParameter("loop_state")) {
                p->setValueNotifyingHost(p->convertTo0to1((float)stateVal));
            }
            };
    }

    void timerCallback() override
    {
        // Read the current state from the Audio Thread
        int currentState = static_cast<int>(apvts.getRawParameterValue("loop_state")->load());

        // 1. Reset all buttons to dim background with WHITE text
        btnStop.setColour(juce::TextButton::buttonColourId, juce::Colours::darkgrey.withAlpha(0.3f));
        btnStop.setColour(juce::TextButton::textColourOffId, juce::Colours::white);

        btnRec.setColour(juce::TextButton::buttonColourId, juce::Colours::darkred.withAlpha(0.3f));
        btnRec.setColour(juce::TextButton::textColourOffId, juce::Colours::white);

        btnPlay.setColour(juce::TextButton::buttonColourId, juce::Colours::darkgreen.withAlpha(0.3f));
        btnPlay.setColour(juce::TextButton::textColourOffId, juce::Colours::white);

        btnDub.setColour(juce::TextButton::buttonColourId, juce::Colours::orange.withAlpha(0.3f));
        btnDub.setColour(juce::TextButton::textColourOffId, juce::Colours::white);

        // 2. Illuminate active state
        if (currentState == 0) {
            btnStop.setColour(juce::TextButton::buttonColourId, juce::Colours::white);
            btnStop.setColour(juce::TextButton::textColourOffId, juce::Colours::black);
        }
        else if (currentState == 1) {
            btnRec.setColour(juce::TextButton::buttonColourId, juce::Colours::red);
            btnRec.setColour(juce::TextButton::textColourOffId, juce::Colours::black);
        }
        else if (currentState == 2) {
            btnPlay.setColour(juce::TextButton::buttonColourId, juce::Colours::limegreen);
            btnPlay.setColour(juce::TextButton::textColourOffId, juce::Colours::black);
        }
        else if (currentState == 3) {
            btnDub.setColour(juce::TextButton::buttonColourId, juce::Colours::yellow);
            btnDub.setColour(juce::TextButton::textColourOffId, juce::Colours::black);
        }
    }

    void paint(juce::Graphics& g) override
    {
        // Draw the exact same physical pedal chassis as the standard blocks
        auto area = getLocalBounds().reduced(5);
        g.setColour(juce::Colours::black.withAlpha(0.6f));
        g.fillRoundedRectangle(area.translated(4, 5).toFloat(), 10.0f);

        juce::ColourGradient pedalGrad(juce::Colour(60, 65, 70), 0, 0,
            juce::Colour(20, 22, 25), 0, (float)area.getHeight(), false);
        g.setGradientFill(pedalGrad);
        g.fillRoundedRectangle(area.toFloat(), 10.0f);

        g.setColour(juce::Colours::grey.withAlpha(0.3f));
        g.drawRoundedRectangle(area.toFloat(), 10.0f, 1.5f);

        g.setColour(juce::Colours::white);
        g.setFont(juce::Font(16.0f, juce::Font::bold));
        g.drawText("Loop Vol", 430, 10, 100, 20, juce::Justification::centred);
    }

    void resized() override
    {
        // Draw big hardware transport buttons
        btnStop.setBounds(20, 40, 80, 60);
        btnRec.setBounds(110, 40, 80, 60);
        btnPlay.setBounds(200, 40, 80, 60);
        btnDub.setBounds(290, 40, 80, 60);

        levelKnob.setBounds(430, 30, 100, 100);
    }

private:
    juce::AudioProcessorValueTreeState& apvts;
    juce::TextButton btnStop, btnRec, btnPlay, btnDub;
    MidiKnob levelKnob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> levelAttach;
};
