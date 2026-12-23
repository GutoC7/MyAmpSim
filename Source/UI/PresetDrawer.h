#pragma once
#include <JuceHeader.h>
#include <functional>

// PRESET DRAWER (SLIDE-OUT BROWSER)
class PresetDrawer : public juce::Component, public juce::ListBoxModel
{
public:
    PresetDrawer(juce::File directory, std::function<void(const juce::File&)> onLoadFile)
        : presetDir(directory), loadCallback(onLoadFile)
    {
        addAndMakeVisible(presetList);
        presetList.setModel(this);
        presetList.setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        presetList.setRowHeight(35);

        refreshPresets();
    }

    void refreshPresets()
    {
        // Scan the directory for all .xml files and populate the array
        presetFiles = presetDir.findChildFiles(juce::File::findFiles, false, "*.xml");
        juce::File::NaturalFileComparator byName(false);
        presetFiles.sort(byName); // Windows lists files by name, but macOS lists them in any order
        presetList.updateContent();
    }

    // --- ListBoxModel Overrides ---
    int getNumRows() override { return presetFiles.size(); }

    void paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected) override
    {
        if (rowIsSelected) g.fillAll(juce::Colours::dodgerblue.withAlpha(0.4f));

        g.setColour(juce::Colours::white);
        g.setFont(16.0f);

        // Draw the filename without the .xml extension
        juce::String presetName = presetFiles[rowNumber].getFileNameWithoutExtension();
        g.drawText(presetName, 15, 0, width - 20, height, juce::Justification::centredLeft, true);
    }

    void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override
    {
        if (loadCallback) {
            loadCallback(presetFiles[row]); // Silently load the preset!
        }
    }

    void paint(juce::Graphics& g) override
    {
        // Draw a dark, semi-transparent glass panel background
        g.fillAll(juce::Colours::black.withAlpha(0.85f));
        g.setColour(juce::Colours::darkgrey);
        g.drawRect(getLocalBounds(), 2.0f);

        g.setColour(juce::Colours::cyan);
        g.setFont(juce::Font(20.0f, juce::Font::bold));
        g.drawText("PRESET LIBRARY", 0, 10, getWidth(), 30, juce::Justification::centred);
        g.drawLine(20, 45, getWidth() - 20, 45, 1.0f);
    }

    void resized() override
    {
        presetList.setBounds(10, 55, getWidth() - 20, getHeight() - 65);
    }

private:
    juce::ListBox presetList;
    juce::File presetDir;
    juce::Array<juce::File> presetFiles;
    std::function<void(const juce::File&)> loadCallback;
};
