#pragma once
#include <JuceHeader.h>
#include <memory>
#include "BinaryData.h"
#include "../PluginProcessor.h"

// CUSTOM CABINET UI BLOCK
class CabinetUIBlock : public juce::Component
{
public:
    CabinetUIBlock(MyAmpSimAudioProcessor& p) : processor(p)
    {
        // 1. The Custom User File Button
        addAndMakeVisible(btnLoadIR);
        btnLoadIR.setButtonText("LOAD CUSTOM .WAV");
        btnLoadIR.setColour(juce::TextButton::buttonColourId, juce::Colours::darkorange);

        btnLoadIR.onClick = [this] {
            fileChooser = std::make_unique<juce::FileChooser>("Select IR (.wav)", juce::File::getSpecialLocation(juce::File::userDesktopDirectory), "*.wav");
            fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [this](const juce::FileChooser& fc) {
                    if (fc.getResult().existsAsFile()) {
                        processor.undoHistory.perform("Cabinet", [&] { processor.loadCabinetIR(fc.getResult()); });
                        refresh();
                    }
                });
            };

        // 2. The Built-in Factory Dropdown
        addAndMakeVisible(factorySelector);
        factorySelector.setTextWhenNothingSelected("Select Factory Cabinet...");

        // DYNAMIC UI: Automatically populate the menu using the embedded filenames
        for (int i = 0; i < BinaryData::namedResourceListSize; ++i) {
            // JUCE ComboBox IDs must start at 1, so we use i + 1
            factorySelector.addItem(BinaryData::originalFilenames[i], i + 1);
        }

        factorySelector.onChange = [this] {
            // Convert the ComboBox ID (starts at 1) back to the Array Index (starts at 0)
            processor.undoHistory.perform("Cabinet", [&] { processor.loadBuiltInIR(factorySelector.getSelectedId() - 1); });
            refresh();
            };

        refresh();
    }

    // Shows the cabinet the audio engine is really using
    void refresh()
    {
        shownVersion = processor.cabinetVersion.load();
        const auto cabinet = processor.getCabinetInfo();
        using Source = MyAmpSimAudioProcessor::CabinetSource;

        factorySelector.setSelectedId(cabinet.source == Source::factory ? MyAmpSimAudioProcessor::findFactoryCabinet(cabinet.name) + 1 : 0,
            juce::dontSendNotification);

        // Taken apart by hand, because the path may come from another operating system
        const auto fileName = cabinet.name.fromLastOccurrenceOf("/", false, false).fromLastOccurrenceOf("\\", false, false);
        if (cabinet.source == Source::none) irName = "No cabinet loaded (sound passes through)";
        else if (cabinet.missing) irName = "File not found: " + fileName;
        else irName = (cabinet.source == Source::factory ? "Loaded: Factory: " : "Loaded: ") + fileName;
        repaint();
    }

    void refreshIfChanged()
    {
        if (shownVersion != processor.cabinetVersion.load()) refresh();
    }

    void paint(juce::Graphics& g) override
    {
        auto area = getLocalBounds().reduced(5);
        g.setColour(juce::Colours::black.withAlpha(0.6f));
        g.fillRoundedRectangle(area.translated(4, 5).toFloat(), 10.0f);

        juce::ColourGradient pedalGrad(juce::Colour(60, 65, 70), 0, 0, juce::Colour(20, 22, 25), 0, (float)area.getHeight(), false);
        g.setGradientFill(pedalGrad);
        g.fillRoundedRectangle(area.toFloat(), 10.0f);
        g.setColour(juce::Colours::grey.withAlpha(0.3f));
        g.drawRoundedRectangle(area.toFloat(), 10.0f, 1.5f);

        g.setColour(juce::Colours::white);
        g.setFont(juce::Font(18.0f, juce::Font::bold));
        g.drawText("Cabinet Impulse Response", 20, 20, 300, 30, juce::Justification::centredLeft);

        g.setFont(juce::Font(14.0f, juce::Font::italic));
        g.setColour(juce::Colours::cyan);
        g.drawText(irName, 20, 60, getWidth() - 40, 30, juce::Justification::centredLeft);
    }

    void resized() override
    {
        factorySelector.setBounds(20, 100, 250, 30);
        btnLoadIR.setBounds(400, 95, 160, 40);
    }

private:
    juce::TextButton btnLoadIR;
    juce::ComboBox factorySelector;
    juce::String irName;
    std::unique_ptr<juce::FileChooser> fileChooser;
    MyAmpSimAudioProcessor& processor;
    int shownVersion = 0;
};
