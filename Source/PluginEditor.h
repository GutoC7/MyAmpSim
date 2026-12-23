#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "UI/DraggableRackButton.h"
#include "UI/TunerDisplay.h"
#include "UI/CustomLookAndFeel.h"
#include "UI/MidiKnob.h"
#include "UI/CabinetUIBlock.h"
#include "UI/PresetDrawer.h"

// THE MAIN EDITOR
class MyAmpSimEditor : public juce::AudioProcessorEditor, public juce::Timer
{
public:
    MyAmpSimEditor(MyAmpSimAudioProcessor& p);

    ~MyAmpSimEditor() override;

    void loadPreset(const juce::File& file);

    // Ctrl+Z, and Ctrl+Y or Ctrl+Shift+Z (Cmd on a Mac)
    bool keyPressed(const juce::KeyPress& key) override;
    void undo();
    void redo();

    // Switches a pedal on or off
    void togglePedal(int pedalID);

    // Moves every rack button to the slot where the audio engine has its pedal. Returns true if any moved.
    bool syncRackButtonsToRoutingMap();

    // Takes a pedal out of the chain and puts it back in at another slot. The pedals in between shift along.
    void movePedal(int pedalID, int toSlot);

    // --- DRAGGING A PEDAL ---
    void dragPedal(DraggableRackButton& btn, juce::Point<int> mouse);

    void dropPedal();

    void timerCallback() override;

    void updateVisibilities();

    void paint(juce::Graphics& g) override;

    void paintOverChildren(juce::Graphics& g) override;

    void resized() override;

    juce::TextButton btnSave{ "SAVE PRESET" }, btnLoad{ "LOAD PRESET" };
    std::unique_ptr<juce::FileChooser> fileChooser; // JUCE's native file explorer window

    CustomLookAndFeel customLaf;
    juce::Image backgroundImage;
    juce::TextButton btnBg{ "BG" }, btnClearBg{ "X" };

private:
    using PedalOrder = std::array<int, MyAmpSimAudioProcessor::numSlots>;

    // The current pedal order, with one pedal moved to another slot
    PedalOrder orderWithPedalAt(int pedalID, int toSlot) const;

    // Two rows of ten, scaled to the window
    juce::Rectangle<int> slotBounds(int slot) const;

    // -1 when the mouse is well away from the rack
    int slotAt(juce::Point<int> mouse) const;

    void layoutRack(bool animate);

    // Greys out the arrows when there is nothing to undo or redo, and says what they are about
    void refreshUndoButtons();

    MyAmpSimAudioProcessor& audioProcessor;
    int currentSelectedPedalID = 0; // Tracks which pedal's knobs are visible
    float meterLevel = 0.0f; // Smooths out the meter animation
    float targetDrawerX = -250.0f; // Hidden off-screen by default
    float currentDrawerX = -250.0f;
    bool pedalStates[20] = {
        true, true, true, true, true,
        true, true, true, true, true,
        true, true, true, true, true,
        true, true, true, true, true
    };

    juce::OwnedArray<DraggableRackButton> rackButtons;
    juce::ComponentAnimator rackAnimator;
    DraggableRackButton* draggedButton = nullptr; // Only set while a pedal is being dragged
    int dragStartSlot = 0, landingSlot = 0;

    juce::OwnedArray<juce::Component> pedalBlocks;
    CabinetUIBlock* cabinetBlock = nullptr; // Owned by pedalBlocks
    TunerDisplay tunerDisplay;

    juce::TextButton killAllButton;
    juce::ShapeButton btnUndo{ "Undo", juce::Colours::white, juce::Colours::cyan, juce::Colours::cyan };
    juce::ShapeButton btnRedo{ "Redo", juce::Colours::white, juce::Colours::cyan, juce::Colours::cyan };
    juce::ToggleButton bypassToggle, tunerToggle, btnMidiLearn, stereoToggle;
    MidiKnob masterVol, presetLevel;
    juce::TooltipWindow tooltips{ this }; // Without this, no tooltip ever shows
    juce::TextButton btnTogglePresets{ "PRESETS" };
    std::unique_ptr<PresetDrawer> presetDrawer;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> volAttachment, presetLevelAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment, stereoAttachment;
};
