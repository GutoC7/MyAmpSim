#pragma once
#include <JuceHeader.h>
#include <memory>
#include "../PluginProcessor.h"
#include "MidiKnob.h"
#include "PedalChassis.h"

// DYNAMIC UI FACTORY COMPONENT
// A pedal with any number of knobs in a row, and a menu at the end if it has one
class PedalUIBlock : public juce::Component
{
public:
    PedalUIBlock(MyAmpSimAudioProcessor& p,
        const juce::StringArray& knobIDs,
        const juce::String& menuID = {})
    {
        for (auto& id : knobIDs) {
            addAndMakeVisible(knobs.add(new MidiKnob(p, id)));
            labels.add(p.apvts.getParameter(id)->getName(100));
        }

        if (menuID.isNotEmpty()) {
            auto* choice = p.apvts.getParameter(menuID);
            menu.addItemList(choice->getAllValueStrings(), 1);
            addAndMakeVisible(menu);
            menuAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(p.apvts, menuID, menu);
            labels.add(choice->getName(100));
        }
    }

    void paint(juce::Graphics& g) override
    {
        paintPedalChassis(g, *this);

        g.setColour(juce::Colours::white);
        g.setFont(juce::Font(16.0f, juce::Font::bold));
        const int itemWidth = getWidth() / labels.size();
        for (int i = 0; i < labels.size(); ++i)
            g.drawText(labels[i], i * itemWidth, 15, itemWidth, 20, juce::Justification::centred);
    }

    void resized() override
    {
        // The knobs grow with the window, up to 120px, and sit in the middle of the chassis
        const int itemWidth = getWidth() / labels.size();
        const int knobSize = juce::jmin(itemWidth - 20, getHeight() - 60, 120);
        const int y = 35 + (getHeight() - 40 - knobSize) / 2;

        for (int i = 0; i < knobs.size(); ++i)
            knobs[i]->setBounds(i * itemWidth + (itemWidth - knobSize) / 2, y, knobSize, knobSize);

        if (menuAttachment != nullptr)
            menu.setBounds(knobs.size() * itemWidth + (itemWidth - 100) / 2, y + (knobSize / 2) - 15, 100, 30);
    }

private:
    juce::StringArray labels; // One for each knob, then the menu
    juce::OwnedArray<MidiKnob> knobs;
    juce::ComboBox menu;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> menuAttachment;
};
