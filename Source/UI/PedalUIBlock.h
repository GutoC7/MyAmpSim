#pragma once
#include <JuceHeader.h>
#include <memory>
#include "../PluginProcessor.h"
#include "MidiKnob.h"

// DYNAMIC UI FACTORY COMPONENT
class PedalUIBlock : public juce::Component
{
public:
    PedalUIBlock(MyAmpSimAudioProcessor& p,
        const juce::StringArray& sIDs,
        const juce::String& cID = "",
        const juce::StringArray& comboItems = {})
        : processor(p), sliderIDs(sIDs), comboID(cID)
    {
        // 1. Generate Sliders dynamically
        for (auto& id : sliderIDs) {
            auto* slider = new MidiKnob(processor, id);
            addAndMakeVisible(slider);
            sliders.add(slider);

            // Attach securely to the audio processor database
            sliderAttachments.add(new juce::AudioProcessorValueTreeState::SliderAttachment(processor.apvts, id, *slider));
        }

        // 2. Generate ComboBox dynamically (if a comboID was provided)
        if (comboID.isNotEmpty()) {
            comboBox.addItemList(comboItems, 1);
            addAndMakeVisible(comboBox);
            comboAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(processor.apvts, comboID, comboBox);
        }
    }

    void paint(juce::Graphics& g) override
    {
        auto area = getLocalBounds().reduced(5);

        // 1. Enclosure Drop Shadow
        g.setColour(juce::Colours::black.withAlpha(0.6f));
        g.fillRoundedRectangle(area.translated(4, 5).toFloat(), 10.0f);

        // 2. Dark Metallic Chassis 
        juce::ColourGradient pedalGrad(juce::Colour(60, 65, 70), 0, 0,
            juce::Colour(20, 22, 25), 0, (float)area.getHeight(), false);
        g.setGradientFill(pedalGrad);
        g.fillRoundedRectangle(area.toFloat(), 10.0f);

        // 3. Inner Chrome Lip
        g.setColour(juce::Colours::grey.withAlpha(0.3f));
        g.drawRoundedRectangle(area.toFloat(), 10.0f, 1.5f);

        g.setColour(juce::Colours::white);
        g.setFont(juce::Font(16.0f, juce::Font::bold));

        // Edge Case: Cabinet Simulator
        if (sliderIDs.isEmpty() && comboID.isEmpty()) {
            g.drawText("Cabinet IR Loaded. No parameters to edit.", 20, 20, getWidth() - 40, 20, juce::Justification::centredLeft);
            return;
        }

        // 4. Draw Labels (DYNAMICALLY SPACED)
        int numItems = sliderIDs.size() + (comboID.isNotEmpty() ? 1 : 0);
        if (numItems > 0) {
            int itemWidth = getWidth() / numItems;
            int x = 0;

            for (auto& id : sliderIDs) {
                juce::String name = processor.apvts.getParameter(id)->getName(100);
                g.drawText(name, x, 15, itemWidth, 20, juce::Justification::centred);
                x += itemWidth;
            }
            if (comboID.isNotEmpty()) {
                juce::String name = processor.apvts.getParameter(comboID)->getName(100);
                g.drawText(name, x, 15, itemWidth, 20, juce::Justification::centred);
            }
        }
    }

    void resized() override
    {
        int numItems = sliders.size() + (comboID.isNotEmpty() ? 1 : 0);
        if (numItems == 0) return;

        int itemWidth = getWidth() / numItems;

        // Dynamically scale the knob size based on the window, but cap it at 120px
        int knobSize = juce::jmin(itemWidth - 20, getHeight() - 60);
        knobSize = juce::jmin(knobSize, 120);

        // Center the knobs vertically inside the chassis
        int yOffset = 35 + (getHeight() - 40 - knobSize) / 2;

        int x = 0;
        for (auto* slider : sliders) {
            slider->setBounds(x + (itemWidth - knobSize) / 2, yOffset, knobSize, knobSize);
            x += itemWidth;
        }

        if (comboID.isNotEmpty()) {
            comboBox.setBounds(x + (itemWidth - 100) / 2, yOffset + (knobSize / 2) - 15, 100, 30);
        }
    }

private:
    MyAmpSimAudioProcessor& processor;
    juce::StringArray sliderIDs;
    juce::String comboID;

    juce::OwnedArray<juce::Slider> sliders;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::SliderAttachment> sliderAttachments;

    juce::ComboBox comboBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> comboAttachment;
};
